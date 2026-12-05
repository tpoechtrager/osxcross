/***********************************************************************
 *  OSXCross Compiler Wrapper                                          *
 *  Copyright (C) 2014-2026 by Thomas Poechtrager                      *
 *  t.poechtrager@gmail.com                                            *
 *                                                                     *
 *  This program is free software; you can redistribute it and/or      *
 *  modify it under the terms of the GNU General Public License        *
 *  as published by the Free Software Foundation; either version 2     *
 *  of the License, or (at your option) any later version.             *
 *                                                                     *
 *  This program is distributed in the hope that it will be useful,    *
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of     *
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the      *
 *  GNU General Public License for more details.                       *
 *                                                                     *
 *  You should have received a copy of the GNU General Public License  *
 *  along with this program; if not, write to the Free Software        *
 *  Foundation, Inc.,                                                  *
 *  51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.      *
 ***********************************************************************/

#include "compat.h"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "tools/tools.h"
#include "driver/commandopts.h"
#include "driver/target/target.h"

namespace driver {
namespace target {

bool Target::isGCC() const { return toolchain::isGCC(compiler); }

// The OSXCross target directory, where ./build_gcc.sh installs GCC.
std::string Target::getGCCInstallDir() const {
  return execDir + "/..";
}

// Sets installTriple and versionDir to the GCC that ./build_gcc.sh
// installed for arch. Its triple is the one GCC was built for, not the one
// of the tool: x86_64-apple-darwin27-clang++-gstdc++ -arch arm64 uses
// aarch64-apple-darwin27. The highest installed version wins. Returns false
// and changes neither if there is none for arch.
bool Target::findGCCInstallation(Arch arch, std::string &installTriple,
                                 std::string &versionDir) const {
  const char *gccArch = getGCCInstallArchName(arch);

  if (!gccArch)
    return false;

  const std::string gccArchTriple =
      std::string(gccArch) + "-" + triple.vendor + "-" + triple.os;

  // The directory name is kept as it is, since it cannot be rebuilt from
  // the version: "16" and "16.0.0" are the same version.
  std::vector<std::pair<GCCVersion, std::string>> v;

  const std::string headerDir =
      getGCCInstallDir() + "/" + gccArchTriple + "/include/c++";

  for (const std::string &entry : listFiles(headerDir)) {
    if (entry[0] != '.')
      v.push_back(std::make_pair(parseGCCVersion(entry.c_str()), entry));
  }

  if (v.empty())
    return false;

  std::sort(v.begin(), v.end());
  installTriple = gccArchTriple;
  versionDir = v.back().second;
  return true;
}

// The directory of libgcc and libemutls_w of the GCC that
// findGCCInstallation() found for arch. The i386 libraries are a multilib of
// the x86_64 GCC installation.
std::string Target::getGCCLibDir(Arch arch, const std::string &installTriple,
                                 const std::string &versionDir) const {
  return getGCCInstallDir() + "/lib/gcc/" + installTriple + "/" + versionDir +
         (arch == Arch::I386 ? "/i386" : "");
}

// The directory of libstdc++ and libsupc++ of the GCC that
// findGCCInstallation() found for arch.
std::string
Target::getGCCLibstdcxxDir(Arch arch, const std::string &installTriple) const {
  return getGCCInstallDir() + "/" + installTriple + "/lib" +
         (arch == Arch::I386 ? "/i386" : "");
}

// Links the libstdc++ and libgcc installed by ./build_gcc.sh (clang++-gstdc++)
// instead of the default libraries, with <dir> from getGCCInstallDir():
//
//   <dir>/<triple>/lib[/i386]                libstdc++, libsupc++
//   <dir>/lib/gcc/<triple>/<version>[/i386]  libgcc, libemutls_w
//
// The i386 libraries are a multilib of the x86_64 GCC installation. The
// arguments go to dest.
void Target::addGCCRuntimeLibs(const CommandLine &commandLine, Arch arch,
                               StringVector &dest) {
  std::string installTriple;
  std::string versionDir;

  // setCXXHeaderDirs() found it before.
  if (!findGCCInstallation(arch, installTriple, versionDir))
    abort();

  const std::string libgccDir = getGCCLibDir(arch, installTriple, versionDir);
  const std::string libstdcxxDir = getGCCLibstdcxxDir(arch, installTriple);
  const bool dynamic = !useStaticGCCRuntime();
  // As with Clang and GCC, -nostdlib and -nodefaultlibs turn off all of
  // these libraries, -nostdlib++ only those of the C++ library.
  const bool noDefaultLibs = hasOptionForArch(commandLine.noDefaultLibs, arch);
  const bool noStdlibCXX =
      noDefaultLibs || hasOptionForArch(commandLine.noStdlibCXX, arch);

  // Clang does not use these options when only compiling.
  StringVector args;

  args.push_back("-nodefaultlibs");

  if (dynamic) {
    args.push_back("-L");
    args.push_back(libgccDir);
    args.push_back("-L");
    args.push_back(libstdcxxDir);
  }

  auto addLib = [&](const std::string &dir, const char *lib) {
    if (dynamic) {
      args.push_back("-l");
      args.push_back(lib);
    } else {
      args.push_back(dir + "/lib" + lib + ".a");
    }
  };

  if (!noStdlibCXX) {
    addLib(libstdcxxDir, "stdc++");
    addLib(libstdcxxDir, "supc++");
  }

  // Fix #484: use the system unwinder with modern Darwin GCC runtimes.
  // https://github.com/tpoechtrager/osxcross/issues/484
  // Older GCC installations do not provide the weak emulated-TLS archive.
  const bool useSystemUnwinder = fileExists(libgccDir + "/libemutls_w.a");

  if (!noDefaultLibs) {
    addLib(libgccDir, "gcc");

    if (useSystemUnwinder) {
      addLib(libgccDir, "emutls_w");
      // Heap trampoline support is not present in every GCC version.
      if (fileExists(libgccDir + "/libheapt_w.a"))
        addLib(libgccDir, "heapt_w");
    } else {
      addLib(libgccDir, "gcc_eh");
    }

    args.push_back("-lc");
  }

  // Fix #484: Clang can emit compact-unwind-only frames.
  // Preserve them for the system unwinder; the legacy GCC unwinder needs
  // DWARF instead. ld64.lld does not implement -no_compact_unwind.
  if (!useSystemUnwinder && !buildFlavor.isLLVM())
    args.push_back("-Wl,-no_compact_unwind");

  addMaybeUnusedArgs(dest, args);
}

bool Target::useStaticGCCRuntime() {
  // The variable does not change while the wrapper runs, so read it once.
  static const bool UseStatic = !getenv("OSXCROSS_GCC_NO_STATIC_RUNTIME");
  return UseStatic;
}

} // namespace target
} // namespace driver

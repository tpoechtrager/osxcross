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

//
// Choice of the library
//

void Target::setCXXStdlibsFromOptions(const CommandLine &commandLine) {
  const std::vector<CommandLine::CXXStdlibOption> &options =
      commandLine.cxxStdlibOptions;

  cxxStdlibs.assign(archs.size(), commandLine.cxxStdlib);

  // The index in options of the option that sets the library of each
  // architecture; -1 for the tool name.
  std::vector<int> setBy(archs.size(), -1);

  for (size_t i = 0; i < options.size(); ++i) {
    bool used = false;

    for (size_t j = 0; j < archs.size(); ++j) {
      if (isOptionForArch(options[i].arch, archs[j].arch)) {
        cxxStdlibs[j] = options[i].cxxStdlib;
        setBy[j] = static_cast<int>(i);
        used = true;
      }
    }

    if (!used)
      warn << "argument unused during compilation: '-Xarch_"
           << getArchName(options[i].arch) << " -stdlib="
           << getCXXStdlibString(options[i].cxxStdlib) << "'" << warn.endl();
  }

  for (const std::pair<size_t, size_t> &pair : getArchPairs()) {
    const size_t first = pair.first;
    const size_t second = pair.second;

    if (cxxStdlibs[first] == cxxStdlibs[second])
      continue;

    const CXXStdlib last =
        cxxStdlibs[setBy[first] > setBy[second] ? first : second];

    warn << "'" << getArchName(archs[first].arch) << "' and '"
         << getArchName(archs[second].arch) << "' cannot have different "
         << "C++ libraries; using '" << getCXXStdlibString(last)
         << "' for both" << warn.endl();

    cxxStdlibs[first] = last;
    cxxStdlibs[second] = last;
  }
}

bool Target::hasCXXStdlibForEachArch() const {
  return isClang() && clangVersion >= ClangVersion(16, 0);
}

bool Target::resolveCXXStdlibs() {
  for (size_t i = 0; i < archs.size(); ++i) {
    CXXStdlib &cxxStdlib = cxxStdlibs[i];

    // GCC brings its own libstdc++, the one that ./build_gcc.sh installed.
    if (isGCC() && cxxStdlib == CXXStdlib::GCC_LIBSTDCXX)
      cxxStdlib = CXXStdlib::LIBSTDCXX;

    if (cxxStdlib == CXXStdlib::UNSET) {
      cxxStdlib =
          isLibCXXDefault() ? CXXStdlib::LIBCXX : CXXStdlib::LIBSTDCXX;
    } else if (cxxStdlib == CXXStdlib::LIBCXX) {
      if (!hasLibCXX()) {
        err << "libc++ requires macOS SDK 10.7 (or later)" << err.endl();
        return false;
      }

      if (archs[i].deploymentTarget < OSVersion(10, 7)) {
        err << "libc++ requires '-mmacosx-version-min=10.7' (or later)"
            << err.endl();
        return false;
      }
    }

    if (cxxStdlib == CXXStdlib::LIBSTDCXX && isClang() && !hasSDKLibstdCXX()) {
      err << "macOS SDK '>= 10.14' does not support libstdc++ anymore"
          << err.endl();
      return false;
    }
  }

  if (hasCXXStdlibForEachArch() ||
      std::equal(cxxStdlibs.begin() + 1, cxxStdlibs.end(), cxxStdlibs.begin()))
    return true;

  err << "different C++ libraries for the architectures "
         "('-Xarch_<arch> -stdlib=') require clang 16 (or later)"
      << err.endl();

  for (size_t i = 0; i < archs.size(); ++i)
    note << "'" << getArchName(archs[i].arch) << "' uses '"
         << getCXXStdlibString(cxxStdlibs[i]) << "'" << note.endl();

  return false;
}

bool Target::isLibCXXDefault() const {
  OSVersion deploymentTarget = lowestDeploymentTarget();

  if (!deploymentTarget.isSet())
    deploymentTarget = sdk.version;

  return hasLibCXX() && isClang() &&
         (deploymentTarget >= OSVersion(10, 9) || !hasSDKLibstdCXX());
}

bool Target::setCXXHeaderDirs(const CommandLine &commandLine) {
  // The compiler adds no C++ headers with these options, so the wrapper does
  // not either, and they need not exist then.
  const bool noHeaders = commandLine.noStdinc || commandLine.noStdlibinc ||
                         commandLine.noStdincCXX;
  bool found = true;

  cxxHeaderDirs.assign(archs.size(), StringVector());

  for (size_t i = 0; i < archs.size(); ++i) {
    const Arch arch = archs[i].arch;
    StringVector &dirs = cxxHeaderDirs[i];

    switch (cxxStdlibs[i]) {
    case CXXStdlib::LIBCXX:
      dirs = getLibCXXHeaderDirs();
      break;
    case CXXStdlib::LIBSTDCXX:
      // GCC brings its own libstdc++ headers.
      if (!isGCC())
        dirs = getSDKLibstdCXXHeaderDirs();
      break;
    case CXXStdlib::GCC_LIBSTDCXX:
      // Each architecture that misses it gets a message.
      if (!findGCCLibstdCXXHeaderDirs(arch, dirs)) {
        err << "the libstdc++ of ./build_gcc.sh is not installed for '"
            << getArchName(arch) << "'" << err.endl();
        found = false;
      }
      break;
    case CXXStdlib::UNSET:
      abort();
    }
  }

  if (!found)
    return false;

  for (size_t i = 0; i < archs.size(); ++i) {
    StringVector &dirs = cxxHeaderDirs[i];

    if (noHeaders) {
      dirs.clear();
    } else if (!dirs.empty() && !dirExists(dirs[0])) {
      err << "cannot find " << getCXXStdlibString(cxxStdlibs[i])
          << " headers" << err.endl();
      return false;
    }
  }

  return true;
}

bool Target::addCXXStdlibArgs(const CommandLine &commandLine) {
  if (!hasCXXStdlibForEachArch())
    return addCXXStdlibArgs(commandLine, 0, wrapperArgs);

  std::vector<StringVector> argsOfArchs(archs.size());

  for (size_t i = 0; i < archs.size(); ++i) {
    if (!addCXXStdlibArgs(commandLine, i, argsOfArchs[i]))
      return false;
  }

  addWrapperArgsForEachArch(argsOfArchs);
  return true;
}

bool Target::addCXXStdlibArgs(const CommandLine &commandLine, size_t index,
                              StringVector &dest) {
  const Arch arch = archs[index].arch;

  switch (cxxStdlibs[index]) {
  case CXXStdlib::LIBCXX:
    return addLibCXXArgs(commandLine, dest);
  case CXXStdlib::LIBSTDCXX:
    // The libstdc++ of GCC is the one of ./build_gcc.sh.
    if (isGCC())
      addGCCLibstdCXXArgs(commandLine, arch, dest);
    else
      addSDKLibstdCXXArgs(dest);
    return true;
  case CXXStdlib::GCC_LIBSTDCXX:
    addGCCLibstdCXXArgs(commandLine, arch, dest);
    return true;
  case CXXStdlib::UNSET:
    break;
  }

  abort();
}

void Target::addCXXHeaderArgs() {
  std::vector<StringVector> argsOfArchs(cxxHeaderDirs.size());

  for (size_t i = 0; i < cxxHeaderDirs.size(); ++i) {
    for (const std::string &dir : cxxHeaderDirs[i])
      argsOfArchs[i].insert(argsOfArchs[i].end(), {"-isystem", dir});
  }

  // Another compiler than Clang and GCC gets no C++ headers.
  if (argsOfArchs.empty())
    return;

  if (hasCXXStdlibForEachArch())
    addWrapperArgsForEachArch(argsOfArchs);
  else
    addWrapperArgs(argsOfArchs[0]);
}

//
// libc++
//

bool Target::hasLibCXX() const { return sdk.version >= OSVersion(10, 7); }

StringVector Target::getLibCXXHeaderDirs() const {
  return {sdk.path + "/usr/include/c++/v1"};
}

bool Target::addLibCXXArgs(const CommandLine &commandLine,
                           StringVector &dest) {
  if (isClang()) {
    // The C++ headers are added with -isystem. -nostdinc++ is unused when
    // linking. clang compiles C++ as well; it needs both options for that
    // and does not use them for C.
    if (isCXXDriver()) {
      dest.push_back("-stdlib=libc++");
      addMaybeUnusedArgs(dest, {"-nostdinc++"});
    } else {
      addMaybeUnusedArgs(dest, {"-stdlib=libc++", "-nostdinc++"});
    }

    return true;
  }

  if (!isCXXDriver())
    return true;

  dest.push_back("-nostdinc++");

  // GCC is always the one installed by ./build_gcc.sh.
  std::string installTriple;
  std::string versionDir;

  if (!findGCCInstallation(triple.arch, installTriple, versionDir)) {
    err << "the GCC of ./build_gcc.sh is not installed for '"
        << getArchName(triple.arch) << "'" << err.endl();
    return false;
  }

  // -nodefaultlibs also drops libgcc, which provides the helper of
  // emulated TLS (___emutls_get_address). GCC 13 added -nostdlib++, which
  // leaves out only libstdc++.
  const GCCVersion version = parseGCCVersion(versionDir.c_str());
  const bool noStdlibXX = version >= GCCVersion(13, 0);

  if (getDebugLevel() > 0)
    dbg << "GCC " << versionDir << ": "
        << (noStdlibXX ? "-nostdlib++" : "-nodefaultlibs") << dbg.endl();

  dest.push_back(noStdlibXX ? "-nostdlib++" : "-nodefaultlibs");

  // As GCC does, -nostdlib and -nodefaultlibs of the user turn off all of
  // the libraries below, -nostdlib++ only libc++.
  if (!commandLine.isGCH() &&
      !hasOptionForArch(commandLine.noDefaultLibs, triple.arch)) {
    if (!noStdlibXX)
      dest.push_back("-lc");

    if (!hasOptionForArch(commandLine.noStdlibCXX, triple.arch))
      dest.push_back("-lc++");

    // Put back what -nodefaultlibs dropped, as GCC links it. Since GCC
    // 12, the helper of emulated TLS is in libemutls_w; before, it was in
    // libgcc_eh, which also has an unwinder and is left out with libc++.
    if (!noStdlibXX) {
      if (fileExists(getGCCLibDir(triple.arch, installTriple, versionDir) +
                     "/libemutls_w.a"))
        dest.push_back("-lemutls_w");

      dest.push_back("-lgcc");
    }

    if (sdk.version <= OSVersion(10, 13)) {
      // SDK 10.14 does not have -lgcc_s anymore
      dest.push_back("-lgcc_s.10.5");
    }
  }

  return true;
}

//
// libstdc++ of the SDK
//

bool Target::hasSDKLibstdCXX() const { return sdk.version < OSVersion(10, 14); }

StringVector Target::getSDKLibstdCXXHeaderDirs() const {
  const std::string dir =
      sdk.path + (sdk.version <= OSVersion(10, 5) ? "/usr/include/c++/4.0.0"
                                                  : "/usr/include/c++/4.2.1");

  // The directory with the headers of the architecture (SDK 10.6:
  // i686-apple-darwin10 and its subdirectory x86_64) is not added: Clang
  // knows these names and chooses by the architecture of each compile,
  // which a name made from the tool and its Darwin version cannot.
  return {dir, dir + "/backward"};
}

void Target::addSDKLibstdCXXArgs(StringVector &dest) {
  // clang does not use -stdlib= for C.
  if (isCXXDriver())
    dest.push_back("-stdlib=libstdc++");
  else
    addMaybeUnusedArgs(dest, {"-stdlib=libstdc++"});
}

//
// libstdc++ of ./build_gcc.sh
//

void Target::limitArchsForGCCLibstdCXX() {
  if (!isClang() || hasCXXStdlibForEachArch() || archs.size() < 2 ||
      std::count(cxxStdlibs.begin(), cxxStdlibs.end(),
                 CXXStdlib::GCC_LIBSTDCXX) !=
          static_cast<std::ptrdiff_t>(cxxStdlibs.size()))
    return;

  warn << "clang 15 and older can use the libstdc++ of ./build_gcc.sh for "
          "one architecture only; using '" << getArchName(archs[0].arch)
       << "'" << warn.endl();
  archs.resize(1);
  cxxStdlibs.resize(1);
}

bool Target::findGCCLibstdCXXHeaderDirs(Arch arch, StringVector &dirs) const {
  std::string installTriple;
  std::string versionDir;

  if (!findGCCInstallation(arch, installTriple, versionDir))
    return false;

  const std::string dir = getGCCInstallDir() + "/" + installTriple +
                          "/include/c++/" + versionDir;

  if (arch == Arch::I386) {
    // GCC searches <triple>/i386 instead of <triple> for -m32. It has its own
    // bits/c++config.h and the other headers of the multilib. Without the
    // multilib, there are no i386 libraries to link either.
    const std::string i386Dir = dir + "/" + installTriple + "/i386";

    if (!dirExists(i386Dir) ||
        !dirExists(getGCCLibstdcxxDir(arch, installTriple)) ||
        !dirExists(getGCCLibDir(arch, installTriple, versionDir)))
      return false;

    dirs = {dir, i386Dir, dir + "/backward"};
    return true;
  }

  dirs = {dir, dir + "/" + installTriple, dir + "/backward"};
  return true;
}

void Target::addGCCLibstdCXXArgs(const CommandLine &commandLine, Arch arch,
                                 StringVector &dest) {
  if (isGCC()) {
    if (!commandLine.isGCH() && useStaticGCCRuntime()) {
      dest.push_back("-static-libgcc");
      dest.push_back("-static-libstdc++");
    }

    return;
  }

  // Clang knows the libstdc++ of ./build_gcc.sh as libstdc++. Its libraries
  // are linked by name, so Clang does not use -stdlib= for the link.
  addMaybeUnusedArgs(dest, {"-stdlib=libstdc++"});
  // The C++ headers are added with -isystem. -nostdinc++ is unused when
  // linking.
  addMaybeUnusedArgs(dest, {"-nostdinc++"});

  // clang compiles C++ with these headers as well, but it mostly compiles C,
  // whose thread-local variables would change their ABI with
  // -femulated-tls. Like Apple's clang, it links no C++ library.
  if (!isCXXDriver())
    return;

  // Match the TLS ABI of the libstdc++ built by build_gcc.sh. User arguments
  // follow wrapperArgs, so -fno-emulated-tls can override this.
  dest.push_back("-femulated-tls");

  // Use libs from './build_gcc.sh' installation
  if (!commandLine.isGCH())
    addGCCRuntimeLibs(commandLine, arch, dest);
}

} // namespace target
} // namespace driver

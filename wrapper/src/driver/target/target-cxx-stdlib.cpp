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

#include <cstdlib>
#include <string>

#include "tools/tools.h"
#include "driver/commandopts.h"
#include "driver/target/target.h"

namespace driver {
namespace target {

//
// Choice of the library
//

bool Target::resolveCXXStdlib(const OSVersion &lowestTarget) {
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

    if (lowestTarget < OSVersion(10, 7)) {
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

  return true;
}

bool Target::isLibCXXDefault() const {
  // The C++ library must work for every architecture.
  OSVersion deploymentTarget = lowestDeploymentTarget();

  if (!deploymentTarget.num())
    deploymentTarget = sdk.version;

  return cxxStdlib != CXXStdlib::LIBSTDCXX &&
         cxxStdlib != CXXStdlib::GCC_LIBSTDCXX && hasLibCXX() && isClang() &&
         (deploymentTarget >= OSVersion(10, 9) || !hasSDKLibstdCXX());
}

bool Target::setCXXHeaderPath(const CommandLine &commandLine) {
  switch (cxxStdlib) {
  case CXXStdlib::LIBCXX:
    setLibCXXHeaderPath();
    break;
  case CXXStdlib::LIBSTDCXX:
  case CXXStdlib::GCC_LIBSTDCXX:
    // GCC brings its own libstdc++ headers.
    if (isGCC())
      return true;

    if (cxxStdlib == CXXStdlib::GCC_LIBSTDCXX) {
      if (!setGCCLibstdCXXHeaderPath())
        return false;
    } else {
      setSDKLibstdCXXHeaderPath();
    }

    cxxHeaderSubDirs.push_back("backward");
    break;
  case CXXStdlib::UNSET:
    abort();
  }

  // The compiler adds no C++ headers with these options, so the wrapper does
  // not either, and they need not exist then.
  if (commandLine.noStdinc || commandLine.noStdlibinc ||
      commandLine.noStdincCXX) {
    cxxHeaderPath.clear();
    cxxHeaderSubDirs.clear();
    return true;
  }

  if (!dirExists(cxxHeaderPath)) {
    err << "cannot find " << getCXXStdlibString(cxxStdlib) << " headers"
        << err.endl();
    return false;
  }

  return true;
}

bool Target::addCXXStdlibArgs(const CommandLine &commandLine) {
  switch (cxxStdlib) {
  case CXXStdlib::LIBCXX:
    return addLibCXXArgs(commandLine);
  case CXXStdlib::LIBSTDCXX:
    // The libstdc++ of GCC is the one of ./build_gcc.sh.
    if (isGCC())
      addGCCLibstdCXXArgs(commandLine);
    else
      addSDKLibstdCXXArgs();
    return true;
  case CXXStdlib::GCC_LIBSTDCXX:
    addGCCLibstdCXXArgs(commandLine);
    return true;
  case CXXStdlib::UNSET:
    break;
  }

  abort();
}

void Target::addCXXHeaderArgs() {
  if (cxxHeaderPath.empty())
    return;

  addWrapperArgs({"-isystem", cxxHeaderPath});

  for (auto &subDir : cxxHeaderSubDirs)
    addWrapperArgs({"-isystem", cxxHeaderPath + "/" + subDir});
}

//
// libc++
//

bool Target::hasLibCXX() const { return sdk.version >= OSVersion(10, 7); }

void Target::setLibCXXHeaderPath() {
  cxxHeaderPath = sdk.path + "/usr/include/c++/v1";
}

bool Target::addLibCXXArgs(const CommandLine &commandLine) {
  if (isClang()) {
    // The C++ headers are added with -isystem. -nostdinc++ is unused when
    // linking. clang compiles C++ as well; it needs both options for that
    // and does not use them for C.
    if (isCXXDriver()) {
      addWrapperArg("-stdlib=libc++");
      addMaybeUnusedWrapperArg("-nostdinc++");
    } else {
      addMaybeUnusedWrapperArgs({"-stdlib=libc++", "-nostdinc++"});
    }

    return true;
  }

  if (!isCXXDriver())
    return true;

  addWrapperArg("-nostdinc++");

  // GCC is always the one installed by ./build_gcc.sh.
  if (!findGCCInstallation(triple.arch, gccTriple, gccVersionDir)) {
    err << "the GCC of ./build_gcc.sh is not installed for '"
        << getArchName(triple.arch) << "'" << err.endl();
    return false;
  }

  // -nodefaultlibs also drops libgcc, which provides the helper of
  // emulated TLS (___emutls_get_address). GCC 13 added -nostdlib++, which
  // leaves out only libstdc++.
  const GCCVersion version = parseGCCVersion(gccVersionDir.c_str());
  const bool noStdlibXX = version >= GCCVersion(13, 0);

  if (getDebugLevel() > 0)
    dbg << "GCC " << gccVersionDir << ": "
        << (noStdlibXX ? "-nostdlib++" : "-nodefaultlibs") << dbg.endl();

  addWrapperArg(noStdlibXX ? "-nostdlib++" : "-nodefaultlibs");

  if (!commandLine.isGCH()) {
    if (!noStdlibXX)
      addWrapperArg("-lc");

    addWrapperArg("-lc++");

    // Put back what -nodefaultlibs dropped, as GCC links it. Since GCC
    // 12, the helper of emulated TLS is in libemutls_w; before, it was in
    // libgcc_eh, which also has an unwinder and is left out with libc++.
    if (!noStdlibXX) {
      if (fileExists(getGCCLibDir(triple.arch) + "/libemutls_w.a"))
        addWrapperArg("-lemutls_w");

      addWrapperArg("-lgcc");
    }

    if (sdk.version <= OSVersion(10, 13)) {
      // SDK 10.14 does not have -lgcc_s anymore
      addWrapperArg("-lgcc_s.10.5");
    }
  }

  return true;
}

//
// libstdc++ of the SDK
//

bool Target::hasSDKLibstdCXX() const { return sdk.version < OSVersion(10, 14); }

void Target::setSDKLibstdCXXHeaderPath() {
  if (sdk.version <= OSVersion(10, 5))
    cxxHeaderPath = sdk.path + "/usr/include/c++/4.0.0";
  else
    cxxHeaderPath = sdk.path + "/usr/include/c++/4.2.1";

  // The directory with the headers of the architecture (SDK 10.6:
  // i686-apple-darwin10 and its subdirectory x86_64) is not added: Clang
  // knows these names and chooses by the architecture of each compile,
  // which a name made from the tool and its Darwin version cannot.
}

void Target::addSDKLibstdCXXArgs() {
  // clang does not use -stdlib= for C.
  if (isCXXDriver())
    addWrapperArg("-stdlib=libstdc++");
  else
    addMaybeUnusedWrapperArg("-stdlib=libstdc++");
}

//
// libstdc++ of ./build_gcc.sh
//

bool Target::hasGCCLibstdCXX(Arch arch) const {
  std::string installTriple;
  std::string versionDir;
  return findGCCInstallation(arch, installTriple, versionDir);
}

bool Target::setGCCLibstdCXXHeaderPath() {
  // It is built for one architecture, archs[0] (see buildCompilerCommand()).
  if (!hasGCCLibstdCXX(archs[0].arch)) {
    err << "the libstdc++ of ./build_gcc.sh is not installed for '"
        << getArchName(archs[0].arch) << "'" << err.endl();
    return false;
  }

  findGCCInstallation(archs[0].arch, gccTriple, gccVersionDir);
  cxxHeaderPath =
      getGCCInstallDir() + "/" + gccTriple + "/include/c++/" + gccVersionDir;
  cxxHeaderSubDirs.push_back(gccTriple);
  return true;
}

void Target::addGCCLibstdCXXArgs(const CommandLine &commandLine) {
  if (isGCC()) {
    if (!commandLine.isGCH() && useStaticGCCRuntime()) {
      addWrapperArg("-static-libgcc");
      addWrapperArg("-static-libstdc++");
    }

    return;
  }

  // Clang knows the libstdc++ of ./build_gcc.sh as libstdc++. Its libraries
  // are linked by name, so Clang does not use -stdlib= for the link.
  addMaybeUnusedWrapperArg("-stdlib=libstdc++");
  // The C++ headers are added with -isystem. -nostdinc++ is unused when
  // linking.
  addMaybeUnusedWrapperArg("-nostdinc++");

  // clang compiles C++ with these headers as well, but it mostly compiles C,
  // whose thread-local variables would change their ABI with
  // -femulated-tls. Like Apple's clang, it links no C++ library.
  if (!isCXXDriver())
    return;

  // Match the TLS ABI of the libstdc++ built by build_gcc.sh. User arguments
  // follow wrapperArgs, so -fno-emulated-tls can override this.
  addWrapperArg("-femulated-tls");

  // Use libs from './build_gcc.sh' installation
  if (!commandLine.isGCH())
    addGCCRuntimeLibs(archs[0].arch);
}

} // namespace target
} // namespace driver

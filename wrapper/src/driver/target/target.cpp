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
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include "tools/tools.h"
#include "tools/process.h"
#include "driver/commandopts.h"
#include "driver/target/target.h"

namespace driver {
namespace target {

Target::Target()
    : compiler(getDefaultCompilerIdentifier()),
      compilerName(getDefaultCompilerName()), cxxStdlib(CXXStdlib::UNSET),
      qUnusedAdded() {
  execDir = getExecutableDir();

  if (execDir.empty()) {
    err << "cannot determine the directory of the osxcross executable"
        << err.endl();
    exit(EXIT_FAILURE);
  }

  // OSXCROSS_SDK_SEARCH_DIR was removed; tell those who still set it.
  const char *sdkSearchDir = getenv("OSXCROSS_SDK_SEARCH_DIR");

  if (sdkSearchDir && sdkSearchDir[0]) {
    err << "OSXCROSS_SDK_SEARCH_DIR is no longer supported; "
           "set OSXCROSS_SDKROOT to the SDK directory" << err.endl();
    exit(EXIT_FAILURE);
  }
}

std::vector<Target::SDKSource>
Target::compilerSDKSources(std::vector<SDKSource> extra) const {
  std::vector<SDKSource> sources = std::move(extra);

  // As with Apple's clang, SDKROOT is used only if it is an absolute path to
  // an existing directory other than "/"; anything else is ignored.
  auto checkSDKRoot = [](const std::string &value) {
    if (value[0] == PathDiv && value[1] && dirExists(value))
      return SDKSource::Use::PATH;
    return SDKSource::Use::SKIP;
  };

  sources.push_back({"SDKROOT", getenv("SDKROOT"), checkSDKRoot});
  sources.push_back({"OSXCROSS_SDKROOT", getenv("OSXCROSS_SDKROOT")});
  return sources;
}

std::string Target::getSDKDir() const { return execDir + "/../SDK"; }

bool Target::determineSDK(const std::vector<SDKSource> &sources, bool quiet) {
  //
  // SDK path
  //

  std::string path;
  const char *from = "OSXCross"; // unless a source gives the directory
  bool fromSource = false;       // a source gave the directory

  for (const SDKSource &source : sources) {
    if (!source.given)
      continue;

    SDKSource::Use use;

    if (source.check)
      use = source.check(source.value);
    else
      use = source.value.empty() ? SDKSource::Use::SKIP : SDKSource::Use::PATH;

    switch (use) {
    case SDKSource::Use::SKIP:
      if (getDebugLevel() >= 2 && !source.value.empty())
        dbg << source.option << "=" << source.value << " ignored"
            << dbg.endl();
      continue; // the next source
    case SDKSource::Use::DEFAULT_SDK:
      break;
    case SDKSource::Use::PATH:
      path = source.value;
      from = source.option;
      fromSource = true;
      break;
    case SDKSource::Use::NAME:
      path = findSDKByName(getSDKDir(), source.value);
      from = source.option;
      fromSource = true;

      if (path.empty()) {
        if (!quiet)
          err << "SDK \"" << source.value << "\" cannot be located"
              << err.endl();
        return false;
      }
      break;
    }

    break; // this source decides
  }

  if (path.empty()) {
    // The SDK installed by build.sh, named after the macOS version of the
    // target; 10.4 and earlier end in "u" (universal).
    const OSVersion &version = triple.osVersion;
    const std::string prefix = getSDKDir() + "/MacOSX";
    const char *suffix = version <= OSVersion(10, 4) ? "u.sdk" : ".sdk";

    path = prefix + version.shortStr() + suffix;

    // Apple names the SDK of an x.0 release after the major version only, as
    // in MacOSX13.sdk, and build.sh keeps that name.
    if (!dirExists(path) && version.minor == 0)
      path = prefix + version.majorStr() + suffix;
  }

  //
  // SDK version, deployment targets and names (SDKSettings.json, with
  // fallbacks)
  //

  sdk = readSDKInfo(path, from);

  //
  // Debug output
  //

  if (getDebugLevel() >= 2) {
    dbg << (triple.programName.empty() ? "" : triple.programName + ": ")
        << "SDK " << sdk.path
        << " (from " << sdk.from << ")" << dbg.endl();
    printSDKInfo(sdk);
  }

  //
  // Does the SDK actually exist?
  //

  if (!dirExists(sdk.path)) {
    if (!quiet) {
      err << "cannot find macOS SDK (expected in: " << sdk.path;
      if (fromSource)
        err << ", from " << sdk.from;
      err << ")" << err.endl();
    }
    return false;
  }

  return true;
}

void Target::passSDKToChildProcesses() const {
  setenv("SDKROOT", makeAbsolutePath(sdk.path).c_str(), 1);
  unsetenv("OSXCROSS_SDKROOT");
}

bool Target::getMacPortsDir(std::string &path) const {
  path = execDir;
  path += "/../macports";
  return dirExists(path);
}

bool Target::getMacPortsSysRootDir(std::string &path) const {
  if (!getMacPortsDir(path))
    return false;

  path += "/pkgs";
  return dirExists(path);
}

// Returns the ':'-separated list of the MacPorts directories that contain
// .pc files. Packages install them to lib/pkgconfig or share/pkgconfig.
bool Target::getMacPortsPkgConfigPath(std::string &path) const {
  std::string dir;

  if (!getMacPortsDir(dir))
    return false;

  path.clear();

  for (const char *sub : {"/pkgs/opt/local/lib/pkgconfig",
                          "/pkgs/opt/local/share/pkgconfig"}) {
    if (!dirExists(dir + sub))
      continue;

    if (!path.empty())
      path += ':';

    path += dir + sub;
  }

  return !path.empty();
}

bool Target::getMacPortsIncludeDir(std::string &path) const {
  if (!getMacPortsDir(path))
    return false;

  path += "/pkgs/opt/local/include";
  return dirExists(path);
}

bool Target::getMacPortsLibDir(std::string &path) const {
  if (!getMacPortsDir(path))
    return false;

  path += "/pkgs/opt/local/lib";
  return dirExists(path);
}

bool Target::getMacPortsFrameworksDir(std::string &path) const {
  if (!getMacPortsDir(path))
    return false;

  path += "/pkgs/opt/local/Library/Frameworks";
  return dirExists(path);
}

bool Target::checkArchsAreSupported() {
  // build.sh sets the architectures of Clang and GCC only.
  if (!isKnownCompiler())
    return true;

  for (const ArchTarget &archTarget : archs) {
    if (!isArchSupported(compiler, archTarget.arch)) {
      err << "architecture '" << getArchName(archTarget.arch)
          << "' is not supported!" << err.endl();
      return false;
    }
  }

  return true;
}

bool Target::checkSDKSupportsArchs() {
  for (const ArchTarget &archTarget : archs) {
    const Arch arch = archTarget.arch;
    // The SDK must be at least as new as the first macOS that runs arch.
    const OSVersion minSDK = getMinDeploymentTargetForArch(arch);
    const OSVersion lastSDK = getLastSupportedSDKVersionForArch(arch);

    if (sdk.version < minSDK) {
      err << "Architecture '" << getArchName(arch) << "' requires macOS "
          << minSDK.shortStr() << " SDK (or later)" << err.endl();
      return false;
    }

    if (lastSDK.num() && sdk.version > lastSDK) {
      err << "Architecture '" << getArchName(arch) << "' requires macOS "
          << lastSDK.shortStr() << " SDK (or earlier)" << err.endl();
      return false;
    }
  }

  return true;
}

bool Target::haveArch(const Arch arch) {
  for (const ArchTarget &archTarget : archs) {
    if (archTarget.arch == arch)
      return true;
  }
  return false;
}

OSVersion Target::lowestDeploymentTarget() const {
  OSVersion lowest;

  for (const ArchTarget &archTarget : archs) {
    if (!lowest.num() || archTarget.deploymentTarget < lowest)
      lowest = archTarget.deploymentTarget;
  }

  return lowest;
}

OSVersion Target::highestDeploymentTarget() const {
  OSVersion highest;

  for (const ArchTarget &archTarget : archs)
    highest = std::max(highest, archTarget.deploymentTarget);

  return highest;
}

bool Target::resolveDeploymentTargets(const CommandLine &commandLine,
                                      const OSVersion &commonTarget) {
  const OSVersion &tripleVersion = commandLine.userTriple.osVersion;
  const bool darwinTriple = startsWith(commandLine.userTriple.os, "darwin");
  const bool macosTripleVersion =
      commandLine.hasUserTriple() && tripleVersion.num() && !darwinTriple;

  bool tripleWarned = false;
  // The architectures whose target the user gave with -Xarch_, so that the
  // family check below can warn when it raises one of them.
  std::vector<Arch> xarchTargets;

  // Clang 23 matches -Xarch_<arch> by the architecture of the triple, in
  // which x86_64h is x86_64 and arm64e is not arm64. So with only one of
  // x86_64 and x86_64h built, -Xarch_ with the other one applies to it.
  // Older Clang versions match differently; the wrapper follows Clang 23 for
  // all of them.
  auto appliesTo = [&](const Arch optionArch, const Arch arch) {
    if (optionArch == Arch::UNKNOWN_ARCH || optionArch == arch)
      return true;

    const bool x86Pair =
        (optionArch == Arch::X86_64 && arch == Arch::X86_64H) ||
        (optionArch == Arch::X86_64H && arch == Arch::X86_64);

    return x86Pair && !haveArch(optionArch);
  };

  for (ArchTarget &archTarget : archs) {
    // Clang reads the options that apply to the architecture in the given
    // order, and the last one counts. A plain one replaces the -Xarch_ ones
    // before it, and the other way round.
    const CommandLine::VersionMin *last = nullptr;
    // -mmacosx-version-min and -mtargetos= conflict even if one replaces the
    // other, so the last one of each kind is kept as well.
    const CommandLine::VersionMin *versionMin = nullptr;
    const CommandLine::VersionMin *targetOS = nullptr;

    for (const CommandLine::VersionMin &option : commandLine.versionMins) {
      if (!appliesTo(option.arch, archTarget.arch))
        continue;

      last = &option;

      if (option.targetOS)
        targetOS = &option;
      else if (option.version.num())
        versionMin = &option;
    }

    if (targetOS && versionMin) {
      err << "cannot specify '-mmacos-version-min="
          << versionMin->version.displayStr() << "' along with '-mtargetos="
          << targetOS->targetOS << "'" << err.endl();
      return false;
    }

    if (targetOS && commandLine.hasUserTriple() && !darwinTriple) {
      err << "cannot specify '-mtargetos=" << targetOS->targetOS
          << "' along with '-target'" << err.endl();
      return false;
    }

    OSVersion &target = archTarget.deploymentTarget;

    if (macosTripleVersion) {
      if (versionMin && versionMin->version != tripleVersion &&
          !tripleWarned) {
        warn << "overriding the deployment target "
             << versionMin->version.displayStr() << " with the version of "
             << "the target triple '" << commandLine.userTriple.str() << "'"
             << warn.endl();
        tripleWarned = true;
      }

      target = tripleVersion;
    } else if (last && last->version.num()) {
      target = last->version;

      if (last->arch != Arch::UNKNOWN_ARCH)
        xarchTargets.push_back(archTarget.arch);
    } else {
      target = commonTarget;
    }

    // Clang links arm64 for at least 11.0 by itself, but the SDK headers
    // would see the lower target.
    if (isClang())
      target = std::max(target, getMinDeploymentTargetForArch(archTarget.arch));
  }

  for (const CommandLine::VersionMin &versionMin : commandLine.versionMins) {
    const bool used =
        std::any_of(archs.begin(), archs.end(), [&](const ArchTarget &a) {
          return appliesTo(versionMin.arch, a.arch);
        });

    if (!used) {
      warn << "argument unused during compilation: '-Xarch_"
           << getArchName(versionMin.arch) << " ";

      if (versionMin.targetOS)
        warn << "-mtargetos=" << versionMin.targetOS;
      else
        warn << "-mmacosx-version-min=" << versionMin.version.displayStr();

      warn << "'" << warn.endl();
    }
  }

  // Depending on its version, Clang applies -Xarch_x86_64 to x86_64h as well,
  // and -Xarch_arm64 to arm64e, so both architectures of each pair get the
  // higher of their targets.
  static const Arch Families[][2] = {
    {Arch::X86_64, Arch::X86_64H},
    {Arch::ARM64, Arch::ARM64E}
  };

  auto findArch = [&](const Arch arch) -> ArchTarget * {
    for (ArchTarget &archTarget : archs) {
      if (archTarget.arch == arch)
        return &archTarget;
    }

    return nullptr;
  };

  for (const auto &family : Families) {
    ArchTarget *first = findArch(family[0]);
    ArchTarget *second = findArch(family[1]);

    if (!first || !second ||
        first->deploymentTarget == second->deploymentTarget)
      continue;

    const OSVersion higher =
        std::max(first->deploymentTarget, second->deploymentTarget);

    for (ArchTarget *member : {first, second}) {
      if (member->deploymentTarget != higher &&
          std::count(xarchTargets.begin(), xarchTargets.end(), member->arch))
        warn << "'" << getArchName(family[0]) << "' and '"
             << getArchName(family[1]) << "' cannot have different "
             << "deployment targets; using " << higher.displayStr()
             << " for both" << warn.endl();

      member->deploymentTarget = higher;
    }
  }

  return true;
}

bool Target::hasLibCXX() const { return sdk.version >= OSVersion(10, 7); }

bool Target::libCXXIsDefaultCXXLib() const {
  // The C++ library must work for every architecture.
  OSVersion deploymentTarget = lowestDeploymentTarget();

  if (!deploymentTarget.num())
    deploymentTarget = sdk.version;

  return cxxStdlib != CXXStdlib::LIBSTDCXX &&
         cxxStdlib != CXXStdlib::GCC_LIBSTDCXX && hasLibCXX() && isClang() &&
         (deploymentTarget >= OSVersion(10, 9) ||
          sdk.version >= OSVersion(10, 14));
}

bool Target::isCXX() {
  if (isKnownCompiler())
    return (compiler == Compiler::CLANGXX || compiler == Compiler::GXX);

  return endsWith(compilerName, "++");
}

bool Target::isClang() const { return toolchain::isClang(compiler); }

bool Target::isGCC() const { return toolchain::isGCC(compiler); }

bool Target::isKnownCompiler() const {
  return toolchain::isKnownCompiler(compiler);
}


std::string Target::buildToolPath(const std::string &tool) const {
  return buildToolPath(triple, tool);
}

std::string Target::buildToolPath(const AppleTriple &toolTriple,
                                  const std::string &tool) const {
  return execDir + PathDiv + toolTriple.str() + "-" + tool;
}

void Target::setCompilerPath(const CommandLine &commandLine) {
  if (isGCC()) {
    compilerPath = buildToolPath("base-" + compilerName);
    compilerArgv0 = triple.str() + "-" + compilerName;
  } else {
    // Clang and unknown compilers are looked up in PATH.
    if (!commandLine.compilerPath.empty()) {
      compilerPath = commandLine.compilerPath + "/" + compilerName;
      compilerArgv0 = compilerName;
    } else {
      compilerPath = findExecutableInPath(compilerName, true, ignoreCCACHE);

      if (compilerPath.empty())
        compilerPath = compilerName;

      compilerArgv0 += compilerName;
    }
  }
}

bool Target::findClangIntrinsicHeadersAndVersion(
    const CommandLine &commandLine, std::string &path) {
  assert(isClang());

  auto warnHeadersNotFound = [](const std::string &reason) {
    warn << "cannot find clang intrinsic headers or determine the clang "
            "version: " << reason << warn.endl();
    return false;
  };

  auto warnVersionNotFound = [](const std::string &reason) {
    warn << "cannot determine the clang version: " << reason << warn.endl();
  };

  if (compilerPath.empty())
    return warnHeadersNotFound("compiler path is empty");

  static constexpr const char *IntrinHeader = "xmmintrin.h";

  std::string clangBinDir = compilerPath;
  stripFileName(clangBinDir);

  // Every successful lookup ends here.
  auto found = [&](const std::string &intrinDir, const ClangVersion &cv) {
    path = intrinDir;
    clangVersion = cv;
    return true;
  };

  // Returns <dir>/include or <dir>, whichever contains xmmintrin.h, or an
  // empty string.
  auto findHeaderDir = [](const std::string &dir) -> std::string {
    for (const std::string &d : { dir + "/include", dir }) {
      if (fileExists(d + "/" + IntrinHeader))
        return d;
    }

    return std::string();
  };

  // Looks for <dir>/<version>/include/xmmintrin.h or
  // <dir>/<version>/xmmintrin.h; the highest version wins.
  auto tryDir = [&](const std::string &dir) {
    ClangVersion bestVersion;
    std::string bestPath;

    for (const std::string &file : listFiles(dir)) {
      if (file[0] == '.' || !dirExists(dir + "/" + file))
        continue;

      const ClangVersion cv = parseClangVersionFromDirName(file.c_str());

      if (cv == ClangVersion())
        continue;

      const std::string intrinDir = findHeaderDir(dir + "/" + file);

      if (!intrinDir.empty() && cv > bestVersion) {
        bestVersion = cv;
        bestPath = intrinDir;
      }
    }

    if (bestVersion == ClangVersion())
      return false;

    return found(bestPath, bestVersion);
  };

  std::vector<std::string> dirs;

  // -foc-intrinsic-path is an explicit choice, so it is checked first. It
  // has always been appended to the clang bin directory as it is; that
  // stays, and an absolute path or a relative path without a leading '/'
  // is tried as well.
  const std::string &intrinsicPath = commandLine.intrinsicPath;

  if (!intrinsicPath.empty()) {
    dirs.push_back(clangBinDir + intrinsicPath);

    if (intrinsicPath[0] == '/')
      dirs.push_back(intrinsicPath);
    else
      dirs.push_back(clangBinDir + "/" + intrinsicPath);
  }

  dirs.push_back(clangBinDir + "/../lib/clang");

#ifdef __linux__
#ifdef __x86_64__
  // opensuse uses lib64 instead of lib on x86_64
  dirs.push_back(clangBinDir + "/../lib64/clang");
  // Fedora installs clang into /usr/lib64/llvm*
  dirs.push_back(clangBinDir + "/../../../lib/clang/");
  // Gentoo installs clang into /usr/lib/llvm/version
  dirs.push_back(clangBinDir + "/../../../clang/");
#elif __i386__
  dirs.push_back(clangBinDir + "/../lib32/clang");
#endif
#endif

  dirs.push_back(clangBinDir + "/../include/clang");
  dirs.push_back(clangBinDir + "/usr/include/clang");

  // OSXCROSS_FIND_INTRINSICS_VIA_PRINT_RESOURCE_DIR skips the guesses and
  // goes straight to the last resort below (for tests).
  const bool forceResourceDir =
      getenv("OSXCROSS_FIND_INTRINSICS_VIA_PRINT_RESOURCE_DIR") != nullptr;

  if (!forceResourceDir) {
    for (const std::string &dir : dirs) {
      if (tryDir(dir))
        return true;
    }
  }

  // Last resort: ask the compiler for its resource directory. This covers
  // layouts the guesses above do not know, e.g. NixOS, where bin/clang is a
  // wrapper script in a different store path than the headers. It is only
  // the last resort because it starts clang as a separate process (twice if
  // the version has to come from --version), which is much slower than
  // looking at a few directories, and this runs on every wrapper call.
  if (getDebugLevel() > 0) {
    dbg << (forceResourceDir
                ? "OSXCROSS_FIND_INTRINSICS_VIA_PRINT_RESOURCE_DIR is set"
                : "clang intrinsic headers not found in the known directories; "
                  "clang version could not be determined from them")
        << "; asking '" << compilerPath << " -print-resource-dir'"
        << dbg.endl();
  }

  std::string resourceDir;

  if (!process::getProgramOutput({compilerPath, "-print-resource-dir"},
                                 resourceDir))
    return warnHeadersNotFound("'" + compilerPath +
                               " -print-resource-dir' failed");

  while (!resourceDir.empty() &&
         (resourceDir.back() == '\n' || resourceDir.back() == '\r'))
    resourceDir.pop_back();

  if (resourceDir.empty())
    return warnHeadersNotFound("'" + compilerPath +
                               " -print-resource-dir' returned an empty "
                               "resource directory");

  const std::string intrinDir = findHeaderDir(resourceDir);

  if (intrinDir.empty())
    return warnHeadersNotFound("resource directory '" + resourceDir +
                               "' returned by '" + compilerPath +
                               " -print-resource-dir' contains no "
                               "intrinsic headers");

  // The resource directory is usually <prefix>/lib/clang/<version>.
  ClangVersion cv = parseClangVersionFromDirName(getFileName(resourceDir));

  if (cv == ClangVersion()) {
    // No version in the path (NixOS: .../resource-root), so parse
    // "... clang version X.Y.Z ..." or "Apple LLVM version X.Y.Z" from
    // --version. -dumpversion is not used because Clang < 14 prints 4.2.1.
    static const char *const Needles[] = {
      "clang version ", "Apple LLVM version "
    };
    std::string version;

    if (!process::getProgramOutput({compilerPath, "--version"}, version)) {
      warnVersionNotFound("'" + compilerPath + " --version' failed");
    } else {
      for (const char *needle : Needles) {
        const size_t pos = version.find(needle);

        if (pos != std::string::npos) {
          cv = parseClangVersion(version.c_str() + pos + strlen(needle));
          if (cv != ClangVersion())
            break;
        }
      }

      if (cv == ClangVersion())
        warnVersionNotFound("unrecognized output from '" + compilerPath +
                            " --version'");
    }
  }

  return found(intrinDir, cv);
}

// The OSXCross target directory, where ./build_gcc.sh installs GCC.
std::string Target::gccInstallDir() const {
  return execDir + "/..";
}

// Sets gccTriple and gccVersionDir to the GCC that ./build_gcc.sh installed
// for arch. Its triple is the one GCC was built for, not the one of the
// tool: x86_64-apple-darwin27-clang++-gstdc++ -arch arm64 uses
// aarch64-apple-darwin27. The highest installed version wins. Returns false
// if there is none for arch.
bool Target::findGCCInstallation(Arch arch) {
  const char *gccArch = getGCCInstallArchName(arch);

  if (!gccArch)
    return false;

  const std::string installTriple =
      std::string(gccArch) + "-" + triple.vendor + "-" + triple.os;

  // The directory name is kept as it is, since it cannot be rebuilt from
  // the version: "16" and "16.0.0" are the same version.
  std::vector<std::pair<GCCVersion, std::string>> v;

  const std::string headerDir =
      gccInstallDir() + "/" + installTriple + "/include/c++";

  for (const std::string &entry : listFiles(headerDir)) {
    if (entry[0] != '.')
      v.push_back(std::make_pair(parseGCCVersion(entry.c_str()), entry));
  }

  if (v.empty())
    return false;

  std::sort(v.begin(), v.end());
  gccTriple = installTriple;
  gccVersionDir = v.back().second;
  return true;
}

// The directory of libgcc and libemutls_w of the GCC found by
// findGCCInstallation(). The i386 libraries are a multilib of the x86_64 GCC
// installation.
std::string Target::gccLibDir(Arch arch) const {
  return gccInstallDir() + "/lib/gcc/" + gccTriple + "/" + gccVersionDir +
         (arch == Arch::I386 ? "/i386" : "");
}

// The directory of libstdc++ and libsupc++ of the GCC found by
// findGCCInstallation().
std::string Target::gccLibstdcxxDir(Arch arch) const {
  return gccInstallDir() + "/" + gccTriple + "/lib" +
         (arch == Arch::I386 ? "/i386" : "");
}

// Links the libstdc++ and libgcc installed by ./build_gcc.sh (clang++-gstdc++)
// instead of the default libraries:
//
//   <gccInstallDir>/<gccTriple>/lib[/i386]                libstdc++, libsupc++
//   <gccInstallDir>/lib/gcc/<gccTriple>/<version>[/i386]  libgcc, libemutls_w
//
// The i386 libraries are a multilib of the x86_64 GCC installation.
void Target::addGCCRuntimeLibs(Arch arch) {
  assert(cxxStdlib == CXXStdlib::GCC_LIBSTDCXX);
  assert(!gccVersionDir.empty()); // findGCCInstallation() succeeded

  const std::string libgccDir = gccLibDir(arch);
  const std::string libstdcxxDir = gccLibstdcxxDir(arch);
  const bool dynamic = !useStaticGCCRuntime();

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

  addLib(libstdcxxDir, "stdc++");
  addLib(libstdcxxDir, "supc++");
  addLib(libgccDir, "gcc");
  // Fix #484: use the system unwinder with modern Darwin GCC runtimes.
  // https://github.com/tpoechtrager/osxcross/issues/484
  // Older GCC installations do not provide the weak emulated-TLS archive.
  const bool useSystemUnwinder = fileExists(libgccDir + "/libemutls_w.a");
  if (useSystemUnwinder) {
    addLib(libgccDir, "emutls_w");
    // Heap trampoline support is not present in every GCC version.
    if (fileExists(libgccDir + "/libheapt_w.a"))
      addLib(libgccDir, "heapt_w");
  } else {
    addLib(libgccDir, "gcc_eh");
  }

  args.push_back("-lc");

  // Fix #484: Clang can emit compact-unwind-only frames.
  // Preserve them for the system unwinder; the legacy GCC unwinder needs
  // DWARF instead. ld64.lld does not implement -no_compact_unwind.
  if (!useSystemUnwinder && !buildFlavor.isLLVM())
    args.push_back("-Wl,-no_compact_unwind");

  addMaybeUnusedWrapperArgs(args);
}

bool Target::useStaticGCCRuntime() {
  // The variable does not change while the wrapper runs, so read it once.
  static const bool UseStatic = !getenv("OSXCROSS_GCC_NO_STATIC_RUNTIME");
  return UseStatic;
}

void Target::addWrapperArg(const std::string &arg) {
  wrapperArgs.push_back(arg);
}

void Target::addWrapperArgs(const StringVector &args) {
  wrapperArgs.insert(wrapperArgs.end(), args.begin(), args.end());
}

void Target::addWrapperArgForEachArch(const StringVector &args) {
  assert(args.size() == archs.size() && !args.empty());

  // If all values are equal, the option is passed once. This is always the
  // case with GCC and with a single architecture.
  if (std::equal(args.begin() + 1, args.end(), args.begin())) {
    addWrapperArg(args[0]);
    return;
  }

  for (size_t i = 0; i < archs.size(); ++i)
    addWrapperArgs({std::string("-Xarch_") + getArchName(archs[i].arch),
                    args[i]});
}

// Adds args to dest as options that the compiler may not use, for example
// -nostdinc++ when only linking. Clang warns about an unused option, which
// -Werror makes an error, but not about the user's unused options if these are
// the only ones that it ignores: Clang 14 added --start-no-unused-arguments
// and --end-no-unused-arguments for that. The options stay together, so an
// option with a separate value belongs in one call. GCC does not warn. Clang
// before 14 gets -Qunused-arguments once, which hides the unused options of
// the user as well.
void Target::addMaybeUnusedArgs(StringVector &dest, const std::string *first,
                                const std::string *last) {
  if (first == last)
    return;

  if (isClang() && clangVersion >= ClangVersion(14, 0)) {
    dest.push_back("--start-no-unused-arguments");
    dest.insert(dest.end(), first, last);
    dest.push_back("--end-no-unused-arguments");
    return;
  }

  dest.insert(dest.end(), first, last);

  // It applies to the whole command line, so once is enough.
  if (isClang() && !qUnusedAdded) {
    dest.push_back("-Qunused-arguments");
    qUnusedAdded = true;
  }
}

void Target::addMaybeUnusedArgs(StringVector &dest, const StringVector &args) {
  addMaybeUnusedArgs(dest, args.data(), args.data() + args.size());
}

void Target::addMaybeUnusedWrapperArgs(const StringVector &args) {
  addMaybeUnusedArgs(wrapperArgs, args);
}

void Target::addMaybeUnusedWrapperArg(const std::string &arg) {
  addMaybeUnusedArgs(wrapperArgs, &arg, &arg + 1);
}

bool Target::buildCompilerCommand(const CommandLine &commandLine) {
  //
  // Architectures, SDK, triple and compiler
  //

  cxxStdlib = commandLine.cxxStdlib;

  // The deployment targets are set below.
  for (const Arch arch : commandLine.archs)
    archs.push_back({arch, OSVersion()});

  if (archs.empty()) {
    // Without -arch, the triple of the user gives the architecture, and
    // -m32 and -m64 change it, as with Clang and GCC.
    if (commandLine.hasUserTriple())
      triple.arch = commandLine.userTriple.arch;

    if (commandLine.mArchBits) {
      const Arch arch = applyArchBits(triple.arch, commandLine.mArchBits);

      if (arch == Arch::UNKNOWN_ARCH) {
        err << "'-m" << commandLine.mArchBits << "' is not supported for '"
            << getArchName(triple.arch) << "': macOS has no 32-bit ARM"
            << err.endl();
        return false;
      }

      // GCC for arm64 does not know -m64; the wrapper accepts it as Clang
      // does.
      if (isGCC() && commandLine.mArchBits == 64 && arch == Arch::ARM64)
        warnExtension("'-m64' for 'arm64'");

      triple.arch = arch;
    }

    archs.push_back({triple.arch, OSVersion()});
  } else if (isGCC()) {
    // GCC builds for one architecture: the last -arch counts.
    const Arch arch = archs.back().arch;

    if (archs.size() > 1)
      warn << "gcc can compile for one architecture only: using the last "
           << "'-arch " << getArchName(arch) << "'" << warn.endl();

    // With -arch, -m32 and -m64 have no effect. GCC's driver warns about
    // the conflict, but never sees the options, so the wrapper does.
    if (commandLine.mArchBits &&
        applyArchBits(arch, commandLine.mArchBits) != arch)
      warn << "'-m" << commandLine.mArchBits << "' conflicts with '-arch "
           << getArchName(arch) << "' ('-m" << commandLine.mArchBits
           << "' ignored)" << warn.endl();

    triple.arch = arch;
    archs.assign(1, {arch, OSVersion()});
  }

  // commonTarget is the deployment target of the architectures that no
  // -mmacosx-version-min or -mtargetos= applies to. It is the version of a
  // macos<version> or macosx<version> triple of the user, else
  // MACOSX_DEPLOYMENT_TARGET, else the macOS version of a darwin<version>
  // triple, else the default of the build (below). Clang would take 10.4 for
  // a macos triple without a version.
  const OSVersion &tripleVersion = commandLine.userTriple.osVersion;
  const bool darwinTriple = startsWith(commandLine.userTriple.os, "darwin");
  const bool macosTripleVersion =
      commandLine.hasUserTriple() && tripleVersion.num() && !darwinTriple;
  OSVersion commonTarget = macosTripleVersion ? tripleVersion : OSVersion();

  // The compiler must not see the variable, as it would read it itself.
  if (char *p = getenv("MACOSX_DEPLOYMENT_TARGET")) {
    if (!commonTarget.num())
      commonTarget = parseOSVersion(p);

    unsetenv("MACOSX_DEPLOYMENT_TARGET");
  }

  if (commandLine.hasUserTriple() && darwinTriple && !commonTarget.num())
    commonTarget = tripleVersion;

  if (!checkArchsAreSupported())
    return false;

  if (!isKnownCompiler())
    warn << "unknown compiler '" << compilerName << "'" << warn.endl();

  if (!determineSDK(compilerSDKSources({{"-isysroot", commandLine.isysroot},
                                        {"--sysroot", commandLine.sysroot}})))
    return false;

  // The checks below compare against the SDK version; with an unknown one
  // (0.0) they would fail with misleading messages.
  if (!sdk.version.num()) {
    err << "cannot determine the version of the macOS SDK '" << sdk.path
        << "' (neither SDKSettings.json, SDKSettings.plist nor the "
        << "directory name has one)"
        << err.endl();
    return false;
  }

  setCompilerPath(commandLine);

  if (!checkSDKSupportsArchs())
    return false;

  //
  // Deployment target (-mmacosx-version-min)
  //

  if (!commonTarget.num()) {
    // The default of the build (-DOSXCROSS_DEFAULT_DEPLOYMENT_TARGET=XX). It
    // is raised to what the C++ library needs and, for GCC and other
    // compilers, to what the architectures need. For Clang, the target of
    // each architecture is raised in resolveDeploymentTargets().
    commonTarget = getDefaultDeploymentTarget();

    if (!isClang()) {
      // Default to >= 11.0 for arm64 and >= 10.8 for x86_64h
      for (const ArchTarget &archTarget : archs)
        commonTarget = std::max(commonTarget,
                                getMinDeploymentTargetForArch(archTarget.arch));
    }

    if (cxxStdlib == CXXStdlib::LIBCXX) {
      // Default to >= 10.7 for libc++
      commonTarget = std::max(commonTarget, OSVersion(10, 7));
    }
  }

  // The libstdc++ of ./build_gcc.sh is built for one architecture, so only
  // the first one is passed to Clang.
  if (isClang() && cxxStdlib == CXXStdlib::GCC_LIBSTDCXX && archs.size() > 1) {
    warn << "the libstdc++ of ./build_gcc.sh supports one architecture "
            "only; using '" << getArchName(archs[0].arch) << "'"
         << warn.endl();
    archs.resize(1);
  }

  if (!resolveDeploymentTargets(commandLine, commonTarget))
    return false;

  // The SDK maximum is checked against the highest target, so that the SDK
  // supports the target of every architecture. The other checks below use
  // the lowest target, as the C++ library must work on every architecture.
  const OSVersion highestTarget = highestDeploymentTarget();
  const OSVersion lowestTarget = lowestDeploymentTarget();

  if (highestTarget > sdk.maxDeploymentTarget) {
    err << "deployment target " << highestTarget.displayStr()
        << " is above the SDK maximum " << sdk.maxDeploymentTarget.displayStr()
        << err.endl();
    return false;
  }

  if (getenv("OSXCROSS_CHECK_MIN_DEPLOYMENT_TARGET")) {
    if (!sdk.minDeploymentTarget.num()) {
      warn << "OSXCROSS_CHECK_MIN_DEPLOYMENT_TARGET is set, but the SDK does "
           << "not state a minimum deployment target" << warn.endl();
    } else if (lowestTarget < sdk.minDeploymentTarget) {
      err << "deployment target " << lowestTarget.displayStr()
          << " is below the SDK minimum "
          << sdk.minDeploymentTarget.displayStr() << err.endl();
      return false;
    }
  }

  //
  // C++ standard library
  //

  // The wrapper chooses the C++ library for Clang and GCC only. For another
  // compiler it adds neither -stdlib= nor C++ header directories.
  if (isClang() || isGCC()) {
    // GCC brings its own libstdc++, the one that ./build_gcc.sh installed.
    if (isGCC() && cxxStdlib == CXXStdlib::GCC_LIBSTDCXX)
      cxxStdlib = CXXStdlib::LIBSTDCXX;

    if (cxxStdlib == CXXStdlib::UNSET) {
      cxxStdlib = libCXXIsDefaultCXXLib() ? CXXStdlib::LIBCXX
                                          : CXXStdlib::LIBSTDCXX;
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

    if (sdk.version >= OSVersion(10, 14) && cxxStdlib == CXXStdlib::LIBSTDCXX &&
        isClang()) {
      err << "macOS SDK '>= 10.14' does not support libstdc++ anymore"
          << err.endl();
      return false;
    }
  }

  //
  // C++ standard library headers
  //
  // They are added as -isystem <cxxHeaderPath> and, for each entry of
  // cxxHeaderSubDirs, as -isystem <cxxHeaderPath>/<subdir>. cxxHeaderPath
  // stays empty if the compiler finds them itself (GCC with libstdc++).
  // The compiler adds none with these options, so the wrapper does not either,
  // and they need not exist then.
  //

  const bool addCXXHeaders = !commandLine.noStdinc &&
                             !commandLine.noStdlibinc &&
                             !commandLine.noStdincCXX;
  std::string cxxHeaderPath;
  StringVector cxxHeaderSubDirs;

  if (isClang() || isGCC()) {
    switch (cxxStdlib) {
    case CXXStdlib::LIBCXX: {
      cxxHeaderPath = sdk.path + "/usr/include/c++/v1";
      if (addCXXHeaders && !dirExists(cxxHeaderPath)) {
        err << "cannot find " << getCXXStdlibString(cxxStdlib) << " headers"
            << err.endl();
        return false;
      }
      break;
    }
    case CXXStdlib::LIBSTDCXX:
    case CXXStdlib::GCC_LIBSTDCXX: {
      // GCC brings its own libstdc++ headers.
      if (isGCC())
        break;

      if (cxxStdlib == CXXStdlib::GCC_LIBSTDCXX) {
        // It is built for one architecture, archs[0] (see above).
        if (!findGCCInstallation(archs[0].arch)) {
          err << "the libstdc++ of ./build_gcc.sh is not installed for '"
              << getArchName(archs[0].arch) << "'" << err.endl();
          return false;
        }

        cxxHeaderPath = gccInstallDir() + "/" + gccTriple +
                        "/include/c++/" + gccVersionDir;
        cxxHeaderSubDirs.push_back(gccTriple);
      } else {
        // Use SDK libs
        if (sdk.version <= OSVersion(10, 5))
          cxxHeaderPath = sdk.path + "/usr/include/c++/4.0.0";
        else
          cxxHeaderPath = sdk.path + "/usr/include/c++/4.2.1";

        // The directory with the headers of the architecture (SDK 10.6:
        // i686-apple-darwin10 and its subdirectory x86_64) is not added:
        // Clang knows these names and chooses by the architecture of each
        // compile, which a name made from the tool and its Darwin version
        // cannot.
      }

      cxxHeaderSubDirs.push_back("backward");

      if (addCXXHeaders && !dirExists(cxxHeaderPath)) {
        err << "cannot find " << getCXXStdlibString(cxxStdlib) << " headers"
            << err.endl();
        return false;
      }

      break;
    }
    case CXXStdlib::UNSET:
      abort();
    }
  }

  //
  // Compiler arguments
  //
  // wrapperArgs come first, the user's arguments (commandLine.userArgs)
  // follow them, so the user can override most of what is set here.
  //

  addWrapperArg(compilerArgv0);

  std::string clangIntrinsicPath;

  if (isClang()) {
    addWrapperArgs({"-target", triple.str()});

    const char *linkerVersion = getLinkerVersion();

    // -mlinker-version= is only relevant for ld64.
    if (!buildFlavor.isLLVM() && linkerVersion && linkerVersion[0])
      addWrapperArg(std::string("-mlinker-version=") + linkerVersion);

    if (findClangIntrinsicHeadersAndVersion(commandLine, clangIntrinsicPath)) {
      // The resource-directory lookup warns when the version is unknown.
      if (haveArch(Arch::X86_64H) && clangVersion != ClangVersion() &&
          clangVersion < ClangVersion(3, 5)) {
        err << "'" << getArchName(Arch::X86_64H) << "' requires clang 3.5 "
            << "(or later)" << err.endl();
        return false;
      }
    }

    addWrapperArgs({"-isysroot", sdk.path});

    if (isCXX()) {
      // Clang knows the libstdc++ of ./build_gcc.sh as libstdc++.
      const CXXStdlib clangCXXStdlib = cxxStdlib == CXXStdlib::GCC_LIBSTDCXX
                                           ? CXXStdlib::LIBSTDCXX
                                           : cxxStdlib;
      const std::string stdlibOption =
          std::string("-stdlib=") + getCXXStdlibString(clangCXXStdlib);

      // The libraries of the libstdc++ of ./build_gcc.sh are linked by name,
      // so Clang does not use -stdlib= for the link.
      if (cxxStdlib == CXXStdlib::GCC_LIBSTDCXX)
        addMaybeUnusedWrapperArg(stdlibOption);
      else
        addWrapperArg(stdlibOption);

      if (cxxStdlib == CXXStdlib::LIBCXX ||
          cxxStdlib == CXXStdlib::GCC_LIBSTDCXX) {
        // The C++ headers are added with -isystem below. -nostdinc++ is
        // unused when linking.
        addMaybeUnusedWrapperArg("-nostdinc++");
      }

      if (cxxStdlib == CXXStdlib::GCC_LIBSTDCXX) {
        // Match the TLS ABI of the libstdc++ built by build_gcc.sh.
        // User arguments follow wrapperArgs, so -fno-emulated-tls can
        // override this.
        addWrapperArg("-femulated-tls");

        // Use libs from './build_gcc.sh' installation
        if (!commandLine.isGCH())
          addGCCRuntimeLibs(archs[0].arch);
      }
    }
  } else if (isGCC()) {
    // The SDK determined above, as for clang; without it, GCC would use its
    // built-in sysroot, the installed SDK.
    addWrapperArgs({"-isysroot", sdk.path});

    if (isCXX() && cxxStdlib == CXXStdlib::LIBCXX) {
      addWrapperArg("-nostdinc++");

      // GCC is always the one installed by ./build_gcc.sh.
      if (!findGCCInstallation(triple.arch)) {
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
          if (fileExists(gccLibDir(triple.arch) + "/libemutls_w.a"))
            addWrapperArg("-lemutls_w");

          addWrapperArg("-lgcc");
        }

        if (sdk.version <= OSVersion(10, 13)) {
          // SDK 10.14 does not have -lgcc_s anymore
          addWrapperArg("-lgcc_s.10.5");
        }
      }
    } else if (cxxStdlib != CXXStdlib::LIBCXX && !commandLine.isGCH() &&
               useStaticGCCRuntime()) {
      addWrapperArg("-static-libgcc");
      addWrapperArg("-static-libstdc++");
    }

    if (!buildFlavor.isLLVM() && !commandLine.isGCH())
      addWrapperArg("-Wl,-no_compact_unwind");
  }

  if (addCXXHeaders && !cxxHeaderPath.empty()) {
    addWrapperArgs({"-isystem", cxxHeaderPath});

    for (auto &subDir : cxxHeaderSubDirs)
      addWrapperArgs({"-isystem", cxxHeaderPath + "/" + subDir});
  }

  // The MacPorts directories come after the user's arguments (instead of in
  // wrapperArgs), so the user's -I / -L / -F is preferred.
  StringVector macPortsArgs;

  if (getenv("OSXCROSS_MP_INC")) {
    std::string macPortsIncludeDir;
    std::string macPortsLibraryDir;
    std::string macPortsFrameworksDir;

    if (getMacPortsIncludeDir(macPortsIncludeDir)) {
      // The options are unused in some modes, for example -L when only
      // compiling.
      StringVector dirs = {"-isystem", macPortsIncludeDir};

      if (getMacPortsLibDir(macPortsLibraryDir)) {
        dirs.push_back("-L");
        dirs.push_back(macPortsLibraryDir);
      }

      if (getMacPortsFrameworksDir(macPortsFrameworksDir)) {
        dirs.push_back("-iframework");
        dirs.push_back(macPortsFrameworksDir);
      }

      addMaybeUnusedArgs(macPortsArgs, dirs);
    }
  }

  // Add clang's intrinsic headers, unless the user turns them off or chooses
  // them with -resource-dir.
  if (isClang() && !clangIntrinsicPath.empty()) {
    if (commandLine.noStdinc || commandLine.noBuiltininc ||
        commandLine.resourceDirGiven) {
      if (getDebugLevel() > 0)
        dbg << "clang's intrinsic headers not added (-resource-dir, "
            << "-nostdinc or -nobuiltininc given)" << dbg.endl();
    } else {
      addWrapperArgs({"-isystem", clangIntrinsicPath});
    }
  }

  StringVector versionMinArgs;
  bool outdatedClangWarned = false;

  for (const ArchTarget &archTarget : archs) {
    const OSVersion &target = archTarget.deploymentTarget;
    std::string versionMin = target.str();

    if (isClang() && clangVersion < ClangVersion(11, 0) &&
        target >= OSVersion(11, 0)) {
      // Clang <= 10 can't parse -mmacosx-version-min=11.x
      if (!outdatedClangWarned)
        warn << "your clang installation is outdated and can't parse "
                "'-mmacosx-version-min=" << target.shortStr() << "'. "
             << "setting it to 10.16." << warn.endl();

      outdatedClangWarned = true;
      versionMin = "10.16";
    }

    versionMinArgs.push_back("-mmacosx-version-min=" + versionMin);
  }

  addWrapperArgForEachArch(versionMinArgs);

  for (const ArchTarget &archTarget : archs) {
    const Arch arch = archTarget.arch;

    if (isGCC()) {
      // arm64 needs neither -m32 nor -m64.
      if (arch != Arch::ARM64)
        addWrapperArg(arch == Arch::I386 ? "-m32" : "-m64");
    } else if (isClang()) {
      addWrapperArgs({"-arch", getArchName(arch)});
    }
  }

#ifdef __ANDROID__
  // Workaround for Termux
  std::string ldSysRoot = "-Wl,-syslibroot,";
  ldSysRoot += sdk.path;
  addWrapperArg(ldSysRoot);
#endif

  if (isClang()) {
    // Link with ld64.lld. Not if nothing is linked. The option is unused when
    // a header is compiled, which the wrapper does not always see (a lone .h
    // file without -x).
    if (buildFlavor.isLLVM() && commandLine.linking)
      addMaybeUnusedWrapperArg("-fuse-ld=lld");

    if (getenv("OSXCROSS_PRETEND_TO_BE_APPLE_CLANG")) {
      addWrapperArg("-D__apple_build_version__=1");
    }

    if (sdk.version >= OSVersion(14, 0) && clangVersion < ClangVersion(17, 0)) {
      // MacOS 14 SDK uses __ENVIRONMENT_OS_VERSION_MIN_REQUIRED__ in
      // AvailabilityInternal.h. Clang writes the value in four digits
      // before 10.10 (1090 for 10.9) and in six from 10.10 on (120000).
      StringVector macroArgs;

      for (const ArchTarget &archTarget : archs) {
        const OSVersion &v = archTarget.deploymentTarget;
        const int value = v < OSVersion(10, 10)
                              ? v.major * 100 + v.minor * 10 + v.patch
                              : v.num();

        macroArgs.push_back("-D__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__=" +
                            std::to_string(value));
      }

      addWrapperArgForEachArch(macroArgs);
    }
    if (clangVersion >= ClangVersion(3, 8)) {
      //
      // Silence:
      // warning: libLTO.dylib relative to clang installed dir not found;
      //          using 'ld' default search path instead
      //
      // '-flto' will of course work nevertheless, it's just a buggy
      // cross-compilation warning.
      //
      // User arguments follow wrapperArgs, so -Wliblto can override this
      // default.
      addWrapperArg("-Wno-liblto");
    }
  } else if (isGCC()) {
    // The arguments after wrapperArgs.
    const StringVector &userArgs = commandLine.userArgs;
    const size_t numArgs = userArgs.size() + macPortsArgs.size();

    if (!numArgs || (numArgs == 1 && userArgs[0] == "-v")) {
      // Without arguments, or with only -v, GCC prints its usage or its
      // version. The arguments of the wrapper contain input files, such as
      // the static libgcc.a, so GCC would link them and fail with an
      // undefined _main (#135). Keep only the program name then.
      wrapperArgs.resize(1);
    }
  }

  //
  // Legacy deployment targets and the environment of the invoked tools
  //

  if (lowestTarget < OSVersion(10, 6) &&
      !getenv("OSXCROSS_NO_10_5_DEPRECATION_WARNING")) {
    warn << "deployment targets below macOS 10.6 are unsupported; "
            "the resulting binaries may not work"
         << warn.endl();

    if (!buildFlavor.isLLVM()) {
      note << "the linker may abort with an assertion for these targets"
           << note.endl();
    }

    info << "use the 'osxcross-1.1' branch for older targets" << info.endl();
  }

  // GCC or Clang with the libstdc++ of ./build_gcc.sh: GCC's libstdc++ is
  // used.
  const bool isGCCLibstdcxx =
      isGCC() || (isClang() && cxxStdlib == CXXStdlib::GCC_LIBSTDCXX);

  if (buildFlavor.isLLVM() && isGCC()) {
    // The LLVM as wrapper needs GCC's selected deployment target and SDK.
    setenv("OSXCROSS_AS_TARGET_VERSION",
           archs[0].deploymentTarget.str().c_str(), 1);
    passSDKToChildProcesses();
  } else if (isGCCLibstdcxx) {
    // Silence 'operator new[]' warning in ld64.
    setenv("OSXCROSS_GCC_LIBSTDCXX", "1", 1);
  }

  compilerArgs = wrapperArgs;
  compilerArgs.insert(compilerArgs.end(), commandLine.userArgs.begin(),
                      commandLine.userArgs.end());
  compilerArgs.insert(compilerArgs.end(), macPortsArgs.begin(),
                      macPortsArgs.end());
  return true;
}
} // namespace target
} // namespace driver

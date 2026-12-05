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
#include <initializer_list>
#include <string>
#include <vector>

#include "tools/tools.h"
#include "driver/commandopts.h"
#include "driver/target/target.h"

namespace driver {
namespace target {

Target::Target()
    : qUnusedAdded(), compiler(getDefaultCompilerIdentifier()),
      compilerName(getDefaultCompilerName()), cxxStdlib(CXXStdlib::UNSET) {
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

  if (!resolveArchs(commandLine))
    return false;

  OSVersion commonTarget = commonDeploymentTarget(commandLine);

  if (!checkArchsAreSupported())
    return false;

  if (!isKnownCompiler())
    warn << "unknown compiler '" << compilerName << "'" << warn.endl();

  if (!determineSDK(compilerSDKSources({{"-isysroot", commandLine.isysroot},
                                        {"--sysroot", commandLine.sysroot}})))
    return false;

  if (!checkSDKVersion())
    return false;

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

  if (!checkSDKSupportsDeploymentTargets())
    return false;

  // The checks below use the lowest target, as the C++ library must work on
  // every architecture.
  const OSVersion lowestTarget = lowestDeploymentTarget();

  //
  // C++ standard library
  //

  // The wrapper chooses the C++ library for Clang and GCC only. For another
  // compiler it adds neither -stdlib= nor C++ header directories.
  if (isClang() || isGCC()) {
    if (!chooseCXXStdlib(lowestTarget))
      return false;

    if (!setCXXHeaderPath(commandLine))
      return false;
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
    addCXXStdlibArgs(commandLine);
  } else if (isGCC()) {
    // The SDK determined above, as for clang; without it, GCC would use its
    // built-in sysroot, the installed SDK.
    addWrapperArgs({"-isysroot", sdk.path});

    if (!addCXXStdlibArgs(commandLine))
      return false;

    if (!buildFlavor.isLLVM() && !commandLine.isGCH())
      addWrapperArg("-Wl,-no_compact_unwind");
  }

  // The C++ headers come right before the intrinsic headers of Clang.
  addCXXHeaderArgs();

  // The MacPorts directories come after the user's arguments (instead of in
  // wrapperArgs), so the user's -I / -L / -F is preferred.
  StringVector macPortsArgs;
  addMacPortsArgs(macPortsArgs);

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

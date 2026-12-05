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

#ifndef OSXCROSS_WRAPPER_DRIVER_TARGET_TARGET_H
#define OSXCROSS_WRAPPER_DRIVER_TARGET_TARGET_H

#include <string>
#include <vector>

#include "tools/tools.h"
#include "tools/build-config.h"
#include "tools/toolchain.h"
#include "tools/sdk.h"

namespace driver {
namespace commandopts {
struct CommandLine;
} // namespace commandopts
} // namespace driver

namespace driver {
namespace target {

using commandopts::CommandLine;

using namespace tools;
using namespace buildconfig;
using namespace toolchain;
using namespace sdk;

//
// Architecture and its deployment target
//

struct ArchTarget {
  Arch arch;
  OSVersion deploymentTarget;
};

//
// Target
//
// The methods of Target are defined in target.cpp and in the files
// target-<part>.cpp next to it. The struct has a section for each of these
// files, in the order of the files. A section lists the methods in the order
// of their definitions, then the members of its part.
//

struct Target {
  //
  // target.cpp: the command of the compiler
  //

  Target();

  // Add arguments for the compiler, before the user's arguments.
  void addWrapperArg(const std::string &arg);
  void addWrapperArgs(const StringVector &args);
  // Adds the option args[i] for each architecture archs[i]. Different
  // values are passed with -Xarch_<arch>, so that each one applies only to
  // its architecture.
  void addWrapperArgForEachArch(const StringVector &args);

  // Add options that the compiler may not use (for example -nostdinc++ when
  // only linking) without a warning about them, see target.cpp. The options
  // of a call stay together, so an option and its separate value go in one
  // call.
  void addMaybeUnusedArgs(StringVector &dest, const std::string *first,
                          const std::string *last);
  void addMaybeUnusedArgs(StringVector &dest, const StringVector &args);
  void addMaybeUnusedWrapperArgs(const StringVector &args);
  void addMaybeUnusedWrapperArg(const std::string &arg);

  // Resolves the architectures, the deployment target, the SDK, the C++
  // library and the compiler from the tool name (read before) and
  // commandLine, and builds the command of the compiler: compilerPath and
  // compilerArgs. Sets the environment of the compiler, such as SDKROOT, and
  // removes MACOSX_DEPLOYMENT_TARGET from it. Prints an error and returns
  // false if the command cannot be built.
  bool buildCompilerCommand(const CommandLine &commandLine);

  std::string execDir; // directory of the running executable
  // The name the wrapper was called as: x86_64-apple-darwin20.1-gcc, or an
  // alias such as o64-gcc with the default vendor and OS. programName is
  // "gcc"; for a name without a target, such as "xcrun", it is the whole
  // name. resolveArchs() sets the arch to the one of -target, -m32 and -m64
  // without -arch, and for GCC to the last -arch.
  AppleTriple triple;
  StringVector wrapperArgs;  // before the user's arguments; [0] is
                             // compilerArgv0
  StringVector compilerArgs; // wrapperArgs, the user's arguments, then
                             // the MacPorts directories
  bool qUnusedAdded;         // -Qunused-arguments was added (only for
                             // Clang before 14, see addMaybeUnusedArgs())

  //
  // target-compiler.cpp: the compiler and how it is started
  //

  bool isKnownCompiler() const;
  bool isCXXDriver() const;

  // <execDir>/<triple>-<tool>, such as .../x86_64-apple-darwin24.4-clang, for
  // the triple of this call or for another one.
  std::string getToolPath(const std::string &tool) const;
  std::string getToolPath(const AppleTriple &toolTriple,
                          const std::string &tool) const;

  void setCompilerPath(const CommandLine &commandLine);

  Compiler compiler;         // from the tool name
  std::string compilerName;  // clang | gcc
  std::string compilerPath;  // /usr/bin/clang | [...]/target/bin/*-gcc
  std::string compilerArgv0; // clang | *-apple-darwin-gcc

  //
  // target-clang.cpp: Clang, its version and its intrinsic headers
  //

  bool isClang() const;
  // Sets clangResourceDir and clangVersion. It looks for <version>
  // directories with the intrinsic headers in the directory of
  // -foc-intrinsic-path, then next to the compiler, such as
  // <compiler dir>/../lib/clang/23. In the first directory that has one, the
  // highest version wins. Without one, it asks the compiler with
  // -print-resource-dir and, if the directory name has no version, with
  // --version. Prints a warning and returns false if it finds no directory
  // with the intrinsic headers; clangVersion then stays unknown.
  bool findClangVersion(const CommandLine &commandLine);
  // Returns <resourceDir>/include or <resourceDir>, whichever contains the
  // intrinsic headers, or an empty string.
  static std::string findClangIntrinsicHeaders(const std::string &resourceDir);

  ClangVersion clangVersion; // see findClangVersion()
  // The resource directory of Clang, which has the intrinsic headers. Empty
  // if findClangVersion() found none.
  std::string clangResourceDir;

  //
  // target-gcc.cpp: GCC and the GCC that ./build_gcc.sh installs
  //

  bool isGCC() const;

  // <execDir>/.., where ./build_gcc.sh installs GCC. Not relative to the
  // SDK: an SDK given with -isysroot and the like can be anywhere.
  std::string getGCCInstallDir() const;
  bool findGCCInstallation(Arch arch, std::string &installTriple,
                           std::string &versionDir) const;
  std::string getGCCLibDir(Arch arch) const;
  std::string getGCCLibstdcxxDir(Arch arch) const;
  void addGCCRuntimeLibs(Arch arch);

  // The GCC runtime is linked statically, unless the user asks for the shared
  // one.
  static bool useStaticGCCRuntime();

  // Name of the version directory of the GCC installed by ./build_gcc.sh, such
  // as "16.2.1", or "16" if GCC was configured with
  // --with-gcc-major-version-only.
  std::string gccVersionDir;
  // Of the GCC installed by ./build_gcc.sh, as in its directory names:
  // aarch64-apple-darwin24.4 for arm64 (see findGCCInstallation())
  std::string gccTriple;

  //
  // target-archs.cpp: the architectures and their deployment targets
  //

  // Sets archs from -arch, without deployment targets. Without -arch, the
  // triple of -target or of the tool name gives one, which -m32 and -m64
  // can change, and triple.arch is set to it. GCC gets only the last -arch,
  // which also becomes triple.arch. Prints an error and returns false for
  // -m32 with arm64 or arm64e.
  bool resolveArchs(const CommandLine &commandLine);
  // Prints an error and returns false if one of archs is not among the
  // architectures that build.sh set for the compiler.
  bool checkArchsAreSupported();
  bool hasArch(const Arch arch) const;

  // The deployment target of the architectures that no -mmacosx-version-min
  // or -mtargetos= applies to: the version of a macos<version> or
  // macosx<version> triple of the user, else MACOSX_DEPLOYMENT_TARGET, else
  // the macOS version of a darwin<version> triple. 0.0 if there is none;
  // buildCompilerCommand() then takes the default of the build. Clang would
  // take 10.4 for a macos triple without a version. Removes
  // MACOSX_DEPLOYMENT_TARGET from the environment: the compiler must not see
  // the variable, as it would read it itself.
  OSVersion commonDeploymentTarget(const CommandLine &commandLine);
  // The lowest and the highest deployment target of archs.
  OSVersion lowestDeploymentTarget() const;
  OSVersion highestDeploymentTarget() const;

  // Sets the deployment target of each architecture as Clang resolves it for
  // each slice. The version of a macos<version> triple of the user wins over
  // -mmacosx-version-min, with a warning. Otherwise the last
  // -mmacosx-version-min or -mtargetos= that applies to the architecture
  // counts, else commonTarget. Prints an error and returns false if
  // -mtargetos= is combined with -mmacosx-version-min for one architecture
  // or with a macos triple.
  bool resolveDeploymentTargets(const CommandLine &commandLine,
                                const OSVersion &commonTarget);

  // The architectures with their deployment targets, set by
  // resolveArchs() and resolveDeploymentTargets(). They come from -arch.
  // Without -arch, the triple of -target or of the tool name gives one,
  // which -m32 and -m64 can change. GCC gets only the last -arch.
  std::vector<ArchTarget> archs;

  //
  // target-sdk.cpp: the SDK and its checks against the target
  //

  // A source that can give the SDK: a command-line option such as -isysroot
  // or an environment variable such as SDKROOT. resolveSDK() checks the
  // sources in order; the first one that does not skip decides.
  struct SDKSource {
    enum class Use {
      SKIP,        // the source gives nothing, check the next one
      DEFAULT_SDK, // the installed default SDK
      PATH,        // value is the SDK directory
      NAME         // value is the name of an installed SDK: "macosx15.4"
    };

    // Decides what the value of a given source means: skip it, use the
    // default SDK, or use the value as the SDK directory or as the name of
    // an SDK. Without a check, an empty value is skipped and any other value
    // is the SDK directory.
    typedef Use (*Check)(const std::string &value);

    // An environment variable: nullptr, as from getenv(), means not set.
    SDKSource(const char *option, const char *value, Check check = nullptr)
        : option(option), given(value != nullptr), value(value ? value : ""),
          check(check) {}

    // A command-line option: an empty value means it was not given.
    SDKSource(const char *option, const std::string &value,
              Check check = nullptr)
        : option(option), given(!value.empty()), value(value), check(check) {}

    const char *option; // "-isysroot", "-sdk", "SDKROOT", ...: for messages
    bool given;         // false: skipped
    std::string value;
    Check check;
  };

  // The SDK sources of the compiler and the tools around it, in this order:
  // extra (-isysroot and --sysroot of the compiler, -syslibroot of the ld
  // shim), SDKROOT as Apple's clang reads it, OSXCROSS_SDKROOT.
  std::vector<SDKSource>
  compilerSDKSources(std::vector<SDKSource> extra = {}) const;

  // The directory of the installed SDKs: <execDir>/../SDK.
  std::string getInstalledSDKsDir() const;

  // Determine the SDK in use, sdk. The first of sources that gives one wins
  // (see SDKSource), else the default SDK: MacOSX<version>.sdk in
  // getInstalledSDKsDir(), named after the macOS version that belongs to the
  // target. sources come from compilerSDKSources(); xcrun calls this through
  // xcode::resolveSDK(), xcodebuild through xcode::determineSDKFromOption().
  //
  // The values of the SDK come from readSDKInfo(). Prints an error, unless
  // quiet, and returns false if the directory does not exist; sdk is set
  // anyway. If a source gives an SDK name that no installed SDK has, it
  // returns false and sdk is not set.
  bool resolveSDK(const std::vector<SDKSource> &sources, bool quiet = false);

  // Pass the SDK of the last resolveSDK() on to the programs that this
  // process starts. SDKROOT is set to it as an absolute path, because the
  // compiler wrapper, like Apple's clang, ignores a relative one; Apple's
  // tools and build scripts read it as well. OSXCROSS_SDKROOT is removed, so
  // that it cannot override the SDK. Call it only after resolveSDK()
  // succeeded.
  void passSDKToChildProcesses() const;

  // Prints an error and returns false if the version of the SDK is unknown
  // (0.0). The other checks compare against it and would fail with
  // misleading messages.
  bool checkSDKVersion() const;
  // Prints an error and returns false if the SDK is too old or, for i386,
  // too new for one of archs.
  bool checkSDKSupportsArchs();
  // Prints an error and returns false if the highest deployment target of
  // archs is above the maximum of the SDK, so that the SDK supports the
  // target of every architecture. With OSXCROSS_CHECK_MIN_DEPLOYMENT_TARGET,
  // the lowest one must not be below the minimum of the SDK either.
  bool checkSDKSupportsDeploymentTargets() const;

  SDKInfo sdk; // the SDK in use

  //
  // target-cxx-stdlib.cpp: the C++ standard library
  //

  // Choice of the library

  // Sets cxxStdlib for Clang and GCC: -stdlib= or the tool name, else the
  // default of the compiler and the SDK. lowestTarget is the lowest
  // deployment target of archs, as the library must work on every
  // architecture. Prints an error and returns false if the SDK or the
  // deployment target does not support the library.
  bool resolveCXXStdlib(const OSVersion &lowestTarget);
  bool isLibCXXDefault() const;
  // Sets cxxHeaderPath and cxxHeaderSubDirs. Prints an error and returns
  // false if the headers are missing.
  bool setCXXHeaderPath(const CommandLine &commandLine);
  // Adds the options and libraries of the C++ library. Prints an error and
  // returns false if GCC needs its installation for libc++ and there is
  // none.
  bool addCXXStdlibArgs(const CommandLine &commandLine);
  // Adds -isystem for cxxHeaderPath and each of cxxHeaderSubDirs.
  void addCXXHeaderArgs();

  // libc++

  bool hasLibCXX() const;
  void setLibCXXHeaderPath();
  bool addLibCXXArgs(const CommandLine &commandLine);

  // libstdc++ of the SDK

  // SDK 10.14 dropped libstdc++.
  bool hasSDKLibstdCXX() const;
  void setSDKLibstdCXXHeaderPath();
  void addSDKLibstdCXXArgs();

  // libstdc++ of ./build_gcc.sh (the libstdc++ of GCC itself, too)

  bool hasGCCLibstdCXX(Arch arch) const;
  bool setGCCLibstdCXXHeaderPath();
  void addGCCLibstdCXXArgs(const CommandLine &commandLine);

  CXXStdlib cxxStdlib; // -stdlib= or the tool name, else the default of
                       // the compiler and the SDK
  // The C++ headers: -isystem <cxxHeaderPath> and, for each entry of
  // cxxHeaderSubDirs, -isystem <cxxHeaderPath>/<subdir>. Empty if the
  // compiler finds them itself (GCC with libstdc++) or adds none
  // (-nostdinc++ and the like).
  std::string cxxHeaderPath;
  StringVector cxxHeaderSubDirs;

  //
  // target-macports.cpp: the packages that osxcross-macports installs
  //

  bool getMacPortsDir(std::string &path) const;
  bool getMacPortsSysRootDir(std::string &path) const;
  bool getMacPortsPkgConfigPath(std::string &path) const;
  bool getMacPortsIncludeDir(std::string &path) const;
  bool getMacPortsLibDir(std::string &path) const;
  bool getMacPortsFrameworksDir(std::string &path) const;
  // With OSXCROSS_MP_INC, adds the MacPorts directories to macPortsArgs as
  // arguments that the compiler may not use: -isystem with the include
  // directory and, if they exist, -L and -iframework.
  void addMacPortsArgs(StringVector &macPortsArgs);
};

} // namespace target
} // namespace driver

#endif // OSXCROSS_WRAPPER_DRIVER_TARGET_TARGET_H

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

#include <cstddef>
#include <string>
#include <utility>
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
  // Adds the arguments argsOfArchs[i] for each architecture archs[i]. If
  // they are the same for all architectures, they are added once, as they
  // are. Otherwise each argument goes after -Xarch_<arch>, see target.cpp.
  void addWrapperArgsForEachArch(const std::vector<StringVector> &argsOfArchs);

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
  std::string getGCCLibDir(Arch arch, const std::string &installTriple,
                           const std::string &versionDir) const;
  std::string getGCCLibstdcxxDir(Arch arch,
                                 const std::string &installTriple) const;
  // Adds the libraries of the installation for arch to dest, except those
  // that -nostdlib, -nodefaultlibs and -nostdlib++ turn off.
  void addGCCRuntimeLibs(const CommandLine &commandLine, Arch arch,
                         StringVector &dest);

  // The GCC runtime is linked statically, unless the user asks for the shared
  // one.
  static bool useStaticGCCRuntime();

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
  // True if an option for optionArch, given after -Xarch_<optionArch>,
  // applies to arch. UNKNOWN_ARCH stands for an option without -Xarch_,
  // which applies to all architectures.
  bool isOptionForArch(const Arch optionArch, const Arch arch) const;
  // True if one of the options for optionArchs applies to arch (see
  // isOptionForArch()).
  bool hasOptionForArch(const std::vector<Arch> &optionArchs,
                        const Arch arch) const;
  // The indexes in archs of x86_64 and x86_64h, and of arm64 and arm64e, for
  // each of these pairs that is built. Depending on its version, Clang
  // applies -Xarch_x86_64 to x86_64h as well and -Xarch_arm64 to arm64e, so
  // the architectures of a pair get the same deployment target and C++
  // library.
  std::vector<std::pair<size_t, size_t>> getArchPairs() const;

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

  // Sets cxxStdlibs from the options of the user: for each of archs, the
  // last -stdlib= or -foc-use-gcc-libstdc++ that applies to it, with Clang
  // also -Xarch_<arch> -stdlib=, else the library of the tool name. UNSET
  // leaves the choice to resolveCXXStdlibs(). x86_64 and x86_64h get the
  // same library, and so do arm64 and arm64e: the one given last for either
  // of them, with a warning if they differ. Warns about -Xarch_<arch>
  // -stdlib= for an architecture that is not built.
  void setCXXStdlibsFromOptions(const CommandLine &commandLine);
  // True if the architectures can have different C++ libraries: Clang 16
  // and later take -stdlib= and the options for the headers and libraries
  // after -Xarch_. Older versions take the library of all architectures
  // from the arguments without -Xarch_ (measured with Clang 3.4 to 15.0.7).
  bool hasCXXStdlibForEachArch() const;
  // Sets the libraries of cxxStdlibs that are UNSET to the default of the
  // compiler and the SDK. Prints an error and returns false if the SDK or
  // the deployment target of an architecture does not support its library,
  // or if the libraries differ and hasCXXStdlibForEachArch() is false.
  bool resolveCXXStdlibs();
  // The default is the same for all architectures, so it must work with the
  // lowest deployment target.
  bool isLibCXXDefault() const;
  // Sets cxxHeaderDirs. Prints an error and returns false if the headers of
  // an architecture are missing.
  bool setCXXHeaderDirs(const CommandLine &commandLine);
  // Adds the options and libraries of the C++ library, once or, if they
  // differ, for each architecture (see addWrapperArgsForEachArch()). Prints
  // an error and returns false if GCC needs its installation for libc++
  // and there is none.
  bool addCXXStdlibArgs(const CommandLine &commandLine);
  // Adds the options and libraries of the C++ library of archs[index] to
  // dest.
  bool addCXXStdlibArgs(const CommandLine &commandLine, size_t index,
                        StringVector &dest);
  // Adds -isystem for each of cxxHeaderDirs, once or, if they differ, for
  // each architecture.
  void addCXXHeaderArgs();

  // libc++

  bool hasLibCXX() const;
  StringVector getLibCXXHeaderDirs() const;
  bool addLibCXXArgs(const CommandLine &commandLine, StringVector &dest);

  // libstdc++ of the SDK

  // SDK 10.14 dropped libstdc++.
  bool hasSDKLibstdCXX() const;
  StringVector getSDKLibstdCXXHeaderDirs() const;
  void addSDKLibstdCXXArgs(StringVector &dest);

  // libstdc++ of ./build_gcc.sh (the libstdc++ of GCC itself, too)

  // The libstdc++ of ./build_gcc.sh needs other arguments for each
  // architecture, which Clang before 16 cannot take. If all architectures
  // use it with such a Clang, keeps only the first one, with a warning.
  void limitArchsForGCCLibstdCXX();
  // Sets dirs to the headers of the installation for arch. Returns false if
  // there is none.
  bool findGCCLibstdCXXHeaderDirs(Arch arch, StringVector &dirs) const;
  void addGCCLibstdCXXArgs(const CommandLine &commandLine, Arch arch,
                           StringVector &dest);

  // The C++ library of each of archs, in the same order (see
  // setCXXStdlibsFromOptions() and resolveCXXStdlibs()).
  std::vector<CXXStdlib> cxxStdlibs;
  // The C++ header directories of each of archs, for -isystem, in this
  // order. Empty if the compiler finds them itself (GCC with libstdc++) or
  // adds none (-nostdinc++ and the like).
  std::vector<StringVector> cxxHeaderDirs;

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

  //
  // target-legacy.cpp: removed features and limits of old versions
  //

  // OSXCROSS_SDK_SEARCH_DIR was removed. Prints an error and returns false if
  // it is set.
  bool checkRemovedVariables() const;
  // Clang 3.4 compiles for x86_64h but passes -arch x86_64 to the linker.
  // Prints an error and returns false for x86_64h with Clang before 3.5.
  bool checkArchsForOldClang() const;
  // The libstdc++ of ./build_gcc.sh needs -femulated-tls to match its TLS
  // ABI, which Clang knows since 3.8. Prints an error and returns false if
  // clang++ before 3.8 is to use it.
  bool checkCXXStdlibsForOldClang() const;
  // Warns about deployment targets below 10.6, which this version of
  // OSXCross does not support (unless OSXCROSS_NO_10_5_DEPRECATION_WARNING
  // is set).
  void warnLegacyDeploymentTargets() const;
};

} // namespace target
} // namespace driver

#endif // OSXCROSS_WRAPPER_DRIVER_TARGET_TARGET_H

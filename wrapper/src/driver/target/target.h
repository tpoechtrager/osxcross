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

struct Target {
  Target();

  // A source that can give the SDK: a command-line option such as -isysroot
  // or an environment variable such as SDKROOT. determineSDK() checks the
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
  std::string getSDKDir() const;

  // Determine the SDK in use, sdk. The first of sources that gives one wins
  // (see SDKSource), else the default SDK:
  // MacOSX<version>.sdk in getSDKDir(), named after the macOS version that
  // belongs to the target. sources come from compilerSDKSources(); xcrun and
  // xcodebuild call this through xcode::determineSDK().
  //
  // The values of the SDK come from readSDKInfo(). Prints an error, unless
  // quiet, and returns false if the directory does not exist; sdk is set
  // anyway. If a source gives an SDK name that no installed SDK has, it
  // returns false and sdk is not set.
  bool determineSDK(const std::vector<SDKSource> &sources,
                    bool quiet = false);

  // Pass the SDK of the last determineSDK() on to the programs that this
  // process starts. SDKROOT is set to it as an absolute path, because the
  // compiler wrapper, like Apple's clang, ignores a relative one; Apple's
  // tools and build scripts read it as well. OSXCROSS_SDKROOT is removed, so
  // that it cannot override the SDK. Call it only after determineSDK()
  // succeeded.
  void passSDKToChildProcesses() const;

  bool getMacPortsDir(std::string &path) const;
  bool getMacPortsSysRootDir(std::string &path) const;
  bool getMacPortsPkgConfigPath(std::string &path) const;
  bool getMacPortsIncludeDir(std::string &path) const;
  bool getMacPortsLibDir(std::string &path) const;
  bool getMacPortsFrameworksDir(std::string &path) const;

  // Prints an error and returns false if one of archs is not among the
  // architectures that build.sh set for the compiler.
  bool checkArchsAreSupported();
  // Prints an error and returns false if the SDK is too old or, for i386,
  // too new for one of archs.
  bool checkSDKSupportsArchs();
  bool haveArch(const Arch arch);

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

  bool hasLibCXX() const;
  bool libCXXIsDefaultCXXLib() const;

  bool isCXX();

  bool isClang() const;
  bool isGCC() const;

  bool isKnownCompiler() const;

  // <execDir>/<triple>-<tool>, such as .../x86_64-apple-darwin24.4-clang, for
  // the triple of this call or for another one.
  std::string buildToolPath(const std::string &tool) const;
  std::string buildToolPath(const AppleTriple &toolTriple,
                            const std::string &tool) const;

  void setCompilerPath(const CommandLine &commandLine);
  bool findClangIntrinsicHeadersAndVersion(const CommandLine &commandLine,
                                           std::string &path);

  // <execDir>/.., where ./build_gcc.sh installs GCC. Not relative to the
  // SDK: an SDK given with -isysroot and the like can be anywhere.
  std::string gccInstallDir() const;
  bool findGCCInstallation(Arch arch);
  std::string gccLibDir(Arch arch) const;
  std::string gccLibstdcxxDir(Arch arch) const;
  void addGCCRuntimeLibs(Arch arch);

  // The GCC runtime is linked statically, unless the user asks for the shared
  // one.
  static bool useStaticGCCRuntime();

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

  //
  // Installation
  //
  std::string execDir; // directory of the running executable

  //
  // From the tool name
  //
  // The name the wrapper was called as: x86_64-apple-darwin20.1-gcc, or an
  // alias such as o64-gcc with the default vendor and OS. programName is
  // "gcc"; for a name without a target, such as "xcrun", it is the whole
  // name. buildCompilerCommand() sets the arch to the one of -target, -m32
  // and -m64 without -arch, and for GCC to the last -arch.
  AppleTriple triple;
  Compiler compiler;
  std::string compilerName; // clang | gcc

  //
  // Resolved by buildCompilerCommand()
  //
  // The architectures with their deployment targets, set by
  // buildCompilerCommand(). They come from -arch. Without -arch, the triple
  // of -target or of the tool name gives one, which -m32 and -m64 can
  // change. GCC gets only the last -arch.
  std::vector<ArchTarget> archs;
  SDKInfo sdk;         // the SDK in use
  CXXStdlib cxxStdlib; // -stdlib= or the tool name, else the default of
                       // the compiler and the SDK

  //
  // Compiler
  //
  std::string compilerPath;  // /usr/bin/clang | [...]/target/bin/*-gcc
  std::string compilerArgv0; // clang | *-apple-darwin-gcc
  ClangVersion clangVersion; // see findClangIntrinsicHeadersAndVersion()
  // Name of the version directory of the GCC installed by ./build_gcc.sh, such
  // as "16.2.1", or "16" if GCC was configured with
  // --with-gcc-major-version-only.
  std::string gccVersionDir;
  // Of the GCC installed by ./build_gcc.sh, as in its directory names:
  // aarch64-apple-darwin24.4 for arm64 (see findGCCInstallation())
  std::string gccTriple;

  //
  // Command of the compiler
  //
  StringVector wrapperArgs;  // before the user's arguments; [0] is
                             // compilerArgv0
  StringVector compilerArgs; // wrapperArgs, the user's arguments, then
                             // the MacPorts directories
  bool qUnusedAdded;         // -Qunused-arguments was added (only for
                             // Clang before 14, see addMaybeUnusedArgs())
};

} // namespace target
} // namespace driver

#endif // OSXCROSS_WRAPPER_DRIVER_TARGET_TARGET_H

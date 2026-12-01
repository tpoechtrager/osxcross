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

#ifndef OSXCROSS_WRAPPER_TARGET_H
#define OSXCROSS_WRAPPER_TARGET_H

#include <string>
#include <vector>

#include "tools/tools.h"
#include "tools/build-config.h"
#include "tools/toolchain.h"

namespace target {

using namespace tools;
using namespace buildconfig;
using namespace toolchain;

//
// Target
//

// Information about an SDK, such as its path and version.
struct SDKInfo {
public:
  SDKInfo() : from() {}

  // Where a value of the SDK comes from, for the debug output.
  enum class From {
    UNKNOWN_FROM,   // not set
    SETTINGS_JSON,  // SDKSettings.json
    SETTINGS_PLIST, // SDKSettings.plist
    DIRECTORY_NAME, // the SDK directory name, e.g. MacOSX10.13.sdk
    SDK_VERSION     // derived from the SDK version, e.g. 10.13.99
  };

  // Where a value of the SDK comes from, as text for the debug output.
  static const char *getValueSource(From from);

private:
  // A value together with where it comes from. It is a T, so it is read
  // like one. Only Target::readSDKInfo() sets it, and always together
  // with its source.
  template <typename T> struct Value : T {
    From from = From::UNKNOWN_FROM;

  private:
    friend struct Target;

    void set(const T &value, From valueFrom) {
      T::operator=(value);
      from = valueFrom;
    }
  };

public:
  std::string path;              // the SDK directory
  const char *from;              // where it comes from: the option, such
                                 // as "-sdk", "SDKROOT",
                                 // "OSXCROSS_SDKROOT" or "OSXCross" for an
                                 // SDK in OSXCross' SDK directory
  Value<OSVersion> version;      // its macOS version; 0.0: unknown
  // The deployment targets it accepts, 12.0 and 27.3.99 for SDK 27.3. The
  // minimum is 0.0 if the SDK states none. The maximum is version with the
  // patch level raised to 99 if the SDK states none; 0.0 if version is
  // unknown.
  Value<OSVersion> minDeploymentTarget;
  Value<OSVersion> maxDeploymentTarget;
  Value<std::string> displayName;   // "macOS 15.4"
  Value<std::string> canonicalName; // "macosx15.4", as for xcrun -sdk
};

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
  // -isysroot and --sysroot (commandLineIsysroot, commandLineSysroot; empty
  // outside the compiler), extra (such as -syslibroot of the ld shim),
  // SDKROOT as Apple's clang reads it, OSXCROSS_SDKROOT.
  std::vector<SDKSource>
  compilerSDKSources(std::vector<SDKSource> extra = {}) const;

  // Read the SDK in the directory path; from says where path comes from (see
  // SDKInfo::from). It need not be the SDK in use: xcodebuild -showsdks, for
  // example, needs every SDK.
  //
  // The version comes from the SDK's SDKSettings.json; without one, from
  // SDKSettings.plist, and without that, from the name of the directory
  // (15.4 for MacOSX15.4.sdk; 0.0 if the name has none). DisplayName and
  // CanonicalName come from SDKSettings.json as well;
  // without them, they are made from the version ("macOS 15.4",
  // "macosx15.4").
  static SDKInfo readSDKInfo(const std::string &path, const char *from);

  // The directory of the installed SDKs: <execDir>/../SDK.
  std::string getSDKDir() const;

  // The macOS version in the name of an SDK directory, for SDKs without
  // SDKSettings.json: 15.4 for "/path/to/MacOSX15.4.sdk"; 0.0 if the name
  // does not start with "MacOSX".
  static OSVersion parseSDKVersionFromDirName(std::string sdkPath);

  // The version in an SDK name as given to xcrun -sdk: 15.4 for
  // "macosx15.4", 11.0 for "macosx11". ".internal" may follow the version,
  // an extension of OSXCross. 0.0 if value is no such name.
  static OSVersion parseSDKName(const std::string &value);

  // Finds the installed SDK with a name such as "macosx15.4", as xcrun -sdk
  // does, and returns its directory; an empty string if there is none. Only
  // the MacOSX*.sdk directories in getSDKDir() count. If several of them
  // hold the SDK, the one named after its version, such as MacOSX15.4.sdk,
  // wins over another, such as MacOSX15.sdk.
  std::string findSDKByName(const std::string &name) const;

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
  void addArch(const Arch arch);
  bool haveArch(const Arch arch);

  bool hasLibCXX() const;
  bool libCXXIsDefaultCXXLib() const;

  bool isCXX();
  bool isGCH();

  bool isClang() const;
  bool isGCC() const;

  bool isKnownCompiler() const;

  // <execDir>/<triple>-<tool>, such as .../x86_64-apple-darwin24.4-clang, for
  // the triple of this call or for another one.
  std::string buildToolPath(const std::string &tool) const;
  std::string buildToolPath(const AppleTriple &toolTriple,
                            const std::string &tool) const;

  void setCompilerPath();
  bool findClangIntrinsicHeadersAndVersion(std::string &path);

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

  // Add options that the compiler may not use (for example -nostdinc++ when
  // only linking) without a warning about them, see target.cpp. The options
  // of a call stay together, so an option and its separate value go in one
  // call.
  void addMaybeUnusedArgs(StringVector &dest, const std::string *first,
                          const std::string *last);
  void addMaybeUnusedArgs(StringVector &dest, const StringVector &args);
  void addMaybeUnusedWrapperArgs(const StringVector &args);
  void addMaybeUnusedWrapperArg(const std::string &arg);
  bool setup();

  //
  // Fixed per wrapper build and installation
  //
  BuildFlavor buildFlavor; // stable | latest | llvm
  std::string execDir;     // directory of the running executable

  //
  // Target (from the tool name and the command line)
  //
  // From the name the wrapper was called as: x86_64-apple-darwin20.1-gcc, or
  // an alias such as o64-gcc with the default vendor and OS. GCC also takes
  // the architecture from -arch, -m32 and -m64. programName is "gcc"; for a
  // name without a target, such as "xcrun", it is the whole name.
  AppleTriple triple;
  // The triple of -target or --target=, which the wrapper does not pass on
  // (see setup()); its arch is UNKNOWN_ARCH if there is none.
  AppleTriple userTriple;
  // The value of -mtargetos=, such as "macos13"; empty if there is none.
  // setup() takes its version as the deployment target.
  std::string targetOS;
  std::vector<Arch> archs;    // -arch; if empty, setup() adds
                              // triple.arch, or the one of userTriple.
                              // GCC: setup() keeps the last one.
  int mArchBits;              // -m32: 32, -m64: 64, the last one counts;
                              // 0: neither. Without -arch, it changes
                              // triple.arch (see setup()).
  OSVersion deploymentTarget; // -mmacosx-version-min=; setup() adds the
                              // version of userTriple and
                              // MACOSX_DEPLOYMENT_TARGET and sets the
                              // default. 0: not set

  //
  // SDK: the options of the compiler that can give it (see
  // compilerSDKSources()), and the result of determineSDK()
  //
  std::string commandLineIsysroot; // -isysroot; empty: not given
  std::string commandLineSysroot;  // --sysroot; empty: not given
  SDKInfo sdk;                     // the SDK in use

  //
  // Compiler
  //
  Compiler compiler;
  std::string compilerName;  // clang | gcc
  std::string compilerPath;  // /usr/bin/clang | [...]/target/bin/*-gcc
  std::string compilerArgv0; // clang | *-apple-darwin-gcc
  ClangVersion clangVersion; // see findClangIntrinsicHeadersAndVersion()
  // Options of the user that turn off headers the compiler adds itself. They
  // are passed on, and setup() then leaves out the same headers.
  bool noStdinc;         // -nostdinc, --no-standard-includes
  bool noStdlibinc;      // -nostdlibinc
  bool noStdincCXX;      // -nostdinc++
  bool noBuiltininc;     // -nobuiltininc
  bool resourceDirGiven; // -resource-dir

  //
  // C++ standard library
  //
  Stdlib stdlib;         // -stdlib= or the tool name; setup() resolves unset
  // Name of the version directory of the GCC installed by ./build_gcc.sh, such
  // as "16.2.1", or "16" if GCC was configured with
  // --with-gcc-major-version-only.
  std::string gccVersionDir;
  // Of the GCC installed by ./build_gcc.sh, as in its directory names:
  // aarch64-apple-darwin24.4 for arm64 (see findGCCInstallation())
  std::string gccTriple;

  //
  // Command line
  //
  const char *language;            // -x <language>; nullptr: not given
  bool linking;                    // false: -c, -E, -fsyntax-only etc.
                                   // given (see main.cpp)
  std::string intrinsicPathOption; // -foc-intrinsic-path=
  StringVector wrapperArgs;        // built by setup(); [0] is compilerArgv0
  StringVector userArgs;           // the user's arguments, after wrapperArgs
  bool useResponseFile;            // a response file (@<file>) of the user
                                   // was replaced with its arguments, so
                                   // the compiler gets its arguments in one
                                   // as well
  bool qUnusedAdded;               // -Qunused-arguments was added (only for
                                   // Clang before 14, see
                                   // addMaybeUnusedArgs())
};

} // namespace target

#endif // OSXCROSS_WRAPPER_TARGET_H

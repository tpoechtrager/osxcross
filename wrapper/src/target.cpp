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
#include <climits>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <sstream>
#include <string>
#include <vector>

#include <strings.h>
#include <unistd.h>

#include "tools/tools.h"
#include "tools/process.h"
#include "tools/json.h"
#include "tools/plist.h"
#include "target.h"

namespace target {

std::vector<Arch> getSupportedArchs(Compiler compiler) {
  std::vector<Arch> result;
  std::istringstream iss(getSupportedArchsString(compiler));
  std::string token;

  while (iss >> token)
    result.push_back(parseArch(token.c_str()));

  return result;
}

Arch getDefaultArch(Compiler compiler) {
  std::istringstream iss(getSupportedArchsString(compiler));
  std::string first;
  iss >> first;
  return parseArch(first.c_str());
}

// The macOS version in the name of an SDK directory, for SDKs without
// SDKSettings.json: 15.4 for "/path/to/MacOSX15.4.sdk"; 0.0 if the name
// does not start with "MacOSX".
static OSVersion parseSDKVersionFromDirName(std::string sdkPath) {
  // Ignore trailing slashes, as in "MacOSX15.4.sdk/".
  while (!sdkPath.empty() && sdkPath.back() == PathDiv)
    sdkPath.pop_back();

  // MacOSX.sdk may be a symlink to a versioned SDK directory.
  // Resolve it only to determine the version, preserving the selected SDK.
  if (!strcasecmp(getFileName(sdkPath), "MacOSX.sdk")) {
    char *resolved = realpath(sdkPath.c_str(), nullptr);
    if (resolved) {
      sdkPath = resolved;
      free(resolved);
    }
  }

  const char *sdkName = getFileName(sdkPath);

  if (strncasecmp(sdkName, "MacOSX", 6))
    return OSVersion();

  return parseOSVersion(sdkName + 6);
}

// Where a value of the SDK comes from, as text for the debug output.
static const char *getSDKValueSource(SDKInfo::From from) {
  switch (from) {
  case SDKInfo::From::SETTINGS_JSON:
    return "SDKSettings.json";
  case SDKInfo::From::SETTINGS_PLIST:
    return "SDKSettings.plist";
  case SDKInfo::From::DIRECTORY_NAME:
    return "SDK directory name";
  case SDKInfo::From::SDK_VERSION:
    return "SDK version";
  case SDKInfo::From::UNKNOWN_FROM:
    break;
  }

  return "unknown";
}

// path, made absolute with the current directory if it is relative.
// Symlinks are kept: for SDKs without SDKSettings.json the version comes
// from the directory name.
static std::string makeAbsolutePath(const std::string &path) {
  if (path.empty() || path[0] == PathDiv)
    return path;

  char cwd[PATH_MAX];

  if (!getcwd(cwd, sizeof(cwd)))
    return path;

  return std::string(cwd) + PathDiv + path;
}

// The architecture that -m32 (bits 32) or -m64 (bits 64) makes of arch, as
// with Clang and GCC: i386 and x86_64 change into each other, and x86_64h
// becomes i386 with -m32. arm64 and arm64e stay with -m64; with -m32, the
// result is UNKNOWN_ARCH, since macOS has no 32-bit ARM.
static Arch applyArchBits(Arch arch, int bits) {
  switch (arch) {
  case Arch::I386:
  case Arch::I486:
  case Arch::I586:
  case Arch::I686:
    return bits == 64 ? Arch::X86_64 : arch;
  case Arch::X86_64:
  case Arch::X86_64H:
    return bits == 32 ? Arch::I386 : arch;
  case Arch::ARM64:
  case Arch::AARCH64:
  case Arch::ARM64E:
    return bits == 32 ? Arch::UNKNOWN_ARCH : arch;
  default:
    return arch;
  }
}

Target::Target()
    : supportedArchs(getSupportedArchs(Compiler::CLANG)),
      userTriple(Arch::UNKNOWN_ARCH, "", ""), mArchBits(),
      compiler(getDefaultCompilerIdentifier()),
      compilerName(getDefaultCompilerName()), noStdinc(), noStdlibinc(),
      noStdincCXX(), noBuiltininc(), resourceDirGiven(),
      stdlib(Stdlib::UNSET), language(), linking(true),
      useResponseFile(), qUnusedAdded() {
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
  // The compiler's options. In the other tools, such as the ld shim or
  // osxcross-conf, they are always empty and therefore skipped.
  std::vector<SDKSource> sources = {{"-isysroot", commandLineIsysroot},
                                    {"--sysroot", commandLineSysroot}};

  sources.insert(sources.end(), extra.begin(), extra.end());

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

SDKInfo Target::readSDKInfo(const std::string &path, const char *from) {
  using From = SDKInfo::From;

  SDKInfo sdkInfo;
  std::string settingsText;
  json::Value settings;

  sdkInfo.path = path;
  sdkInfo.from = from;

  if (getFileContent(path + "/SDKSettings.json", settingsText) &&
      json::parse(settingsText, settings)) {
    // "Version" is exact: MacOSX15.sdk can be 15.5. Versions are read
    // strictly; an invalid one such as "10.9beta" counts as not given.
    if (settings["Version"].isString())
      sdkInfo.version.set(
          parseOSVersion(settings["Version"].string.c_str(), /*strict=*/true),
          From::SETTINGS_JSON);

    // Minimum deployment target, e.g. "12.0" for SDK 27.3.
    const json::Value &minTarget =
        settings["SupportedTargets"]["macosx"]["MinimumDeploymentTarget"];

    if (minTarget.isString())
      sdkInfo.minDeploymentTarget.set(
          parseOSVersion(minTarget.string.c_str(), /*strict=*/true),
          From::SETTINGS_JSON);

    // Maximum deployment target, e.g. "27.3.99" for SDK 27.3.
    const json::Value &maxTarget = settings["MaximumDeploymentTarget"];

    if (maxTarget.isString())
      sdkInfo.maxDeploymentTarget.set(
          parseOSVersion(maxTarget.string.c_str(), /*strict=*/true),
          From::SETTINGS_JSON);

    if (settings["DisplayName"].isString())
      sdkInfo.displayName.set(settings["DisplayName"].string,
                              From::SETTINGS_JSON);

    if (settings["CanonicalName"].isString())
      sdkInfo.canonicalName.set(settings["CanonicalName"].string,
                                From::SETTINGS_JSON);
  }

  // SDKs before 11.0 have no SDKSettings.json, but their SDKSettings.plist
  // states the version. Its MaximumDeploymentTarget is not used: up to SDK
  // 10.12 it has no patch level ("10.6" instead of 10.6.99), so patch
  // releases such as 10.6.8 would be rejected.
  if (!sdkInfo.version.num()) {
    std::string plistData;
    plist::Value plistSettings;

    if (getFileContent(path + "/SDKSettings.plist", plistData) &&
        plist::parse(plistData, plistSettings) &&
        plistSettings["Version"].isString())
      sdkInfo.version.set(
          parseOSVersion(plistSettings["Version"].string.c_str(),
                         /*strict=*/true),
          From::SETTINGS_PLIST);
  }

  // If neither file provides a version, use the name of the SDK directory
  // as fallback.
  if (!sdkInfo.version.num())
    sdkInfo.version.set(parseSDKVersionFromDirName(path),
                        From::DIRECTORY_NAME);

  // SDKs since 11.0 state the maximum as their version with patch level 99
  // (27.3.99), so that any patch release is accepted. SDKs without a maximum
  // get the same.
  if (!sdkInfo.maxDeploymentTarget.num() && sdkInfo.version.num())
    sdkInfo.maxDeploymentTarget.set(
        OSVersion(sdkInfo.version.major, sdkInfo.version.minor, 99),
        From::SDK_VERSION);

  // Names as Apple's SDKs have them, for SDKs that do not state them.
  if (sdkInfo.displayName.empty())
    sdkInfo.displayName.set("macOS " + sdkInfo.version.shortStr(),
                            From::SDK_VERSION);

  if (sdkInfo.canonicalName.empty())
    sdkInfo.canonicalName.set("macosx" + sdkInfo.version.shortStr(),
                              From::SDK_VERSION);

  return sdkInfo;
}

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
    }

    break; // this source decides
  }

  if (path.empty()) {
    // The SDK that's installed by build.sh. It is named after the macOS
    // version of the target; the 10.4 SDK is named MacOSX10.4u.sdk
    // (universal), the SDK for macOS 15.0 may also be named MacOSX15.sdk.
    const OSVersion &targetVersion = triple.osVersion;
    const std::string prefix = execDir + "/../SDK/MacOSX";
    const char *suffix = targetVersion <= OSVersion(10, 4) ? "u.sdk" : ".sdk";

    path = prefix + targetVersion.shortStr() + suffix;

    if (!dirExists(path) && targetVersion.minor == 0)
      path = prefix + targetVersion.majorStr() + suffix;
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

    // The SDK has the file, but the version does not come from it.
    if (fileExists(sdk.path + "/SDKSettings.json") &&
        sdk.version.from != SDKInfo::From::SETTINGS_JSON)
      dbg << "  SDKSettings.json is not readable, not valid JSON or has no "
          << "valid \"Version\"" << dbg.endl();

    // Name, value and source of each value, in aligned columns.
    struct Row {
      const char *name;
      std::string value;
      const char *source;
    };

    std::vector<Row> rows;

    if (sdk.version.num())
      rows.push_back({"version", sdk.version.shortStr(),
                      getSDKValueSource(sdk.version.from)});
    else
      rows.push_back({"version", "unknown",
                      "not in SDKSettings.json, SDKSettings.plist or the "
                      "directory name"});

    if (sdk.minDeploymentTarget.num())
      rows.push_back({"min deployment target",
                      sdk.minDeploymentTarget.displayStr(),
                      getSDKValueSource(sdk.minDeploymentTarget.from)});

    if (sdk.maxDeploymentTarget.num())
      rows.push_back({"max deployment target",
                      sdk.maxDeploymentTarget.displayStr(),
                      getSDKValueSource(sdk.maxDeploymentTarget.from)});

    rows.push_back({"display name", sdk.displayName,
                    getSDKValueSource(sdk.displayName.from)});
    rows.push_back({"canonical name", sdk.canonicalName,
                    getSDKValueSource(sdk.canonicalName.from)});

    size_t nameWidth = 0;
    size_t valueWidth = 0;

    for (const Row &row : rows) {
      nameWidth = std::max(nameWidth, strlen(row.name));
      valueWidth = std::max(valueWidth, row.value.size());
    }

    for (const Row &row : rows) {
      dbg << "  " << row.name
          << std::string(nameWidth - strlen(row.name) + 2, ' ') << row.value
          << std::string(valueWidth - row.value.size() + 2, ' ')
          << row.source << dbg.endl();
    }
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

bool Target::archSupported(const Arch arch) {
  return std::find(supportedArchs.begin(), supportedArchs.end(), arch) !=
         supportedArchs.end();
}

bool Target::checkArchs() {
  for (auto a : archs) {
    if (!archSupported(a)) {
      err << "architecture '" << getArchName(a) << "' is not supported!"
          << err.endl();
      return false;
    }
  }

  return true;
}

void Target::addArch(const Arch arch) {
  auto &v = archs;
  for (size_t i = 0; i < v.size(); ++i) {
    if (v[i] == arch) {
      v.erase(v.begin() + i);
      addArch(arch);
      return;
    }
  }
  v.push_back(arch);
}

bool Target::haveArch(const Arch arch) {
  for (auto a : archs) {
    if (arch == a)
      return true;
  }
  return false;
}

bool Target::hasLibCXX() const { return sdk.version >= OSVersion(10, 7); }

bool Target::libCXXIsDefaultCXXLib() const {
  OSVersion deploymentTarget = this->deploymentTarget;

  if (!deploymentTarget.num())
    deploymentTarget = sdk.version;

  return stdlib != Stdlib::LIBSTDCXX && stdlib != Stdlib::GCC_LIBSTDCXX &&
         hasLibCXX() && isClang() &&
         (deploymentTarget >= OSVersion(10, 9) ||
          sdk.version >= OSVersion(10, 14));
}

bool Target::isCXX() {
  if (isKnownCompiler())
    return (compiler == Compiler::CLANGXX || compiler == Compiler::GXX);

  return endsWith(compilerName, "++");
}

bool Target::isGCH() {
  if (!language)
    return false;

  return !strcmp(language, "c-header") ||
         !strcmp(language, "c++-header") ||
         !strcmp(language, "objective-c-header") ||
         !strcmp(language, "objective-c++-header");
}


bool Target::isClang() const { return tools::isClang(compiler); }

bool Target::isGCC() const { return tools::isGCC(compiler); }

bool Target::isKnownCompiler() const {
  return tools::isKnownCompiler(compiler);
}


std::string Target::buildToolPath(const std::string &tool) const {
  return buildToolPath(triple, tool);
}

std::string Target::buildToolPath(const AppleTriple &toolTriple,
                                  const std::string &tool) const {
  return execDir + PathDiv + toolTriple.str() + "-" + tool;
}

void Target::setCompilerPath() {
  if (isGCC()) {
    compilerPath = buildToolPath("base-" + compilerName);
    compilerArgv0 = triple.str() + "-" + compilerName;
  } else {
    if (!compilerPath.empty()) {
      compilerPath += "/";
      compilerPath += compilerName;
      compilerArgv0 = compilerName;
    } else {
      compilerPath = findExecutableInPath(compilerName, true, ignoreCCACHE);

      if (compilerPath.empty())
        compilerPath = compilerName;

      compilerArgv0 += compilerName;
    }
  }
}

// Returns the clang version from the name of a resource directory, e.g. 18
// for lib/clang/18 or 15.0.7 for lib/clang/15.0.7. Other names such as
// 64bit give 0.0 and are ignored; parseClangVersion() alone would read
// 64bit as clang 64.
static ClangVersion parseClangVersionFromDirName(const char *name) {
  if (*name < '0' || *name > '9' ||
      strspn(name, "0123456789.") != strlen(name))
    return ClangVersion();

  return parseClangVersion(name);
}

bool Target::findClangIntrinsicHeadersAndVersion(std::string &path) {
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
  if (!intrinsicPathOption.empty()) {
    dirs.push_back(clangBinDir + intrinsicPathOption);

    if (intrinsicPathOption[0] == '/')
      dirs.push_back(intrinsicPathOption);
    else
      dirs.push_back(clangBinDir + "/" + intrinsicPathOption);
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

void Target::addWrapperArg(const std::string &arg) {
  wrapperArgs.push_back(arg);
}

void Target::addWrapperArgs(const StringVector &args) {
  wrapperArgs.insert(wrapperArgs.end(), args.begin(), args.end());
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

// The GCC runtime is linked statically, unless the user asks for the shared
// one.
static bool useStaticGCCRuntime() {
  // The variable does not change while the wrapper runs, so read it once.
  static const bool UseStatic = !getenv("OSXCROSS_GCC_NO_STATIC_RUNTIME");
  return UseStatic;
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
  const Arch gccInstallArch = getGCCInstallArch(arch);

  if (gccInstallArch == Arch::UNKNOWN_ARCH)
    return false;

  const AppleTriple installTriple(gccInstallArch, triple.vendor, triple.os);

  // The directory name is kept as it is, since it cannot be rebuilt from
  // the version: "16" and "16.0.0" are the same version.
  std::vector<std::pair<GCCVersion, std::string>> v;

  const std::string headerDir =
      gccInstallDir() + "/" + installTriple.str() + "/include/c++";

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
  return gccInstallDir() + "/lib/gcc/" + gccTriple.str() + "/" + gccVersionDir +
         (arch == Arch::I386 ? "/i386" : "");
}

// The directory of libstdc++ and libsupc++ of the GCC found by
// findGCCInstallation().
std::string Target::gccLibstdcxxDir(Arch arch) const {
  return gccInstallDir() + "/" + gccTriple.str() + "/lib" +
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
  assert(stdlib == Stdlib::GCC_LIBSTDCXX);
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

bool Target::setup() {
  //
  // Architectures, SDK, triple and compiler
  //

  const bool hasUserTriple = userTriple.arch != Arch::UNKNOWN_ARCH;

  if (archs.empty()) {
    // Without -arch, the triple of the user gives the architecture, and
    // -m32 and -m64 change it, as with Clang and GCC.
    if (hasUserTriple)
      triple.arch = userTriple.arch;

    if (mArchBits) {
      const Arch arch = applyArchBits(triple.arch, mArchBits);

      if (arch == Arch::UNKNOWN_ARCH) {
        err << "'-m" << mArchBits << "' is not supported for '"
            << getArchName(triple.arch) << "': macOS has no 32-bit ARM"
            << err.endl();
        return false;
      }

      // GCC for arm64 does not know -m64; the wrapper accepts it as Clang
      // does.
      if (isGCC() && mArchBits == 64 && arch == Arch::ARM64)
        warnExtension("'-m64' for 'arm64'");

      triple.arch = arch;
    }

    addArch(triple.arch);
  } else if (isGCC()) {
    // GCC builds for one architecture: the last -arch counts.
    const Arch arch = archs.back();

    if (archs.size() > 1)
      warn << "gcc can compile for one architecture only: using the last "
           << "'-arch " << getArchName(arch) << "'" << warn.endl();

    // With -arch, -m32 and -m64 have no effect. GCC's driver warns about
    // the conflict, but never sees the options, so the wrapper does.
    if (mArchBits && applyArchBits(arch, mArchBits) != arch)
      warn << "'-m" << mArchBits << "' conflicts with '-arch "
           << getArchName(arch) << "' ('-m" << mArchBits << "' ignored)"
           << warn.endl();

    triple.arch = arch;
    archs.assign(1, arch);
  }

  // The deployment target, in the order of Clang. -mtargetos= comes first.
  // Then the version of a macos<version> or macosx<version> triple of the
  // user wins, over
  // -mmacosx-version-min with a warning. Then come -mmacosx-version-min,
  // MACOSX_DEPLOYMENT_TARGET and the version of a darwin<version> triple.
  // Without any of them, setup() takes the default of the build below;
  // Clang would take 10.4 for a macos triple without a version.
  const OSVersion &tripleVersion = userTriple.osVersion;
  const bool darwinTriple = startsWith(userTriple.os, "darwin");

  // -mtargetos= cannot be combined with -mmacosx-version-min or with a macos
  // or macosx triple, as with Clang. It wins over
  // MACOSX_DEPLOYMENT_TARGET and the version of a darwin triple.
  // deploymentTarget can only come from the option here, as
  // MACOSX_DEPLOYMENT_TARGET is read below.
  if (!targetOS.empty()) {
    const std::string option = "'-mtargetos=" + targetOS + "'";

    if (deploymentTarget.num()) {
      err << "cannot specify '-mmacos-version-min="
          << deploymentTarget.displayStr() << "' along with " << option
          << err.endl();
      return false;
    }

    if (hasUserTriple && !darwinTriple) {
      err << "cannot specify " << option << " along with '-target'"
          << err.endl();
      return false;
    }

    deploymentTarget = parseMacOSName(targetOS);
  }

  if (hasUserTriple && tripleVersion.num() && !darwinTriple) {
    if (deploymentTarget.num() && deploymentTarget != tripleVersion)
      warn << "overriding the deployment target "
           << deploymentTarget.displayStr() << " with the version of the "
           << "target triple '" << userTriple.str() << "'" << warn.endl();

    deploymentTarget = tripleVersion;
  }

  // The compiler must not see the variable, as it would read it itself.
  if (char *p = getenv("MACOSX_DEPLOYMENT_TARGET")) {
    if (!deploymentTarget.num())
      deploymentTarget = parseOSVersion(p);

    unsetenv("MACOSX_DEPLOYMENT_TARGET");
  }

  if (hasUserTriple && darwinTriple && !deploymentTarget.num())
    deploymentTarget = tripleVersion;

  if (!checkArchs())
    return false;

  if (!isKnownCompiler())
    warn << "unknown compiler '" << compilerName << "'" << warn.endl();

  if (!determineSDK(compilerSDKSources()))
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

  setCompilerPath();

  // SDK versions the architectures need: i386 requires the 10.13 SDK or an
  // earlier one (orEarlier), the others a minimum SDK version.
  constexpr struct {
    Arch arch;
    OSVersion sdkVer;
    bool orEarlier;
  } requiredSDKVersion[] = {
    { Arch::I386,    {10, 13}, true },
    { Arch::X86_64H, {10, 8} },
    { Arch::ARM64,   {11, 0} },
    { Arch::ARM64E,  {11, 0} },
  };

  for (auto &requiredSDK : requiredSDKVersion) {
    if (!haveArch(requiredSDK.arch))
      continue;

    const bool sdkSupported = requiredSDK.orEarlier
                                  ? sdk.version <= requiredSDK.sdkVer
                                  : sdk.version >= requiredSDK.sdkVer;

    if (!sdkSupported) {
      err << "Architecture '" << getArchName(requiredSDK.arch) << "' requires "
          << "macOS " << requiredSDK.sdkVer.shortStr() << " SDK "
          << (requiredSDK.orEarlier ? "(or earlier)" : "(or later)")
          << err.endl();
      return false;
    }

  }

  //
  // Deployment target (-mmacosx-version-min)
  //

  if (!deploymentTarget.num()) {
    // The default of the build (-DOSXCROSS_DEFAULT_DEPLOYMENT_TARGET=XX),
    // raised to what the architectures and the C++ library need.
    deploymentTarget = getDefaultDeploymentTarget();

    // Default to >= 11.0 for arm64 and >= 10.8 for x86_64h
    for (Arch arch : archs)
      deploymentTarget = std::max(deploymentTarget,
                                  getMinDeploymentTargetForArch(arch));

    if (stdlib == Stdlib::LIBCXX) {
      // Default to >= 10.7 for libc++
      deploymentTarget = std::max(deploymentTarget, OSVersion(10, 7));
    }
  }

  if (deploymentTarget > sdk.maxDeploymentTarget) {
    err << "deployment target " << deploymentTarget.displayStr()
        << " is above the SDK maximum " << sdk.maxDeploymentTarget.displayStr()
        << err.endl();
    return false;
  }

  if (getenv("OSXCROSS_CHECK_MIN_DEPLOYMENT_TARGET")) {
    if (!sdk.minDeploymentTarget.num()) {
      warn << "OSXCROSS_CHECK_MIN_DEPLOYMENT_TARGET is set, but the SDK does "
           << "not state a minimum deployment target" << warn.endl();
    } else if (deploymentTarget < sdk.minDeploymentTarget) {
      err << "deployment target " << deploymentTarget.displayStr()
          << " is below the SDK minimum "
          << sdk.minDeploymentTarget.displayStr() << err.endl();
      return false;
    }
  }

  //
  // C++ standard library
  //

  // GCC brings its own libstdc++, the one that ./build_gcc.sh installed.
  if (isGCC() && stdlib == Stdlib::GCC_LIBSTDCXX)
    stdlib = Stdlib::LIBSTDCXX;

  if (stdlib == Stdlib::UNSET) {
    stdlib = libCXXIsDefaultCXXLib() ? Stdlib::LIBCXX : Stdlib::LIBSTDCXX;
  } else if (stdlib == Stdlib::LIBCXX) {
    if (!hasLibCXX()) {
      err << "libc++ requires macOS SDK 10.7 (or later)" << err.endl();
      return false;
    }

    if (deploymentTarget.num() && deploymentTarget < OSVersion(10, 7)) {
      err << "libc++ requires '-mmacosx-version-min=10.7' (or later)"
          << err.endl();
      return false;
    }
  }

  if (sdk.version >= OSVersion(10, 14) && stdlib == Stdlib::LIBSTDCXX &&
      isClang()) {
    err << "macOS SDK '>= 10.14' does not support libstdc++ anymore"
        << err.endl();
    return false;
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

  const bool addCXXHeaders = !noStdinc && !noStdlibinc && !noStdincCXX;
  std::string cxxHeaderPath;
  StringVector cxxHeaderSubDirs;

  switch (stdlib) {
  case Stdlib::LIBCXX: {
    cxxHeaderPath = sdk.path + "/usr/include/c++/v1";
    if (addCXXHeaders && !dirExists(cxxHeaderPath)) {
      err << "cannot find " << getStdlibString(stdlib) << " headers"
          << err.endl();
      return false;
    }
    break;
  }
  case Stdlib::LIBSTDCXX:
  case Stdlib::GCC_LIBSTDCXX: {
    // GCC brings its own libstdc++ headers.
    if (isGCC())
      break;

    if (stdlib == Stdlib::GCC_LIBSTDCXX) {
      // It is built for one architecture; only the first one is used.
      if (archs.size() > 1)
        warn << "the libstdc++ of ./build_gcc.sh supports one architecture "
                "only; using '" << getArchName(archs[0]) << "'" << warn.endl();

      if (!findGCCInstallation(archs[0])) {
        err << "the libstdc++ of ./build_gcc.sh is not installed for '"
            << getArchName(archs[0]) << "'" << err.endl();
        return false;
      }

      cxxHeaderPath = gccInstallDir() + "/" + gccTriple.str() +
                      "/include/c++/" + gccVersionDir;
      cxxHeaderSubDirs.push_back(gccTriple.str());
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
      err << "cannot find " << getStdlibString(stdlib) << " headers"
          << err.endl();
      return false;
    }

    break;
  }
  case Stdlib::UNSET:
    abort();
  }

  //
  // Compiler arguments
  //
  // wrapperArgs come first, the user's arguments (userArgs) follow them, so
  // the user can override most of what is set here.
  //

  addWrapperArg(compilerArgv0);

  std::string clangIntrinsicPath;

  if (isClang()) {
    addWrapperArgs({"-target", triple.str()});

    const char *linkerVersion = getLinkerVersion();

    // -mlinker-version= is only relevant for ld64.
    if (!buildFlavor.isLLVM() && linkerVersion && linkerVersion[0])
      addWrapperArg(std::string("-mlinker-version=") + linkerVersion);

    if (findClangIntrinsicHeadersAndVersion(clangIntrinsicPath)) {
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
      const Stdlib clangStdlib =
          stdlib == Stdlib::GCC_LIBSTDCXX ? Stdlib::LIBSTDCXX : stdlib;
      const std::string stdlibOption =
          std::string("-stdlib=") + getStdlibString(clangStdlib);

      // The libraries of the libstdc++ of ./build_gcc.sh are linked by name,
      // so Clang does not use -stdlib= for the link.
      if (stdlib == Stdlib::GCC_LIBSTDCXX)
        addMaybeUnusedWrapperArg(stdlibOption);
      else
        addWrapperArg(stdlibOption);

      if (stdlib == Stdlib::LIBCXX || stdlib == Stdlib::GCC_LIBSTDCXX) {
        // The C++ headers are added with -isystem below. -nostdinc++ is
        // unused when linking.
        addMaybeUnusedWrapperArg("-nostdinc++");
      }

      if (stdlib == Stdlib::GCC_LIBSTDCXX) {
        // Match the TLS ABI of the libstdc++ built by build_gcc.sh.
        // User arguments follow wrapperArgs, so -fno-emulated-tls can
        // override this.
        addWrapperArg("-femulated-tls");

        // Use libs from './build_gcc.sh' installation
        if (!isGCH())
          addGCCRuntimeLibs(archs[0]);
      }
    }
  } else if (isGCC()) {
    // The SDK determined above, as for clang; without it, GCC would use its
    // built-in sysroot, the installed SDK.
    addWrapperArgs({"-isysroot", sdk.path});

    if (isCXX() && stdlib == Stdlib::LIBCXX) {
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

      if (!isGCH()) {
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
    } else if (stdlib != Stdlib::LIBCXX && !isGCH() &&
               useStaticGCCRuntime()) {
      addWrapperArg("-static-libgcc");
      addWrapperArg("-static-libstdc++");
    }

    if (!buildFlavor.isLLVM() && !isGCH())
      addWrapperArg("-Wl,-no_compact_unwind");
  }

  auto addCXXHeaderPath = [&](const std::string &path) {
    addWrapperArgs({"-isystem", path});
  };

  if (addCXXHeaders && !cxxHeaderPath.empty()) {
    addCXXHeaderPath(cxxHeaderPath);

    for (auto &subDir : cxxHeaderSubDirs)
      addCXXHeaderPath(cxxHeaderPath + "/" + subDir);
  }

  if (getenv("OSXCROSS_MP_INC")) {
    std::string macPortsIncludeDir;
    std::string macPortsLibraryDir;
    std::string macPortsFrameworksDir;

    // Add them to userArgs (instead of wrapperArgs),
    // so the user's -I / -L / -F is prefered.

    if (getMacPortsIncludeDir(macPortsIncludeDir)) {
      // The options are unused in some modes, for example -L when only
      // compiling.
      StringVector macPortsArgs = {"-isystem", macPortsIncludeDir};

      if (getMacPortsLibDir(macPortsLibraryDir)) {
        macPortsArgs.push_back("-L");
        macPortsArgs.push_back(macPortsLibraryDir);
      }

      if (getMacPortsFrameworksDir(macPortsFrameworksDir)) {
        macPortsArgs.push_back("-iframework");
        macPortsArgs.push_back(macPortsFrameworksDir);
      }

      addMaybeUnusedArgs(userArgs, macPortsArgs);
    }
  }

  // Add clang's intrinsic headers, unless the user turns them off or chooses
  // them with -resource-dir.
  if (isClang() && !clangIntrinsicPath.empty()) {
    if (noStdinc || noBuiltininc || resourceDirGiven) {
      if (getDebugLevel() > 0)
        dbg << "clang's intrinsic headers not added (-resource-dir, "
            << "-nostdinc or -nobuiltininc given)" << dbg.endl();
    } else {
      addWrapperArgs({"-isystem", clangIntrinsicPath});
    }
  }

  if (deploymentTarget.num()) {
    std::string versionMin = deploymentTarget.str();

    if (isClang() && clangVersion < ClangVersion(11, 0) &&
        deploymentTarget >= OSVersion(11, 0)) {
      // Clang <= 10 can't parse -mmacosx-version-min=11.x
      warn << "your clang installation is outdated and can't parse "
              "'-mmacosx-version-min=" << deploymentTarget.shortStr() << "'. "
           << "setting it to 10.16." << warn.endl();
      versionMin = "10.16";
    }

    addWrapperArg("-mmacosx-version-min=" + versionMin);
  }

  for (auto arch : archs) {
    switch (arch) {
    case Arch::I386:
    case Arch::I486:
    case Arch::I586:
    case Arch::I686:
    case Arch::ARM64:
    case Arch::ARM64E:
    case Arch::X86_64:
    case Arch::X86_64H:
      break;
    default:
      err << "unsupported architecture: '" << getArchName(arch) << "'"
          << err.endl();
      return false;
    }

    if (isGCC()) {
      if (arch != Arch::X86_64 && arch != Arch::I386 &&
          arch != Arch::ARM64) {
        err << "gcc does not support architecture '" << getArchName(arch)
            << "'" << err.endl();
        return false;
      }

      // arm64 needs neither -m32 nor -m64.
      if (arch != Arch::ARM64)
        addWrapperArg(arch == Arch::I386 ? "-m32" : "-m64");
    } else if (isClang()) {
      // The libstdc++ of ./build_gcc.sh is for the first architecture only.
      if (stdlib == Stdlib::GCC_LIBSTDCXX && arch != archs[0])
        continue;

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
    if (buildFlavor.isLLVM() && linking)
      addMaybeUnusedWrapperArg("-fuse-ld=lld");

    if (getenv("OSXCROSS_PRETEND_TO_BE_APPLE_CLANG")) {
      addWrapperArg("-D__apple_build_version__=1");
    }

    if (sdk.version >= OSVersion(14, 0) && clangVersion < ClangVersion(17, 0)) {
      // MacOS 14 SDK uses __ENVIRONMENT_OS_VERSION_MIN_REQUIRED__ in
      // AvailabilityInternal.h. Clang writes the value in four digits
      // before 10.10 (1090 for 10.9) and in six from 10.10 on (120000).
      const OSVersion &v = deploymentTarget;
      const int value = v < OSVersion(10, 10)
                            ? v.major * 100 + v.minor * 10 + v.patch
                            : v.num();

      addWrapperArg("-D__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__=" +
                    std::to_string(value));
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
    if (userArgs.empty() || (userArgs.size() == 1 && userArgs[0] == "-v")) {
      //
      // HACK:
      // Discard all arguments besides the first one
      // (which is <arch>-apple-darwinXX-gcc) to fix the issue
      // described in #135.
      //

      wrapperArgs.resize(1);
    }
  }

  //
  // Legacy deployment targets and the environment of the invoked tools
  //

  if (deploymentTarget < OSVersion(10, 6) &&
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
      isGCC() || (isClang() && stdlib == Stdlib::GCC_LIBSTDCXX);

  if (buildFlavor.isLLVM() && isGCC()) {
    // The LLVM as wrapper needs GCC's selected deployment target and SDK.
    setenv("OSXCROSS_AS_TARGET_VERSION",
           deploymentTarget.str().c_str(), 1);
    passSDKToChildProcesses();
  } else if (isGCCLibstdcxx) {
    // Silence 'operator new[]' warning in ld64.
    setenv("OSXCROSS_GCC_LIBSTDCXX", "1", 1);
  }

  return true;
}
} // namespace target

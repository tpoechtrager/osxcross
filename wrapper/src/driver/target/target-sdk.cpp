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
#include <utility>
#include <vector>

#include "tools/tools.h"
#include "driver/target/target.h"

namespace driver {
namespace target {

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

std::string Target::getInstalledSDKsDir() const { return execDir + "/../SDK"; }

bool Target::resolveSDK(const std::vector<SDKSource> &sources, bool quiet) {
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
      path = findSDKByName(getInstalledSDKsDir(), source.value);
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
    const std::string prefix = getInstalledSDKsDir() + "/MacOSX";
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

bool Target::checkSDKVersion() const {
  if (!sdk.version.isSet()) {
    err << "cannot determine the version of the macOS SDK '" << sdk.path
        << "' (neither SDKSettings.json, SDKSettings.plist nor the "
        << "directory name has one)"
        << err.endl();
    return false;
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

    if (lastSDK.isSet() && sdk.version > lastSDK) {
      err << "Architecture '" << getArchName(arch) << "' requires macOS "
          << lastSDK.shortStr() << " SDK (or earlier)" << err.endl();
      return false;
    }
  }

  return true;
}

bool Target::checkSDKSupportsDeploymentTargets() const {
  const OSVersion highestTarget = highestDeploymentTarget();
  const OSVersion lowestTarget = lowestDeploymentTarget();

  if (highestTarget > sdk.maxDeploymentTarget) {
    err << "deployment target " << highestTarget.displayStr()
        << " is above the SDK maximum " << sdk.maxDeploymentTarget.displayStr()
        << err.endl();
    return false;
  }

  if (getenv("OSXCROSS_CHECK_MIN_DEPLOYMENT_TARGET")) {
    if (!sdk.minDeploymentTarget.isSet()) {
      warn << "OSXCROSS_CHECK_MIN_DEPLOYMENT_TARGET is set, but the SDK does "
           << "not state a minimum deployment target" << warn.endl();
    } else if (lowestTarget < sdk.minDeploymentTarget) {
      err << "deployment target " << lowestTarget.displayStr()
          << " is below the SDK minimum "
          << sdk.minDeploymentTarget.displayStr() << err.endl();
      return false;
    }
  }

  return true;
}

} // namespace target
} // namespace driver

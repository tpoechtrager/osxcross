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
#include <cstring>
#include <string>
#include <vector>

#include <strings.h>

#include "tools/tools.h"
#include "tools/json.h"
#include "tools/plist.h"
#include "tools/sdk.h"

namespace tools {
namespace sdk {

const char *SDKInfo::getValueSource(From from) {
  switch (from) {
  case From::SETTINGS_JSON:
    return "SDKSettings.json";
  case From::SETTINGS_PLIST:
    return "SDKSettings.plist";
  case From::DIRECTORY_NAME:
    return "SDK directory name";
  case From::SDK_VERSION:
    return "SDK version";
  case From::UNKNOWN_FROM:
    break;
  }

  return "unknown";
}

OSVersion parseSDKVersionFromDirName(std::string sdkPath) {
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

OSVersion parseSDKName(const std::string &value) {
  const std::string prefix = "macosx";
  const std::string internal = ".internal";
  if (!startsWith(value, prefix))
    return OSVersion();

  std::string rest = value.substr(prefix.size());

  if (endsWith(rest, internal))
    rest.resize(rest.size() - internal.size());

  return parseOSVersion(rest.c_str(), /*strict=*/true);
}

SDKInfo readSDKInfo(const std::string &path, const char *from) {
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
  // states the version and the canonical name. Its MaximumDeploymentTarget
  // is not used: up to SDK 10.12 it has no patch level ("10.6" instead of
  // 10.6.99), so patch releases such as 10.6.8 would be rejected.
  if (!sdkInfo.version.isSet()) {
    std::string plistData;
    plist::Value plistSettings;

    if (getFileContent(path + "/SDKSettings.plist", plistData) &&
        plist::parse(plistData, plistSettings) &&
        plistSettings["Version"].isString()) {
      sdkInfo.version.set(
          parseOSVersion(plistSettings["Version"].string.c_str(),
                         /*strict=*/true),
          From::SETTINGS_PLIST);

      if (sdkInfo.canonicalName.empty() &&
          plistSettings["CanonicalName"].isString())
        sdkInfo.canonicalName.set(plistSettings["CanonicalName"].string,
                                  From::SETTINGS_PLIST);
    }
  }

  // If neither file provides a version, use the name of the SDK directory
  // as fallback.
  if (!sdkInfo.version.isSet())
    sdkInfo.version.set(parseSDKVersionFromDirName(path),
                        From::DIRECTORY_NAME);

  // SDKs since 11.0 state the maximum as their version with patch level 99
  // (27.3.99), so that any patch release is accepted. SDKs without a maximum
  // get the same.
  if (!sdkInfo.maxDeploymentTarget.isSet() && sdkInfo.version.isSet())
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

std::string findSDKByName(const std::string &sdkDir, const std::string &name) {
  const OSVersion version = parseSDKName(name);
  std::vector<std::string> files = listFiles(sdkDir);
  std::string found;

  if (!version.isSet())
    return found;

  std::sort(files.begin(), files.end());

  for (const std::string &file : files) {
    if (!startsWith(file, "MacOSX") || !endsWith(file, ".sdk"))
      continue;

    const std::string path = sdkDir + "/" + file;

    if (!dirExists(path) ||
        parseSDKName(readSDKInfo(path, "OSXCross").canonicalName) != version)
      continue;

    // An entry named after the version wins at once. Only its own name is
    // checked: MacOSX.sdk does not win, even if it points to the SDK.
    if (parseOSVersion(file.c_str() + strlen("MacOSX")) == version)
      return path;

    if (found.empty())
      found = path;
  }

  return found;
}

void printSDKInfo(const SDKInfo &sdk) {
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

  if (sdk.version.isSet())
    rows.push_back({"version", sdk.version.shortStr(),
                    SDKInfo::getValueSource(sdk.version.from)});
  else
    rows.push_back({"version", "unknown",
                    "not in SDKSettings.json, SDKSettings.plist or the "
                    "directory name"});

  if (sdk.minDeploymentTarget.isSet())
    rows.push_back({"min deployment target",
                    sdk.minDeploymentTarget.displayStr(),
                    SDKInfo::getValueSource(sdk.minDeploymentTarget.from)});

  if (sdk.maxDeploymentTarget.isSet())
    rows.push_back({"max deployment target",
                    sdk.maxDeploymentTarget.displayStr(),
                    SDKInfo::getValueSource(sdk.maxDeploymentTarget.from)});

  rows.push_back({"display name", sdk.displayName,
                  SDKInfo::getValueSource(sdk.displayName.from)});
  rows.push_back({"canonical name", sdk.canonicalName,
                  SDKInfo::getValueSource(sdk.canonicalName.from)});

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

} // namespace sdk
} // namespace tools

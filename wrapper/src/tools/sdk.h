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

#ifndef OSXCROSS_WRAPPER_TOOLS_SDK_H
#define OSXCROSS_WRAPPER_TOOLS_SDK_H

#include <string>

#include "tools/toolchain.h"

namespace tools {
namespace sdk {

using namespace toolchain;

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
  // like one. Only readSDKInfo() sets it, and always together with its
  // source.
  template <typename T> struct Value : T {
    Value() : from(From::UNKNOWN_FROM) {}

    From from;

  private:
    friend SDKInfo readSDKInfo(const std::string &path, const char *from);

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

// The macOS version in the name of an SDK directory, for SDKs without
// SDKSettings.json: 15.4 for "/path/to/MacOSX15.4.sdk"; 0.0 if the name
// does not start with "MacOSX".
OSVersion parseSDKVersionFromDirName(std::string sdkPath);

// The version in an SDK name as given to xcrun -sdk: 15.4 for
// "macosx15.4", 11.0 for "macosx11". ".internal" may follow the version,
// an extension of OSXCross. 0.0 if value is no such name.
OSVersion parseSDKName(const std::string &value);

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
SDKInfo readSDKInfo(const std::string &path, const char *from);

// Finds the installed SDK with a name such as "macosx15.4", as xcrun -sdk
// does, and returns its directory; an empty string if there is none. Only
// the MacOSX*.sdk directories in sdkDir count. If several of them hold the
// SDK, the one named after its version, such as MacOSX15.4.sdk, wins over
// another, such as MacOSX15.sdk.
std::string findSDKByName(const std::string &sdkDir,
                          const std::string &name);

// Prints the values of the SDK and where they come from to the debug output,
// in aligned columns.
void printSDKInfo(const SDKInfo &sdk);

// Returns the last SDK version that supports arch, or 0.0 if no SDK has
// dropped it. SDK 10.14 removed the i386 libraries, so i386 needs SDK 10.13
// or earlier.
inline OSVersion getLastSupportedSDKVersionForArch(Arch arch) {
  switch (arch) {
  case Arch::I386:
    return OSVersion(10, 13);
  default:
    return OSVersion();
  }
}

} // namespace sdk
} // namespace tools

#endif // OSXCROSS_WRAPPER_TOOLS_SDK_H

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
#include <cstring>
#include <iostream>
#include <sstream>

#include "tools/tools.h"
#include "driver/target/target.h"
#include "programs/programs.h"

using namespace tools;
using namespace driver::target;

namespace program {
namespace macos {

int sw_vers(int argc, char **argv, Target &target) {

  auto getProductVer = [&]()->OSVersion {
    char *p = getenv("OSXCROSS_SW_VERS_OSX_VERSION");
    OSVersion osNum;

    if (!p)
      p = getenv("MACOSX_DEPLOYMENT_TARGET");

    if (p)
      osNum = parseOSVersion(p);
    else
      osNum = getDefaultDeploymentTarget();

    if (!osNum.isSet()) {
      // The version is known even if the SDK directory does not exist.
      target.resolveSDK(target.compilerSDKSources(), true);
      osNum = target.sdk.version;
    }

    return osNum;
  };

  // Apple's sw_vers reports "macOS" from 11.0 on and "Mac OS X" before.
  auto getProductName = [&]()->const char * {
    return getProductVer() >= OSVersion(11, 0) ? "macOS" : "Mac OS X";
  };

  // Apple accepts both -name and --name; the latter is the documented form
  // since macOS 11.
  auto isOption = [](const char *arg, const char *name)->bool {
    return (arg[0] == '-' && !strcmp(arg + 1, name)) ||
           (arg[0] == '-' && arg[1] == '-' && !strcmp(arg + 2, name));
  };

  if (argc == 2) {
    std::stringstream str;

    if (isOption(argv[1], "productName")) {
      str << getProductName();
    } else if (isOption(argv[1], "productVersion")) {
      str << getProductVer().displayStr();
    } else if (isOption(argv[1], "productVersionExtra")) {
      // Empty unless a Rapid Security Response is installed.
    } else if (isOption(argv[1], "buildVersion")) {
      str << "0CFFFF";
    } else {
      return 1;
    }

    std::cout << str.str() << std::endl;
  } else if (argc == 1) {
    std::cout << "ProductName:    " << getProductName() << std::endl;
    std::cout << "ProductVersion: " << getProductVer().displayStr()
              << std::endl;
    std::cout << "BuildVersion:   0CFFFF" << std::endl;
  }

  return 0;
}

} // namespace macos
} // namespace program

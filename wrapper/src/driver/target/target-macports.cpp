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

#include "tools/tools.h"
#include "driver/target/target.h"

namespace driver {
namespace target {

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

void Target::addMacPortsArgs(StringVector &macPortsArgs) {
  if (!getenv("OSXCROSS_MP_INC"))
    return;

  std::string macPortsIncludeDir;
  std::string macPortsLibraryDir;
  std::string macPortsFrameworksDir;

  if (!getMacPortsIncludeDir(macPortsIncludeDir))
    return;

  // The options are unused in some modes, for example -L when only
  // compiling.
  StringVector dirs = {"-isystem", macPortsIncludeDir};

  if (getMacPortsLibDir(macPortsLibraryDir)) {
    dirs.push_back("-L");
    dirs.push_back(macPortsLibraryDir);
  }

  if (getMacPortsFrameworksDir(macPortsFrameworksDir)) {
    dirs.push_back("-iframework");
    dirs.push_back(macPortsFrameworksDir);
  }

  addMaybeUnusedArgs(macPortsArgs, dirs);
}

} // namespace target
} // namespace driver

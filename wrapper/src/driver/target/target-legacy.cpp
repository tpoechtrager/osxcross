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

#include "tools/tools.h"
#include "driver/target/target.h"

namespace driver {
namespace target {

bool Target::checkRemovedVariables() const {
  const char *sdkSearchDir = getenv("OSXCROSS_SDK_SEARCH_DIR");

  if (sdkSearchDir && sdkSearchDir[0]) {
    err << "OSXCROSS_SDK_SEARCH_DIR is no longer supported; "
           "set OSXCROSS_SDKROOT to the SDK directory" << err.endl();
    return false;
  }

  return true;
}

bool Target::checkArchsForOldClang() const {
  // findClangVersion() warned if the version is unknown.
  if (hasArch(Arch::X86_64H) && clangVersion.isSet() &&
      clangVersion < ClangVersion(3, 5)) {
    err << "'" << getArchName(Arch::X86_64H) << "' requires clang 3.5 "
        << "(or later)" << err.endl();
    return false;
  }

  return true;
}

bool Target::checkCXXStdlibsForOldClang() const {
  // clang (the C driver) gets no -femulated-tls.
  if (!isClang() || !isCXXDriver() || !clangVersion.isSet() ||
      clangVersion >= ClangVersion(3, 8))
    return true;

  if (std::find(cxxStdlibs.begin(), cxxStdlibs.end(),
                CXXStdlib::GCC_LIBSTDCXX) == cxxStdlibs.end())
    return true;

  err << "'-stdlib=" << getCXXStdlibString(CXXStdlib::GCC_LIBSTDCXX)
      << "' requires clang 3.8 (or later)" << err.endl();
  return false;
}

void Target::warnLegacyDeploymentTargets() const {
  if (lowestDeploymentTarget() >= OSVersion(10, 6) ||
      getenv("OSXCROSS_NO_10_5_DEPRECATION_WARNING"))
    return;

  warn << "deployment targets below macOS 10.6 are unsupported; "
          "the resulting binaries may not work"
       << warn.endl();

  if (!buildFlavor.isLLVM()) {
    note << "the linker may abort with an assertion for these targets"
         << note.endl();
  }

  info << "use the 'osxcross-1.1' branch for older targets" << info.endl();
}

} // namespace target
} // namespace driver

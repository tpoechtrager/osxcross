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

#include "tools/build-config.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>

namespace tools {
namespace buildconfig {

//
// Architectures
//

const char *getSupportedArchsString(Compiler compiler) {
  if (isClang(compiler))
    return OSXCROSS_SUPPORTED_ARCHS;
  if (isGCC(compiler))
    return OSXCROSS_GCC_TARGET_ARCHS;
  abort();
}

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

bool isArchSupported(Compiler compiler, Arch arch) {
  const std::vector<Arch> archs = getSupportedArchs(compiler);
  return std::find(archs.begin(), archs.end(), arch) != archs.end();
}

//
// OSXCross
//

int BuildFlavor::parse(const char *value) {
  if (!value || !*value)
    return UNKNOWN_FLAVOR;
  if (!strcmp(value, "stable"))
    return STABLE;
  if (!strcmp(value, "latest"))
    return LATEST;
  if (!strcmp(value, "llvm"))
    return LLVM;
  return UNKNOWN_FLAVOR;
}

} // namespace buildconfig
} // namespace tools

/***********************************************************************
 *  OSXCross Compiler Wrapper                                          *
 *  Copyright (C) 2026 by Thomas Poechtrager                           *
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

#include "tools/target-tools.h"
#include "target.h"

#include <cstring>
#include <sstream>

namespace targettools {

AppleTriple::AppleTriple()
    : arch(target::getDefaultArch(Compiler::CLANG)),
      vendor(target::getDefaultVendor()), os(target::getDefaultTarget()) {}

std::string AppleTriple::str() const {
  return std::string(getArchName(arch)) + "-" + vendor + "-" + os;
}

Arch getGCCInstallArch(Arch arch) {
  switch (arch) {
  case Arch::ARM64:
    return Arch::AARCH64;
  case Arch::I386:
  case Arch::X86_64:
    return Arch::X86_64;
  default:
    return Arch::UNKNOWN_ARCH;
  }
}

bool AppleTriple::parse(const char *str, bool allowOnlyDarwinAsOsName,
                        bool requireProgramNameAfterOsName) {
  auto fail = [this](const std::string &message) {
    errorMessage = message;
    return false;
  };

  std::istringstream in(str);
  std::string archPart, vendorPart, osPart, programPart;

  // <arch>-<vendor>-<os>[-<programName>]. A '-' at the end leaves an empty
  // part.
  if (!std::getline(in, archPart, '-') || !std::getline(in, vendorPart, '-') ||
      !std::getline(in, osPart, '-') || endsWith(str, "-"))
    return fail("'" + std::string(str) +
                "' is not of the form <arch>-<vendor>-<os>");

  std::getline(in, programPart, '\0'); // everything that is left

  const Arch parsedArch = parseArch(archPart.c_str());

  if (parsedArch == Arch::UNKNOWN_ARCH)
    return fail("unknown architecture '" + archPart + "'");

  if (vendorPart != "apple")
    return fail("unknown vendor '" + vendorPart + "', expected 'apple'");

  const char *osName;

  if (startsWith(osPart, "darwin"))
    osName = "darwin";
  else if (allowOnlyDarwinAsOsName)
    return fail("unknown OS '" + osPart + "', expected 'darwin<version>'");
  else if (startsWith(osPart, "macosx"))
    osName = "macosx";
  else if (startsWith(osPart, "macos"))
    osName = "macos";
  else
    return fail("unknown OS '" + osPart +
                "', expected 'darwin', 'macosx' or 'macos'");

  // The version may be left out, but what follows the name must be one.
  const char *versionStr = osPart.c_str() + strlen(osName);

  if (*versionStr && !parseOSVersion(versionStr, /*strict=*/true).num())
    return fail("invalid version '" + std::string(versionStr) +
                "' in OS '" + osPart + "'");

  if (requireProgramNameAfterOsName && programPart.empty())
    return fail("nothing follows the OS '" + osPart + "'");

  *this = AppleTriple(parsedArch, vendorPart, osPart);
  programName = programPart;
  return true;
}

} // namespace targettools

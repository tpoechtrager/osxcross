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

#include "tools/toolchain.h"
#include "tools/build-config.h"

#include <algorithm>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <sstream>

namespace tools {
namespace toolchain {

//
// Versions
//

OSVersion parseOSVersion(const char *osVer, bool strict) {
  OSVersion osNum;
  int *const parts[] = {&osNum.major, &osNum.minor, &osNum.patch};
  const char *p = osVer;
  bool endsWithNumber = false;

  // Like atoi(), the lenient form skips leading whitespace and a '+', as in
  // MACOSX_DEPLOYMENT_TARGET=" 10.9".
  if (!strict) {
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
      ++p;

    if (*p == '+')
      ++p;
  }

  // Up to three numbers of up to six digits, separated by dots.
  for (int i = 0; i < 3; ++i) {
    int digits = 0;

    for (; *p >= '0' && *p <= '9' && digits < 6; ++p, ++digits)
      *parts[i] = *parts[i] * 10 + (*p - '0');

    endsWithNumber = digits > 0;

    if (!endsWithNumber || *p != '.' || i == 2)
      break;

    ++p;
  }

  // Strict: nothing may follow, not even a dot.
  if (strict && (!endsWithNumber || *p))
    return OSVersion();

  return osNum;
}

bool OSVersion::matchesString(const char *versionStr) const {
  switch (std::count(versionStr, versionStr + strlen(versionStr), '.')) {
  case 0:
    return majorStr() == versionStr;
  case 1:
    return shortStr() == versionStr;
  case 2:
    return str() == versionStr;
  default:
    return false;
  }
}

ClangVersion parseClangVersionFromDirName(const char *name) {
  if (*name < '0' || *name > '9' ||
      strspn(name, "0123456789.") != strlen(name))
    return ClangVersion();

  return parseClangVersion(name);
}

//
// Architectures
//

namespace {

// The names of the architectures, in the order of Arch.
const char *const ArchNames[] = {
  "arm64",
  "arm64e",
  "i386",
  "x86_64",
  "x86_64h",
  "unknown"
};

} // unnamed namespace

const char *getArchName(Arch arch) {
  return ArchNames[arch];
}

Arch parseArch(const char *arch) {
  if (!strcmp(arch, "aarch64")) // treat aarch64 as arm64
    return Arch::ARM64;

  // Clang takes these names for i386 too, but no linker knows them.
  for (const char *name : {"i486", "i586", "i686"}) {
    if (!strcmp(arch, name))
      return Arch::I386;
  }

  size_t i = 0;
  for (auto archName : ArchNames) {
    if (!strcmp(arch, archName)) {
      return static_cast<Arch>(i);
    }
    ++i;
  }

  return Arch::UNKNOWN_ARCH;
}

Arch applyArchBits(Arch arch, int bits) {
  switch (arch) {
  case Arch::I386:
    return bits == 64 ? Arch::X86_64 : arch;
  case Arch::X86_64:
  case Arch::X86_64H:
    return bits == 32 ? Arch::I386 : arch;
  case Arch::ARM64:
  case Arch::ARM64E:
    return bits == 32 ? Arch::UNKNOWN_ARCH : arch;
  default:
    return arch;
  }
}

//
// C++ standard libraries
//

namespace {

// The values of -stdlib=, in the order of CXXStdlib.
const char *const CXXStdlibNames[] = {
  "default",
  "libc++",
  "libstdc++",
  "gcc-libstdc++"
};

} // unnamed namespace

const char *getCXXStdlibString(CXXStdlib cxxStdlib) {
  return CXXStdlibNames[cxxStdlib];
}

bool parseCXXStdlib(const char *name, CXXStdlib &cxxStdlib) {
  size_t i = 0;

  for (auto cxxStdlibName : CXXStdlibNames) {
    if (!strcmp(name, cxxStdlibName)) {
      cxxStdlib = static_cast<CXXStdlib>(i);
      return true;
    }
    ++i;
  }

  return false;
}

StringVector getCXXStdlibStrings() {
  return StringVector(std::begin(CXXStdlibNames), std::end(CXXStdlibNames));
}

//
// macOS names and versions
//

OSVersion parseMacOSName(const std::string &os) {
  for (const char *name : {"macosx", "macos"}) {
    if (startsWith(os, name))
      return parseOSVersion(os.c_str() + strlen(name), /*strict=*/true);
  }

  return OSVersion();
}

// The version of the OS of a triple: 12.3 for macosx12.3 and macos12.3; for
// darwin, the macOS version that belongs to it, 15.4 for darwin24.4. 0.0 if
// there is none, as in "macos", or if it is no macOS version, as in
// "darwin3".
static OSVersion getOSVersion(const std::string &os) {
  if (startsWith(os, "macos"))
    return parseMacOSName(os);

  if (!startsWith(os, "darwin"))
    return OSVersion();

  const OSVersion darwin = parseOSVersion(os.c_str() + strlen("darwin"));
  const int major = darwin.major;
  const int minor = darwin.minor;

  // Darwin 27 and later correspond directly to macOS 27 and later.
  if (major >= 27)
    return OSVersion(major, minor);

  // Darwin 25 corresponds to macOS 26.
  // Darwin 26 was skipped.
  if (major >= 25)
    return OSVersion(major + 1, minor);

  // MacOS 11-15 (Darwin 20-24)
  if (major >= 20) {
    // Adjust for early versions where the minor version was offset by -1

    // Darwin 23.0 => macOS 14.0
    // Darwin 23.1 => macOS 14.1

    // Darwin 22.1 => macOS 13.0
    // Darwin 22.2 => macOS 13.1

    // ...

    // Darwin 22 and 22.0, as in a program name such as
    // x86_64-apple-darwin22-clang, are macOS 13.0 as well.
    return OSVersion(11 + (major - 20),
                     major < 23 && minor > 0 ? minor - 1 : minor);
  }

  // MacOS 10 (Darwin 4 => 10.0, ..., Darwin 19 => 10.15). Darwin 0 to 3
  // and a missing version are no macOS version.
  if (major < 4)
    return OSVersion();

  return OSVersion(10, major - 4);
}

//
// The GCC installation of ./build_gcc.sh
//

const char *getGCCInstallArchName(Arch arch) {
  switch (arch) {
  case Arch::ARM64:
    return "aarch64";
  case Arch::I386:
  case Arch::X86_64:
    return "x86_64";
  default:
    return nullptr;
  }
}

//
// AppleTriple
//

AppleTriple::AppleTriple()
    : AppleTriple(buildconfig::getDefaultArch(Compiler::CLANG),
                  buildconfig::getDefaultVendor(),
                  buildconfig::getDefaultTarget()) {}

AppleTriple::AppleTriple(Arch arch, const std::string &vendor,
                         const std::string &os)
    : arch(arch), vendor(vendor), os(os), osVersion(getOSVersion(os)) {}

std::string AppleTriple::str() const {
  return std::string(getArchName(arch)) + "-" + vendor + "-" + os;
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

  // The version may be left out, but what follows the name must be one,
  // and for darwin, one of macOS.
  const char *versionStr = osPart.c_str() + strlen(osName);

  if (*versionStr && (!parseOSVersion(versionStr, /*strict=*/true).num() ||
                      !getOSVersion(osPart).num()))
    return fail("invalid version '" + std::string(versionStr) +
                "' in OS '" + osPart + "'");

  if (requireProgramNameAfterOsName && programPart.empty())
    return fail("nothing follows the OS '" + osPart + "'");

  *this = AppleTriple(parsedArch, vendorPart, osPart);
  programName = programPart;
  return true;
}

} // namespace toolchain
} // namespace tools

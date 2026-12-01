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

// AppleTriple and AppleTriple::parse(): the triples of program names and of
// -target.

#include <string>

#include "framework/test.h"
#include "tests/toolchain-text.h"
#include "tools/toolchain.h"

using namespace tools::toolchain;

TEST("str() writes <arch>-<vendor>-<os>") {
  CHECK_EQ(AppleTriple(Arch::ARM64, "apple", "darwin27.3").str(),
           "arm64-apple-darwin27.3");
  CHECK_EQ(AppleTriple(Arch::X86_64, "apple", "darwin24").str(),
           "x86_64-apple-darwin24");
  CHECK_EQ(AppleTriple(Arch::I386, "apple", "darwin10").str(),
           "i386-apple-darwin10");
  CHECK_EQ(AppleTriple(Arch::X86_64H, "apple", "darwin13").str(),
           "x86_64h-apple-darwin13");
  // The program name is not part of the triple.
  AppleTriple t(Arch::X86_64, "apple", "darwin24.4");
  t.programName = "clang";
  CHECK_EQ(t.str(), "x86_64-apple-darwin24.4");
}

TEST("getGCCInstallArchName") {
  // GCC calls arm64 aarch64.
  CHECK_EQ(std::string(getGCCInstallArchName(Arch::ARM64)), "aarch64");
  CHECK_EQ(std::string(getGCCInstallArchName(Arch::X86_64)), "x86_64");
  // i386 is a multilib of the x86_64 GCC.
  CHECK_EQ(std::string(getGCCInstallArchName(Arch::I386)), "x86_64");
  CHECK(getGCCInstallArchName(Arch::ARM64E) == nullptr);
  CHECK(getGCCInstallArchName(Arch::X86_64H) == nullptr);
  CHECK(getGCCInstallArchName(Arch::UNKNOWN_ARCH) == nullptr);
}

TEST("the tool in a program name is programName") {
  AppleTriple t;
  REQUIRE(t.parse("x86_64-apple-darwin24.4-clang++-libc++"));
  CHECK_EQ(t.arch, Arch::X86_64);
  CHECK_EQ(t.vendor, "apple");
  CHECK_EQ(t.os, "darwin24.4");
  CHECK_EQ(t.programName, "clang++-libc++");
}

TEST("macos and macosx") {
  AppleTriple t;
  REQUIRE(t.parse("arm64-apple-macosx12.3"));
  CHECK_EQ(t.arch, Arch::ARM64);
  CHECK_EQ(t.os, "macosx12.3");
  CHECK_EQ(t.programName, "");

  REQUIRE(t.parse("x86_64-apple-macos13-simulator"));
  CHECK_EQ(t.programName, "simulator");
}

TEST("the OS may have no version") {
  AppleTriple t;
  REQUIRE(t.parse("arm64-apple-macos"));
  REQUIRE(t.parse("arm64-apple-darwin"));
}

TEST("aarch64 is arm64") {
  AppleTriple t;
  REQUIRE(t.parse("aarch64-apple-darwin27"));
  CHECK_EQ(t.arch, Arch::ARM64);
}

TEST("only known architectures, apple and macOS count") {
  AppleTriple t;
  for (const char *str :
       {"", "x86_64", "x86_64-apple", "o64-clang", "o64-clang++-libc++",
        "armv7-apple-darwin27", "x86_64-unknown-darwin27",
        "x86_64-apple-ios17", "x86_64-pc-linux-gnu", "x86_64--darwin27",
        "-apple-darwin27", "x86_64-apple-", "x86_64-apple-darwin27-"})
    CHECK(!t.parse(str));
}

TEST("osVersion is the macOS version of os") {
  const struct {
    const char *os;
    OSVersion version;
  } cases[] = {
    {"macos13", OSVersion(13, 0)},      {"macosx13", OSVersion(13, 0)},
    {"macosx12.3", OSVersion(12, 3)},   {"macos14.1.2", OSVersion(14, 1, 2)},
    {"macosx10.13", OSVersion(10, 13)}, {"macos", OSVersion()},
    {"macosx", OSVersion()},            {"darwin", OSVersion()},
    // Darwin 4 to 19 are 10.0 to 10.15.
    {"darwin4", OSVersion(10, 0)},      {"darwin8", OSVersion(10, 4)},
    {"darwin17", OSVersion(10, 13)},    {"darwin19", OSVersion(10, 15)},
    // Darwin 20 to 22 had the minor version offset by one.
    {"darwin20", OSVersion(11, 0)},     {"darwin20.1", OSVersion(11, 0)},
    {"darwin20.2", OSVersion(11, 1)},   {"darwin21.4", OSVersion(12, 3)},
    {"darwin22", OSVersion(13, 0)},     {"darwin22.0", OSVersion(13, 0)},
    {"darwin22.2", OSVersion(13, 1)},
    // Darwin 23 and 24 did not.
    {"darwin23", OSVersion(14, 0)},     {"darwin23.1", OSVersion(14, 1)},
    {"darwin24.4", OSVersion(15, 4)},
    // Darwin 25 is macOS 26, Darwin 26 was skipped, then they agree.
    {"darwin25", OSVersion(26, 0)},     {"darwin25.5", OSVersion(26, 5)},
    {"darwin27", OSVersion(27, 0)},     {"darwin27.3", OSVersion(27, 3)},
    // No macOS version.
    {"darwin3", OSVersion()},           {"ios17", OSVersion()},
  };

  for (const auto &c : cases) {
    const AppleTriple t(Arch::X86_64, "apple", c.os);
    CHECK(t.osVersion == c.version);
  }
}

TEST("parse() and the build's triple set osVersion") {
  AppleTriple t;
  // The build of the unit tests is for darwin27.3.
  CHECK_EQ(t.os, "darwin27.3");
  CHECK_EQ(t.osVersion, OSVersion(27, 3));

  REQUIRE(t.parse("arm64-apple-macosx12.3"));
  CHECK_EQ(t.osVersion, OSVersion(12, 3));
  REQUIRE(t.parse("arm64-apple-darwin22.2-clang"));
  CHECK_EQ(t.osVersion, OSVersion(13, 1));
  REQUIRE(t.parse("arm64-apple-macos"));
  CHECK_EQ(t.osVersion, OSVersion());

  // A failure leaves it as it is.
  CHECK(!t.parse("arm64-apple-macos12x"));
  CHECK_EQ(t.os, "macos");
  CHECK_EQ(t.osVersion, OSVersion());
}

TEST("darwin4 is the first macOS version") {
  AppleTriple t;
  CHECK(t.parse("x86_64-apple-darwin4"));
  CHECK_EQ(t.osVersion, OSVersion(10, 0));
}

TEST("allowOnlyDarwinAsOsName accepts darwin only") {
  AppleTriple t;
  CHECK(t.parse("x86_64-apple-darwin24.4-clang", true));
  CHECK(!t.parse("x86_64-apple-macosx12-clang", true));
  CHECK(!t.parse("arm64-apple-macos12", true));
}

TEST("errorMessage says why it is no Apple triple") {
  struct Case {
    const char *str;
    bool allowOnlyDarwinAsOsName;
    const char *message;
  };
  const Case cases[] = {
    {"x86_64-apple", false,
     "'x86_64-apple' is not of the form <arch>-<vendor>-<os>"},
    {"x86_64-apple-darwin27-", false,
     "'x86_64-apple-darwin27-' is not of the form <arch>-<vendor>-<os>"},
    {"armv7-apple-darwin27", false, "unknown architecture 'armv7'"},
    {"-apple-darwin27", false, "unknown architecture ''"},
    {"x86_64-pc-linux-gnu", false, "unknown vendor 'pc', expected 'apple'"},
    {"x86_64-apple-ios17", false,
     "unknown OS 'ios17', expected 'darwin', 'macosx' or 'macos'"},
    {"x86_64-apple-macosx12", true,
     "unknown OS 'macosx12', expected 'darwin<version>'"},
    {"x86_64-apple-darwinfoo", false,
     "invalid version 'foo' in OS 'darwinfoo'"},
    {"x86_64-apple-macosx12abc", false,
     "invalid version '12abc' in OS 'macosx12abc'"},
    {"x86_64-apple-macos12.", false,
     "invalid version '12.' in OS 'macos12.'"},
    // Darwin 0 to 3 have no macOS version.
    {"x86_64-apple-darwin3", false, "invalid version '3' in OS 'darwin3'"},
    {"x86_64-apple-darwin0", false, "invalid version '0' in OS 'darwin0'"},
    {"x86_64-apple-macos0", false, "invalid version '0' in OS 'macos0'"},
  };

  for (const Case &c : cases) {
    AppleTriple t;
    CHECK(!t.parse(c.str, c.allowOnlyDarwinAsOsName));
    CHECK_EQ(t.errorMessage, c.message);
  }
}

TEST("errorMessage is empty on success, also after a failure") {
  AppleTriple t;
  CHECK(!t.parse("armv7-apple-darwin27"));
  REQUIRE(t.parse("arm64-apple-darwin27"));
  CHECK_EQ(t.errorMessage, "");
}

TEST("a failure only sets errorMessage") {
  AppleTriple t(Arch::ARM64, "apple", "darwin27");
  t.programName = "clang";
  CHECK(!t.parse("armv7-apple-darwin24.4-gcc"));
  CHECK(t.arch == Arch::ARM64);
  CHECK_EQ(t.os, "darwin27");
  CHECK_EQ(t.programName, "clang");
}

TEST("requireProgramNameAfterOsName needs a name") {
  AppleTriple t;
  CHECK(t.parse("x86_64-apple-darwin24.4-clang", false, true));
  CHECK_EQ(t.programName, "clang");
  CHECK(!t.parse("x86_64-apple-darwin24.4", false, true));
  CHECK_EQ(t.errorMessage, "nothing follows the OS 'darwin24.4'");
  CHECK(t.parse("x86_64-apple-darwin24.4"));
}

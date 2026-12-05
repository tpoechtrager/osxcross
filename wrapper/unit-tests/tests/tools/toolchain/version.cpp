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

// OSVersion, parseOSVersion and the GCC, Clang and LLVM versions.

#include <type_traits>

#include "framework/test.h"
#include "tests/toolchain-text.h"
#include "tools/toolchain.h"

using namespace tools::toolchain;

namespace {

// Checks all three parts of a version.
#define CHECK_VERSION(version, majorValue, minorValue, patchValue)           \
  do {                                                                       \
    CHECK_EQ((version).major, majorValue);                                   \
    CHECK_EQ((version).minor, minorValue);                                   \
    CHECK_EQ((version).patch, patchValue);                                   \
  } while (0)

} // unnamed namespace

//
// parseOSVersion
//

TEST("parseOSVersion with one to three numbers") {
  CHECK_VERSION(parseOSVersion("10.13.6"), 10, 13, 6);
  CHECK_VERSION(parseOSVersion("10.5.8"), 10, 5, 8);
  CHECK_VERSION(parseOSVersion("27.3"), 27, 3, 0);
  CHECK_VERSION(parseOSVersion("11"), 11, 0, 0);
  CHECK_VERSION(parseOSVersion("0"), 0, 0, 0);
  CHECK_VERSION(parseOSVersion("10.16"), 10, 16, 0);
}

TEST("parseOSVersion without a version gives 0.0") {
  CHECK_VERSION(parseOSVersion(""), 0, 0, 0);
  CHECK_VERSION(parseOSVersion("abc"), 0, 0, 0);
  CHECK_VERSION(parseOSVersion("."), 0, 0, 0);
  CHECK_VERSION(parseOSVersion("-1"), 0, 0, 0);
  CHECK_VERSION(parseOSVersion("v10.9"), 0, 0, 0);
  CHECK_VERSION(parseOSVersion("default"), 0, 0, 0);
  CHECK_EQ(parseOSVersion(""), OSVersion());
}

TEST("parseOSVersion lenient stops at the first foreign character") {
  CHECK_VERSION(parseOSVersion("10.4u"), 10, 4, 0);
  CHECK_VERSION(parseOSVersion("10.9beta"), 10, 9, 0);
  CHECK_VERSION(parseOSVersion("10,14"), 10, 0, 0);
  CHECK_VERSION(parseOSVersion("10.9."), 10, 9, 0);
  CHECK_VERSION(parseOSVersion("10..9"), 10, 0, 0);
  CHECK_VERSION(parseOSVersion("12.0-rc"), 12, 0, 0);
  CHECK_VERSION(parseOSVersion("4.2.1 (Apple)"), 4, 2, 1);
  // A version has at most three numbers.
  CHECK_VERSION(parseOSVersion("1.2.3.4"), 1, 2, 3);
}

TEST("parseOSVersion reads the version of an SDK directory name") {
  // MacOSX10.4u.sdk, MacOSX15.4.sdk: the part after "MacOSX".
  CHECK_VERSION(parseOSVersion("10.4u.sdk"), 10, 4, 0);
  CHECK_VERSION(parseOSVersion("15.4.sdk"), 15, 4, 0);
  CHECK_VERSION(parseOSVersion("11.sdk"), 11, 0, 0);
}

TEST("parseOSVersion leading zeros") {
  CHECK_VERSION(parseOSVersion("010.09"), 10, 9, 0);
  CHECK_VERSION(parseOSVersion("10.09.007"), 10, 9, 7);
  CHECK_VERSION(parseOSVersion("00"), 0, 0, 0);
}

TEST("parseOSVersion lenient skips leading space and plus") {
  // As atoi() does, for MACOSX_DEPLOYMENT_TARGET=" 10.9".
  CHECK_VERSION(parseOSVersion(" 10.9"), 10, 9, 0);
  CHECK_VERSION(parseOSVersion("\t\n 10.9"), 10, 9, 0);
  CHECK_VERSION(parseOSVersion("+10.9"), 10, 9, 0);
  CHECK_VERSION(parseOSVersion(" +10.9"), 10, 9, 0);
  CHECK_VERSION(parseOSVersion("+ 10.9"), 0, 0, 0);
}

TEST("parseOSVersion strict accepts one to three numbers") {
  CHECK_VERSION(parseOSVersion("10.13.6", true), 10, 13, 6);
  CHECK_VERSION(parseOSVersion("27.3", true), 27, 3, 0);
  CHECK_VERSION(parseOSVersion("11", true), 11, 0, 0);
  CHECK_VERSION(parseOSVersion("10.09", true), 10, 9, 0);
  CHECK_VERSION(parseOSVersion("999999.999999.999999", true), 999999, 999999,
                999999);
}

TEST("parseOSVersion strict rejects everything else") {
  const char *const invalid[] = {
    "",       " ",        " 10.9",  "10.9 ",   "+10.9",  "-10.9",
    "10.9beta", "10,14",  "10.4u",  "10.",     ".10",    "10..9",
    "10.9.",  "1.2.3.4",  "1.2.3.", "abc",     "10.9\n", "1e3",
    "0x10",   "1234567",  "10.1234567"
  };

  for (const char *text : invalid) {
    ut::Context context(ut::quote(text));
    const OSVersion version = parseOSVersion(text, /*strict=*/true);
    CHECK(!version.isSet());
  }
}

TEST("parseOSVersion is not confused by an embedded NUL") {
  const std::string text("10.9\0" "8", 5);
  CHECK_VERSION(parseOSVersion(text.c_str(), /*strict=*/true), 10, 9, 0);
}

//
// OSVersion
//

TEST("default constructed version is 0.0.0") {
  const OSVersion version;
  CHECK_VERSION(version, 0, 0, 0);
  CHECK(!version.isSet());
}

TEST("comparison operators order by major, minor and patch") {
  const OSVersion v1009(10, 9), v1010(10, 10), v1013(10, 13), v11(11, 0);
  const OSVersion v1009p1(10, 9, 1);

  CHECK(v1009 < v1010);
  CHECK(v1010 < v1013);
  CHECK(v1013 < v11);
  CHECK(v1009 < v1009p1);
  CHECK(v1009p1 < v1010);
  CHECK(v11 > v1013);
  CHECK(v1010 > v1009p1);
  CHECK(!(v1009 > v1009));
  CHECK(!(v1009 < v1009));
  CHECK(v1009 <= v1009);
  CHECK(v1009 >= v1009);
  CHECK(v1009 <= v1010);
  CHECK(v1010 >= v1009);
  CHECK(!(v1010 <= v1009));
  CHECK(!(v1009 >= v1010));
  CHECK_EQ(v1009, OSVersion(10, 9, 0));
  CHECK(v1009 != v1009p1);
  CHECK(!(v1009 != OSVersion(10, 9)));
  CHECK(OSVersion(9, 99, 99) < OSVersion(10, 0));
}

TEST("str, shortStr, majorStr and displayStr") {
  const OSVersion v1013p6(10, 13, 6);
  CHECK_EQ(v1013p6.str(), "10.13.6");
  CHECK_EQ(v1013p6.shortStr(), "10.13");
  CHECK_EQ(v1013p6.majorStr(), "10");
  CHECK_EQ(v1013p6.displayStr(), "10.13.6");

  const OSVersion v12(12, 0);
  CHECK_EQ(v12.str(), "12.0.0");
  CHECK_EQ(v12.shortStr(), "12.0");
  CHECK_EQ(v12.majorStr(), "12");
  CHECK_EQ(v12.displayStr(), "12.0");

  const OSVersion v2731(27, 3, 1);
  CHECK_EQ(v2731.displayStr(), "27.3.1");
  CHECK_EQ(OSVersion(27, 3).displayStr(), "27.3");

  const OSVersion none;
  CHECK_EQ(none.str(), "0.0.0");
  CHECK_EQ(none.displayStr(), "0.0");
}

TEST("num packs the version as major*10000+minor*100+patch") {
  CHECK_EQ(OSVersion(10, 13, 6).num(), 101306);
  CHECK_EQ(OSVersion(12, 0).num(), 120000);
  CHECK_EQ(OSVersion(27, 3, 99).num(), 270399);
  CHECK_EQ(OSVersion().num(), 0);
}

TEST("isSet is false only for 0.0.0") {
  CHECK(!OSVersion().isSet());
  CHECK(OSVersion(0, 0, 1).isSet());
  CHECK(OSVersion(10, 4).isSet());
}

TEST("matchesString") {
  const OSVersion v(10, 9, 0);

  CHECK(v.matchesString("10"));
  CHECK(v.matchesString("10.9"));
  CHECK(v.matchesString("10.9.0"));

  CHECK(!v.matchesString("10.09"));
  CHECK(!v.matchesString("10.9.1"));
  CHECK(!v.matchesString("10.09.0"));
  CHECK(!v.matchesString("11"));
  CHECK(!v.matchesString("10.10"));
  CHECK(!v.matchesString("10.9.0.0"));
  CHECK(!v.matchesString(""));
  CHECK(!v.matchesString("10.9 "));
  CHECK(!v.matchesString("abc"));
  CHECK(!v.matchesString(" 10.9"));

  CHECK(OSVersion(12, 0).matchesString("12.0"));
  CHECK(!OSVersion(12, 0).matchesString("12.00"));
  CHECK(OSVersion(27, 3, 1).matchesString("27.3.1"));
  CHECK(!OSVersion(27, 3, 1).matchesString("27.3.2"));
}

//
// GCC, Clang and LLVM versions
//

TEST("parseGCCVersion") {
  CHECK_VERSION(parseGCCVersion("16"), 16, 0, 0);
  CHECK_VERSION(parseGCCVersion("16.2.1"), 16, 2, 1);
  CHECK_VERSION(parseGCCVersion("4.2.1"), 4, 2, 1);
  CHECK_VERSION(parseGCCVersion("12.4.0"), 12, 4, 0);
  CHECK_VERSION(parseGCCVersion("9.5.0-extra"), 9, 5, 0);
  CHECK_VERSION(parseGCCVersion(""), 0, 0, 0);
  CHECK(parseGCCVersion("12.2.0") < parseGCCVersion("16"));
  CHECK(parseGCCVersion("4.2.1") < parseGCCVersion("4.9"));
}

TEST("parseClangVersion") {
  CHECK_VERSION(parseClangVersion("23.1.5"), 23, 1, 5);
  CHECK_VERSION(parseClangVersion("14.0.6"), 14, 0, 6);
  CHECK_VERSION(parseClangVersion("3.8"), 3, 8, 0);
  CHECK_VERSION(parseClangVersion("17"), 17, 0, 0);
  CHECK_VERSION(parseClangVersion("64bit"), 64, 0, 0);
  CHECK(parseClangVersion("16.0.6") < ClangVersion(17, 0));
  CHECK(parseClangVersion("17.0.6") >= ClangVersion(17, 0));
  CHECK(parseClangVersion("3.5.2") >= ClangVersion(3, 5));
  CHECK(parseClangVersion("3.4.2") < ClangVersion(3, 5));
}

TEST("parseClangVersionFromDirName") {
  CHECK_VERSION(parseClangVersionFromDirName("18"), 18, 0, 0);
  CHECK_VERSION(parseClangVersionFromDirName("15.0.7"), 15, 0, 7);
  CHECK_VERSION(parseClangVersionFromDirName("23.1"), 23, 1, 0);
  // Names that parseClangVersion() would read as a version.
  CHECK_VERSION(parseClangVersionFromDirName("64bit"), 0, 0, 0);
  CHECK_VERSION(parseClangVersionFromDirName("18-rc1"), 0, 0, 0);
  CHECK_VERSION(parseClangVersionFromDirName("18 "), 0, 0, 0);
  CHECK_VERSION(parseClangVersionFromDirName(".18"), 0, 0, 0);
  CHECK_VERSION(parseClangVersionFromDirName("include"), 0, 0, 0);
  CHECK_VERSION(parseClangVersionFromDirName(""), 0, 0, 0);
}

TEST("parseLLVMVersion") {
  CHECK_VERSION(parseLLVMVersion("21.1.0"), 21, 1, 0);
  CHECK_VERSION(parseLLVMVersion("22"), 22, 0, 0);
  CHECK_VERSION(parseLLVMVersion("x"), 0, 0, 0);
  CHECK(parseLLVMVersion("20.1.8") < parseLLVMVersion("21.1.0"));
}

TEST("GCC, Clang and LLVM versions are OSVersions") {
  CHECK((std::is_same<GCCVersion, OSVersion>::value));
  CHECK((std::is_same<ClangVersion, OSVersion>::value));
  CHECK((std::is_same<LLVMVersion, OSVersion>::value));
}

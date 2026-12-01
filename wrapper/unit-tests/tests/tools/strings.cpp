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

// String and path helpers: endsWith, the ':'-separated path lists, file
// names and directories, escapePath and appendUTF8.

#include <climits>
#include <string>
#include <vector>

#include <unistd.h>

#include "framework/test.h"
#include "tools/tools.h"

using namespace tools;

//
// endsWith
//

TEST("endsWith") {
  CHECK(endsWith("abc", "bc"));
  CHECK(endsWith("abc", "abc"));
  CHECK(endsWith("abc", "c"));
  CHECK(endsWith("abc", ""));
  CHECK(endsWith("", ""));
  CHECK(endsWith("clang++-libc++", "-libc++"));

  CHECK(!endsWith("", "a"));
  CHECK(!endsWith("bc", "abc"));
  CHECK(!endsWith("abc", "ab"));
  CHECK(!endsWith("abc", "BC"));
  CHECK(!endsWith("abc", "bcd"));
}

TEST("endsWith with embedded NUL") {
  const std::string text("ab\0cd", 5);
  CHECK(endsWith(text, std::string("\0cd", 3)));
  CHECK(!endsWith(text, std::string("\0ce", 3)));
}

//
// splitPath
//

TEST("splitPath of a list") {
  const std::vector<std::string> dirs = splitPath("/usr/bin:/bin:/opt/x y");
  REQUIRE(dirs.size() == 3);
  CHECK_EQ(dirs[0], "/usr/bin");
  CHECK_EQ(dirs[1], "/bin");
  CHECK_EQ(dirs[2], "/opt/x y");
}

TEST("splitPath of one element") {
  const std::vector<std::string> dirs = splitPath("/usr/bin");
  REQUIRE(dirs.size() == 1);
  CHECK_EQ(dirs[0], "/usr/bin");
}

TEST("splitPath skips empty elements") {
  CHECK_EQ(splitPath("").size(), 0);
  CHECK_EQ(splitPath(":").size(), 0);
  CHECK_EQ(splitPath("::::").size(), 0);

  const std::vector<std::string> dirs = splitPath(":a::b:");
  REQUIRE(dirs.size() == 2);
  CHECK_EQ(dirs[0], "a");
  CHECK_EQ(dirs[1], "b");
}

TEST("splitPath keeps the elements as they are") {
  // No unescaping and no trimming: "a\" and " b" are elements.
  const std::vector<std::string> dirs = splitPath("a\\: b/:c/");
  REQUIRE(dirs.size() == 3);
  CHECK_EQ(dirs[0], "a\\");
  CHECK_EQ(dirs[1], " b/");
  CHECK_EQ(dirs[2], "c/");
}

//
// joinPath, escapePath and hasPath
//

TEST("escapePath escapes what a shell or a path list reads") {
  CHECK_EQ(escapePath(""), "");
  CHECK_EQ(escapePath("/usr/bin"), "/usr/bin");
  CHECK_EQ(escapePath("a b"), "a\\ b");
  CHECK_EQ(escapePath("a:b"), "a\\:b");
  CHECK_EQ(escapePath("a;b"), "a\\;b");
  CHECK_EQ(escapePath("a\\b"), "a\\\\b");
  CHECK_EQ(escapePath("a\"b"), "a\\\"b");
  CHECK_EQ(escapePath("a'b"), "a\\'b");
  CHECK_EQ(escapePath("a$b"), "a\\$b");
  CHECK_EQ(escapePath("(a)"), "\\(a\\)");
  CHECK_EQ(escapePath("  "), "\\ \\ ");
  CHECK_EQ(escapePath("a-b_c.d/e+f~g,h@i=j"), "a-b_c.d/e+f~g,h@i=j");
}

TEST("joinPath joins with ':' and escapes each element") {
  CHECK_EQ(joinPath(std::vector<std::string>()), "");
  CHECK_EQ(joinPath({"/usr/bin"}), "/usr/bin");
  CHECK_EQ(joinPath({"/usr/bin", "/bin"}), "/usr/bin:/bin");
  CHECK_EQ(joinPath({"/opt/a b", "/c:d"}), "/opt/a\\ b:/c\\:d");
}

TEST("joinPath keeps an empty element") {
  CHECK_EQ(joinPath({"a", "", "b"}), "a::b");
  CHECK_EQ(joinPath({""}), "");
  CHECK_EQ(joinPath({"", ""}), ":");
}

TEST("hasPath compares whole elements") {
  const std::vector<std::string> path = {"/usr/bin", "/bin", ""};
  CHECK(hasPath(path, "/usr/bin"));
  CHECK(hasPath(path, "/bin"));
  CHECK(hasPath(path, ""));
  CHECK(!hasPath(path, "/usr"));
  CHECK(!hasPath(path, "/usr/bin/"));
  CHECK(!hasPath(path, "/BIN"));
  CHECK(!hasPath(path, "bin"));
  CHECK(!hasPath(std::vector<std::string>(), "/bin"));
  CHECK(!hasPath(std::vector<std::string>(), ""));
}

//
// File names and directories
//

TEST("getFileName") {
  CHECK_EQ(std::string(getFileName("/usr/bin/clang")), "clang");
  CHECK_EQ(std::string(getFileName("clang")), "clang");
  CHECK_EQ(std::string(getFileName("a/b")), "b");
  CHECK_EQ(std::string(getFileName("/clang")), "clang");
  CHECK_EQ(std::string(getFileName("a/b/")), "");
  CHECK_EQ(std::string(getFileName("/")), "");
  CHECK_EQ(std::string(getFileName("")), "");
  CHECK_EQ(std::string(getFileName("a//b")), "b");
}

TEST("getFileName of a std::string points into the string") {
  const std::string path = "/usr/bin/clang";
  const char *name = getFileName(path);
  CHECK_EQ(name - path.c_str(), 9);
}

TEST("makeAbsolutePath") {
  char cwd[PATH_MAX];
  REQUIRE(getcwd(cwd, sizeof(cwd)) != nullptr);

  CHECK_EQ(makeAbsolutePath("/usr/bin"), "/usr/bin");
  CHECK_EQ(makeAbsolutePath("/"), "/");
  CHECK_EQ(makeAbsolutePath(""), "");
  CHECK_EQ(makeAbsolutePath("MacOSX.sdk"), std::string(cwd) + "/MacOSX.sdk");
  // Nothing is resolved: "..", "." and symlinks stay as they are.
  CHECK_EQ(makeAbsolutePath("../SDK/MacOSX.sdk"),
           std::string(cwd) + "/../SDK/MacOSX.sdk");
  CHECK_EQ(makeAbsolutePath("./a"), std::string(cwd) + "/./a");
}

TEST("getDirName") {
  CHECK_EQ(getDirName("/usr/bin/clang"), "/usr/bin");
  CHECK_EQ(getDirName("a/b"), "a");
  CHECK_EQ(getDirName("a/b/c"), "a/b");
  CHECK_EQ(getDirName("/usr"), "/");
  CHECK_EQ(getDirName("/clang"), "/");
  CHECK_EQ(getDirName("/"), "/");
  CHECK_EQ(getDirName("clang"), ".");
  CHECK_EQ(getDirName(""), ".");
  CHECK_EQ(getDirName("./clang"), ".");
  CHECK_EQ(getDirName("../clang"), "..");
  // Everything before the last '/': a trailing '/' ends the name.
  CHECK_EQ(getDirName("a/b/"), "a/b");
}

TEST("stripFileName removes the last element") {
  std::string path = "/usr/bin/clang";
  stripFileName(path);
  CHECK_EQ(path, "/usr/bin");

  path = "a/b";
  stripFileName(path);
  CHECK_EQ(path, "a");

  path = "/opt/llvm/bin/";
  stripFileName(path);
  CHECK_EQ(path, "/opt/llvm/bin");
}

TEST("stripFileName leaves a name without a directory alone") {
  std::string path = "clang";
  stripFileName(path);
  CHECK_EQ(path, "clang");

  path = "";
  stripFileName(path);
  CHECK_EQ(path, "");

  path = "/";
  stripFileName(path);
  CHECK_EQ(path, "/");
}

// The directory of "/clang" is "/", as getDirName() says. stripFileName()
// leaves "/clang" as it is, so a compiler directly in the root directory
// would have "/clang" as its directory. Nothing documents what it should
// do, but it is the only caller that passes a path to a file and wants the
// directory, like getDirName().
TEST("stripFileName of a file in /") {
  std::string path = "/clang";
  stripFileName(path);
  CHECK_EQ(path, "/");
}

//
// appendUTF8
//

namespace {

std::string utf8(unsigned code) {
  std::string out;
  appendUTF8(out, code);
  return out;
}

} // unnamed namespace

TEST("one byte up to 0x7F") {
  CHECK_EQ(utf8(0), std::string("\0", 1));
  CHECK_EQ(utf8('A'), "A");
  CHECK_EQ(utf8(0x7F), "\x7f");
}

TEST("two bytes from 0x80 to 0x7FF") {
  CHECK_EQ(utf8(0x80), "\xc2\x80");
  CHECK_EQ(utf8(0xE9), "\xc3\xa9");
  CHECK_EQ(utf8(0x7FF), "\xdf\xbf");
}

TEST("three bytes from 0x800 to 0xFFFF") {
  CHECK_EQ(utf8(0x800), "\xe0\xa0\x80");
  CHECK_EQ(utf8(0x20AC), "\xe2\x82\xac");
  CHECK_EQ(utf8(0xD7FF), "\xed\x9f\xbf");
  CHECK_EQ(utf8(0xE000), "\xee\x80\x80");
  CHECK_EQ(utf8(0xFFFF), "\xef\xbf\xbf");
}

TEST("four bytes from 0x10000 to 0x10FFFF") {
  CHECK_EQ(utf8(0x10000), "\xf0\x90\x80\x80");
  CHECK_EQ(utf8(0x1F600), "\xf0\x9f\x98\x80");
  CHECK_EQ(utf8(0x10FFFF), "\xf4\x8f\xbf\xbf");
}

TEST("appendUTF8 appends") {
  std::string out = "x";
  appendUTF8(out, 0xE9);
  appendUTF8(out, 'y');
  CHECK_EQ(out, "x\xc3\xa9y");
}

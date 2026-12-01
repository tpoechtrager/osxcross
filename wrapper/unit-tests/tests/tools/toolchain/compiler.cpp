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

// The identification of the compiler from its name.

#include <string>

#include "framework/test.h"
#include "tools/toolchain.h"

using namespace tools::toolchain;

TEST("getCompilerIdentifier of the compiler names") {
  CHECK_EQ(getCompilerIdentifier("clang"), Compiler::CLANG);
  CHECK_EQ(getCompilerIdentifier("clang++"), Compiler::CLANGXX);
  CHECK_EQ(getCompilerIdentifier("gcc"), Compiler::GCC);
  CHECK_EQ(getCompilerIdentifier("g++"), Compiler::GXX);
}

TEST("getCompilerIdentifier ignores a suffix") {
  // The tool name after the target: "clang++-libc++", "gcc-12".
  CHECK_EQ(getCompilerIdentifier("clang++-libc++"), Compiler::CLANGXX);
  CHECK_EQ(getCompilerIdentifier("clang++-stdc++"), Compiler::CLANGXX);
  CHECK_EQ(getCompilerIdentifier("clang++-gstdc++"), Compiler::CLANGXX);
  CHECK_EQ(getCompilerIdentifier("clang-16"), Compiler::CLANG);
  CHECK_EQ(getCompilerIdentifier("g++-libc++"), Compiler::GXX);
  CHECK_EQ(getCompilerIdentifier("gcc-12"), Compiler::GCC);
}

TEST("getCompilerIdentifier of other names") {
  CHECK_EQ(getCompilerIdentifier(""), Compiler::UNKNOWN_COMPILER);
  CHECK_EQ(getCompilerIdentifier("cc"), Compiler::UNKNOWN_COMPILER);
  CHECK_EQ(getCompilerIdentifier("c++"), Compiler::UNKNOWN_COMPILER);
  CHECK_EQ(getCompilerIdentifier("xcrun"), Compiler::UNKNOWN_COMPILER);
  CHECK_EQ(getCompilerIdentifier("Clang"), Compiler::UNKNOWN_COMPILER);
  CHECK_EQ(getCompilerIdentifier("cla"), Compiler::UNKNOWN_COMPILER);
  CHECK_EQ(getCompilerIdentifier("g+"), Compiler::UNKNOWN_COMPILER);
  CHECK_EQ(getCompilerIdentifier("ld"), Compiler::UNKNOWN_COMPILER);
}

// The function takes the name after the target ("clang++-libc++"). The
// whole program name is split by the wrapper's main(); the driver tests
// check that with "o64-clang++-libc++" and the like.
TEST("getCompilerIdentifier needs the name without the target") {
  CHECK_EQ(getCompilerIdentifier("o64-clang++-libc++"),
           Compiler::UNKNOWN_COMPILER);
  CHECK_EQ(getCompilerIdentifier("x86_64-apple-darwin27.3-g++"),
           Compiler::UNKNOWN_COMPILER);
}

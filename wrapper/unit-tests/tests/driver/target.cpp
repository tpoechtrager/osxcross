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

// What the Target says about its compiler.

#include "framework/test.h"
#include "driver/target/target.h"
#include "tools/toolchain.h"

using namespace tools::toolchain;

TEST("Target tells Clang from GCC") {
  driver::target::Target t;

  t.compiler = Compiler::CLANG;
  CHECK(t.isClang());
  CHECK(!t.isGCC());
  CHECK(t.isKnownCompiler());

  t.compiler = Compiler::CLANGXX;
  CHECK(t.isClang());
  CHECK(!t.isGCC());

  t.compiler = Compiler::GCC;
  CHECK(!t.isClang());
  CHECK(t.isGCC());
  CHECK(t.isKnownCompiler());

  t.compiler = Compiler::GXX;
  CHECK(!t.isClang());
  CHECK(t.isGCC());

  t.compiler = Compiler::UNKNOWN_COMPILER;
  CHECK(!t.isClang());
  CHECK(!t.isGCC());
  CHECK(!t.isKnownCompiler());
}

TEST("Target::isCXXDriver") {
  driver::target::Target t;

  t.compiler = Compiler::CLANG;
  CHECK(!t.isCXXDriver());
  t.compiler = Compiler::CLANGXX;
  CHECK(t.isCXXDriver());
  t.compiler = Compiler::GCC;
  CHECK(!t.isCXXDriver());
  t.compiler = Compiler::GXX;
  CHECK(t.isCXXDriver());

  // An unknown compiler is C++ if its name says so.
  t.compiler = Compiler::UNKNOWN_COMPILER;
  t.compilerName = "icpc++";
  CHECK(t.isCXXDriver());
  t.compilerName = "icc";
  CHECK(!t.isCXXDriver());
}

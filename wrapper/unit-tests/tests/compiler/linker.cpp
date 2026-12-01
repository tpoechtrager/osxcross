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


// The linker: lld for the llvm flavor and the -Wl, options of the user.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/compiler/compiler.h"

using namespace driver;

TEST("the llvm flavor links with lld") {
  Installation inst(Flavor::LLVM_SDK_27_3);
  const Run run = inst.run(Clang, {"a.o", "-o", "a.out"});
  checkSucceeded(run);
  CHECK(run.has("-fuse-ld=lld"));
  CHECK(!run.hasPrefix("-mlinker-version="));
}

TEST("the llvm flavor does not ask for lld if nothing is linked") {
  Installation inst(Flavor::LLVM_SDK_27_3);
  const char *const options[] = {"-c", "-E", "-S", "-fsyntax-only", "-M",
                                 "-MM", "--compile", "--preprocess",
                                 "--assemble", "--dependencies",
                                 "--user-dependencies", "--analyze",
                                 "--precompile", "-emit-ast"};

  for (const char *option : options) {
    ut::Context context(option);
    const Run run = inst.run(Clang, {option, "a.c"});
    checkSucceeded(run);
    CHECK(!run.has("-fuse-ld=lld"));
    CHECK(run.has(option));
  }
}

TEST("the stable flavor never asks for lld") {
  Installation inst(Flavor::STABLE_SDK_27_3);
  const Run link = inst.run(Clang, {"a.o", "-o", "a.out"});
  checkSucceeded(link);
  CHECK(!link.has("-fuse-ld=lld"));
  CHECK_EQ(link.valueOfPrefix("-mlinker-version="), "711");

  const Run compile = inst.run(Clang, {"-c", "a.c"});
  CHECK(!compile.has("-fuse-ld=lld"));
  CHECK_EQ(compile.valueOfPrefix("-mlinker-version="), "711");
}

TEST("the option of the user can follow -fuse-ld=lld") {
  Installation inst(Flavor::LLVM_SDK_27_3);
  const Run run = inst.run(Clang, {"-fuse-ld=ld", "a.o"});
  checkSucceeded(run);
  CHECK(run.orderOf("-fuse-ld=lld", "-fuse-ld=ld"));
}

TEST("Clang 13 links with lld and -Qunused-arguments once") {
  Installation inst(Flavor::LLVM_SDK_27_3);
  inst.useClang("13.0.1");
  const Run run = inst.run(Clang, {"a.o", "-o", "a.out"});
  checkSucceeded(run);
  CHECK(run.has("-fuse-ld=lld"));
  CHECK(!run.has("--start-no-unused-arguments"));
  CHECK(!run.has("--end-no-unused-arguments"));
  CHECK_EQ(run.count("-Qunused-arguments"), 1);
}

TEST("-Wl, lists are not changed, and neither is a bare -Wl,") {
  Installation inst(Flavor::LLVM_SDK_27_3);
  const Run run =
      inst.run(Clang, {"a.o", "-Wl,-bind_at_load,-rpath,/x", "-Wl,"});
  checkSucceeded(run);
  CHECK(run.has("-Wl,-bind_at_load,-rpath,/x"));
  CHECK(run.has("-Wl,"));
}

TEST("the stable flavor passes -Wl,-bind_at_load on") {
  Installation inst(Flavor::STABLE_SDK_27_3);
  const Run run = inst.run(Clang, {"a.o", "-Wl,-bind_at_load", "-o", "a.out"});
  checkSucceeded(run);
  CHECK(run.has("-Wl,-bind_at_load"));
}

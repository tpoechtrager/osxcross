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

// What the wrapper was built with: the build flavor and the architectures.

#include <string>
#include <vector>

#include "framework/test.h"
#include "tools/build-config.h"
#include "tools/toolchain.h"

using namespace tools::buildconfig;
using namespace tools::toolchain;

TEST("build flavors have distinct names and reject unknown values") {
  const BuildFlavor stable("stable"), latest("latest"), llvm("llvm");
  CHECK(stable.isValid() && stable.isStable() && !stable.isLatest());
  CHECK(latest.isValid() && latest.isLatest() && !latest.isLLVM());
  CHECK(llvm.isValid() && llvm.isLLVM() && !llvm.isStable());
  CHECK(!BuildFlavor(nullptr).isValid());
  CHECK(!BuildFlavor("").isValid());
  CHECK(!BuildFlavor("LLVM").isValid());
}

// The checks of the wrapper drop the code of the other flavors only if
// BuildFlavor is evaluated at compile time.
static_assert(BuildFlavor("llvm").isLLVM() && !BuildFlavor("x").isValid(),
              "BuildFlavor is evaluated at compile time");

// The test configuration of the stable flavor with SDK 27.3 (see the
// Makefile): SUPPORTED_ARCHS="arm64 arm64e x86_64 x86_64h",
// GCC_TARGET_ARCHS="aarch64 x86_64" (GCC calls arm64 aarch64).
TEST("the supported architectures of the test configuration") {
  const std::vector<Arch> archs = getSupportedArchs(Compiler::CLANG);
  REQUIRE(archs.size() == 4);
  CHECK_EQ(archs[0], Arch::ARM64);
  CHECK_EQ(archs[1], Arch::ARM64E);
  CHECK_EQ(archs[2], Arch::X86_64);
  CHECK_EQ(archs[3], Arch::X86_64H);
  CHECK_EQ(getDefaultArch(Compiler::CLANG), Arch::ARM64);

  const std::vector<Arch> gccArchs = getSupportedArchs(Compiler::GCC);
  REQUIRE(gccArchs.size() == 2);
  CHECK_EQ(gccArchs[0], Arch::ARM64);
  CHECK_EQ(gccArchs[1], Arch::X86_64);
  CHECK_EQ(getDefaultArch(Compiler::GCC), Arch::ARM64);
}

TEST("isArchSupported checks the list of the compiler") {
  CHECK(isArchSupported(Compiler::CLANG, Arch::ARM64E));
  CHECK(isArchSupported(Compiler::CLANGXX, Arch::X86_64H));
  CHECK(!isArchSupported(Compiler::CLANG, Arch::I386));

  // GCC is built for fewer architectures than Clang has.
  CHECK(isArchSupported(Compiler::GCC, Arch::ARM64));
  CHECK(isArchSupported(Compiler::GXX, Arch::X86_64));
  CHECK(!isArchSupported(Compiler::GCC, Arch::ARM64E));
  CHECK(!isArchSupported(Compiler::GXX, Arch::X86_64H));
  CHECK(!isArchSupported(Compiler::GCC, Arch::I386));
}

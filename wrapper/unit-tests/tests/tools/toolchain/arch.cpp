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

// Arch: the names, parseArch() and what an architecture needs.

#include <string>

#include "framework/test.h"
#include "tests/toolchain-text.h"
#include "tools/toolchain.h"

using namespace tools::toolchain;

TEST("names of all architectures") {
  CHECK_EQ(getArchName(Arch::ARM64), "arm64");
  CHECK_EQ(getArchName(Arch::ARM64E), "arm64e");
  CHECK_EQ(getArchName(Arch::I386), "i386");
  CHECK_EQ(getArchName(Arch::X86_64), "x86_64");
  CHECK_EQ(getArchName(Arch::X86_64H), "x86_64h");
  CHECK_EQ(getArchName(Arch::UNKNOWN_ARCH), "unknown");
}

TEST("parseArch of a name gives the architecture") {
  const Arch archs[] = {Arch::ARM64, Arch::ARM64E, Arch::I386, Arch::X86_64,
                        Arch::X86_64H};

  for (const Arch arch : archs)
    CHECK_EQ(parseArch(getArchName(arch)), arch);
}

TEST("aarch64 is arm64") {
  CHECK_EQ(parseArch("aarch64"), Arch::ARM64);
  CHECK_EQ(parseArch("arm64"), Arch::ARM64);
}

TEST("i486, i586 and i686 are i386") {
  CHECK_EQ(parseArch("i486"), Arch::I386);
  CHECK_EQ(parseArch("i586"), Arch::I386);
  CHECK_EQ(parseArch("i686"), Arch::I386);
  CHECK_EQ(parseArch("i386"), Arch::I386);
}

TEST("parseArch of an unknown name") {
  const char *const unknown[] = {
    "", "unknown", "x86", "X86_64", "ARM64", "armv7", "arm64 ", " arm64",
    "x86_64h2", "i386x", "i786", "ppc", "powerpc", "arm", "arm64e1", "-arch"
  };

  for (const char *name : unknown) {
    ut::Context context(ut::quote(name));
    CHECK_EQ(parseArch(name), Arch::UNKNOWN_ARCH);
  }
}

TEST("parseArch tells arm64 from arm64e and x86_64 from x86_64h") {
  CHECK_NE(parseArch("arm64"), parseArch("arm64e"));
  CHECK_NE(parseArch("x86_64"), parseArch("x86_64h"));
  CHECK_EQ(parseArch("x86_64h"), Arch::X86_64H);
  CHECK_EQ(parseArch("arm64e"), Arch::ARM64E);
}

TEST("the lowest deployment target an architecture runs on") {
  using tools::toolchain::getMinDeploymentTargetForArch;
  CHECK_EQ(getMinDeploymentTargetForArch(Arch::ARM64), OSVersion(11, 0));
  CHECK_EQ(getMinDeploymentTargetForArch(Arch::ARM64E), OSVersion(11, 0));
  CHECK_EQ(getMinDeploymentTargetForArch(Arch::X86_64H), OSVersion(10, 8));
  CHECK_EQ(getMinDeploymentTargetForArch(Arch::X86_64), OSVersion());
  CHECK_EQ(getMinDeploymentTargetForArch(Arch::I386), OSVersion());
}

TEST("applyArchBits with -m32 and -m64") {
  struct Case {
    Arch arch;
    Arch with32;
    Arch with64;
  };

  const Case cases[] = {
      {Arch::I386, Arch::I386, Arch::X86_64},
      {Arch::X86_64, Arch::I386, Arch::X86_64},
      {Arch::X86_64H, Arch::I386, Arch::X86_64H},
      {Arch::ARM64, Arch::UNKNOWN_ARCH, Arch::ARM64},
      {Arch::ARM64E, Arch::UNKNOWN_ARCH, Arch::ARM64E},
      {Arch::UNKNOWN_ARCH, Arch::UNKNOWN_ARCH, Arch::UNKNOWN_ARCH},
  };

  // "<arch> -m<bits>: <result>", so that a failure names the case.
  auto describe = [](Arch arch, int bits, Arch result) {
    return std::string(getArchName(arch)) + " -m" + std::to_string(bits) +
           ": " + getArchName(result);
  };

  for (const Case &c : cases) {
    CHECK_EQ(describe(c.arch, 32, applyArchBits(c.arch, 32)),
             describe(c.arch, 32, c.with32));
    CHECK_EQ(describe(c.arch, 64, applyArchBits(c.arch, 64)),
             describe(c.arch, 64, c.with64));
  }
}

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

// The environment of the compiler that the wrapper starts: COMPILER_PATH, the
// variables for the assembler and the linker, and MACOSX_DEPLOYMENT_TARGET,
// which the compiler must not see.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/compiler/compiler.h"

using namespace driver;

TEST("COMPILER_PATH starts with the directory of the installation") {
  Installation inst;
  const Run run = inst.run(Clang, {"-c", "a.c"});
  checkSucceeded(run);
  // This is how Clang finds the linker of OSXCross, <triple>-ld.
  CHECK_EQ(run.env("COMPILER_PATH"), inst.binDir());
}

TEST("COMPILER_PATH keeps the directories of the caller after its own") {
  Installation inst;
  const Run run = inst.run(Clang, {"-c", "a.c"}, {"COMPILER_PATH=/a:/b"});
  checkSucceeded(run);
  CHECK_EQ(run.env("COMPILER_PATH"), inst.binDir() + ":/a:/b");
}

TEST("GCC of the stable flavor is told about its libstdc++") {
  Installation inst(Flavor::STABLE_SDK_27_3);
  inst.installFakeGCC();
  const Run run = inst.run(Gcc, {"-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.env("OSXCROSS_GCC_LIBSTDCXX"), "1");

  // The assembler is the one of the toolchain.
  CHECK(!run.hasEnv("OSXCROSS_AS_TARGET_VERSION"));
  CHECK(!run.hasEnv("SDKROOT"));
}

TEST("clang++-gstdc++ is told about its libstdc++, clang++ is not") {
  Installation inst(Flavor::STABLE_SDK_27_3);
  inst.installGCCLibstdcxx();
  const Run gstdcxx = inst.run("o64-clang++-gstdc++", {"-c", "a.cpp"});
  checkSucceeded(gstdcxx);
  CHECK_EQ(gstdcxx.env("OSXCROSS_GCC_LIBSTDCXX"), "1");

  const Run plain = inst.run(ClangXX, {"-c", "a.cpp"});
  checkSucceeded(plain);
  CHECK(!plain.hasEnv("OSXCROSS_GCC_LIBSTDCXX"));

  const Run c = inst.run(Clang, {"-c", "a.c"});
  checkSucceeded(c);
  CHECK(!c.hasEnv("OSXCROSS_GCC_LIBSTDCXX"));
}

// GCC runs as, which the llvm flavor provides as a wrapper around Clang. It
// needs the deployment target and the SDK of the compilation.
TEST("GCC of the llvm flavor passes the deployment target and SDK to as") {
  Installation inst(Flavor::LLVM_SDK_27_3);
  inst.installFakeGCC();
  const Run run = inst.run(Gcc, {"-mmacosx-version-min=13.1", "-c", "a.c"},
                           {"OSXCROSS_SDKROOT=" + inst.sdkPath()});
  checkSucceeded(run);
  CHECK_EQ(run.env("OSXCROSS_AS_TARGET_VERSION"), "13.1.0");
  CHECK_EQ(run.env("SDKROOT"), inst.sdkPath());
  CHECK(!run.hasEnv("OSXCROSS_SDKROOT"));
  CHECK(!run.hasEnv("OSXCROSS_GCC_LIBSTDCXX"));
}

TEST("GCC of the llvm flavor passes the SDK that it found") {
  Installation inst(Flavor::LLVM_SDK_27_3);
  inst.installFakeGCC();
  const Run run = inst.run(Gcc, {"-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.env("OSXCROSS_AS_TARGET_VERSION"), "12.0.0");
  CHECK_EQ(run.env("SDKROOT"), inst.sdkPath());
}

TEST("Clang gets no variables for as") {
  Installation inst(Flavor::LLVM_SDK_27_3);
  const Run run = inst.run(Clang, {"-c", "a.c"},
                           {"OSXCROSS_SDKROOT=" + inst.sdkPath()});
  checkSucceeded(run);
  CHECK(!run.hasEnv("OSXCROSS_AS_TARGET_VERSION"));
  CHECK(!run.hasEnv("SDKROOT"));
}

TEST("the compiler does not see MACOSX_DEPLOYMENT_TARGET") {
  Installation inst;
  const Run run = inst.run(Clang, {"-c", "a.c"},
                           {"MACOSX_DEPLOYMENT_TARGET=11.3"});
  checkSucceeded(run);
  CHECK(!run.hasEnv("MACOSX_DEPLOYMENT_TARGET"));
  CHECK_EQ(deploymentTarget(run), tools::toolchain::OSVersion(11, 3));
}

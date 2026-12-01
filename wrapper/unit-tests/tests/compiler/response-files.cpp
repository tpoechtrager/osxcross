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


// Response files on the command line of the compiler wrapper.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/compiler/compiler.h"
#include "tools/toolchain.h"

using namespace driver;
using tools::toolchain::OSVersion;

TEST("a response file is read") {
  Installation inst;
  REQUIRE(ut::writeFile(ut::tmpDir() + "/args.rsp",
                        "-arch arm64 -DFROMFILE\n"));
  const Run run = inst.run(Clang, {"@" + ut::tmpDir() + "/args.rsp", "-c",
                                   "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"arm64"}));
  CHECK(run.has("-DFROMFILE"));
  CHECK(!run.hasPrefix("@"));
}

TEST("a response file can set the SDK and the deployment target") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX14.5.sdk");
  REQUIRE(ut::writeFile(ut::tmpDir() + "/args.rsp",
                        "-isysroot " + sdk + " -mmacosx-version-min=11.3\n"));
  const Run run = inst.run(Clang, {"@" + ut::tmpDir() + "/args.rsp", "-c",
                                   "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.argAfter("-isysroot"), sdk);
  CHECK_EQ(deploymentTarget(run), OSVersion(11, 3));
}

TEST("a response file that does not exist stays an argument") {
  Installation inst;
  const Run run = inst.run(Clang, {"@/nonexistent/args.rsp", "-c", "a.c"});
  checkSucceeded(run);
  CHECK(run.has("@/nonexistent/args.rsp"));
}

// GCC takes a vertical tab and a form feed for white space, Clang does not.
TEST("a response file of GCC is read the way GCC reads it") {
  Installation inst;
  inst.installFakeGCC();
  REQUIRE(ut::writeFile(ut::tmpDir() + "/args.rsp",
                        "-DFROMFILE\f-DSECOND\n'-DX=a'\n"));
  const std::string file = "@" + ut::tmpDir() + "/args.rsp";
  const Run gcc = inst.run(Gcc, {file, "-c", "a.c"});
  checkSucceeded(gcc);
  CHECK(gcc.has("-DFROMFILE"));
  CHECK(gcc.has("-DSECOND"));
  CHECK(gcc.has("-DX=a"));

  const Run clang = inst.run(Clang, {file, "-c", "a.c"});
  checkSucceeded(clang);
  CHECK(!clang.has("-DFROMFILE"));
  CHECK(clang.has(std::string("-DFROMFILE\f-DSECOND")));
}

TEST("a file that includes itself is an error") {
  Installation inst;
  REQUIRE(ut::writeFile(ut::tmpDir() + "/self.rsp",
                        "-DA @" + ut::tmpDir() + "/self.rsp\n"));
  checkFailed(inst.run(Clang, {"@" + ut::tmpDir() + "/self.rsp", "-c", "a.c"}),
              "includes itself");
}

TEST("Clang does not read response files with Windows quoting") {
  Installation inst;
  REQUIRE(ut::writeFile(ut::tmpDir() + "/args.rsp", "-DA\n"));
  checkFailed(inst.run(Clang, {"--rsp-quoting=windows",
                               "@" + ut::tmpDir() + "/args.rsp", "-c", "a.c"}),
              "response files with Windows quoting are not supported");
}

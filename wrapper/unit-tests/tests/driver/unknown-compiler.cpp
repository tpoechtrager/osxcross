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

// A compiler that is neither Clang nor GCC: the wrapper warns, starts the
// compiler it finds in the PATH and passes the arguments on. It adds no
// option that depends on the kind of the compiler, and it chooses no C++
// library.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/driver/compiler.h"

using namespace harness;

namespace {

const char *const Unknown = "x86_64-apple-darwin27.3-frobnicate";
const char *const UnknownXX = "x86_64-apple-darwin27.3-frobnicate++";

void checkWarned(const Run &run, const std::string &name) {
  CHECK_EQ(run.diagnostics,
           "osxcross: warning: unknown compiler '" + name + "'\n");
}

} // unnamed namespace

TEST("a call of an unknown compiler is a warning, not an error") {
  Installation inst;
  const Run run = inst.run(Unknown, {"-c", "a.c"});
  checkSucceeded(run);
  checkWarned(run, "frobnicate");
  CHECK_EQ(run.compiler, "frobnicate");
  CHECK_EQ(run.args,
           StringVector({"-mmacosx-version-min=12.0.0", "-c", "a.c"}));
}

TEST("an unknown C++ compiler gets no C++ library and no header directory") {
  Installation inst;
  const Run run = inst.run(UnknownXX, {"-c", "a.cpp"});
  checkSucceeded(run);
  checkWarned(run, "frobnicate++");
  CHECK_EQ(run.compiler, "frobnicate++");
  CHECK_EQ(run.args,
           StringVector({"-mmacosx-version-min=12.0.0", "-c", "a.cpp"}));
}

TEST("an unknown compiler: -stdlib= is consumed and not passed on") {
  Installation inst;
  const Run run = inst.run(UnknownXX, {"-stdlib=libc++", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK_EQ(run.args,
           StringVector({"-mmacosx-version-min=12.0.0", "-c", "a.cpp"}));
}

TEST("an unknown compiler: -Xarch_<arch> -stdlib= is an error") {
  Installation inst;
  checkFailed(inst.run(UnknownXX, {"-Xarch_x86_64", "-stdlib=libc++", "-c",
                                   "a.cpp"}),
              "osxcross applies '-stdlib' to all architectures");
}

TEST("an unknown compiler is started from the PATH") {
  Installation inst;
  const std::string compiler = ut::writeScript("frobnicate", "exit 0\n");
  const std::string dir = compiler.substr(0, compiler.rfind('/'));
  const Run run = inst.run(Unknown, {"-c", "a.c"},
                           {"PATH=" + dir + ":/usr/bin:/bin"});
  checkSucceeded(run);
  CHECK_EQ(run.compiler, compiler);
  CHECK_EQ(run.argv0, "frobnicate");
}

TEST("an unknown compiler does not get -target, -isysroot, -arch and "
     "-mlinker-version") {
  for (Flavor flavor : {Flavor::STABLE_SDK_27_3, Flavor::LLVM_SDK_27_3}) {
    Installation inst(flavor);
    const Run run = inst.run(Unknown, {"-c", "a.c"});
    checkSucceeded(run);
    CHECK(!run.has("-target"));
    CHECK(!run.has("-isysroot"));
    CHECK(!run.has("-arch"));
    CHECK(!run.hasPrefix("-mlinker-version="));
  }
}

TEST("an unknown compiler: -arch is consumed and not checked against the "
     "installation") {
  Installation inst;
  const Run run = inst.run(Unknown, {"-arch", "x86_64h", "-c", "a.c"});
  checkSucceeded(run);
  checkWarned(run, "frobnicate");
  CHECK(!run.has("-arch"));
  CHECK(!run.has("x86_64h"));
}

TEST("an unknown compiler: -target is consumed and sets the deployment "
     "target") {
  Installation inst;
  const Run run =
      inst.run(Unknown, {"-target", "x86_64-apple-macos13", "-c", "a.c"});
  checkSucceeded(run);
  CHECK(!run.has("-target"));
  CHECK_EQ(deploymentTarget(run), tools::toolchain::OSVersion(13, 0));
}

TEST("an unknown compiler: -isysroot is consumed and must name an SDK") {
  Installation inst;
  const Run run = inst.run(Unknown, {"-isysroot", "/missing", "-c", "a.c"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK(!run.hasCommand);
  CHECK_CONTAINS(run.diagnostics, "cannot find macOS SDK (expected in: "
                                  "/missing, from -isysroot)");
}

// The value of an option is known for Clang and GCC only: "-c" after
// --for-assembler, an option of GCC, is the option -c for another compiler.
TEST("an unknown compiler does not use the option tables of Clang and GCC") {
  Installation inst;
  const Run run = inst.run(Unknown, {"--for-assembler", "-c", "a.c"},
                           {"OCDEBUG=1"});
  checkSucceeded(run);
  CHECK_CONTAINS(run.proc.err, "parsed option '-c' from argument '-c'");
  CHECK_NOT_CONTAINS(run.proc.err, "with value '-c'");
  CHECK_EQ(run.args, StringVector({"-mmacosx-version-min=12.0.0",
                                   "--for-assembler", "-c", "a.c"}));
}

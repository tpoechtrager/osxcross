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


// Architecture selection: -arch, -m32 and -m64, and the architectures that need
// an old SDK or Clang. Architectures from a target triple of the user are
// tested in user-triple.cpp.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/compiler/compiler.h"

using namespace driver;

//
// -arch, -m64 and friends
//

TEST("one -arch") {
  Installation inst;
  const Run run = inst.run(Clang, {"-arch", "arm64", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"arm64"}));
  CHECK_EQ(run.count("-arch"), 1);
}

TEST("several -arch keep their order") {
  Installation inst;
  const Run run =
      inst.run(Clang, {"-arch", "arm64", "-arch", "x86_64", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"arm64", "x86_64"}));

  const Run reverse =
      inst.run(Clang, {"-arch", "x86_64", "-arch", "arm64", "-c", "a.c"});
  CHECK_EQ(reverse.allArgsAfter("-arch"), (StringVector{"x86_64", "arm64"}));

  const Run three = inst.run(
      Clang, {"-arch", "arm64e", "-arch", "arm64", "-arch", "x86_64", "-c",
              "a.c"});
  CHECK_EQ(three.allArgsAfter("-arch"),
           (StringVector{"arm64e", "arm64", "x86_64"}));
}

TEST("a repeated -arch counts once") {
  Installation inst;
  const Run run =
      inst.run(Clang, {"-arch", "arm64", "-arch", "arm64", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"arm64"}));
}

TEST("a repeated -arch moves to the last place") {
  Installation inst;
  const Run run = inst.run(
      Clang, {"-arch", "x86_64", "-arch", "arm64", "-arch", "x86_64", "-c",
              "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"arm64", "x86_64"}));
}

TEST("-arch replaces the architecture of the tool name") {
  Installation inst;
  const Run run = inst.run("o64-clang", {"-arch", "arm64", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"arm64"}));
}

TEST("-m64 gives x86_64") {
  Installation inst;
  const Run run = inst.run(Clang, {"-m64", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"x86_64"}));
  CHECK(!run.has("-m64"));
}

TEST("-m32 asks for i386, which this build does not support") {
  Installation inst;
  checkFailed(inst.run(Clang, {"-m32", "-c", "a.c"}),
              "architecture 'i386' is not supported!");
}

TEST("-m16 and -mx32 are refused") {
  Installation inst;
  checkFailed(inst.run(Clang, {"-m16", "-c", "a.c"}),
              "'-m16' is not supported");
  checkFailed(inst.run(Clang, {"-mx32", "-c", "a.c"}),
              "'-mx32' is not supported");
}

TEST("an architecture that is not supported is an error") {
  Installation inst;
  checkFailed(inst.run(Clang, {"-arch", "i386", "-c", "a.c"}),
              "architecture 'i386' is not supported!");
  checkFailed(inst.run(Clang, {"-arch", "x86_64h", "-c", "a.c"}),
              "architecture 'x86_64h' is not supported!");
  // i686 is i386, which SDK 27.3 does not support.
  checkFailed(inst.run(Clang, {"-arch", "arm64", "-arch", "i686", "-c", "a.c"}),
              "architecture 'i386' is not supported!");
}

TEST("i486, i586 and i686 are i386 with a warning") {
  Installation old(Flavor::STABLE_SDK_10_13);
  old.linkSDK("MacOSX10.13.sdk");

  for (const std::string arch : {"i486", "i586", "i686"}) {
    const Run run = old.run("o64-clang", {"-arch", arch, "-c", "a.c"});
    checkSucceeded(run);
    CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"i386"}));
    CHECK_CONTAINS(run.diagnostics,
                   "'-arch': '" + arch + "' != 'i386'");
  }
}

TEST("a program name with i486, i586 or i686 is i386") {
  Installation old(Flavor::STABLE_SDK_10_13);
  old.linkSDK("MacOSX10.13.sdk");

  for (const std::string arch : {"i486", "i586", "i686"}) {
    const Run run = old.run(arch + "-apple-darwin17-clang", {"-c", "a.c"});
    checkSucceeded(run);
    CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"i386"}));
    CHECK_EQ(run.argAfter("-target"), "i386-apple-darwin17");
  }
}

TEST("-arch without a value is an error") {
  Installation inst;
  checkFailed(inst.run(Clang, {"-arch"}), "missing argument for '-arch'");
  checkFailed(inst.run(Clang, {"-c", "a.c", "-arch"}),
              "missing argument for '-arch'");
}

TEST("aarch64 is accepted for arm64 with a warning") {
  Installation inst;
  const Run run = inst.run(Clang, {"-arch", "aarch64", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"arm64"}));
  CHECK_CONTAINS(run.diagnostics, "'-arch': 'aarch64' != 'arm64'");
}

// The wrapper applies the SDK, the C++ library and the headers to all
// architectures, so these options cannot be given for one of them.
TEST("Xarch options of the wrapper are refused") {
  const struct {
    const char *option;
    const char *named; // in the note
  } refused[] = {
    {"-stdlib=libc++", "-stdlib"},
    {"--stdlib=libc++", "--stdlib"},
    {"-isysroot", "-isysroot"},
    {"--sysroot=/sdk", "--sysroot"},
    {"-foc-compiler-path=/bin", "-foc-compiler-path"},
    {"-foc-intrinsic-path=/headers", "-foc-intrinsic-path"},
    {"-foc-run-prog=xcrun", "-foc-run-prog"},
    {"-nostdinc", "-nostdinc"},
    {"--no-standard-includes", "--no-standard-includes"},
    {"-nostdlibinc", "-nostdlibinc"},
    {"-nostdinc++", "-nostdinc++"},
    {"-nobuiltininc", "-nobuiltininc"},
    {"-foc-use-gcc-libstdc++", "-foc-use-gcc-libstdc++"},
  };

  Installation inst;

  for (const auto &row : refused) {
    ut::Context context(row.option);
    const Run run = inst.run(Clang, {"-Xarch_arm64", row.option, "-c", "a.c"});
    CHECK_EQ(run.proc.exitCode, 1);
    CHECK(!run.hasCommand);
    CHECK_EQ(run.diagnostics,
             std::string("osxcross: error: '-Xarch_arm64 ") + row.option +
                 "' is not supported\nosxcross: note: osxcross applies '" +
                 row.named + "' to all architectures (a known limitation)\n");
  }

  const Run fine = inst.run(Clang, {"-Xarch_arm64", "-O2", "-c", "a.c"});
  checkSucceeded(fine);
  CHECK(fine.has("-Xarch_arm64"));
}

// The wrapper does not read what follows -Xarch_<arch>: the option and its
// value go to the compiler unchanged.
TEST("Xarch values are not read by the wrapper") {
  Installation inst;
  const Run arch = inst.run(Clang, {"-Xarch_arm64", "-arch", "x86_64h", "-c",
                                    "a.c"});
  checkSucceeded(arch);
  CHECK_EQ(arch.allArgsAfter("-arch"),
           (StringVector{"x86_64", "x86_64h"}));
  CHECK(arch.orderOf("-Xarch_arm64", "x86_64h"));

  const Run target = inst.run(Clang, {"-Xarch_arm64",
                                      "-mmacosx-version-min=13.0", "-c",
                                      "a.c"});
  checkSucceeded(target);
  CHECK_EQ(deploymentTarget(target), tools::toolchain::OSVersion(12, 0));
  CHECK_EQ(countPrefix(target, "-mmacosx-version-min="), 2);
  CHECK(target.has("-mmacosx-version-min=13.0"));
}

TEST("Xarch forwards a missing operand") {
  Installation inst;
  const Run trailing = inst.run(Clang, {"-c", "a.c", "-Xarch_x86_64"});
  checkSucceeded(trailing);
  REQUIRE(!trailing.args.empty());
  CHECK_EQ(trailing.args.back(), "-Xarch_x86_64");
}

TEST("-m64 turns i386 into x86_64") {
  Installation inst;
  const Run run = inst.run("o32-clang", {"-m64", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"x86_64"}));
}

//
// -m32 and -m64
//
// As with Clang and GCC, -m32 and -m64 change the architecture of the tool name
// only if there is no -arch: i386 and x86_64 switch to each other, x86_64h
// becomes i386 with -m32, and arm64 stays arm64 with -m64. With -arch, they
// have no effect. If both are given, the last one counts.

namespace {

// Checks that the wrapper prints only message and starts no compiler.
void checkOneError(const Run &run, const std::string &message) {
  checkFailed(run, message);
  CHECK_EQ(run.diagnosticLines(), 1);
}

const char *const NoArm32 = "macOS has no 32-bit ARM";

} // unnamed namespace

TEST("-m64 keeps arm64 and arm64e") {
  Installation inst;

  for (const char *name : {"oa64-clang", "arm64-apple-darwin27.3-clang"}) {
    const Run run = inst.run(name, {"-m64", "-c", "a.c"});
    checkSucceeded(run);
    CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"arm64"}));
    CHECK_EQ(run.argAfter("-target"), "arm64-apple-darwin27.3");
    CHECK(!run.has("-m64"));
    CHECK_EQ(run.diagnostics, "");
  }

  const Run arm64e = inst.run("oa64e-clang", {"-m64", "-c", "a.c"});
  checkSucceeded(arm64e);
  CHECK_EQ(arm64e.allArgsAfter("-arch"), (StringVector{"arm64e"}));
}

TEST("-m32 with arm64 and arm64e is an error") {
  Installation inst;
  checkOneError(inst.run("oa64-clang", {"-m32", "-c", "a.c"}),
                "'-m32' is not supported for 'arm64': " +
                    std::string(NoArm32));
  checkOneError(inst.run("oa64e-clang", {"-m32", "-c", "a.c"}),
                "'-m32' is not supported for 'arm64e'");
  checkOneError(inst.run(ArmClang, {"-m64", "-m32", "-c", "a.c"}), NoArm32);
}

TEST("-m32 and -m64 change x86_64, x86_64h and i386") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  inst.linkSDK("MacOSX10.13.sdk");
  const std::string sdk = inst.sdkPath("MacOSX10.13.sdk");

  const struct {
    const char *name;
    const char *option;
    const char *arch;
  } cases[] = {
    {"o64-clang", "-m32", "i386"},     {"o64-clang", "-m64", "x86_64"},
    {"o64h-clang", "-m32", "i386"},    {"o64h-clang", "-m64", "x86_64h"},
    {"o32-clang", "-m64", "x86_64"},   {"o32-clang", "-m32", "i386"},
  };

  for (const auto &c : cases) {
    const Run run = inst.run(c.name, {c.option, "-isysroot", sdk, "-c",
                                      "a.c"});
    checkSucceeded(run);
    CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{c.arch}));
    // The triple of the wrapper has the same architecture.
    CHECK_EQ(run.argAfter("-target"),
             std::string(c.arch) + "-apple-" + inst.target());
    CHECK(!run.has(c.option));
  }
}

TEST("the last of -m32 and -m64 counts") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  inst.linkSDK("MacOSX10.13.sdk");
  const std::string sdk = inst.sdkPath("MacOSX10.13.sdk");

  const Run to64 = inst.run("o64-clang", {"-m32", "-m64", "-isysroot", sdk,
                                          "-c", "a.c"});
  checkSucceeded(to64);
  CHECK_EQ(to64.allArgsAfter("-arch"), (StringVector{"x86_64"}));

  const Run to32 = inst.run("o64-clang", {"-m64", "-m32", "-isysroot", sdk,
                                          "-c", "a.c"});
  checkSucceeded(to32);
  CHECK_EQ(to32.allArgsAfter("-arch"), (StringVector{"i386"}));
}

TEST("-arch beats -m32 and -m64 without a message") {
  Installation inst;

  // The command of #443 (its --target= is tested with the triples below).
  const Run issue = inst.run("arm64-apple-darwin27.3-clang++",
                             {"-arch", "arm64", "-x", "assembler-with-cpp",
                              "-m64", "-c", "factorial.S"});
  CHECK_EQ(issue.proc.exitCode, 0);
  CHECK_EQ(issue.allArgsAfter("-arch"), (StringVector{"arm64"}));

  const struct {
    StringVector args;
    StringVector archs;
  } cases[] = {
    {{"-arch", "x86_64", "-m32"}, {"x86_64"}},
    {{"-m32", "-arch", "x86_64"}, {"x86_64"}},
    {{"-arch", "arm64", "-m64"}, {"arm64"}},
    {{"-m64", "-arch", "arm64"}, {"arm64"}},
    {{"-arch", "arm64", "-m32"}, {"arm64"}},
    {{"-arch", "arm64e", "-m32"}, {"arm64e"}},
    {{"-arch", "x86_64", "-arch", "arm64", "-m32"}, {"x86_64", "arm64"}},
    {{"-m64", "-arch", "x86_64", "-arch", "arm64"}, {"x86_64", "arm64"}},
  };

  for (const auto &c : cases) {
    StringVector args = c.args;
    args.insert(args.end(), {"-c", "a.c"});
    const Run run = inst.run(Clang, args);
    checkSucceeded(run);
    CHECK_EQ(run.allArgsAfter("-arch"), c.archs);
    CHECK(!run.has("-m32"));
    CHECK(!run.has("-m64"));
    CHECK_EQ(run.diagnostics, "");
  }
}

TEST("an unknown architecture gives one message") {
  Installation inst;
  const Run run = inst.run(Clang, {"-arch", "foo", "-c", "a.c"});
  checkOneError(run, "'-arch': unknown architecture 'foo'");
  CHECK_EQ(linesWith(run, "arch"), 1);

  // Also with GCC.
  inst.installFakeGCC();
  checkOneError(inst.run(Gcc, {"-arch", "foo", "-c", "a.c"}),
                "'-arch': unknown architecture 'foo'");
}

//
// Old architectures
//

TEST("i386 works with SDK 10.13 and rejects a later SDK") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  inst.linkSDK("MacOSX10.13.sdk");

  const auto older =
      inst.run("o32-clang", {"-isysroot", inst.sdkPath("MacOSX10.13.sdk"),
                            "-c", "a.c"});
  checkSucceeded(older);
  CHECK_EQ(older.argAfter("-arch"), "i386");
  CHECK_EQ(older.argAfter("-target"), "i386-apple-" + inst.target());

  inst.linkSDK("MacOSX27.3.sdk");
  checkFailed(inst.run("o32-clang", {"-isysroot",
                                     inst.sdkPath("MacOSX27.3.sdk"), "-c",
                                     "a.c"}),
              "Architecture 'i386' requires macOS 10.13 SDK (or earlier)");
}

TEST("x86_64h requires SDK 10.8 and Clang 3.5 or newer") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  const Run accepted = inst.run("o64h-clang", {"-c", "a.c"});
  checkSucceeded(accepted);
  CHECK_EQ(accepted.argAfter("-arch"), "x86_64h");

  inst.linkSDK("MacOSX10.6.sdk");
  checkFailed(inst.run("o64h-clang",
                       {"-isysroot", inst.sdkPath("MacOSX10.6.sdk"), "a.c"}),
              "Architecture 'x86_64h' requires macOS 10.8 SDK (or later)");

  inst.useClang("3.4.0");
  checkFailed(inst.run("o64h-clang", {"-c", "a.c"}),
              "'x86_64h' requires clang 3.5 (or later)");
}

TEST("an architecture that Clang knows but the wrapper does not is an error") {
  Installation inst;
  checkFailed(inst.run(Clang, {"-arch", "armv7", "-c", "a.c"}),
              "'-arch': unknown architecture 'armv7'");
}

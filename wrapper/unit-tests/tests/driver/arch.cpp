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
#include "tests/driver/compiler.h"

using namespace harness;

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

//
// -Xarch_<arch>
//

namespace {

// Checks that the wrapper refused -Xarch_arm64 <option> with the error and
// the note.
void checkXarchRefused(const Run &run, const std::string &option,
                       const std::string &note) {
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK(!run.hasCommand);
  CHECK_EQ(run.diagnostics,
           "osxcross: error: '-Xarch_arm64 " + option +
               "' is not supported\nosxcross: note: " + note + "\n");
}

} // unnamed namespace

// The wrapper applies the SDK, the headers and, with
// -foc-use-gcc-libstdc++, the C++ library to all architectures, so these
// options cannot be given for one of them. -stdlib= is read for one
// architecture (see stdlib.cpp).
TEST("Xarch options of the wrapper are refused") {
  const struct {
    const char *option;
    const char *named; // in the note
  } refused[] = {
    {"-isysroot", "-isysroot"},
    {"-isysroot/sdk", "-isysroot"},
    {"--sysroot=/sdk", "--sysroot"},
    {"-foc-compiler-path=/bin", "-foc-compiler-path"},
    {"-foc-intrinsic-path=/headers", "-foc-intrinsic-path"},
    {"-foc-run-prog=xcrun", "-foc-run-prog"},
    {"-nostdinc", "-nostdinc"},
    {"--no-standard-includes", "--no-standard-includes"},
    {"-nostdlibinc", "-nostdlibinc"},
    {"-nostdinc++", "-nostdinc++"},
    {"-nobuiltininc", "-nobuiltininc"},
    {"-resource-dir", "-resource-dir"},
    {"-resource-dir=/res", "-resource-dir"},
    {"-foc-use-gcc-libstdc++", "-foc-use-gcc-libstdc++"},
  };

  Installation inst;

  for (const auto &row : refused) {
    ut::Context context(row.option);
    const Run run = inst.run(Clang, {"-Xarch_arm64", row.option, "-c", "a.c"});
    checkXarchRefused(run, row.option,
                      std::string("osxcross applies '") + row.named +
                          "' to all architectures (a known limitation)");
  }

  const Run fine = inst.run(Clang, {"-Xarch_arm64", "-O2", "-c", "a.c"});
  checkSucceeded(fine);
  CHECK(fine.orderOf("-Xarch_arm64", "-O2"));
  CHECK_EQ(fine.indexOf("-O2"), fine.indexOf("-Xarch_arm64") + 1);
}

// Options that select the architectures or the target apply to the whole
// call. Clang reports some of them after -Xarch_ and silently ignores or
// applies others.
TEST("Xarch options that select the target are refused") {
  const struct {
    const char *option;
    const char *named; // in the note
  } refused[] = {
    {"-arch", "-arch"},
    {"-m16", "-m16"},
    {"-m32", "-m32"},
    {"-mx32", "-mx32"},
    {"-m64", "-m64"},
    {"-target", "-target"},
    {"--target=x86_64-apple-macos12", "--target"},
    {"-target=x86_64-apple-macos12", "-target="},
  };

  Installation inst;

  for (const auto &row : refused) {
    ut::Context context(row.option);
    const Run run = inst.run(Clang, {"-Xarch_arm64", row.option, "-c", "a.c"});
    checkXarchRefused(run, row.option,
                      std::string("'") + row.named +
                          "' applies to the whole compiler call, not to one "
                          "architecture");
  }
}

// The handlers of the wrapper do not run for an option after -Xarch_: with
// -c, the call would count as not linking for all architectures.
TEST("Xarch forwards other options of the wrapper unchanged") {
  Installation inst;
  const StringVector forwarded[] = {
    {"-Xarch_arm64", "-c"},
    {"-Xarch_arm64", "-M"},
    {"-Xarch_arm64", "-MM"},
    {"-Xarch_arm64", "-emit-ast"},
    {"-Xarch_arm64", "-xc"},
    {"-Xarch_arm64", "-x", "c"},
    {"-Xarch_arm64", "-darwin-target-variant-triple=x86_64-apple-ios13.1"},
    {"-Xarch_x86_64", "-Xarch_arm64"},
  };

  for (const StringVector &args : forwarded) {
    ut::Context context(args[1]);
    StringVector command = {"-arch", "x86_64", "-arch", "arm64"};
    command.insert(command.end(), args.begin(), args.end());
    command.insert(command.end(), {"a.o", "-o", "a.out"});

    const Run run = inst.run(Clang, command);
    checkSucceeded(run);
    CHECK_EQ(run.diagnostics, "");
    // Still a linking call.
    CHECK(run.has("-fuse-ld=lld"));
    CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"x86_64", "arm64"}));

    // In place among the arguments of the user.
    const int index = run.indexOf(args[0]);
    REQUIRE(index >= 0);
    CHECK_EQ(StringVector(run.args.begin() + index,
                          run.args.begin() + index + args.size()),
             args);
    CHECK_EQ(run.args.back(), "a.out");
  }
}

TEST("Xarch checks include paths") {
  Installation inst;
  const char *const joined[] = {"-I/usr/include", "-isystem/usr/include",
                                "--include-directory=/usr/include",
                                "-iframework/usr/include"};

  for (const char *option : joined) {
    ut::Context context(option);
    const Run run = inst.run(Clang, {"-Xarch_arm64", option, "-c", "a.c"});
    checkSucceeded(run);
    CHECK(run.orderOf("-Xarch_arm64", option));
#ifdef __APPLE__
    CHECK_NOT_CONTAINS(run.diagnostics, "possibly dangerous include path");
#else
    CHECK_CONTAINS(run.diagnostics,
                   "possibly dangerous include path specified: '");
    CHECK_CONTAINS(run.diagnostics, " /usr/include'");
#endif
  }

  // A separate value does not work after -Xarch_; Clang reports it.
  const Run separate =
      inst.run(Clang, {"-Xarch_arm64", "-I", "/usr/include", "-c", "a.c"});
  checkSucceeded(separate);
  CHECK_EQ(separate.diagnostics, "");

  const Run fine = inst.run(Clang, {"-Xarch_arm64", "-I/opt/x", "-c", "a.c"});
  checkSucceeded(fine);
  CHECK_EQ(fine.diagnostics, "");
}

// GCC rejects -Xarch_ itself. The wrapper refuses only the options that it
// applies to all architectures, reads a deployment target (see below) and
// forwards the rest.
TEST("Xarch with GCC") {
  Installation inst;
  inst.installFakeGCC();

  const Run arch = inst.run(Gcc, {"-Xarch_x86_64", "-m32", "-c", "a.c"});
  checkSucceeded(arch);
  CHECK(arch.orderOf("-Xarch_x86_64", "-m32"));
  CHECK_EQ(arch.diagnostics, "");

  const Run include =
      inst.run(Gcc, {"-Xarch_x86_64", "-I/usr/include", "-c", "a.c"});
  checkSucceeded(include);
  CHECK_EQ(include.diagnostics, "");

  checkFailed(inst.run(Gcc, {"-Xarch_x86_64", "-nostdinc", "-c", "a.c"}),
              "osxcross applies '-nostdinc' to all architectures");
}

// As an extension, -Xarch_<arch> -stdlib= applies to GCC if <arch> is the
// architecture of the call.
TEST("Xarch C++ library with GCC") {
  Installation inst;
  inst.installFakeGCC();

  const Run same =
      inst.run(GccXX, {"-Xarch_x86_64", "-stdlib=libc++", "a.o", "-o", "a"});
  checkSucceeded(same);
  CHECK(same.has("-nostdinc++"));
  CHECK(same.has("-lc++"));
  CHECK(!same.has("-Xarch_x86_64"));
  CHECK_CONTAINS(same.diagnostics,
                 "'-Xarch_x86_64 -stdlib=' is an osxcross extension");

  const Run other =
      inst.run(GccXX, {"-Xarch_arm64", "-stdlib=libc++", "a.o", "-o", "a"});
  checkSucceeded(other);
  CHECK(!other.has("-nostdinc++"));
  CHECK(!other.has("-lc++"));
  CHECK(!other.has("-Xarch_arm64"));
  CHECK_CONTAINS(other.diagnostics,
                 "argument unused during compilation: "
                 "'-Xarch_arm64 -stdlib=libc++'");
}

//
// -Xarch_<arch> -mmacosx-version-min=
//

namespace {

// Runs the wrapper as Clang for x86_64 and arm64, with args before -c a.c.
Run runUniversal(Installation &inst, const StringVector &args,
                 const StringVector &env = {}) {
  StringVector command = {"-arch", "x86_64", "-arch", "arm64"};
  command.insert(command.end(), args.begin(), args.end());
  command.insert(command.end(), {"-c", "a.c"});
  return inst.run(Clang, command, env);
}

} // unnamed namespace

TEST("an Xarch deployment target is read by the wrapper") {
  Installation inst;

  for (const char *name : {"-mmacosx-version-min=", "-mmacos-version-min="}) {
    ut::Context context(name);
    const Run run =
        runUniversal(inst, {"-Xarch_arm64", std::string(name) + "13.0"});
    checkSucceeded(run);
    CHECK_EQ(run.diagnostics, "");
    // The default of SDK 27.3 for x86_64.
    CHECK_EQ(versionMinFor(run, "x86_64"), "12.0.0");
    CHECK_EQ(versionMinFor(run, "arm64"), "13.0.0");
    CHECK_EQ(countPrefix(run, "-mmacosx-version-min="), 2);
    CHECK(!run.hasPrefix("-mmacos-version-min="));
    CHECK_EQ(run.count("-Xarch_arm64"), 1);
  }

  // If all architectures have the same value, the option is passed once.
  const Run same = runUniversal(inst, {"-Xarch_arm64",
                                       "-mmacosx-version-min=12.0"});
  checkSucceeded(same);
  CHECK(!same.hasPrefix("-Xarch_"));
  CHECK_EQ(deploymentTarget(same), tools::toolchain::OSVersion(12, 0));
}

// For each architecture, the last option counts, after -Xarch_ or not.
TEST("Xarch and plain deployment targets in every order") {
  Installation inst;
  const struct {
    StringVector args;
    const char *x86;
    const char *arm;
  } cases[] = {
    {{"-Xarch_x86_64", "-mmacosx-version-min=12.1", "-Xarch_arm64",
      "-mmacosx-version-min=13.0", "-mmacosx-version-min=14.0"},
     "14.0.0", "14.0.0"},
    {{"-mmacosx-version-min=14.0", "-Xarch_x86_64",
      "-mmacosx-version-min=12.1", "-Xarch_arm64",
      "-mmacosx-version-min=13.0"},
     "12.1.0", "13.0.0"},
    {{"-Xarch_arm64", "-mmacosx-version-min=13.0",
      "-mmacosx-version-min=14.0", "-Xarch_x86_64",
      "-mmacosx-version-min=12.1"},
     "12.1.0", "14.0.0"},
    {{"-Xarch_arm64", "-mmacosx-version-min=13.0", "-Xarch_arm64",
      "-mmacosx-version-min=15.0"},
     "12.0.0", "15.0.0"},
    {{"-mmacos-version-min=14.0", "-Xarch_arm64",
      "-mmacos-version-min=13.0"},
     "14.0.0", "13.0.0"},
  };

  for (const auto &c : cases) {
    std::string line;

    for (const std::string &arg : c.args)
      line += arg + " ";

    ut::Context context(line);
    const Run run = runUniversal(inst, c.args);
    checkSucceeded(run);
    CHECK_EQ(run.diagnostics, "");
    CHECK_EQ(versionMinFor(run, "x86_64"), c.x86);
    CHECK_EQ(versionMinFor(run, "arm64"), c.arm);
  }
}

TEST("Xarch deployment targets with a triple, -mtargetos= and the variable") {
  Installation inst;
  const StringVector arm14 = {"-Xarch_arm64", "-mmacosx-version-min=14.0"};

  // A macos triple wins over all of them, with a warning.
  StringVector args = arm14;
  args.push_back("--target=x86_64-apple-macos13");
  const Run triple = runUniversal(inst, args);
  checkSucceeded(triple);
  CHECK(!triple.hasPrefix("-Xarch_"));
  CHECK_EQ(deploymentTarget(triple), tools::toolchain::OSVersion(13, 0));
  CHECK_CONTAINS(triple.diagnostics,
                 "overriding the deployment target 14.0 with the version "
                 "of the target triple 'x86_64-apple-macos13'");

  // The warning is for the target that is overridden, which need not be the
  // last one given.
  const Run x86 = runUniversal(inst, {"-mmacosx-version-min=12.0",
                                      "-Xarch_arm64",
                                      "-mmacosx-version-min=13.0",
                                      "--target=x86_64-apple-macos13"});
  checkSucceeded(x86);
  CHECK_EQ(deploymentTarget(x86), tools::toolchain::OSVersion(13, 0));
  CHECK_EQ(x86.diagnostics,
           "osxcross: warning: overriding the deployment target 12.0 with "
           "the version of the target triple 'x86_64-apple-macos13'\n");

  // Once, also if it overrides the target of several architectures.
  const Run both = runUniversal(inst, {"-mmacosx-version-min=12.0",
                                       "--target=x86_64-apple-macos13"});
  checkSucceeded(both);
  CHECK_EQ(both.diagnostics,
           "osxcross: warning: overriding the deployment target 12.0 with "
           "the version of the target triple 'x86_64-apple-macos13'\n");

  // A darwin triple and MACOSX_DEPLOYMENT_TARGET apply to the other
  // architectures.
  args = arm14;
  args.push_back("--target=x86_64-apple-darwin22");
  const Run darwin = runUniversal(inst, args);
  checkSucceeded(darwin);
  CHECK_EQ(versionMinFor(darwin, "x86_64"), "13.0.0");
  CHECK_EQ(versionMinFor(darwin, "arm64"), "14.0.0");

  const Run env = runUniversal(inst, arm14,
                               {"MACOSX_DEPLOYMENT_TARGET=13.0"});
  checkSucceeded(env);
  CHECK_EQ(versionMinFor(env, "x86_64"), "13.0.0");
  CHECK_EQ(versionMinFor(env, "arm64"), "14.0.0");
  CHECK_EQ(env.env("MACOSX_DEPLOYMENT_TARGET"), "");

  // As with Clang 14 and later.
  args = arm14;
  args.push_back("-mtargetos=macos13");
  checkFailed(runUniversal(inst, args),
              "cannot specify '-mmacos-version-min=14.0' along with "
              "'-mtargetos=macos13'");
}

// Clang checks -mtargetos= against -mmacosx-version-min and the triple for
// each architecture, with the options that apply to it (Clang 18 and 23).
TEST("Xarch -mtargetos= is read for its architecture") {
  Installation inst;

  const struct {
    StringVector args;
    const char *x86;
    const char *arm;
  } cases[] = {
    {{"-Xarch_arm64", "-mtargetos=macos13"}, "12.0.0", "13.0.0"},
    {{"-mtargetos=macos14", "-Xarch_arm64", "-mtargetos=macos13"},
     "14.0.0", "13.0.0"},
    {{"-Xarch_x86_64", "-mtargetos=macos13", "-Xarch_arm64",
      "-mmacosx-version-min=14.0"},
     "13.0.0", "14.0.0"},
  };

  for (const auto &c : cases) {
    std::string line;

    for (const std::string &arg : c.args)
      line += arg + " ";

    ut::Context context(line);
    const Run run = runUniversal(inst, c.args);
    checkSucceeded(run);
    CHECK_EQ(run.diagnostics, "");
    CHECK_EQ(versionMinFor(run, "x86_64"), c.x86);
    CHECK_EQ(versionMinFor(run, "arm64"), c.arm);
  }

  checkFailed(runUniversal(inst, {"-Xarch_arm64", "-mtargetos=ios15"}),
              "'-mtargetos=ios15': expected 'macos<version>' or "
              "'macosx<version>'");
  checkFailed(runUniversal(inst, {"-Xarch_arm64", "-mtargetos=macos13",
                                  "--target=x86_64-apple-macos13"}),
              "cannot specify '-mtargetos=macos13' along with '-target'");
  checkFailed(runUniversal(inst, {"-mtargetos=macos13", "-Xarch_arm64",
                                  "-mmacosx-version-min=14.0"}),
              "cannot specify '-mmacos-version-min=14.0' along with "
              "'-mtargetos=macos13'");

  // The options of an architecture that is not built do not conflict.
  const Run notBuilt = inst.run(Clang, {"-arch", "x86_64",
                                        "-mtargetos=macos13", "-Xarch_arm64",
                                        "-mmacosx-version-min=14.0", "-c",
                                        "a.c"});
  checkSucceeded(notBuilt);
  CHECK_EQ(notBuilt.diagnostics,
           "osxcross: warning: argument unused during compilation: "
           "'-Xarch_arm64 -mmacosx-version-min=14.0'\n");
  CHECK_EQ(deploymentTarget(notBuilt), tools::toolchain::OSVersion(13, 0));

  const Run unused = inst.run(Clang, {"-arch", "x86_64", "-Xarch_arm64",
                                      "-mtargetos=macos13", "-c", "a.c"});
  checkSucceeded(unused);
  CHECK_EQ(unused.diagnostics,
           "osxcross: warning: argument unused during compilation: "
           "'-Xarch_arm64 -mtargetos=macos13'\n");
}

// The options for the architecture that clang++-gstdc++ leaves out with
// Clang before 16 do not conflict either.
TEST("Xarch deployment targets of the architecture of clang++-gstdc++") {
  Installation inst;
  inst.useClang("14.0.6");
  inst.installGCCLibstdcxx();
  const Run run = inst.run("o64-clang++-gstdc++",
                           {"-arch", "x86_64", "-arch", "arm64",
                            "-mtargetos=macos13", "-Xarch_arm64",
                            "-mmacosx-version-min=14.0", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"x86_64"}));
  CHECK_EQ(deploymentTarget(run), tools::toolchain::OSVersion(13, 0));
  CHECK_CONTAINS(run.diagnostics,
                 "argument unused during compilation: '-Xarch_arm64 "
                 "-mmacosx-version-min=14.0'");
}

TEST("Xarch deployment targets take the names of -arch") {
  Installation inst;
  const Run arm = runUniversal(inst, {"-Xarch_aarch64",
                                      "-mmacosx-version-min=13.0"});
  checkSucceeded(arm);
  CHECK_EQ(arm.diagnostics, "");
  CHECK_EQ(versionMinFor(arm, "arm64"), "13.0.0");
  CHECK(!arm.has("-Xarch_aarch64"));

  Installation old(Flavor::STABLE_SDK_10_13);
  const Run i386 = old.run("o64-clang",
                           {"-arch", "i386", "-arch", "x86_64", "-Xarch_i686",
                            "-mmacosx-version-min=10.5", "-c", "a.c"});
  checkSucceeded(i386);
  CHECK_EQ(versionMinFor(i386, "i386"), "10.5.0");
  CHECK_EQ(versionMinFor(i386, "x86_64"), "10.6.0");
  // The lowest target is below 10.6.
  CHECK_CONTAINS(i386.diagnostics, "deployment targets below macOS 10.6");
}

TEST("an unused Xarch deployment target gets a warning") {
  Installation inst;

  const Run unknown = runUniversal(inst, {"-Xarch_foo",
                                          "-mmacosx-version-min=13.0"});
  checkSucceeded(unknown);
  CHECK_EQ(unknown.diagnostics,
           "osxcross: warning: argument unused during compilation: "
           "'-Xarch_foo -mmacosx-version-min=13.0'\n");
  CHECK(!unknown.has("-Xarch_foo"));
  CHECK(!unknown.hasPrefix("-Xarch_"));
  CHECK_EQ(deploymentTarget(unknown), tools::toolchain::OSVersion(12, 0));

  const Run notBuilt = inst.run(Clang, {"-arch", "x86_64", "-Xarch_arm64",
                                        "-mmacosx-version-min=13.0", "-c",
                                        "a.c"});
  checkSucceeded(notBuilt);
  CHECK_EQ(notBuilt.diagnostics,
           "osxcross: warning: argument unused during compilation: "
           "'-Xarch_arm64 -mmacosx-version-min=13.0'\n");
  CHECK(!notBuilt.hasPrefix("-Xarch_"));
  CHECK_EQ(deploymentTarget(notBuilt), tools::toolchain::OSVersion(12, 0));
}

TEST("an Xarch deployment target needs a value") {
  Installation inst;
  checkFailed(runUniversal(inst, {"-Xarch_arm64", "-mmacosx-version-min"}),
              "expected '-Xarch_arm64 -mmacosx-version-min=<val>' instead of "
              "'-Xarch_arm64 -mmacosx-version-min'");
  checkFailed(runUniversal(inst, {"-Xarch_arm64", "-mmacosx-version-min="}),
              "expected '-Xarch_arm64 -mmacosx-version-min=<val>'");

  const Run notVersion = runUniversal(inst, {"-Xarch_arm64",
                                             "-mmacosx-version-min=13.00"});
  checkSucceeded(notVersion);
  CHECK_CONTAINS(notVersion.diagnostics,
                 "'-mmacosx-version-min=' (13.0.0 != 13.00)");
  CHECK_EQ(versionMinFor(notVersion, "arm64"), "13.0.0");
}

TEST("an Xarch deployment target is raised to what the architecture needs") {
  Installation inst(Flavor::STABLE_SDK_14_5);
  const std::string clang = inst.toolName("x86_64", "clang");

  const Run arm = inst.run(clang, {"-arch", "x86_64", "-arch", "arm64",
                                   "-Xarch_arm64",
                                   "-mmacosx-version-min=10.15", "-c",
                                   "a.c"});
  checkSucceeded(arm);
  CHECK_EQ(arm.diagnostics, "");
  CHECK_EQ(versionMinFor(arm, "x86_64"), "10.13.0");
  CHECK_EQ(versionMinFor(arm, "arm64"), "11.0.0");

  // x86_64 and x86_64h get the higher one of their targets.
  const Run family = inst.run(clang, {"-arch", "x86_64", "-arch", "x86_64h",
                                      "-Xarch_x86_64",
                                      "-mmacosx-version-min=10.6",
                                      "-Xarch_x86_64h",
                                      "-mmacosx-version-min=10.9", "-c",
                                      "a.c"});
  checkSucceeded(family);
  CHECK(!family.hasPrefix("-Xarch_"));
  CHECK_EQ(deploymentTarget(family), tools::toolchain::OSVersion(10, 9));
  CHECK_EQ(family.diagnostics,
           "osxcross: warning: 'x86_64' and 'x86_64h' cannot have different "
           "deployment targets; using 10.9 for both\n");
}

// As with Clang 23: -Xarch_x86_64 applies to x86_64h alone and the other way
// round, but -Xarch_arm64 does not apply to arm64e.
TEST("Xarch deployment target of the other x86_64 architecture") {
  Installation inst(Flavor::STABLE_SDK_14_5);
  const std::string clang = inst.toolName("x86_64", "clang");

  const Run haswell = inst.run(clang, {"-arch", "x86_64h", "-Xarch_x86_64",
                                       "-mmacosx-version-min=10.15", "-c",
                                       "a.c"});
  checkSucceeded(haswell);
  CHECK_EQ(haswell.diagnostics, "");
  CHECK(!haswell.hasPrefix("-Xarch_"));
  CHECK_EQ(deploymentTarget(haswell), tools::toolchain::OSVersion(10, 15));

  const Run plain = inst.run(clang, {"-arch", "x86_64", "-Xarch_x86_64h",
                                     "-mmacosx-version-min=10.15", "-c",
                                     "a.c"});
  checkSucceeded(plain);
  CHECK_EQ(plain.diagnostics, "");
  CHECK_EQ(deploymentTarget(plain), tools::toolchain::OSVersion(10, 15));

  // With both built, -Xarch_x86_64 applies to x86_64 only, and x86_64h gets
  // the higher target of the two.
  const Run both = inst.run(clang, {"-arch", "x86_64", "-arch", "x86_64h",
                                    "-Xarch_x86_64",
                                    "-mmacosx-version-min=10.15", "-c",
                                    "a.c"});
  checkSucceeded(both);
  CHECK_EQ(deploymentTarget(both), tools::toolchain::OSVersion(10, 15));

  const Run arm64e = inst.run(clang, {"-arch", "arm64e", "-Xarch_arm64",
                                      "-mmacosx-version-min=13.0", "-c",
                                      "a.c"});
  checkSucceeded(arm64e);
  CHECK_EQ(arm64e.diagnostics,
           "osxcross: warning: argument unused during compilation: "
           "'-Xarch_arm64 -mmacosx-version-min=13.0'\n");
  CHECK_EQ(deploymentTarget(arm64e), tools::toolchain::OSVersion(11, 0));
}

// An extension for GCC, which builds one architecture: the deployment target
// after -Xarch_ applies if the architecture is the one of the call.
TEST("Xarch deployment targets with GCC") {
  Installation inst;
  inst.installFakeGCC();

  const Run same = inst.run(Gcc, {"-Xarch_x86_64",
                                  "-mmacosx-version-min=13.0", "-c", "a.c"});
  checkSucceeded(same);
  CHECK_EQ(deploymentTarget(same), tools::toolchain::OSVersion(13, 0));
  CHECK(!same.has("-Xarch_x86_64"));
  CHECK_CONTAINS(same.diagnostics,
                 "'-Xarch_x86_64 -mmacosx-version-min=' is an osxcross "
                 "extension");

  const Run alias = inst.run(Gcc, {"-Xarch_x86_64", "-mmacos-version-min=13.1",
                                   "-c", "a.c"});
  checkSucceeded(alias);
  CHECK_EQ(deploymentTarget(alias), tools::toolchain::OSVersion(13, 1));

  const Run targetOS = inst.run(Gcc, {"-Xarch_x86_64",
                                      "-mtargetos=macos13.2", "-c", "a.c"});
  checkSucceeded(targetOS);
  CHECK_EQ(deploymentTarget(targetOS), tools::toolchain::OSVersion(13, 2));

  // The last one counts, as without -Xarch_.
  const Run last = inst.run(Gcc, {"-mmacosx-version-min=13.0", "-Xarch_x86_64",
                                  "-mmacosx-version-min=14.0", "-c", "a.c"});
  checkSucceeded(last);
  CHECK_EQ(deploymentTarget(last), tools::toolchain::OSVersion(14, 0));

  const Run other = inst.run(Gcc, {"-Xarch_arm64", "-mmacosx-version-min=13.0",
                                   "-c", "a.c"});
  checkSucceeded(other);
  CHECK_CONTAINS(other.diagnostics,
                 "argument unused during compilation: '-Xarch_arm64 "
                 "-mmacosx-version-min=13.0'");
  CHECK_EQ(deploymentTarget(other), tools::toolchain::OSVersion(12, 0));
  CHECK(!other.hasPrefix("-Xarch_"));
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

  checkFailed(inst.run("o32-clang", {"-isysroot",
                                     Installation::dataSDK("MacOSX10.14.sdk"),
                                     "-c", "a.c"}),
              "Architecture 'i386' requires macOS 10.13 SDK (or earlier)");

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

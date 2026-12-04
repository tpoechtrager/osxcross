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


// The target triple of the user, -target <triple> and --target=<triple>. A
// triple for macOS sets the architecture unless there is an -arch, and its
// version sets the deployment target with the same precedence as in Clang. The
// wrapper removes the triple and passes its own. Any other triple is an error.
// Also tested: -mtargetos=, which names the OS and its version, and
// -darwin-target-variant, which the wrapper removes with a warning.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/driver/compiler.h"
#include "tools/toolchain.h"

using namespace harness;
using tools::toolchain::OSVersion;

namespace {

// The two spellings that Clang accepts.
const char *const Spellings[] = {"-target", "--target="};

// The arguments that give triple in the given spelling, followed by more.
StringVector tripleArgs(const char *spelling, const std::string &triple,
                        const StringVector &more = {"-c", "a.c"}) {
  StringVector args;

  if (spelling[1] == '-') {
    args.push_back(spelling + triple);
  } else {
    args.push_back(spelling);
    args.push_back(triple);
  }

  args.insert(args.end(), more.begin(), more.end());
  return args;
}

// Checks that the wrapper passed only its own triple and none of the user.
void checkOwnTripleOnly(const Run &run, const std::string &triple) {
  CHECK_EQ(run.count("-target"), 1);
  CHECK_EQ(run.argAfter("-target"), triple);
  CHECK(!run.hasPrefix("--target="));
}

// The deployment target that the wrapper passes for the triple of the user in
// the given spelling, with the other arguments and the environment.
OSVersion targetOf(Installation &inst, const char *spelling,
                   const std::string &triple, const StringVector &more,
                   const StringVector &env = StringVector()) {
  StringVector args = tripleArgs(spelling, triple, more);
  args.insert(args.end(), {"-c", "a.c"});
  const Run run = inst.run(Clang, args, env);
  checkSucceeded(run);
  return deploymentTarget(run);
}

const char *const Overriding = "overriding the deployment target";

} // unnamed namespace

//
// The architecture
//

TEST("a triple for macOS gives the architecture") {
  Installation inst;

  for (const char *spelling : Spellings) {
    for (const char *os : {"macos12", "macosx12", "darwin21", "macos",
                           "macosx", "darwin", "macosx12.3", "darwin21.4"}) {
      const Run x86 = inst.run(ArmClang, tripleArgs(spelling,
                                                    "x86_64-apple-" +
                                                        std::string(os)));
      checkSucceeded(x86);
      CHECK_EQ(x86.allArgsAfter("-arch"), (StringVector{"x86_64"}));
      // The wrapper's triple keeps the Darwin version of the build, which
      // names its SDK.
      checkOwnTripleOnly(x86, "x86_64-apple-darwin27.3");

      const Run arm = inst.run(Clang, tripleArgs(spelling,
                                                 "arm64-apple-" +
                                                     std::string(os)));
      checkSucceeded(arm);
      CHECK_EQ(arm.allArgsAfter("-arch"), (StringVector{"arm64"}));
      checkOwnTripleOnly(arm, "arm64-apple-darwin27.3");
    }
  }

  const Run arm64e = inst.run(Clang, {"--target=arm64e-apple-macos12", "-c",
                                      "a.c"});
  checkSucceeded(arm64e);
  CHECK_EQ(arm64e.allArgsAfter("-arch"), (StringVector{"arm64e"}));
  checkOwnTripleOnly(arm64e, "arm64e-apple-darwin27.3");

  // aarch64 is arm64.
  const Run aarch64 = inst.run(Clang, {"--target=aarch64-apple-macos12", "-c",
                                       "a.c"});
  checkSucceeded(aarch64);
  CHECK_EQ(aarch64.allArgsAfter("-arch"), (StringVector{"arm64"}));
}

TEST("the same architecture as the program name") {
  Installation inst;
  const Run run = inst.run("oa64-clang", {"--target=arm64-apple-macos13", "-c",
                                          "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"arm64"}));
  checkOwnTripleOnly(run, "arm64-apple-darwin27.3");
  CHECK_EQ(run.diagnostics, "");
}

TEST("-arch beats the architecture of the triple") {
  Installation inst;

  for (const char *spelling : Spellings) {
    const Run after = inst.run(Clang, tripleArgs(spelling,
                                                 "arm64-apple-macos12",
                                                 {"-arch", "x86_64", "-c",
                                                  "a.c"}));
    checkSucceeded(after);
    CHECK_EQ(after.allArgsAfter("-arch"), (StringVector{"x86_64"}));

    StringVector args = {"-arch", "x86_64"};
    const StringVector rest = tripleArgs(spelling, "arm64-apple-macos12");
    args.insert(args.end(), rest.begin(), rest.end());
    const Run before = inst.run(ArmClang, args);
    checkSucceeded(before);
    CHECK_EQ(before.allArgsAfter("-arch"), (StringVector{"x86_64"}));
    CHECK_EQ(before.count("-target"), 1);
    CHECK(!before.hasPrefix("--target="));
  }

  const Run two = inst.run(Clang, {"--target=x86_64-apple-macos13", "-arch",
                                   "x86_64", "-arch", "arm64", "-c", "a.c"});
  checkSucceeded(two);
  CHECK_EQ(two.allArgsAfter("-arch"), (StringVector{"x86_64", "arm64"}));
  // The version still counts, for both architectures.
  CHECK_EQ(deploymentTarget(two), OSVersion(13, 0));
}

TEST("the last triple counts") {
  Installation inst;

  const Run x86 = inst.run(Clang, {"--target=arm64-apple-macos12", "-target",
                                   "x86_64-apple-macos13", "-c", "a.c"});
  checkSucceeded(x86);
  CHECK_EQ(x86.allArgsAfter("-arch"), (StringVector{"x86_64"}));
  CHECK_EQ(deploymentTarget(x86), OSVersion(13, 0));
  checkOwnTripleOnly(x86, "x86_64-apple-darwin27.3");

  const Run arm = inst.run(Clang, {"-target", "x86_64-apple-macos13",
                                   "--target=arm64-apple-macos14", "-c",
                                   "a.c"});
  checkSucceeded(arm);
  CHECK_EQ(arm.allArgsAfter("-arch"), (StringVector{"arm64"}));
  CHECK_EQ(deploymentTarget(arm), OSVersion(14, 0));

  // If the last triple has no version, the default deployment target applies;
  // the version of the earlier triple does not count.
  const Run unversioned = inst.run(Clang, {"--target=x86_64-apple-macos14",
                                           "--target=x86_64-apple-macos",
                                           "-c", "a.c"});
  checkSucceeded(unversioned);
  CHECK_EQ(deploymentTarget(unversioned), OSVersion(12, 0));
}

TEST("-m32 and -m64 change the architecture of the triple") {
  Installation old(Flavor::STABLE_SDK_10_13);
  old.linkSDK("MacOSX10.13.sdk");
  const std::string sdk = old.sdkPath("MacOSX10.13.sdk");

  for (const char *spelling : Spellings) {
    const Run to64 = old.run("o64-clang", tripleArgs(spelling,
                                                     "i386-apple-macos10.13",
                                                     {"-m64", "-isysroot", sdk,
                                                      "-c", "a.c"}));
    checkSucceeded(to64);
    CHECK_EQ(to64.allArgsAfter("-arch"), (StringVector{"x86_64"}));

    const Run to32 = old.run("o64-clang", tripleArgs(spelling,
                                                     "x86_64-apple-macos10.13",
                                                     {"-m32", "-isysroot", sdk,
                                                      "-c", "a.c"}));
    checkSucceeded(to32);
    CHECK_EQ(to32.allArgsAfter("-arch"), (StringVector{"i386"}));
    checkOwnTripleOnly(to32, "i386-apple-darwin17");
  }

  Installation inst;
  const Run arm = inst.run(Clang, {"-m64", "--target=arm64-apple-macos12",
                                   "-c", "a.c"});
  checkSucceeded(arm);
  CHECK_EQ(arm.allArgsAfter("-arch"), (StringVector{"arm64"}));

  checkFailed(inst.run(Clang, {"--target=arm64-apple-macos12", "-m32", "-c",
                               "a.c"}),
              "'-m32' is not supported for 'arm64': macOS has no 32-bit ARM");
}

TEST("i486, i586 and i686 are i386") {
  Installation old(Flavor::STABLE_SDK_10_13);
  old.linkSDK("MacOSX10.13.sdk");
  const std::string sdk = old.sdkPath("MacOSX10.13.sdk");

  for (const char *arch : {"i386", "i486", "i586", "i686"}) {
    const Run run = old.run("o64-clang",
                            {"--target=" + std::string(arch) +
                                 "-apple-macos10.13",
                             "-isysroot", sdk, "-c", "a.c"});
    checkSucceeded(run);
    CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"i386"}));
    checkOwnTripleOnly(run, "i386-apple-darwin17");
  }
}

TEST("x86_64h where the build supports it") {
  Installation inst(Flavor::STABLE_SDK_14_5);
  const Run run = inst.run("o64-clang", {"--target=x86_64h-apple-macos12",
                                         "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"x86_64h"}));
  checkOwnTripleOnly(run, "x86_64h-apple-" + inst.target());
  CHECK_EQ(deploymentTarget(run), OSVersion(12, 0));
}

TEST("a triple in a response file") {
  Installation inst;
  REQUIRE(ut::writeFile(ut::tmpDir() + "/args.rsp",
                        "-target x86_64-apple-macos13\n"));
  const Run run = inst.run(ArmClang, {"@" + ut::tmpDir() + "/args.rsp", "-c",
                                      "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"x86_64"}));
  CHECK_EQ(deploymentTarget(run), OSVersion(13, 0));
  checkOwnTripleOnly(run, "x86_64-apple-darwin27.3");
}

TEST("an architecture that the build does not support") {
  Installation inst; // SUPPORTED_ARCHS: arm64 arm64e x86_64
  checkFailed(inst.run(Clang, {"--target=x86_64h-apple-macos12", "-c",
                               "a.c"}),
              "architecture 'x86_64h' is not supported!");
  checkFailed(inst.run(Clang, {"--target=i386-apple-macos10.13", "-c",
                               "a.c"}),
              "architecture 'i386' is not supported!");
}

TEST("clang++-gstdc++ uses the libstdc++ of its architecture") {
  Installation inst;
  inst.installGCCLibstdcxx("16.1.0");
  const Run run = inst.run("o64-clang++-gstdc++",
                           {"--target=arm64-apple-macos12", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"arm64"}));
  const StringVector headers = run.allArgsAfter("-isystem");
  REQUIRE(headers.size() >= 1);
  CHECK_EQ(headers[0],
           inst.binDir() + "/../aarch64-apple-darwin27.3/include/c++/16.1.0");
}

// #443: the command of the issue, with its triple.
TEST("the command of #443") {
  Installation inst;
  const Run run = inst.run("arm64-apple-darwin27.3-clang++",
                           {"-arch", "arm64", "-x", "assembler-with-cpp",
                            "-m64", "--target=arm64-apple-darwin", "-c", "-o",
                            "factorial.o", "factorial.S"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"arm64"}));
  checkOwnTripleOnly(run, "arm64-apple-darwin27.3");
}

// #454: Clang looks for the linker under the name of the last triple. The
// wrapper's triple is the only one, so Clang finds the wrapper's ld.
TEST("the command of #454 passes only the wrapper's triple") {
  Installation inst(Flavor::STABLE_SDK_27_3);
  const Run run = inst.run("arm64-apple-darwin27.3-clang",
                           {"--target=arm64-apple-macosx", "test.c"});
  checkSucceeded(run);
  checkOwnTripleOnly(run, "arm64-apple-darwin27.3");
}

//
// Triples that the wrapper passes on
//

TEST("a triple that is not for macOS is an error") {
  Installation inst;
  const struct {
    const char *triple;
    const char *reason;
  } cases[] = {
    {"arm64-apple-ios13",
     "unknown OS 'ios13', expected 'darwin', 'macosx' or 'macos'"},
    {"x86_64-linux-gnu", "unknown vendor 'linux', expected 'apple'"},
    {"riscv64-apple-macos12", "unknown architecture 'riscv64'"},
    {"x86_64-unknown-darwin", "unknown vendor 'unknown', expected 'apple'"},
    {"x86_64-pc-macos12", "unknown vendor 'pc', expected 'apple'"},
    {"x86_64-macos12",
     "'x86_64-macos12' is not of the form <arch>-<vendor>-<os>"},
    {"x86_64-apple-macosxfoo", "invalid version 'foo' in OS 'macosxfoo'"},
    {"x86_64-apple-darwin3", "invalid version '3' in OS 'darwin3'"},
    {"x86_64-apple-macos12-",
     "'x86_64-apple-macos12-' is not of the form <arch>-<vendor>-<os>"},
    {"x86_64",
     "'x86_64' is not of the form <arch>-<vendor>-<os>"},
    {"x86_64-apple-macosx13-foo",
     "unexpected 'foo' after the OS 'macosx13'"},
    {"x86_64-apple-ios14-macabi",
     "unknown OS 'ios14', expected 'darwin', 'macosx' or 'macos'"},
  };

  for (const auto &c : cases) {
    const Run separate = inst.run(ArmClang, {"-target", c.triple, "-c",
                                             "a.c"});
    checkFailed(separate, "'-target " + std::string(c.triple) + "': " +
                              c.reason);
    CHECK_EQ(separate.diagnosticLines(), 1);

    const Run joined = inst.run(ArmClang, {std::string("--target=") +
                                               c.triple,
                                           "-c", "a.c"});
    checkFailed(joined, "'--target=" + std::string(c.triple) + "': " +
                            c.reason);
  }

  // Also after a triple for macOS.
  checkFailed(inst.run(Clang, {"--target=arm64-apple-macos13", "-target",
                               "arm64-apple-ios17", "-c", "a.c"}),
              "'-target arm64-apple-ios17': unknown OS 'ios17'");
}

TEST("-target as the value of another option is no triple") {
  Installation inst;
  const Run run = inst.run(ArmClang, {"-Xclang", "-target", "-Xclang",
                                      "x86_64-apple-macos13", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"arm64"}));
  CHECK_EQ(deploymentTarget(run), OSVersion(12, 0));
  CHECK_EQ(run.allArgsAfter("-Xclang"),
           (StringVector{"-target", "x86_64-apple-macos13"}));
}

TEST("a missing value is an error") {
  Installation inst;
  checkFailed(inst.run(Clang, {"-c", "a.c", "-target"}),
              "missing argument for '-target'");
  checkFailed(inst.run(Clang, {"--target=", "-c", "a.c"}),
              "missing argument for '--target'");
  checkFailed(inst.run(Clang, {"--target", "x86_64-apple-macos12", "-c",
                               "a.c"}),
              "expected '--target=<val>'");
}

//
// The deployment target
//

TEST("the version of macos and macosx is the deployment target") {
  Installation inst;

  for (const char *spelling : Spellings) {
    CHECK(targetOf(inst, spelling, "x86_64-apple-macos13", {}) ==
          OSVersion(13, 0));
    CHECK(targetOf(inst, spelling, "x86_64-apple-macosx13.2", {}) ==
          OSVersion(13, 2));
    CHECK(targetOf(inst, spelling, "arm64-apple-macos14.1.2", {}) ==
          OSVersion(14, 1, 2));
    CHECK(targetOf(inst, spelling, "arm64-apple-macosx11", {}) ==
          OSVersion(11, 0));
  }
}

TEST("the version of darwin is the one of macOS") {
  Installation inst;
  const struct {
    const char *os;
    OSVersion version;
  } cases[] = {
    {"darwin19", OSVersion(10, 15)},  {"darwin20", OSVersion(11, 0)},
    {"darwin21", OSVersion(12, 0)},   {"darwin21.4", OSVersion(12, 3)},
    {"darwin22", OSVersion(13, 0)},   {"darwin22.0", OSVersion(13, 0)},
    {"darwin22.1", OSVersion(13, 0)}, {"darwin22.2", OSVersion(13, 1)},
    {"darwin23", OSVersion(14, 0)},   {"darwin23.1", OSVersion(14, 1)},
    {"darwin24.4", OSVersion(15, 4)}, {"darwin25", OSVersion(26, 0)},
    {"darwin25.5", OSVersion(26, 5)}, {"darwin27.3", OSVersion(27, 3)},
  };

  for (const char *spelling : Spellings) {
    for (const auto &c : cases)
      CHECK(targetOf(inst, spelling, "x86_64-apple-" + std::string(c.os),
                     {}) == c.version);
  }
}

TEST("without a version, the deployment target stays") {
  Installation inst;

  for (const char *spelling : Spellings) {
    for (const char *os : {"macos", "macosx", "darwin"}) {
      const std::string triple = "x86_64-apple-" + std::string(os);
      // The default of the build; Clang alone would take 10.4 for macos.
      CHECK_EQ(targetOf(inst, spelling, triple, {}), OSVersion(12, 0));
      CHECK(targetOf(inst, spelling, triple, {"-mmacosx-version-min=13.1"}) ==
            OSVersion(13, 1));
      CHECK_EQ(targetOf(inst, spelling, triple, {},
                     {"MACOSX_DEPLOYMENT_TARGET=11.2"}), OSVersion(11, 2));
    }
  }
}

TEST("macos and macosx win over -mmacosx-version-min") {
  Installation inst;

  for (const char *spelling : Spellings) {
    for (const char *option :
         {"-mmacosx-version-min=12.0", "-mmacos-version-min=12.0"}) {
      // In both orders.
      StringVector after = tripleArgs(spelling, "x86_64-apple-macos13",
                                      {option, "-c", "a.c"});
      StringVector before = {option};
      const StringVector rest = tripleArgs(spelling, "x86_64-apple-macos13");
      before.insert(before.end(), rest.begin(), rest.end());

      for (const StringVector &args : {after, before}) {
        const Run run = inst.run(Clang, args);
        checkSucceeded(run);
        CHECK_EQ(deploymentTarget(run), OSVersion(13, 0));
        CHECK(!run.has(option));
        CHECK_CONTAINS(run.diagnostics,
                       "overriding the deployment target 12.0 with the "
                       "version of the target triple "
                       "'x86_64-apple-macos13'");
        CHECK_EQ(run.diagnosticLines(), 1);
      }
    }
  }

  // The same version is no conflict.
  const Run same = inst.run(Clang, {"--target=x86_64-apple-macosx13",
                                    "-mmacosx-version-min=13.0", "-c", "a.c"});
  checkSucceeded(same);
  CHECK_EQ(deploymentTarget(same), OSVersion(13, 0));
  CHECK_EQ(same.diagnostics, "");
}

TEST("macos and macosx win over MACOSX_DEPLOYMENT_TARGET") {
  Installation inst;
  const Run run = inst.run(Clang, {"--target=x86_64-apple-macos13", "-c",
                                   "a.c"},
                           {"MACOSX_DEPLOYMENT_TARGET=11.0"});
  checkSucceeded(run);
  CHECK_EQ(deploymentTarget(run), OSVersion(13, 0));
  // As with Clang, without a warning.
  CHECK_EQ(run.diagnostics, "");

  // Also with an option.
  CHECK_EQ(targetOf(inst, "-target", "x86_64-apple-macosx13",
                 {"-mmacosx-version-min=12.0"},
                 {"MACOSX_DEPLOYMENT_TARGET=11.0"}), OSVersion(13, 0));
}

TEST("darwin loses to -mmacosx-version-min and "
     "MACOSX_DEPLOYMENT_TARGET") {
  Installation inst;

  for (const char *spelling : Spellings) {
    const std::string triple = "x86_64-apple-darwin22";
    CHECK_EQ(targetOf(inst, spelling, triple, {}), OSVersion(13, 0));
    CHECK(targetOf(inst, spelling, triple, {"-mmacosx-version-min=12.1"}) ==
          OSVersion(12, 1));
    CHECK_EQ(targetOf(inst, spelling, triple, {},
                   {"MACOSX_DEPLOYMENT_TARGET=11.0"}), OSVersion(11, 0));
    CHECK_EQ(targetOf(inst, spelling, triple, {"-mmacosx-version-min=12.1"},
                   {"MACOSX_DEPLOYMENT_TARGET=11.0"}), OSVersion(12, 1));

    // Without a warning.
    StringVector args = tripleArgs(spelling, triple,
                                   {"-mmacosx-version-min=12.1", "-c", "a.c"});
    const Run run = inst.run(Clang, args);
    CHECK_EQ(run.diagnostics, "");
  }
}

TEST("the version of the triple is checked against the SDK") {
  Installation inst;
  checkFailed(inst.run(Clang, {"--target=x86_64-apple-macos30", "-c", "a.c"}),
              "deployment target 30.0 is above the SDK maximum 27.3.99");
  checkFailed(inst.run(Clang, {"--target=x86_64-apple-darwin30", "-c", "a.c"}),
              "deployment target 30.0 is above the SDK maximum 27.3.99");
  checkFailed(inst.run(Clang, {"--target=x86_64-apple-macos10.9", "-c", "a.c"},
                       {"OSXCROSS_CHECK_MIN_DEPLOYMENT_TARGET=1"}),
              "deployment target 10.9 is below the SDK minimum 12.0");
  checkFailed(inst.run("o64-clang++-libc++",
                       {"--target=x86_64-apple-macos10.6", "-c", "a.cpp"}),
              "libc++ requires '-mmacosx-version-min=10.7' (or later)");
}

// Clang links arm64 for 11.0 in this case, but the SDK headers would see
// 10.15.
TEST("arm64 below 11.0 is raised to 11.0") {
  Installation inst;
  CHECK(targetOf(inst, "--target=", "arm64-apple-macos10.15", {}) ==
        OSVersion(11, 0));
}

//
// GCC
//

TEST("GCC takes the triple as an extension") {
  Installation inst;
  inst.installFakeGCC();
  const std::string arm = inst.binDir() + "/arm64-apple-darwin27.3-base-gcc";

  for (const char *spelling : Spellings) {
    const Run run = inst.run(Gcc, tripleArgs(spelling, "arm64-apple-macos13"));
    checkSucceeded(run);
    CHECK_EQ(run.compiler, arm);
    CHECK_EQ(deploymentTarget(run), OSVersion(13, 0));
    CHECK(!run.has("-target"));
    CHECK(!run.hasPrefix("--target"));
    CHECK(!run.has("-m64"));
    CHECK_CONTAINS(run.diagnostics,
                   std::string("'") + (spelling[1] == '-' ? "--target=" :
                                                             "-target") +
                       "' is an osxcross extension");
  }

  const Run quiet = inst.run(Gcc, {"--target=arm64-apple-macos13", "-c",
                                   "a.c"},
                             {"OSXCROSS_NO_EXTENSION_WARNINGS=1"});
  checkSucceeded(quiet);
  CHECK_EQ(quiet.compiler, arm);
  CHECK_EQ(quiet.diagnostics, "");
}

TEST("GCC with -arch, -m32 and the version") {
  Installation inst;
  inst.installFakeGCC();
  const std::string x86 = inst.binDir() + "/x86_64-apple-darwin27.3-base-gcc";
  const StringVector quiet = {"OSXCROSS_NO_EXTENSION_WARNINGS=1"};

  // -arch beats the triple, in both orders.
  const Run after = inst.run(Gcc, {"--target=arm64-apple-macos13", "-arch",
                                   "x86_64", "-c", "a.c"}, quiet);
  checkSucceeded(after);
  CHECK_EQ(after.compiler, x86);
  const Run before = inst.run("oa64-gcc", {"-arch", "x86_64",
                                           "--target=arm64-apple-macos13",
                                           "-c", "a.c"}, quiet);
  checkSucceeded(before);
  CHECK_EQ(before.compiler, x86);
  CHECK_EQ(deploymentTarget(before), OSVersion(13, 0));

  // The version wins over -mmacosx-version-min as with Clang.
  const Run option = inst.run(Gcc, {"-mmacosx-version-min=12.0",
                                    "--target=x86_64-apple-macos13", "-c",
                                    "a.c"}, quiet);
  checkSucceeded(option);
  CHECK_EQ(deploymentTarget(option), OSVersion(13, 0));
  CHECK_CONTAINS(option.diagnostics, Overriding);

  // -m32 with the arm64 triple is an error.
  checkFailed(inst.run(Gcc, {"--target=arm64-apple-macos13", "-m32", "-c",
                             "a.c"}, quiet),
              "'-m32' is not supported for 'arm64'");

  // i386 from a triple uses the x86_64 GCC with -m32.
  Installation old(Flavor::STABLE_SDK_10_13);
  old.linkSDK("MacOSX10.13.sdk");
  old.installFakeGCC();
  const Run i386 = old.run("o64-gcc", {"--target=x86_64-apple-macos10.13",
                                       "-m32", "-isysroot",
                                       old.sdkPath("MacOSX10.13.sdk"), "-c",
                                       "a.c"}, quiet);
  checkSucceeded(i386);
  CHECK_EQ(i386.count("-m32"), 1);
  CHECK_EQ(i386.argv0, "i386-apple-darwin17-gcc");
}

TEST("GCC with a triple that is not for macOS") {
  Installation inst;
  inst.installFakeGCC();
  checkFailed(inst.run("oa64-gcc", {"-target", "arm64-apple-ios13", "-c",
                                    "a.c"}),
              "'-target arm64-apple-ios13': unknown OS 'ios13'");
}

//
// -mtargetos=
//

TEST("-mtargetos= gives the deployment target") {
  Installation inst;
  const struct {
    const char *value;
    OSVersion version;
  } cases[] = {
    {"macos13", OSVersion(13, 0)},
    {"macosx13", OSVersion(13, 0)},
    {"macosx13.2", OSVersion(13, 2)},
    {"macos14.1.2", OSVersion(14, 1, 2)},
    {"macos10.15", OSVersion(10, 15)},
  };

  for (const auto &c : cases) {
    const std::string option = std::string("-mtargetos=") + c.value;
    const Run run = inst.run(Clang, {option, "-c", "a.c"});
    checkSucceeded(run);
    CHECK(deploymentTarget(run) == c.version);
    // Clang gets -mmacosx-version-min, not -mtargetos=, which it does not
    // allow together with it.
    CHECK(!run.hasPrefix("-mtargetos"));
    checkOwnTripleOnly(run, "x86_64-apple-darwin27.3");
    CHECK_EQ(run.diagnostics, "");
  }
}

TEST("-mtargetos= for another OS or without a version") {
  Installation inst;

  for (const char *value :
       {"macos", "macosx", "ios16", "darwin22", "macosfoo", "macos13x",
        "MACOS13", "tvos17"}) {
    const std::string option = std::string("-mtargetos=") + value;
    const Run run = inst.run(Clang, {option, "-c", "a.c"});
    checkFailed(run, "'" + option + "': expected 'macos<version>' or "
                                    "'macosx<version>'");
    CHECK_EQ(run.diagnosticLines(), 1);
  }

  checkFailed(inst.run(Clang, {"-mtargetos=", "-c", "a.c"}),
              "missing argument for '-mtargetos'");
}

TEST("-mtargetos= with -mmacosx-version-min is an error") {
  Installation inst;
  // The message names -mmacos-version-min, the current spelling, for both.
  const struct {
    const char *option;
    const char *message;
  } cases[] = {
    {"-mmacosx-version-min=12.0",
     "cannot specify '-mmacos-version-min=12.0' along with "
     "'-mtargetos=macos13'"},
    {"-mmacos-version-min=12",
     "cannot specify '-mmacos-version-min=12.0' along with "
     "'-mtargetos=macos13'"},
    // Also with the same version.
    {"-mmacosx-version-min=13.0",
     "cannot specify '-mmacos-version-min=13.0' along with "
     "'-mtargetos=macos13'"},
  };

  for (const auto &c : cases) {
    // In both orders.
    for (const StringVector &args :
         {StringVector{c.option, "-mtargetos=macos13", "-c", "a.c"},
          StringVector{"-mtargetos=macos13", c.option, "-c", "a.c"}}) {
      const Run run = inst.run(Clang, args);
      checkFailed(run, c.message);
      CHECK_EQ(run.diagnosticLines(), 1);
    }
  }
}

TEST("-mtargetos= with a macos or macosx triple") {
  Installation inst;

  for (const char *triple :
       {"x86_64-apple-macos13", "x86_64-apple-macos", "x86_64-apple-macosx",
        "arm64-apple-macosx14.2"}) {
    for (const char *spelling : Spellings) {
      StringVector args = tripleArgs(spelling, triple, {});
      args.insert(args.end(), {"-mtargetos=macos14", "-c", "a.c"});
      const Run run = inst.run(Clang, args);
      checkFailed(run, "cannot specify '-mtargetos=macos14' along with "
                       "'-target'");
      CHECK_EQ(run.diagnosticLines(), 1);
    }
  }

  // Also with the option first.
  checkFailed(inst.run(Clang, {"-mtargetos=macos14", "--target="
                               "x86_64-apple-macos13", "-c", "a.c"}),
              "cannot specify '-mtargetos=macos14' along with '-target'");
}

TEST("-mtargetos= wins over a darwin triple and the variable") {
  Installation inst;

  for (const char *triple : {"arm64-apple-darwin22", "arm64-apple-darwin"}) {
    const Run run = inst.run(Clang, {"-target", triple, "-mtargetos=macos14",
                                     "-c", "a.c"});
    checkSucceeded(run);
    CHECK_EQ(deploymentTarget(run), OSVersion(14, 0));
    // The architecture of the triple still counts.
    CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"arm64"}));
    CHECK_EQ(run.diagnostics, "");
  }

  const Run env = inst.run(Clang, {"-mtargetos=macos14", "-c", "a.c"},
                           {"MACOSX_DEPLOYMENT_TARGET=11.0"});
  checkSucceeded(env);
  CHECK_EQ(deploymentTarget(env), OSVersion(14, 0));
  CHECK_EQ(env.diagnostics, "");
}

TEST("-mtargetos= with -arch, -m32 and several of them") {
  Installation inst;

  const Run two = inst.run(Clang, {"-arch", "x86_64", "-arch", "arm64",
                                   "-mtargetos=macos13", "-c", "a.c"});
  checkSucceeded(two);
  CHECK_EQ(two.allArgsAfter("-arch"), (StringVector{"x86_64", "arm64"}));
  CHECK_EQ(deploymentTarget(two), OSVersion(13, 0));

  const Run arm = inst.run("oa64-clang", {"-mtargetos=macos13", "-c", "a.c"});
  checkSucceeded(arm);
  CHECK_EQ(arm.allArgsAfter("-arch"), (StringVector{"arm64"}));

  // The last one counts.
  const Run last = inst.run(Clang, {"-mtargetos=macos13", "-mtargetos=macos14",
                                    "-c", "a.c"});
  checkSucceeded(last);
  CHECK_EQ(deploymentTarget(last), OSVersion(14, 0));

  Installation old(Flavor::STABLE_SDK_10_13);
  old.linkSDK("MacOSX10.13.sdk");
  const Run i386 = old.run("o64-clang", {"-m32", "-mtargetos=macos10.13",
                                         "-isysroot",
                                         old.sdkPath("MacOSX10.13.sdk"), "-c",
                                         "a.c"});
  checkSucceeded(i386);
  CHECK_EQ(i386.allArgsAfter("-arch"), (StringVector{"i386"}));
  CHECK_EQ(deploymentTarget(i386), OSVersion(10, 13));
}

TEST("the version of -mtargetos= is checked against the SDK") {
  Installation inst;
  checkFailed(inst.run(Clang, {"-mtargetos=macos30", "-c", "a.c"}),
              "deployment target 30.0 is above the SDK maximum 27.3.99");
  checkFailed(inst.run("o64-clang++-libc++",
                       {"-mtargetos=macos10.6", "-c", "a.cpp"}),
              "libc++ requires '-mmacosx-version-min=10.7' (or later)");
}

TEST("GCC takes -mtargetos= as an extension") {
  Installation inst;
  inst.installFakeGCC();
  const Run run = inst.run(Gcc, {"-mtargetos=macos13", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(deploymentTarget(run), OSVersion(13, 0));
  CHECK(!run.hasPrefix("-mtargetos"));
  CHECK_CONTAINS(run.diagnostics, "'-mtargetos=' is an osxcross extension");

  const Run quiet = inst.run(Gcc, {"-mtargetos=macos13", "-c", "a.c"},
                             {"OSXCROSS_NO_EXTENSION_WARNINGS=1"});
  checkSucceeded(quiet);
  CHECK_EQ(quiet.diagnostics, "");
}

//
// Mac Catalyst
//

TEST("-darwin-target-variant is left out with a warning") {
  Installation inst;
  inst.installFakeGCC();

  for (const char *option :
       {"-darwin-target-variant", "-darwin-target-variant-triple"}) {
    for (const char *tool : {Clang, Gcc}) {
      const Run run = inst.run(tool, {option, "x86_64-apple-ios14-macabi",
                                      "-c", "a.c"});
      checkSucceeded(run);
      CHECK(!run.has(option));
      CHECK(!run.has("x86_64-apple-ios14-macabi"));
      CHECK_CONTAINS(run.diagnostics,
                     "ignoring '" + std::string(option) +
                         " x86_64-apple-ios14-macabi': Mac Catalyst is not "
                         "supported");
      CHECK_EQ(run.diagnosticLines(), 1);
      // The rest stays as without it.
      CHECK_EQ(deploymentTarget(run), OSVersion(12, 0));
    }
  }

  // Without a value, it is an error.
  checkFailed(inst.run(Clang, {"-c", "a.c", "-darwin-target-variant"}),
              "missing argument for '-darwin-target-variant'");
}

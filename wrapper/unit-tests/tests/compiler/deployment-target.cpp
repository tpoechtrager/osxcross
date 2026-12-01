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


// The deployment target: the default, the options and variables that set
// it, and the limits of the SDK.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/compiler/compiler.h"
#include "tools/toolchain.h"

using namespace driver;
using tools::toolchain::OSVersion;

//
// The deployment target
//

TEST("the default deployment target") {
  Installation inst;
  const Run run = inst.run(Clang, {"-c", "a.c"});
  CHECK_EQ(deploymentTarget(run), OSVersion(12, 0));
  CHECK_EQ(run.count("-mmacosx-version-min=12.0.0"), 1);
}

TEST("the default is at least what the architecture needs") {
  // The default deployment target of build.sh for SDK 10.13 is 10.6, and
  // the architectures of that SDK run on it.
  Installation old(Flavor::STABLE_SDK_10_13);
  const Run x86 = old.run(old.toolName("x86_64", "clang"), {"-c", "a.c"});
  CHECK_EQ(deploymentTarget(x86), OSVersion(10, 6));
  const Run i386 = old.run("o32-clang", {"-c", "a.c"});
  CHECK_EQ(deploymentTarget(i386), OSVersion(10, 6));

  // x86_64h runs on 10.8 and later.
  const Run x86h = old.run("o64h-clang", {"-c", "a.c"});
  CHECK_EQ(deploymentTarget(x86h), OSVersion(10, 8));

  // SDK 14.5 has the default 10.13, and arm64 runs on 11.0 and later.
  Installation sdk14(Flavor::STABLE_SDK_14_5);
  const Run x86New =
      sdk14.run(sdk14.toolName("x86_64", "clang"), {"-c", "a.c"});
  CHECK_EQ(deploymentTarget(x86New), OSVersion(10, 13));
  const Run arm = sdk14.run(sdk14.toolName("arm64", "clang"), {"-c", "a.c"});
  CHECK_EQ(deploymentTarget(arm), OSVersion(11, 0));
}

TEST("-mmacosx-version-min= sets the deployment target") {
  Installation inst;
  const Run run = inst.run(Clang, {"-mmacosx-version-min=10.15", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(deploymentTarget(run), OSVersion(10, 15));
  // The option of the user is replaced, not passed on twice.
  size_t options = 0;

  for (const std::string &arg : run.args) {
    if (!arg.compare(0, 21, "-mmacosx-version-min="))
      ++options;
  }

  CHECK_EQ(options, 1);
}

TEST("-mmacos-version-min= is the same option") {
  Installation inst;
  const Run run = inst.run(Clang, {"-mmacos-version-min=10.15", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(deploymentTarget(run), OSVersion(10, 15));
  CHECK(!run.hasPrefix("-mmacos-version-min"));
}

TEST("a version with a patch level") {
  Installation inst;
  const Run run =
      inst.run(Clang, {"-mmacosx-version-min=10.13.6", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(deploymentTarget(run), OSVersion(10, 13, 6));
  CHECK_EQ(run.diagnostics, "");
}

TEST("the last -mmacosx-version-min= counts") {
  Installation inst;
  const Run run = inst.run(Clang, {"-mmacosx-version-min=10.14",
                                   "-mmacosx-version-min=11.3", "-c", "a.c"});
  CHECK_EQ(deploymentTarget(run), OSVersion(11, 3));
}

TEST("MACOSX_DEPLOYMENT_TARGET sets the deployment target") {
  Installation inst;
  const Run run =
      inst.run(Clang, {"-c", "a.c"}, {"MACOSX_DEPLOYMENT_TARGET=10.14"});
  checkSucceeded(run);
  CHECK_EQ(deploymentTarget(run), OSVersion(10, 14));
}

TEST("the option beats MACOSX_DEPLOYMENT_TARGET") {
  Installation inst;
  const Run run = inst.run(Clang, {"-mmacosx-version-min=13.0", "-c", "a.c"},
                           {"MACOSX_DEPLOYMENT_TARGET=10.14"});
  CHECK_EQ(deploymentTarget(run), OSVersion(13, 0));
}

TEST("MACOSX_DEPLOYMENT_TARGET and the option with GCC") {
  Installation inst;
  inst.installFakeGCC();
  const Run env = inst.run(Gcc, {"-c", "a.c"},
                           {"MACOSX_DEPLOYMENT_TARGET=10.14"});
  checkSucceeded(env);
  CHECK_EQ(deploymentTarget(env), OSVersion(10, 14));

  const Run option = inst.run(Gcc, {"-mmacosx-version-min=13.0", "-c", "a.c"},
                              {"MACOSX_DEPLOYMENT_TARGET=10.14"});
  checkSucceeded(option);
  CHECK_EQ(deploymentTarget(option), OSVersion(13, 0));
}

TEST("a deployment target that is not written as a version") {
  Installation inst;
  const Run run = inst.run(Clang, {"-mmacosx-version-min=10.09", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(deploymentTarget(run), OSVersion(10, 9));
  CHECK_CONTAINS(run.diagnostics, "'-mmacosx-version-min=' (10.9.0 != 10.09)");
}

TEST("-mmacosx-version-min needs a value") {
  Installation inst;
  checkFailed(inst.run(Clang, {"-mmacosx-version-min", "-c", "a.c"}),
              "expected '-mmacosx-version-min=<val>' instead of "
              "'-mmacosx-version-min'");
  checkFailed(inst.run(Clang, {"-mmacosx-version-min=", "-c", "a.c"}),
              "missing argument for '-mmacosx-version-min'");
}

TEST("MACOSX_DEPLOYMENT_TARGET that is no version leaves the default") {
  Installation inst;

  for (const char *value : {"foo", ""}) {
    ut::Context context(std::string("MACOSX_DEPLOYMENT_TARGET=") + value);
    const Run run = inst.run(Clang, {"-c", "a.c"},
                             {std::string("MACOSX_DEPLOYMENT_TARGET=") +
                              value});
    checkSucceeded(run);
    CHECK_EQ(deploymentTarget(run), OSVersion(12, 0));
    CHECK_EQ(run.diagnostics, "");
  }
}

TEST("MACOSX_DEPLOYMENT_TARGET above the SDK is an error") {
  Installation inst;
  checkFailed(inst.run(Clang, {"-c", "a.c"},
                       {"MACOSX_DEPLOYMENT_TARGET=28.0"}),
              "deployment target 28.0 is above the SDK maximum 27.3.99");
}

TEST("a deployment target above the SDK is an error") {
  Installation inst;
  checkFailed(inst.run(Clang, {"-mmacosx-version-min=28.0", "-c", "a.c"}),
              "deployment target 28.0 is above the SDK maximum 27.3.99");
  // Any patch release of the SDK's version is fine.
  const Run run =
      inst.run(Clang, {"-mmacosx-version-min=27.3.50", "-c", "a.c"});
  checkSucceeded(run);
  checkFailed(inst.run(Clang, {"-mmacosx-version-min=27.4", "-c", "a.c"}),
              "is above the SDK maximum");
}

TEST("the SDK minimum is checked on request") {
  Installation inst;
  const Run quiet = inst.run(Clang, {"-mmacosx-version-min=10.9", "-c", "a.c"});
  checkSucceeded(quiet);

  const Run checked =
      inst.run(Clang, {"-mmacosx-version-min=10.9", "-c", "a.c"},
               {"OSXCROSS_CHECK_MIN_DEPLOYMENT_TARGET=1"});
  checkFailed(checked, "deployment target 10.9 is below the SDK minimum 12.0");

  const Run fine = inst.run(Clang, {"-mmacosx-version-min=12.0", "-c", "a.c"},
                            {"OSXCROSS_CHECK_MIN_DEPLOYMENT_TARGET=1"});
  checkSucceeded(fine);
}

TEST("the SDK minimum check warns about an SDK without one") {
  Installation inst;
  inst.linkSDK("MacOSX10.13.sdk");
  const Run run = inst.run(
      Clang, {"-isysroot", Installation::dataSDK("MacOSX10.13.sdk"),
              "-mmacosx-version-min=10.9", "-c", "a.c"},
      {"OSXCROSS_CHECK_MIN_DEPLOYMENT_TARGET=1"});
  checkSucceeded(run);
  CHECK_CONTAINS(run.diagnostics, "does not state a minimum deployment target");
}

TEST("a deployment target below 10.6 gets a warning") {
  Installation inst;
  const Run run = inst.run(Clang, {"-mmacosx-version-min=10.5", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_CONTAINS(run.diagnostics, "deployment targets below macOS 10.6 are "
                                  "unsupported; the resulting binaries may "
                                  "not work");
  CHECK_CONTAINS(run.diagnostics, "use the 'osxcross-1.1' branch");
  // Only the stable flavor warns that its linker may abort.
  CHECK_NOT_CONTAINS(run.diagnostics, "the linker may abort");

  Installation stable(Flavor::STABLE_SDK_27_3);
  const Run old = stable.run(Clang, {"-mmacosx-version-min=10.5", "-c", "a.c"});
  checkSucceeded(old);
  CHECK_CONTAINS(old.diagnostics, "the linker may abort with an assertion");
}

TEST("the warning for 10.5 can be turned off") {
  Installation inst;
  const Run run = inst.run(Clang, {"-mmacosx-version-min=10.5", "-c", "a.c"},
                           {"OSXCROSS_NO_10_5_DEPRECATION_WARNING=1"});
  checkSucceeded(run);
  CHECK_EQ(run.diagnostics, "");
}

TEST("10.6 gets no warning") {
  Installation inst;
  const Run run = inst.run(Clang, {"-mmacosx-version-min=10.6", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.diagnostics, "");
}

//
// Universal binaries
//

TEST("equal targets of a universal binary are given once") {
  Installation inst;
  const Run run = inst.run(Clang, {"-arch", "x86_64", "-arch", "arm64", "-c",
                                   "a.c"});
  checkSucceeded(run);
  CHECK(!run.hasPrefix("-Xarch_"));
  CHECK_EQ(deploymentTarget(run), OSVersion(12, 0));
  CHECK_EQ(countPrefix(run, "-mmacosx-version-min="), 1);
}

// Below 11.0, arm64 does not exist, but the wrapper does not raise a target
// that the user gave. It passes the one option on unchanged.
TEST("a universal binary keeps a user target below 11.0") {
  Installation inst(Flavor::STABLE_SDK_14_5);
  const Run run = inst.run(inst.toolName("x86_64", "clang"),
                           {"-arch", "x86_64", "-arch", "arm64",
                            "-mmacosx-version-min=10.13", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.diagnostics, "");
  CHECK_EQ(countPrefix(run, "-mmacosx-version-min="), 1);
  CHECK_EQ(deploymentTarget(run), OSVersion(10, 13));
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"x86_64", "arm64"}));
}

// Clang 13 takes one -mmacosx-version-min= for all architectures. Every Clang
// does today; the test is about the target, not about Clang 13.
TEST("a universal binary has one target") {
  // With SDK 14.5, x86_64 gets 10.13 and arm64 11.0: the one target is
  // the higher one.
  Installation inst(Flavor::STABLE_SDK_14_5);
  inst.useClang("13.0.1");
  const Run run = inst.run(inst.toolName("x86_64", "clang"),
                           {"-arch", "x86_64", "-arch", "arm64", "-c", "a.c"});
  checkSucceeded(run);
  CHECK(!run.hasPrefix("-Xarch_"));
  CHECK_EQ(deploymentTarget(run), OSVersion(11, 0));
  CHECK_EQ(countPrefix(run, "-mmacosx-version-min="), 1);
}

// The deployment target that applies to the architecture: the one that
// follows -Xarch_<arch>, or the general one if there is none.
static bool versionForArch(const Run &run, const std::string &arch,
                           OSVersion &version) {
  const int index = run.indexOf("-Xarch_" + arch);

  if (index < 0 || static_cast<size_t>(index) + 1 >= run.args.size())
    return false;

  const std::string &option = run.args[index + 1];

  if (option.compare(0, 21, "-mmacosx-version-min="))
    return false;

  version = tools::toolchain::parseOSVersion(option.c_str() + 21);
  return true;
}

TEST_XFAIL("one deployment target for all architectures",
           "a universal binary has a target for each architecture") {
  // SDK 14.5 has the default deployment target 10.13.
  Installation inst(Flavor::STABLE_SDK_14_5);
  const Run run = inst.run(inst.toolName("x86_64", "clang"),
                           {"-arch", "x86_64", "-arch", "arm64", "a.o", "-o",
                            "a.out"});
  checkSucceeded(run);
  OSVersion x86, arm;
  REQUIRE(versionForArch(run, "x86_64", x86));
  REQUIRE(versionForArch(run, "arm64", arm));
  CHECK_EQ(x86, OSVersion(10, 13));
  CHECK_EQ(arm, OSVersion(11, 0));
}

//
// The latest flavor
//

TEST("latest uses its default deployment target and the cctools "
     "linker") {
  Installation inst(Flavor::LATEST_SDK_27_3);
  inst.linkSDK("MacOSX14.5.sdk");

  // The default deployment target is the one of build.sh, not the version
  // of the SDK that is used.
  const auto run =
      inst.run(Clang, {"-isysroot", inst.sdkPath("MacOSX14.5.sdk"), "a.o"});
  checkSucceeded(run);
  CHECK_EQ(deploymentTarget(run), OSVersion(12, 0));
  CHECK_EQ(run.valueOfPrefix("-mlinker-version="), "957.1");
  CHECK(!run.has("-fuse-ld=lld"));

  const Run conf = inst.run("osxcross-conf", {},
                             {"SDKROOT=" + inst.sdkPath("MacOSX14.5.sdk")});
  CHECK_EQ(conf.proc.exitCode, 0);
  CHECK_CONTAINS(conf.proc.out, "export OSXCROSS_BUILD_FLAVOR=\"latest\"");
  CHECK_CONTAINS(conf.proc.out,
                 "export OSXCROSS_DEFAULT_DEPLOYMENT_TARGET=\"12.0\"");
}

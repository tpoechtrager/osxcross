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
#include "tests/driver/compiler.h"
#include "tools/toolchain.h"

using namespace harness;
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

TEST("a universal binary has a target for each architecture") {
  // SDK 14.5 has the default deployment target 10.13.
  Installation inst(Flavor::STABLE_SDK_14_5);
  const Run run = inst.run(inst.toolName("x86_64", "clang"),
                           {"-arch", "x86_64", "-arch", "arm64", "a.o", "-o",
                            "a.out"});
  checkSucceeded(run);
  CHECK_EQ(versionMinFor(run, "x86_64"), "10.13.0");
  CHECK_EQ(versionMinFor(run, "arm64"), "11.0.0");
  CHECK_EQ(countPrefix(run, "-mmacosx-version-min="), 2);
  CHECK_EQ(run.count("-Xarch_x86_64"), 1);
  CHECK_EQ(run.count("-Xarch_arm64"), 1);
  // The -Xarch_ options follow the order of the architectures and come
  // before -arch.
  CHECK(run.orderOf("-Xarch_x86_64", "-Xarch_arm64"));
  CHECK(run.orderOf("-Xarch_arm64", "-arch"));
  CHECK_EQ(run.diagnostics, "");
}

// Below 11.0, arm64 does not exist. Clang itself links it for 11.0, but the
// SDK headers would see the lower target.
TEST("a universal binary raises a user target below 11.0 for arm64") {
  Installation inst(Flavor::STABLE_SDK_14_5);
  const Run run = inst.run(inst.toolName("x86_64", "clang"),
                           {"-arch", "x86_64", "-arch", "arm64",
                            "-mmacosx-version-min=10.13", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.diagnostics, "");
  CHECK_EQ(versionMinFor(run, "x86_64"), "10.13.0");
  CHECK_EQ(versionMinFor(run, "arm64"), "11.0.0");
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"x86_64", "arm64"}));

  // Also for a single architecture.
  const Run arm = inst.run(inst.toolName("arm64", "clang"),
                           {"-mmacosx-version-min=10.13", "-c", "a.c"});
  checkSucceeded(arm);
  CHECK(!arm.hasPrefix("-Xarch_"));
  CHECK_EQ(deploymentTarget(arm), OSVersion(11, 0));
}

TEST("every Clang gets a target for each architecture") {
  Installation inst(Flavor::STABLE_SDK_14_5);

  for (const char *clang : {"3.4.0", "10.0.1", "13.0.1", "23.1.5"}) {
    ut::Context context(std::string("Clang ") + clang);
    inst.useClang(clang);
    const Run run = inst.run(inst.toolName("x86_64", "clang"),
                             {"-arch", "x86_64", "-arch", "arm64", "-c",
                              "a.c"});
    checkSucceeded(run);
    CHECK_EQ(versionMinFor(run, "x86_64"), "10.13.0");
    CHECK(run.has("-Xarch_arm64"));
  }
}

// Clang 10 cannot parse 11.0 and later. The wrapper passes 10.16 instead,
// the version that macOS 11 also reports for compatibility.
TEST("Clang 10 gets 10.16 for each architecture from 11.0 on") {
  Installation inst(Flavor::STABLE_SDK_14_5);
  inst.useClang("10.0.1");

  const Run run = inst.run(inst.toolName("x86_64", "clang"),
                           {"-arch", "x86_64", "-arch", "arm64", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(versionMinFor(run, "x86_64"), "10.13.0");
  CHECK_EQ(versionMinFor(run, "arm64"), "10.16");
  CHECK_EQ(run.diagnostics,
           "osxcross: warning: your clang installation is outdated and "
           "can't parse '-mmacosx-version-min=11.0'. setting it to 10.16.\n");

  // Both from 11.0 on: one option, and the warning once.
  const Run both = inst.run(inst.toolName("x86_64", "clang"),
                            {"-arch", "x86_64", "-arch", "arm64",
                             "-mmacosx-version-min=12.0", "-c", "a.c"});
  checkSucceeded(both);
  CHECK(!both.hasPrefix("-Xarch_"));
  CHECK_EQ(both.valueOfPrefix("-mmacosx-version-min="), "10.16");
  CHECK_EQ(linesWith(both, "outdated"), 1);
}

// Depending on its version, Clang applies -Xarch_x86_64 to x86_64h as well,
// and -Xarch_arm64 to arm64e. The higher target is used for both.
TEST("x86_64 with x86_64h and arm64 with arm64e get the same target") {
  Installation inst(Flavor::STABLE_SDK_14_5);

  const Run x86 = inst.run(inst.toolName("x86_64", "clang"),
                           {"-arch", "x86_64", "-arch", "x86_64h",
                            "-mmacosx-version-min=10.6", "-c", "a.c"});
  checkSucceeded(x86);
  CHECK(!x86.hasPrefix("-Xarch_"));
  CHECK_EQ(deploymentTarget(x86), OSVersion(10, 8));
  CHECK_EQ(x86.diagnostics, "");

  const Run arm = inst.run(inst.toolName("x86_64", "clang"),
                           {"-arch", "x86_64", "-arch", "arm64", "-arch",
                            "arm64e", "-c", "a.c"});
  checkSucceeded(arm);
  CHECK_EQ(versionMinFor(arm, "x86_64"), "10.13.0");
  CHECK_EQ(versionMinFor(arm, "arm64"), "11.0.0");
  CHECK_EQ(versionMinFor(arm, "arm64e"), "11.0.0");

  const Run all = inst.run(inst.toolName("x86_64", "clang"),
                           {"-arch", "x86_64h", "-arch", "x86_64", "-arch",
                            "arm64", "-c", "a.c"});
  checkSucceeded(all);
  CHECK_EQ(versionMinFor(all, "x86_64h"), "10.13.0");
  CHECK_EQ(versionMinFor(all, "x86_64"), "10.13.0");
  CHECK_EQ(versionMinFor(all, "arm64"), "11.0.0");

  // With SDK 10.13, the default is 10.6, and x86_64h needs 10.8.
  Installation old(Flavor::STABLE_SDK_10_13);
  const Run x86Old = old.run("o64-clang", {"-arch", "x86_64", "-arch",
                                           "x86_64h", "-c", "a.c"});
  checkSucceeded(x86Old);
  CHECK(!x86Old.hasPrefix("-Xarch_"));
  CHECK_EQ(deploymentTarget(x86Old), OSVersion(10, 8));
}

TEST("the SDK 14 macro for each architecture") {
  Installation inst(Flavor::STABLE_SDK_14_5);
  inst.useClang("16.0.6");
  const std::string macro = "-D__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__=";

  const Run run = inst.run(inst.toolName("x86_64", "clang"),
                           {"-arch", "x86_64", "-arch", "arm64", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(countPrefix(run, macro), 2);
  CHECK_EQ(run.allArgsAfter("-Xarch_x86_64"),
           (StringVector{"-mmacosx-version-min=10.13.0", macro + "101300"}));
  CHECK_EQ(run.allArgsAfter("-Xarch_arm64"),
           (StringVector{"-mmacosx-version-min=11.0.0", macro + "110000"}));

  const Run same = inst.run(inst.toolName("x86_64", "clang"),
                            {"-arch", "x86_64", "-arch", "arm64",
                             "-mmacosx-version-min=12.0", "-c", "a.c"});
  checkSucceeded(same);
  CHECK(!same.hasPrefix("-Xarch_"));
  CHECK_EQ(same.count(macro + "120000"), 1);
}

// The SDK must have every target, and the C++ library must work with all of
// them.
TEST("the checks use the highest or the lowest target") {
  Installation inst(Flavor::STABLE_SDK_14_5);
  const std::string x86 = inst.toolName("x86_64", "clang");
  const std::string x86XX = inst.toolName("x86_64", "clang++");

  // The lowest: the SDK minimum. SDK 14.5 has none, so an SDK with the
  // minimum 10.14 is made.
  const std::string sdk = ut::tmpDir() + "/MacOSX14.5.sdk";
  REQUIRE(ut::writeFile(sdk + "/SDKSettings.json",
                        "{\"Version\": \"14.5\", \"SupportedTargets\": "
                        "{\"macosx\": {\"MinimumDeploymentTarget\": "
                        "\"10.14\"}}}"));
  REQUIRE(ut::makeDirs(sdk + "/usr/include/c++/v1"));
  checkFailed(inst.run(x86, {"-isysroot", sdk, "-arch", "x86_64", "-arch",
                             "arm64", "-mmacosx-version-min=10.13", "-c",
                             "a.c"},
                       {"OSXCROSS_CHECK_MIN_DEPLOYMENT_TARGET=1"}),
              "deployment target 10.13 is below the SDK minimum 10.14");

  // The lowest: libc++ needs 10.7, and the warning below 10.6.
  checkFailed(inst.run(x86XX, {"-stdlib=libc++", "-arch", "x86_64", "-arch",
                               "arm64", "-mmacosx-version-min=10.6", "-c",
                               "a.cpp"}),
              "libc++ requires '-mmacosx-version-min=10.7' (or later)");
  const Run old = inst.run(x86, {"-arch", "x86_64", "-arch", "arm64",
                                 "-mmacosx-version-min=10.5", "-c", "a.c"});
  checkSucceeded(old);
  CHECK_CONTAINS(old.diagnostics, "deployment targets below macOS 10.6");
  CHECK_EQ(versionMinFor(old, "arm64"), "11.0.0");

  // The highest: the SDK maximum.
  const Run highest = inst.run(x86, {"-arch", "x86_64", "-arch", "arm64",
                                     "-mmacosx-version-min=14.5", "-c",
                                     "a.c"});
  checkSucceeded(highest);
  checkFailed(inst.run(x86, {"-arch", "x86_64", "-arch", "arm64",
                             "-Xarch_arm64", "-mmacosx-version-min=14.6",
                             "-c", "a.c"}),
              "deployment target 14.6 is above the SDK maximum 14.5.99");
}

// Before SDK 10.14, libc++ is the default from 10.9 on. The lowest target
// decides.
TEST("the C++ library is chosen by the lowest target") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  const Run run = inst.run("o64-clang++", {"-arch", "i386", "-arch", "x86_64",
                                           "-mmacosx-version-min=10.9",
                                           "-Xarch_i386",
                                           "-mmacosx-version-min=10.8", "-c",
                                           "a.cpp"});
  checkSucceeded(run);
  CHECK_EQ(versionMinFor(run, "i386"), "10.8.0");
  CHECK_EQ(versionMinFor(run, "x86_64"), "10.9.0");
  CHECK(run.has("-stdlib=libstdc++"));

  const Run both = inst.run("o64-clang++", {"-arch", "i386", "-arch",
                                            "x86_64",
                                            "-mmacosx-version-min=10.9", "-c",
                                            "a.cpp"});
  checkSucceeded(both);
  CHECK(both.has("-stdlib=libc++"));
}

// GCC builds one architecture, and the wrapper passes one target. It is
// raised to what the architecture needs only for the default.
TEST("GCC keeps an explicit target below 11.0 for arm64") {
  Installation inst;
  inst.installFakeGCC();

  const Run run = inst.run("arm64-apple-darwin27.3-gcc",
                           {"-mmacosx-version-min=10.13", "-c", "a.c"});
  checkSucceeded(run);
  CHECK(!run.hasPrefix("-Xarch_"));
  CHECK_EQ(deploymentTarget(run), OSVersion(10, 13));
  CHECK_EQ(countPrefix(run, "-mmacosx-version-min="), 1);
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

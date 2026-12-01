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


// Which SDK the compiler wrapper uses: options, variables and the
// Darwin version of the tool name.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/compiler/compiler.h"

using namespace driver;

//
// Which SDK
//

TEST("the SDK of the installation is the default") {
  Installation inst;
  const Run run = inst.run(Clang, {"-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.argAfter("-isysroot"), inst.sdkPath());
  CHECK_EQ(run.count("-isysroot"), 1);
}

TEST("-isysroot selects the SDK") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX14.5.sdk");
  const Run run = inst.run(Clang, {"-isysroot", sdk, "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-isysroot"), (StringVector{sdk}));
  CHECK_EQ(run.count("-isysroot"), 1);
}

TEST("-isysroot can be joined to its value") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX14.5.sdk");
  const Run run = inst.run(Clang, {"-isysroot" + sdk, "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.allArgsAfter("-isysroot"), (StringVector{sdk}));
}

TEST("--sysroot selects the SDK") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX14.5.sdk");

  for (const StringVector &args :
       {StringVector{"--sysroot=" + sdk, "-c", "a.c"},
        StringVector{"--sysroot", sdk, "-c", "a.c"}}) {
    const Run run = inst.run(Clang, args);
    checkSucceeded(run);
    CHECK_EQ(run.allArgsAfter("-isysroot"), (StringVector{sdk}));
    CHECK(!run.has("--sysroot"));
  }
}

TEST("-isysroot beats --sysroot, SDKROOT and OSXCROSS_SDKROOT") {
  Installation inst;
  const std::string a = Installation::dataSDK("MacOSX14.5.sdk");
  const std::string b = Installation::dataSDK("MacOSX11.0.sdk");
  const std::string c = Installation::dataSDK("MacOSX10.14.sdk");
  const std::string d = Installation::dataSDK("MacOSX27.3.sdk");
  // A deployment target that all of these SDKs accept.
  const std::string min = "-mmacosx-version-min=10.14";
  const Run run = inst.run(
      Clang, {"--sysroot=" + b, "-isysroot", a, min, "-c", "a.c"},
      {"SDKROOT=" + c, "OSXCROSS_SDKROOT=" + d});
  CHECK_EQ(run.argAfter("-isysroot"), a);

  const Run second = inst.run(Clang, {"--sysroot=" + b, min, "-c", "a.c"},
                              {"SDKROOT=" + c, "OSXCROSS_SDKROOT=" + d});
  CHECK_EQ(second.argAfter("-isysroot"), b);

  const Run third = inst.run(Clang, {min, "-c", "a.c"},
                             {"SDKROOT=" + c, "OSXCROSS_SDKROOT=" + d});
  CHECK_EQ(third.argAfter("-isysroot"), c);

  const Run fourth =
      inst.run(Clang, {min, "-c", "a.c"}, {"OSXCROSS_SDKROOT=" + d});
  CHECK_EQ(fourth.argAfter("-isysroot"), d);
}

TEST("SDKROOT is used if it is an absolute directory") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX14.5.sdk");
  const Run run = inst.run(Clang, {"-c", "a.c"}, {"SDKROOT=" + sdk});
  checkSucceeded(run);
  CHECK_EQ(run.argAfter("-isysroot"), sdk);
}

TEST("SDKROOT is ignored if Apple's Clang would ignore it") {
  Installation inst;
  const char *const ignored[] = {
    "", "/", "relative/MacOSX14.5.sdk", "/nonexistent/MacOSX14.5.sdk",
    "macosx", "MacOSX14.5.sdk"
  };

  for (const char *value : ignored) {
    ut::Context context(std::string("SDKROOT=") + value);
    const Run run =
        inst.run(Clang, {"-c", "a.c"}, {std::string("SDKROOT=") + value});
    checkSucceeded(run);
    CHECK_EQ(run.argAfter("-isysroot"), inst.sdkPath());
  }
}

TEST("OSXCROSS_SDKROOT selects the SDK") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX14.5.sdk");
  const Run run = inst.run(Clang, {"-c", "a.c"}, {"OSXCROSS_SDKROOT=" + sdk});
  checkSucceeded(run);
  CHECK_EQ(run.argAfter("-isysroot"), sdk);
  // An empty value does not select an SDK.
  const Run empty = inst.run(Clang, {"-c", "a.c"}, {"OSXCROSS_SDKROOT="});
  CHECK_EQ(empty.argAfter("-isysroot"), inst.sdkPath());
}

TEST("a missing default SDK is an error") {
  Installation inst;
  inst.removeSDK("MacOSX27.3.sdk");
  const Run run = inst.run(Clang, {"-c", "a.c"});
  checkFailed(run, "cannot find macOS SDK (expected in: " + inst.sdkPath() +
                       ")");
  CHECK_NOT_CONTAINS(run.diagnostics, ", from");
}

TEST("a missing SDK from an option names the option") {
  Installation inst;
  const Run isysroot = inst.run(Clang, {"-isysroot", "/nonexistent/sdk", "-c",
                                        "a.c"});
  checkFailed(isysroot, "cannot find macOS SDK (expected in: /nonexistent/sdk, "
                        "from -isysroot)");

  const Run sysroot = inst.run(Clang, {"--sysroot=/nonexistent/sdk", "-c",
                                       "a.c"});
  checkFailed(sysroot, "(expected in: /nonexistent/sdk, from --sysroot)");

  const Run env = inst.run(Clang, {"-c", "a.c"},
                           {"OSXCROSS_SDKROOT=/nonexistent/sdk"});
  checkFailed(env, "(expected in: /nonexistent/sdk, from OSXCROSS_SDKROOT)");
}

TEST("an SDK without a version is an error") {
  Installation inst;
  const Run run = inst.run(
      Clang, {"-isysroot", Installation::dataSDK("broken/no-version-anywhere/"
                                                 "Something.sdk"),
              "-c", "a.c"});
  checkFailed(run, "cannot determine the version of the macOS SDK");
}

TEST("the architecture needs a new enough SDK") {
  Installation inst;
  const Run arm = inst.run(ArmClang, {"-isysroot",
                                      Installation::dataSDK("MacOSX10.14.sdk"),
                                      "-c", "a.c"});
  checkFailed(arm, "Architecture 'arm64' requires macOS 11.0 SDK (or later)");
  const Run arme = inst.run("arm64e-apple-darwin27.3-clang",
                            {"-isysroot",
                             Installation::dataSDK("MacOSX10.14.sdk"), "-c",
                             "a.c"});
  checkFailed(arme, "Architecture 'arm64e' requires macOS 11.0 SDK");
}

TEST("an SDK of 10.14 works for x86_64") {
  Installation inst;
  const Run run = inst.run(Clang, {"-isysroot",
                                   Installation::dataSDK("MacOSX10.14.sdk"),
                                   "-mmacosx-version-min=10.9", "-c", "a.c"});
  checkSucceeded(run);
}

//
// Which macOS the target name means
//

namespace {

// Creates the SDK sdkName and runs x86_64-apple-<darwin>-clang, which looks for
// the SDK by the Darwin version of its name.
Run runForDarwin(Installation &inst, const char *darwin,
                 const std::string &sdkName) {
  inst.makeSDK(sdkName);
  // The deployment target is the version of the SDK, which no SDK refuses.
  std::string version = sdkName.substr(6, sdkName.size() - 6 - 4);

  if (version[version.size() - 1] == 'u')
    version.erase(version.size() - 1);

  return inst.run(std::string("x86_64-apple-") + darwin + "-clang",
                  {"-mmacosx-version-min=" + version, "-c", "a.c"});
}

} // unnamed namespace

TEST("the Darwin version of the tool name gives the SDK") {
  struct {
    const char *darwin;
    const char *sdk;
  } const names[] = {
    {"darwin24.4", "MacOSX15.4.sdk"},
    {"darwin24.0", "MacOSX15.0.sdk"},
    {"darwin23.0", "MacOSX14.0.sdk"},
    {"darwin23.5", "MacOSX14.5.sdk"},
    {"darwin22.2", "MacOSX13.1.sdk"},
    {"darwin22.1", "MacOSX13.0.sdk"},
    {"darwin22.0", "MacOSX13.0.sdk"},
    {"darwin22", "MacOSX13.0.sdk"},
    {"darwin21.1", "MacOSX12.0.sdk"},
    {"darwin21.0", "MacOSX12.0.sdk"},
    {"darwin21", "MacOSX12.0.sdk"},
    {"darwin20.1", "MacOSX11.0.sdk"},
    {"darwin20.0", "MacOSX11.0.sdk"},
    {"darwin20", "MacOSX11.0.sdk"},
    {"darwin20.2", "MacOSX11.1.sdk"},
    {"darwin19", "MacOSX10.15.sdk"},
    {"darwin19.6", "MacOSX10.15.sdk"},
    {"darwin14", "MacOSX10.10.sdk"},
    {"darwin10", "MacOSX10.6.sdk"},
    {"darwin25", "MacOSX26.0.sdk"},
    {"darwin25.1", "MacOSX26.1.sdk"},
    {"darwin27.3", "MacOSX27.3.sdk"},
    {"darwin28.0", "MacOSX28.0.sdk"},
  };

  for (const auto &entry : names) {
    ut::Context context(std::string("darwin=") + entry.darwin);
    Installation inst;
    const Run run = runForDarwin(inst, entry.darwin, entry.sdk);
    CHECK_EQ(run.argAfter("-isysroot"), inst.sdkPath(entry.sdk));
  }
}

TEST("a major version without a minor falls back to MacOSX<n>.sdk") {
  Installation inst;
  inst.makeSDK("MacOSX26.sdk");
  const Run run = inst.run("x86_64-apple-darwin25-clang",
                           {"-mmacosx-version-min=26.0", "-c", "a.c"});
  CHECK_EQ(run.argAfter("-isysroot"), inst.sdkPath("MacOSX26.sdk"));
}

TEST("macOS 10.4 and older look for the universal SDK") {
  Installation inst;
  inst.makeSDK("MacOSX10.4u.sdk");
  const Run run = inst.run("x86_64-apple-darwin8-clang",
                           {"-mmacosx-version-min=10.4", "-c", "a.c"});
  CHECK_EQ(run.argAfter("-isysroot"), inst.sdkPath("MacOSX10.4u.sdk"));
}

TEST("OSXCROSS_SDK_SEARCH_DIR is an error") {
  Installation inst;
  const Run run =
      inst.run(Clang, {"-c", "a.c"}, {"OSXCROSS_SDK_SEARCH_DIR=/some/dir"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK_CONTAINS(run.proc.err, "OSXCROSS_SDK_SEARCH_DIR is no longer "
                               "supported; set OSXCROSS_SDKROOT");
  CHECK(!run.hasCommand);
}

TEST("an empty OSXCROSS_SDK_SEARCH_DIR is not an error") {
  Installation inst;
  const Run run = inst.run(Clang, {"-c", "a.c"}, {"OSXCROSS_SDK_SEARCH_DIR="});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK(run.hasCommand);
}

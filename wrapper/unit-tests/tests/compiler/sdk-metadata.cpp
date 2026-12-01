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

// What the wrapper reads from the SDKs: SDKSettings.json, SDKSettings.plist
// (XML and binary) and the name of the directory, in this order. The data are
// the SDKs of data/sdk, made by scripts/gen-fixtures.py. The tests see the
// values through "xcodebuild -version -sdk <dir>" and through the limits of the
// deployment target in the compiler wrapper.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/compiler/compiler.h"

using namespace driver;

namespace {

// The first line of "xcodebuild -version -sdk <dir>" of an SDK of data/sdk.
std::string heading(const Installation &inst, const std::string &sdk) {
  const Run run = inst.run("xcodebuild", {"-version", "-sdk", sdk});
  const StringVector lines = ut::splitLines(run.proc.out);
  return lines.empty() ? "" : lines[0];
}

std::string value(const Installation &inst, const std::string &sdk,
                  const std::string &key) {
  const Run run = inst.run("xcodebuild", {"-version", "-sdk", sdk, key});
  return run.proc.out;
}

std::string brokenSDK(const std::string &name) {
  return Installation::dataSDK("broken/" + name);
}

// True if the compiler wrapper accepts the deployment target with the SDK.
bool accepts(const Installation &inst, const std::string &sdk,
             const std::string &target) {
  const Run run = inst.run(Clang, {"-isysroot", sdk, "-mmacosx-version-min=" +
                                                         target,
                                   "-c", "a.c"});
  return run.proc.exitCode == 0;
}

} // unnamed namespace

//
// The names: always macOS <version>
//

TEST("an SDK of 10.6 with an XML plist") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX10.6.sdk");
  CHECK_EQ(heading(inst, sdk), "MacOSX10.6.sdk - macOS 10.6 (macosx10.6)");
  CHECK_EQ(value(inst, sdk, "SDKVersion"), "10.6\n");
  CHECK_EQ(value(inst, sdk, "ProductName"), "Mac OS X\n");
}

TEST("an SDK of 10.13 with an XML plist") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX10.13.sdk");
  // The plist says "OS X 10.13"; the wrapper's names are its own.
  CHECK_EQ(heading(inst, sdk), "MacOSX10.13.sdk - macOS 10.13 (macosx10.13)");
  CHECK_EQ(value(inst, sdk, "SDKVersion"), "10.13\n");
}

TEST("an SDK of 10.14 with a binary plist") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX10.14.sdk");
  CHECK_EQ(heading(inst, sdk), "MacOSX10.14.sdk - macOS 10.14 (macosx10.14)");
  CHECK_EQ(value(inst, sdk, "SDKVersion"), "10.14\n");
}

TEST("an SDK with JSON and a plist takes the JSON") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX11.0.sdk");
  CHECK_EQ(heading(inst, sdk), "MacOSX11.0.sdk - macOS 11.0 (macosx11.0)");
  CHECK_EQ(heading(inst, Installation::dataSDK("MacOSX14.5.sdk")),
           "MacOSX14.5.sdk - macOS 14.5 (macosx14.5)");
  CHECK_EQ(heading(inst, Installation::dataSDK("MacOSX27.3.sdk")),
           "MacOSX27.3.sdk - macOS 27.3 (macosx27.3)");
}

TEST("no name is OS X or Mac OS X") {
  Installation inst;
  const char *const names[] = {"MacOSX10.6.sdk", "MacOSX10.13.sdk",
                               "MacOSX10.14.sdk", "MacOSX11.0.sdk",
                               "MacOSX14.5.sdk", "MacOSX27.3.sdk"};

  for (const char *name : names) {
    const std::string line = heading(inst, Installation::dataSDK(name));
    CHECK_CONTAINS(line, " - macOS ");
    CHECK_NOT_CONTAINS(line, "OS X");
  }
}

//
// The deployment targets that an SDK allows
//

TEST("the maximum of an SDK without JSON is its version.99") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX10.13.sdk");
  CHECK(accepts(inst, sdk, "10.13"));
  CHECK(accepts(inst, sdk, "10.13.6"));
  CHECK(accepts(inst, sdk, "10.13.99"));
  CHECK(!accepts(inst, sdk, "10.14"));

  const Run run = inst.run(Clang, {"-isysroot", sdk,
                                   "-mmacosx-version-min=10.14", "-c", "a.c"});
  CHECK_CONTAINS(run.diagnostics, "is above the SDK maximum 10.13.99");
}

TEST("the maximum of the SDK 10.6 allows its patch releases") {
  // The plist says "10.6", which would not allow 10.6.8.
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX10.6.sdk");
  CHECK(accepts(inst, sdk, "10.6"));
  CHECK(accepts(inst, sdk, "10.6.8"));
  CHECK(!accepts(inst, sdk, "10.7"));
}

TEST("the maximum of an SDK with a binary plist") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX10.14.sdk");
  CHECK(accepts(inst, sdk, "10.14.6"));
  CHECK(!accepts(inst, sdk, "10.15"));
}

TEST("the JSON states the maximum") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX11.0.sdk");
  CHECK(accepts(inst, sdk, "11.0.50"));
  CHECK(accepts(inst, sdk, "11.0.99"));
  CHECK(!accepts(inst, sdk, "11.1"));
  CHECK(accepts(inst, Installation::dataSDK("MacOSX27.3.sdk"), "27.3.99"));
}

TEST("the JSON states the minimum") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX27.3.sdk");
  const Run run = inst.run(Clang, {"-isysroot", sdk,
                                   "-mmacosx-version-min=11.0", "-c", "a.c"},
                           {"OSXCROSS_CHECK_MIN_DEPLOYMENT_TARGET=1"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK_CONTAINS(run.diagnostics,
                 "deployment target 11.0 is below the SDK minimum 12.0");

  const Run ok = inst.run(Clang, {"-isysroot",
                                  Installation::dataSDK("MacOSX14.5.sdk"),
                                  "-mmacosx-version-min=10.13", "-c", "a.c"},
                          {"OSXCROSS_CHECK_MIN_DEPLOYMENT_TARGET=1"});
  CHECK_EQ(ok.proc.exitCode, 0);
}

//
// Damaged metadata: the version comes from the next source
//

TEST("damaged JSON gives the version of the directory name") {
  Installation inst;
  const struct {
    const char *name;
    const char *version;
  } cases[] = {
    {"json-invalid/MacOSX12.1.sdk", "12.1"},
    {"json-empty/MacOSX12.2.sdk", "12.2"},
    {"json-bad-version/MacOSX12.3.sdk", "12.3"},
    {"json-no-version/MacOSX12.4.sdk", "12.4"},
    {"json-number-version/MacOSX12.5.sdk", "12.5"},
    {"json-is-a-directory/MacOSX12.6.sdk", "12.6"},
    {"json-not-an-object/MacOSX12.7.sdk", "12.7"},
    {"json-bad-targets/MacOSX12.8.sdk", "12.8"},
    {"json-and-plist-invalid/MacOSX12.9.sdk", "12.9"},
  };

  for (const auto &entry : cases) {
    ut::Context context(std::string("SDK ") + entry.name);
    const std::string sdk = brokenSDK(entry.name);
    const Run run = inst.run("xcodebuild", {"-version", "-sdk", sdk,
                                            "SDKVersion"});
    CHECK_EQ(run.proc.exitCode, 0);
    CHECK_EQ(run.proc.out, std::string(entry.version) + "\n");
  }
}

TEST("damaged plists give the version of the directory name") {
  Installation inst;
  const struct {
    const char *name;
    const char *version;
  } cases[] = {
    {"plist-invalid/MacOSX10.7.sdk", "10.7"},
    {"plist-empty/MacOSX10.8.sdk", "10.8"},
    {"plist-truncated-binary/MacOSX10.9.sdk", "10.9"},
    {"plist-no-version/MacOSX10.10.sdk", "10.10"},
    {"plist-number-version/MacOSX10.11.sdk", "10.11"},
    {"no-settings/MacOSX13.1.sdk", "13.1"},
  };

  for (const auto &entry : cases) {
    ut::Context context(std::string("SDK ") + entry.name);
    const Run run = inst.run("xcodebuild", {"-version", "-sdk",
                                            brokenSDK(entry.name),
                                            "SDKVersion"});
    CHECK_EQ(run.proc.exitCode, 0);
    CHECK_EQ(run.proc.out, std::string(entry.version) + "\n");
  }
}

TEST("wrong names in the JSON are made from the version") {
  Installation inst;
  CHECK_EQ(heading(inst, brokenSDK("json-bad-targets/MacOSX12.8.sdk")),
           "MacOSX12.8.sdk - macOS 12.8 (macosx12.8)");
  CHECK_EQ(heading(inst, brokenSDK("no-settings/MacOSX13.1.sdk")),
           "MacOSX13.1.sdk - macOS 13.1 (macosx13.1)");
  CHECK_EQ(heading(inst, brokenSDK("plist-invalid/MacOSX10.7.sdk")),
           "MacOSX10.7.sdk - macOS 10.7 (macosx10.7)");
}

TEST("the JSON version is exact") {
  // MacOSX15.sdk is 15.5 if the JSON says so.
  Installation inst;
  CHECK_EQ(value(inst, brokenSDK("json-exact-version/MacOSX15.sdk"),
                 "SDKVersion"),
           "15.5\n");
  CHECK_EQ(heading(inst, brokenSDK("json-exact-version/MacOSX15.sdk")),
           "MacOSX15.sdk - macOS 15.5 (macosx15.5)");
  // Without a JSON, the name gives 15.0.
  CHECK_EQ(value(inst, brokenSDK("dir-name-without-minor/MacOSX15.sdk"),
                 "SDKVersion"),
           "15.0\n");
}

TEST("the JSON beats the plist, the plist beats the name") {
  Installation inst;
  CHECK_EQ(value(inst, brokenSDK("json-wins-over-plist/MacOSX11.9.sdk"),
                 "SDKVersion"),
           "11.5\n");
  CHECK_EQ(value(inst, brokenSDK("plist-wins-over-dir-name/MacOSX10.1.sdk"),
                 "SDKVersion"),
           "10.12\n");
}

TEST("the name of the directory 10.4u is 10.4") {
  Installation inst;
  CHECK_EQ(value(inst, brokenSDK("long-version/MacOSX10.4u.sdk"), "SDKVersion"),
           "10.4\n");
}

TEST("MacOSX.sdk is named after what it links to") {
  Installation inst;
  const std::string link = ut::tmpDir() + "/MacOSX.sdk";
  REQUIRE(ut::makeSymlink(brokenSDK("no-settings/MacOSX13.1.sdk"), link));
  CHECK_EQ(value(inst, link, "SDKVersion"), "13.1\n");
}

TEST("the maximum of an SDK with damaged metadata") {
  Installation inst;
  const std::string sdk = brokenSDK("json-bad-targets/MacOSX12.8.sdk");
  // MaximumDeploymentTarget is a number in this JSON: ignored.
  CHECK(accepts(inst, sdk, "12.8.50"));
  CHECK(!accepts(inst, sdk, "12.9"));
}

TEST("an SDK without any version is an error of the compiler") {
  Installation inst;
  const Run run = inst.run(
      Clang, {"-isysroot", brokenSDK("no-version-anywhere/Something.sdk"),
              "-c", "a.c"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK_CONTAINS(run.diagnostics, "cannot determine the version of the macOS "
                                  "SDK");

  const Run noName = inst.run(
      Clang, {"-isysroot", brokenSDK("no-version-in-name/MacOSX.sdk"), "-c",
              "a.c"});
  CHECK_EQ(noName.proc.exitCode, 1);
  CHECK_CONTAINS(noName.diagnostics, "cannot determine the version");
}

TEST("damaged metadata never crash the wrapper") {
  Installation inst;
  const char *const names[] = {
    "json-invalid/MacOSX12.1.sdk", "json-empty/MacOSX12.2.sdk",
    "json-bad-version/MacOSX12.3.sdk", "json-no-version/MacOSX12.4.sdk",
    "json-number-version/MacOSX12.5.sdk",
    "json-is-a-directory/MacOSX12.6.sdk", "json-not-an-object/MacOSX12.7.sdk",
    "json-bad-targets/MacOSX12.8.sdk",
    "json-and-plist-invalid/MacOSX12.9.sdk",
    "plist-invalid/MacOSX10.7.sdk", "plist-empty/MacOSX10.8.sdk",
    "plist-truncated-binary/MacOSX10.9.sdk",
    "plist-no-version/MacOSX10.10.sdk", "plist-number-version/MacOSX10.11.sdk",
    "no-settings/MacOSX13.1.sdk", "no-version-anywhere/Something.sdk",
    "no-version-in-name/MacOSX.sdk", "long-version/MacOSX10.4u.sdk",
    "dir-name-without-minor/MacOSX15.sdk",
    "json-exact-version/MacOSX15.sdk"
  };

  for (const char *name : names) {
    const std::string sdk = brokenSDK(name);
    const Run info = inst.run("xcodebuild", {"-version", "-sdk", sdk});
    CHECK(info.proc.termSignal == 0);

    // An SDK without a version anywhere is an error of xcodebuild (64) and
    // xcrun (1), the others have a version from the file or the name.
    if (info.proc.exitCode != 0) {
      CHECK_EQ(info.proc.exitCode, 64);
      CHECK_CONTAINS(info.proc.err, "unable to lookup item 'SDKVersion' in "
                                    "SDK '" + sdk + "'");
      const Run xcrun = inst.run("xcrun", {"--sdk", sdk,
                                           "--show-sdk-version"});
      CHECK(xcrun.proc.termSignal == 0);
      CHECK_EQ(xcrun.proc.exitCode, 1);
    }

    const Run compile = inst.run(Clang, {"-isysroot", sdk,
                                         "-mmacosx-version-min=10.6", "-c",
                                         "a.c"});
    CHECK(compile.proc.termSignal == 0);
  }
}

TEST("SystemVersion.plist gives the other keys") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX14.5.sdk");
  CHECK_EQ(value(inst, sdk, "ProductVersion"), "14.5\n");
  CHECK_EQ(value(inst, sdk, "ProductBuildVersion"), "TEST145A1\n");
  // An SDK without the file has only the keys of the wrapper.
  const Run run = inst.run("xcodebuild", {"-version", "-sdk",
                                          brokenSDK("no-settings/"
                                                    "MacOSX13.1.sdk")});
  CHECK_NOT_CONTAINS(run.proc.out, "ProductName");
  CHECK_CONTAINS(run.proc.out, "SDKVersion: 13.1\n");
}

TEST("Debug reports the selected and ignored SDK sources") {
  Installation inst;

  const Run run = inst.run(Clang, {"-c", "a.c"},
                            {"OCDEBUG=2", "SDKROOT=relative.sdk"});
  CHECK_EQ(run.proc.exitCode, 0);
  const std::string debug = "osxcross: debug: ";
  CHECK_CONTAINS(run.proc.err, debug + "SDKROOT=relative.sdk ignored\n");
  CHECK_CONTAINS(run.proc.err, debug + "clang: SDK " + inst.sdkPath() +
                                   " (from OSXCross)\n");
  CHECK_CONTAINS(run.proc.err, debug + "  version                27.3        "
                                       "SDKSettings.json\n");
  CHECK_CONTAINS(run.proc.err, debug + "  min deployment target  12.0        "
                                       "SDKSettings.json\n");
  CHECK_CONTAINS(run.proc.err, debug + "  max deployment target  27.3.99     "
                                       "SDKSettings.json\n");
  CHECK_CONTAINS(run.proc.err, debug + "  display name           macOS 27.3  "
                                       "SDKSettings.json\n");
  CHECK_CONTAINS(run.proc.err, debug + "  canonical name         macosx27.3  "
                                       "SDKSettings.json\n");
  CHECK_CONTAINS(run.proc.err, debug + "detected target triple: "
                                       "x86_64-apple-darwin27.3\n");
}

TEST("Debug distinguishes plist and directory-name fallbacks") {
  Installation inst;

  const Run plist = inst.run("xcrun",
      {"-sdk", Installation::dataSDK("MacOSX10.13.sdk"), "--show-sdk-version"},
      {"OCDEBUG=2"});
  CHECK_EQ(plist.proc.exitCode, 0);
  CHECK_EQ(plist.proc.out, "10.13\n");
  CHECK_CONTAINS(plist.proc.err, "SDKSettings.plist");

  const std::string sdk = brokenSDK("json-invalid/MacOSX12.1.sdk") + "/";
  const Run broken = inst.run("xcrun", {"-sdk", sdk, "--show-sdk-version"},
                               {"OCDEBUG=2"});
  CHECK_EQ(broken.proc.exitCode, 0);
  CHECK_EQ(broken.proc.out, "12.1\n");
  CHECK_CONTAINS(broken.proc.err, "SDK directory name");
  CHECK_CONTAINS(broken.proc.err, "SDKSettings.json is not readable");
}

TEST("Debug explains an SDK with an unknown version") {
  Installation inst;
  const std::string sdk = brokenSDK("no-version-anywhere/Something.sdk");
  const Run run = inst.run("xcrun", {"-sdk", sdk, "--show-sdk-path"},
                            {"OCDEBUG=2"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, sdk + "\n");
  CHECK_CONTAINS(run.proc.err, "not in SDKSettings.json, SDKSettings.plist or "
                              "the directory name");
}

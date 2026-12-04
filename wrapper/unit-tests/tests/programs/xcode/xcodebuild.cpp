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

// xcodebuild: the few things that the stub supports, as Apple's
// xcodebuild does them: -version, -version -sdk <sdk> [<key>...] and
// -license check.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"

using namespace harness;

namespace {

const int UsageError = 64;

// What "xcodebuild -version -sdk <dir>" prints for the SDK 27.3 of the
// tests, with the path of the SDK.
std::string block27(const Installation &inst, const std::string &sdk) {
  return "MacOSX27.3.sdk - macOS 27.3 (macosx27.3)\n"
         "SDKVersion: 27.3\n"
         "Path: " + sdk + "\n"
         "PlatformVersion: 27.3\n"
         "PlatformPath: " + inst.binDir() + "/..\n"
         "ProductBuildVersion: TEST273A1\n"
         "ProductName: macOS\n"
         "ProductVersion: 27.3\n"
         "\n";
}

} // unnamed namespace

//
// -version
//

TEST("-version prints the version of Xcode") {
  Installation inst;
  const Run run = inst.run("xcodebuild", {"-version"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "Xcode 26.6\nBuild version 17F113\n");
  CHECK_EQ(run.diagnostics, "");
}

TEST("-version needs no SDK") {
  Installation inst;
  inst.removeSDK("MacOSX27.3.sdk");
  const Run run = inst.run("xcodebuild", {"-version"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "Xcode 26.6\nBuild version 17F113\n");
}

TEST("-version ignores the keys without an SDK") {
  Installation inst;
  const Run run = inst.run("xcodebuild", {"-version", "Path"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "Xcode 26.6\nBuild version 17F113\n");
}

TEST("-license -version prints the version of Xcode") {
  Installation inst;
  const Run run = inst.run("xcodebuild", {"-license", "-version"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "Xcode 26.6\nBuild version 17F113\n");
  const Run reverse = inst.run("xcodebuild", {"-version", "-license"});
  CHECK_EQ(reverse.proc.out, "Xcode 26.6\nBuild version 17F113\n");
}

//
// -version -sdk
//

TEST("-version -sdk lists the data of an SDK") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX27.3.sdk");
  const Run run = inst.run("xcodebuild", {"-version", "-sdk", sdk});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, block27(inst, sdk));
  CHECK_EQ(run.diagnostics, "");
}

TEST("-sdk can come first") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX27.3.sdk");
  const Run run = inst.run("xcodebuild", {"-sdk", sdk, "-version"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, block27(inst, sdk));
}

TEST("a key gives one value") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX27.3.sdk");
  CHECK_EQ(inst.run("xcodebuild", {"-version", "-sdk", sdk, "Path"}).proc.out,
           sdk + "\n");
  CHECK_EQ(inst.run("xcodebuild", {"-version", "-sdk", sdk, "SDKVersion"})
               .proc.out,
           "27.3\n");
  CHECK_EQ(inst.run("xcodebuild", {"-version", "-sdk", sdk, "PlatformVersion"})
               .proc.out,
           "27.3\n");
  CHECK_EQ(inst.run("xcodebuild", {"-version", "-sdk", sdk, "PlatformPath"})
               .proc.out,
           inst.binDir() + "/..\n");
}

TEST("the keys of SystemVersion.plist") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX27.3.sdk");
  CHECK_EQ(inst.run("xcodebuild", {"-version", "-sdk", sdk, "ProductName"})
               .proc.out,
           "macOS\n");
  CHECK_EQ(inst.run("xcodebuild", {"-version", "-sdk", sdk, "ProductVersion"})
               .proc.out,
           "27.3\n");
  CHECK_EQ(inst.run("xcodebuild",
                    {"-version", "-sdk", sdk, "ProductBuildVersion"})
               .proc.out,
           "TEST273A1\n");
}

// Only the string values of SystemVersion.plist are keys. If a key repeats,
// its last value counts, also when that is not a string.
TEST("SystemVersion.plist values that are no strings are no keys") {
  Installation inst;
  const std::string sdk = ut::tmpDir() + "/MacOSX13.1.sdk";
  REQUIRE(ut::writeFile(
      sdk + "/System/Library/CoreServices/SystemVersion.plist",
      "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      "<plist version=\"1.0\"><dict>\n"
      "<key>ProductName</key><string>First</string>\n"
      "<key>ProductName</key><integer>1</integer>\n"
      "<key>ProductVersion</key><string>13.1</string>\n"
      "<key>ProductVersion</key><string>13.1.1</string>\n"
      "<key>ProductBuildVersion</key><integer>5</integer>\n"
      "<key>ProductUserVisibleVersion</key><string>x</string>\n"
      "</dict></plist>\n"));
  const Run run = inst.run("xcodebuild", {"-version", "-sdk", sdk,
                                          "ProductName", "ProductVersion",
                                          "ProductBuildVersion",
                                          "ProductUserVisibleVersion"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "13.1.1\nx\n");
}

TEST("several keys are printed in the order given") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX27.3.sdk");
  const Run run = inst.run("xcodebuild", {"-version", "-sdk", sdk, "Path",
                                          "ProductName", "SDKVersion"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, sdk + "\nmacOS\n27.3\n");
}

TEST("an unknown key prints nothing") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX27.3.sdk");
  const Run run =
      inst.run("xcodebuild", {"-version", "-sdk", sdk, "NoSuchKey"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "");
  CHECK_EQ(run.diagnostics, "");

  const Run mixed = inst.run("xcodebuild", {"-version", "-sdk", sdk, "Path",
                                            "NoSuchKey", "SDKVersion"});
  CHECK_EQ(mixed.proc.out, sdk + "\n27.3\n");
}

TEST("a key is matched in full") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX27.3.sdk");
  for (const char *key : {"path", "Pat", "Path ", "PATH", "", "SDKVersion1"}) {
    const Run run = inst.run("xcodebuild", {"-version", "-sdk", sdk, key});
    CHECK_EQ(run.proc.out, "");
  }
}

TEST("-sdk macosx is the default SDK") {
  Installation inst;
  const Run run =
      inst.run("xcodebuild", {"-version", "-sdk", "macosx", "Path"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.sdkPath() + "\n");
  CHECK_EQ(inst.run("xcodebuild", {"-version", "-sdk", "macosx.internal",
                                   "Path"})
               .proc.out,
           inst.sdkPath() + "\n");
  CHECK_EQ(inst.run("xcodebuild", {"-version", "-sdk", "/", "Path"}).proc.out,
           inst.sdkPath() + "\n");
  CHECK_EQ(inst.run("xcodebuild", {"-version", "-sdk", "//", "Path"}).proc.out,
           inst.sdkPath() + "\n");
}

// Apple's xcodebuild lists all SDKs here. The wrapper has one SDK to show,
// the default SDK.
TEST("-sdk without a value is the default SDK for -version") {
  Installation inst;
  const Run run = inst.run("xcodebuild", {"-sdk", "-version"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, block27(inst, inst.sdkPath()));

  const Run after = inst.run("xcodebuild", {"-version", "-sdk"});
  CHECK_EQ(after.proc.exitCode, 0);
  CHECK_EQ(after.proc.out, block27(inst, inst.sdkPath()));
}

TEST("SDKROOT and OSXCROSS_SDKROOT are not read without -sdk") {
  // -version alone prints the version of Xcode; with -sdk, the SDK comes
  // from -sdk, SDKROOT and OSXCROSS_SDKROOT.
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX14.5.sdk");
  const Run plain = inst.run("xcodebuild", {"-version"}, {"SDKROOT=" + sdk});
  CHECK_EQ(plain.proc.out, "Xcode 26.6\nBuild version 17F113\n");
}

TEST("an SDK that does not exist is an error") {
  Installation inst;
  const Run run =
      inst.run("xcodebuild", {"-version", "-sdk", "/nonexistent/sdk"});
  CHECK_EQ(run.proc.exitCode, UsageError);
  CHECK_EQ(run.proc.out, "");
  CHECK_CONTAINS(run.diagnostics, "cannot find macOS SDK (expected in: "
                                  "/nonexistent/sdk, from -sdk)");
}

TEST("an SDK can be any directory") {
  // Apple's xcodebuild finds SDKs in Xcode only.
  Installation inst;
  const std::string dir = ut::tmpDir() + "/anywhere";
  REQUIRE(ut::makeSymlink(Installation::dataSDK("MacOSX14.5.sdk"), dir));
  const Run run =
      inst.run("xcodebuild", {"-version", "-sdk", dir, "SDKVersion"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "14.5\n");
}

TEST("the SDK of a path with a trailing slash") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX14.5.sdk");
  const Run run = inst.run("xcodebuild", {"-version", "-sdk", sdk + "/"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_CONTAINS(run.proc.out, "MacOSX14.5.sdk - macOS 14.5 (macosx14.5)\n");
}

//
// -license
//

TEST("-license check succeeds without a word") {
  Installation inst;
  const Run run = inst.run("xcodebuild", {"-license", "check"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "");
  CHECK_EQ(run.diagnostics, "");
}

TEST("-license needs check") {
  Installation inst;
  const Run bare = inst.run("xcodebuild", {"-license"});
  CHECK_EQ(bare.proc.exitCode, UsageError);
  CHECK_CONTAINS(bare.diagnostics, "xcodebuild: only '-license check' is "
                                   "supported");

  const Run accept = inst.run("xcodebuild", {"-license", "accept"});
  CHECK_EQ(accept.proc.exitCode, UsageError);
  CHECK_CONTAINS(accept.diagnostics,
                 "xcodebuild: unsupported license action: 'accept'");
}

//
// Errors in the command line
//

TEST("a single -sdk is an error") {
  Installation inst;
  const Run run = inst.run("xcodebuild", {"-sdk"});
  CHECK_EQ(run.proc.exitCode, UsageError);
  CHECK_EQ(run.proc.out, "");
  CHECK_CONTAINS(run.diagnostics,
                 "xcodebuild: -sdk must be supplied with an argument unless "
                 "used with -version");
  CHECK_EQ(run.diagnosticLines(), 1);
}

TEST("a second -sdk with a value is an error") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX27.3.sdk");
  const Run run =
      inst.run("xcodebuild", {"-version", "-sdk", sdk, "-sdk", sdk});
  CHECK_EQ(run.proc.exitCode, UsageError);
  CHECK_EQ(run.proc.out, "");
  CHECK_CONTAINS(run.diagnostics,
                 "xcodebuild: option '-sdk' may only be provided once");
  CHECK_EQ(run.diagnosticLines(), 1);
}

TEST("a second -sdk without a value is fine") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX27.3.sdk");
  const Run run = inst.run("xcodebuild", {"-version", "-sdk", sdk, "-sdk"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, block27(inst, sdk));
}

TEST("an unknown option is an error") {
  Installation inst;
  const Run run = inst.run("xcodebuild", {"-nonsense"});
  CHECK_EQ(run.proc.exitCode, UsageError);
  CHECK_CONTAINS(run.diagnostics, "xcodebuild: unknown argument: '-nonsense'");
  CHECK_EQ(run.diagnosticLines(), 1);
}

TEST("options have one dash") {
  Installation inst;
  const Run run = inst.run("xcodebuild", {"--version"});
  CHECK_EQ(run.proc.exitCode, UsageError);
  CHECK_CONTAINS(run.diagnostics, "xcodebuild: unknown argument: '--version'");

  const Run sdk = inst.run("xcodebuild", {"-version", "--sdk", "macosx"});
  CHECK_EQ(sdk.proc.exitCode, UsageError);
}

TEST("without an action it prints the help and fails") {
  Installation inst;
  const Run run = inst.run("xcodebuild", StringVector());
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK_EQ(run.proc.out, "");
  CHECK_CONTAINS(run.proc.err, "Only '-version [-sdk <sdk>] [<key>...]' and "
                               "'-license check' are supported");
}

TEST("a key without -version prints the help and fails") {
  Installation inst;
  const Run run = inst.run("xcodebuild", {"Path"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK_CONTAINS(run.proc.err, "are supported by this stub tool");
  CHECK_CONTAINS(run.proc.err, "docs/using/toolchain.md#xcodebuild");
}

TEST("-help and -usage print the help") {
  Installation inst;

  for (const char *option : {"-help", "-usage"}) {
    const Run run = inst.run("xcodebuild", {option});
    CHECK_EQ(run.proc.exitCode, 0);
    CHECK_EQ(run.proc.out, "");
    CHECK_CONTAINS(run.proc.err,
                   "OSXCross xcodebuild, a stub for Apple's xcodebuild.");
    CHECK_CONTAINS(run.proc.err, "are supported by this stub tool");
    CHECK_CONTAINS(run.proc.err, "docs/using/toolchain.md#xcodebuild");
  }
}

TEST("-version comes before -help and -license") {
  Installation inst;
  CHECK_EQ(inst.run("xcodebuild", {"-help", "-version"}).proc.out,
           "Xcode 26.6\nBuild version 17F113\n");
  CHECK_EQ(inst.run("xcodebuild", {"-license", "check", "-version"}).proc.out,
           "Xcode 26.6\nBuild version 17F113\n");
}

//
// The names of the SDKs
//

// Apple's xcodebuild finds an SDK in Xcode by the name in its CanonicalName.
TEST("-sdk macosx27.3 selects the SDK of that name") {
  Installation inst;
  const Run run = inst.run("xcodebuild", {"-version", "-sdk", "macosx27.3",
                                          "Path"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.sdkPath() + "\n");
}

TEST("-sdk with the name of an SDK that is not installed is an error") {
  Installation inst;
  const Run run = inst.run("xcodebuild", {"-version", "-sdk", "macosx99.0",
                                          "Path"});
  CHECK_EQ(run.proc.exitCode, 64);
  CHECK_EQ(run.proc.out, "");
  CHECK_CONTAINS(run.proc.err, "SDK \"macosx99.0\" cannot be located");
}

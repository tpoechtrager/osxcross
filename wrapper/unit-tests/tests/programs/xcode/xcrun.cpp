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

// xcrun: what Apple's xcrun does, measured on a Mac, with the deviations
// that osxcross has on purpose:
//   - an SDK given with -sdk can be any directory (Apple: only in Xcode),
//   - the names of the SDKs are always "macOS <version>".

#include <string>

#include "framework/harness.h"
#include "framework/test.h"

using namespace harness;

namespace {

// The exit status of xcrun for a usage error, as with Apple's.
const int UsageError = 64;

// Checks that a run of the standalone xcrun ends with the usage error, prints
// nothing to standard output and names the problem on standard error.
void checkUsageError(const Run &run, const std::string &message) {
  CHECK_EQ(run.proc.exitCode, UsageError);
  CHECK_EQ(run.proc.out, "");
  CHECK_CONTAINS(run.diagnostics, message);
}

} // unnamed namespace

//
// -f: where a tool is
//

TEST("-f prints the path of a tool of the installation") {
  Installation inst;
  inst.installTool("clang");
  const Run run = inst.run("xcrun", {"-f", "clang"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.binDir() + "/arm64-apple-darwin27.3-clang\n");
  CHECK_EQ(run.diagnostics, "");
}

TEST("--find is -f") {
  Installation inst;
  inst.installTool("clang");
  const Run run = inst.run("xcrun", {"--find", "clang"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.binDir() + "/arm64-apple-darwin27.3-clang\n");
}

TEST("-f can come after other options") {
  Installation inst;
  inst.installTool("clang");
  const Run run = inst.run("xcrun", {"-v", "-sdk", "macosx", "-f", "clang"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.binDir() + "/arm64-apple-darwin27.3-clang\n");
}

TEST("the name of the tool can follow other options") {
  Installation inst;
  inst.installTool("clang");
  const Run run = inst.run("xcrun", {"-f", "-sdk", "macosx", "clang"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.binDir() + "/arm64-apple-darwin27.3-clang\n");
}

TEST("the default architecture of GCC is the first one of GCC") {
  Installation inst;
  inst.installTool("gcc");
  inst.installTool("g++");
  CHECK_EQ(inst.run("xcrun", {"-f", "gcc"}).proc.out,
           inst.binDir() + "/arm64-apple-darwin27.3-gcc\n");
  CHECK_EQ(inst.run("xcrun", {"-f", "g++"}).proc.out,
           inst.binDir() + "/arm64-apple-darwin27.3-g++\n");

  // With SDK 10.13, the first architecture of Clang is i386 and the one of
  // GCC is x86_64.
  Installation old(Flavor::STABLE_SDK_10_13);
  old.installTool("gcc");
  CHECK_EQ(old.run("xcrun", {"-f", "gcc"}).proc.out,
           old.binDir() + "/x86_64-apple-darwin17-gcc\n");
}

TEST("GCC is found if only one architecture has it") {
  // With SDK 10.13, the default architecture of Clang (i386) has no GCC, but
  // that of GCC (x86_64) has one.
  Installation inst(Flavor::STABLE_SDK_10_13);
  inst.installTool("gcc", "x86_64");
  const Run run = inst.run("xcrun", {"-f", "gcc"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.binDir() + "/x86_64-apple-darwin17-gcc\n");
}

TEST("a path of a tool of Xcode is mapped to the tool") {
  Installation inst;
  inst.installTool("clang");
  const Run run = inst.run("xcrun", {"-f", "/usr/bin/clang"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.binDir() + "/arm64-apple-darwin27.3-clang\n");
}

TEST("a path of another tool is the tool") {
  Installation inst;
  const Run run = inst.run("xcrun", {"-f", "/bin/sh"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "/bin/sh\n");
}

TEST("a tool of Xcode that is not installed is an error") {
  Installation inst;
  const Run run = inst.run("xcrun", {"-f", "clang"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK_EQ(run.proc.out, "");
  CHECK_CONTAINS(run.diagnostics, "xcrun: cannot find 'clang' executable");
}

TEST("other tools are looked for in the PATH") {
  Installation inst;
  const Run run = inst.run("xcrun", {"-f", "sh"});
  CHECK_EQ(run.proc.exitCode, 0);
  // Symlinks are kept, so that /usr/bin/sh is not /usr/bin/bash.
  CHECK_EQ(run.proc.out.compare(0, 1, "/"), 0);
  CHECK_CONTAINS(run.proc.out, "/sh\n");

  const Run missing = inst.run("xcrun", {"-f", "no-such-tool-anywhere"});
  CHECK_EQ(missing.proc.exitCode, 1);
  CHECK_CONTAINS(missing.diagnostics,
                 "xcrun: cannot find 'no-such-tool-anywhere' executable");
}

TEST("a tool that is not executable is not found") {
  Installation inst;
  REQUIRE(ut::writeFile(inst.binDir() + "/arm64-apple-darwin27.3-clang", "",
                        0644));
  const Run run = inst.run("xcrun", {"-f", "clang"});
  CHECK_EQ(run.proc.exitCode, 1);
}

TEST("with a target in its name it finds the tools of that target") {
  Installation inst;
  inst.installTool("clang");
  inst.installTool("gcc", "x86_64");

  CHECK_EQ(inst.run("arm64-apple-darwin27.3-xcrun", {"-f", "clang"}).proc.out,
           inst.binDir() + "/arm64-apple-darwin27.3-clang\n");
  CHECK_EQ(inst.run("x86_64-apple-darwin27.3-xcrun", {"-f", "clang"}).proc.out,
           inst.binDir() + "/x86_64-apple-darwin27.3-clang\n");
  CHECK_EQ(inst.run("x86_64-apple-darwin27.3-xcrun", {"-f", "gcc"}).proc.out,
           inst.binDir() + "/x86_64-apple-darwin27.3-gcc\n");

  // There is no GCC for arm64: it is not taken from the other target.
  const Run arm = inst.run("arm64-apple-darwin27.3-xcrun", {"-f", "gcc"});
  CHECK_EQ(arm.proc.exitCode, 1);
  CHECK_CONTAINS(arm.diagnostics, "cannot find 'gcc' executable");
}

//
// --show-sdk-...
//

TEST("--show-sdk-path") {
  Installation inst;
  const Run run = inst.run("xcrun", {"--show-sdk-path"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.sdkPath() + "\n");
  CHECK_EQ(run.diagnostics, "");
}

TEST("--show-sdk-version") {
  Installation inst;
  const Run run = inst.run("xcrun", {"--show-sdk-version"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "27.3\n");
}

TEST("--show-sdk-platform-version is the version of the SDK") {
  Installation inst;
  CHECK_EQ(inst.run("xcrun", {"--show-sdk-platform-version"}).proc.out,
           "27.3\n");
}

TEST("--show-sdk-platform-path") {
  Installation inst;
  const Run run = inst.run("xcrun", {"--show-sdk-platform-path"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.binDir() + "/..\n");
}

TEST("of several --show-sdk-... the last one counts") {
  Installation inst;
  CHECK_EQ(inst.run("xcrun", {"--show-sdk-path", "--show-sdk-version"})
               .proc.out,
           "27.3\n");
  CHECK_EQ(inst.run("xcrun", {"--show-sdk-version", "--show-sdk-path"})
               .proc.out,
           inst.sdkPath() + "\n");
  CHECK_EQ(inst.run("xcrun", {"--show-sdk-path", "--show-sdk-platform-path",
                              "--show-sdk-version"})
               .proc.out,
           "27.3\n");
}

TEST("a --show-sdk-... query beats -f") {
  Installation inst;
  inst.installTool("clang");
  CHECK_EQ(inst.run("xcrun", {"-f", "clang", "--show-sdk-version"}).proc.out,
           "27.3\n");
  CHECK_EQ(inst.run("xcrun", {"--show-sdk-version", "-f"}).proc.out, "27.3\n");
}

//
// -sdk
//

TEST("-sdk selects the SDK") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX14.5.sdk");
  const Run run = inst.run("xcrun", {"-sdk", sdk, "--show-sdk-path"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, sdk + "\n");
  CHECK_EQ(inst.run("xcrun", {"-sdk", sdk, "--show-sdk-version"}).proc.out,
           "14.5\n");
  CHECK_EQ(inst.run("xcrun", {"--sdk", sdk, "--show-sdk-version"}).proc.out,
           "14.5\n");
}

TEST("-sdk macosx is the default SDK") {
  Installation inst;
  for (const char *name : {"macosx", "macosx.internal", "/", ""}) {
    const Run run = inst.run("xcrun", {"-sdk", name, "--show-sdk-path"});
    CHECK_EQ(run.proc.exitCode, 0);
    CHECK_EQ(run.proc.out, inst.sdkPath() + "\n");
  }
}

TEST("the last -sdk counts") {
  Installation inst;
  const std::string a = Installation::dataSDK("MacOSX14.5.sdk");
  const std::string b = Installation::dataSDK("MacOSX11.0.sdk");
  CHECK_EQ(inst.run("xcrun", {"-sdk", a, "-sdk", b, "--show-sdk-version"})
               .proc.out,
           "11.0\n");
  CHECK_EQ(inst.run("xcrun", {"-sdk", a, "-sdk", "macosx", "--show-sdk-path"})
               .proc.out,
           inst.sdkPath() + "\n");
  // The SDK applies to an action that comes before the option.
  CHECK_EQ(inst.run("xcrun", {"--show-sdk-version", "-sdk", b}).proc.out,
           "11.0\n");
}

TEST("-sdk takes the next argument, whatever it is") {
  Installation inst;
  // "-f" is the SDK here, and there is no tool to find.
  const Run run = inst.run("xcrun", {"-sdk", "-f"});
  checkUsageError(run, "xcrun: no utility name specified");

  const Run second = inst.run("xcrun", {"-sdk", "--show-sdk-path"});
  CHECK_EQ(second.proc.exitCode, UsageError);
}

TEST("-sdk without a value is an error") {
  Installation inst;
  checkUsageError(inst.run("xcrun", {"-sdk"}),
                  "xcrun: too few arguments for '-sdk'");
  checkUsageError(inst.run("xcrun", {"--show-sdk-path", "--sdk"}),
                  "xcrun: too few arguments for '--sdk'");
}

TEST("an SDK that does not exist is an error") {
  Installation inst;
  const Run run =
      inst.run("xcrun", {"-sdk", "/nonexistent/sdk", "--show-sdk-path"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK_EQ(run.proc.out, "");
  CHECK_CONTAINS(run.diagnostics, "cannot find macOS SDK (expected in: "
                                  "/nonexistent/sdk, from -sdk)");
}

TEST("SDKROOT and OSXCROSS_SDKROOT select the SDK") {
  Installation inst;
  const std::string a = Installation::dataSDK("MacOSX14.5.sdk");
  const std::string b = Installation::dataSDK("MacOSX11.0.sdk");
  CHECK_EQ(inst.run("xcrun", {"--show-sdk-version"}, {"SDKROOT=" + a})
               .proc.out,
           "14.5\n");
  CHECK_EQ(inst.run("xcrun", {"--show-sdk-version"}, {"OSXCROSS_SDKROOT=" + b})
               .proc.out,
           "11.0\n");
  CHECK_EQ(inst.run("xcrun", {"--show-sdk-version"},
                    {"SDKROOT=" + a, "OSXCROSS_SDKROOT=" + b})
               .proc.out,
           "14.5\n");
  // -sdk beats both.
  CHECK_EQ(inst.run("xcrun", {"-sdk", b, "--show-sdk-version"},
                    {"SDKROOT=" + a})
               .proc.out,
           "11.0\n");
  // "macosx" in SDKROOT selects the default SDK, and "/" counts as not set.
  CHECK_EQ(inst.run("xcrun", {"--show-sdk-version"},
                    {"SDKROOT=macosx", "OSXCROSS_SDKROOT=" + b})
               .proc.out,
           "27.3\n");
  CHECK_EQ(inst.run("xcrun", {"--show-sdk-version"}, {"SDKROOT=/"}).proc.out,
           "27.3\n");
}

//
// Errors in the command line: exit status 64, as with Apple's xcrun
//

TEST("a second tool name is an error") {
  Installation inst;
  inst.installTool("clang");
  inst.installTool("ld");
  checkUsageError(inst.run("xcrun", {"-f", "clang", "true"}),
                  "xcrun: unexpected argument: 'true'");
  checkUsageError(inst.run("xcrun", {"-f", "clang", "-f", "ld"}),
                  "xcrun: unexpected argument: 'ld'");
  checkUsageError(inst.run("xcrun", {"-f", "clang", "printf", "%s", "ran"}),
                  "xcrun: unexpected argument: 'printf'");
}

TEST("a tool name after --show-sdk-path is an error") {
  Installation inst;
  checkUsageError(inst.run("xcrun", {"--show-sdk-path", "true"}),
                  "xcrun: unexpected argument: 'true'");
  checkUsageError(inst.run("xcrun", {"--show-sdk-version", "true"}),
                  "xcrun: unexpected argument: 'true'");
}

// After the name of a tool, everything belongs to the tool.
TEST("the options after a tool name are the options of the tool") {
  Installation inst;
  const Run run = inst.run("xcrun", {"sh", "-c", "echo \"$1\"", "sh",
                                     "--show-sdk-path"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "--show-sdk-path\n");
}

TEST("an error is one line") {
  Installation inst;
  inst.installTool("clang");
  const Run run = inst.run("xcrun", {"-f", "clang", "true"});
  CHECK_EQ(run.diagnosticLines(), 1);
}

TEST("no tool is a usage error") {
  Installation inst;
  checkUsageError(inst.run("xcrun", {"-sdk", "macosx"}),
                  "xcrun: no utility name specified");
  checkUsageError(inst.run("xcrun", {"-v"}),
                  "xcrun: no utility name specified");
  checkUsageError(inst.run("xcrun", {"-n", "-k"}),
                  "xcrun: no utility name specified");
}

TEST("-f without a name is one message") {
  Installation inst;
  const Run run = inst.run("xcrun", {"-f"});
  checkUsageError(run, "xcrun: no utility name specified");
  CHECK_EQ(run.diagnosticLines(), 1);

  const Run second = inst.run("xcrun", {"--find"});
  checkUsageError(second, "xcrun: no utility name specified");
  CHECK_EQ(second.diagnosticLines(), 1);

  const Run option = inst.run("xcrun", {"-f", "-v"});
  checkUsageError(option, "xcrun: no utility name specified");
  CHECK_EQ(option.diagnosticLines(), 1);
}

TEST("-r without a name is the same message") {
  Installation inst;
  const Run run = inst.run("xcrun", {"-r"});
  checkUsageError(run, "xcrun: no utility name specified");
  const Run second = inst.run("xcrun", {"--run"});
  checkUsageError(second, "xcrun: no utility name specified");
}

TEST("an unknown option is a usage error") {
  Installation inst;
  const Run run = inst.run("xcrun", {"--nonsense", "clang"});
  checkUsageError(run, "xcrun: unknown argument: '--nonsense'");
  CHECK_EQ(run.diagnosticLines(), 1);
  checkUsageError(inst.run("xcrun", {"-z"}),
                  "xcrun: unknown argument: '-z'");
}

TEST("without arguments it prints the help and fails") {
  Installation inst;
  const Run run = inst.run("xcrun", StringVector());
  CHECK_EQ(run.proc.exitCode, UsageError);
  CHECK_EQ(run.proc.out, "");
  CHECK_CONTAINS(run.proc.err, "OSXCross xcrun, a stand-in for Apple's xcrun.");
  CHECK_CONTAINS(run.proc.err, "docs/using/toolchain.md#xcrun");
  CHECK_CONTAINS(run.proc.err, "xcrun.1.html");
}

TEST("options that Apple's xcrun has are accepted and ignored") {
  Installation inst;
  inst.installTool("clang");
  const char *const options[] = {"-v", "--verbose", "-k", "--kill-cache", "-n",
                                 "--no-cache"};

  for (const char *option : options) {
    const Run run = inst.run("xcrun", {option, "-f", "clang"});
    CHECK_EQ(run.proc.exitCode, 0);
    CHECK_EQ(run.proc.out, inst.binDir() + "/arm64-apple-darwin27.3-clang\n");
  }

  const Run toolchain =
      inst.run("xcrun", {"-toolchain", "XcodeDefault", "-f", "clang"});
  CHECK_EQ(toolchain.proc.exitCode, 0);
  checkUsageError(inst.run("xcrun", {"--toolchain"}),
                  "xcrun: too few arguments for '--toolchain'");
}

//
// No SDK needed
//

TEST("--version and -h need no SDK") {
  Installation inst;
  inst.removeSDK("MacOSX27.3.sdk");

  const Run version = inst.run("xcrun", {"--version"});
  CHECK_EQ(version.proc.exitCode, 0);
  CHECK_EQ(version.proc.out, "xcrun version: 0.\n");

  const Run help = inst.run("xcrun", {"-h"});
  CHECK_EQ(help.proc.exitCode, 0);
  CHECK_EQ(help.proc.out, "");
  CHECK_CONTAINS(help.proc.err, "docs/using/toolchain.md#xcrun");
  CHECK_CONTAINS(help.proc.err, "xcrun.1.html");
  CHECK_EQ(inst.run("xcrun", {"--help"}).proc.exitCode, 0);
  CHECK_EQ(inst.run("xcrun", {"-version"}).proc.out, "xcrun version: 0.\n");
}

TEST("--version ends the reading, whatever follows") {
  Installation inst;
  const Run run = inst.run("xcrun", {"--version", "--nonsense", "-sdk"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "xcrun version: 0.\n");
}

TEST("the other actions need the SDK") {
  Installation inst;
  inst.installTool("clang");
  inst.removeSDK("MacOSX27.3.sdk");

  for (const StringVector &args :
       {StringVector{"-f", "clang"}, StringVector{"--show-sdk-path"},
        StringVector{"--show-sdk-version"}, StringVector{"sh", "-c", "true"}}) {
    const Run run = inst.run("xcrun", args);
    CHECK_EQ(run.proc.exitCode, 1);
    CHECK_EQ(run.proc.out, "");
    CHECK_CONTAINS(run.diagnostics, "cannot find macOS SDK (expected in: " +
                                        inst.sdkPath() + ")");
  }
}

//
// Running a tool
//

TEST("it runs a tool and ends with its exit status") {
  Installation inst;
  const Run ok = inst.run("xcrun", {"sh", "-c", "echo ran"});
  CHECK_EQ(ok.proc.exitCode, 0);
  CHECK_EQ(ok.proc.out, "ran\n");

  const Run status = inst.run("xcrun", {"sh", "-c", "exit 7"});
  CHECK_EQ(status.proc.exitCode, 7);
}

TEST("the arguments of the tool are passed on as they are") {
  Installation inst;
  const Run run = inst.run(
      "xcrun", {"sh", "-c", "printf '%s|' \"$@\"", "sh", "-f", "a b",
                "--show-sdk-path", "", "-sdk"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "-f|a b|--show-sdk-path||-sdk|");
}

TEST("the tool gets the SDK in SDKROOT") {
  Installation inst;
  const Run run = inst.run("xcrun", {"sh", "-c", "echo \"$SDKROOT\""});
  CHECK_EQ(run.proc.out, inst.sdkPath() + "\n");

  const std::string sdk = Installation::dataSDK("MacOSX14.5.sdk");
  const Run chosen = inst.run("xcrun", {"-sdk", sdk, "sh", "-c",
                                        "echo \"$SDKROOT\""});
  CHECK_EQ(chosen.proc.out, sdk + "\n");
}

TEST("the tool does not get OSXCROSS_SDKROOT") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX14.5.sdk");
  const Run run = inst.run(
      "xcrun", {"sh", "-c", "echo \"$SDKROOT ${OSXCROSS_SDKROOT:-unset}\""},
      {"OSXCROSS_SDKROOT=" + sdk});
  CHECK_EQ(run.proc.out, sdk + " unset\n");
}

TEST("a tool of the installation is run") {
  Installation inst;
  REQUIRE(ut::writeFile(inst.binDir() + "/arm64-apple-darwin27.3-ld",
                        "#!/bin/sh\necho \"fake ld: $*\"\nexit 3\n", 0755));
  const Run run = inst.run("xcrun", {"ld", "-v", "x y"});
  CHECK_EQ(run.proc.exitCode, 3);
  CHECK_EQ(run.proc.out, "fake ld: -v x y\n");
}

TEST("a tool that does not exist is an error") {
  Installation inst;
  const Run run = inst.run("xcrun", {"no-such-tool-anywhere", "x"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK_CONTAINS(run.diagnostics,
                 "xcrun: cannot find 'no-such-tool-anywhere' executable");
}

TEST("-l shows the command and runs it") {
  Installation inst;
  const Run run = inst.run("xcrun", {"-l", "sh", "-c", "echo ran"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_CONTAINS(run.proc.out, "/sh -c echo ran\n");
  CHECK_CONTAINS(run.proc.out, "\nran\n");

  const Run log = inst.run("xcrun", {"sh", "-c", "echo ran"}, {"xcrun_log=1"});
  CHECK_CONTAINS(log.proc.out, "/sh -c echo ran\n");
}

TEST("environment variables of Apple's xcrun are reported") {
  Installation inst;
  const Run run = inst.run("xcrun", {"--show-sdk-version"},
                           {"DEVELOPER_DIR=/x", "TOOLCHAINS=y"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "27.3\n");
  CHECK_CONTAINS(run.diagnostics,
                 "xcrun: ignoring environment variable 'DEVELOPER_DIR'");
  CHECK_CONTAINS(run.diagnostics,
                 "xcrun: ignoring environment variable 'TOOLCHAINS'");
  CHECK_NOT_CONTAINS(run.diagnostics, "xcrun_verbose");

  const Run quiet = inst.run("xcrun", {"--show-sdk-version"},
                             {"DEVELOPER_DIR=/x", "xcrun_verbose=1",
                              "OSXCROSS_XCRUN_NO_ENV_WARNING=1"});
  CHECK_EQ(quiet.diagnostics, "");
}

//
// Names of the SDKs: Apple's xcrun finds an SDK in Xcode by its name
//

// Apple's xcrun resolves "macosx15.5" to the SDK with that CanonicalName.
TEST("--sdk macosx27.3 selects the SDK of that name") {
  Installation inst;
  const Run run = inst.run("xcrun", {"--sdk", "macosx27.3", "--show-sdk-path"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.sdkPath() + "\n");
}

TEST("-sdk macosx14.5 finds an installed SDK by its name") {
  Installation inst;
  inst.linkSDK("MacOSX14.5.sdk");
  const Run run = inst.run("xcrun", {"-sdk", "macosx14.5", "--show-sdk-path"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.sdkPath("MacOSX14.5.sdk") + "\n");
}

TEST("xcrun -sdk finds an SDK of the installation by its name") {
  Installation inst;
  inst.linkSDK("MacOSX11.0.sdk");
  inst.linkSDK("MacOSX14.5.sdk");
  const Run run = inst.run("xcrun", {"-sdk", "macosx11.0", "--show-sdk-path"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.sdkPath("MacOSX11.0.sdk") + "\n");
}

// ".internal" is an extension of osxcross: Apple's xcrun rejects
// "macosx15.4.internal" for an SDK whose CanonicalName is macosx15.4 (Command
// Line Tools of macOS 26), but the build of compiler-rt asks for this name.
TEST("the name of an SDK may have no minor version or .internal") {
  Installation inst;
  inst.linkSDK("MacOSX11.0.sdk");
  inst.linkSDK("MacOSX14.5.sdk");

  for (const char *name : {"macosx11", "macosx11.0.internal"}) {
    const Run run = inst.run("xcrun", {"-sdk", name, "--show-sdk-path"});
    CHECK_EQ(run.proc.exitCode, 0);
    CHECK_EQ(run.proc.out, inst.sdkPath("MacOSX11.0.sdk") + "\n");
  }
}

// A name without a minor version means x.0. Apple's xcrun does the same:
// with only the SDK 26.2 of the Command Line Tools of macOS 26 installed,
// "macosx26" cannot be located.
TEST("the name of an SDK without a minor version does not select a later "
     "minor version") {
  Installation inst;
  inst.linkSDK("MacOSX14.5.sdk");
  const Run run = inst.run("xcrun", {"-sdk", "macosx14", "--show-sdk-path"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK_CONTAINS(run.proc.err, "SDK \"macosx14\" cannot be located");
}

TEST("the name of an SDK is looked for only among the MacOSX*.sdk "
     "directories") {
  Installation inst;
  inst.linkSDK("MacOSX14.5.sdk");
  REQUIRE(ut::makeDirs(inst.sdkDir() + "/iPhoneOS17.0.sdk"));
  REQUIRE(ut::makeDirs(inst.sdkDir() + "/MacOSX99.0"));
  REQUIRE(ut::writeFile(inst.sdkDir() + "/MacOSX98.0.sdk", "a file\n"));
  REQUIRE(ut::makeDirs(inst.sdkDir() + "/MacOS.sdk"));

  for (const char *name : {"macosx99.0", "macosx98.0"}) {
    const Run run = inst.run("xcrun", {"-sdk", name, "--show-sdk-path"});
    CHECK_EQ(run.proc.exitCode, 1);
    CHECK_CONTAINS(run.proc.err, std::string("SDK \"") + name +
                                     "\" cannot be located");
  }

  const Run run = inst.run("xcrun", {"-sdk", "macosx14.5", "--show-sdk-path"});
  CHECK_EQ(run.proc.out, inst.sdkPath("MacOSX14.5.sdk") + "\n");
}

TEST("SDKROOT may be the name of an SDK") {
  Installation inst;
  inst.linkSDK("MacOSX14.5.sdk");
  CHECK_EQ(inst.run("xcrun", {"--show-sdk-path"}, {"SDKROOT=macosx14.5"})
               .proc.out,
           inst.sdkPath("MacOSX14.5.sdk") + "\n");

  const Run run = inst.run("xcrun", {"--show-sdk-path"},
                           {"SDKROOT=macosx99.0"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK_CONTAINS(run.proc.err, "SDK \"macosx99.0\" cannot be located");
}

TEST("of two directories for the same SDK the one named after the "
     "version wins") {
  Installation inst;
  inst.removeSDK("MacOSX27.3.sdk");
  inst.linkSDK("MacOSX14.5.sdk", "MacOSX14.1.sdk");
  inst.linkSDK("MacOSX14.5.sdk", "MacOSX14.5.sdk");
  const Run run = inst.run("xcrun", {"-sdk", "macosx14.5", "--show-sdk-path"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.sdkPath("MacOSX14.5.sdk") + "\n");
}

TEST("with only a directory that is named differently it is used") {
  Installation inst;
  inst.removeSDK("MacOSX27.3.sdk");
  inst.linkSDK("MacOSX14.5.sdk", "MacOSX14.1.sdk");
  const Run run = inst.run("xcrun", {"-sdk", "macosx14.5", "--show-sdk-path"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.sdkPath("MacOSX14.1.sdk") + "\n");
}

// MacOSX.sdk sorts before MacOSX14.5.sdk and points to the same SDK, but
// it is not named after the version.
TEST("a directory named after the version wins over MacOSX.sdk") {
  Installation inst;
  inst.removeSDK("MacOSX27.3.sdk");
  inst.linkSDK("MacOSX14.5.sdk", "MacOSX.sdk");
  inst.linkSDK("MacOSX14.5.sdk");
  const Run run = inst.run("xcrun", {"-sdk", "macosx14.5", "--show-sdk-path"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.sdkPath("MacOSX14.5.sdk") + "\n");
}

// SDKs before 11.0 have only SDKSettings.plist. They are found by the
// CanonicalName in it, not by a name made from the version.
TEST("the canonical name of SDKSettings.plist is used") {
  Installation inst;
  inst.makeSDK("MacOSX10.15.sdk");
  REQUIRE(ut::writeFile(
      inst.sdkDir() + "/MacOSX10.15.sdk/SDKSettings.plist",
      "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      "<plist version=\"1.0\"><dict>"
      "<key>Version</key><string>10.15.6</string>"
      "<key>CanonicalName</key><string>macosx10.15.6</string>"
      "</dict></plist>\n"));
  const Run run =
      inst.run("xcrun", {"-sdk", "macosx10.15.6", "--show-sdk-path"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, inst.sdkPath("MacOSX10.15.sdk") + "\n");
}

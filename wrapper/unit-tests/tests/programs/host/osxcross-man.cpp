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

// osxcross-man: starts man with the man pages of the SDK and of the
// installation, and names the pages of GCC after the triple.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"

using namespace harness;

namespace {

// An installation with a man that writes MANPATH and its arguments to
// <work>/man.log. The SDK has the directory usr/share/man if sdkMan is set,
// and the installation has share/man if installMan is set.
struct ManInstallation {
  ManInstallation(bool sdkMan, bool installMan,
                  Flavor flavor = Flavor::LLVM_SDK_27_3)
      : inst(flavor) {
    inst.installTool("osxcross-man");
    work = inst.workDir();
    fakeBin = work + "/fakebin";
    REQUIRE(ut::makeDirs(fakeBin));
    REQUIRE(ut::writeFile(fakeBin + "/man",
                          "#!/bin/sh\necho \"MANPATH=$MANPATH\" > " + work +
                              "/man.log\necho \"ARGS=$*\" >> " + work +
                              "/man.log\nexit ${FAKE_MAN_EXIT:-0}\n",
                          0755));

    // An SDK of our own: the one of data/sdk is shared by all tests.
    const std::string sdk = inst.defaultSDK();
    inst.removeSDK(sdk);
    inst.makeSDK(sdk);

    if (sdkMan)
      REQUIRE(ut::makeDirs(inst.sdkDir() + "/" + sdk + "/usr/share/man"));

    if (installMan)
      REQUIRE(ut::makeDirs(inst.root() + "/share/man"));
  }

  // Runs osxcross-man by the name of the tool in bin, or by the plain name.
  Run run(const std::string &tool, const StringVector &args,
          const StringVector &env = StringVector()) {
    // A log of an earlier run must not be taken for this one.
    ut::removeAll(work + "/man.log");
    StringVector all;
    all.push_back("PATH=" + fakeBin + ":/usr/bin:/bin");
    all.insert(all.end(), env.begin(), env.end());
    return inst.run(tool, args, all);
  }

  std::string log() const {
    std::string content;
    ut::readFile(work + "/man.log", content);
    return content;
  }

  // The arguments that man got in the last run.
  std::string args() const {
    const std::string content = log();
    const size_t start = content.find("ARGS=");

    if (start == std::string::npos)
      return std::string();

    const size_t end = content.find('\n', start);
    return content.substr(start + 5, end - start - 5);
  }

  Installation inst;
  std::string work;
  std::string fakeBin;
};

} // unnamed namespace

TEST("man gets the man pages of the SDK and of the "
     "installation") {
  ManInstallation t(true, true);
  const Run run = t.run("osxcross-man", {"ls"});
  CHECK_EQ(run.proc.exitCode, 0);
  // The directory of the installation comes first, as the last one
  // prepended.
  CHECK_EQ(t.log(), "MANPATH=" + t.inst.binDir() + "/../share/man:" +
                        t.inst.sdkPath() + "/usr/share/man\nARGS=ls\n");
}

TEST("SDKROOT and OSXCROSS_SDKROOT select the SDK of the pages") {
  ManInstallation t(true, false);
  t.inst.makeSDK("MacOSX14.5.sdk");
  REQUIRE(ut::makeDirs(t.inst.sdkDir() + "/MacOSX14.5.sdk/usr/share/man"));
  const std::string other = t.inst.sdkPath("MacOSX14.5.sdk");

  for (const char *variable : {"OSXCROSS_SDKROOT", "SDKROOT"}) {
    ut::Context context(variable);
    const Run run = t.run("osxcross-man", {"ls"},
                          {std::string(variable) + "=" + other});
    CHECK_EQ(run.proc.exitCode, 0);
    CHECK_EQ(t.log(), "MANPATH=" + other + "/usr/share/man\nARGS=ls\n");
  }
}

TEST("a directory that does not exist is left out") {
  ManInstallation t(true, false);
  const Run run = t.run("osxcross-man", {"ls"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(t.log(), "MANPATH=" + t.inst.sdkPath() + "/usr/share/man\n"
                        "ARGS=ls\n");
}

TEST("no man pages is an error") {
  ManInstallation t(false, false);
  const Run run = t.run("osxcross-man", {"ls"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK_CONTAINS(run.proc.err, "cannot find man pages!");
  CHECK_EQ(t.log(), "");
}

TEST("the MANPATH of the caller is dropped") {
  ManInstallation t(true, false);
  const Run run = t.run("osxcross-man", {"ls"}, {"MANPATH=/caller/man"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(t.log(), "MANPATH=" + t.inst.sdkPath() + "/usr/share/man\n"
                        "ARGS=ls\n");
}

TEST("the pages of GCC get the name of the triple") {
  ManInstallation t(true, true);
  const Run run = t.run("osxcross-man", {"gcc", "g++", "cpp", "gcov", "ls"});
  CHECK_EQ(run.proc.exitCode, 0);
  // GCC_TARGET_ARCHS begins with aarch64. Other pages keep their name.
  CHECK_EQ(t.args(), "aarch64-apple-darwin27.3-gcc "
                     "aarch64-apple-darwin27.3-g++ "
                     "aarch64-apple-darwin27.3-cpp "
                     "aarch64-apple-darwin27.3-gcov ls");
}

TEST("the exit status is the one of man") {
  ManInstallation t(true, true);
  const Run run = t.run("osxcross-man", {"ls"}, {"FAKE_MAN_EXIT=7"});
  CHECK_EQ(run.proc.exitCode, 7);
}

TEST("the pages of GCC are those of its default architecture") {
  // They are the same for every architecture, so the name of osxcross-man
  // does not matter: with or without a target, and also for an architecture
  // without GCC, such as arm64e.
  ManInstallation t(true, true);

  for (const char *name :
       {"osxcross-man", "aarch64-apple-darwin27.3-osxcross-man",
        "arm64-apple-darwin27.3-osxcross-man",
        "arm64e-apple-darwin27.3-osxcross-man",
        "x86_64-apple-darwin27.3-osxcross-man",
        "x86_64h-apple-darwin27.3-osxcross-man", "o64-osxcross-man"}) {
    const Run run = t.run(name, {"gcc"});
    CHECK_EQ(run.proc.exitCode, 0);
    CHECK_EQ(t.args(), "aarch64-apple-darwin27.3-gcc");
  }
}

TEST("i386 has the pages of the x86_64 GCC") {
  // With SDK 10.13, GCC_TARGET_ARCHS is "x86_64 i386"; i386 is a multilib of
  // the x86_64 GCC and has no pages of its own.
  ManInstallation t(true, true, Flavor::STABLE_SDK_10_13);

  for (const char *name :
       {"osxcross-man", "i386-apple-darwin17-osxcross-man",
        "x86_64-apple-darwin17-osxcross-man",
        "x86_64h-apple-darwin17-osxcross-man"}) {
    const Run run = t.run(name, {"g++"});
    CHECK_EQ(run.proc.exitCode, 0);
    CHECK_EQ(t.args(), "x86_64-apple-darwin17-g++");
  }
}

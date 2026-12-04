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

// ld of the llvm flavor: the options of Apple's ld64 that it drops or
// translates before it starts ld64.lld, which a fake one stands in for.

#include <algorithm>
#include <string>

#include "framework/harness.h"
#include "framework/test.h"

using namespace harness;

namespace {

// An installation whose ld64.lld writes its arguments to <work>/ld.log, one
// line for each argument.
struct LdInstallation {
  LdInstallation() {
    inst.installTool("ld");
    fakeBin = inst.workDir() + "/fakebin";
    REQUIRE(ut::makeDirs(fakeBin));
    REQUIRE(ut::writeFile(
        fakeBin + "/ld64.lld",
        "#!/bin/sh\nfor a in \"$@\"; do echo \"$a\"; done > " +
            inst.workDir() + "/ld.log\n",
        0755));
  }

  Run run(const StringVector &args,
          const StringVector &env = StringVector()) {
    StringVector all;
    all.push_back("PATH=" + fakeBin + ":/usr/bin:/bin");
    all.insert(all.end(), env.begin(), env.end());
    return inst.run("ld", args, all);
  }

  StringVector arguments() const {
    std::string content;
    ut::readFile(inst.workDir() + "/ld.log", content);
    return ut::splitLines(content);
  }

  size_t count(const std::string &arg) const {
    const StringVector args = arguments();
    return std::count(args.begin(), args.end(), arg);
  }

  bool has(const std::string &arg) const {
    for (const std::string &a : arguments()) {
      if (a == arg)
        return true;
    }

    return false;
  }

  Installation inst;
  std::string fakeBin;
};

} // unnamed namespace

TEST("other options of ld64 go to ld64.lld as they are") {
  LdInstallation t;
  const Run run = t.run({"-arch", "arm64", "-dead_strip",
                         "-headerpad_max_install_names", "a.o", "-o",
                         "a.out"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK(t.has("-dead_strip"));
  CHECK(t.has("-headerpad_max_install_names"));
}

TEST("-ld_classic, -ld_new and -no_compact_unwind are dropped") {
  LdInstallation t;

  for (const char *option : {"-ld_classic", "-ld_new", "-no_compact_unwind"}) {
    const Run run = t.run({"-arch", "arm64", option, "-dead_strip", "a.o",
                           "-o", "a.out"});
    CHECK_EQ(run.proc.exitCode, 0);
    CHECK(!t.has(option));
    CHECK(t.has("-dead_strip"));
    CHECK(t.has("a.o"));
  }
}

TEST("the platform version is added") {
  LdInstallation t;
  const Run run = t.run({"-arch", "arm64", "a.o", "-o", "a.out"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK(t.has("-platform_version"));
  CHECK(t.has("-syslibroot"));
}

namespace {

// The three arguments after -platform_version, "macos 12.0 27.3".
std::string platformTuple(const LdInstallation &t) {
  const StringVector args = t.arguments();

  for (size_t i = 0; i + 3 < args.size(); ++i) {
    if (args[i] == "-platform_version")
      return args[i + 1] + " " + args[i + 2] + " " + args[i + 3];
  }

  return "";
}

} // unnamed namespace

TEST("the default platform tuple is the default deployment target and "
     "the SDK") {
  LdInstallation t;
  const Run run = t.run({"-arch", "x86_64", "a.o", "-o", "a.out"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(platformTuple(t), "macos 12.0 27.3");
}

TEST("-macos_version_min and -sdk_version make the platform tuple") {
  LdInstallation t;
  const Run run = t.run({"-arch", "x86_64", "-macos_version_min", "10.15",
                         "-sdk_version", "11.0", "a.o"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(platformTuple(t), "macos 10.15 11.0");
  CHECK(!t.has("-macos_version_min"));
  CHECK(!t.has("-sdk_version"));
  CHECK(t.has("a.o"));
}

TEST("-macosx_version_min is the same option") {
  LdInstallation t;
  const Run run = t.run({"-arch", "x86_64", "-macosx_version_min", "10.14",
                         "a.o"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(platformTuple(t), "macos 10.14 27.3");
  CHECK(!t.has("-macosx_version_min"));
}

TEST("a missing value of -macos_version_min goes to ld64.lld") {
  LdInstallation t;
  const Run run = t.run({"-arch", "x86_64", "a.o", "-macos_version_min"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK(t.has("-macos_version_min"));
  CHECK_EQ(platformTuple(t), "macos 12.0 27.3");
}

TEST("MACOSX_DEPLOYMENT_TARGET gives the deployment target, "
     "-macos_version_min beats it") {
  {
    LdInstallation t;
    const Run run = t.run({"-arch", "x86_64", "a.o"},
                          {"MACOSX_DEPLOYMENT_TARGET=11.3"});
    CHECK_EQ(run.proc.exitCode, 0);
    CHECK_EQ(platformTuple(t), "macos 11.3 27.3");
  }
  {
    LdInstallation t;
    const Run run = t.run({"-arch", "x86_64", "-macos_version_min", "10.15",
                           "a.o"},
                          {"MACOSX_DEPLOYMENT_TARGET=11.3"});
    CHECK_EQ(run.proc.exitCode, 0);
    CHECK_EQ(platformTuple(t), "macos 10.15 27.3");
  }
}

TEST("an invalid MACOSX_DEPLOYMENT_TARGET counts as not set") {
  for (const char *value : {"", "banana"}) {
    LdInstallation t;
    const Run run = t.run({"-arch", "x86_64", "a.o"},
                          {std::string("MACOSX_DEPLOYMENT_TARGET=") + value});
    CHECK_EQ(run.proc.exitCode, 0);
    CHECK_EQ(platformTuple(t), "macos 12.0 27.3");
  }
}

TEST("the -syslibroot of the caller gives the SDK version") {
  LdInstallation t;
  const std::string sdk = Installation::dataSDK("MacOSX11.0.sdk");
  const Run run = t.run({"-arch", "x86_64", "-syslibroot", sdk, "a.o"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(platformTuple(t), "macos 12.0 11.0");
  CHECK(t.has(sdk));
  CHECK_EQ(t.count("-syslibroot"), 1);
}

TEST("a -syslibroot that does not exist is left to ld64.lld") {
  LdInstallation t;
  const Run run = t.run({"-arch", "x86_64", "-syslibroot", "/nonexistent/sdk",
                         "a.o"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK(t.has("/nonexistent/sdk"));
  CHECK_EQ(platformTuple(t), "macos 12.0 12.0");
}

TEST("a platform tuple of the caller is not doubled") {
  LdInstallation t;
  const Run run = t.run({"-arch", "arm64", "-platform_version", "macos",
                         "13.0", "14.0", "-macos_version_min", "10.15",
                         "a.o"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(t.count("-platform_version"), 1);
  CHECK_EQ(platformTuple(t), "macos 13.0 14.0");
}

TEST("-v alone prints a version like Apple's ld and starts nothing") {
  LdInstallation t;
  const Run run = t.run({"-v"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK(run.proc.out.find("@(#)PROGRAM:ld  PROJECT:ld64-") == 0);
  CHECK(t.arguments().empty());
}

TEST("-v with other arguments prints the version and links") {
  LdInstallation t;
  const Run run = t.run({"-v", "-arch", "arm64", "a.o"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK(run.proc.out.find("PROJECT:ld64-") != std::string::npos);
  CHECK(!t.has("-v"));
  CHECK(t.has("a.o"));
}

TEST("no SDK is an error without -syslibroot") {
  LdInstallation t;
  t.inst.removeSDK("MacOSX27.3.sdk");
  const Run run = t.run({"-arch", "arm64", "a.o"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK(t.arguments().empty());
}

TEST("the stable flavor refuses to be an ld64 wrapper") {
  Installation inst(Flavor::STABLE_SDK_27_3);
  inst.installTool("ld");
  const Run run = inst.run("ld", {"-arch", "arm64", "a.o"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK(run.proc.err.find("only intended to be used with the OSXCross "
                          "build flavor LLVM") != std::string::npos);
}

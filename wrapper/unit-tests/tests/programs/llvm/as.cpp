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

// as of the llvm flavor turns Darwin as(1) arguments into a call of the Clang
// of the installation. A fake Clang stands in for it here.

#include <string>

#include <signal.h>

#include "framework/harness.h"
#include "framework/test.h"

using namespace harness;

namespace {

// An installation whose <triple>-clang writes its arguments to <work>/as.log,
// one line for each argument.
struct AsInstallation {
  explicit AsInstallation(Flavor flavor = Flavor::LLVM_SDK_27_3)
      : inst(flavor) {
    inst.installTool("as");
    work = inst.workDir();

    for (const char *arch : {"arm64", "x86_64"}) {
      const std::string clang =
          inst.binDir() + "/" + arch + "-apple-darwin27.3-clang";
      REQUIRE(ut::writeFile(clang,
                            "#!/bin/sh\n"
                            "for a in \"$@\"; do\n"
                            "  case \"$a\" in\n"
                            "    @*)\n"
                            "      if [ -f \"${a#@}\" ]; then\n"
                            "        tr -d '\"' < \"${a#@}\"\n"
                            "      else\n"
                            "        echo \"$a\"\n"
                            "      fi ;;\n"
                            "    *) echo \"$a\" ;;\n"
                            "  esac\n"
                            "done > " + work + "/as.log\n"
                            // The shell becomes /bin/kill, not the builtin:
                            // some shells end with the status 128 + the
                            // number of the signal by themselves.
                            "[ -z \"$FAKE_CLANG_SIGNAL\" ] || "
                            "exec /bin/kill -$FAKE_CLANG_SIGNAL $$\n"
                            "exit ${FAKE_CLANG_EXIT:-0}\n",
                            0755));
    }
  }

  Run run(const StringVector &args, const StringVector &env = StringVector()) {
    return inst.run("as", args, env);
  }

  StringVector arguments() const {
    std::string content;
    ut::readFile(work + "/as.log", content);
    return ut::splitLines(content);
  }

  bool has(const std::string &arg) const {
    for (const std::string &a : arguments()) {
      if (a == arg)
        return true;
    }

    return false;
  }

  // The argument after the first one that is arg; "" if there is none.
  std::string after(const std::string &arg) const {
    const StringVector args = arguments();

    for (size_t i = 0; i + 1 < args.size(); ++i) {
      if (args[i] == arg)
        return args[i + 1];
    }

    return "";
  }

  Installation inst;
  std::string work;
};

} // unnamed namespace

TEST("the input file goes to Clang as assembler source") {
  AsInstallation t;
  const Run run = t.run({"a.s", "-o", "a.o"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(t.after("-x"), "assembler");
  CHECK(t.has("a.s"));
  CHECK_EQ(t.after("-o"), "a.o");
  CHECK(t.has("-c"));
  CHECK(t.has("-integrated-as"));
  CHECK(t.has("-Wno-unused-command-line-argument"));
  CHECK(!t.has("-"));
}

TEST("without an input file Clang reads standard input") {
  AsInstallation t;
  const Run run = t.run({"-o", "a.o"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK(t.has("-"));
}

TEST("-- stands for standard input") {
  AsInstallation t;
  const Run run = t.run({"--", "-o", "a.o"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK(t.has("-"));
  CHECK(!t.has("--"));
}

TEST("without -o the output is a.out, like Apple's as") {
  AsInstallation t;
  const Run run = t.run({"a.s"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(t.after("-o"), "a.out");
}

TEST("-Q, -q and -V are dropped") {
  AsInstallation t;
  const Run run = t.run({"-Q", "-q", "-V", "a.s", "-o", "a.o"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK(!t.has("-Q"));
  CHECK(!t.has("-q"));
  CHECK(!t.has("-V"));
  CHECK(t.has("a.s"));
}

TEST("-I and -arch keep their value, whatever it looks like") {
  AsInstallation t;
  const Run run = t.run({"-I", "-q", "-arch", "x86_64", "a.s", "-o", "a.o"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(t.after("-I"), "-q");
  CHECK_EQ(t.after("-arch"), "x86_64");
}

TEST("-o with a value that starts with a dash is still the output") {
  AsInstallation t;
  const Run run = t.run({"a.s", "-o", "-weird.o"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(t.after("-o"), "-weird.o");
  CHECK(!t.has("a.out"));
}

TEST("OSXCROSS_AS_TARGET_VERSION gives the deployment target") {
  AsInstallation t;
  const Run run = t.run({"a.s"}, {"OSXCROSS_AS_TARGET_VERSION=11.3"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK(t.has("-mmacos-version-min=11.3"));
}

TEST("without OSXCROSS_AS_TARGET_VERSION there is no deployment target") {
  AsInstallation t;
  const Run run = t.run({"a.s"});
  CHECK_EQ(run.proc.exitCode, 0);

  for (const std::string &arg : t.arguments())
    CHECK(arg.find("-mmacos-version-min") == std::string::npos);
}

TEST("the exit status is the one of Clang") {
  AsInstallation t;
  const Run run = t.run({"a.s"}, {"FAKE_CLANG_EXIT=3"});
  CHECK_EQ(run.proc.exitCode, 3);
}

TEST("a Clang that a signal ends ends the wrapper with that signal") {
  AsInstallation t;
  const std::string rsp = t.work + "/as.rsp";
  REQUIRE(ut::writeFile(rsp, "a.s -o a.o\n"));

  // With a response file the wrapper starts Clang as a child process.
  for (const char *signal : {"TERM", "SEGV"}) {
    const Run run = t.run({"@" + rsp}, {std::string("FAKE_CLANG_SIGNAL=") +
                                        signal});
    CHECK_EQ(run.proc.termSignal,
             std::string(signal) == "TERM" ? SIGTERM : SIGSEGV);
  }
}

TEST("options in a response file are read") {
  AsInstallation t;
  const std::string rsp = t.work + "/as.rsp";
  REQUIRE(ut::writeFile(rsp, "-Q a.s -o out.o\n"));
  const Run run = t.run({"@" + rsp});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK(t.has("a.s"));
  CHECK_EQ(t.after("-o"), "out.o");
  CHECK(!t.has("-Q"));
}

TEST("a response file that does not exist stays an argument") {
  AsInstallation t;
  const std::string missing = "@" + t.work + "/missing.rsp";
  const Run run = t.run({missing, "a.s"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK(t.has(missing));
  CHECK(t.has("a.s"));
}

TEST("SDKROOT selects the SDK for the child processes") {
  AsInstallation t;
  const Run run = t.run({"a.s"}, {"SDKROOT=" + Installation::dataSDK(
                                                   "MacOSX11.0.sdk")});
  CHECK_EQ(run.proc.exitCode, 0);
}

TEST("an SDKROOT that is no SDK is an error") {
  AsInstallation t;
  const Run run = t.run({"a.s"}, {"SDKROOT=/nonexistent/sdk"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK(t.arguments().empty());
}

TEST("the stable flavor refuses to be an as wrapper") {
  AsInstallation t(Flavor::STABLE_SDK_27_3);
  const Run run = t.run({"a.s"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK(run.proc.err.find("only intended to be used with the OSXCross "
                          "build flavor LLVM") != std::string::npos);
  CHECK(t.arguments().empty());
}

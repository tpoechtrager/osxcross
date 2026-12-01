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

// tools::process: getProgramOutput(), which starts a child process and reads
// its output, status reporting, and execProgramWithCallbacks(), which also
// passes signals on.

#include <csignal>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include "framework/files.h"
#include "framework/process.h"
#include "framework/test.h"
#include "tools/process.h"
#include "tools/tools.h"

using namespace tools::process;

TEST("getProgramOutput returns what the program wrote") {
  const std::string program = ut::writeScript(
      "out.sh", "echo \"one $1\"\necho two\necho err >&2\n");
  std::string output = "old";
  CHECK(getProgramOutput({program, "x"}, output));
  CHECK_EQ(output, "one x\ntwo\n");
}

TEST("getProgramOutput reads more than a buffer") {
  const std::string program = ut::writeScript(
      "big.sh", "i=0\nwhile [ $i -lt 3000 ]; do echo 0123456789abcdef; "
                "i=$((i + 1)); done\n");
  std::string output;
  CHECK(getProgramOutput({program}, output));
  CHECK_EQ(output.size(), 3000u * 17);
}

TEST("getProgramOutput is false for a failing program but keeps "
     "the output") {
  const std::string program =
      ut::writeScript("fail.sh", "echo partial\nexit 2\n");
  std::string output;
  CHECK(!getProgramOutput({program}, output));
  CHECK_EQ(output, "partial\n");
}

TEST("getProgramOutput is false for a program killed by a signal") {
  const std::string program = ut::writeScript("kill.sh", "kill -KILL $$\n");
  std::string output;
  CHECK(!getProgramOutput({program}, output));
}

TEST("getProgramOutput is false for a missing program and for no "
     "arguments") {
  std::string output = "old";
  CHECK(!getProgramOutput({ut::tmpDir() + "/missing"}, output));
  CHECK_EQ(output, "");
  output = "old";
  CHECK(!getProgramOutput({}, output));
  CHECK_EQ(output, "");
}

TEST("getProgramOutput gives the program no standard input") {
  const std::string program = ut::writeScript("cat.sh", "cat\necho done\n");
  std::string output;
  CHECK(getProgramOutput({program}, output));
  CHECK_EQ(output, "done\n");
}

TEST("getProgramOutput redirects stdin and stderr") {
  if (ut::isSubRun()) {
    std::string output;
    CHECK(getProgramOutput({"/bin/sh", "-c",
                            "read unused && exit 8; "
                            "printf 'output'; echo child stderr >&2"}, output));
    CHECK_EQ(output, "output");
    return;
  }

  const auto result = ut::runThisTestInNewProcess(
      {}, "this must not reach the subprocess\n");
  CHECK_EQ(result.exitCode, 0);
  CHECK_CONTAINS(result.out, "passed 1, failed 0");
  CHECK_NOT_CONTAINS(result.err, "child stderr");
}

TEST("getProgramOutput preserves an inherited SIGCHLD handler") {
  EXPECT_EXIT(0, "") {
    REQUIRE(signal(SIGCHLD, SIG_IGN) != SIG_ERR);
    std::string output;
    CHECK(getProgramOutput({"/bin/sh", "-c", "printf retained"}, output));
    CHECK_EQ(output, "retained");
    CHECK(signal(SIGCHLD, SIG_DFL) == SIG_IGN);
  };
}

TEST("getProgramOutput cannot capture when descriptors run out") {
  const std::string program = ut::writeScript("true", "exit 0\n");

  EXPECT_EXIT(0, "") {
    const struct rlimit limit = {3, 3};
    REQUIRE(setrlimit(RLIMIT_NOFILE, &limit) == 0);
    std::string output = "stale";
    CHECK(!getProgramOutput({program}, output));
    CHECK_EQ(output, "");
  };
}

TEST("execProgram reports a missing executable") {
  ut::CaptureStderr err;
  const std::string path = ut::tmpDir() + "/missing";

  CHECK_EQ(execProgram(path, {"argv0"}), 1);
  CHECK_CONTAINS(err.str(), "cannot execute '" + path + "'");
}

TEST("prepare can change argv and cleanup sees program completion") {
  EXPECT_EXIT(7, "started: argument containing spaces\ncleaned") {
    execProgramWithCallbacks(
        "/bin/sh", {"custom-name", "-c", "echo started: \"$1\" >&2; exit 7",
                    "arg0"},
        [](std::vector<std::string> &args) {
          args.push_back("argument containing spaces");
          return true;
        },
        [] { std::cerr << "cleaned\n"; });
    FAIL("execProgramWithCallbacks returned after launching");
  };
}

TEST("cleanup is skipped when prepare fails") {
  const std::string program = ut::writeScript("true", "exit 0\n");
  bool cleaned = false;

  CHECK_EQ(execProgramWithCallbacks(
      program, {"true"}, [](std::vector<std::string> &) { return false; },
      [&] { cleaned = true; }), 1);
  CHECK(!cleaned);
}

TEST("cleanup runs when the executable cannot be started") {
  ut::CaptureStderr err;
  bool cleaned = false;
  const std::string path = ut::tmpDir() + "/missing";

  CHECK_EQ(execProgramWithCallbacks(path, {"argv0"}, nullptr,
                                    [&] { cleaned = true; }), 1);
  CHECK(cleaned);
  CHECK_CONTAINS(err.str(), "cannot execute '" + path + "'");
}

TEST("cleanup runs when the process cannot create its error pipe") {
#if (defined(__APPLE__) || defined(__FreeBSD__)) && defined(__has_feature)
#if __has_feature(undefined_behavior_sanitizer)
  SKIP("UBSan needs free descriptors for libc++ vptr checks on this host");
#endif
#endif
  const std::string program = ut::writeScript("true", "exit 0\n");

  EXPECT_EXIT(0, "cannot execute '" + program + "'") {
    const struct rlimit limit = {3, 3};
    REQUIRE(setrlimit(RLIMIT_NOFILE, &limit) == 0);
    bool cleaned = false;
    CHECK_EQ(execProgramWithCallbacks(program, {"true"}, nullptr,
                                      [&] { cleaned = true; }), 1);
    CHECK(cleaned);
  };
}

TEST("cleanup finishes before a pending signal ends the wrapper") {
  if (ut::isSubRun()) {
    execProgramWithCallbacks("/bin/sh", {"sh", "-c", ":"}, nullptr, [] {
      std::raise(SIGTERM);
      std::cerr << "cleanup finished\n";
    });
    FAIL("execProgramWithCallbacks returned after launching");
  }

  const auto result = ut::runThisTestInNewProcess();
  CHECK_EQ(result.termSignal, SIGTERM);
  CHECK_CONTAINS(result.err, "cleanup finished\n");
}

TEST("execProgramWithCallbacks passes SIGTERM on to the program") {
  const std::string mark = ut::tmpDir() + "/forwarded";
  // The program sends SIGTERM to its parent, which must pass it back.
  const std::string program = ut::writeScript(
      "prog.sh",
      "trap 'echo forwarded > \"" + mark + "\"; exit 5' TERM\n"
      "kill -TERM $PPID\n"
      "i=0\n"
      "while [ $i -lt 100 ]; do sleep 0.05; i=$((i + 1)); done\n"
      "exit 6\n");
  EXPECT_EXIT(5, "") {
    execProgramWithCallbacks(program, {"prog"});
  };
  CHECK(tools::fileExists(mark));
}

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

// The test framework itself: the helpers that the other tests rely on.

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include "framework/files.h"
#include "framework/harness.h"
#include "framework/process.h"
#include "framework/report.h"
#include "framework/runner.h"
#include "framework/scheduler.h"
#include "framework/test.h"

extern char **environ;

TEST("quote escapes what cannot be seen") {
  CHECK_EQ(ut::quote("abc"), "\"abc\"");
  CHECK_EQ(ut::quote("a\"b\\c"), "\"a\\\"b\\\\c\"");
  CHECK_EQ(ut::quote("a\nb\tc\r"), "\"a\\nb\\tc\\r\"");
  CHECK_EQ(ut::quote(std::string("a\0b", 3)), "\"a\\x00b\"");
  CHECK_EQ(ut::quote("\x7f\xc3\xa4"), "\"\\x7f\\xc3\\xa4\"");
}

TEST("the fixture quoting of quoteBytes") {
  CHECK_EQ(ut::quoteBytes("abc"), "\"abc\"");
  CHECK_EQ(ut::quoteBytes("a\"b\\c"), "\"a\\x22b\\x5cc\"");
  CHECK_EQ(ut::quoteBytes(std::string("\n\0\x7f\xc3", 4)),
           "\"\\x0a\\x00\\x7f\\xc3\"");
}

TEST("CHECK_EQ compares numbers of different signedness") {
  CHECK_EQ(-1, -1L);
  CHECK_NE(-1, static_cast<unsigned>(-1));
  CHECK_EQ(3u, 3);
  CHECK_EQ(static_cast<size_t>(5), 5);
  CHECK_NE(static_cast<size_t>(5), -5);
}

TEST("CHECK_EQ compares strings by content") {
  const std::string text = "abc";
  const char *pointer = "abc";
  char array[] = "abc";
  CHECK_EQ(text, "abc");
  CHECK_EQ("abc", text);
  CHECK_EQ(pointer, "abc");
  CHECK_EQ(array, pointer);
  CHECK_NE(pointer, "abd");
  CHECK_NE(pointer, static_cast<const char *>(nullptr));
}

TEST("temporary directory exists and is empty") {
  const std::string dir = ut::tmpDir();
  CHECK(!dir.empty());
  CHECK(ut::pathExists(dir));
  CHECK_EQ(ut::tmpDir(), dir);
  CHECK(access(dir.c_str(), W_OK) == 0);

  DIR *handle = opendir(dir.c_str());
  REQUIRE(handle);
  size_t entries = 0;

  while (const dirent *entry = readdir(handle)) {
    if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, ".."))
      ++entries;
  }

  closedir(handle);
  CHECK_EQ(entries, 0);
}

TEST("the source directory is the one of the unit tests") {
  const std::string dir = ut::sourceDir();
  CHECK(ut::pathExists(dir + "/run.sh"));
  CHECK(ut::pathExists(dir + "/../src/main.cpp"));
}

TEST("file helpers") {
  const std::string file = ut::tmpDir() + "/a/b/c.txt";
  CHECK(ut::writeFile(file, std::string("x\0y", 3)));

  std::string content;
  CHECK(ut::readFile(file, content));
  CHECK_EQ(content, std::string("x\0y", 3));
  CHECK(!ut::readFile(ut::tmpDir() + "/missing", content));

  CHECK(ut::makeSymlink("c.txt", ut::tmpDir() + "/a/b/link"));
  CHECK(ut::readFile(ut::tmpDir() + "/a/b/link", content));

  ut::removeAll(ut::tmpDir() + "/a");
  CHECK(!ut::pathExists(ut::tmpDir() + "/a"));
}

TEST("splitLines") {
  CHECK_EQ(ut::splitLines("").size(), 0);
  CHECK_EQ(ut::splitLines("a").size(), 1);
  CHECK_EQ(ut::splitLines("a\n").size(), 1);
  CHECK_EQ(ut::splitLines("a\n\nb").size(), 3);
  CHECK_EQ(ut::splitLines("a\n\nb")[1], "");
}

TEST("runProcess captures output, status and environment") {
  const ut::RunResult r = ut::runProcess(
      {"sh", "-c", "echo out; echo err >&2; echo \"$FOO\"; exit 3"},
      {"PATH=/usr/bin:/bin", "FOO=bar"});
  CHECK_EQ(r.exitCode, 3);
  CHECK_EQ(r.termSignal, 0);
  CHECK(!r.timedOut);
  CHECK_EQ(r.out, "out\nbar\n");
  CHECK_EQ(r.err, "err\n");
}

TEST("runProcess gives the process nothing but env") {
  const ut::RunResult r =
      ut::runProcess({"/usr/bin/env"}, {"ONLY=this"});
  CHECK_EQ(r.out, "ONLY=this\n");
}

TEST("runProcess writes stdin") {
  const ut::RunResult r =
      ut::runProcess({"cat"}, {"PATH=/usr/bin:/bin"}, "hello\n");
  CHECK_EQ(r.out, "hello\n");
}

TEST("runProcess handles large output on both pipes") {
  const ut::RunResult r = ut::runProcess(
      {"sh", "-c", "dd if=/dev/zero bs=300000 count=1 2>/dev/null; "
                   "dd if=/dev/zero bs=300000 count=1 >&2 2>/dev/null"},
      {"PATH=/usr/bin:/bin"});
  CHECK_EQ(r.exitCode, 0);
  CHECK_EQ(r.out.size(), 300000);
  CHECK_EQ(r.err.size(), 300000);
}

TEST("runProcess reports a signal") {
  const ut::RunResult r =
      ut::runProcess({"/bin/sh", "-c", "exec /bin/kill -TERM $$"}, {});
  CHECK_EQ(r.exitCode, -1);
  CHECK_EQ(r.termSignal, SIGTERM);
}

TEST("runProcess starts a program with the default action of SIGPIPE") {
  const ut::RunResult r =
      ut::runProcess({"/bin/sh", "-c", "kill -PIPE $$; exit 42"}, {});
  CHECK_EQ(r.exitCode, -1);
  CHECK_EQ(r.termSignal, SIGPIPE);
}

TEST("runProcess times out after the child closes its output") {
  const ut::RunResult r = ut::runProcess(
      {"sh", "-c", "exec 1>&- 2>&-; exec sleep 1"}, {"PATH=/usr/bin:/bin"},
      "", "", 0.05);
  CHECK(r.timedOut);
  CHECK_EQ(r.exitCode, -1);
  CHECK_EQ(r.termSignal, SIGKILL);
}

TEST("runProcess works in a directory") {
  char *resolved = realpath(ut::tmpDir().c_str(), nullptr);
  REQUIRE(resolved);
  const std::string dir = resolved;
  free(resolved);
  const ut::RunResult r = ut::runProcess({"pwd", "-P"}, {"PATH=/usr/bin:/bin"},
                                         "", ut::tmpDir());
  CHECK_EQ(r.exitCode, 0);
  CHECK_EQ(r.out, dir + "\n");
}

TEST("runProcess of a missing program") {
  const ut::RunResult r =
      ut::runProcess({"/nonexistent/program"}, {"PATH=/usr/bin"});
  CHECK_EQ(r.exitCode, 127);
  CHECK_CONTAINS(r.startError, "cannot execute '/nonexistent/program'");
  CHECK_EQ(ut::runProcess({"sh", "-c", "exit 3"}, {"PATH=/usr/bin:/bin"})
               .startError, "");
}

TEST("runProcess without a program has a start error") {
  const ut::RunResult r = ut::runProcess({}, {});
  CHECK_EQ(r.exitCode, -1);
  CHECK_NE(r.startError, "");
}

TEST("runProcess reports a directory that does not exist") {
  const ut::RunResult r = ut::runProcess(
      {"true"}, {"PATH=/usr/bin:/bin"}, "", ut::tmpDir() + "/missing");
  CHECK_EQ(r.exitCode, 126);
  CHECK_NE(r.startError, "");
}

TEST("EXPECT_EXIT checks code and stderr") {
  EXPECT_EXIT(3, "problem") {
    std::cerr << "a problem\n";
    exit(3);
  };

  EXPECT_EXIT(0, "") {
  };
}

TEST("EXPECT_EXIT discards the standard output of the block") {
  const std::string path = ut::tmpDir() + "/out";
  const std::string output = "this goes nowhere\n";
  EXPECT_EXIT(0, "") {
    std::cout << output << std::flush;
    CHECK(ut::writeFile(path, "done"));
  };
  CHECK(ut::pathExists(path));
}

TEST("EXPECT_EXIT reports a failed REQUIRE and its expression") {
  if (ut::isSubRun()) {
    EXPECT_EXIT(0, "") {
      REQUIRE(1 + 1 == 3);
    };
    return;
  }

  const ut::RunResult result = ut::runThisTestInNewProcess();
  CHECK_EQ(result.exitCode, 1);
  CHECK_CONTAINS(result.out, "a check in the block failed");
  CHECK_CONTAINS(result.out, "REQUIRE(1 + 1 == 3)");
}

TEST("EXPECT_EXIT reports the message of FAIL") {
  if (ut::isSubRun()) {
    EXPECT_EXIT(7, "") {
      FAIL("the message of the block");
    };
    return;
  }

  const ut::RunResult result = ut::runThisTestInNewProcess();
  CHECK_EQ(result.exitCode, 1);
  CHECK_CONTAINS(result.out, "the message of the block");
}

TEST("EXPECT_EXIT reports a failed check of a block that calls exit") {
  if (ut::isSubRun()) {
    EXPECT_EXIT(0, "") {
      CHECK(1 == 2);
      exit(0);
    };
    return;
  }

  const ut::RunResult result = ut::runThisTestInNewProcess();
  CHECK_EQ(result.exitCode, 1);
  CHECK_CONTAINS(result.out, "CHECK(1 == 2)");
}

TEST("SKIP in EXPECT_EXIT skips the test") {
  if (ut::isSubRun()) {
    EXPECT_EXIT(0, "") {
      SKIP("no data for the block");
    };
    FAIL("the test was not skipped");
  }

  const ut::RunResult result = ut::runThisTestInNewProcess();
  CHECK_EQ(result.exitCode, 0);
  CHECK_CONTAINS(result.out, "no data for the block");
  CHECK_CONTAINS(result.out, "skipped 1");
}

TEST("EXPECT_EXIT may exit with the codes 97 and 98") {
  EXPECT_EXIT(97, "") {
    exit(97);
  };
  EXPECT_EXIT(98, "") {
    exit(98);
  };
}

TEST("EXPECT_EXIT reports a wrong exit code") {
  if (ut::isSubRun()) {
    EXPECT_EXIT(1, "") {
      exit(2);
    };
    return;
  }

  const ut::RunResult result = ut::runThisTestInNewProcess();
  CHECK_EQ(result.exitCode, 1);
  CHECK_CONTAINS(result.out, "exit code 2, expected 1");
}

TEST("EXPECT_EXIT reports missing text in stderr") {
  if (ut::isSubRun()) {
    EXPECT_EXIT(0, "needle") {
      std::cerr << "hay\n";
    };
    return;
  }

  const ut::RunResult result = ut::runThisTestInNewProcess();
  CHECK_EQ(result.exitCode, 1);
  CHECK_CONTAINS(result.out, "stderr does not contain \"needle\"");
}

TEST("EXPECT_EXIT reports a signal") {
  if (ut::isSubRun()) {
    EXPECT_EXIT(0, "") {
      raise(SIGTERM);
    };
    return;
  }

  const ut::RunResult result = ut::runThisTestInNewProcess();
  CHECK_EQ(result.exitCode, 1);
  CHECK_CONTAINS(result.out, "ended by signal " + std::to_string(SIGTERM));
}

TEST("EXPECT_EXIT reports a block that does not end") {
  if (ut::isSubRun()) {
    EXPECT_EXIT(0, "") {
      sleep(60);
    };
    return;
  }

  const ut::RunResult result =
      ut::runThisTestInNewProcess({"UT_TIMEOUT_FACTOR=0.05"});
  CHECK_EQ(result.exitCode, 1);
  CHECK_CONTAINS(result.out, "the block timed out");
}

TEST("ScopedEnv sets, removes and restores a variable") {
  ut::ScopedEnv keep("UT_SELF_TEST_VALUE", "outer");

  {
    ut::ScopedEnv set("UT_SELF_TEST_VALUE", "inner");
    CHECK_EQ(getenv("UT_SELF_TEST_VALUE"), "inner");

    {
      ut::ScopedEnv remove("UT_SELF_TEST_VALUE", nullptr);
      CHECK(!getenv("UT_SELF_TEST_VALUE"));
    }

    CHECK_EQ(getenv("UT_SELF_TEST_VALUE"), "inner");
  }

  CHECK_EQ(getenv("UT_SELF_TEST_VALUE"), "outer");

  {
    ut::ScopedEnv unset("UT_SELF_TEST_OTHER", "x");
  }

  CHECK(!getenv("UT_SELF_TEST_OTHER"));
}

TEST("ScopedCwd changes the directory and changes back") {
  char before[4096];
  REQUIRE(getcwd(before, sizeof(before)));

  {
    ut::ScopedCwd cwd(ut::tmpDir());
    char inside[4096];
    REQUIRE(getcwd(inside, sizeof(inside)));
    CHECK_NE(std::string(inside), std::string(before));
  }

  char after[4096];
  REQUIRE(getcwd(after, sizeof(after)));
  CHECK_EQ(std::string(after), std::string(before));
}

TEST("CaptureStderr and CaptureStdout take the output of the stream") {
  ut::CaptureStderr err;
  ut::CaptureStdout out;
  std::cerr << "to stderr";
  std::cout << "to stdout";
  CHECK_EQ(err.str(), "to stderr");
  CHECK_EQ(out.str(), "to stdout");
}

TEST("countOf counts without overlap") {
  CHECK_EQ(ut::countOf("aaaa", "aa"), 2);
  CHECK_EQ(ut::countOf("abc", "d"), 0);
  CHECK_EQ(ut::countOf("abc", ""), 0);
  CHECK_EQ(ut::countOf("a-b-c", "-"), 2);
}

TEST("toText shows characters, enums and vectors") {
  enum Number { ONE = 1 };
  CHECK_EQ(ut::toText('x'), "'x'");
  CHECK_EQ(ut::toText('\''), "'\\''");
  CHECK_EQ(ut::toText('"'), "'\"'");
  CHECK_EQ(ut::toText('\n'), "'\\n'");
  CHECK_EQ(ut::toText(ONE), "1");
  CHECK_EQ(ut::toText(std::vector<std::string>{"a", "b"}), "[\"a\", \"b\"]");
  CHECK_EQ(ut::toText(true), "true");
  CHECK_EQ(ut::toText(static_cast<const char *>(nullptr)), "(null)");
}

namespace {

// A type for the test of a toText() of its own.
struct Point {
  int x;
  int y;
};

bool operator==(const Point &a, const Point &b) {
  return a.x == b.x && a.y == b.y;
}

// Found by argument-dependent lookup, as the one for OSVersion is.
std::string toText(const Point &point) {
  return std::to_string(point.x) + "/" + std::to_string(point.y);
}

} // unnamed namespace

TEST("toText of a type is found in the namespace of the type") {
  const Point a = {1, 2}, b = {3, 4};
  CHECK_EQ(a, a);
  CHECK_EQ(std::string(ut::toText(std::vector<int>{1})), "[1]");

  ut::detail::TestState saved = ut::detail::state();
  ut::detail::state() = ut::detail::TestState();
  CHECK_EQ(a, b);
  const std::string messages = ut::detail::state().messages;
  ut::detail::state() = saved;

  CHECK_CONTAINS(messages, "left:  1/2");
  CHECK_CONTAINS(messages, "right: 3/4");
}

namespace {

void failWithValues() {
  CHECK_EQ(1, 2);
  CHECK_NE(3, 3);
  CHECK_EQ("a", std::string("b"));
}

void failInLoop() {
  for (int row = 1; row <= 2; ++row) {
    ut::Context context("row " + std::to_string(row));
    CHECK_EQ(row, 2);
  }
}

void failWithTmpDir() {
  REQUIRE(ut::writeFile(ut::tmpDir() + "/file", "x"));
  FAIL("kept");
}

void passes() {}

void skips() { SKIP("no reason"); }

// Runs a function as a test of its own. The state of the running test is
// put aside, because it belongs to the test that calls this.
ut::TestResult runAsTest(void (*function)(), const char *xfail = "") {
  const ut::detail::TestState saved = ut::detail::state();
  ut::TestCase test = {"selftest: helper", xfail, function, __FILE__, __LINE__};
  const ut::TestResult result = ut::runOneTest(test);
  ut::detail::state() = saved;
  return result;
}

} // unnamed namespace

TEST("a failed CHECK_EQ prints both values") {
  const ut::TestResult result = runAsTest(failWithValues);
  CHECK(result.outcome == ut::Outcome::FAILED);
  CHECK_CONTAINS(result.details, "CHECK_EQ(1, 2)\n    left:  1\n    right: 2");
  CHECK_CONTAINS(result.details, "CHECK_NE(3, 3)\n    left:  3\n    right: 3");
  CHECK_CONTAINS(result.details,
                 "CHECK_EQ(\"a\", std::string(\"b\"))\n    left:  \"a\"\n"
                 "    right: \"b\"");
  // The location is relative to wrapper/unit-tests.
  CHECK_CONTAINS(result.details, "  tests/framework.cpp:");
}

TEST("Context adds its text to each failure of its scope") {
  const ut::TestResult result = runAsTest(failInLoop);
  CHECK_CONTAINS(result.details, "context: row 1");
  CHECK_NOT_CONTAINS(result.details, "context: row 2");
}

TEST("a failed test keeps its temporary directory") {
  const ut::TestResult result = runAsTest(failWithTmpDir);
  CHECK(result.outcome == ut::Outcome::FAILED);
  REQUIRE(!result.keptDirectory.empty());
  CHECK(ut::pathExists(result.keptDirectory + "/file"));
  ut::removeAll(result.keptDirectory);
}

TEST("a passed test does not keep a temporary directory") {
  const ut::TestResult result = runAsTest(passes);
  CHECK(result.outcome == ut::Outcome::PASSED);
  CHECK_EQ(result.keptDirectory, "");
}

TEST("a skipped test has its reason") {
  const ut::TestResult result = runAsTest(skips);
  CHECK(result.outcome == ut::Outcome::SKIPPED);
  CHECK_EQ(result.details, "no reason");
}

TEST("a failing test with a marker is XFAIL and a passing one is XPASS") {
  CHECK(runAsTest(failWithValues, "a known bug").outcome == ut::Outcome::XFAIL);
  CHECK(runAsTest(passes, "a known bug").outcome == ut::Outcome::XPASS);
}

namespace {

// What the reporter writes for a list of results, and its exit status.
struct Report {
  std::string out;
  int status;
};

Report report(const std::vector<ut::Outcome> &outcomes, bool verbose,
              const std::string &log) {
  ut::ReportOptions options;
  options.verbose = verbose;
  options.failureLog = log;
  ut::CaptureStdout capture;
  ut::Reporter reporter(options, outcomes.size());

  for (size_t i = 0; i < outcomes.size(); ++i) {
    ut::TestCase test = {"suite: t" + std::to_string(i), "a known bug", passes,
                         __FILE__, __LINE__};
    ut::TestResult result;
    result.name = test.name;
    result.outcome = outcomes[i];
    result.details = "details\n";
    reporter.started(test);
    reporter.finished(test, result);
  }

  Report result;
  result.status = reporter.finish();
  result.out = capture.str();
  return result;
}

} // unnamed namespace

TEST("the reporter counts the outcomes and sets the exit status") {
  const std::string log = ut::tmpDir() + "/log";
  const Report ok = report({ut::Outcome::PASSED, ut::Outcome::XFAIL,
                            ut::Outcome::SKIPPED}, false, log);
  CHECK_EQ(ok.status, 0);
  CHECK_CONTAINS(ok.out, "[    XFAIL ] [2/3] suite: t1 (a known bug)\n");
  CHECK_CONTAINS(ok.out, "[  SKIPPED ] [3/3] suite: t2: details\n");
  CHECK_CONTAINS(ok.out, "passed 1, failed 0, xfail 1, xpass 0, skipped 1");
  CHECK(!ut::pathExists(log));

  const Report xpass = report({ut::Outcome::PASSED, ut::Outcome::XPASS},
                              false, log);
  CHECK_EQ(xpass.status, 1);
  CHECK_CONTAINS(xpass.out, "[    XPASS ] [2/2] suite: t1 (a known bug): "
                            "passes now, remove the xfail marker\n");
  CHECK_CONTAINS(xpass.out, "xpass 1");
  CHECK(ut::pathExists(log));

  const Report failed = report({ut::Outcome::FAILED}, false, log);
  CHECK_EQ(failed.status, 1);
  CHECK_CONTAINS(failed.out, "[  FAILED  ] [1/1] suite: t0\ndetails\n");
  CHECK_CONTAINS(failed.out, "Failure log written to ");
  std::string content;
  REQUIRE(ut::readFile(log, content));
  CHECK_CONTAINS(content, "[  FAILED  ] [1/1] suite: t0\ndetails\n");
  CHECK_CONTAINS(content, "passed 0, failed 1");

  // A run that passes removes the log of an earlier one.
  const Report passed = report({ut::Outcome::PASSED}, false, log);
  CHECK_EQ(passed.status, 0);
  CHECK(!ut::pathExists(log));
}

TEST("the reporter writes the line of a passed test only if it is verbose") {
  const Report quiet = report({ut::Outcome::PASSED}, false, "");
  CHECK_NOT_CONTAINS(quiet.out, "[       OK ]");
  const Report verbose = report({ut::Outcome::PASSED}, true, "");
  CHECK_CONTAINS(verbose.out, "[       OK ] [1/1] suite: t0 (0 ms)\n");
}

TEST("a filter that ends with a colon selects a suite") {
  const std::string name = "compiler/arch: one -arch";
  CHECK(ut::nameMatches(name, {}));
  CHECK(ut::nameMatches(name, {"one -arch"}));
  CHECK(ut::nameMatches(name, {"compiler/"}));
  CHECK(ut::nameMatches(name, {"compiler/arch:"}));
  CHECK(ut::nameMatches(name, {"arch:"}));
  CHECK(!ut::nameMatches(name, {"rch:"}));
  CHECK(!ut::nameMatches(name, {"compiler:"}));
  CHECK(!ut::nameMatches(name, {"compiler/arc:"}));
  CHECK(!ut::nameMatches(name, {"-arch:"}));
  CHECK(ut::nameMatches(name, {"nothing", "compiler/arch:"}));
}

TEST("the suite of a test is the path of its file below tests") {
  const std::string root = ut::sourceDir();
  CHECK_EQ(ut::suiteOfFile(root + "/tests/compiler/arch.cpp"),
           "compiler/arch");
  CHECK_EQ(ut::suiteOfFile(root + "/tests/framework.cpp"), "framework");
  CHECK_EQ(ut::suiteOfFile(root + "/framework/x.cpp"), "framework/x");
}

TEST("two tests with one name are reported") {
  ut::TestCase a = {"suite: same", "", passes, "tests/a.cpp", 10};
  ut::TestCase b = {"suite: same", "", passes, "tests/b.cpp", 20};
  ut::TestCase c = {"suite: other", "", passes, "tests/c.cpp", 30};
  CHECK_EQ(ut::duplicateNames({a, c}), "");
  const std::string message = ut::duplicateNames({a, c, b});
  CHECK_CONTAINS(message, "two tests are named 'suite: same'");
  CHECK_CONTAINS(message, "tests/a.cpp:10");
  CHECK_CONTAINS(message, "tests/b.cpp:20");
}

namespace {

// Runs this test program with options and the environment env.
ut::RunResult runSelf(const std::vector<std::string> &options,
                      const std::vector<std::string> &env) {
  std::vector<std::string> args = options;
  args.push_back("framework: quote escapes what cannot be seen");
  return ut::runTestProgram(args, env);
}

} // unnamed namespace

TEST("progress counts the tests selected by filters") {
  const auto result = runSelf(
      {"--verbose", "--no-color", "framework: CHECK_EQ compares strings",
       "framework: quote"},
      {"PATH=/usr/bin:/bin"});

  CHECK_EQ(result.exitCode, 0);
  CHECK_EQ(result.err, "");
  CHECK_CONTAINS(result.out, "[       OK ] [1/2] framework: CHECK_EQ");
  CHECK_CONTAINS(result.out, "[       OK ] [2/2] framework: quote");
  CHECK_CONTAINS(result.out, "passed 2, failed 0");

  // Without --verbose, a passed test has no line. In a pipe there is no
  // status of the running test either, which a terminal would show.
  const auto quiet = runSelf({"--no-color"}, {"PATH=/usr/bin:/bin"});
  CHECK_EQ(quiet.exitCode, 0);
  CHECK_EQ(quiet.err, "");
  CHECK_NOT_CONTAINS(quiet.out, "[       OK ]");
  CHECK_NOT_CONTAINS(quiet.out, "\r");
  CHECK_CONTAINS(quiet.out, "passed 1, failed 0");
}

TEST("--list prints the names, the marker of an xfail and nothing else") {
  const auto list = ut::runTestProgram({"--list", "framework: quote"},
                                       {"PATH=/usr/bin:/bin"});
  CHECK_EQ(list.exitCode, 0);
  CHECK_EQ(list.err, "");
  CHECK_EQ(list.out, "framework: quote escapes what cannot be seen\n");

  const auto xfail = ut::runTestProgram({"--list", "no-such-test"}, {});
  CHECK_EQ(xfail.out, "");
}

TEST("--exclude leaves out the tests that its filter selects") {
  const auto list = ut::runTestProgram(
      {"--list", "--exclude=CHECK_EQ compares strings", "framework: CHECK_EQ",
       "framework: quote", "--exclude=framework: quote"},
      {"PATH=/usr/bin:/bin"});
  CHECK_EQ(list.exitCode, 0);
  CHECK_EQ(list.err, "");
  CHECK_EQ(list.out, "framework: CHECK_EQ compares numbers of different "
                     "signedness\n");

  // Exclude a suite, without other filters.
  const auto suite =
      ut::runTestProgram({"--list", "--exclude=framework:"}, {});
  CHECK_EQ(suite.exitCode, 0);
  CHECK_NOT_CONTAINS("\n" + suite.out, "\nframework: ");
  CHECK_CONTAINS(suite.out, "plist");

  const auto empty = ut::runTestProgram({"--exclude="}, {});
  CHECK_EQ(empty.exitCode, 2);
  CHECK_CONTAINS(empty.err, "'--exclude=' needs a filter");
}

TEST("an unknown option is an error and --help prints the usage") {
  const auto unknown = ut::runTestProgram({"--no-such-option"}, {});
  CHECK_EQ(unknown.exitCode, 2);
  CHECK_CONTAINS(unknown.err, "unknown option '--no-such-option'");

  const auto help = ut::runTestProgram({"--help"}, {});
  CHECK_EQ(help.exitCode, 0);
  CHECK_CONTAINS(help.out, "usage: unit-tests");
  CHECK_CONTAINS(help.out, "--list");
  CHECK_CONTAINS(help.out, "TERM=dumb");
  CHECK_CONTAINS(help.out, "--exclude=filter");
}

TEST("the runner saves failure details and prints the path") {
  const char *const message = "intentional failure for the runner self-test";

  if (ut::isSubRun())
    FAIL(message);

  const std::string log = ut::tmpDir() + "/failures.log";
  const auto result =
      ut::runThisTestInNewProcess({"UT_FAILURE_LOG=" + log});
  REQUIRE(result.exitCode == 1);
  const auto lines = ut::splitLines(result.out);
  REQUIRE(!lines.empty());
  CHECK_EQ(lines.back().compare(0, 23, "Failure log written to "), 0);

  std::string content;
  REQUIRE(ut::readFile(log, content));
  CHECK_CONTAINS(content,
                 "[  FAILED  ] [1/1] framework: the runner saves failure "
                 "details and prints the path");
  CHECK_CONTAINS(content, message);
  CHECK_CONTAINS(content, "passed 0, failed 1");
}

TEST("a nested run does not touch the failure log of the run") {
  const std::string log = ut::executableDir() + "/unit-tests-failures.log";
  std::string before;
  const bool had = ut::readFile(log, before);

  if (ut::isSubRun())
    FAIL("a failure of the nested run");

  const auto result = ut::runThisTestInNewProcess();
  CHECK_EQ(result.exitCode, 1);
  CHECK_NOT_CONTAINS(result.out, "Failure log");

  std::string after;
  CHECK_EQ(ut::readFile(log, after), had);
  CHECK_EQ(after, before);
}

// A skipped test has a line of its own, also without --verbose.
TEST("a skipped test has a line of its own") {
  if (ut::isSubRun())
    SKIP("intentional skip for the runner self-test");

  const auto result = ut::runThisTestInNewProcess();
  CHECK_EQ(result.exitCode, 0);
  CHECK_CONTAINS(result.out,
                 "[  SKIPPED ] [1/1] framework: a skipped test has a line of "
                 "its own: intentional skip for the runner self-test\n");
  CHECK_CONTAINS(result.out, "skipped 1");
}

namespace {

// The text without the run times "(12 ms)" of the result lines and the
// summary.
std::string withoutTimes(const std::string &text) {
  std::string result;
  size_t pos = 0;

  for (;;) {
    const size_t end = text.find(" ms)", pos);

    if (end == std::string::npos)
      break;

    const size_t open = text.rfind('(', end);

    if (open == std::string::npos || open < pos)
      break;

    result += text.substr(pos, open - pos) + "(N ms)";
    pos = end + 4;
  }

  return result + text.substr(pos);
}

} // unnamed namespace

TEST("the output has colors only if they are wanted") {
  const std::string esc = "\033[";
  const std::vector<std::string> env = {"PATH=/usr/bin:/bin"};

  // The output is a pipe: no colors, unless --color asks for them.
  ut::RunResult r = runSelf({"--verbose"}, env);
  CHECK_EQ(r.exitCode, 0);
  CHECK(r.out.find(esc) == std::string::npos);
  CHECK_CONTAINS(r.out, "[       OK ] [1/1] framework: quote");

  r = runSelf({"--verbose", "--color"}, env);
  CHECK_EQ(r.exitCode, 0);
  CHECK_CONTAINS(r.out,
                 esc + "32m[       OK ]" + esc + "0m [1/1] framework: quote");
  CHECK(r.out.find(esc + "32mpassed 1, failed 0") != std::string::npos);

  // The last of --color and --no-color counts.
  r = runSelf({"--verbose", "--color", "--no-color"}, env);
  CHECK(r.out.find(esc) == std::string::npos);
  r = runSelf({"--verbose", "--no-color", "--color"}, env);
  CHECK(r.out.find(esc) != std::string::npos);

  // Without colors the text is the same, so it is the colored text without
  // the escape sequences.
  const std::string plain = runSelf({"--verbose"}, env).out;
  std::string stripped;
  const std::string colored = runSelf({"--verbose", "--color"}, env).out;

  for (size_t i = 0; i < colored.size(); ++i) {
    if (colored.compare(i, esc.size(), esc) == 0) {
      i = colored.find('m', i);
      CHECK(i != std::string::npos);

      if (i == std::string::npos)
        break;
    } else {
      stripped += colored[i];
    }
  }

  // Compare without the run times, which differ.
  CHECK_EQ(withoutTimes(plain), withoutTimes(stripped));
}

//
// Tests in processes of their own
//

TEST("-j runs each selected test once and counts them all") {
  const auto result = ut::runTestProgram(
      {"-j4", "--verbose", "--no-color", "framework: CHECK_EQ",
       "framework: quote", "framework: splitLines", "framework: file helpers"},
      {"PATH=/usr/bin:/bin"});

  CHECK_EQ(result.exitCode, 0);
  CHECK_EQ(result.err, "");

  for (const char *name :
       {"framework: CHECK_EQ compares numbers of different signedness",
        "framework: CHECK_EQ compares strings by content",
        "framework: quote escapes what cannot be seen", "framework: splitLines",
        "framework: file helpers"}) {
    ut::Context context(name);
    CHECK_EQ(ut::countOf(result.out, std::string("] ") + name + " ("), 1u);
  }

  // The tests are numbered in the order in which they end.
  for (const char *number : {"[1/5]", "[2/5]", "[3/5]", "[4/5]", "[5/5]"})
    CHECK_EQ(ut::countOf(result.out, number), 1u);

  CHECK_CONTAINS(result.out, "passed 5, failed 0");
}

namespace {

double secondsNow() {
  return std::chrono::duration<double>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

// The tests below log when they enter and leave to the directory
// UT_SELF_TEST_LOG. Each event is a file that is named by its number and holds
// '+' or '-'. O_EXCL gives each number to one event only, so the numbers are
// the order of the events. Before it leaves, a test waits until
// UT_SELF_TEST_MEET tests have entered, for at most UT_SELF_TEST_MEET_WAIT
// seconds times UT_TIMEOUT_FACTOR, and then a little longer, so that a test
// that runs at the same time cannot miss it. In a normal run, the tests do
// nothing.
void logEvent(const std::string &dir, char event) {
  for (size_t number = 0;; ++number) {
    const std::string path = dir + "/" + std::to_string(number);
    const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);

    if (fd >= 0) {
      const bool written = write(fd, &event, 1) == 1;
      close(fd);
      REQUIRE(written);
      return;
    }

    REQUIRE(errno == EEXIST);
  }
}

// The events of the log in their order. An event whose file is not written
// yet is empty.
std::string readLog(const std::string &dir) {
  std::string events;

  for (size_t number = 0;; ++number) {
    std::string event;

    if (!ut::readFile(dir + "/" + std::to_string(number), event))
      return events;

    events += event.empty() ? '?' : event[0];
  }
}

void meet() {
  const char *dir = getenv("UT_SELF_TEST_LOG");
  const char *count = getenv("UT_SELF_TEST_MEET");
  const char *wait = getenv("UT_SELF_TEST_MEET_WAIT");

  if (!dir || !count || !wait)
    return;

  logEvent(dir, '+');
  const size_t expected = static_cast<size_t>(atoi(count));
  const double deadline =
      secondsNow() + atof(wait) * ut::detail::timeoutFactor();

  while (ut::countOf(readLog(dir), "+") < expected && secondsNow() < deadline)
    poll(nullptr, 0, 10);

  poll(nullptr, 0, 100);
  logEvent(dir, '-');
}

// The largest number of tests that were running at the same time.
size_t mostAtOnce(const std::string &events) {
  size_t in = 0, most = 0;

  for (const char event : events) {
    if (event == '+')
      most = std::max(most, ++in);
    else if (event == '-' && in > 0)
      --in;
  }

  return most;
}

} // unnamed namespace

TEST("meeting point 1") { meet(); }
TEST("meeting point 2") { meet(); }
TEST("meeting point 3") { meet(); }

namespace {

// Runs the tests "meeting point 1" to "meeting point <tests>" with the option
// jobs and checks that exactly `most` of them ran at the same time at the peak.
// The tests wait for each other until as many have entered as may run at the
// same time. With one job, each one waits only briefly for a second test, which
// cannot come.
void checkJobs(const char *jobs, size_t tests, size_t most) {
  const std::string dir = ut::tmpDir() + "/log";
  REQUIRE(ut::makeDirs(dir));

  std::vector<std::string> args = {jobs, "--no-color"};

  for (size_t i = 1; i <= tests; ++i)
    args.push_back("framework: meeting point " + std::to_string(i));

  const bool oneJob = most == 1;
  const std::string meetCount = std::to_string(oneJob ? 2 : most);
  const double meetWait = 20;
  const std::string wait = oneJob ? "0.05" : std::to_string(meetWait);

  // The timeout lets each test wait in vain once.
  const auto result = ut::runTestProgram(
      args,
      {"PATH=/usr/bin:/bin", "UT_SELF_TEST_LOG=" + dir,
       "UT_SELF_TEST_MEET=" + meetCount, "UT_SELF_TEST_MEET_WAIT=" + wait},
      std::string(), static_cast<double>(tests + 1) * meetWait);
  CHECK_CONTAINS(result.out,
                 "passed " + std::to_string(tests) + ", failed 0");

  const std::string events = readLog(dir);
  CHECK_EQ(ut::countOf(events, "+"), tests);
  CHECK_EQ(ut::countOf(events, "-"), tests);
  CHECK_EQ(mostAtOnce(events), most);
}

} // unnamed namespace

TEST("-j2 runs two tests at the same time") { checkJobs("-j2", 2, 2); }
TEST("-j1 runs one test at a time") { checkJobs("-j1", 2, 1); }
TEST("-j3 runs three tests at the same time") { checkJobs("-j3", 3, 3); }

TEST("-j2 runs no more than two of three tests at the same time") {
  checkJobs("-j2", 3, 2);
}

namespace {

// Makes the process hang when it ends: exitChild() flushes the stream into a
// pipe that nobody reads and that is too small for the data.
void blockExitOfProcess() {
  int fds[2];
  REQUIRE(pipe(fds) == 0);
  FILE *stream = fdopen(fds[1], "w");
  REQUIRE(stream);
  static char buffer[1 << 20];
  REQUIRE(setvbuf(stream, buffer, _IOFBF, sizeof(buffer)) == 0);
  const std::string data(sizeof(buffer) / 2, 'x');
  REQUIRE(fwrite(data.data(), 1, data.size(), stream) == data.size());
}

// Starts a helper process that holds the only write end of the FIFO, writes "r"
// into it and then waits. Returns once the helper waits.
void startHelper(const char *fifo) {
  int ready[2];
  REQUIRE(pipe(ready) == 0);
  const pid_t pid = fork();

  if (pid == 0) {
    close(ready[0]);
    const int fd = open(fifo, O_WRONLY);

    if (fd < 0 || write(fd, "r", 1) != 1 || write(ready[1], "r", 1) != 1)
      _exit(127);

    close(ready[1]);
    // Only a process that the scheduler failed to end gets the alarm.
    alarm(60);

    for (;;)
      pause();
  }

  close(ready[1]);
  REQUIRE(pid > 0);

  char c;
  ssize_t n;

  while ((n = read(ready[0], &c, 1)) < 0 && errno == EINTR) {
  }

  close(ready[0]);
  REQUIRE(n == 1);
}

} // unnamed namespace

TEST("a test ends its process as UT_SELF_TEST_END says") {
  if (const char *how = getenv("UT_SELF_TEST_END")) {
    if (!strcmp(how, "signal")) {
      std::raise(SIGKILL);
    } else if (!strcmp(how, "exit")) {
      exit(0);
    } else if (!strcmp(how, "hang after the result")) {
      blockExitOfProcess();
    } else if (!strcmp(how, "hang with a child")) {
      startHelper(getenv("UT_SELF_TEST_FIFO"));
      for (;;)
        pause();
    } else if (!strcmp(how, "hang")) {
      for (;;)
        pause();
    }
  }
}

namespace {

// With this factor, a test that hangs times out after 0.3 seconds instead of
// 300.
const char *const HangFactor = "UT_TIMEOUT_FACTOR=0.001";

// Runs the test above, which ends its process in the way that how names, and
// then another test in the same job. The first one fails with message, the
// second one passes.
void checkEndOfProcess(const char *how, const char *message) {
  std::vector<std::string> env = {"PATH=/usr/bin:/bin",
                                  std::string("UT_SELF_TEST_END=") + how};

  if (strstr(how, "hang"))
    env.push_back(HangFactor);

  const auto result = ut::runTestProgram(
      {"-j1", "--verbose", "--no-color",
       "framework: a test ends its process", "framework: quote escapes"},
      env);

  CHECK_EQ(result.exitCode, 1);
  const size_t failed = result.out.find(
      "[  FAILED  ] [1/2] framework: a test ends its process as "
      "UT_SELF_TEST_END says\n");
  const size_t passed = result.out.find(
      "[       OK ] [2/2] framework: quote escapes what cannot be seen");
  CHECK(failed != std::string::npos);
  CHECK(passed != std::string::npos);
  CHECK(failed < passed);
  CHECK_CONTAINS(result.out, message);
  CHECK_CONTAINS(result.out, "passed 1, failed 1");
}

} // unnamed namespace

TEST("a test that is ended by a signal fails and the run goes on") {
  checkEndOfProcess("signal", "the test was ended by signal 9");
}

TEST("a test that exits fails and the run goes on") {
  checkEndOfProcess("exit", "the test ended its process with exit status 0 "
                            "before it had a result");
}

TEST("a test that hangs is killed and the run goes on") {
  checkEndOfProcess("hang",
                    "the test did not end within 0.3 seconds and was killed");
}

TEST("a test that hangs after its result is killed and the run goes on") {
  // It has sent a result that says it passed.
  checkEndOfProcess("hang after the result",
                    "the test did not end within 0.3 seconds and was killed");
}

TEST("a test that is killed ends the processes that it started") {
  const std::string fifo = ut::tmpDir() + "/fifo";

  // A test that is killed before its helper runs shows nothing; it is run
  // again then.
  for (int attempt = 1;; ++attempt) {
    ut::Context context("attempt " + std::to_string(attempt));
    unlink(fifo.c_str());
    REQUIRE(mkfifo(fifo.c_str(), 0600) == 0);
    const int fd = open(fifo.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    REQUIRE(fd >= 0);

    const auto result = ut::runTestProgram(
        {"--no-color", "framework: a test ends its process"},
        {"PATH=/usr/bin:/bin", "UT_SELF_TEST_END=hang with a child",
         "UT_SELF_TEST_FIFO=" + fifo, HangFactor});

    // The end of the FIFO comes when the helper has ended, whenever the
    // process that adopted it waits for it.
    std::string data;
    bool ended = false;
    const double deadline = secondsNow() + 10;

    while (!ended && secondsNow() < deadline) {
      char buffer[16];
      const ssize_t n = read(fd, buffer, sizeof(buffer));

      if (n > 0)
        data.append(buffer, static_cast<size_t>(n));
      else if (n == 0)
        ended = true;
      else if (errno == EAGAIN || errno == EINTR)
        poll(nullptr, 0, 10);
      else
        break;
    }

    close(fd);

    if (data.empty() && attempt < 3)
      continue;

    CHECK_EQ(result.exitCode, 1);
    CHECK_CONTAINS(result.out, "the test did not end within 0.3 seconds");
    CHECK_EQ(data, "r");
    CHECK(ended);
    break;
  }
}

TEST("the process of a test writes its PID") {
  if (const char *file = getenv("UT_SELF_TEST_PID_FILE"))
    REQUIRE(ut::writeFile(file, std::to_string(getppid())));
}

TEST("the process of a test writes its environment") {
  if (const char *file = getenv("UT_SELF_TEST_ENV_FILE")) {
    std::string text;

    for (char **e = environ; *e; ++e)
      text += std::string(*e) + "\n";

    REQUIRE(ut::writeFile(file, text));
  }
}

TEST("a started test program gets each variable once") {
  const std::string file = ut::tmpDir() + "/env";
  const ut::ScopedEnv factor("UT_TIMEOUT_FACTOR", "2");
  const auto result = ut::runTestProgram(
      {"--no-fork", "--no-color",
       "framework: the process of a test writes its environment"},
      {"PATH=/usr/bin:/bin", "UT_TIMEOUT_FACTOR=4", "UT_NESTED=1",
       "UT_SELF_TEST_ENV_FILE=" + file});
  CHECK_EQ(result.exitCode, 0);

  std::string text;
  REQUIRE(ut::readFile(file, text));
  CHECK_EQ(ut::countOf(text, "UT_TIMEOUT_FACTOR="), 1u);
  CHECK_CONTAINS("\n" + text, "\nUT_TIMEOUT_FACTOR=4\n");
  CHECK_EQ(ut::countOf(text, "UT_NESTED="), 1u);
}

TEST("--no-fork runs the tests in the process of the runner") {
  const auto result =
      runSelf({"--no-fork", "--verbose", "--no-color"}, {"PATH=/usr/bin:/bin"});
  CHECK_EQ(result.exitCode, 0);
  CHECK_CONTAINS(result.out, "[       OK ] [1/1] framework: quote");

  // The runner is a child of this process; with --no-fork, the test is the
  // runner.
  for (const char *mode : {"--no-fork", "-j1"}) {
    ut::Context context(mode);
    const std::string file = ut::tmpDir() + "/" + mode;
    const auto run = ut::runTestProgram(
        {mode, "--no-color", "framework: the process of a test writes"},
        {"PATH=/usr/bin:/bin", "UT_SELF_TEST_PID_FILE=" + file});
    CHECK_EQ(run.exitCode, 0);

    std::string parent;
    REQUIRE(ut::readFile(file, parent));

    if (!strcmp(mode, "--no-fork"))
      CHECK_EQ(parent, std::to_string(getpid()));
    else
      CHECK_NE(parent, std::to_string(getpid()));
  }
}

TEST("-j needs a number of jobs from 1 to 4096") {
  for (const char *arg : {"-j0", "-jx", "--jobs=", "-j", "-j4097", "-j-1",
                          "--jobs=99999999999999999999", "-j00000",
                          "-j04097", "-j+1", "-j 1"}) {
    ut::Context context(arg);
    const auto result = ut::runTestProgram({arg}, {});
    CHECK_EQ(result.exitCode, 2);
    CHECK_CONTAINS(result.err, "needs a number of jobs from 1 to 4096");
  }

  CHECK_EQ(runSelf({"-j", "3", "--no-color"}, {}).exitCode, 0);
  CHECK_EQ(runSelf({"--jobs=3", "--no-color"}, {}).exitCode, 0);
  CHECK_EQ(runSelf({"-j4096", "--no-color"}, {}).exitCode, 0);

  for (const char *arg :
       {"-j00001", "--jobs=04096", "-j00000000000000000002"}) {
    ut::Context context(arg);
    CHECK_EQ(runSelf({arg, "--no-color"}, {}).exitCode, 0);
  }
}

namespace {

// Sets a resource limit of the process until the object is destroyed.
class ScopedLimit {
public:
  ScopedLimit(int resource, rlim_t value) : resource(resource), set(false) {
    if (getrlimit(resource, &saved) == 0) {
      const struct rlimit limit = {value, saved.rlim_max};
      set = setrlimit(resource, &limit) == 0;
    }
  }

  ~ScopedLimit() {
    if (set)
      setrlimit(resource, &saved);
  }

  bool ok() const { return set; }

  ScopedLimit(const ScopedLimit &) = delete;
  ScopedLimit &operator=(const ScopedLimit &) = delete;

private:
  int resource;
  bool set;
  struct rlimit saved;
};

} // unnamed namespace

TEST("tests wait for descriptors that the others free") {
  struct rlimit current;
  REQUIRE(getrlimit(RLIMIT_NOFILE, &current) == 0);

  if (current.rlim_cur < 24)
    SKIP("the limit of open files is already lower");

  ut::RunResult result;
  {
    // The runner inherits the limit of this process.
    const ScopedLimit limit(RLIMIT_NOFILE, 24);
    REQUIRE(limit.ok());
    result = ut::runTestProgram(
        {"-j64", "--no-color", "framework: CHECK_EQ", "framework: quote",
         "framework: splitLines", "framework: file helpers",
         "framework: the fixture quoting", "framework: Context adds",
         "framework: countOf", "framework: toText", "framework: a filter",
         "framework: the suite of a test", "framework: two tests"},
        {"PATH=/usr/bin:/bin"});
  }

  CHECK_EQ(result.exitCode, 0);
  CHECK_CONTAINS(result.out, "passed 13, failed 0");
}

TEST("an invalid UT_TIMEOUT_FACTOR is reported and not used") {
  for (const char *value : {"inf", "nan", "0", "-1", "1001", "2x", "x"}) {
    ut::Context context(value);
    const auto result = runSelf(
        {"--no-color"},
        {"PATH=/usr/bin:/bin", std::string("UT_TIMEOUT_FACTOR=") + value});
    CHECK_EQ(result.exitCode, 0);
    CHECK_EQ(result.err, std::string("unit-tests: UT_TIMEOUT_FACTOR='") +
                             value +
                             "' is not a number above 0 and up to 1000; "
                             "using 1\n");
  }

  // A run started by a test of this run gets the value in use and does not
  // report it again.
  const auto nested = ut::runTestProgram(
      {"--no-color", "framework: progress counts the tests"},
      {"PATH=/usr/bin:/bin", "UT_TIMEOUT_FACTOR=inf"});
  CHECK_EQ(nested.exitCode, 0);
  CHECK_EQ(nested.err, "unit-tests: UT_TIMEOUT_FACTOR='inf' is not a number "
                       "above 0 and up to 1000; using 1\n");

  for (const char *value : {"0.5", "1000", "3", ""}) {
    ut::Context context(value);
    const auto result = runSelf(
        {"--no-color"},
        {"PATH=/usr/bin:/bin", std::string("UT_TIMEOUT_FACTOR=") + value});
    CHECK_EQ(result.exitCode, 0);
    CHECK_EQ(result.err, "");
  }
}

TEST("the result record of a test keeps every byte") {
  ut::TestResult result;
  result.outcome = ut::Outcome::XFAIL;
  result.milliseconds = 1234;
  result.details = std::string("a\n0\nb\0c", 7);
  result.keptDirectory = "/tmp/dir\n2";

  ut::TestResult read;
  CHECK(ut::detail::deserializeResult(ut::detail::serializeResult(result),
                                      read) ==
        ut::detail::RecordStatus::COMPLETE);
  CHECK(read.outcome == ut::Outcome::XFAIL);
  CHECK_EQ(read.milliseconds, 1234);
  CHECK_EQ(read.details, result.details);
  CHECK_EQ(read.keptDirectory, result.keptDirectory);
}

TEST("a result record with a wrong field is malformed") {
  struct Case {
    const char *name;
    std::string data;
    ut::detail::RecordStatus status;
  };

  const ut::detail::RecordStatus complete =
      ut::detail::RecordStatus::COMPLETE;
  const ut::detail::RecordStatus incomplete =
      ut::detail::RecordStatus::INCOMPLETE;
  const ut::detail::RecordStatus malformed =
      ut::detail::RecordStatus::MALFORMED;

  // The fields of a valid record: the outcome 1, 12 ms, the details "abc"
  // and no directory.
  const std::string valid = "1\n1" "2\n12" "3\nabc" "0\n";

  const Case cases[] = {
      {"valid", valid, complete},
      {"empty", "", incomplete},
      {"cut in a length", "1\n1" "2\n12" "3\nabc" "1", incomplete},
      {"cut in a field", "1\n1" "2\n12" "3\nab", incomplete},
      {"a letter as the outcome", "1\nx" "2\n12" "0\n" "0\n", malformed},
      {"an outcome out of range", "1\n5" "2\n12" "0\n" "0\n", malformed},
      {"a sign in a length", "+1\n1" "2\n12" "0\n" "0\n", malformed},
      {"a space in a length", " 1\n1" "2\n12" "0\n" "0\n", malformed},
      {"an empty length", "\n" "2\n12" "0\n" "0\n", malformed},
      {"a length that overflows",
       "99999999999999999999999999\n1" "2\n12" "0\n" "0\n", malformed},
      {"an empty duration", "1\n1" "0\n" "0\n" "0\n", malformed},
      {"a negative duration", "1\n1" "2\n-1" "0\n" "0\n", malformed},
      {"a duration above INT_MAX", "1\n1" "10\n2147483648" "0\n" "0\n",
       malformed},
      {"data after the record", valid + "x", malformed},
      {"a letter in the last length", "1\n1" "2\n12" "0\n" "0x",
       malformed},
  };

  for (const Case &c : cases) {
    ut::Context context(c.name);
    ut::TestResult result;
    CHECK(ut::detail::deserializeResult(c.data, result) == c.status);
  }

  ut::TestResult result;
  REQUIRE(ut::detail::deserializeResult(valid, result) == complete);
  CHECK(result.outcome == ut::Outcome::FAILED);
  CHECK_EQ(result.milliseconds, 12);
  CHECK_EQ(result.details, "abc");
}

//
// The dry run of the wrapper
//

TEST("a dry run of the wrapper fails if it cannot write its output") {
  driver::Installation inst;
  const std::string tool = inst.toolName("x86_64", "clang");
  std::vector<std::string> paths = {inst.workDir() + "/missing/command"};

  if (ut::pathExists("/dev/full"))
    paths.push_back("/dev/full");

  for (const std::string &path : paths) {
    ut::Context context(path);
    const driver::Run run =
        inst.run(tool, {"-c", "a.c"}, {"OSXCROSS_UNIT_TEST_OUTPUT=" + path});
    CHECK_EQ(run.proc.exitCode, 1);
    CHECK_CONTAINS(run.diagnostics, "cannot write '" + path + "'");
    CHECK(!run.hasCommand);
  }
}

namespace {

// A dry run that can write all of its output but the last variable.
void runWithCutOffOutput() {
  driver::Installation inst;
  const std::string tool = inst.toolName("x86_64", "clang");
  const driver::Run full = inst.run(tool, {"-c", "a.c"});
  REQUIRE(full.hasCommand);

  std::string data;
  REQUIRE(ut::readFile(inst.root() + "/command", data));
  const size_t size = data.size() - full.environment.back().size() - 1;

  const ScopedLimit limit(RLIMIT_FSIZE, size);
  REQUIRE(limit.ok());
  inst.run(tool, {"-c", "a.c"});
}

} // unnamed namespace

TEST("the harness fails a dry run whose output is cut off") {
  const ut::TestResult result = runAsTest(runWithCutOffOutput);
  CHECK(result.outcome == ut::Outcome::FAILED);
  CHECK_CONTAINS(result.details,
                 "the wrapper wrote its output but did not exit with 0");
  CHECK_NOT_CONTAINS(result.details, "REQUIRE");

  if (!result.keptDirectory.empty())
    ut::removeAll(result.keptDirectory);
}

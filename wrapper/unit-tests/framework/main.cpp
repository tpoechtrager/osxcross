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

// The entry point of the test program: the environment of the tests, the
// options, and the selection of the tests.

#include <algorithm>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

#include "framework/files.h"
#include "framework/process.h"
#include "framework/report.h"
#include "framework/runner.h"
#include "framework/scheduler.h"

#if defined(__SANITIZE_ADDRESS__)
#define UT_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define UT_ASAN 1
#endif
#endif

#ifdef UT_ASAN
// Leak reports at exit would turn the exit code of every EXPECT_EXIT child
// into 23, and LeakSanitizer does not work under every debugger or container.
extern "C" const char *__asan_default_options() {
  return "detect_leaks=0:abort_on_error=0";
}
#endif

namespace {

enum class Color { AUTO, ALWAYS, NEVER };

// Colors are used for a terminal, unless NO_COLOR is set (no-color.org) or
// TERM=dumb. --color and --no-color decide without asking.
bool colorWanted(Color color) {
  if (color != Color::AUTO)
    return color == Color::ALWAYS;

  const char *noColor = getenv("NO_COLOR");
  const char *term = getenv("TERM");
  return !(noColor && *noColor) && !(term && !strcmp(term, "dumb")) &&
         isatty(STDOUT_FILENO);
}

bool liveStatusWanted() {
  const char *term = getenv("TERM");
  return isatty(STDOUT_FILENO) && !(term && !strcmp(term, "dumb"));
}

// The first executable file of that name in a directory of PATH, as a shell
// finds it; empty if there is none. Empty elements of PATH are skipped, so
// the current directory is not searched.
std::string findInPath(const std::string &name) {
  const char *path = getenv("PATH");

  if (!path)
    return std::string();

  const std::string dirs = path;

  for (size_t start = 0; start < dirs.size();) {
    size_t end = dirs.find(':', start);

    if (end == std::string::npos)
      end = dirs.size();

    if (end > start) {
      const std::string file = dirs.substr(start, end - start) + "/" + name;
      struct stat st;

      // access() alone may succeed for the superuser without an execute
      // bit.
      if (!stat(file.c_str(), &st) && S_ISREG(st.st_mode) &&
          (st.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) &&
          !access(file.c_str(), X_OK))
        return file;
    }

    start = end + 1;
  }

  return std::string();
}

// Finds the path of the test executable. In a test program started by
// runThisTestInNewProcess(), UT_EXECUTABLE names the real one.
bool findExecutable(const char *argv0, std::string &path) {
  if (const char *real = getenv("UT_EXECUTABLE")) {
    path = real;
    return true;
  }

  std::string program = argv0;

  if (program.find('/') == std::string::npos)
    program = findInPath(program);

  char *resolved = realpath(program.c_str(), nullptr);

  if (!resolved)
    return false;

  path = resolved;
  free(resolved);
  return true;
}

// The default for -j: one test per processor, but only one in a run that a test
// started, so that nested runs do not multiply the processes and keep their
// output in order.
size_t defaultJobs() {
  if (getenv("UT_NESTED"))
    return 1;

  const long processors = sysconf(_SC_NPROCESSORS_ONLN);
  return processors > 0 ? static_cast<size_t>(processors) : 1;
}

// Parses the value of -j: an integer from 1 to ut::MaxJobs, leading zeros
// allowed.
bool parseJobs(const std::string &text, size_t &jobs) {
  if (text.empty())
    return false;

  size_t value = 0;

  for (const char c : text) {
    if (c < '0' || c > '9')
      return false;

    value = value * 10 + static_cast<size_t>(c - '0');

    if (value > ut::MaxJobs)
      return false;
  }

  jobs = value;
  return jobs > 0;
}

} // unnamed namespace

int main(int argc, char **argv) {
  ut::setUpEnvironment();

  std::string executable;

  if (!findExecutable(argv[0], executable)) {
    std::cerr << "cannot resolve the path to " << argv[0] << "\n";
    return 1;
  }

  ut::setExecutablePath(executable);

  bool list = false;
  Color color = Color::AUTO;
  ut::ReportOptions options;
  ut::RunOptions run;
  run.jobs = defaultJobs();
  // A test that starts itself again checks how the new process ends, so the new
  // process runs the test itself, without forking a child.
  run.fork = !getenv("UT_SUB_RUN");
  std::vector<std::string> filters, excludes;

  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];

    if (arg == "--list") {
      list = true;
    } else if (arg == "--verbose" || arg == "-v") {
      options.verbose = true;
    } else if (!arg.compare(0, 2, "-j") || !arg.compare(0, 7, "--jobs=")) {
      std::string value;

      if (arg == "-j") {
        if (i + 1 < argc)
          value = argv[++i];
      } else {
        value = arg.substr(arg[1] == 'j' ? 2 : 7);
      }

      if (!parseJobs(value, run.jobs)) {
        std::cerr << "unit-tests: '" << arg
                  << "' needs a number of jobs from 1 to " << ut::MaxJobs
                  << "\n";
        return 2;
      }
    } else if (!arg.compare(0, 10, "--exclude=")) {
      if (arg.size() == 10) {
        std::cerr << "unit-tests: '--exclude=' needs a filter\n";
        return 2;
      }

      excludes.push_back(arg.substr(10));
    } else if (arg == "--no-fork") {
      run.fork = false;
    } else if (arg == "--color") {
      color = Color::ALWAYS;
    } else if (arg == "--no-color") {
      color = Color::NEVER;
    } else if (arg == "--help" || arg == "-h") {
      std::cout << "usage: unit-tests [--list] [--verbose] [-j N] [--no-fork] "
                   "[--color | --no-color]\n"
                   "                  [--exclude=filter...] [filter...]\n"
                   "  -j N runs N tests at the same time, each in a process "
                   "of its own (default:\n"
                   "  one for each processor).\n"
                   "  --no-fork runs them one after the other in this "
                   "process, for a debugger.\n"
                   "  Colors are used for a terminal, unless NO_COLOR is set "
                   "or TERM=dumb.\n"
                   "  A filter is a part of a test name; several filters "
                   "select the tests that match any of them.\n"
                   "  A filter that ends with ':' selects a suite, for "
                   "example 'compiler/arch:' or 'arch:'.\n"
                   "  --exclude=filter leaves out the tests that the filter "
                   "selects, also from\n"
                   "  those that the other filters select; it may be given "
                   "more than once.\n";
      return 0;
    } else if (arg.size() > 1 && arg[0] == '-') {
      std::cerr << "unit-tests: unknown option '" << arg << "'\n";
      return 2;
    } else if (!arg.empty()) {
      filters.push_back(arg);
    }
  }

  // Tests at the same time make each one slower; the time limits of the
  // processes that a test starts are meant to catch a hang, not a busy host.
  if (run.fork && run.jobs > 1 && !getenv("UT_TIMEOUT_FACTOR"))
    setenv("UT_TIMEOUT_FACTOR", "3", 1);

  // Read once here, so that an invalid value is reported once.
  ut::detail::timeoutFactor();

  const std::vector<ut::TestCase> &registered = ut::registeredTests();

  const std::string duplicates = ut::duplicateNames(registered);

  if (!duplicates.empty()) {
    std::cerr << duplicates;
    return 2;
  }

  std::vector<ut::TestCase> tests;

  // A test program started by runThisTestInNewProcess() runs only that test.
  const char *only = getenv("UT_SUB_RUN");

  for (const ut::TestCase &test : registered) {
    if (only ? test.name == only
             : ut::nameMatches(test.name, filters) &&
                   (excludes.empty() || !ut::nameMatches(test.name, excludes)))
      tests.push_back(test);
  }

  std::stable_sort(tests.begin(), tests.end(),
                   [](const ut::TestCase &a, const ut::TestCase &b) {
                     return a.name < b.name;
                   });

  if (list) {
    for (const ut::TestCase &test : tests)
      std::cout << test.name << (test.xfail.empty() ? "" : "  [xfail]")
                << "\n";

    return 0;
  }

  signal(SIGPIPE, SIG_IGN);
  // The scheduler waits for its children. With SIGCHLD ignored, which a caller
  // may pass on, the system would reap them itself.
  signal(SIGCHLD, SIG_DFL);
  options.color = colorWanted(color);
  options.liveStatus = liveStatusWanted();

  // A run that a test started does not touch the failure log of the run
  // that it belongs to, unless the test names another file.
  if (const char *log = getenv("UT_FAILURE_LOG"))
    options.failureLog = log;
  else if (!getenv("UT_NESTED"))
    options.failureLog = ut::executableDir() + "/unit-tests-failures.log";

  // Every run has a base directory of its own for the temporary directories
  // of its tests, so that runs that overlap do not disturb each other.
  const std::string tmpRoot = ut::executableDir() + "/tmp";
  const std::string tmpBase = tmpRoot + "/run-" + std::to_string(getpid());
  ut::makeDirs(tmpBase);
  ut::setTmpBase(tmpBase);

  const int status = ut::runTests(tests, options, run);

  // Remove the directories if they are empty, which they are unless a test
  // failed.
  rmdir(tmpBase.c_str());
  rmdir(tmpRoot.c_str());
  return status;
}

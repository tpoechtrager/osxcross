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

#ifndef OSXCROSS_UNIT_TESTS_FRAMEWORK_PROCESS_H
#define OSXCROSS_UNIT_TESTS_FRAMEWORK_PROCESS_H

// Running processes: programs with a defined environment, the test program in a
// new process, and blocks that call exit().

#include <functional>
#include <string>
#include <vector>

namespace ut {

// How long a process may run, in seconds. The value is multiplied by
// UT_TIMEOUT_FACTOR from the environment (default 1), for a slow host or a run
// with many processes at once.
constexpr double DefaultTimeoutSeconds = 5.0;

struct RunResult {
  RunResult() : exitCode(-1), termSignal(0), timedOut(false) {}

  int exitCode;    // -1 if the process was ended by a signal or never started
  int termSignal;  // 0 if it exited
  bool timedOut;   // killed after the timeout
  std::string out; // standard output
  std::string err; // standard error
  // Why the process could not be started, empty if it was. A program that
  // cannot be executed exits with 127 and has this text, too.
  std::string startError;
};

// Runs args[0] (an absolute path or a name in the PATH of env, "PATH=..."),
// with exactly the environment env ("NAME=value" entries) and nothing else.
// stdinText is written to its standard input. The process is killed after
// the timeout. cwd: the working directory, empty for the current one.
RunResult runProcess(const std::vector<std::string> &args,
                     const std::vector<std::string> &env,
                     const std::string &stdinText = std::string(),
                     const std::string &cwd = std::string(),
                     double timeoutSeconds = DefaultTimeoutSeconds);

// Runs the test program again with args, for a test that needs a process
// of its own, with exactly the environment env and, in a coverage run,
// LLVM_PROFILE_FILE, so that the process writes its data like the others.
// stdinText is written to its standard input. An entry of env wins over the
// inherited one of the same name.
RunResult runTestProgram(const std::vector<std::string> &args,
                         const std::vector<std::string> &env,
                         const std::string &stdinText = std::string(),
                         double timeoutSeconds = DefaultTimeoutSeconds);

// A test that needs a process of its own starts itself again, and the new
// process runs only this test. The test tells the two apart:
//
//   TEST("it ends with SIGTERM") {
//     if (ut::isSubRun()) {
//       std::raise(SIGTERM);
//       return;
//     }
//
//     const ut::RunResult result = ut::runThisTestInNewProcess();
//     CHECK_EQ(result.termSignal, SIGTERM);
//   }
//
// executableName is the name of the new process, if it matters: a copy of
// the test program has this name.
RunResult runThisTestInNewProcess(
    const std::vector<std::string> &env = std::vector<std::string>(),
    const std::string &stdinText = std::string(),
    const std::string &executableName = std::string());

// True in the process started by runThisTestInNewProcess().
bool isSubRun();

//
// Code that calls exit()
//

// Runs a block in a child process (fork) and checks its exit code and its
// standard error. A block that ends without exit() counts as exit(0). Checks
// in the block are reported like those of the test, REQUIRE() and FAIL() end
// the block, and SKIP() skips the test. The standard output of the block is
// discarded.
//   EXPECT_EXIT(1, "cannot find") { programThatExits(); };
class ExpectExit {
public:
  ExpectExit(const char *file, int line, int code,
             const std::string &stderrPart);

  void operator=(const std::function<void()> &body);

  ExpectExit(const ExpectExit &) = delete;
  ExpectExit &operator=(const ExpectExit &) = delete;

private:
  const char *file;
  int line;
  int code;
  std::string part;
};

#define EXPECT_EXIT(code, stderrPart)                                        \
  ::ut::ExpectExit(__FILE__, __LINE__, (code), (stderrPart)) = [&]()

namespace detail {

// Ends a child process of the framework. It flushes the streams and, in a
// coverage build, writes the profile data, which _exit() alone would lose.
[[noreturn]] void exitChild(int code);

constexpr double MaxTimeoutFactor = 1000;

// UT_TIMEOUT_FACTOR from the environment, or 1 if it is not set or not a
// number above 0 and up to MaxTimeoutFactor.
double timeoutFactor();

} // namespace detail

} // namespace ut

#endif // OSXCROSS_UNIT_TESTS_FRAMEWORK_PROCESS_H

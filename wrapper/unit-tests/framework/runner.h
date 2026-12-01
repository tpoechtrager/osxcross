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

#ifndef OSXCROSS_UNIT_TESTS_FRAMEWORK_RUNNER_H
#define OSXCROSS_UNIT_TESTS_FRAMEWORK_RUNNER_H

// Internal: the registry of the tests and the run of one test. The result of
// a test has plain fields only, so that it can be sent through a pipe by a
// scheduler that runs the tests in processes of their own.

#include <string>
#include <vector>

namespace ut {

struct TestCase {
  std::string name;  // with the suite: "compiler/arch: one -arch"
  std::string xfail; // empty for a normal test, otherwise the bug
  void (*function)();
  std::string file;
  int line;
};

enum class Outcome { PASSED, FAILED, XFAIL, XPASS, SKIPPED };

struct TestResult {
  TestResult() : outcome(Outcome::PASSED), milliseconds(0) {}

  std::string name;
  Outcome outcome;
  int milliseconds;
  // The failure messages, or the reason why the test was skipped.
  std::string details;
  // The temporary directory of a failed test, which is kept.
  std::string keptDirectory;
};

namespace detail {

// The state of the running test.
struct TestState {
  TestState() : failures(0), tmpCreated(false) {}

  std::string name;
  int failures;
  std::string messages;
  std::string tmp;
  bool tmpCreated;
  std::vector<std::string> contexts;
};

TestState &state();

} // namespace detail

// The directory in which the temporary directories of the tests are created.
void setTmpBase(const std::string &dir);

// The path of the test executable, see executablePath().
void setExecutablePath(const std::string &path);

// All registered tests, in the order of registration.
const std::vector<TestCase> &registeredTests();

// Runs the functions of the EnvironmentSetup objects.
void setUpEnvironment();

// The name of the suite of a file: its path below tests/ without the
// extension.
std::string suiteOfFile(const std::string &file);

// A path for a message: relative to wrapper/unit-tests if it is below it.
std::string displayPath(const std::string &path);

// True if the name is selected by one of the filters, or if there is none. A
// filter that ends with ':' selects a suite, as in "compiler/arch:" or "arch:"
// for the last part of its path; another filter is a part of the name.
bool nameMatches(const std::string &name,
                 const std::vector<std::string> &filters);

// An error message that lists tests with the same name, which a filter or the
// failure log could not tell apart; empty if there are none.
std::string duplicateNames(const std::vector<TestCase> &tests);

// Runs one test in this process.
TestResult runOneTest(const TestCase &test);

} // namespace ut

#endif // OSXCROSS_UNIT_TESTS_FRAMEWORK_RUNNER_H

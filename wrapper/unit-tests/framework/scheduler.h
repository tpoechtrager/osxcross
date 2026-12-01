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

#ifndef OSXCROSS_UNIT_TESTS_FRAMEWORK_SCHEDULER_H
#define OSXCROSS_UNIT_TESTS_FRAMEWORK_SCHEDULER_H

// Internal: runs the selected tests and gives the results to the reporter.
//
// Each test runs in a child process of its own, and up to `jobs` children run
// at the same time. A child sends its result through a pipe, and its output
// goes into a second pipe, so only this process writes to the terminal. A
// test that crashes, calls exit() or hangs ends its child only; it is
// reported as failed and the run goes on. Each child has a process group of
// its own, which also holds the processes that its test starts: they end
// with it, and when the run is interrupted or stopped.

#include <cstddef>
#include <string>
#include <vector>

#include "framework/report.h"
#include "framework/runner.h"

namespace ut {

struct RunOptions {
  RunOptions() : jobs(1), fork(true) {}

  // The number of tests that run at the same time.
  size_t jobs;
  // If false, the tests run one after another in this process, for example in a
  // debugger.
  bool fork;
};

// The maximum number of tests that run at the same time.
constexpr size_t MaxJobs = 4096;

// How long a test may run in its child, in seconds. The value is multiplied by
// UT_TIMEOUT_FACTOR.
constexpr double TestTimeoutSeconds = 300.0;

// Runs the tests. Returns the exit status of the run.
int runTests(const std::vector<TestCase> &tests, const ReportOptions &report,
             const RunOptions &run);

namespace detail {

// The record of a result that a child sends through its pipe.
std::string serializeResult(const TestResult &result);

enum class RecordStatus { COMPLETE, INCOMPLETE, MALFORMED };

// Reads a record into result. Returns INCOMPLETE if data holds only the start
// of a record, as when the child ended while it sent the record.
RecordStatus deserializeResult(const std::string &data, TestResult &result);

} // namespace detail

} // namespace ut

#endif // OSXCROSS_UNIT_TESTS_FRAMEWORK_SCHEDULER_H

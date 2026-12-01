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

#ifndef OSXCROSS_UNIT_TESTS_FRAMEWORK_REPORT_H
#define OSXCROSS_UNIT_TESTS_FRAMEWORK_REPORT_H

// Internal: the output of the runner. That is the status line of the running
// test, one line per result, the summary and the failure log. The reporter
// receives the results in the order in which the tests finish.

#include <sstream>
#include <string>

#include "framework/runner.h"

namespace ut {

struct ReportOptions {
  ReportOptions() : verbose(false), color(false), liveStatus(false) {}

  bool verbose;
  bool color;
  // Show the running test in a line at the bottom of the terminal.
  bool liveStatus;
  // The file for the failures; empty for none.
  std::string failureLog;
};

class Reporter {
public:
  Reporter(const ReportOptions &options, size_t total);

  // A test starts.
  void started(const TestCase &test);
  // A test is done. The tests are numbered in the order of completion.
  void finished(const TestCase &test, const TestResult &result);
  // Writes the summary and the failure log. Returns the exit status of the
  // run: 1 if a test failed or passed unexpectedly, otherwise 0.
  int finish();

  Reporter(const Reporter &) = delete;
  Reporter &operator=(const Reporter &) = delete;

private:
  std::string label(size_t index, const std::string &name) const;
  void showStatus(const std::string &text);
  void clearStatus();

  ReportOptions options;
  size_t total;
  size_t done;
  int passed, failed, xfail, xpass, skipped;
  double start;
  bool statusShown;
  std::string failures;
};

// Shows the cursor again when the program ends.
void showCursor();

// From now on, the handlers of the signals that end or stop the run (SIGINT,
// SIGTERM, SIGHUP, SIGQUIT and SIGTSTP) only record the signal, and the caller
// handles it after takeSignal(). A signal handler must not write files or wait
// for processes. SIGABRT and any further signal that ends the run end the
// process at once, also while the caller is handling the first one. onAbort
// runs before that and must be async-signal-safe.
void deferSignals(void (*onAbort)());

// Makes the handlers act immediately again, also on a signal that is still
// recorded.
void endDeferral();

// Returns and clears the recorded signal: a signal that ends the run, otherwise
// SIGTSTP for a stop, otherwise 0.
int takeSignal();

// Shows the cursor and ends the process by sig, as its default action does.
[[noreturn]] void endBySignal(int sig);

// Shows the cursor and stops the process, as Ctrl-Z does. Returns when it
// continues, with the cursor hidden again if it was.
void stopBySignal();

} // namespace ut

#endif // OSXCROSS_UNIT_TESTS_FRAMEWORK_REPORT_H

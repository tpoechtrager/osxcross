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

#include "framework/report.h"

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <iostream>

#include <sys/ioctl.h>
#include <unistd.h>

#include "framework/files.h"

namespace ut {

namespace {

double nowSeconds() {
  return std::chrono::duration<double>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

const char *const Green = "32";
const char *const Red = "1;31";
const char *const Yellow = "33";
const char *const Magenta = "35";
const char *const Gray = "90";

// The cursor is hidden while the status is shown; otherwise it jumps to the
// end of each new status and flickers there. Only the runner itself shows it
// again, not a child of EXPECT_EXIT that inherited the state.
volatile sig_atomic_t cursorHidden = 0;
pid_t runnerPid = 0;

// See deferSignals().
volatile sig_atomic_t deferred = 0;
volatile sig_atomic_t pendingEnd = 0;
// Set by the first signal that ends the run. Any further such signal then ends
// the process at once, also while the caller is still ending the tests.
volatile sig_atomic_t cancelling = 0;
volatile sig_atomic_t pendingStop = 0;
void (*abortHook)() = nullptr;

void writeOut(const char *text) {
  const ssize_t written = write(STDOUT_FILENO, text, strlen(text));
  (void)written;
}

// The signals that end the run.
const int FatalSignals[] = {SIGINT, SIGTERM, SIGHUP, SIGQUIT, SIGABRT};

void setAction(int sig, void (*handler)(int), bool blockFatal = false) {
  struct sigaction action;
  memset(&action, 0, sizeof(action));
  action.sa_handler = handler;
  sigemptyset(&action.sa_mask);

  if (blockFatal) {
    for (const int fatal : FatalSignals)
      sigaddset(&action.sa_mask, fatal);
  }

  sigaction(sig, &action, nullptr);
}

// Lets the signal take its default action. This uses kill() rather than
// raise(), because a coverage build replaces raise() with a function that
// writes the profile first, which must not happen in a signal handler. Inside a
// handler, the signal is blocked and takes effect when the handler returns.
void endNow(int sig) {
  showCursor();
  setAction(sig, SIG_DFL);
  kill(getpid(), sig);
}

void onFatalSignal(int sig) {
  const int savedErrno = errno;

  if (deferred && !cancelling && sig != SIGABRT) {
    cancelling = 1;
    pendingEnd = sig;
    errno = savedErrno;
    return;
  }

  if (deferred && abortHook)
    abortHook();

  endNow(sig);
  errno = savedErrno;
}

void onStop(int);

// Ctrl-Z: show the cursor before the shell gets the terminal back, stop, and
// hide the cursor again when the run continues.
void stopNow() {
  const bool wasHidden = cursorHidden != 0;
  showCursor();
  setAction(SIGTSTP, SIG_DFL);

  sigset_t unblock;
  sigemptyset(&unblock);
  sigaddset(&unblock, SIGTSTP);
  sigprocmask(SIG_UNBLOCK, &unblock, nullptr);
  kill(getpid(), SIGTSTP);

  // The process has been continued.
  setAction(SIGTSTP, onStop);

  if (wasHidden && !cursorHidden) {
    writeOut("\033[?25l");
    cursorHidden = 1;
  }
}

void onStop(int) {
  const int savedErrno = errno;

  if (deferred)
    pendingStop = 1;
  else
    stopNow();

  errno = savedErrno;
}

void installHandlers() {
  static bool installed = false;

  if (installed)
    return;

  installed = true;
  runnerPid = getpid();

  // The other signals that end the run wait until the handler has
  // decided, so that they cannot replace the signal that it records.
  for (const int sig : FatalSignals)
    setAction(sig, onFatalSignal, /*blockFatal=*/true);

  setAction(SIGTSTP, onStop);
}

void hideCursor() {
  if (cursorHidden)
    return;

  installHandlers();

  // Shows the cursor again if a test in this process calls exit().
  static bool exitHookSet = false;

  if (!exitHookSet) {
    exitHookSet = true;
    atexit(showCursor);
  }

  writeOut("\033[?25l");
  cursorHidden = 1;
}

// The width of the terminal, so that the status does not wrap; 80 if it is
// unknown.
size_t terminalWidth() {
  struct winsize size;

  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 0)
    return size.ws_col;

  return 80;
}

} // unnamed namespace

void deferSignals(void (*onAbort)()) {
  installHandlers();
  abortHook = onAbort;
  deferred = 1;
}

void endDeferral() {
  deferred = 0;
  abortHook = nullptr;

  if (const int sig = takeSignal()) {
    if (sig == SIGTSTP)
      stopNow();
    else
      endBySignal(sig);
  }
}

int takeSignal() {
  if (const int sig = pendingEnd) {
    pendingEnd = 0;
    return sig;
  }

  if (pendingStop) {
    pendingStop = 0;
    return SIGTSTP;
  }

  return 0;
}

void endBySignal(int sig) {
  endNow(sig);

  sigset_t unblock;
  sigemptyset(&unblock);
  sigaddset(&unblock, sig);
  sigprocmask(SIG_UNBLOCK, &unblock, nullptr);
  // Only for a signal whose default action does not end the process.
  _exit(128 + sig);
}

void stopBySignal() { stopNow(); }

void showCursor() {
  if (!cursorHidden || getpid() != runnerPid)
    return;

  writeOut("\033[?25h");
  cursorHidden = 0;
}

namespace {

// Colors the bracket of a result line and the summary. Nothing else is colored,
// so the text and layout are the same without colors.
std::string paint(bool color, const char *code, const std::string &text) {
  return color ? std::string("\033[") + code + "m" + text + "\033[0m" : text;
}

} // unnamed namespace

Reporter::Reporter(const ReportOptions &options, size_t total)
    : options(options), total(total), done(0), passed(0), failed(0), xfail(0),
      xpass(0), skipped(0), start(nowSeconds()), statusShown(false) {}

std::string Reporter::label(size_t index, const std::string &name) const {
  const std::string number = std::to_string(index);
  const std::string count = std::to_string(total);
  return " [" + std::string(count.size() - number.size(), ' ') + number + "/" +
         count + "] " + name;
}

void Reporter::showStatus(const std::string &text) {
  if (!options.liveStatus)
    return;

  hideCursor();

  const size_t width = terminalWidth() - 1;
  std::cout << "\r" << text.substr(0, width) << "\033[K" << std::flush;
  statusShown = true;
}

// Removes the status, so that a result line can take its place.
void Reporter::clearStatus() {
  if (!statusShown)
    return;

  std::cout << "\r\033[K" << std::flush;
  statusShown = false;
}

void Reporter::started(const TestCase &test) {
  // The number of the test that runs now.
  showStatus(label(done + 1, test.name).substr(1));
}

void Reporter::finished(const TestCase &test, const TestResult &result) {
  ++done;
  const std::string line = label(done, test.name);
  std::string details = result.details;

  if (!result.keptDirectory.empty())
    details += "  (kept: " + displayPath(result.keptDirectory) + ")\n";

  // A result that has a line of its own replaces the status; the status of
  // the next test then follows below it.
  if (options.verbose || result.outcome != Outcome::PASSED)
    clearStatus();

  // Each line is formatted once: the bracket and the rest, for the terminal
  // and for the failure log.
  std::string bracket, rest;
  const char *color = nullptr;

  switch (result.outcome) {
  case Outcome::PASSED:
    ++passed;

    if (options.verbose) {
      bracket = "[       OK ]";
      color = Green;
      rest = line + " (" + std::to_string(result.milliseconds) + " ms)\n";
    }
    break;
  case Outcome::FAILED:
    ++failed;
    bracket = "[  FAILED  ]";
    color = Red;
    rest = line + "\n" + details;
    failures += bracket + rest;
    break;
  case Outcome::XFAIL:
    ++xfail;
    bracket = "[    XFAIL ]";
    color = Yellow;
    rest = line + " (" + test.xfail + ")\n" + (options.verbose ? details : "");
    break;
  case Outcome::XPASS:
    ++xpass;
    bracket = "[    XPASS ]";
    color = Magenta;
    rest = line + " (" + test.xfail +
           "): passes now, remove the xfail marker\n";
    failures += bracket + rest;
    break;
  case Outcome::SKIPPED:
    ++skipped;
    bracket = "[  SKIPPED ]";
    color = Gray;
    rest = line + ": " + details + "\n";
    break;
  }

  if (!bracket.empty())
    std::cout << paint(options.color, color, bracket) << rest << std::flush;
}

int Reporter::finish() {
  clearStatus();
  showCursor();

  std::ostringstream summary;
  summary << "passed " << passed << ", failed " << failed << ", xfail "
          << xfail << ", xpass " << xpass << ", skipped " << skipped << " ("
          << static_cast<int>((nowSeconds() - start) * 1000) << " ms)";
  const bool bad = failed || xpass;
  std::cout << paint(options.color, bad ? Red : Green, summary.str())
            << std::endl;

  if (options.failureLog.empty())
    return bad ? 1 : 0;

  if (!bad) {
    unlink(options.failureLog.c_str());
    return 0;
  }

  if (writeFile(options.failureLog,
                failures + "\n" + summary.str() + "\n", 0600))
    std::cout << "Failure log written to "
              << displayPath(options.failureLog) << std::endl;
  else
    std::cerr << "Could not write the failure log\n";

  return 1;
}

} // namespace ut

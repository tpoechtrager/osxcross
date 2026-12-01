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

#include "framework/scheduler.h"

#include <cerrno>
#include <chrono>
#include <climits>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>

#include <fcntl.h>
#include <poll.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "framework/process.h"

namespace ut {

namespace {

double nowSeconds() {
  return std::chrono::duration<double>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

// Read at most this many bytes from one pipe before checking the other pipes,
// the deadlines and the ended children again.
constexpr size_t ReadChunk = 65536;
// How many bytes of the end of the output of a test are kept for its failure
// report.
constexpr size_t OutputTailSize = 4000;
// Read at most this many bytes from a pipe after its child has ended. A process
// that the test started may still write to it.
constexpr size_t DrainLimit = 1 << 20;
// The maximum size of a result. Longer failure messages of a test would exhaust
// the memory of the runner.
constexpr size_t MaxResultSize = 64 << 20;

// The signals that the runner handles, which end the run or stop it. They
// are blocked while a child is started, so that the child is registered
// before a handler can run.
const int HandledSignals[] = {SIGINT,  SIGTERM, SIGHUP,
                              SIGQUIT, SIGABRT, SIGTSTP};

// The PIDs of the running children, which are also their process groups,
// for a signal handler that ends the run at once; 0 marks a free entry. An
// entry is cleared before its child is reaped, so that the ID cannot belong
// to another process yet.
volatile sig_atomic_t runningGroups[MaxJobs];

void killAllGroups() {
  for (size_t i = 0; i < MaxJobs; ++i) {
    const pid_t pid = runningGroups[i];

    // The child itself, too, if it has not made its group yet.
    if (pid > 0) {
      kill(-pid, SIGKILL);
      kill(pid, SIGKILL);
    }
  }
}

//
// The result record
//

// The result of a child goes through its pipe as fields that each start
// with their length, so that the text of a field may contain anything.
void addField(std::string &data, const std::string &field) {
  data += std::to_string(field.size()) + "\n" + field;
}

// Parses a number that consists of decimal digits only and is at most max.
bool parseNumber(const std::string &text, size_t max, size_t &value) {
  if (text.empty())
    return false;

  value = 0;

  for (const char c : text) {
    if (c < '0' || c > '9')
      return false;

    const size_t digit = static_cast<size_t>(c - '0');

    if (digit > max || value > (max - digit) / 10)
      return false;

    value = value * 10 + digit;
  }

  return true;
}

detail::RecordStatus readField(const std::string &data, size_t &pos,
                               std::string &field) {
  const size_t end = data.find('\n', pos);

  if (end == std::string::npos) {
    return data.find_first_not_of("0123456789", pos) == std::string::npos
               ? detail::RecordStatus::INCOMPLETE
               : detail::RecordStatus::MALFORMED;
  }

  size_t size = 0;

  if (!parseNumber(data.substr(pos, end - pos), SIZE_MAX, size))
    return detail::RecordStatus::MALFORMED;

  if (size > data.size() - (end + 1))
    return detail::RecordStatus::INCOMPLETE;

  field = data.substr(end + 1, size);
  pos = end + 1 + size;
  return detail::RecordStatus::COMPLETE;
}

void writeAll(int fd, const std::string &data) {
  size_t written = 0;

  while (written < data.size()) {
    const ssize_t n = write(fd, data.data() + written, data.size() - written);

    if (n < 0 && errno == EINTR)
      continue;

    if (n <= 0)
      return;

    written += static_cast<size_t>(n);
  }
}

// Reads up to ReadChunk bytes that the pipe has now into buffer. Closes the
// pipe and sets fd to -1 at its end. Returns the number of bytes read.
size_t readChunk(int &fd, char *buffer) {
  while (fd >= 0) {
    const ssize_t n = read(fd, buffer, ReadChunk);

    if (n > 0)
      return static_cast<size_t>(n);

    if (n < 0 && errno == EINTR)
      continue;

    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
      return 0;

    close(fd);
    fd = -1;
  }

  return 0;
}

void closeFd(int &fd) {
  if (fd >= 0) {
    close(fd);
    fd = -1;
  }
}

// The end of the output of a test, and how many bytes came before it.
struct OutputTail {
  OutputTail() : dropped(0) {}

  void append(const char *data, size_t size) {
    text.append(data, size);

    if (text.size() > 2 * OutputTailSize) {
      const size_t extra = text.size() - OutputTailSize;
      text.erase(0, extra);
      dropped += extra;
    }
  }

  // The kept output, which shows what the test did last.
  std::string str() const {
    if (text.empty())
      return "";

    std::string tail = text;

    if (tail.size() > OutputTailSize)
      tail.erase(0, tail.size() - OutputTailSize);

    if (dropped || tail.size() < text.size())
      tail = "...\n" + tail;

    if (tail[tail.size() - 1] != '\n')
      tail += '\n';

    return "    output of the test:\n" + tail;
  }

  std::string text;
  size_t dropped;
};

// A test that runs in a child process.
struct Child {
  Child()
      : test(nullptr), pid(-1), slot(0), outFd(-1), resultFd(-1),
        resultTooLarge(false), deadline(0), start(0), timedOut(false) {}

  const TestCase *test;
  pid_t pid;    // also its process group
  size_t slot;  // its entry in runningGroups
  int outFd;    // its standard output and standard error
  int resultFd; // its result
  OutputTail out;
  std::string result;
  bool resultTooLarge;
  double deadline;
  double start;
  bool timedOut;
};

char readBuffer[ReadChunk];

// Reads at most one chunk of the output that the pipe of the child has now.
// Returns the number of bytes read.
size_t readOutput(Child &child) {
  const size_t n = readChunk(child.outFd, readBuffer);
  child.out.append(readBuffer, n);
  return n;
}

// The same for the result.
size_t readResult(Child &child) {
  const size_t n = readChunk(child.resultFd, readBuffer);

  if (child.result.size() + n > MaxResultSize) {
    child.resultTooLarge = true;
    closeFd(child.resultFd);
  } else {
    child.result.append(readBuffer, n);
  }

  return n;
}

// Reads what is left in the pipes of a child that has ended, and closes them. A
// process that the test started may still write output, so at most DrainLimit
// bytes of it are read. The result pipe is read until it is empty or the result
// exceeds MaxResultSize.
void drainChild(Child &child) {
  for (size_t taken = 0; taken < DrainLimit;) {
    const size_t n = readOutput(child);

    if (!n)
      break;

    taken += n;
  }

  while (readResult(child)) {
  }

  closeFd(child.outFd);
  closeFd(child.resultFd);
}

//
// The child
//

// Moves a descriptor of the child above 0, 1 and 2, which the child replaces
// next. Returns the new descriptor, or -1 on an error.
int aboveStandardFds(int fd) {
  return fd > STDERR_FILENO ? fd : fcntl(fd, F_DUPFD, STDERR_FILENO + 1);
}

[[noreturn]] void childSetupFailed(int outFd, const char *operation) {
  const std::string message =
      std::string("unit-tests: cannot set up the process of the test: ") +
      operation + ": " + strerror(errno) + "\n";
  const ssize_t written = write(outFd, message.data(), message.size());
  (void)written;
  _exit(125);
}

// The child: runs the test and writes its result. The output of the test
// goes into a pipe, so that it cannot get between the lines of the runner.
[[noreturn]] void runChild(const TestCase &test,
                           const std::vector<Child> &running, int outFd,
                           int resultFd, const sigset_t &mask) {
  if (setpgid(0, 0) != 0)
    childSetupFailed(outFd, "setpgid");

  // The handlers of the runner would signal the groups of the other tests
  // and write to the terminal.
  for (const int sig : HandledSignals)
    signal(sig, SIG_DFL);

  for (size_t i = 0; i < MaxJobs; ++i)
    runningGroups[i] = 0;

  if (sigprocmask(SIG_SETMASK, &mask, nullptr) != 0)
    childSetupFailed(outFd, "sigprocmask");

  // The pipes of the other tests must not stay open in this one.
  for (const Child &other : running) {
    if (other.outFd >= 0)
      close(other.outFd);

    if (other.resultFd >= 0)
      close(other.resultFd);
  }

  outFd = aboveStandardFds(outFd);
  resultFd = aboveStandardFds(resultFd);

  if (outFd < 0 || resultFd < 0)
    childSetupFailed(outFd, "fcntl");

  const int null = open("/dev/null", O_RDONLY);

  if (null < 0)
    childSetupFailed(outFd, "open /dev/null");

  if (null != STDIN_FILENO) {
    if (dup2(null, STDIN_FILENO) < 0)
      childSetupFailed(outFd, "dup2");

    close(null);
  }

  if (dup2(outFd, STDOUT_FILENO) < 0 || dup2(outFd, STDERR_FILENO) < 0)
    childSetupFailed(outFd, "dup2");

  close(outFd);

  // Programs that the test starts must not keep the result pipe open.
  if (fcntl(resultFd, F_SETFD, FD_CLOEXEC) < 0)
    childSetupFailed(STDERR_FILENO, "fcntl");

  const TestResult result = runOneTest(test);
  std::cout.flush();
  std::cerr.flush();
  writeAll(resultFd, detail::serializeResult(result));
  close(resultFd);
  detail::exitChild(0);
}

enum class Start { STARTED, NO_RESOURCES, FAILED };

// True for a lack of descriptors or processes, which a running child may
// relieve when it ends.
bool isShortage(int error) {
  return error == EMFILE || error == ENFILE || error == EAGAIN;
}

// Looks whether a child has ended, without reaping it; info.si_pid is 0 if
// it runs. Returns false on an error. ECHILD means that the child is gone:
// another waiter has reaped it, and its ID may belong to another process.
bool peek(pid_t pid, siginfo_t &info) {
  for (;;) {
    // XNU leaves info as it is if the child runs.
    memset(&info, 0, sizeof(info));

    if (waitid(P_PID, static_cast<id_t>(pid), &info,
               WEXITED | WNOHANG | WNOWAIT) == 0)
      return true;

    if (errno != EINTR)
      return false;
  }
}

// Waits for a child that has ended or has been killed.
bool reap(pid_t pid, int &status) {
  for (;;) {
    if (waitpid(pid, &status, 0) == pid)
      return true;

    if (errno != EINTR)
      return false;
  }
}

// Makes the child the leader of a process group of its own, as the child
// does itself; whichever comes first makes the group. The call fails if the
// child has already started a program or ended; its group then shows
// whether it has made it. A child that ended before it made its group has
// run no test.
bool makeGroup(pid_t pid) {
  if (setpgid(pid, pid) == 0)
    return true;

  if (errno != EACCES && errno != ESRCH)
    return false;

  const pid_t group = getpgid(pid);
  return group == pid || (group < 0 && errno == ESRCH);
}

bool setReadEnd(int fd) {
  const int flags = fcntl(fd, F_GETFL);
  return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0 &&
         fcntl(fd, F_SETFD, FD_CLOEXEC) == 0;
}

// Starts a child for the test. On an error, operation names what failed,
// and errno says why.
Start startChild(const TestCase &test, const std::vector<Child> &running,
                 Child &child, const char *&operation) {
  int outPipe[2] = {-1, -1}, resultPipe[2] = {-1, -1};
  operation = "pipe";

  if (pipe(outPipe) != 0)
    return isShortage(errno) ? Start::NO_RESOURCES : Start::FAILED;

  if (pipe(resultPipe) != 0) {
    const int error = errno;
    closeFd(outPipe[0]);
    closeFd(outPipe[1]);
    errno = error;
    return isShortage(error) ? Start::NO_RESOURCES : Start::FAILED;
  }

  // Without O_NONBLOCK, the runner would wait on the empty pipe of a child
  // that still runs.
  if (!setReadEnd(outPipe[0]) || !setReadEnd(resultPipe[0])) {
    const int error = errno;

    for (int *fd : {&outPipe[0], &outPipe[1], &resultPipe[0], &resultPipe[1]})
      closeFd(*fd);

    operation = "fcntl";
    errno = error;
    return Start::FAILED;
  }

  size_t slot = 0;

  while (runningGroups[slot] != 0)
    ++slot;

  sigset_t block, mask;
  sigemptyset(&block);

  for (const int sig : HandledSignals)
    sigaddset(&block, sig);

  if (sigprocmask(SIG_BLOCK, &block, &mask) != 0) {
    const int error = errno;

    for (int *fd : {&outPipe[0], &outPipe[1], &resultPipe[0], &resultPipe[1]})
      closeFd(*fd);

    operation = "sigprocmask";
    errno = error;
    return Start::FAILED;
  }

  std::cout.flush();
  std::cerr.flush();
  const pid_t pid = fork();

  if (pid == 0) {
    close(outPipe[0]);
    close(resultPipe[0]);
    runChild(test, running, outPipe[1], resultPipe[1], mask);
  }

  int error = errno;
  const char *failed = pid < 0 ? "fork" : nullptr;

  if (pid > 0) {
    runningGroups[slot] = pid;

    if (!makeGroup(pid)) {
      error = errno;
      failed = "setpgid";
    }
  }

  if (sigprocmask(SIG_SETMASK, &mask, nullptr) != 0 && !failed) {
    error = errno;
    failed = "sigprocmask";
  }

  if (failed) {
    operation = failed;

    if (pid > 0) {
      // No other process has the ID of the child before it is reaped, so
      // the signal can only reach a group that the child has made.
      kill(-pid, SIGKILL);
      kill(pid, SIGKILL);
      runningGroups[slot] = 0;
      int status = 0;
      reap(pid, status);
    }

    for (int *fd : {&outPipe[0], &outPipe[1], &resultPipe[0], &resultPipe[1]})
      closeFd(*fd);

    errno = error;
    return pid < 0 && isShortage(error) ? Start::NO_RESOURCES
                                        : Start::FAILED;
  }

  close(outPipe[1]);
  close(resultPipe[1]);

  child.test = &test;
  child.pid = pid;
  child.slot = slot;
  child.outFd = outPipe[0];
  child.resultFd = resultPipe[0];
  child.start = nowSeconds();
  child.deadline =
      child.start + TestTimeoutSeconds * detail::timeoutFactor();
  return Start::STARTED;
}

// Ends a child and what its test started, and waits for it. A child that is
// gone is not signaled.
void endChild(Child &child) {
  siginfo_t info;

  if (peek(child.pid, info) || errno != ECHILD) {
    kill(-child.pid, SIGKILL);
    kill(child.pid, SIGKILL);
  }

  runningGroups[child.slot] = 0;
  int status = 0;
  reap(child.pid, status);
  closeFd(child.outFd);
  closeFd(child.resultFd);
}

// The result of a child that has ended with the given status. Its record
// counts only if it exited with 0 in time; otherwise the test has failed,
// and the details of a record that it sent say what it found until then.
TestResult resultOf(const Child &child, int status) {
  TestResult sent;
  const detail::RecordStatus record = child.resultTooLarge
                                          ? detail::RecordStatus::MALFORMED
                                          : detail::deserializeResult(
                                                child.result, sent);
  const bool complete = record == detail::RecordStatus::COMPLETE;
  const bool exited = WIFEXITED(status) && WEXITSTATUS(status) == 0;

  if (complete && exited && !child.timedOut) {
    sent.name = child.test->name;

    // The output of a passed test is not shown, as in a run in one process
    // where a test captures what it checks.
    if (sent.outcome == Outcome::FAILED)
      sent.details += child.out.str();

    return sent;
  }

  TestResult result;
  result.name = child.test->name;
  result.outcome = Outcome::FAILED;
  result.milliseconds = static_cast<int>((nowSeconds() - child.start) * 1000);
  std::string how;

  if (child.timedOut) {
    std::ostringstream seconds;
    seconds << TestTimeoutSeconds * detail::timeoutFactor();
    how = "the test did not end within " + seconds.str() +
          " seconds and was killed";
  } else if (WIFSIGNALED(status)) {
    const int sig = WTERMSIG(status);
    const char *name = strsignal(sig);
    how = "the test was ended by signal " + std::to_string(sig) +
          (name ? std::string(" (") + name + ")" : std::string());
  } else if (!exited) {
    how = "the test ended its process with exit status " +
          std::to_string(WEXITSTATUS(status)) +
          (complete ? " after it had sent its result"
                    : " before it had a result");
  } else if (child.resultTooLarge) {
    how = "the result of the test is larger than " +
          std::to_string(MaxResultSize >> 20) + " MiB";
  } else if (record == detail::RecordStatus::MALFORMED) {
    how = "the result of the test is malformed";
  } else {
    how = "the test ended its process with exit status 0 before it had a "
          "result";
  }

  result.details = "  " + displayPath(child.test->file) + ":" +
                   std::to_string(child.test->line) + ": " + how + "\n";

  if (complete) {
    result.details += sent.details;
    result.keptDirectory = sent.keptDirectory;
  }

  result.details += child.out.str();
  return result;
}

// Drops a child that is gone, without a signal.
void forgetChild(std::vector<Child> &running, size_t i) {
  Child &child = running[i];
  runningGroups[child.slot] = 0;
  closeFd(child.outFd);
  closeFd(child.resultFd);
  running.erase(running.begin() + static_cast<std::ptrdiff_t>(i));
}

// Ends the run after an error of the runner itself: the running tests are
// ended, and the summary has the results so far.
int abortRun(std::vector<Child> &running, Reporter &reporter,
             const char *operation, int error) {
  for (Child &child : running)
    endChild(child);

  running.clear();
  reporter.finish();
  std::cerr << "unit-tests: " << operation
            << " failed: " << strerror(error) << "; the run is aborted\n";
  return 2;
}

void sleepMilliseconds(long milliseconds) { // NOLINT(google-runtime-int)
  struct timespec delay;
  delay.tv_sec = 0;
  delay.tv_nsec = milliseconds * 1000000;
  nanosleep(&delay, nullptr);
}

// Acts on a signal that the handlers have recorded.
void handleSignal(int sig, std::vector<Child> &running) {
  if (!sig)
    return;

  if (sig != SIGTSTP) {
    for (Child &child : running)
      endChild(child);

    endBySignal(sig);
  }

  for (const Child &child : running)
    kill(-child.pid, SIGTSTP);

  const double stopped = nowSeconds();
  stopBySignal();

  // The time of the stop does not count against the tests.
  const double pause = nowSeconds() - stopped;

  for (Child &child : running) {
    child.deadline += pause;
    kill(-child.pid, SIGCONT);
  }
}

int schedule(const std::vector<TestCase> &tests, Reporter &reporter,
             size_t jobs) {
  std::vector<Child> running;
  size_t next = 0;
  // Out of descriptors or processes: no new child until one has ended.
  bool waitForSlot = false;

  while (next < tests.size() || !running.empty()) {
    while (!waitForSlot && running.size() < jobs && next < tests.size()) {
      // A signal that came while the last child was started ends the run
      // before the next one starts.
      handleSignal(takeSignal(), running);
      Child child;
      const char *operation = nullptr;
      const Start started = startChild(tests[next], running, child, operation);

      if (started == Start::NO_RESOURCES && !running.empty()) {
        waitForSlot = true;
        break;
      }

      if (started != Start::STARTED)
        return abortRun(running, reporter, operation, errno);

      reporter.started(tests[next]);
      running.push_back(child);
      ++next;
    }

    std::vector<pollfd> fds;

    for (const Child &child : running) {
      for (int fd : {child.outFd, child.resultFd}) {
        if (fd >= 0) {
          pollfd entry = {fd, POLLIN, 0};
          fds.push_back(entry);
        }
      }
    }

    handleSignal(takeSignal(), running);

    // A child that has ended is found by waitid(); its pipes may still be
    // open in a process that it started. The timeout also limits how long
    // a recorded signal waits.
    if (poll(fds.data(), fds.size(), 50) < 0) {
      if (errno == EAGAIN)
        sleepMilliseconds(10);
      else if (errno != EINTR)
        return abortRun(running, reporter, "poll", errno);
    }

    handleSignal(takeSignal(), running);

    const double now = nowSeconds();
    bool finishedOne = false;

    for (size_t i = 0; i < running.size();) {
      Child &child = running[i];
      readOutput(child);
      readResult(child);

      // The child is not reaped yet: until its group has been killed and
      // its entry cleared, no other process can have its ID.
      siginfo_t info;

      if (!peek(child.pid, info)) {
        const int error = errno;

        if (error == ECHILD)
          forgetChild(running, i);

        return abortRun(running, reporter, "waitid", error);
      }

      if (info.si_pid == 0) {
        if (!child.timedOut && now > child.deadline) {
          kill(-child.pid, SIGKILL);
          kill(child.pid, SIGKILL);
          child.timedOut = true;
        }

        ++i;
        continue;
      }

      // What the test started and left running ends with it.
      kill(-child.pid, SIGKILL);
      runningGroups[child.slot] = 0;
      int status = 0;

      if (!reap(child.pid, status)) {
        const int error = errno;
        forgetChild(running, i);
        return abortRun(running, reporter, "waitpid", error);
      }

      drainChild(child);
      reporter.finished(*child.test, resultOf(child, status));
      running.erase(running.begin() + static_cast<std::ptrdiff_t>(i));
      finishedOne = true;
      waitForSlot = false;
    }

    // The status shows a test that still runs.
    if (finishedOne && !running.empty() && next >= tests.size())
      reporter.started(*running.front().test);
  }

  return reporter.finish();
}

int runInChildren(const std::vector<TestCase> &tests, Reporter &reporter,
                  size_t jobs) {
  deferSignals(killAllGroups);
  const int status = schedule(tests, reporter, jobs);
  endDeferral();
  return status;
}

} // unnamed namespace

namespace detail {

std::string serializeResult(const TestResult &result) {
  std::string data;
  addField(data, std::to_string(static_cast<int>(result.outcome)));
  addField(data, std::to_string(result.milliseconds));
  addField(data, result.details);
  addField(data, result.keptDirectory);
  return data;
}

RecordStatus deserializeResult(const std::string &data, TestResult &result) {
  std::string fields[4];
  size_t pos = 0;

  for (std::string &field : fields) {
    const RecordStatus status = readField(data, pos, field);

    if (status != RecordStatus::COMPLETE)
      return status;
  }

  size_t outcome = 0, milliseconds = 0;

  if (pos != data.size() ||
      !parseNumber(fields[0], static_cast<size_t>(Outcome::SKIPPED),
                   outcome) ||
      !parseNumber(fields[1], INT_MAX, milliseconds))
    return RecordStatus::MALFORMED;

  result.outcome = static_cast<Outcome>(outcome);
  result.milliseconds = static_cast<int>(milliseconds);
  result.details = fields[2];
  result.keptDirectory = fields[3];
  return RecordStatus::COMPLETE;
}

} // namespace detail

int runTests(const std::vector<TestCase> &tests, const ReportOptions &report,
             const RunOptions &run) {
  Reporter reporter(report, tests.size());

  if (run.fork) {
    const size_t jobs = run.jobs < 1        ? 1
                        : run.jobs > MaxJobs ? MaxJobs
                                             : run.jobs;
    return runInChildren(tests, reporter, jobs);
  }

  for (const TestCase &test : tests) {
    reporter.started(test);
    reporter.finished(test, runOneTest(test));
  }

  return reporter.finish();
}

} // namespace ut

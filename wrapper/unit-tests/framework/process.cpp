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

#include "framework/process.h"

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>

#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "framework/files.h"
#include "framework/runner.h"
#include "framework/test.h"

// The profile runtime of a coverage build writes the data of a process that
// ends with _exit() or by a signal only if it is asked to.
#ifdef __LLVM_INSTR_PROFILE_GENERATE
// The name is given by the profile runtime.
// NOLINTNEXTLINE(readability-identifier-naming)
extern "C" int __llvm_profile_write_file(void);
#endif

namespace ut {

namespace {

double nowSeconds() {
  return std::chrono::duration<double>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

void closeFd(int &fd) {
  if (fd >= 0) {
    close(fd);
    fd = -1;
  }
}

void setNonBlocking(int fd) {
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
}

void setCloseOnExec(int fd) { fcntl(fd, F_SETFD, FD_CLOEXEC); }

// The poll() timeout for the time left until a deadline. It is at most one
// second, so that a distant deadline does not overflow the int.
int pollMilliseconds(double left) {
  if (left >= 1.0)
    return 1000;

  return left > 0 ? static_cast<int>(left * 1000) + 1 : 1;
}

// The value of NAME in env ("NAME=value" entries); empty if there is none.
std::string envValue(const std::vector<std::string> &env,
                     const std::string &name) {
  const std::string prefix = name + "=";

  for (const std::string &entry : env) {
    if (!entry.compare(0, prefix.size(), prefix))
      return entry.substr(prefix.size());
  }

  return std::string();
}

// The path of program: itself if it contains a '/', otherwise the first
// executable file with this name in PATH.
std::string findProgram(const std::string &program,
                        const std::vector<std::string> &env) {
  if (program.find('/') != std::string::npos)
    return program;

  const std::string path = envValue(env, "PATH");
  size_t start = 0;

  while (start <= path.size()) {
    size_t end = path.find(':', start);

    if (end == std::string::npos)
      end = path.size();

    if (end > start) {
      const std::string candidate =
          path.substr(start, end - start) + "/" + program;

      if (!access(candidate.c_str(), X_OK))
        return candidate;
    }

    start = end + 1;
  }

  return program;
}

// Reads a chunk so the caller can check its deadline between reads, even
// if the child writes continuously. Returns false at the end of the data.
bool readAvailable(int fd, std::string &text) {
  char buf[4096];

  for (;;) {
    const ssize_t n = read(fd, buf, sizeof(buf));

    if (n > 0) {
      text.append(buf, static_cast<size_t>(n));
      return true;
    } else if (n == 0) {
      return false;
    } else if (errno == EINTR) {
      continue;
    } else {
      return errno == EAGAIN || errno == EWOULDBLOCK;
    }
  }
}

// The child can close its pipes before it exits. Keep the same deadline
// while waiting for it, then reap it even when we had to kill it.
bool waitForChild(pid_t pid, double deadline, int &status, bool &timedOut) {
  for (;;) {
    const pid_t waited = waitpid(pid, &status, WNOHANG);

    if (waited == pid)
      return true;
    if (waited < 0 && errno != EINTR)
      return false;

    const double left = deadline - nowSeconds();

    if (left <= 0) {
      timedOut = true;
      kill(pid, SIGKILL);
      pid_t reaped;
      do {
        reaped = waitpid(pid, &status, 0);
      } while (reaped < 0 && errno == EINTR);
      return reaped == pid;
    }

    poll(nullptr, 0, 1);
  }
}

void closeAll(std::initializer_list<int *> fds) {
  for (int *fd : fds)
    closeFd(*fd);
}

} // unnamed namespace

RunResult runProcess(const std::vector<std::string> &args,
                     const std::vector<std::string> &env,
                     const std::string &stdinText, const std::string &cwd,
                     double timeoutSeconds) {
  RunResult result;
  int inPipe[2] = {-1, -1}, outPipe[2] = {-1, -1}, errPipe[2] = {-1, -1};
  int execPipe[2] = {-1, -1};

  if (args.empty()) {
    result.startError = "no program";
    return result;
  }

  if (pipe(inPipe) || pipe(outPipe) || pipe(errPipe) || pipe(execPipe)) {
    result.startError = std::string("pipe: ") + strerror(errno);
    closeAll({&inPipe[0], &inPipe[1], &outPipe[0], &outPipe[1], &errPipe[0],
              &errPipe[1], &execPipe[0], &execPipe[1]});
    return result;
  }

  setCloseOnExec(execPipe[1]);

  const std::string program = findProgram(args[0], env);

  std::vector<char *> argv;
  std::vector<char *> envp;

  for (const std::string &arg : args)
    argv.push_back(const_cast<char *>(arg.c_str()));

  argv.push_back(nullptr);

  for (const std::string &entry : env)
    envp.push_back(const_cast<char *>(entry.c_str()));

  envp.push_back(nullptr);

  fflush(nullptr);

#ifdef __linux__
  // Avoid copying the large sanitizer address space on Linux.
  const pid_t pid = vfork();
#else
  const pid_t pid = fork();
#endif

  if (pid < 0) {
    result.startError = std::string("fork: ") + strerror(errno);
    closeAll({&inPipe[0], &inPipe[1], &outPipe[0], &outPipe[1], &errPipe[0],
              &errPipe[1], &execPipe[0], &execPipe[1]});
    return result;
  }

  if (pid == 0) {
    dup2(inPipe[0], 0);
    dup2(outPipe[1], 1);
    dup2(errPipe[1], 2);

    for (int fd : {inPipe[0], inPipe[1], outPipe[0], outPipe[1], errPipe[0],
                   errPipe[1], execPipe[0]})
      close(fd);

    if (!cwd.empty() && chdir(cwd.c_str())) {
      const int error = errno;
      ssize_t n = write(execPipe[1], &error, sizeof(error));
      (void)n;
      _exit(126);
    }

    // The test program ignores SIGPIPE, and an ignored signal stays
    // ignored in the program that is executed.
    struct sigaction dfl;
    memset(&dfl, 0, sizeof(dfl));
    dfl.sa_handler = SIG_DFL;
    sigemptyset(&dfl.sa_mask);
    sigaction(SIGPIPE, &dfl, nullptr);

    execve(program.c_str(), argv.data(), envp.data());
    const int error = errno;
    ssize_t n = write(execPipe[1], &error, sizeof(error));
    (void)n;
    _exit(127);
  }

  close(inPipe[0]);
  close(outPipe[1]);
  close(errPipe[1]);
  close(execPipe[1]);

  int error = 0;

  if (read(execPipe[0], &error, sizeof(error)) ==
      static_cast<ssize_t>(sizeof(error)))
    result.startError = "cannot execute '" + program + "': " + strerror(error);

  close(execPipe[0]);

  int inFd = inPipe[1], outFd = outPipe[0], errFd = errPipe[0];
  setNonBlocking(inFd);
  setNonBlocking(outFd);
  setNonBlocking(errFd);

  size_t written = 0;

  if (stdinText.empty())
    closeFd(inFd);

  const double deadline =
      nowSeconds() + timeoutSeconds * detail::timeoutFactor();

  while (outFd >= 0 || errFd >= 0) {
    const double left = deadline - nowSeconds();

    if (left <= 0) {
      result.timedOut = true;
      break;
    }

    struct pollfd fds[3];
    int count = 0;
    int inIndex = -1, outIndex = -1, errIndex = -1;

    if (inFd >= 0) {
      inIndex = count;
      fds[count++] = {inFd, POLLOUT, 0};
    }

    if (outFd >= 0) {
      outIndex = count;
      fds[count++] = {outFd, POLLIN, 0};
    }

    if (errFd >= 0) {
      errIndex = count;
      fds[count++] = {errFd, POLLIN, 0};
    }

    const int ready =
        poll(fds, static_cast<nfds_t>(count), pollMilliseconds(left));

    if (ready < 0 && errno != EINTR && errno != EAGAIN)
      break;

    if (ready <= 0)
      continue;

    if (inIndex >= 0 && fds[inIndex].revents) {
      const ssize_t n = write(inFd, stdinText.data() + written,
                              stdinText.size() - written);

      if (n > 0)
        written += static_cast<size_t>(n);
      else if (n < 0 && errno != EAGAIN && errno != EINTR)
        written = stdinText.size(); // the process closed its stdin

      if (written >= stdinText.size())
        closeFd(inFd);
    }

    if (outIndex >= 0 && fds[outIndex].revents &&
        !readAvailable(outFd, result.out))
      closeFd(outFd);

    if (errIndex >= 0 && fds[errIndex].revents &&
        !readAvailable(errFd, result.err))
      closeFd(errFd);
  }

  closeFd(inFd);
  closeFd(outFd);
  closeFd(errFd);

  int status = 0;

  if (!waitForChild(pid, deadline, status, result.timedOut)) {
    result.exitCode = -1;
  } else if (WIFEXITED(status)) {
    result.exitCode = WEXITSTATUS(status);
  } else if (WIFSIGNALED(status)) {
    result.exitCode = -1;
    result.termSignal = WTERMSIG(status);
  }

  return result;
}

namespace {

// The entry of name in env ("NAME=value" entries), or env.end().
std::vector<std::string>::iterator
findEntry(std::vector<std::string> &env, const std::string &name) {
  for (auto it = env.begin(); it != env.end(); ++it) {
    if (!it->compare(0, name.size() + 1, name + "="))
      return it;
  }

  return env.end();
}

// Sets name in env to value. Unless replace is true, an entry that is
// there already stays.
void setEntry(std::vector<std::string> &env, const std::string &name,
              const std::string &value, bool replace) {
  const auto it = findEntry(env, name);

  if (it == env.end())
    env.push_back(name + "=" + value);
  else if (replace)
    *it = name + "=" + value;
}

// The variables that a started test program gets in addition to the environment
// that the caller gives: the coverage file and the timeout factor, unless the
// caller sets them, and the marker of a nested run.
std::vector<std::string> nestedEnvironment(std::vector<std::string> env) {
  for (const char *name : {"LLVM_PROFILE_FILE", "UT_TIMEOUT_FACTOR"}) {
    if (const char *value = getenv(name))
      setEntry(env, name, value, /*replace=*/false);
  }

  setEntry(env, "UT_NESTED", "1", /*replace=*/true);
  return env;
}

} // unnamed namespace

RunResult runTestProgram(const std::vector<std::string> &args,
                         const std::vector<std::string> &env,
                         const std::string &stdinText,
                         double timeoutSeconds) {
  std::vector<std::string> command(1, executablePath());
  command.insert(command.end(), args.begin(), args.end());
  return runProcess(command, nestedEnvironment(env), stdinText, std::string(),
                    timeoutSeconds);
}

RunResult runThisTestInNewProcess(const std::vector<std::string> &env,
                                  const std::string &stdinText,
                                  const std::string &executableName) {
  std::string program = executablePath();

  if (!executableName.empty()) {
    program = tmpDir() + "/sub/" + executableName;
    REQUIRE(makeDirs(tmpDir() + "/sub"));

    // A copy, not a link: some systems name a process by the file that was
    // looked up last, and a link is the same file as the test program.
    std::string content;
    REQUIRE(readFile(executablePath(), content));
    REQUIRE(writeFile(program, content, 0755));
  }

  std::vector<std::string> environment = env;
  setEntry(environment, "UT_SUB_RUN", detail::state().name, /*replace=*/true);
  // The new process finds the wrapper binaries and the data by the path of
  // the real executable.
  setEntry(environment, "UT_EXECUTABLE", executablePath(), /*replace=*/true);
  return runProcess({program, "--no-color"}, nestedEnvironment(environment),
                    stdinText);
}

bool isSubRun() {
  const char *name = getenv("UT_SUB_RUN");
  return name && detail::state().name == name;
}

//
// EXPECT_EXIT
//

namespace {

// How the block of a child ended, as the first byte on the verdict pipe;
// the rest is the text that belongs to it.
constexpr char VerdictFailed = 'f';
constexpr char VerdictSkipped = 's';

int verdictFd = -1;

void writeVerdict(char kind, const std::string &text) {
  if (verdictFd < 0)
    return;

  const std::string data = std::string(1, kind) + text;
  size_t written = 0;

  while (written < data.size()) {
    const ssize_t n =
        write(verdictFd, data.data() + written, data.size() - written);

    if (n < 0 && errno == EINTR)
      continue;

    if (n <= 0)
      break;

    written += static_cast<size_t>(n);
  }

  close(verdictFd);
  verdictFd = -1;
}

// The block called exit(): report the failed checks it has.
void childAtExit() {
  detail::TestState &c = detail::state();

  if (verdictFd >= 0 && c.failures)
    writeVerdict(VerdictFailed, c.messages);
}

} // unnamed namespace

ExpectExit::ExpectExit(const char *file, int line, int code,
                       const std::string &stderrPart)
    : file(file), line(line), code(code), part(stderrPart) {}

void ExpectExit::operator=(const std::function<void()> &body) {
  int errPipe[2] = {-1, -1}, verdictPipe[2] = {-1, -1};

  if (pipe(errPipe) || pipe(verdictPipe)) {
    closeAll({&errPipe[0], &errPipe[1], &verdictPipe[0], &verdictPipe[1]});
    fail(file, line, "EXPECT_EXIT: pipe() failed");
    return;
  }

  std::cout.flush();
  std::cerr.flush();
  fflush(nullptr);
  const pid_t pid = fork();

  if (pid < 0) {
    closeAll({&errPipe[0], &errPipe[1], &verdictPipe[0], &verdictPipe[1]});
    fail(file, line, "EXPECT_EXIT: fork() failed");
    return;
  }

  if (pid == 0) {
    close(errPipe[0]);
    close(verdictPipe[0]);
    dup2(errPipe[1], 2);
    close(errPipe[1]);

    const int null = open("/dev/null", O_WRONLY);

    if (null >= 0) {
      dup2(null, 1);
      close(null);
    }

    verdictFd = verdictPipe[1];
    setCloseOnExec(verdictFd);
    atexit(childAtExit);

    // Failures of the block are reported on the verdict pipe at the end.
    detail::TestState &c = detail::state();
    c.failures = 0;
    c.messages.clear();
    c.contexts.clear();

    try {
      body();
    } catch (const Abort &) {
    } catch (const Skip &skip) {
      writeVerdict(VerdictSkipped, skip.reason);
      detail::exitChild(0);
    } catch (const std::exception &e) {
      fail(file, line, std::string("exception: ") + e.what());
    } catch (...) {
      fail(file, line, "exception");
    }

    if (c.failures)
      writeVerdict(VerdictFailed, c.messages);

    detail::exitChild(0);
  }

  close(errPipe[1]);
  close(verdictPipe[1]);
  int errFd = errPipe[0], verdictReadFd = verdictPipe[0];
  setNonBlocking(errFd);
  setNonBlocking(verdictReadFd);

  std::string err, verdict;
  const double deadline =
      nowSeconds() + DefaultTimeoutSeconds * detail::timeoutFactor();
  bool timedOut = false;

  while (errFd >= 0 || verdictReadFd >= 0) {
    struct pollfd fds[2];
    int count = 0;
    int errIndex = -1, verdictIndex = -1;
    const double left = deadline - nowSeconds();

    if (left <= 0) {
      timedOut = true;
      break;
    }

    if (errFd >= 0) {
      errIndex = count;
      fds[count++] = {errFd, POLLIN, 0};
    }

    if (verdictReadFd >= 0) {
      verdictIndex = count;
      fds[count++] = {verdictReadFd, POLLIN, 0};
    }

    if (poll(fds, static_cast<nfds_t>(count), pollMilliseconds(left)) <= 0)
      continue;

    if (errIndex >= 0 && fds[errIndex].revents && !readAvailable(errFd, err))
      closeFd(errFd);

    if (verdictIndex >= 0 && fds[verdictIndex].revents &&
        !readAvailable(verdictReadFd, verdict))
      closeFd(verdictReadFd);
  }

  closeAll({&errFd, &verdictReadFd});

  int status = 0;
  const bool reaped = waitForChild(pid, deadline, status, timedOut);

  if (timedOut) {
    fail(file, line, "EXPECT_EXIT: the block timed out");
  } else if (!reaped) {
    fail(file, line, "EXPECT_EXIT: cannot wait for the block");
  } else if (WIFSIGNALED(status)) {
    fail(file, line,
         "EXPECT_EXIT: the block was ended by signal " +
             std::to_string(WTERMSIG(status)) + "\n    stderr: " + quote(err));
  } else if (!verdict.empty() && verdict[0] == VerdictSkipped) {
    throw Skip{verdict.substr(1)};
  } else if (!verdict.empty() && verdict[0] == VerdictFailed) {
    fail(file, line,
         "EXPECT_EXIT: a check in the block failed:\n" + verdict.substr(1));
  } else if (WEXITSTATUS(status) != code) {
    fail(file, line,
         "EXPECT_EXIT: exit code " + std::to_string(WEXITSTATUS(status)) +
             ", expected " + std::to_string(code) + "\n    stderr: " +
             quote(err));
  } else if (!contains(err, part)) {
    fail(file, line,
         "EXPECT_EXIT: stderr does not contain " + quote(part) +
             "\n    stderr: " + quote(err));
  }
}

namespace detail {

[[noreturn]] void exitChild(int code) {
  std::cout.flush();
  std::cerr.flush();
  fflush(nullptr);
#ifdef __LLVM_INSTR_PROFILE_GENERATE
  // A test may have lowered the file-size limit; the data is then lost, but
  // the process must not end by SIGXFSZ.
  signal(SIGXFSZ, SIG_IGN);
  __llvm_profile_write_file();
#endif
  _exit(code);
}

double timeoutFactor() {
  static const double Factor = [] {
    const char *text = getenv("UT_TIMEOUT_FACTOR");

    if (!text || !*text)
      return 1.0;

    char *end = nullptr;
    const double value = strtod(text, &end);

    // The comparisons are false for NaN, and infinity is above the maximum.
    if (*end || !(value > 0 && value <= MaxTimeoutFactor)) {
      std::cerr << "unit-tests: UT_TIMEOUT_FACTOR='" << text
                << "' is not a number above 0 and up to "
                << MaxTimeoutFactor << "; using 1\n";
      // The test programs that the tests start get the value that is used,
      // so that they do not report it again.
      setenv("UT_TIMEOUT_FACTOR", "1", 1);
      return 1.0;
    }

    return value;
  }();
  return Factor;
}

} // namespace detail

} // namespace ut

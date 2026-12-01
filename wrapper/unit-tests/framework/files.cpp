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

#include "framework/files.h"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "framework/runner.h"
#include "framework/test.h"

#ifndef UT_SOURCE_DIR
#error "UT_SOURCE_DIR (the wrapper/unit-tests directory) is not defined"
#endif

#ifndef UT_DATA_DIR
#error "UT_DATA_DIR (the directory of the generated test data) is not defined"
#endif

namespace ut {

namespace {

std::string tmpBase;
std::string testExecutable;

} // unnamed namespace

void setTmpBase(const std::string &dir) { tmpBase = dir; }

void setExecutablePath(const std::string &path) { testExecutable = path; }

bool pathExists(const std::string &path) {
  struct stat st;
  return !lstat(path.c_str(), &st);
}

bool makeDirs(const std::string &dir) {
  if (dir.empty())
    return false;

  struct stat st;

  if (!stat(dir.c_str(), &st))
    return S_ISDIR(st.st_mode);

  const size_t slash = dir.rfind('/');

  if (slash != std::string::npos && slash > 0 &&
      !makeDirs(dir.substr(0, slash)))
    return false;

  return !mkdir(dir.c_str(), 0755) || errno == EEXIST;
}

bool writeFile(const std::string &path, const std::string &content,
               unsigned mode) {
  const size_t slash = path.rfind('/');

  if (slash != std::string::npos && slash > 0 &&
      !makeDirs(path.substr(0, slash)))
    return false;

  const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);

  if (fd < 0)
    return false;

  size_t written = 0;

  while (written < content.size()) {
    const ssize_t n =
        write(fd, content.data() + written, content.size() - written);

    if (n < 0 && errno == EINTR)
      continue;

    if (n <= 0) {
      close(fd);
      return false;
    }

    written += static_cast<size_t>(n);
  }

  const bool ok = !fchmod(fd, static_cast<mode_t>(mode));
  return !close(fd) && ok;
}

bool readFile(const std::string &path, std::string &content) {
  const int fd = open(path.c_str(), O_RDONLY);

  if (fd < 0)
    return false;

  char buf[4096];
  content.clear();

  for (;;) {
    const ssize_t n = read(fd, buf, sizeof(buf));

    if (n > 0) {
      content.append(buf, static_cast<size_t>(n));
    } else if (n == 0) {
      break;
    } else if (errno != EINTR) {
      close(fd);
      return false;
    }
  }

  close(fd);
  return true;
}

void removeAll(const std::string &path) {
  struct stat st;

  if (lstat(path.c_str(), &st))
    return;

  if (S_ISDIR(st.st_mode)) {
    // Make sure a directory without permissions can be emptied.
    chmod(path.c_str(), 0700);

    if (DIR *d = opendir(path.c_str())) {
      std::vector<std::string> names;

      while (const dirent *de = readdir(d)) {
        if (strcmp(de->d_name, ".") && strcmp(de->d_name, ".."))
          names.push_back(de->d_name);
      }

      closedir(d);

      for (const std::string &name : names)
        removeAll(path + "/" + name);
    }

    rmdir(path.c_str());
  } else {
    unlink(path.c_str());
  }
}

std::string writeScript(const std::string &name, const std::string &body) {
  const std::string file = tmpDir() + "/" + name;
  REQUIRE(writeFile(file, "#!/bin/sh\n" + body, 0755));
  return file;
}

bool makeSymlink(const std::string &target, const std::string &path) {
  const size_t slash = path.rfind('/');

  if (slash != std::string::npos && slash > 0 &&
      !makeDirs(path.substr(0, slash)))
    return false;

  return !symlink(target.c_str(), path.c_str());
}

const std::string &tmpDir() {
  detail::TestState &c = detail::state();

  if (!c.tmpCreated) {
    const std::string base =
        tmpBase.empty() ? executableDir() + "/tmp" : tmpBase;
    makeDirs(base);
    std::string pattern = base + "/t-XXXXXX";
    std::vector<char> buf(pattern.begin(), pattern.end());
    buf.push_back('\0');

    if (!mkdtemp(buf.data())) {
      std::cerr << "cannot create a temporary directory in " << base << "\n";
      abort();
    }

    c.tmp = buf.data();
    c.tmpCreated = true;
  }

  return c.tmp;
}

std::string dataDir() { return UT_DATA_DIR; }

std::string sourceDir() { return UT_SOURCE_DIR; }

std::string executableDir() {
  return testExecutable.substr(0, testExecutable.rfind('/'));
}

const std::string &executablePath() { return testExecutable; }

ScopedEnv::ScopedEnv(const char *name, const char *value)
    : name(name), hadValue(false) {
  if (const char *old = getenv(name)) {
    hadValue = true;
    oldValue = old;
  }

  if (value)
    setenv(name, value, 1);
  else
    unsetenv(name);
}

ScopedEnv::~ScopedEnv() {
  if (hadValue)
    setenv(name.c_str(), oldValue.c_str(), 1);
  else
    unsetenv(name.c_str());
}

ScopedCwd::ScopedCwd(const std::string &dir) {
  char buf[4096];
  REQUIRE(getcwd(buf, sizeof(buf)));
  oldDir = buf;
  REQUIRE(chdir(dir.c_str()) == 0);
}

ScopedCwd::~ScopedCwd() {
  if (chdir(oldDir.c_str()))
    abort();
}

CaptureStream::CaptureStream(std::ostream &stream) : stream(stream) {
  stream.flush();
  old = stream.rdbuf(buffer.rdbuf());
}

CaptureStream::~CaptureStream() { stream.rdbuf(old); }

CaptureStderr::CaptureStderr() : CaptureStream(std::cerr) {}

CaptureStdout::CaptureStdout() : CaptureStream(std::cout) {}

} // namespace ut

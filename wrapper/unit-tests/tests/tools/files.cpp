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

// Reading, writing and looking up files and directories.

#include <algorithm>
#include <cerrno>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "framework/files.h"
#include "framework/test.h"
#include "tools/tools.h"

using namespace tools;

namespace {

// Creates a file with this mode in the test directory and returns its path.
std::string makeFile(const std::string &name, unsigned mode = 0644,
                     const std::string &content = "x") {
  const std::string path = ut::tmpDir() + "/" + name;
  REQUIRE(ut::writeFile(path, content, mode));
  return path;
}

} // unnamed namespace

//
// getFileContent(file)
//

TEST("getFileContent reads a file") {
  const std::string file = makeFile("a.txt", 0644, "hello\nworld\n");
  std::string content = "old";
  CHECK(getFileContent(file, content));
  CHECK_EQ(content, "hello\nworld\n");
}

TEST("getFileContent keeps NUL bytes") {
  const std::string data("a\0b\0\0c", 6);
  const std::string file = makeFile("nul.bin", 0644, data);
  std::string content;
  CHECK(getFileContent(file, content));
  CHECK_EQ(content, data);
  CHECK_EQ(content.size(), 6);
}

TEST("getFileContent of an empty file") {
  const std::string file = makeFile("empty", 0644, "");
  std::string content = "old";
  CHECK(getFileContent(file, content));
  CHECK_EQ(content, "");
}

TEST("getFileContent of a large file") {
  const std::string data(1 << 20, 'z');
  const std::string file = makeFile("large", 0644, data);
  std::string content;
  CHECK(getFileContent(file, content));
  CHECK(content == data);
}

TEST("getFileContent of a missing file fails") {
  std::string content;
  CHECK(!getFileContent(ut::tmpDir() + "/missing", content));
  CHECK(!getFileContent("", content));
}

TEST("getFileContent of a directory gives no content") {
  std::string content = "old";
  getFileContent(ut::tmpDir(), content);
  CHECK_EQ(content, "");
}

TEST("getFileContent of an unreadable file fails") {
  if (!geteuid()) {
    SKIP("root can read every file");
  }

  const std::string file = makeFile("secret", 0000);
  std::string content;
  CHECK(!getFileContent(file, content));
}

TEST("getFileContent follows a symlink") {
  const std::string file = makeFile("target.txt", 0644, "data");
  REQUIRE(ut::makeSymlink("target.txt", ut::tmpDir() + "/link.txt"));
  std::string content;
  CHECK(getFileContent(ut::tmpDir() + "/link.txt", content));
  CHECK_EQ(content, "data");
}

//
// getFileContent(fd) and writeFileContent
//

TEST("getFileContent of a descriptor reads to the end") {
  const std::string file = makeFile("fd.txt", 0644, "from fd");
  const int fd = open(file.c_str(), O_RDONLY);
  REQUIRE(fd >= 0);
  std::string content = "old";
  CHECK(getFileContent(fd, content));
  CHECK_EQ(content, "from fd");
  close(fd);
}

TEST("getFileContent of a pipe") {
  int fds[2];
  REQUIRE(pipe(fds) == 0);
  const std::string data(3000, 'p');
  REQUIRE(write(fds[1], data.data(), data.size()) ==
          static_cast<ssize_t>(data.size()));
  close(fds[1]);
  std::string content;
  CHECK(getFileContent(fds[0], content));
  CHECK(content == data);
  close(fds[0]);
}

TEST("getFileContent of a bad descriptor fails") {
  std::string content;
  CHECK(!getFileContent(-1, content));
}

TEST("writeFileContent writes everything") {
  const std::string file = ut::tmpDir() + "/out.bin";
  const int fd = open(file.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  REQUIRE(fd >= 0);
  const std::string data = std::string("a\0b", 3) + std::string(100000, 'q');
  CHECK(writeFileContent(fd, data));
  CHECK(writeFileContent(fd, ""));
  close(fd);

  std::string content;
  REQUIRE(ut::readFile(file, content));
  CHECK(content == data);
}

TEST("writeFileContent reports a write error") {
  int fds[2];
  REQUIRE(pipe(fds) == 0);
  close(fds[0]);
  errno = 0;
  CHECK(!writeFileContent(fds[1], "x"));
  CHECK_EQ(errno, EPIPE);
  close(fds[1]);

  CHECK(!writeFileContent(-1, "x"));
}

//
// fileExists, dirExists and isExecutableFile
//

TEST("fileExists and dirExists") {
  const std::string file = makeFile("f");
  const std::string dir = ut::tmpDir();

  CHECK(fileExists(file));
  CHECK(fileExists(dir));
  CHECK(!fileExists(dir + "/missing"));
  CHECK(!fileExists(""));

  CHECK(dirExists(dir));
  CHECK(!dirExists(file));
  CHECK(!dirExists(dir + "/missing"));
  CHECK(!dirExists(""));
}

TEST("fileExists and dirExists follow symlinks") {
  const std::string dir = ut::tmpDir();
  makeFile("target");
  REQUIRE(ut::makeDirs(dir + "/d"));
  REQUIRE(ut::makeSymlink("target", dir + "/link-to-file"));
  REQUIRE(ut::makeSymlink("d", dir + "/link-to-dir"));
  REQUIRE(ut::makeSymlink("nowhere", dir + "/broken"));

  CHECK(fileExists(dir + "/link-to-file"));
  CHECK(fileExists(dir + "/link-to-dir"));
  CHECK(dirExists(dir + "/link-to-dir"));
  CHECK(!dirExists(dir + "/link-to-file"));
  CHECK(!fileExists(dir + "/broken"));
  CHECK(!dirExists(dir + "/broken"));
}

TEST("isExecutableFile needs a regular file with an execute bit") {
  const std::string dir = ut::tmpDir();
  CHECK(isExecutableFile(makeFile("run", 0755)));
  CHECK(isExecutableFile(makeFile("run-user", 0700)));
  CHECK(!isExecutableFile(makeFile("data", 0644)));
  CHECK(!isExecutableFile(dir));
  CHECK(!isExecutableFile(dir + "/missing"));
  CHECK(!isExecutableFile(""));
}

TEST("isExecutableFile of a symlink is the target's") {
  const std::string dir = ut::tmpDir();
  makeFile("tool", 0755);
  makeFile("text", 0644);
  REQUIRE(ut::makeSymlink("tool", dir + "/to-tool"));
  REQUIRE(ut::makeSymlink("text", dir + "/to-text"));
  REQUIRE(ut::makeSymlink("nowhere", dir + "/broken"));

  CHECK(isExecutableFile(dir + "/to-tool"));
  CHECK(!isExecutableFile(dir + "/to-text"));
  CHECK(!isExecutableFile(dir + "/broken"));
}

TEST("isExecutableFile ignores a file the user may not execute") {
  if (!geteuid()) {
    SKIP("root may execute any file with an execute bit");
  }

  // Executable for the group and others, not for the owner.
  CHECK(!isExecutableFile(makeFile("group-only", 0011)));
}

//
// listFiles
//

TEST("listFiles lists all entries including . and ..") {
  const std::string dir = ut::tmpDir() + "/list";
  REQUIRE(ut::writeFile(dir + "/b", ""));
  REQUIRE(ut::writeFile(dir + "/a", ""));
  REQUIRE(ut::writeFile(dir + "/.hidden", ""));
  REQUIRE(ut::makeDirs(dir + "/sub"));

  // The order is that of readdir(), which is unspecified, so sort.
  std::vector<std::string> files = listFiles(dir);
  std::sort(files.begin(), files.end());

  const std::vector<std::string> expected = {".", "..", ".hidden", "a", "b",
                                             "sub"};
  CHECK_EQ(files, expected);
}

TEST("listFiles of an empty directory") {
  const std::string dir = ut::tmpDir() + "/empty";
  REQUIRE(ut::makeDirs(dir));
  std::vector<std::string> files = listFiles(dir);
  std::sort(files.begin(), files.end());
  const std::vector<std::string> expected = {".", ".."};
  CHECK_EQ(files, expected);
}

TEST("listFiles of something that is not a directory") {
  CHECK_EQ(listFiles(ut::tmpDir() + "/missing").size(), 0);
  CHECK_EQ(listFiles(makeFile("plain")).size(), 0);
  CHECK_EQ(listFiles("").size(), 0);
}

TEST("listFiles names with spaces and newlines") {
  const std::string dir = ut::tmpDir() + "/odd";
  REQUIRE(ut::writeFile(dir + "/a b", ""));
  REQUIRE(ut::writeFile(dir + "/c\nd", ""));
  std::vector<std::string> files = listFiles(dir);
  std::sort(files.begin(), files.end());
  const std::vector<std::string> expected = {".", "..", "a b", "c\nd"};
  CHECK_EQ(files, expected);
}

//
// getTempDir
//

TEST("getTempDir uses TMPDIR if it is a writable directory") {
  const std::string dir = ut::tmpDir();
  ut::ScopedEnv env("TMPDIR", dir.c_str());
  CHECK_EQ(getTempDir(), dir);
}

TEST("getTempDir falls back to /tmp") {
  {
    ut::ScopedEnv env("TMPDIR", nullptr);
    CHECK_EQ(getTempDir(), "/tmp");
  }
  {
    ut::ScopedEnv env("TMPDIR", "");
    CHECK_EQ(getTempDir(), "/tmp");
  }
  {
    ut::ScopedEnv env("TMPDIR", "/nonexistent/dir");
    CHECK_EQ(getTempDir(), "/tmp");
  }
  {
    const std::string file = makeFile("not-a-dir");
    ut::ScopedEnv env("TMPDIR", file.c_str());
    CHECK_EQ(getTempDir(), "/tmp");
  }
}

TEST("getTempDir ignores a directory that is not writable") {
  if (!geteuid()) {
    SKIP("root can write to any directory");
  }

  const std::string dir = ut::tmpDir() + "/readonly";
  REQUIRE(ut::makeDirs(dir));
  REQUIRE(chmod(dir.c_str(), 0555) == 0);
  ut::ScopedEnv env("TMPDIR", dir.c_str());
  CHECK_EQ(getTempDir(), "/tmp");
}

//
// findExecutableInPath
//

TEST("findExecutableInPath finds the first executable file") {
  const std::string dir = ut::tmpDir();
  REQUIRE(ut::writeFile(dir + "/one/tool", "", 0755));
  REQUIRE(ut::writeFile(dir + "/two/tool", "", 0755));
  REQUIRE(ut::writeFile(dir + "/two/other", "", 0755));

  ut::ScopedEnv env("PATH", (dir + "/one:" + dir + "/two").c_str());
  CHECK_EQ(findExecutableInPath("tool"), dir + "/one/tool");
  CHECK_EQ(findExecutableInPath("other"), dir + "/two/other");
  CHECK_EQ(findExecutableInPath("missing"), "");
}

TEST("findExecutableInPath skips files that are not executable") {
  const std::string dir = ut::tmpDir();
  REQUIRE(ut::writeFile(dir + "/one/tool", "", 0644));
  REQUIRE(ut::makeDirs(dir + "/one/dirtool"));
  REQUIRE(ut::writeFile(dir + "/two/tool", "", 0755));
  REQUIRE(ut::makeDirs(dir + "/two/dirtool"));

  ut::ScopedEnv env("PATH", (dir + "/one:" + dir + "/two").c_str());
  CHECK_EQ(findExecutableInPath("tool"), dir + "/two/tool");
  CHECK_EQ(findExecutableInPath("dirtool"), "");
}

TEST("findExecutableInPath never searches the current directory") {
  const std::string dir = ut::tmpDir();
  REQUIRE(ut::writeFile(dir + "/bin/tool", "", 0755));
  REQUIRE(ut::writeFile(dir + "/cwd/tool-in-cwd", "", 0755));

  ut::ScopedCwd cwd(dir + "/cwd");

  {
    // Empty PATH elements mean the current directory to a shell.
    ut::ScopedEnv env("PATH", (":" + dir + "/bin::").c_str());
    CHECK_EQ(findExecutableInPath("tool-in-cwd"), "");
    CHECK_EQ(findExecutableInPath("tool"), dir + "/bin/tool");
  }

  {
    ut::ScopedEnv env("PATH", ".");
    CHECK_EQ(findExecutableInPath("tool-in-cwd", /*resolve=*/false),
             "./tool-in-cwd");
  }
}

TEST("findExecutableInPath without PATH finds nothing") {
  ut::ScopedEnv env("PATH", nullptr);
  CHECK_EQ(findExecutableInPath("sh"), "");
}

TEST("findExecutableInPath resolves symlinks on request") {
  const std::string dir = ut::tmpDir();
  REQUIRE(ut::writeFile(dir + "/real/tool", "", 0755));
  REQUIRE(ut::makeSymlink(dir + "/real/tool", dir + "/bin/alias"));

  ut::ScopedEnv env("PATH", (dir + "/bin").c_str());
  CHECK_EQ(findExecutableInPath("alias", /*resolve=*/false),
           dir + "/bin/alias");

  char *resolved = realpath((dir + "/real/tool").c_str(), nullptr);
  REQUIRE(resolved);
  CHECK_EQ(findExecutableInPath("alias", /*resolve=*/true),
           std::string(resolved));
  CHECK_EQ(findExecutableInPath("alias"), std::string(resolved));
  free(resolved);
}

TEST("findExecutableInPath ignores a broken symlink") {
  const std::string dir = ut::tmpDir();
  REQUIRE(ut::makeSymlink(dir + "/nowhere", dir + "/bin/broken"));

  ut::ScopedEnv env("PATH", (dir + "/bin").c_str());
  CHECK_EQ(findExecutableInPath("broken"), "");
  CHECK_EQ(findExecutableInPath("broken", /*resolve=*/false), "");
}

TEST("findExecutableInPath skips a match that accept() rejects") {
  const std::string dir = ut::tmpDir();
  REQUIRE(ut::writeFile(dir + "/ccache-dir/clang", "", 0755));
  REQUIRE(ut::writeFile(dir + "/ccache-dir/ccache", "", 0755));
  REQUIRE(ut::makeSymlink(dir + "/ccache-dir/ccache", dir + "/a/clang"));
  REQUIRE(ut::writeFile(dir + "/b/clang", "", 0755));

  ut::ScopedEnv env("PATH", (dir + "/a:" + dir + "/b").c_str());
  // /a/clang resolves to ccache and is skipped.
  CHECK_EQ(findExecutableInPath("clang", /*resolve=*/true, ignoreCCACHE),
           dir + "/b/clang");
  CHECK(findExecutableInPath("clang", /*resolve=*/true).find("ccache") !=
        std::string::npos);
}

TEST("ignoreCCACHE rejects a file named ccache") {
  CHECK(!ignoreCCACHE("/usr/bin/ccache"));
  CHECK(!ignoreCCACHE("/usr/lib/ccache"));
  CHECK(ignoreCCACHE("/usr/bin/clang"));
  CHECK(ignoreCCACHE("/usr/lib/ccache/clang"));
  CHECK(ignoreCCACHE("/usr/bin/cache"));
}

//
// prependEnvVariable
//

TEST("prependEnvVariable puts the value in front") {
  ut::ScopedEnv env("OC_UT_VAR", "old");
  prependEnvVariable("OC_UT_VAR", "new");
  CHECK_EQ(getenv("OC_UT_VAR"), "new:old");
  prependEnvVariable("OC_UT_VAR", "newer");
  CHECK_EQ(getenv("OC_UT_VAR"), "newer:new:old");
}

TEST("prependEnvVariable sets an unset variable") {
  ut::ScopedEnv env("OC_UT_VAR", nullptr);
  prependEnvVariable("OC_UT_VAR", "value");
  CHECK_EQ(getenv("OC_UT_VAR"), "value");
}

//
// getExecutableDir
//

TEST("getExecutableDir is the directory of the running program") {
  const std::string dir = getExecutableDir();
  CHECK(!dir.empty());
  CHECK(dirExists(dir));
  CHECK(isExecutableFile(dir + "/unit-tests"));
  CHECK(dir.back() != '/');
}

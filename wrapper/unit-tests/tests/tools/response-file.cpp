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

// Response files (@file) of the compiler wrapper and the as and ld shims:
// how the files are split into arguments, nesting, files that are left
// unread, and the temporary file for a long command line.

#include <algorithm>
#include <string>
#include <vector>

#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include "framework/files.h"
#include "framework/process.h"
#include "framework/test.h"
#include "tools/response-file.h"
#include "tools/tools.h"

using namespace tools;
using responsefile::Syntax;

namespace {

// What expand() did with a command line.
struct Expansion {
  Expansion() : ok(false), argc(0), fileExpanded(false), sameArgv(false) {}

  bool ok;
  std::vector<std::string> args;
  int argc;
  bool fileExpanded;
  bool sameArgv;       // the result is the argv that was given
  std::string output;  // what expand() printed on stderr
};

Expansion expandArgs(Syntax syntax, const std::vector<std::string> &args,
                     bool printWarnings = true) {
  Expansion result;
  std::vector<std::string> storage = args;
  std::vector<char *> argv;

  for (std::string &arg : storage)
    argv.push_back(&arg[0]);

  argv.push_back(nullptr);

  responsefile::ExpandedArgs expanded;
  ut::CaptureStderr capture;
  result.ok = responsefile::expand(static_cast<int>(args.size()), argv.data(),
                                   syntax, expanded, printWarnings);
  result.output = capture.str();

  if (!result.ok)
    return result;

  result.argc = expanded.argc;
  result.fileExpanded = expanded.fileExpanded;
  result.sameArgv = expanded.argv == argv.data();
  REQUIRE(expanded.argv[expanded.argc] == nullptr);

  for (int i = 0; i < expanded.argc; ++i)
    result.args.push_back(expanded.argv[i]);

  return result;
}

std::string argsText(const std::vector<std::string> &args, size_t first,
                     size_t end) {
  std::string out = "[";

  for (size_t i = first; i < end; ++i)
    out += (i > first ? "," : "") + ut::quoteBytes(args[i]);

  return out + "]";
}

std::string syntaxProgram(Syntax syntax) {
  return syntax == Syntax::GCC ? "gcc"
         : syntax == Syntax::LLD ? "ld64.lld"
                                 : "clang";
}

// Expands the response file of a case between two arguments of the command
// line and compares the arguments with the expected ones. Returns false if
// they differ.
bool checkCase(const std::string &name, Syntax syntax) {
  const std::string dir = ut::dataDir() + "/response-files/cases/";
  const std::string file = dir + name + ".rsp";
  std::string expected;

  if (!getFileContent(dir + name + (syntax == Syntax::GCC ? ".gcc" : ".clang"),
                      expected))
    return true; // not tested with this program

  while (!expected.empty() && expected.back() == '\n')
    expected.pop_back();

  const Expansion result =
      expandArgs(syntax, {"prog", "-DBEFORE", "@" + file, "-DAFTER"});

  if (!result.ok) {
    ut::fail(__FILE__, __LINE__,
             "case " + name + ": expand() failed: " + result.output);
    return false;
  }

  if (expected == "unread") {
    const std::vector<std::string> same = {"prog", "-DBEFORE", "@" + file,
                                           "-DAFTER"};

    if (result.args != same || result.fileExpanded ||
        !ut::contains(result.output, "is passed to " + syntaxProgram(syntax) +
                                     " unread")) {
      ut::fail(__FILE__, __LINE__,
               "case " + name + ": the file should be passed on unread\n"
               "    arguments: " +
                   argsText(result.args, 0, result.args.size()) +
                   "\n    output: " + ut::quote(result.output));
      return false;
    }

    return true;
  }

  const size_t count = result.args.size();
  const bool shape = count >= 3 && result.args[0] == "prog" &&
                     result.args[1] == "-DBEFORE" &&
                     result.args[count - 1] == "-DAFTER";
  const std::string actual =
      shape ? argsText(result.args, 2, count - 1) : "wrong shape";

  if (!shape || actual != expected || !result.fileExpanded ||
      !result.output.empty()) {
    ut::fail(__FILE__, __LINE__,
             "case " + name + ":\n    expected: " + expected.substr(0, 300) +
                 "\n    actual:   " + actual.substr(0, 300) +
                 "\n    output:   " + ut::quote(result.output));
    return false;
  }

  return true;
}

void checkAllCases(Syntax syntax) {
  const std::string dir = ut::dataDir() + "/response-files/cases";
  std::vector<std::string> names = listFiles(dir);
  std::sort(names.begin(), names.end());
  int count = 0;

  for (const std::string &name : names) {
    if (!endsWith(name, ".rsp"))
      continue;

    checkCase(name.substr(0, name.size() - 4), syntax);
    ++count;
  }

  CHECK(count > 30);
}

std::string path(const std::string &name) { return ut::tmpDir() + "/" + name; }

std::string makeFile(const std::string &name, const std::string &content,
                     unsigned mode = 0644) {
  const std::string file = path(name);
  REQUIRE(ut::writeFile(file, content, mode));
  return file;
}

} // unnamed namespace

//
// How a file is split into arguments
//

TEST("Clang splits files like LLVM") {
  checkAllCases(Syntax::CLANG);
}

TEST("ld64.lld splits files like LLVM") {
  checkAllCases(Syntax::LLD);
}

TEST("GCC splits files like GCC") { checkAllCases(Syntax::GCC); }

//
// Command lines
//

TEST("a command line without files is not changed") {
  for (Syntax syntax : {Syntax::CLANG, Syntax::LLD, Syntax::GCC}) {
    const Expansion result =
        expandArgs(syntax, {"prog", "-c", "x.c", "-o", "x.o", "-Wl,@file"});
    CHECK(result.ok);
    CHECK(!result.fileExpanded);
    CHECK(result.sameArgv);
    CHECK_EQ(result.argc, 6);
    CHECK_EQ(result.output, "");
  }

  const Expansion only = expandArgs(Syntax::CLANG, {"prog"});
  CHECK(only.ok);
  CHECK(only.sameArgv);
  CHECK_EQ(only.argc, 1);
}

TEST("only an argument that starts with @ is a file") {
  const std::string file = makeFile("a.rsp", "-DFROMFILE");
  const Expansion result = expandArgs(
      Syntax::CLANG, {"prog", "-Wl,@" + file, "x@" + file, "-@" + file,
                      " @" + file, "@" + file});
  REQUIRE(result.ok);
  REQUIRE(result.args.size() == 6);
  CHECK_EQ(result.args[1], "-Wl,@" + file);
  CHECK_EQ(result.args[2], "x@" + file);
  CHECK_EQ(result.args[3], "-@" + file);
  CHECK_EQ(result.args[4], " @" + file);
  CHECK_EQ(result.args[5], "-DFROMFILE");
}

TEST("argv[0] is never a file") {
  const std::string file = makeFile("a.rsp", "-DFROMFILE");
  const Expansion result = expandArgs(Syntax::CLANG, {"@" + file, "-c"});
  CHECK(result.ok);
  CHECK(!result.fileExpanded);
  REQUIRE(result.args.size() == 2);
  CHECK_EQ(result.args[0], "@" + file);
}

TEST("files and other arguments keep their order") {
  const std::string one = makeFile("one.rsp", "-DONE -DTWO");
  const std::string two = makeFile("two.rsp", "\"-DTHREE FOUR\"");
  const Expansion result = expandArgs(
      Syntax::CLANG,
      {"prog", "-a", "@" + one, "-b", "@" + two, "-c", "@" + one});
  REQUIRE(result.ok);
  const std::vector<std::string> expected = {
    "prog", "-a", "-DONE", "-DTWO", "-b", "-DTHREE FOUR", "-c", "-DONE", "-DTWO"
  };
  CHECK_EQ(result.args, expected);
  CHECK_EQ(result.argc, 9);
  CHECK(result.fileExpanded);
}

TEST("the result stays valid after the next call") {
  const std::string file = makeFile("a.rsp", "-DFIRST");
  const std::string other = makeFile("b.rsp", "-DSECOND -DTHIRD");

  std::vector<std::string> storage = {"prog", "@" + file};
  std::vector<char *> argv = {&storage[0][0], &storage[1][0], nullptr};
  responsefile::ExpandedArgs first;
  REQUIRE(responsefile::expand(2, argv.data(), Syntax::CLANG, first));
  REQUIRE(first.argc == 2);

  for (int i = 0; i < 100; ++i) {
    const Expansion second =
        expandArgs(Syntax::CLANG, {"prog", "@" + other, "@" + other});
    REQUIRE(second.ok);
  }

  CHECK_EQ(first.argv[0], "prog");
  CHECK_EQ(first.argv[1], "-DFIRST");
  CHECK(first.argv[2] == nullptr);
}

//
// Files that cannot be read stay arguments
//

TEST("a file that does not exist stays an argument") {
  for (Syntax syntax : {Syntax::CLANG, Syntax::LLD, Syntax::GCC}) {
    const Expansion result =
        expandArgs(syntax, {"prog", "@" + path("missing.rsp"), "-c"});
    REQUIRE(result.ok);
    CHECK(!result.fileExpanded);
    CHECK(result.sameArgv);
    CHECK_EQ(result.args[1], "@" + path("missing.rsp"));
    CHECK_EQ(result.output, "");
  }
}

TEST("a directory stays an argument") {
  const std::string dir = path("dir.rsp");
  REQUIRE(ut::makeDirs(dir));
  const Expansion result = expandArgs(Syntax::CLANG, {"prog", "@" + dir});
  REQUIRE(result.ok);
  CHECK(!result.fileExpanded);
  CHECK_EQ(result.args[1], "@" + dir);
  CHECK_EQ(result.output, "");
}

TEST("a file that cannot be read stays an argument") {
  if (!geteuid()) {
    SKIP("root can read every file");
  }

  const std::string file = makeFile("secret.rsp", "-DX", 0000);
  const Expansion result = expandArgs(Syntax::CLANG, {"prog", "@" + file});
  REQUIRE(result.ok);
  CHECK(!result.fileExpanded);
  CHECK_EQ(result.args[1], "@" + file);
}

TEST("@ alone and an empty argument stay arguments") {
  const Expansion result =
      expandArgs(Syntax::CLANG, {"prog", "@", "", "@@", "-c"});
  REQUIRE(result.ok);
  CHECK(!result.fileExpanded);
  CHECK(result.sameArgv);
  CHECK_EQ(result.args[1], "@");
  CHECK_EQ(result.args[2], "");
  CHECK_EQ(result.args[3], "@@");
}

TEST("an empty file gives no arguments") {
  const std::string file = makeFile("empty.rsp", "");
  const Expansion result =
      expandArgs(Syntax::CLANG, {"prog", "-a", "@" + file, "-b"});
  REQUIRE(result.ok);
  CHECK(result.fileExpanded);
  CHECK(!result.sameArgv);
  const std::vector<std::string> expected = {"prog", "-a", "-b"};
  CHECK_EQ(result.args, expected);
}

TEST("a file through a symlink is read") {
  makeFile("real.rsp", "-DFROMFILE");
  REQUIRE(ut::makeSymlink("real.rsp", path("link.rsp")));
  const Expansion result =
      expandArgs(Syntax::CLANG, {"prog", "@" + path("link.rsp")});
  REQUIRE(result.ok);
  CHECK_EQ(result.args.size(), 2);
  CHECK_EQ(result.args[1], "-DFROMFILE");
}

//
// FIFOs, which the wrapper does not read
//

TEST("Clang and ld64.lld read FIFOs, the wrapper does not") {
  const std::string fifo = path("fifo");
  REQUIRE(mkfifo(fifo.c_str(), 0600) == 0);

  for (Syntax syntax : {Syntax::CLANG, Syntax::LLD}) {
    // Opening a FIFO without a writer would block; the test would end
    // here if the wrapper tried.
    const Expansion result = expandArgs(syntax, {"prog", "@" + fifo, "-c"});
    REQUIRE(result.ok);
    CHECK(!result.fileExpanded);
    CHECK_EQ(result.args[1], "@" + fifo);
    CHECK_CONTAINS(result.output, "is passed to " + syntaxProgram(syntax) +
                                      " unread");
    CHECK_CONTAINS(result.output, "osxcross reads regular files only");
    CHECK_CONTAINS(result.output, "have no effect on osxcross");
  }
}

TEST("GCC leaves a FIFO without a message") {
  const std::string fifo = path("fifo");
  REQUIRE(mkfifo(fifo.c_str(), 0600) == 0);
  const Expansion result = expandArgs(Syntax::GCC, {"prog", "@" + fifo});
  REQUIRE(result.ok);
  CHECK(!result.fileExpanded);
  CHECK_EQ(result.args[1], "@" + fifo);
  CHECK_EQ(result.output, "");
}

TEST("no message if the caller prints it") {
  const std::string fifo = path("fifo");
  REQUIRE(mkfifo(fifo.c_str(), 0600) == 0);
  const std::string utf16 = makeFile("u16.rsp", "\xff\xfe-\0D\0", 0644);
  const std::string gcc = makeFile("gcc.rsp", "'a\\b'");

  for (Syntax syntax : {Syntax::CLANG, Syntax::LLD}) {
    const Expansion result = expandArgs(
        syntax, {"prog", "@" + fifo, "@" + utf16}, /*printWarnings=*/false);
    REQUIRE(result.ok);
    CHECK_EQ(result.output, "");
    CHECK_EQ(result.args[1], "@" + fifo);
    CHECK_EQ(result.args[2], "@" + utf16);
  }

  const Expansion result = expandArgs(Syntax::GCC, {"prog", "@" + gcc},
                                      /*printWarnings=*/false);
  REQUIRE(result.ok);
  CHECK_EQ(result.output, "");
  CHECK_EQ(result.args[1], "@" + gcc);
}

//
// Messages about files that are left unread
//

TEST("a UTF-16 file is passed on with a warning") {
  const std::string file =
      makeFile("u16.rsp", std::string("\xff\xfe-\0D\0", 5));

  const Expansion clang = expandArgs(Syntax::CLANG, {"prog", "@" + file});
  REQUIRE(clang.ok);
  CHECK_EQ(clang.args[1], "@" + file);
  CHECK_CONTAINS(clang.output, "response file '" + file +
                                   "' is passed to clang unread");
  CHECK_CONTAINS(clang.output, "osxcross cannot read UTF-16 response files");
  CHECK_CONTAINS(clang.output, "-isysroot");

  const Expansion lld = expandArgs(Syntax::LLD, {"prog", "@" + file});
  REQUIRE(lld.ok);
  CHECK_EQ(lld.args[1], "@" + file);
  CHECK_CONTAINS(lld.output, "is passed to ld64.lld unread");
  CHECK_CONTAINS(lld.output, "-syslibroot");
  CHECK_NOT_CONTAINS(lld.output, "-isysroot");
}

TEST("the warnings come from the program that reads the file") {
  // Nothing of this shows up for a file that is read.
  const std::string file = makeFile("ok.rsp", "-DA");

  for (Syntax syntax : {Syntax::CLANG, Syntax::LLD, Syntax::GCC})
    CHECK_EQ(expandArgs(syntax, {"prog", "@" + file}).output, "");
}

TEST("a GCC file with a backslash that versions read "
     "differently") {
  const std::string file = makeFile(
      "gcc.rsp", "-DA\n-DB\n\"-DC=\\x\" -DD\n-DE\n");
  const Expansion result = expandArgs(Syntax::GCC, {"prog", "@" + file});
  REQUIRE(result.ok);
  CHECK(!result.fileExpanded);
  CHECK_EQ(result.args[1], "@" + file);
  CHECK_CONTAINS(result.output, "response file '" + file +
                                    "' is passed to gcc unread");
  CHECK_CONTAINS(result.output, "line 3 has a backslash that GCC 14 and "
                                "earlier read differently than GCC 15 and "
                                "later: \"-DC=\\x\" -DD");
  CHECK_CONTAINS(result.output, "have no effect on osxcross");
  CHECK_CONTAINS(result.output, "write each backslash as \\\\");
}

TEST("the line in the GCC message is cut at 60 characters") {
  const std::string file =
      makeFile("gcc.rsp", "'" + std::string(100, 'a') + "\\n'\n");
  const Expansion result = expandArgs(Syntax::GCC, {"prog", "@" + file});
  REQUIRE(result.ok);
  CHECK_CONTAINS(result.output, "line 1 has a backslash");
  CHECK_CONTAINS(result.output, ": '" + std::string(56, 'a') + "...");
  CHECK_NOT_CONTAINS(result.output, std::string(58, 'a'));
}

TEST("a GCC file whose difference is after a NUL is read") {
  // GCC reads up to the first NUL byte, so what follows does not count.
  const std::string file = makeFile("nul.rsp", std::string("-DA\0'b\\c'", 9));
  const Expansion result = expandArgs(Syntax::GCC, {"prog", "@" + file});
  REQUIRE(result.ok);
  REQUIRE(result.args.size() == 2);
  CHECK_EQ(result.args[1], "-DA");
  CHECK_EQ(result.output, "");
}

//
// Windows quoting
//

TEST("Clang with Windows quoting is refused") {
  const std::string file = makeFile("a.rsp", "-DA");
  const std::vector<std::vector<std::string>> lines = {
    {"prog", "--rsp-quoting=windows", "@" + file},
    {"prog", "@" + file, "--rsp-quoting=windows"},
    {"prog", "--driver-mode=cl", "@" + file},
    {"prog", "-o", "--rsp-quoting=windows", "-c", "x.c", "@" + file},
    {"prog", "--rsp-quoting=windows", "@"},
    {"prog", "--driver-mode=cl", "@" + path("missing.rsp")},
  };

  for (const std::vector<std::string> &line : lines) {
    ut::Context context(argsText(line, 0, line.size()));
    const Expansion result = expandArgs(Syntax::CLANG, line);
    CHECK(!result.ok);
    CHECK_CONTAINS(result.output,
                   "response files with Windows quoting are not supported");
  }
}

TEST("Windows quoting is only a problem with a file") {
  const Expansion result = expandArgs(
      Syntax::CLANG,
      {"prog", "--rsp-quoting=windows", "--driver-mode=cl", "x.c"});
  CHECK(result.ok);
  CHECK(result.sameArgv);
  CHECK_EQ(result.output, "");
}

TEST("other values of the quoting options are fine") {
  const std::string file = makeFile("a.rsp", "-DA");
  const char *const options[] = {"--rsp-quoting=posix", "--rsp-quoting=bogus",
                                 "--rsp-quoting", "--driver-mode=g++",
                                 "--driver-mode=cl2", "-rsp-quoting=windows",
                                 "--RSP-QUOTING=windows"};

  for (const char *option : options) {
    ut::Context context(option);
    const Expansion result =
        expandArgs(Syntax::CLANG, {"prog", option, "@" + file});
    CHECK(result.ok);
  }
}

TEST("GCC and ld64.lld ignore the Windows quoting options") {
  const std::string file = makeFile("a.rsp", "-DA");

  for (Syntax syntax : {Syntax::GCC, Syntax::LLD}) {
    const Expansion result = expandArgs(
        syntax, {"prog", "--rsp-quoting=windows", "--driver-mode=cl",
                 "@" + file});
    REQUIRE(result.ok);
    CHECK_EQ(result.args.back(), "-DA");
    CHECK_EQ(result.output, "");
  }
}

//
// Nesting
//

TEST("a file can include another one") {
  makeFile("inner.rsp", "-DINNER");
  makeFile("outer.rsp", "-DBEFORE @" + path("inner.rsp") + " -DAFTER");
  const Expansion result =
      expandArgs(Syntax::CLANG, {"prog", "@" + path("outer.rsp")});
  REQUIRE(result.ok);
  const std::vector<std::string> expected = {"prog", "-DBEFORE", "-DINNER",
                                             "-DAFTER"};
  CHECK_EQ(result.args, expected);
}

TEST("the same file can be included twice") {
  makeFile("inner.rsp", "-DINNER");
  makeFile("outer.rsp", "@" + path("inner.rsp") + " @" + path("inner.rsp"));
  const Expansion result =
      expandArgs(Syntax::CLANG, {"prog", "@" + path("outer.rsp")});
  REQUIRE(result.ok);
  const std::vector<std::string> expected = {"prog", "-DINNER", "-DINNER"};
  CHECK_EQ(result.args, expected);
}

TEST("an included file can be missing") {
  makeFile("outer.rsp", "-DA @" + path("missing.rsp") + " -DB");
  const Expansion result =
      expandArgs(Syntax::CLANG, {"prog", "@" + path("outer.rsp")});
  REQUIRE(result.ok);
  const std::vector<std::string> expected = {"prog", "-DA",
                                             "@" + path("missing.rsp"), "-DB"};
  CHECK_EQ(result.args, expected);
}

TEST("a nested file is found from the current directory") {
  makeFile("sub/inner.rsp", "-DINNER");
  makeFile("outer.rsp", "@sub/inner.rsp");
  makeFile("sub/outer2.rsp", "@inner.rsp");

  {
    ut::ScopedCwd cwd(ut::tmpDir());
    const Expansion result =
        expandArgs(Syntax::CLANG, {"prog", "@outer.rsp"});
    REQUIRE(result.ok);
    CHECK_EQ(result.args.size(), 2);
    CHECK_EQ(result.args[1], "-DINNER");

    // The directory of the including file does not count.
    const Expansion other =
        expandArgs(Syntax::CLANG, {"prog", "@sub/outer2.rsp"});
    REQUIRE(other.ok);
    CHECK_EQ(other.args[1], "@inner.rsp");
  }
}

TEST("a file that includes itself is an error") {
  const std::string file = path("self.rsp");
  makeFile("self.rsp", "-DA @" + file);
  const Expansion result = expandArgs(Syntax::CLANG, {"prog", "@" + file});
  CHECK(!result.ok);
  CHECK_CONTAINS(result.output, "response file '" + file + "' includes itself");
}

TEST("files that include each other are an error") {
  makeFile("a.rsp", "-DA @" + path("b.rsp"));
  makeFile("b.rsp", "-DB @" + path("c.rsp"));
  makeFile("c.rsp", "-DC @" + path("a.rsp"));

  for (Syntax syntax : {Syntax::CLANG, Syntax::LLD, Syntax::GCC}) {
    const Expansion result = expandArgs(syntax, {"prog", "@" + path("a.rsp")});
    CHECK(!result.ok);
    CHECK_CONTAINS(result.output, "includes itself");
  }
}

TEST("a cycle through a link is found") {
  makeFile("real.rsp", "-DA @" + path("link.rsp"));
  REQUIRE(ut::makeSymlink(path("real.rsp"), path("link.rsp")));
  const Expansion result =
      expandArgs(Syntax::CLANG, {"prog", "@" + path("real.rsp")});
  CHECK(!result.ok);
  CHECK_CONTAINS(result.output, "includes itself");

  const Expansion viaLink =
      expandArgs(Syntax::CLANG, {"prog", "@" + path("link.rsp")});
  CHECK(!viaLink.ok);
}

TEST("a cycle through a hard link is found") {
  const std::string first = makeFile("first.rsp", "");
  makeFile("first.rsp", "-DA @" + path("second.rsp"));
  REQUIRE(link(first.c_str(), path("second.rsp").c_str()) == 0);
  const Expansion result = expandArgs(Syntax::CLANG, {"prog", "@" + first});
  CHECK(!result.ok);
}

// A chain of n files, each one including the next.
static std::string makeChain(int n) {
  for (int i = 1; i <= n; ++i) {
    const std::string content = i < n ? "@" + path("n" + std::to_string(i + 1))
                                      : "-DDEEP";
    REQUIRE(ut::writeFile(path("n" + std::to_string(i)), content + "\n"));
  }

  return path("n1");
}

TEST("files nested 256 deep are read") {
  const std::string first = makeChain(256);
  const Expansion result = expandArgs(Syntax::CLANG, {"prog", "@" + first});
  REQUIRE(result.ok);
  CHECK_EQ(result.args.size(), 2);
  CHECK_EQ(result.args[1], "-DDEEP");
}

TEST("files nested 257 deep are an error") {
  const std::string first = makeChain(257);
  const Expansion result = expandArgs(Syntax::CLANG, {"prog", "@" + first});
  CHECK(!result.ok);
  CHECK_CONTAINS(result.output, "response files are nested too deeply at '" +
                                    path("n257") + "'");
}

TEST("a chain of 1000 files is an error and not a crash") {
  const std::string first = makeChain(1000);
  const Expansion result = expandArgs(Syntax::GCC, {"prog", "@" + first});
  CHECK(!result.ok);
}

//
// Many arguments
//

TEST("200000 arguments from several files") {
  std::string big;

  for (int i = 0; i < 100000; ++i)
    big += "-DA" + std::to_string(i) + "\n";

  const std::string one = makeFile("one.rsp", big);
  const std::string two = makeFile("two.rsp", big);
  const Expansion result = expandArgs(Syntax::CLANG, {"prog", "@" + one,
                                                      "@" + two});
  REQUIRE(result.ok);
  REQUIRE(result.args.size() == 200001);
  CHECK_EQ(result.args[1], "-DA0");
  CHECK_EQ(result.args[100000], "-DA99999");
  CHECK_EQ(result.args[100001], "-DA0");
  CHECK_EQ(result.args[200000], "-DA99999");
}

//
// execProgram: a long command line in a temporary response file
//

namespace {

// The strings that must come back from the file unchanged.
const char *const NastyArgs[] = {
  "plain", "with space", "q\"uote", "back\\slash", "new\nline", "tab\t",
  "'single'", "$dollar", "`tick`", "", "@atsign", "-DA=\"b c\"", "\\\"",
  "mixed ' \" \\ ", "\xc3\xa9\xe2\x82\xac", "trailing\\", "\\\\", "  ",
  "a\\\nb", "-DX=\"\\\"\"",
};

// A program that succeeds if it gets a response file in /tmp and writes its
// path to the file used.
std::string tmpResponseFileProgram(const std::string &used) {
  return ut::writeScript("prog.sh",
                         "case \"$1\" in\n"
                         "  @/tmp/osxcross-*)\n"
                         "    echo \"${1#@}\" > '" + used + "'\n"
                         "    exit 0 ;;\n"
                         "esac\n"
                         "exit 9\n");
}

// Checks that the program got a response file and that the file is gone now.
// Other files in /tmp do not matter: another process can create or remove its
// own files there at the same time.
void checkResponseFileRemoved(const std::string &used) {
  std::string file;
  REQUIRE(ut::readFile(used, file));
  REQUIRE(!file.empty());
  file.erase(file.size() - 1);
  CHECK(!ut::pathExists(file));
  ut::removeAll(used);
}

} // unnamed namespace

TEST("execProgram passes the arguments in a file") {
  const std::string out = path("received.rsp");
  const std::string tmp = path("tmp");
  REQUIRE(ut::makeDirs(tmp));
  const std::string program = ut::writeScript(
      "prog.sh",
      "echo \"$#\" > \"$OC_UT_OUT.argc\"\n"
      "echo \"$1\" > \"$OC_UT_OUT.arg1\"\n"
      "cp \"${1#@}\" \"$OC_UT_OUT\"\n"
      "ls -l \"${1#@}\" | cut -c1-10 > \"$OC_UT_OUT.mode\"\n"
      "exit 7\n");

  std::vector<std::string> args = {"progname"};

  for (const char *arg : NastyArgs)
    args.push_back(arg);

  EXPECT_EXIT(7, "") {
    ut::ScopedEnv outVar("OC_UT_OUT", out.c_str());
    ut::ScopedEnv tmpVar("TMPDIR", tmp.c_str());
    responsefile::execProgram(program, args);
    FAIL("execProgram returned");
  };

  std::string argc, arg1, mode;
  REQUIRE(ut::readFile(out + ".argc", argc));
  REQUIRE(ut::readFile(out + ".arg1", arg1));
  REQUIRE(ut::readFile(out + ".mode", mode));
  // One argument: @<file> in the directory of TMPDIR.
  CHECK_EQ(argc, "1\n");
  CHECK_EQ(arg1.compare(0, tmp.size() + 1 + 1, "@" + tmp + "/"), 0);
  CHECK_CONTAINS(arg1, "/osxcross-");
  CHECK_EQ(mode, "-rw-------\n");
  // The file is deleted after the program has ended.
  CHECK_EQ(listFiles(tmp).size(), 2);

  // Every reader gets the arguments back unchanged.
  for (Syntax syntax : {Syntax::CLANG, Syntax::LLD, Syntax::GCC}) {
    const Expansion result = expandArgs(syntax, {"prog", "@" + out});
    REQUIRE(result.ok);
    CHECK_EQ(result.output, "");
    CHECK_EQ(argsText(result.args, 1, result.args.size()),
             argsText(args, 1, args.size()));
  }
}

TEST("execProgram ends with the exit status of the program") {
  const std::string program = ut::writeScript("prog.sh", "exit 42\n");
  EXPECT_EXIT(42, "") {
    responsefile::execProgram(program, {"progname", "-c"});
  };

  const std::string zero = ut::writeScript("zero.sh", "exit 0\n");
  EXPECT_EXIT(0, "") {
    responsefile::execProgram(zero, {"progname"});
  };
}

TEST("execProgram uses /tmp if TMPDIR is unusable") {
  const std::string used = path("used");
  const std::string program = tmpResponseFileProgram(used);

  for (const char *dir : {"/nonexistent/dir", ""}) {
    EXPECT_EXIT(0, "") {
      ut::ScopedEnv tmpVar("TMPDIR", dir);
      responsefile::execProgram(program, {"progname", "-c"});
    };

    checkResponseFileRemoved(used);
  }
}

TEST("execProgram returns 1 if the program cannot start") {
  const std::string tmp = path("tmp");
  REQUIRE(ut::makeDirs(tmp));
  ut::ScopedEnv tmpVar("TMPDIR", tmp.c_str());
  ut::CaptureStderr capture;
  const int status = responsefile::execProgram(path("missing-program"),
                                               {"progname", "-c"});
  CHECK_EQ(status, 1);
  CHECK_CONTAINS(capture.str(), "cannot execute '" + path("missing-program") +
                                    "': No such file or directory");
  // No file is left behind.
  CHECK_EQ(listFiles(tmp).size(), 2);
}

TEST("no temporary file survives a file-size limit") {
  const std::string tmp = path("tmp");
  REQUIRE(ut::makeDirs(tmp));
  const std::string program = ut::writeScript("true", "exit 0\n");

  EXPECT_EXIT(0, "cannot write the response file") {
    ut::ScopedEnv tmpVar("TMPDIR", tmp.c_str());
    const struct rlimit limit = {16, 16};
    REQUIRE(setrlimit(RLIMIT_FSIZE, &limit) == 0);
    CHECK_EQ(responsefile::execProgram(program,
                                      {"true", std::string(128, 'x')}), 1);
  };

  CHECK_EQ(listFiles(tmp).size(), 2);
}

TEST("execProgram reports descriptor exhaustion") {
#if (defined(__APPLE__) || defined(__FreeBSD__)) && defined(__has_feature)
#if __has_feature(undefined_behavior_sanitizer)
  SKIP("UBSan needs free descriptors for libc++ vptr checks on this host");
#endif
#endif
  const std::string tmp = path("tmp");
  REQUIRE(ut::makeDirs(tmp));
  const std::string program = ut::writeScript("true", "exit 0\n");

  EXPECT_EXIT(0, "cannot create the response file") {
    ut::ScopedEnv tmpVar("TMPDIR", tmp.c_str());
    const struct rlimit limit = {3, 3};
    REQUIRE(setrlimit(RLIMIT_NOFILE, &limit) == 0);
    CHECK_EQ(responsefile::execProgram(program, {"true", "-c"}), 1);
  };

#ifndef __FreeBSD__
  // mkstemp() of FreeBSD can leave an empty file behind when it runs out of
  // descriptors; the wrapper cannot prevent that.
  CHECK_EQ(listFiles(tmp).size(), 2);
#endif
}

TEST("execProgram uses /tmp if TMPDIR is not writable") {
  if (!geteuid()) {
    SKIP("root can write to any directory");
  }

  // getTempDir() falls back to /tmp for a directory that is not writable, so
  // the file is still written.
  const std::string tmp = path("readonly");
  REQUIRE(ut::makeDirs(tmp));
  REQUIRE(chmod(tmp.c_str(), 0555) == 0);
  const std::string used = path("used");
  const std::string program = tmpResponseFileProgram(used);

  EXPECT_EXIT(0, "") {
    ut::ScopedEnv tmpVar("TMPDIR", tmp.c_str());
    responsefile::execProgram(program, {"progname", "-c"});
  };

  checkResponseFileRemoved(used);
}

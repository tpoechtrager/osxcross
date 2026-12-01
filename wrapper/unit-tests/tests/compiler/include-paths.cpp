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


// Include paths of the user that lead to the headers of the host.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/compiler/compiler.h"

using namespace driver;

namespace {

void checkIncludeDiagnostic(const Run &run, const std::string &message) {
#ifdef __APPLE__
  CHECK_NOT_CONTAINS(run.diagnostics, message);
#else
  CHECK_CONTAINS(run.diagnostics, message);
#endif
}

} // unnamed namespace

TEST("an include path of the host gets a warning") {
  Installation inst;
  const char *const dirs[] = {"/usr/include", "/usr/local/include",
                              "/usr/include/foo"};
  const char *const options[] = {"-I", "-isystem", "-cxx-isystem",
                                 "-icxx-isystem"};

  for (const char *dir : dirs) {
    for (const char *option : options) {
      const Run separate = inst.run(Clang, {option, dir, "-c", "a.c"});
      checkSucceeded(separate);
      checkIncludeDiagnostic(separate, std::string("possibly dangerous include "
                             "path specified: '") + option + " " + dir + "'");
      // The option is passed on.
      CHECK(separate.has(option));
    }

    const Run joined = inst.run(Clang, {std::string("-I") + dir, "-c", "a.c"});
    checkSucceeded(joined);
    checkIncludeDiagnostic(joined,
                           std::string("possibly dangerous include path "
                                       "specified: '-I ") + dir + "'");
  }
}

TEST("--include-directory gets the warning, too") {
  Installation inst;
  const Run run = inst.run(Clang, {"--include-directory=/usr/include", "-c",
                                   "a.c"});
  checkSucceeded(run);
  checkIncludeDiagnostic(run, "possibly dangerous include path specified");
  const Run separate =
      inst.run(Clang, {"--include-directory", "/usr/include", "-c", "a.c"});
  checkIncludeDiagnostic(separate, "possibly dangerous include path");
}

TEST("other include paths get no warning") {
  Installation inst;
  const char *const dirs[] = {"/opt/include", "include", "/usr", "/usr/inc",
                              "."};

  for (const char *dir : dirs) {
    ut::Context context(std::string("-I ") + dir);
    const Run run = inst.run(Clang, {"-I", dir, "-c", "a.c"});
    checkSucceeded(run);
    CHECK_EQ(run.diagnostics, "");
  }
}

TEST("the include path warning can be turned off") {
  Installation inst;
  const Run run = inst.run(Clang, {"-I", "/usr/include", "-c", "a.c"},
                           {"OSXCROSS_NO_INCLUDE_PATH_WARNINGS=1"});
  checkSucceeded(run);
  CHECK_EQ(run.diagnostics, "");
  CHECK_EQ(run.argAfter("-I"), "/usr/include");
}

TEST("an include path that leads to the host gets a warning") {
  Installation inst;
  REQUIRE(ut::makeSymlink("/usr/include", ut::tmpDir() + "/hostinc"));
  const Run run =
      inst.run(Clang, {"-I", ut::tmpDir() + "/hostinc", "-c", "a.c"});
  checkSucceeded(run);
  checkIncludeDiagnostic(run, "possibly dangerous include path specified");
}

TEST("-idirafter, -iquote, -iframework and -F get the warning, too") {
  Installation inst;
  const StringVector lines[] = {
    {"-idirafter", "/usr/include"},
    {"--include-directory-after=/usr/include"},
    {"--include-directory-after", "/usr/include"},
    {"-iquote", "/usr/include"},
    {"-iframework", "/usr/include"},
    {"-F", "/usr/include"},
    {"-F/usr/include"}
  };

  for (const StringVector &line : lines) {
    StringVector args = line;
    args.push_back("-c");
    args.push_back("a.c");
    ut::Context context(args[0]);
    const Run run = inst.run(Clang, args);
    checkSucceeded(run);
    checkIncludeDiagnostic(run, "possibly dangerous include path specified");
  }
}

TEST("the include path options get no warning for other paths") {
  Installation inst;

  for (const char *option : {"-idirafter", "-iquote", "-iframework", "-F"}) {
    const Run run = inst.run(Clang, {option, "/opt/include", "-c", "a.c"});
    checkSucceeded(run);
    CHECK_EQ(run.diagnostics, "");
    CHECK_EQ(run.argAfter(option), "/opt/include");
  }
}

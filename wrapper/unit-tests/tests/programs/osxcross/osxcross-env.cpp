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

// osxcross-env.

#include <cstdlib>
#include <string>

#include "framework/harness.h"
#include "framework/test.h"

using namespace harness;

TEST("it adds the directory of the installation to PATH") {
  Installation inst;
  const Run run = inst.run("osxcross-env", StringVector(),
                           {"PATH=/usr/bin:/bin"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out,
           "\nexport PATH=/usr/bin:/bin:" + inst.binDir() + "\n\n");
  CHECK_EQ(run.diagnostics, "");
}

TEST("it does not add the directory twice") {
  Installation inst;
  const Run run = inst.run("osxcross-env", StringVector(),
                           {"PATH=/usr/bin:" + inst.binDir() + ":/bin"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out,
           "\nexport PATH=/usr/bin:" + inst.binDir() + ":/bin\n\n");
}

TEST("-v= prints the value of one variable") {
  Installation inst;
  const Run run = inst.run("osxcross-env", {"-v=PATH"}, {"PATH=/usr/bin"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "/usr/bin:" + inst.binDir() + "\n");
}

TEST("empty elements of PATH are dropped") {
  Installation inst;
  const Run run = inst.run("osxcross-env", {"-v=PATH"},
                           {"PATH=:/usr/bin::/bin:"});
  CHECK_EQ(run.proc.out, "/usr/bin:/bin:" + inst.binDir() + "\n");
}

TEST("a path with a space is escaped") {
  Installation inst;
  const Run run = inst.run("osxcross-env", {"-v=PATH"},
                           {"PATH=/opt/a b:/usr/bin"});
  CHECK_EQ(run.proc.out, "/opt/a\\ b:/usr/bin:" + inst.binDir() + "\n");
}

TEST("an unknown variable is an error") {
  Installation inst;
  const Run run = inst.run("osxcross-env", {"-v=FOO"}, {"PATH=/usr/bin"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK_EQ(run.proc.out, "");
  CHECK_CONTAINS(run.diagnostics, "unknown variable 'FOO'");
}

TEST("another argument is an error") {
  Installation inst;
  CHECK_EQ(inst.run("osxcross-env", {"PATH"}, {"PATH=/usr/bin"}).proc.exitCode,
           1);
  CHECK_EQ(inst.run("osxcross-env", {"-v"}, {"PATH=/usr/bin"}).proc.exitCode,
           1);
}

TEST("started by a C shell it shows the command for csh") {
  // The wrapper looks only at the name of its parent process. This test
  // starts itself under the name csh, and that process starts the wrapper.
  if (ut::isSubRun()) {
    const std::string dir = getenv("UT_CSH_RESULT");
    Installation inst;
    const Run all = inst.run("osxcross-env", StringVector());
    const Run value = inst.run("osxcross-env", {"-v=PATH"});
    REQUIRE(ut::writeFile(dir + "/all", all.proc.err));
    REQUIRE(ut::writeFile(dir + "/value", value.proc.err));
    return;
  }

  const std::string result = ut::tmpDir() + "/csh-result";
  REQUIRE(ut::makeDirs(result));
  const ut::RunResult sub =
      ut::runThisTestInNewProcess({"UT_CSH_RESULT=" + result}, "", "csh");

  if (sub.exitCode != 0)
    FAIL("the process that started the wrapper failed:\n" + sub.out);

  Installation inst;
  std::string all, value;
  REQUIRE(ut::readFile(result + "/all", all));
  REQUIRE(ut::readFile(result + "/value", value));
  CHECK_CONTAINS(all, "you are invoking this program from a C shell");
  CHECK_CONTAINS(all, "setenv PATH `");
  CHECK_CONTAINS(all, "/osxcross-env -v=PATH`");

  // Not for a single variable, which csh can use as well.
  CHECK_NOT_CONTAINS(value, "C shell");

  // Not for another shell.
  const Run run = inst.run("osxcross-env", StringVector());
  CHECK_NOT_CONTAINS(run.proc.err, "C shell");
}

// A missing PATH is an empty one: the new PATH has only the directory of the
// installation.
TEST("a missing PATH is a warning and not a crash") {
  Installation inst;
  const Run run = inst.run("osxcross-env", StringVector(), {"PATH"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.diagnostics, "osxcross: warning: PATH is not set, so the new "
                            "PATH only holds " + inst.binDir() + "\n");
  CHECK_EQ(run.proc.out, "\nexport PATH=" + inst.binDir() + "\n\n");
}

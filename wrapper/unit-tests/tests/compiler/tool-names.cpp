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

// How the wrapper finds the architecture, the OS and the compiler in the
// name it was called by, and what it does with names that do not fit.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/compiler/compiler.h"

using namespace driver;

TEST("the name gives the architecture") {
  Installation inst;
  struct {
    const char *tool;
    const char *arch;
    const char *triple;
  } const tools[] = {
    {"x86_64-apple-darwin27.3-clang", "x86_64", "x86_64-apple-darwin27.3"},
    {"arm64-apple-darwin27.3-clang", "arm64", "arm64-apple-darwin27.3"},
    {"arm64e-apple-darwin27.3-clang", "arm64e", "arm64e-apple-darwin27.3"},
    {"aarch64-apple-darwin27.3-clang", "arm64", "arm64-apple-darwin27.3"},
    {"o64-clang", "x86_64", "x86_64-apple-darwin27.3"},
    {"oa64-clang", "arm64", "arm64-apple-darwin27.3"},
    {"oa64e-clang", "arm64e", "arm64e-apple-darwin27.3"},
  };

  for (const auto &entry : tools) {
    const Run run = inst.run(entry.tool, {"-c", "a.c"});
    checkSucceeded(run);
    CHECK_EQ(run.argAfter("-arch"), entry.arch);
    CHECK_EQ(run.count("-arch"), 1);
    CHECK_EQ(run.argAfter("-target"), entry.triple);
  }
}

TEST("cc and c++ select the default Clang driver") {
  Installation inst;

  const Run cc = inst.run("x86_64-apple-" OSXCROSS_TARGET "-cc", {"-c", "a.c"});
  checkSucceeded(cc);
  CHECK_EQ(cc.argv0, "clang");
  CHECK(!cc.hasPrefix("-stdlib="));

  const Run cxx =
      inst.run("x86_64-apple-" OSXCROSS_TARGET "-c++", {"-c", "a.cpp"});
  checkSucceeded(cxx);
  CHECK_EQ(cxx.argv0, "clang++");
  CHECK(cxx.has("-stdlib=libc++"));
}

TEST("an alias takes the same tools as a triple") {
  Installation inst;
  inst.installTool("clang");

  const Run cc = inst.run("o64-cc", {"-c", "a.c"});
  checkSucceeded(cc);
  CHECK_EQ(cc.argv0, "clang");
  CHECK_EQ(cc.argAfter("-arch"), "x86_64");

  const Run cxx = inst.run("oa64-c++", {"-c", "a.cpp"});
  checkSucceeded(cxx);
  CHECK_EQ(cxx.argv0, "clang++");
  CHECK_EQ(cxx.argAfter("-arch"), "arm64");

  // A program of the wrapper, for the architecture of the alias.
  CHECK_EQ(inst.run("oa64-xcrun", {"-f", "clang"}).proc.out,
           inst.binDir() + "/arm64-apple-" OSXCROSS_TARGET "-clang\n");
}

TEST("a name the wrapper cannot read is an error") {
  Installation inst;

  for (const char *name : {
           "clang",                            // no target
           "x86_64",                           // no OS
           "x86_64-apple",                     // no darwin
           "x86_64-apple-linux27.3-clang",     // another OS
           "x86_64-apple-linux-clang",         // another OS, no version
           "x86_64-pc-darwin27.3-clang",       // another vendor
           "x86_64-unknown-darwin27.3-clang",  // another vendor
           "mips-apple-darwin27.3-clang",      // an unknown architecture
           "x86_64-apple-darwin27.3",          // no compiler
           "x86_64clang",                      // no dash after the arch
           "longer-than-15-characters",        // no dash after the arch
           "averyveryverylongarchitecture-apple-darwin27.3-clang",
       }) {
    checkFailed(inst.run(name, {"-c", "a.c"}),
                "cannot detect the target from '" + std::string(name) + "'");
  }
}

TEST("the error says why the name is no target") {
  Installation inst;
  const struct {
    const char *name;
    const char *reason;
  } cases[] = {
    {"clang", "'clang' is not of the form <arch>-<vendor>-<os>"},
    {"mips-apple-darwin27.3-clang", "unknown architecture 'mips'"},
    {"x86_64-pc-darwin27.3-clang", "unknown vendor 'pc', expected 'apple'"},
    {"x86_64-apple-macosx12-clang",
     "unknown OS 'macosx12', expected 'darwin<version>'"},
    {"x86_64-apple-darwinfoo-clang",
     "invalid version 'foo' in OS 'darwinfoo'"},
    {"x86_64-apple-darwin27.3",
     "nothing follows the OS 'darwin27.3'"},
  };

  for (const auto &c : cases) {
    checkFailed(inst.run(c.name, {"-c", "a.c"}),
                std::string("cannot detect the target from '") + c.name +
                    "': " + c.reason);
  }
}

TEST("an alias ends with '-' or the name") {
  Installation inst;
  // o64h is an alias of its own, not o64 followed by more characters. This
  // build does not support x86_64h, so the name is read but the architecture is
  // refused.
  checkFailed(inst.run("o64h-clang", {"-c", "a.c"}),
              "architecture 'x86_64h' is not supported");
  checkFailed(inst.run("x86_64h-apple-darwin27.3-clang", {"-c", "a.c"}),
              "architecture 'x86_64h' is not supported");
  checkFailed(inst.run("o32-clang", {"-c", "a.c"}),
              "architecture 'i386' is not supported");

  checkFailed(inst.run("o64x-clang", {"-c", "a.c"}),
              "cannot detect the target from 'o64x-clang'");
}

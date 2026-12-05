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


// The options of the wrapper that Clang may not use: --start-no-unused-
// arguments and --end-no-unused-arguments around them for Clang 14 and later,
// -Qunused-arguments once for the older Clang, nothing for GCC.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/driver/compiler.h"

using namespace harness;

namespace {

const char *const Start = "--start-no-unused-arguments";
const char *const End = "--end-no-unused-arguments";

// The number of the pair of markers around the argument at index: 1 for the
// first pair, 0 if it is in none.
int groupAt(const Run &run, size_t index) {
  int group = 0;
  bool open = false;

  for (size_t i = 0; i < run.args.size() && i <= index; ++i) {
    if (run.args[i] == Start) {
      ++group;
      open = true;
    } else if (run.args[i] == End) {
      open = false;
    }
  }

  return open && run.args[index] != Start ? group : 0;
}

// The group of the first occurrence of the argument after position from.
int groupOf(const Run &run, const std::string &arg, size_t from = 0) {
  for (size_t i = from; i < run.args.size(); ++i) {
    if (run.args[i] == arg)
      return groupAt(run, i);
  }

  return 0;
}

// True if the argument is between markers.
bool marked(const Run &run, const std::string &arg) {
  return groupOf(run, arg) != 0;
}

// Checks that the markers come in pairs that do not nest and that each enclose
// at least one argument.
void checkWellFormed(const Run &run) {
  CHECK_EQ(run.count(Start), run.count(End));
  bool open = false;

  for (size_t i = 0; i < run.args.size(); ++i) {
    if (run.args[i] == Start) {
      CHECK(!open);
      open = true;
      CHECK(i + 1 < run.args.size() && run.args[i + 1] != End);
    } else if (run.args[i] == End) {
      CHECK(open);
      open = false;
    }
  }

  CHECK(!open);
}

// Checks that there are no markers and no -Qunused-arguments.
void checkNoMarkers(const Run &run) {
  CHECK(!run.has(Start));
  CHECK(!run.has(End));
  CHECK(!run.has("-Qunused-arguments"));
}

// Checks that there are markers and no -Qunused-arguments.
void checkMarkersOnly(const Run &run) {
  CHECK(!run.has("-Qunused-arguments"));
  CHECK(run.count(Start) >= 1);
  checkWellFormed(run);
}

// Checks the command for Clang before 14: no markers, -Qunused-arguments once.
void checkQunusedOnly(const Run &run) {
  CHECK(!run.has(Start));
  CHECK(!run.has(End));
  CHECK_EQ(run.count("-Qunused-arguments"), 1);
}

// Creates a MacPorts directory with all its subdirectories.
void makeMacPorts(Installation &inst) {
  const std::string macports = inst.root() + "/macports/pkgs/opt/local";
  REQUIRE(ut::makeDirs(macports + "/include"));
  REQUIRE(ut::makeDirs(macports + "/lib"));
  REQUIRE(ut::makeDirs(macports + "/Library/Frameworks"));
}

} // unnamed namespace

//
// Clang 14 and later
//

TEST("clang++-libc++ marks -nostdinc++ and nothing else") {
  Installation inst;
  const Run run = inst.run("o64-clang++-libc++", {"-c", "a.cpp"});
  checkSucceeded(run);
  checkMarkersOnly(run);
  CHECK_EQ(run.count(Start), 1);
  CHECK(marked(run, "-nostdinc++"));
  CHECK(!marked(run, "-stdlib=libc++"));
  CHECK(!marked(run, "-isysroot"));
  CHECK(!marked(run, "-c"));
  CHECK(!marked(run, "a.cpp"));
  CHECK(run.orderOf(Start, "-nostdinc++"));
  CHECK(run.orderOf("-nostdinc++", End));
  CHECK(run.orderOf(End, "-c"));
  CHECK(!run.has("-Qunused-arguments"));
}

TEST("clang++-gstdc++ marks its options") {
  Installation inst;
  inst.installGCCLibstdcxx();
  const Run run = inst.run("o64-clang++-gstdc++", {"-c", "a.cpp"});
  checkSucceeded(run);
  checkMarkersOnly(run);
  CHECK(marked(run, "-stdlib=libstdc++"));
  CHECK(marked(run, "-nostdinc++"));
  CHECK(!marked(run, "-femulated-tls"));
  CHECK(!marked(run, "-c"));
}

TEST("clang++-gstdc++ links its libraries in one group") {
  Installation inst(Flavor::STABLE_SDK_27_3);
  inst.installGCCLibstdcxx();
  const Run run = inst.run("o64-clang++-gstdc++", {"a.o", "-o", "a.out"},
                           {"OSXCROSS_GCC_NO_STATIC_RUNTIME=1"});
  checkSucceeded(run);
  checkMarkersOnly(run);
  const int group = groupOf(run, "-nodefaultlibs");
  CHECK(group != 0);
  CHECK_EQ(groupOf(run, "-L"), group);
  CHECK_EQ(groupOf(run, "-l"), group);
  CHECK_EQ(groupOf(run, "-lc"), group);
  CHECK_EQ(groupOf(run, "-Wl,-no_compact_unwind"), group);
  // The libraries of the user are not part of it.
  CHECK(!marked(run, "a.o"));
  CHECK(!marked(run, "-o"));
}

TEST("the llvm flavor has no -no_compact_unwind") {
  Installation inst;
  inst.installGCCLibstdcxx();
  const Run run = inst.run("o64-clang++-gstdc++", {"a.o", "-o", "a.out"});
  checkSucceeded(run);
  CHECK(!run.has("-Wl,-no_compact_unwind"));
  CHECK(marked(run, "-nodefaultlibs"));
  CHECK(marked(run, "-lc"));
}

TEST("an option and its value stay in one group") {
  Installation inst(Flavor::STABLE_SDK_27_3);
  inst.installGCCLibstdcxx();
  makeMacPorts(inst);
  const Run run = inst.run("o64-clang++-gstdc++", {"a.o", "-o", "a.out"},
                           {"OSXCROSS_GCC_NO_STATIC_RUNTIME=1",
                            "OSXCROSS_MP_INC=1"});
  checkSucceeded(run);
  checkMarkersOnly(run);

  for (const char *option : {"-L", "-l", "-isystem", "-iframework"}) {
    for (size_t i = 0; i + 1 < run.args.size(); ++i) {
      if (run.args[i] != option)
        continue;

      // Not every -isystem is marked, but its value never gets another group.
      CHECK_EQ(groupAt(run, i), groupAt(run, i + 1));
    }
  }
}

TEST("MacPorts directories are marked and come last") {
  Installation inst;
  makeMacPorts(inst);
  const Run run = inst.run(Clang, {"-c", "a.c", "-DX"}, {"OSXCROSS_MP_INC=1"});
  checkSucceeded(run);
  checkMarkersOnly(run);
  // The first pair holds the options of the C++ library.
  CHECK_EQ(run.count(Start), 2);
  CHECK_EQ(groupOf(run, "-stdlib=libc++"), 1);
  const std::string macports = inst.binDir() + "/../macports/pkgs/opt/local";
  const int group = groupOf(run, macports + "/include");
  CHECK_EQ(group, 2);
  CHECK(run.orderOf("-DX", macports + "/include"));
  CHECK(run.orderOf("a.c", macports + "/include"));
  CHECK_EQ(groupOf(run, macports + "/lib"), group);
  CHECK_EQ(groupOf(run, macports + "/Library/Frameworks"), group);
  CHECK_EQ(run.argAfter("-L"), macports + "/lib");
  CHECK_EQ(run.argAfter("-iframework"), macports + "/Library/Frameworks");
  CHECK(run.orderOf("-DX", "-iframework"));
  CHECK(run.orderOf("-DX", "-L"));
  CHECK(!marked(run, "-DX"));
  CHECK(!marked(run, "a.c"));
}

TEST("-fuse-ld=lld is marked when linking") {
  Installation inst(Flavor::LLVM_SDK_27_3);
  const Run run = inst.run(Clang, {"a.o", "-o", "a.out"});
  checkSucceeded(run);
  checkMarkersOnly(run);
  CHECK(marked(run, "-fuse-ld=lld"));
  CHECK(!marked(run, "a.o"));
  CHECK(!marked(run, "-o"));
}

TEST("a precompiled header gets -fuse-ld=lld in markers") {
  Installation inst(Flavor::LLVM_SDK_27_3);
  const Run run =
      inst.run(Clang, {"-Werror", "-x", "c-header", "foo.h", "-o", "foo.pch"});
  checkSucceeded(run);
  checkMarkersOnly(run);
  CHECK(marked(run, "-fuse-ld=lld"));
  CHECK(!marked(run, "-Werror"));
  CHECK(!marked(run, "foo.h"));
  CHECK(!marked(run, "foo.pch"));
}

TEST("every call gets its own pair of markers") {
  Installation inst(Flavor::LLVM_SDK_27_3);
  inst.installGCCLibstdcxx();
  makeMacPorts(inst);
  const Run run = inst.run("o64-clang++-gstdc++", {"a.o", "-o", "a.out"},
                           {"OSXCROSS_MP_INC=1"});
  checkSucceeded(run);
  checkMarkersOnly(run);
  CHECK(run.count(Start) >= 3);
  CHECK(marked(run, "-fuse-ld=lld"));
  CHECK(marked(run, "-nostdinc++"));
  CHECK(marked(run, "-nodefaultlibs"));
}

TEST("the unused options of the user stay visible") {
  Installation inst;
  const Run run = inst.run("o64-clang++-libc++",
                           {"-c", "foo.cpp", "-Wl,-dead_strip"});
  checkSucceeded(run);
  CHECK(!run.has("-Qunused-arguments"));
  CHECK(run.has("-Wl,-dead_strip"));
  CHECK(!marked(run, "-Wl,-dead_strip"));
  CHECK(!marked(run, "foo.cpp"));
}

TEST("the unused options of the user stay visible with "
     "MacPorts") {
  Installation inst;
  makeMacPorts(inst);
  const Run run = inst.run(Clang, {"-Werror", "-c", "a.c", "-Wl,-dead_strip"},
                           {"OSXCROSS_MP_INC=1"});
  checkSucceeded(run);
  CHECK(!run.has("-Qunused-arguments"));
  CHECK(!marked(run, "-Wl,-dead_strip"));
  CHECK(!marked(run, "-Werror"));
}

TEST("Clang 14 is the first with markers") {
  Installation inst;
  inst.useClang("14.0.6");
  const Run run = inst.run("o64-clang++-libc++", {"-c", "a.cpp"});
  checkSucceeded(run);
  checkMarkersOnly(run);
  CHECK(marked(run, "-nostdinc++"));
}

//
// Plain options
//

TEST("the default libstdc++ passes -stdlib= plainly") {
  Installation inst;
  inst.linkSDK("MacOSX10.13.sdk");

  for (const char *clang : {"14.0.6", "13.0.1"}) {
    inst.useClang(clang);
    const Run run = inst.run(
        "o64-clang++-stdc++",
        {"-isysroot", Installation::dataSDK("MacOSX10.13.sdk"),
         "-mmacosx-version-min=10.9", "-c", "a.cpp"});
    checkSucceeded(run);
    CHECK(run.has("-stdlib=libstdc++"));
    checkNoMarkers(run);
  }
}

//
// Clang before 14
//

TEST("Clang 13 gets no markers but -Qunused-arguments once") {
  Installation inst;
  inst.useClang("13.0.1");
  const Run run = inst.run("o64-clang++-libc++", {"-c", "a.cpp"});
  checkSucceeded(run);
  checkQunusedOnly(run);
  CHECK(run.has("-nostdinc++"));
}

TEST("Clang 13 passes -Qunused-arguments once for all "
     "groups") {
  Installation inst(Flavor::LLVM_SDK_27_3);
  inst.useClang("13.0.1");
  inst.installGCCLibstdcxx();
  makeMacPorts(inst);
  const Run run = inst.run("o64-clang++-gstdc++", {"a.o", "-o", "a.out"},
                           {"OSXCROSS_MP_INC=1"});
  checkSucceeded(run);
  checkQunusedOnly(run);
  CHECK(run.has("-fuse-ld=lld"));
  CHECK(run.has("-nostdinc++"));
  CHECK(run.has("-nodefaultlibs"));
  CHECK(run.has("-iframework"));
  // The option and its value are not split.
  CHECK(run.argAfter("-L") != "-Qunused-arguments");
  CHECK(run.argAfter("-iframework") != "-Qunused-arguments");
}

//
// GCC
//

TEST("GCC never gets markers or -Qunused-arguments") {
  Installation inst;
  inst.installFakeGCC();
  makeMacPorts(inst);

  for (const char *tool : {"x86_64-apple-darwin27.3-g++", "o64-g++-libc++"}) {
    for (const char *mode : {"-c", "-o"}) {
      const bool link = std::string(mode) == "-o";
      const Run run = link ? inst.run(tool, {"a.o", "-o", "a.out"},
                                      {"OSXCROSS_MP_INC=1"})
                           : inst.run(tool, {"-c", "a.cpp"},
                                      {"OSXCROSS_MP_INC=1"});
      checkSucceeded(run);
      checkNoMarkers(run);
    }
  }
}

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

// lipo of the llvm flavor: it starts osxcross-cctools-lipo if there is one
// and llvm-lipo otherwise.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"

using namespace harness;

namespace {

// An installation with a directory fakebin in the PATH, where the tools
// write their name and arguments to <work>/lipo.log.
struct LipoInstallation {
  explicit LipoInstallation(Flavor flavor = Flavor::LLVM_SDK_27_3)
      : inst(flavor) {
    inst.installTool("lipo");
    work = inst.workDir();
    fakeBin = work + "/fakebin";
    REQUIRE(ut::makeDirs(fakeBin));
  }

  void addTool(const std::string &name) {
    REQUIRE(ut::writeFile(fakeBin + "/" + name,
                          "#!/bin/sh\necho \"" + name + " $*\" >> " + work +
                              "/lipo.log\nexit ${FAKE_LIPO_EXIT:-0}\n",
                          0755));
  }

  Run run(const StringVector &args, const StringVector &env = StringVector()) {
    StringVector all;
    all.push_back("PATH=" + fakeBin + ":/usr/bin:/bin");
    all.insert(all.end(), env.begin(), env.end());
    return inst.run("lipo", args, all);
  }

  std::string log() const {
    std::string content;
    ut::readFile(work + "/lipo.log", content);
    return content;
  }

  Installation inst;
  std::string work;
  std::string fakeBin;
};

} // unnamed namespace

TEST("llvm-lipo is the default") {
  LipoInstallation t;
  t.addTool("llvm-lipo");
  const Run run = t.run({"-info", "a.out"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(t.log(), "llvm-lipo -info a.out\n");
}

TEST("osxcross-cctools-lipo wins if it is there") {
  LipoInstallation t;
  t.addTool("llvm-lipo");
  t.addTool("osxcross-cctools-lipo");
  const Run run = t.run({"-create", "a", "b", "-output", "c"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(t.log(), "osxcross-cctools-lipo -create a b -output c\n");
}

TEST("OSXCROSS_FORCE_LLVM_LIPO selects llvm-lipo") {
  LipoInstallation t;
  t.addTool("llvm-lipo");
  t.addTool("osxcross-cctools-lipo");
  const Run run = t.run({"-info", "a"}, {"OSXCROSS_FORCE_LLVM_LIPO=1"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(t.log(), "llvm-lipo -info a\n");
}

TEST("the exit status is the one of the program") {
  LipoInstallation t;
  t.addTool("llvm-lipo");
  const Run run = t.run({"-info", "a"}, {"FAKE_LIPO_EXIT=5"});
  CHECK_EQ(run.proc.exitCode, 5);
}

TEST("the stable flavor refuses to be a lipo wrapper") {
  LipoInstallation t(Flavor::STABLE_SDK_27_3);
  t.addTool("llvm-lipo");
  const Run run = t.run({"-info", "a"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK(run.proc.err.find("only intended to be used with the OSXCross "
                          "build flavor LLVM") != std::string::npos);
  CHECK_EQ(t.log(), "");
}

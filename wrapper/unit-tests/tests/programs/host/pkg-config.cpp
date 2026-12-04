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

// pkg-config: the wrapper maps OSXCROSS_PKG_CONFIG_* to PKG_CONFIG_*, adds
// the .pc files of the MacPorts packages of the installation and starts the
// pkg-config of the host.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"

using namespace harness;

namespace {

// A pkg-config that prints what the wrapper hands to it.
std::string fakePkgConfig(const Installation &inst) {
  const std::string dir = inst.workDir() + "/fake-pkg-config";
  REQUIRE(ut::writeFile(dir + "/pkg-config",
                        "#!/bin/sh\n"
                        "echo \"path=$PKG_CONFIG_PATH\"\n"
                        "echo \"sysroot=$PKG_CONFIG_SYSROOT_DIR\"\n",
                        0755));
  return dir;
}

// Makes <root>/macports/pkgs/opt/local/lib/pkgconfig and returns the path
// the wrapper gives to pkg-config, which starts with the directory of the
// wrapper.
std::string macPortsPkgConfigDir(const Installation &inst) {
  REQUIRE(ut::makeDirs(inst.root() + "/macports/pkgs/opt/local/lib/pkgconfig"));
  return inst.binDir() + "/../macports/pkgs/opt/local/lib/pkgconfig";
}

} // unnamed namespace

// A .pc file of the user must win over one of a MacPorts package with the
// same name (#132), so the MacPorts directories come last.
TEST("the MacPorts directory comes after the "
     "user's directories") {
  Installation inst;
  const std::string fake = fakePkgConfig(inst);
  const std::string macPorts = macPortsPkgConfigDir(inst);
  const Run run = inst.run("pkg-config", {"--version"},
                           {"PATH=" + fake + ":/usr/bin:/bin",
                            "OSXCROSS_PKG_CONFIG_PATH=/user/one:/user/two"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_CONTAINS(run.proc.out,
                 "path=/user/one:/user/two:" + macPorts + "\n");
  CHECK_CONTAINS(run.proc.out,
                 "sysroot=" + inst.binDir() + "/../macports/pkgs\n");
}

TEST("without a user directory the path is the MacPorts one") {
  Installation inst;
  const std::string fake = fakePkgConfig(inst);
  const std::string macPorts = macPortsPkgConfigDir(inst);
  const Run run = inst.run("pkg-config", {"--version"},
                           {"PATH=" + fake + ":/usr/bin:/bin"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_CONTAINS(run.proc.out, "path=" + macPorts + "\n");
}

// MacPorts packages install .pc files to lib/pkgconfig or to
// share/pkgconfig (#249); both directories count, lib first.
TEST("the MacPorts directories of lib and share are both searched") {
  Installation inst;
  const std::string fake = fakePkgConfig(inst);
  const std::string lib = macPortsPkgConfigDir(inst);
  REQUIRE(ut::makeDirs(inst.root() +
                       "/macports/pkgs/opt/local/share/pkgconfig"));
  const std::string share =
      inst.binDir() + "/../macports/pkgs/opt/local/share/pkgconfig";
  const Run run = inst.run("pkg-config", {"--version"},
                           {"PATH=" + fake + ":/usr/bin:/bin"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_CONTAINS(run.proc.out, "path=" + lib + ":" + share + "\n");

  // Only the one that exists.
  ut::removeAll(inst.root() + "/macports/pkgs/opt/local/lib");
  const Run onlyShare = inst.run("pkg-config", {"--version"},
                                 {"PATH=" + fake + ":/usr/bin:/bin"});
  CHECK_CONTAINS(onlyShare.proc.out, "path=" + share + "\n");
}

TEST("the order is the same with the native variables") {
  Installation inst;
  const std::string fake = fakePkgConfig(inst);
  const std::string macPorts = macPortsPkgConfigDir(inst);
  const Run run =
      inst.run("pkg-config", {"--version"},
               {"PATH=" + fake + ":/usr/bin:/bin",
                "OSXCROSS_PKG_CONFIG_USE_NATIVE_VARIABLES=1",
                "PKG_CONFIG_PATH=/user/one"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_CONTAINS(run.proc.out, "path=/user/one:" + macPorts + "\n");
}

namespace {

// A pkg-config that prints its arguments and the variables PKG_CONFIG_* it
// gets, one per line ("arg=...", "env=NAME=value").
std::string echoingPkgConfig(const Installation &inst) {
  const std::string dir = inst.workDir() + "/echo-pkg-config";
  REQUIRE(ut::writeFile(dir + "/pkg-config",
                        "#!/bin/sh\n"
                        "for a in \"$@\"; do echo \"arg=$a\"; done\n"
                        "env | grep '^PKG_CONFIG' | sed 's/^/env=/' | sort\n"
                        "env | grep -c '^OSXCROSS_PKG_CONFIG' | "
                        "sed 's/^/osxcross=/'\n"
                        "exit ${FAKE_PKG_CONFIG_EXIT:-0}\n",
                        0755));
  return dir;
}

} // unnamed namespace

// Without a variable of the wrapper, pkg-config of the host would look in
// /usr for packages of the host, so it is not started (see
// docs/using/pkg-config.md).
TEST("without OSXCROSS_PKG_CONFIG_* it is a no-op that fails") {
  Installation inst;
  const std::string fake = echoingPkgConfig(inst);
  const Run run = inst.run("pkg-config", {"--cflags", "zlib"},
                           {"PATH=" + fake + ":/usr/bin:/bin"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK_CONTAINS(run.proc.err, "is a no-op");
  CHECK_CONTAINS(run.proc.err, "docs/using/pkg-config.md");
  CHECK_EQ(run.proc.out, "");
}

TEST("the arguments reach pkg-config and so does its status") {
  Installation inst;
  const std::string fake = echoingPkgConfig(inst);
  const Run run = inst.run("pkg-config", {"--cflags", "zlib >= 1"},
                           {"PATH=" + fake + ":/usr/bin:/bin",
                            "OSXCROSS_PKG_CONFIG_PATH=/user",
                            "FAKE_PKG_CONFIG_EXIT=4"});
  CHECK_EQ(run.proc.exitCode, 4);
  CHECK_CONTAINS(run.proc.out, "arg=--cflags\narg=zlib >= 1\n");
}

TEST("OSXCROSS_PKG_CONFIG_X becomes PKG_CONFIG_X") {
  Installation inst;
  const std::string fake = echoingPkgConfig(inst);
  const Run run = inst.run("pkg-config", {"x"},
                           {"PATH=" + fake + ":/usr/bin:/bin",
                            "OSXCROSS_PKG_CONFIG_PATH=/user",
                            "OSXCROSS_PKG_CONFIG_DEBUG_SPEW=1"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_CONTAINS(run.proc.out, "env=PKG_CONFIG_PATH=/user\n");
  CHECK_CONTAINS(run.proc.out, "env=PKG_CONFIG_DEBUG_SPEW=1\n");
}

TEST("a native PKG_CONFIG_* is ignored with a warning") {
  Installation inst;
  const std::string fake = echoingPkgConfig(inst);
  const Run run = inst.run("pkg-config", {"x"},
                           {"PATH=" + fake + ":/usr/bin:/bin",
                            "OSXCROSS_PKG_CONFIG_PATH=/user",
                            "PKG_CONFIG_SYSTEM_INCLUDE_PATH=/usr/include"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_CONTAINS(run.proc.err, "ignoring environment variable "
                               "'PKG_CONFIG_SYSTEM_INCLUDE_PATH'");
  CHECK_NOT_CONTAINS(run.proc.out, "SYSTEM_INCLUDE_PATH");
}

// Build tools set PKG_CONFIG to the pkg-config that they run, and tools that
// read standard error together with standard output mistook the warning for an
// error.
TEST("PKG_CONFIG itself gets no warning") {
  Installation inst;
  const std::string fake = echoingPkgConfig(inst);
  const Run run = inst.run("pkg-config", {"x"},
                           {"PATH=" + fake + ":/usr/bin:/bin",
                            "OSXCROSS_PKG_CONFIG_PATH=/user",
                            "PKG_CONFIG=/usr/bin/pkg-config"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.err, "");
}

TEST("PKG_CONFIG_LIBDIR is empty unless the user sets it") {
  Installation inst;
  const std::string fake = echoingPkgConfig(inst);
  const std::string path = "PATH=" + fake + ":/usr/bin:/bin";
  const Run run = inst.run("pkg-config", {"x"},
                           {path, "OSXCROSS_PKG_CONFIG_PATH=/user"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_CONTAINS(run.proc.out, "env=PKG_CONFIG_LIBDIR=\n");

  const Run set = inst.run("pkg-config", {"x"},
                           {path, "OSXCROSS_PKG_CONFIG_PATH=/user",
                            "OSXCROSS_PKG_CONFIG_LIBDIR=/lib/user"});
  CHECK_CONTAINS(set.proc.out, "env=PKG_CONFIG_LIBDIR=/lib/user\n");
}

TEST("with the native variables nothing is mapped or ignored") {
  Installation inst;
  const std::string fake = echoingPkgConfig(inst);
  const Run run = inst.run("pkg-config", {"x"},
                           {"PATH=" + fake + ":/usr/bin:/bin",
                            "OSXCROSS_PKG_CONFIG_USE_NATIVE_VARIABLES=1",
                            "PKG_CONFIG_PATH=/native",
                            "PKG_CONFIG_SYSTEM_INCLUDE_PATH=/usr/include"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.err.find("ignoring"), std::string::npos);
  CHECK_CONTAINS(run.proc.out, "env=PKG_CONFIG_PATH=/native\n");
  CHECK_CONTAINS(run.proc.out,
                 "env=PKG_CONFIG_SYSTEM_INCLUDE_PATH=/usr/include\n");
}

// The MacPorts .pc files have absolute paths, which a sysroot would break.
TEST("a sysroot of the user turns MacPorts off") {
  Installation inst;
  const std::string fake = echoingPkgConfig(inst);
  macPortsPkgConfigDir(inst);
  const Run run = inst.run("x86_64-apple-darwin27.3-pkg-config", {"x"},
                           {"PATH=" + fake + ":/usr/bin:/bin",
                            "OSXCROSS_PKG_CONFIG_SYSROOT_DIR=/my/root"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_CONTAINS(run.proc.out, "env=PKG_CONFIG_SYSROOT_DIR=/my/root\n");
  CHECK_NOT_CONTAINS(run.proc.out, "PKG_CONFIG_PATH");
}

TEST("OSXCROSS_PKG_CONFIG_NO_MP_INC leaves out MacPorts and is "
     "not passed on") {
  Installation inst;
  const std::string fake = echoingPkgConfig(inst);
  macPortsPkgConfigDir(inst);
  const Run run = inst.run("pkg-config", {"x"},
                           {"PATH=" + fake + ":/usr/bin:/bin",
                            "OSXCROSS_PKG_CONFIG_PATH=/user",
                            "OSXCROSS_PKG_CONFIG_NO_MP_INC=1"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_CONTAINS(run.proc.out, "env=PKG_CONFIG_PATH=/user\n");
  CHECK_NOT_CONTAINS(run.proc.out, "SYSROOT");
  CHECK_NOT_CONTAINS(run.proc.out, "NO_MP_INC");
  CHECK_CONTAINS(run.proc.out, "osxcross=1\n");
}

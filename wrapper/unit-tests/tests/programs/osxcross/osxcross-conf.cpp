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

// osxcross-conf: the variables of the installation for scripts.

#include <map>
#include <string>

#include "framework/harness.h"
#include "framework/test.h"

using namespace harness;

//
// osxcross-conf
//

TEST("the variables of the installation") {
  Installation inst;
  const Run run = inst.run("osxcross-conf", StringVector());
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.diagnostics, "");

  std::map<std::string, std::string> values;

  for (const std::string &line : ut::splitLines(run.proc.out)) {
    const std::string prefix = "export OSXCROSS_";
    REQUIRE(line.compare(0, prefix.size(), prefix) == 0);
    const size_t equals = line.find('=');
    REQUIRE(equals != std::string::npos);
    std::string value = line.substr(equals + 1);
    REQUIRE(value.size() >= 2);
    CHECK_EQ(value[0], '"');
    CHECK_EQ(value[value.size() - 1], '"');
    values[line.substr(prefix.size(), equals - prefix.size())] =
        value.substr(1, value.size() - 2);
  }

  CHECK_EQ(values["VERSION"], "test");
  CHECK_EQ(values["BUILD_FLAVOR"], "llvm");
  CHECK_EQ(values["DEFAULT_DEPLOYMENT_TARGET"], "12.0");
  // The old name of DEFAULT_DEPLOYMENT_TARGET.
  CHECK_EQ(values["OSX_VERSION_MIN"], "12.0");
  CHECK_EQ(values["TARGET"], "darwin27.3");
  CHECK_EQ(values["SDK"], inst.sdkPath());
  CHECK_EQ(values["SDK_DIR"], inst.sdkPath() + "/..");
  CHECK_EQ(values["SDK_VERSION"], "27.3");
  CHECK_EQ(values["TARGET_DIR"], inst.binDir() + "/..");
  CHECK_EQ(values["CCTOOLS_PATH"], inst.binDir());
  CHECK_EQ(values["DIR_SDK_TOOLS"], inst.sdkPath() + "/../tools");
  CHECK_EQ(values["BUILD_DIR"], "/nonexistent");
  CHECK_EQ(values["BASE_DIR"], "/nonexistent/..");
  CHECK_EQ(values["TARBALL_DIR"], "/nonexistent/../tarballs");
  CHECK_EQ(values["PATCH_DIR"], "/nonexistent/../patches");
  CHECK_EQ(values["LIBLTO_PATH"], "");
  // The llvm flavor has no linker version.
  CHECK_EQ(values["LINKER_VERSION"], "");
  CHECK_EQ(values["SUPPORTED_ARCHS"], "arm64 arm64e x86_64");
  CHECK_EQ(values["GCC_TARGET_ARCHS"], "aarch64 x86_64");
  CHECK_EQ(values["DEFAULT_ARCH"], "arm64");
  CHECK_EQ(values.size(), 20);
}

TEST("both names of the deployment target") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  const Run run = inst.run("osxcross-conf", StringVector());
  CHECK_CONTAINS(run.proc.out,
                 "export OSXCROSS_DEFAULT_DEPLOYMENT_TARGET=\"10.6\"\n");
  CHECK_CONTAINS(run.proc.out, "export OSXCROSS_OSX_VERSION_MIN=\"10.6\"\n");
  CHECK_CONTAINS(run.proc.out, "export OSXCROSS_BUILD_FLAVOR=\"stable\"\n");
}

TEST("the values of build.sh for SDK 10.13 and SDK 27.3") {
  // i386 and x86_64h, the GCC with i386 and no arm64, a default
  // architecture that is not the one of GCC, and the old SDK.
  Installation old(Flavor::STABLE_SDK_10_13);
  const Run run = old.run("osxcross-conf", StringVector());
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_CONTAINS(run.proc.out, "export OSXCROSS_TARGET=\"darwin17\"\n");
  CHECK_CONTAINS(run.proc.out, "export OSXCROSS_SDK_VERSION=\"10.13\"\n");
  CHECK_CONTAINS(run.proc.out, "export OSXCROSS_LINKER_VERSION=\"711\"\n");
  CHECK_CONTAINS(run.proc.out,
                 "export OSXCROSS_SUPPORTED_ARCHS=\"i386 x86_64 x86_64h\"\n");
  CHECK_CONTAINS(run.proc.out,
                 "export OSXCROSS_GCC_TARGET_ARCHS=\"x86_64 i386\"\n");
  CHECK_CONTAINS(run.proc.out, "export OSXCROSS_DEFAULT_ARCH=\"i386\"\n");

  // The flavors with the new SDK differ in the linker version and in
  // x86_64h, which ld64.lld cannot link.
  Installation stable(Flavor::STABLE_SDK_27_3);
  const Run s = stable.run("osxcross-conf", StringVector());
  CHECK_CONTAINS(s.proc.out, "export OSXCROSS_LINKER_VERSION=\"711\"\n");
  CHECK_CONTAINS(
      s.proc.out,
      "export OSXCROSS_SUPPORTED_ARCHS=\"arm64 arm64e x86_64 x86_64h\"\n");
  Installation latest(Flavor::LATEST_SDK_27_3);
  const Run l = latest.run("osxcross-conf", StringVector());
  CHECK_CONTAINS(l.proc.out, "export OSXCROSS_LINKER_VERSION=\"957.1\"\n");
  CHECK_CONTAINS(
      l.proc.out,
      "export OSXCROSS_SUPPORTED_ARCHS=\"arm64 arm64e x86_64 x86_64h\"\n");
}

TEST("it reports the SDK that the compiler would use") {
  Installation inst;
  const std::string sdk = Installation::dataSDK("MacOSX14.5.sdk");
  const Run run = inst.run("osxcross-conf", StringVector(),
                           {"OSXCROSS_SDKROOT=" + sdk});
  CHECK_CONTAINS(run.proc.out, "export OSXCROSS_SDK=\"" + sdk + "\"\n");
  CHECK_CONTAINS(run.proc.out, "export OSXCROSS_SDK_VERSION=\"14.5\"\n");

  const Run root =
      inst.run("osxcross-conf", StringVector(), {"SDKROOT=" + sdk});
  CHECK_CONTAINS(root.proc.out, "export OSXCROSS_SDK=\"" + sdk + "\"\n");
}

TEST("a missing SDK is an error") {
  Installation inst;
  inst.removeSDK("MacOSX27.3.sdk");
  const Run run = inst.run("osxcross-conf", StringVector());
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK_EQ(run.proc.out, "");
  CHECK_CONTAINS(run.diagnostics, "cannot find macOS SDK (expected in: " +
                                      inst.sdkPath() + ")");
}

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


// Which Clang the wrapper starts, where it finds the headers of Clang,
// and what depends on the version of Clang.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/compiler/compiler.h"
#include "tools/toolchain.h"

using namespace driver;
using tools::toolchain::OSVersion;

//
// Which Clang
//

TEST("the Clang in the PATH is used") {
  Installation inst;
  inst.useClang("16.0.6");
  const Run run = inst.run(Clang, {"-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.compiler, Installation::fakeClangBin("16.0.6") + "/clang");
}

TEST("-foc-compiler-path selects the directory of the compiler") {
  Installation inst;
  const std::string dir = Installation::fakeClangBin("16.0.6");
  const Run run = inst.run(Clang, {"-foc-compiler-path=" + dir, "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.compiler, dir + "/clang");
  CHECK(!run.hasPrefix("-foc-compiler-path"));
  // The headers of that Clang are used.
  checkLastInclude(run, dir + "/../lib/clang/16/include");

  const Run plus = inst.run(ClangXX, {"-foc-compiler-path=" + dir, "-c",
                                      "a.cpp"});
  CHECK_EQ(plus.compiler, dir + "/clang++");
}

TEST("-foc-compiler-path needs a value") {
  Installation inst;
  checkFailed(inst.run(Clang, {"-foc-compiler-path", "-c", "a.c"}),
              "expected '-foc-compiler-path=<val>' instead of "
              "'-foc-compiler-path'");
  checkFailed(inst.run(Clang, {"-foc-compiler-path=", "-c", "a.c"}),
              "missing argument for '-foc-compiler-path'");
}

TEST("the headers of Clang are found for five versions") {
  // The directory of the headers is named after the major version from
  // Clang 16 on, and after the whole version before.
  const struct {
    const char *version;
    const char *resource;
  } clangs[] = {
    {"23.1.5", "23"}, {"16.0.6", "16"}, {"14.0.6", "14.0.6"},
    {"13.0.1", "13.0.1"}, {"10.0.1", "10.0.1"}
  };

  for (const auto &clang : clangs) {
    ut::Context context(std::string("Clang ") + clang.version);
    Installation inst;
    inst.useClang(clang.version);
    const Run run = inst.run(Clang, {"-c", "a.c"});
    checkSucceeded(run);
    const std::string expected = Installation::fakeClangBin(clang.version) +
                                 "/../lib/clang/" + clang.resource +
                                 "/include";
    checkLastInclude(run, expected);

    // Clang 10 does not know the default deployment target, 12.0.
    if (std::string(clang.version) != "10.0.1")
      CHECK_EQ(run.diagnostics, "");
  }
}

TEST("the resource directory of Clang is the last resort") {
  Installation inst;
  const Run run = inst.run(Clang, {"-c", "a.c"},
                           {"OSXCROSS_FIND_INTRINSICS_VIA_PRINT_RESOURCE_DIR=1",
                            "OCDEBUG=1"});
  checkSucceeded(run);
  // The script of the fake Clang prints the directory without "bin/..".
  checkLastInclude(run, ut::dataDir() +
                           "/fake-clang/clang-23.1.5/lib/clang/23/include");
  CHECK_CONTAINS(run.proc.err, "-print-resource-dir");
}

TEST("the highest version in lib/clang that has the headers wins") {
  Installation inst;
  inst.useClangDir(ut::dataDir() + "/fake-clang/clang-several-versions/bin");
  const Run run = inst.run(Clang, {"-c", "a.c"});
  checkSucceeded(run);
  // 22 has no xmmintrin.h, and "notes" is not a version.
  checkLastInclude(run, ut::dataDir() +
                            "/fake-clang/clang-several-versions/bin/../lib/"
                            "clang/20/include");
  CHECK_EQ(run.diagnostics, "");
}

namespace {

// A Clang that is only a script in <root>/a/b/bin, with the headers in the
// directory <layout> of that bin directory: <bin>/<layout>/17/include.
Run runWithLayout(const Installation &inst, const std::string &layout,
                  std::string &expected) {
  const std::string bin = ut::tmpDir() + "/a/b/bin";

  // Remove the layouts of earlier calls, also those above the bin directory.
  for (const char *dir : {"/a", "/lib", "/clang"})
    ut::removeAll(ut::tmpDir() + dir);

  REQUIRE(ut::writeFile(bin + "/clang", "#!/bin/sh\nexit 1\n", 0755));
  REQUIRE(ut::writeFile(bin + "/" + layout + "/17/include/xmmintrin.h", ""));
  const Run run = inst.run(Clang, {"-c", "a.c"},
                           {"PATH=" + bin + ":/usr/bin:/bin"});
  checkSucceeded(run);
  expected = run.compiler.substr(0, run.compiler.rfind('/')) + "/" + layout +
             "/17/include";
  return run;
}

} // unnamed namespace

TEST("the headers of Clang are found in the other layouts of installations") {
  const char *const layouts[] = {
    "../lib/clang",
#if defined(__linux__) && defined(__x86_64__)
    // The directories of openSUSE, Fedora and Gentoo.
    "../lib64/clang",
    "../../../lib/clang/",
    "../../../clang/",
#endif
    "../include/clang",
    "usr/include/clang",
  };

  for (const char *layout : layouts) {
    ut::Context context(layout);
    Installation inst;
    std::string expected;
    const Run run = runWithLayout(inst, layout, expected);
    checkLastInclude(run, expected);
    CHECK_EQ(run.diagnostics, "");
  }
}

TEST("a Clang without its headers gets a warning") {
  Installation inst;
  const std::string bin = ut::tmpDir() + "/bare/bin";
  REQUIRE(ut::writeFile(bin + "/clang", "#!/bin/sh\nexit 1\n", 0755));
  const Run run = inst.run(Clang, {"-c", "a.c"},
                           {"PATH=" + bin + ":/usr/bin:/bin"});
  checkSucceeded(run);
  CHECK_CONTAINS(run.diagnostics,
                 "cannot find clang intrinsic headers or determine the clang "
                 "version");
  // Without headers, no directory of them is passed.
  for (const std::string &dir : run.allArgsAfter("-isystem"))
    CHECK_NOT_CONTAINS(dir, "/lib/clang/");
}

// The option was always added to the bin directory of Clang, so a value that
// begins with a slash is tried there first.
TEST("-foc-intrinsic-path is also relative to the directory of Clang") {
  Installation inst;
  const std::string bin = ut::tmpDir() + "/a/b/bin";
  REQUIRE(ut::writeFile(bin + "/clang", "#!/bin/sh\nexit 1\n", 0755));
  REQUIRE(ut::writeFile(ut::tmpDir() + "/a/b/legacy/5/include/xmmintrin.h",
                        ""));
  REQUIRE(ut::writeFile(ut::tmpDir() + "/a/b/relative/6/include/xmmintrin.h",
                        ""));
  const StringVector env = {"PATH=" + bin + ":/usr/bin:/bin"};

  const Run legacy =
      inst.run(Clang, {"-foc-intrinsic-path=/../legacy", "-c", "a.c"}, env);
  checkSucceeded(legacy);
  const std::string compilerDir =
      legacy.compiler.substr(0, legacy.compiler.rfind('/'));
  checkLastInclude(legacy, compilerDir + "/../legacy/5/include");

  const Run relative =
      inst.run(Clang, {"-foc-intrinsic-path=../relative", "-c", "a.c"}, env);
  checkSucceeded(relative);
  checkLastInclude(relative, compilerDir + "/../relative/6/include");
}

TEST("-foc-intrinsic-path names a directory with the headers") {
  Installation inst;
  const std::string dir = ut::tmpDir() + "/headers";
  REQUIRE(ut::writeFile(dir + "/9/include/xmmintrin.h", ""));
  const Run run = inst.run(Clang, {"-foc-intrinsic-path=" + dir, "-c", "a.c"});
  checkSucceeded(run);
  checkLastInclude(run, dir + "/9/include");
  CHECK(!run.hasPrefix("-foc-intrinsic-path"));
}

TEST("the version of Clang changes the arguments") {
  // The deployment target 11 is unknown to Clang 10.
  Installation inst;
  inst.useClang("10.0.1");
  const Run run = inst.run(Clang, {"-c", "a.c"});
  checkSucceeded(run);
  CHECK_CONTAINS(run.diagnostics, "your clang installation is outdated and "
                                  "can't parse '-mmacosx-version-min=12.0'");
  CHECK_EQ(run.valueOfPrefix("-mmacosx-version-min="), "10.16");

  const Run old = inst.run(Clang, {"-mmacosx-version-min=10.15", "-c", "a.c"});
  CHECK_EQ(old.valueOfPrefix("-mmacosx-version-min="), "10.15.0");
  CHECK_EQ(old.diagnostics, "");
}

// Clang 11 is the first that parses -mmacosx-version-min=11.x.
TEST("Clang 11 and later take the deployment target 11 and later as it is") {
  Installation inst;

  for (const char *clang : {"12.0.1", "13.0.1", "23.1.5"}) {
    ut::Context context(std::string("Clang ") + clang);
    inst.useClang(clang);
    const Run run = inst.run(Clang, {"-c", "a.c"});
    checkSucceeded(run);
    CHECK_EQ(run.valueOfPrefix("-mmacosx-version-min="), "12.0.0");
    CHECK_EQ(run.diagnostics, "");
  }
}

// -Wno-liblto hides a warning that Clang 3.8 added.
TEST("-Wno-liblto is for Clang 3.8 and later") {
  Installation inst;
  inst.useClang("3.4.0");
  const Run old = inst.run(Clang, {"-c", "a.c"});
  checkSucceeded(old);
  CHECK(!old.has("-Wno-liblto"));

  inst.useClang("10.0.1");
  CHECK(inst.run(Clang, {"-c", "a.c"}).has("-Wno-liblto"));
}

TEST("-nostdinc and -resource-dir keep Clang's headers out") {
  Installation inst;
  const char *const options[] = {"-nostdinc", "--no-standard-includes",
                                 "-nobuiltininc"};

  for (const char *option : options) {
    const Run run = inst.run(Clang, {option, "-c", "a.c"});
    checkSucceeded(run);
    CHECK(run.has(option));

    for (const std::string &dir : run.allArgsAfter("-isystem"))
      CHECK_NOT_CONTAINS(dir, "/lib/clang/");
  }

  const Run resource = inst.run(Clang, {"-resource-dir", "/x/y", "-c", "a.c"});
  for (const std::string &dir : resource.allArgsAfter("-isystem"))
    CHECK_NOT_CONTAINS(dir, "/lib/clang/");
  CHECK_EQ(resource.argAfter("-resource-dir"), "/x/y");
}

TEST("the resource probe accepts nonstandard directory layouts") {
  Installation inst;
  inst.useClangDir(ut::dataDir() + "/tool-probes/bin");
  const std::string root = ut::dataDir() + "/tool-probes/resource-root";
  const Run run = inst.run(
      Clang, {"-c", "a.c"},
      {"OSXCROSS_FIND_INTRINSICS_VIA_PRINT_RESOURCE_DIR=1",
       "OSXCROSS_TEST_PROBE_RESOURCE_DIR=" + root,
       "OSXCROSS_TEST_PROBE_VERSION=Apple LLVM version 16.0.0"});
  checkSucceeded(run);
  CHECK_EQ(run.diagnostics, "");
  checkLastInclude(run, root + "/include");
  CHECK_EQ(deploymentTarget(run), OSVersion(12, 0));
}

TEST("the resource probe reports invalid directories and versions") {
  Installation inst;
  inst.useClangDir(ut::dataDir() + "/tool-probes/bin");

  for (const std::string &dir : {std::string(), inst.root() + "/no-headers"}) {
    const Run run = inst.run(
        Clang, {"-c", "a.c"},
        {"OSXCROSS_FIND_INTRINSICS_VIA_PRINT_RESOURCE_DIR=1",
         "OSXCROSS_TEST_PROBE_RESOURCE_DIR=" + dir});
    checkSucceeded(run);
    CHECK_CONTAINS(run.diagnostics,
                   dir.empty() ? "returned an empty resource directory"
                               : "contains no intrinsic headers");
  }

  const Run run = inst.run(
      Clang, {"-c", "a.c"},
      {"OSXCROSS_FIND_INTRINSICS_VIA_PRINT_RESOURCE_DIR=1",
       "OSXCROSS_TEST_PROBE_RESOURCE_DIR=" +
           ut::dataDir() + "/tool-probes/resource-root",
       "OSXCROSS_TEST_PROBE_VERSION=unknown version"});
  checkSucceeded(run);
  CHECK_CONTAINS(run.diagnostics, "unrecognized output");
}

TEST("one Clang version in lib/clang needs no -print-resource-dir") {
  Installation inst;
  const Run run = inst.run(Clang, {"-c", "a.c"});
  checkSucceeded(run);
  CHECK_NOT_CONTAINS(run.proc.err, "-print-resource-dir");
}

//
// The macro of the SDK 14
//

TEST("the SDK 14 gets a macro with the deployment target for old "
     "Clang") {
  Installation inst;
  inst.linkSDK("MacOSX14.5.sdk");
  inst.useClang("16.0.6");
  const Run run = inst.run(Clang, {"-isysroot",
                                   Installation::dataSDK("MacOSX14.5.sdk"),
                                   "-mmacosx-version-min=12.0", "-c", "a.c"});
  checkSucceeded(run);
  CHECK(run.has("-D__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__=120000"));
}

TEST("Clang 17 and later need no macro for the SDK 14") {
  Installation inst;
  inst.useClang("23.1.5");
  const Run run = inst.run(Clang, {"-isysroot",
                                   Installation::dataSDK("MacOSX14.5.sdk"),
                                   "-mmacosx-version-min=12.0", "-c", "a.c"});
  checkSucceeded(run);
  CHECK(!run.hasPrefix("-D__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__"));
}

TEST("an SDK before 14 needs no macro") {
  Installation inst;
  inst.useClang("16.0.6");
  const Run run = inst.run(Clang, {"-isysroot",
                                   Installation::dataSDK("MacOSX11.0.sdk"),
                                   "-mmacosx-version-min=11.0", "-c", "a.c"});
  checkSucceeded(run);
  CHECK(!run.hasPrefix("-D__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__"));
}

// Clang writes __ENVIRONMENT_OS_VERSION_MIN_REQUIRED__ in four digits for
// the versions before 10.10: 1090 for 10.9, and in six from 10.10 on.
TEST("the macro for the SDK 14 is four digits below 10.10") {
  Installation inst;
  inst.useClang("16.0.6");
  const std::string sdk = Installation::dataSDK("MacOSX14.5.sdk");
  const Run run = inst.run(Clang, {"-isysroot", sdk,
                                   "-mmacosx-version-min=10.9", "-c", "a.c"});
  checkSucceeded(run);
  CHECK(run.has("-D__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__=1090"));
  CHECK(!run.has("-D__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__=100900"));

  // The patch level is the last digit.
  const Run patch = inst.run(Clang, {"-isysroot", sdk,
                                     "-mmacosx-version-min=10.9.2", "-c",
                                     "a.c"});
  checkSucceeded(patch);
  CHECK(patch.has("-D__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__=1092"));
}

// Clang 17 knows the macro itself.
TEST("the macro for the SDK 14 is for Clang before 17") {
  const std::string sdk = Installation::dataSDK("MacOSX14.5.sdk");
  Installation inst;

  for (const char *clang : {"16.0.6", "17.0.6", "23.1.5"}) {
    ut::Context context(std::string("Clang ") + clang);
    inst.useClang(clang);
    const Run run = inst.run(Clang, {"-isysroot", sdk,
                                     "-mmacosx-version-min=13.0", "-c",
                                     "a.c"});
    checkSucceeded(run);
    CHECK_EQ(run.has("-D__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__=130000"),
             std::string(clang) == "16.0.6");
  }
}

TEST("the macro for the SDK 14 is six digits from 10.10 on") {
  Installation inst;
  inst.useClang("16.0.6");
  const std::string sdk = Installation::dataSDK("MacOSX14.5.sdk");
  const Run run = inst.run(Clang, {"-isysroot", sdk,
                                   "-mmacosx-version-min=10.13.6", "-c",
                                   "a.c"});
  CHECK(run.has("-D__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__=101306"));
}

//
// The version of Apple's Clang
//

TEST("the apple clang version can be faked") {
  Installation inst;
  const Run run = inst.run(Clang, {"-c", "a.c"},
                           {"OSXCROSS_PRETEND_TO_BE_APPLE_CLANG=1"});
  checkSucceeded(run);
  CHECK(run.has("-D__apple_build_version__=1"));
  CHECK(!inst.run(Clang, {"-c", "a.c"}).has("-D__apple_build_version__=1"));
}

//
// MacPorts
//

TEST("MacPorts directories are searched on request") {
  Installation inst;
  const std::string macports = inst.root() + "/macports/pkgs/opt/local";
  REQUIRE(ut::makeDirs(macports + "/include"));
  REQUIRE(ut::makeDirs(macports + "/lib"));
  REQUIRE(ut::makeDirs(macports + "/Library/Frameworks"));

  const Run off = inst.run(Clang, {"-c", "a.c"});
  CHECK(!off.has("-iframework"));

  const Run run = inst.run(Clang, {"-c", "a.c"}, {"OSXCROSS_MP_INC=1"});
  checkSucceeded(run);
  // The directories come after the arguments of the user.
  CHECK(run.orderOf("a.c", "-iframework"));
  CHECK_EQ(run.argAfter("-iframework"),
           inst.binDir() + "/../macports/pkgs/opt/local/Library/Frameworks");
  CHECK_EQ(run.argAfter("-L"),
           inst.binDir() + "/../macports/pkgs/opt/local/lib");
}

TEST("absent MacPorts subdirectories add no compiler arguments") {
  Installation inst;

  const Run absent = inst.run(Clang, {"-c", "a.c"}, {"OSXCROSS_MP_INC=1"});
  checkSucceeded(absent);
  CHECK(!absent.has("-L"));
  CHECK(!absent.has("-iframework"));

  const std::string include = inst.root() + "/macports/pkgs/opt/local/include";
  REQUIRE(ut::makeDirs(include));
  const Run headers = inst.run(Clang, {"-c", "a.c"}, {"OSXCROSS_MP_INC=1"});
  checkSucceeded(headers);
  checkLastInclude(headers, inst.binDir() +
                               "/../macports/pkgs/opt/local/include");
  CHECK(!headers.has("-L"));
  CHECK(!headers.has("-iframework"));
}

TEST("MacPorts directories need -Qunused-arguments for Clang 13") {
  Installation inst;
  inst.useClang("13.0.1");
  const std::string macports = inst.root() + "/macports/pkgs/opt/local";
  REQUIRE(ut::makeDirs(macports + "/include"));
  REQUIRE(ut::makeDirs(macports + "/lib"));
  const Run run = inst.run(Clang, {"-c", "a.c"}, {"OSXCROSS_MP_INC=1"});
  checkSucceeded(run);
  CHECK(run.has("-Qunused-arguments"));
  CHECK(!run.has("--start-no-unused-arguments"));
}

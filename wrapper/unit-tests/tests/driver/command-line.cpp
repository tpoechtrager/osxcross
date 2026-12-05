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


// The command line that the compiler wrapper passes to Clang: the
// arguments of the user, the options of the wrapper and their order.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/driver/compiler.h"
#include "tools/toolchain.h"

using namespace harness;
using tools::toolchain::OSVersion;

TEST("the command line of Clang for C") {
  Installation inst;
  const Run run = inst.run(Clang, {"-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.diagnostics, "");
  CHECK_EQ(run.compiler, Installation::fakeClangBin("23.1.5") + "/clang");
  CHECK_EQ(run.argv0, "clang");
  CHECK_EQ(run.argAfter("-target"), "x86_64-apple-darwin27.3");
  CHECK_EQ(run.argAfter("-isysroot"), inst.sdkPath());
  CHECK_EQ(run.argAfter("-arch"), "x86_64");
  CHECK_EQ(deploymentTarget(run), OSVersion(12, 0));
  CHECK(run.has("-Wno-liblto"));

  // The wrapper's arguments come first, then those of the user.
  REQUIRE(run.args.size() >= 2);
  CHECK_EQ(run.args[run.args.size() - 2], "-c");
  CHECK_EQ(run.args[run.args.size() - 1], "a.c");
  CHECK(run.orderOf("-target", "-isysroot"));
  CHECK(run.orderOf("-isysroot", "-arch"));
  CHECK(run.orderOf("-arch", "-c"));
}

TEST("the arguments of the user are passed on in order") {
  Installation inst;
  const Run run = inst.run(Clang, {"-O2", "-DA=1", "-Wall", "-c", "a.c", "-o",
                                   "a.o", "-fPIC", "-g"});
  checkSucceeded(run);
  const StringVector tail(run.args.end() - 9, run.args.end());
  const StringVector expected = {"-O2", "-DA=1", "-Wall", "-c", "a.c", "-o",
                                 "a.o", "-fPIC", "-g"};
  CHECK_EQ(tail, expected);
}

TEST("a target that differs from the build gets a warning") {
  Installation inst;
  inst.makeSDK("MacOSX15.4.sdk");
  const Run run = inst.run("x86_64-apple-darwin24.4-clang",
                           {"-mmacosx-version-min=15.4", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_CONTAINS(run.diagnostics,
                 "this wrapper was built for target 'darwin27.3'");
  CHECK_EQ(run.argAfter("-target"), "x86_64-apple-darwin24.4");
}

TEST("the language of the user is passed on") {
  Installation inst;
  const Run run = inst.run(Clang, {"-x", "c", "a.txt", "-c"});
  checkSucceeded(run);
  CHECK_EQ(run.argAfter("-x"), "c");
  const Run joined = inst.run(Clang, {"-xc++", "a.txt", "-c"});
  CHECK(joined.has("-xc++"));
  const Run longer = inst.run(Clang, {"--language", "c", "a.txt", "-c"});
  CHECK_EQ(longer.argAfter("--language"), "c");
}

TEST("the value of an option is not an option of the wrapper") {
  // "-c" is the output file here, so something is linked.
  Installation inst;
  const Run run = inst.run(Clang, {"a.o", "-o", "-c"});
  checkSucceeded(run);
  CHECK(run.has("-fuse-ld=lld"));
  CHECK_EQ(run.argAfter("-o"), "-c");

  const Run include = inst.run(Clang, {"a.o", "-include", "-arch", "-o", "x"});
  CHECK_EQ(include.count("-arch"), 2);
  CHECK_EQ(include.allArgsAfter("-arch"), (StringVector{"x86_64", "-o"}));
}

TEST("an option with a value of Clang only takes it for Clang") {
  // --CLASSPATH is in the table of Clang, --dump in that of GCC. Their values
  // are not parsed: "-arch arm64" is not read as the architecture there.
  Installation inst;
  inst.installFakeGCC();

  const Run clang = inst.run(Clang, {"--CLASSPATH", "-arch", "-c", "a.c"});
  checkSucceeded(clang);
  CHECK_EQ(clang.allArgsAfter("-arch"), (StringVector{"x86_64", "-c"}));

  const Run clangOther = inst.run(Clang, {"--dump", "-arch", "arm64", "-c",
                                          "a.c"});
  checkSucceeded(clangOther);
  CHECK_EQ(clangOther.allArgsAfter("-arch"), (StringVector{"arm64"}));

  const Run gcc = inst.run(Gcc, {"--CLASSPATH", "-arch", "arm64", "-c", "a.c"});
  checkSucceeded(gcc);
  CHECK(!gcc.has("-m64"));

  const Run gccOther = inst.run(Gcc, {"--dump", "-arch", "arm64", "-c", "a.c"});
  checkSucceeded(gccOther);
  CHECK(gccOther.has("-m64"));
  CHECK_EQ(gccOther.argAfter("--dump"), "-arch");
}

TEST("-rpath takes its value for Clang and GCC") {
  Installation inst;
  inst.installFakeGCC();

  const Run clang = inst.run(Clang, {"-rpath", "-arch", "-c", "a.c"});
  checkSucceeded(clang);
  CHECK_EQ(clang.argAfter("-rpath"), "-arch");
  CHECK_EQ(clang.allArgsAfter("-arch"), (StringVector{"x86_64", "-c"}));

  const Run gcc = inst.run(Gcc, {"-rpath", "-arch", "arm64", "-c", "a.c"});
  checkSucceeded(gcc);
  CHECK_EQ(gcc.argAfter("-rpath"), "-arch");
  CHECK(gcc.has("-m64"));
}

TEST("-- prevents filenames from being parsed as wrapper options") {
  Installation inst;
  const Run run = inst.run(Clang, {"a.o", "--", "-arch", "arm64", "-c"});
  checkSucceeded(run);
  CHECK(run.has("-fuse-ld=lld"));
  REQUIRE(run.args.size() >= 5);
  CHECK_EQ(StringVector(run.args.end() - 5, run.args.end()),
           StringVector({"a.o", "--", "-arch", "arm64", "-c"}));
  CHECK_EQ(run.argAfter("-arch"), "x86_64");
}

TEST("-foc-run-prog dispatches a tool and keeps its operands") {
  Installation inst;
  const Run run = inst.run(Clang, {"-foc-run-prog=xcodebuild", "-version"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "Xcode 26.6\nBuild version 17F113\n");
  CHECK(!run.hasCommand);

  // An operand changes what the program prints.
  const Run sdk = inst.run(Clang,
                           {"-foc-run-prog=xcodebuild", "-version", "-sdk",
                            Installation::dataSDK("MacOSX14.5.sdk"),
                            "SDKVersion"});
  CHECK_EQ(sdk.proc.exitCode, 0);
  CHECK_EQ(sdk.proc.out, "14.5\n");
  const Run unknown = inst.run(Clang, {"-foc-run-prog=does-not-exist"});
  CHECK_EQ(unknown.proc.exitCode, 1);
  CHECK(!unknown.hasCommand);
}

// The whole command line of eight common calls. The lists follow the design
// of Target::buildCompilerCommand(): the options of the wrapper come first,
// in the order of the target, the SDK, the C++ library and its headers, the
// headers of Clang, the deployment target, the architecture and the options
// that only Clang knows, and the arguments of the user follow. Options that
// the compiler may not use are in a pair of markers.
TEST("the whole command line of eight common calls") {
  const std::string start = "--start-no-unused-arguments";
  const std::string end = "--end-no-unused-arguments";
  const std::string clangHeaders =
      Installation::fakeClangBin("23.1.5") + "/../lib/clang/23/include";

  {
    ut::Context context("clang compiles C");
    Installation inst;
    const Run run = inst.run(Clang, {"-c", "a.c"});
    checkSucceeded(run);
    CHECK_EQ(run.argv0, "clang");
    CHECK_EQ(run.args,
             StringVector({"-target", "x86_64-apple-darwin27.3", "-isysroot",
                           inst.sdkPath(), start, "-stdlib=libc++",
                           "-nostdinc++", end, "-isystem",
                           inst.sdkPath() + "/usr/include/c++/v1", "-isystem",
                           clangHeaders, "-mmacosx-version-min=12.0.0",
                           "-arch", "x86_64", "-Wno-liblto", "-c", "a.c"}));
  }

  {
    ut::Context context("clang++ compiles C++ with libc++");
    Installation inst;
    const Run run = inst.run(ClangXX, {"-c", "a.cpp"});
    checkSucceeded(run);
    CHECK_EQ(run.argv0, "clang++");
    CHECK_EQ(run.args,
             StringVector({"-target", "x86_64-apple-darwin27.3", "-isysroot",
                           inst.sdkPath(), "-stdlib=libc++", start,
                           "-nostdinc++", end, "-isystem",
                           inst.sdkPath() + "/usr/include/c++/v1", "-isystem",
                           clangHeaders, "-mmacosx-version-min=12.0.0",
                           "-arch", "x86_64", "-Wno-liblto", "-c", "a.cpp"}));
  }

  {
    ut::Context context("clang++ with the libstdc++ of SDK 10.13");
    Installation inst(Flavor::STABLE_SDK_10_13);
    const Run run = inst.run(inst.toolName("x86_64", "clang++"),
                             {"-c", "a.cpp"});
    checkSucceeded(run);
    const std::string base = inst.sdkPath() + "/usr/include/c++/4.2.1";
    CHECK_EQ(run.args,
             StringVector({"-target", "x86_64-apple-darwin17",
                           "-mlinker-version=711", "-isysroot",
                           inst.sdkPath(), "-stdlib=libstdc++", "-isystem",
                           base, "-isystem", base + "/backward", "-isystem",
                           clangHeaders, "-mmacosx-version-min=10.6.0",
                           "-arch", "x86_64", "-Wno-liblto", "-c", "a.cpp"}));
  }

  {
    ut::Context context("clang++-gstdc++ links");
    Installation inst;
    inst.installGCCLibstdcxx("16.1.0");
    const Run run = inst.run("o64-clang++-gstdc++", {"a.o", "-o", "a.out"});
    checkSucceeded(run);
    const std::string lib = inst.binDir() + "/../x86_64-apple-darwin27.3/lib";
    const std::string gcc =
        inst.binDir() + "/../lib/gcc/x86_64-apple-darwin27.3/16.1.0";
    const std::string headers =
        inst.binDir() + "/../x86_64-apple-darwin27.3/include/c++/16.1.0";
    CHECK_EQ(run.args,
             StringVector({"-target", "x86_64-apple-darwin27.3", "-isysroot",
                           inst.sdkPath(), start, "-stdlib=libstdc++", end,
                           start, "-nostdinc++", end, "-femulated-tls", start,
                           "-nodefaultlibs", lib + "/libstdc++.a",
                           lib + "/libsupc++.a", gcc + "/libgcc.a",
                           gcc + "/libgcc_eh.a", "-lc", end, "-isystem",
                           headers, "-isystem",
                           headers + "/x86_64-apple-darwin27.3", "-isystem",
                           headers + "/backward", "-isystem", clangHeaders,
                           "-mmacosx-version-min=12.0.0", "-arch", "x86_64",
                           start, "-fuse-ld=lld", end, "-Wno-liblto", "a.o",
                           "-o", "a.out"}));
  }

  {
    ut::Context context("g++ compiles C++");
    Installation inst;
    inst.installFakeGCC("16.2.0");
    const Run run = inst.run(GccXX, {"-c", "a.cpp"});
    checkSucceeded(run);
    CHECK_EQ(run.compiler, inst.binDir() + "/x86_64-apple-darwin27.3-base-g++");
    CHECK_EQ(run.argv0, "x86_64-apple-darwin27.3-g++");
    CHECK_EQ(run.args,
             StringVector({"-isysroot", inst.sdkPath(), "-static-libgcc",
                           "-static-libstdc++", "-mmacosx-version-min=12.0.0",
                           "-m64", "-c", "a.cpp"}));
  }

  {
    ut::Context context("g++-libc++ links");
    Installation inst;
    inst.installFakeGCC("16.2.0");
    const Run run = inst.run("o64-g++-libc++", {"a.o", "-o", "a.out"});
    checkSucceeded(run);
    CHECK_EQ(run.args,
             StringVector({"-isysroot", inst.sdkPath(), "-nostdinc++",
                           "-nostdlib++", "-lc++", "-isystem",
                           inst.sdkPath() + "/usr/include/c++/v1",
                           "-mmacosx-version-min=12.0.0", "-m64", "a.o", "-o",
                           "a.out"}));
  }

  {
    ut::Context context("gcc compiles a header");
    Installation inst;
    inst.installFakeGCC("16.2.0");
    const Run run = inst.run(Gcc, {"-x", "c-header", "a.h"});
    checkSucceeded(run);
    CHECK_EQ(run.args,
             StringVector({"-isysroot", inst.sdkPath(),
                           "-mmacosx-version-min=12.0.0", "-m64", "-x",
                           "c-header", "a.h"}));
  }

  {
    ut::Context context("clang links with the llvm flavor");
    Installation inst(Flavor::LLVM_SDK_27_3);
    const Run run = inst.run(Clang, {"a.o", "-o", "a.out"});
    checkSucceeded(run);
    CHECK_EQ(run.args,
             StringVector({"-target", "x86_64-apple-darwin27.3", "-isysroot",
                           inst.sdkPath(), start, "-stdlib=libc++",
                           "-nostdinc++", end, "-isystem",
                           inst.sdkPath() + "/usr/include/c++/v1", "-isystem",
                           clangHeaders, "-mmacosx-version-min=12.0.0",
                           "-arch", "x86_64", start, "-fuse-ld=lld", end,
                           "-Wno-liblto", "a.o", "-o", "a.out"}));
  }
}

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


// The C++ standard library: libc++, the libstdc++ of an SDK and the
// libstdc++ of build_gcc.sh (clang++-gstdc++).

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/driver/compiler.h"

using namespace harness;

//
// C++ and the standard library
//

TEST("clang++ uses libc++ with a new SDK") {
  Installation inst;
  const Run run = inst.run(ClangXX, {"-c", "a.cpp"});
  checkSucceeded(run);
  CHECK_EQ(run.argv0, "clang++");
  CHECK_EQ(run.compiler, Installation::fakeClangBin("23.1.5") + "/clang++");
  CHECK(run.has("-stdlib=libc++"));
  CHECK(run.has("-nostdinc++"));
  CHECK_EQ(run.argAfter("-isystem"), inst.sdkPath() + "/usr/include/c++/v1");
  CHECK(run.orderOf("-stdlib=libc++", "-isystem"));
}

TEST("the name selects the C++ library") {
  Installation inst;
  const Run libcxx = inst.run("o64-clang++-libc++", {"-c", "a.cpp"});
  checkSucceeded(libcxx);
  CHECK(libcxx.has("-stdlib=libc++"));
  CHECK_EQ(libcxx.argv0, "clang++");

  const Run plain = inst.run("o64-clang++", {"-c", "a.cpp"});
  CHECK(plain.has("-stdlib=libc++"));

  // The SDK 10.14 and later has no libstdc++.
  const Run stdcxx = inst.run("o64-clang++-stdc++", {"-c", "a.cpp"});
  checkFailed(stdcxx, "macOS SDK '>= 10.14' does not support libstdc++");
}

TEST("libstdc++ with an SDK that has it") {
  Installation inst;
  inst.linkSDK("MacOSX10.13.sdk");
  const std::string sdk = Installation::dataSDK("MacOSX10.13.sdk");
  const Run run = inst.run("o64-clang++-stdc++",
                           {"-isysroot", sdk, "-mmacosx-version-min=10.9",
                            "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK(run.has("-stdlib=libstdc++"));
  CHECK(!run.has("-nostdinc++"));
  const std::string base = sdk + "/usr/include/c++/4.2.1";
  CHECK_EQ(run.allArgsAfter("-isystem"),
           StringVector({base, base + "/backward",
                         Installation::fakeClangBin("23.1.5") +
                             "/../lib/clang/23/include"}));
}

TEST("-stdlib= selects the C++ library") {
  Installation inst;
  const Run run = inst.run(ClangXX, {"-stdlib=libc++", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK(run.has("-stdlib=libc++"));
  CHECK_EQ(run.count("-stdlib=libc++"), 1);
  CHECK_EQ(run.diagnostics, "");

  checkFailed(inst.run(ClangXX, {"-stdlib=libstdc++", "-c", "a.cpp"}),
              "macOS SDK '>= 10.14' does not support libstdc++");
  const Run two = inst.run(ClangXX, {"--stdlib=libc++", "-c", "a.cpp"});
  checkSucceeded(two);
  CHECK(two.has("-stdlib=libc++"));
  CHECK_EQ(two.count("-stdlib=libc++"), 1);
  const Run separate = inst.run(ClangXX, {"--stdlib", "libc++", "-c", "a.cpp"});
  checkSucceeded(separate);
  CHECK(separate.has("-stdlib=libc++"));
}

TEST("-stdlib=default leaves the choice to the wrapper") {
  Installation inst;
  const Run run = inst.run(ClangXX, {"-stdlib=default", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK(run.has("-stdlib=libc++"));
}

TEST("a wrong value of -stdlib= is an error") {
  Installation inst;
  checkFailed(inst.run(ClangXX, {"-stdlib=bogus", "-c", "a.cpp"}),
              "value of '-stdlib=' must be 'default', 'libc++', 'libstdc++' "
              "or 'gcc-libstdc++'");
  checkFailed(inst.run(ClangXX, {"-stdlib=", "-c", "a.cpp"}),
              "missing argument for '-stdlib'");
}

TEST("-stdlib= wins over the name") {
  Installation inst;
  // SDK 27.3 has no libstdc++, so only the option makes this work.
  const Run run =
      inst.run("o64-clang++-stdc++", {"-stdlib=libc++", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK(run.has("-stdlib=libc++"));
  CHECK(!run.has("-stdlib=libstdc++"));
  CHECK_NOT_CONTAINS(run.diagnostics, "ignoring");
}

TEST("-stdlib=default overrides the name") {
  Installation inst;
  inst.linkSDK("MacOSX10.13.sdk");
  const std::string sdk = Installation::dataSDK("MacOSX10.13.sdk");

  // With a deployment target of 10.9, the default is libc++, and -stdc++ in
  // the name selects libstdc++.
  const Run name = inst.run("o64-clang++-stdc++",
                            {"-isysroot", sdk, "-mmacosx-version-min=10.9",
                             "-c", "a.cpp"});
  checkSucceeded(name);
  CHECK(name.has("-stdlib=libstdc++"));

  const Run run = inst.run("o64-clang++-stdc++",
                           {"-isysroot", sdk, "-mmacosx-version-min=10.9",
                            "-stdlib=default", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK(run.has("-stdlib=libc++"));
  CHECK(!run.has("-stdlib=libstdc++"));
}

TEST("libc++ needs a deployment target of 10.7") {
  Installation inst;
  checkFailed(inst.run("o64-clang++-libc++",
                       {"-mmacosx-version-min=10.6", "-c", "a.cpp"}),
              "libc++ requires '-mmacosx-version-min=10.7' (or later)");
  const Run ok = inst.run("o64-clang++-libc++",
                          {"-mmacosx-version-min=10.7", "-c", "a.cpp"});
  checkSucceeded(ok);
}

TEST("libc++ needs an SDK of 10.7") {
  Installation inst;
  inst.linkSDK("MacOSX10.6.sdk");
  checkFailed(inst.run("o64-clang++-libc++",
                       {"-isysroot", Installation::dataSDK("MacOSX10.6.sdk"),
                        "-mmacosx-version-min=10.6", "-c", "a.cpp"}),
              "libc++ requires macOS SDK 10.7 (or later)");
}

TEST("libc++ needs its headers in the SDK") {
  Installation inst;
  inst.makeSDK("MacOSX27.4.sdk", /*libcxx=*/false);
  checkFailed(inst.run("o64-clang++-libc++",
                       {"-isysroot", inst.sdkDir() + "/MacOSX27.4.sdk", "-c",
                        "a.cpp"}),
              "cannot find libc++ headers");
}

TEST("the SDK 10.6 has libstdc++ only") {
  Installation inst;
  inst.linkSDK("MacOSX10.6.sdk");
  const std::string sdk = Installation::dataSDK("MacOSX10.6.sdk");
  const Run run = inst.run("o64-clang++", {"-isysroot", sdk,
                                           "-mmacosx-version-min=10.6", "-c",
                                           "a.cpp"});
  checkSucceeded(run);
  CHECK(run.has("-stdlib=libstdc++"));
  CHECK_EQ(run.firstArgAfter("-isystem"), sdk + "/usr/include/c++/4.2.1");
}

TEST("-x c++-header is a header, which has no libraries") {
  Installation inst;
  inst.installGCCLibstdcxx();
  const Run header =
      inst.run("o64-clang++-gstdc++",
               {"-x", "c++-header", "a.h", "-o", "a.pch"});
  checkSucceeded(header);
  CHECK(!header.has("-nodefaultlibs"));

  const Run source = inst.run("o64-clang++-gstdc++", {"a.o", "-o", "a.out"});
  checkSucceeded(source);
  CHECK(source.has("-nodefaultlibs"));
}

TEST("each header language has no libraries") {
  Installation inst;
  inst.installGCCLibstdcxx();

  for (const char *language : {"c-header", "c++-header", "objective-c-header",
                               "objective-c++-header"}) {
    const Run run = inst.run("o64-clang++-gstdc++",
                             {"-x", language, "a.h", "-o", "a.pch"});
    checkSucceeded(run);
    CHECK(!run.has("-nodefaultlibs"));
  }
}

TEST("clang++-gstdc++ uses the libstdc++ of build_gcc.sh") {
  Installation inst;
  inst.installGCCLibstdcxx("16.1.0");
  const Run run = inst.run("o64-clang++-gstdc++", {"-c", "a.cpp"});
  checkSucceeded(run);
  const std::string base = inst.binDir() + "/../x86_64-apple-darwin27.3";
  CHECK(run.has("-stdlib=libstdc++"));
  CHECK(run.has("-nostdinc++"));
  CHECK(run.has("-femulated-tls"));
  const StringVector headers = run.allArgsAfter("-isystem");
  REQUIRE(headers.size() >= 3);
  CHECK_EQ(headers[0], base + "/include/c++/16.1.0");
  CHECK_EQ(headers[1], base + "/include/c++/16.1.0/x86_64-apple-darwin27.3");
  CHECK_EQ(headers[2], base + "/include/c++/16.1.0/backward");
}

TEST("clang++-gstdc++ links the static libraries") {
  Installation inst;
  inst.installGCCLibstdcxx("16.1.0");
  const Run run = inst.run("o64-clang++-gstdc++", {"a.o", "-o", "a.out"});
  checkSucceeded(run);
  const std::string base = inst.binDir() + "/../x86_64-apple-darwin27.3";
  const std::string gcc = inst.binDir() +
                          "/../lib/gcc/x86_64-apple-darwin27.3/16.1.0";
  CHECK(run.has("-nodefaultlibs"));
  CHECK(run.has(base + "/lib/libstdc++.a"));
  CHECK(run.has(base + "/lib/libsupc++.a"));
  CHECK(run.has(gcc + "/libgcc.a"));
  CHECK(run.has(gcc + "/libgcc_eh.a"));
  CHECK(run.has("-lc"));
}

TEST("clang++-gstdc++ links the shared libraries on request") {
  Installation inst;
  inst.installGCCLibstdcxx("16.1.0");
  const Run run = inst.run("o64-clang++-gstdc++", {"a.o", "-o", "a.out"},
                           {"OSXCROSS_GCC_NO_STATIC_RUNTIME=1"});
  checkSucceeded(run);
  CHECK(run.has("-nodefaultlibs"));
  CHECK_EQ(run.allArgsAfter("-l"), (StringVector{"stdc++", "supc++", "gcc",
                                                 "gcc_eh"}));
  CHECK_EQ(run.allArgsAfter("-L").size(), 2);
}

TEST("clang++-gstdc++ takes the highest version of GCC") {
  Installation inst;
  inst.installGCCLibstdcxx("12.4.0");
  inst.installGCCLibstdcxx("16.1.0");
  inst.installGCCLibstdcxx("9.5.0");
  const Run run = inst.run("o64-clang++-gstdc++", {"-c", "a.cpp"});
  checkSucceeded(run);
  CHECK_EQ(run.firstArgAfter("-isystem"),
           inst.binDir() + "/../x86_64-apple-darwin27.3/include/c++/16.1.0");
}

// A GCC built with --with-gcc-major-version-only has include/c++/16 and
// lib/gcc/<triple>/16, and the name is kept as it is.
TEST("clang++-gstdc++ works with a GCC that has only its major version") {
  Installation inst;
  inst.installGCCLibstdcxx("16");
  const Run run = inst.run("o64-clang++-gstdc++", {"-c", "a.cpp"});
  checkSucceeded(run);
  const std::string headers =
      inst.binDir() + "/../x86_64-apple-darwin27.3/include/c++/16";
  const StringVector dirs = run.allArgsAfter("-isystem");
  REQUIRE(dirs.size() >= 2);
  CHECK_EQ(dirs[0], headers);
  CHECK_EQ(dirs[1], headers + "/x86_64-apple-darwin27.3");

  // 16 is newer than 15.2.0, although 15.2.0 has more parts.
  inst.installGCCLibstdcxx("15.2.0");
  const Run both = inst.run("o64-clang++-gstdc++", {"-c", "a.cpp"});
  checkSucceeded(both);
  CHECK_EQ(both.firstArgAfter("-isystem"), headers);
}

TEST("clang++-gstdc++ needs the installation of build_gcc.sh") {
  Installation inst;
  checkFailed(inst.run("o64-clang++-gstdc++", {"-c", "a.cpp"}),
              "the libstdc++ of ./build_gcc.sh is not installed for "
              "'x86_64'");
}

TEST("clang++-gstdc++ names the missing architecture") {
  Installation inst;
  checkFailed(inst.run("oa64-clang++-gstdc++", {"-c", "a.cpp"}),
              "the libstdc++ of ./build_gcc.sh is not installed for "
              "'arm64'");
}

// It needs other arguments for each architecture, which Clang before 16
// cannot take.
TEST("clang++-gstdc++ before Clang 16 uses the first of several "
     "architectures") {
  Installation inst;
  inst.useClang("14.0.6");
  inst.installGCCLibstdcxx();
  const Run two = inst.run("o64-clang++-gstdc++", {"-arch", "x86_64", "-arch",
                                                  "arm64", "-c", "a.cpp"});
  checkSucceeded(two);
  CHECK_EQ(two.allArgsAfter("-arch"), (StringVector{"x86_64"}));
  CHECK_CONTAINS(two.diagnostics,
                 "clang 15 and older can use the libstdc++ of ./build_gcc.sh "
                 "for one architecture only; using 'x86_64'");
  CHECK_CONTAINS(two.firstArgAfter("-isystem"),
                 "/x86_64-apple-darwin27.3/include/c++/16.1.0");
  const Run arm = inst.run("oa64-clang++-gstdc++", {"-c", "a.cpp"});
  checkSucceeded(arm);
  CHECK_CONTAINS(arm.firstArgAfter("-isystem"),
                 "/aarch64-apple-darwin27.3/include/c++/16.1.0");
}

// GCC searches <triple>/i386 instead of <triple> for -m32, and the i386
// libraries are in the i386 subdirectories of the libraries of x86_64.
TEST("clang++-gstdc++ for i386 uses the i386 multilib") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  inst.linkSDK("MacOSX10.13.sdk");
  inst.installGCCLibstdcxx();
  inst.installGCCLibstdcxxI386();
  const std::string sdk = inst.sdkPath("MacOSX10.13.sdk");
  const std::string base = inst.binDir() + "/../x86_64-apple-darwin17";
  const std::string headers = base + "/include/c++/16.1.0";

  const Run compile = inst.run("o32-clang++-gstdc++",
                               {"-isysroot", sdk, "-c", "a.cpp"});
  checkSucceeded(compile);
  CHECK_EQ(compile.argAfter("-arch"), "i386");
  StringVector dirs = compile.allArgsAfter("-isystem");
  REQUIRE(dirs.size() >= 3);
  dirs.resize(3);
  CHECK_EQ(dirs, (StringVector{headers, headers + "/x86_64-apple-darwin17/i386",
                               headers + "/backward"}));

  const Run link = inst.run("o32-clang++-gstdc++",
                            {"-isysroot", sdk, "a.o", "-o", "a.out"});
  checkSucceeded(link);
  CHECK(link.has(base + "/lib/i386/libstdc++.a"));
  CHECK(link.has(base + "/lib/i386/libsupc++.a"));
  CHECK(link.has(inst.binDir() +
                 "/../lib/gcc/x86_64-apple-darwin17/16.1.0/i386/libgcc.a"));
}

TEST("clang++-gstdc++ for i386 needs the i386 multilib") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  inst.linkSDK("MacOSX10.13.sdk");
  inst.installGCCLibstdcxx();
  const std::string sdk = inst.sdkPath("MacOSX10.13.sdk");

  checkFailed(inst.run("o32-clang++-gstdc++",
                       {"-isysroot", sdk, "-c", "a.cpp"}),
              "the libstdc++ of ./build_gcc.sh is not installed for 'i386'");

  // Each of the three i386 directories is needed.
  const char *const parts[] = {
      "x86_64-apple-darwin17/include/c++/16.1.0/x86_64-apple-darwin17/i386",
      "x86_64-apple-darwin17/lib/i386",
      "lib/gcc/x86_64-apple-darwin17/16.1.0/i386"};

  for (const char *missing : parts) {
    ut::Context context(std::string("without ") + missing);
    Installation partial(Flavor::STABLE_SDK_10_13);
    partial.linkSDK("MacOSX10.13.sdk");
    partial.installGCCLibstdcxx();
    partial.installGCCLibstdcxxI386();
    ut::removeAll(partial.binDir() + "/../" + missing);
    checkFailed(partial.run("o32-clang++-gstdc++",
                            {"-isysroot", sdk, "-c", "a.cpp"}),
                "the libstdc++ of ./build_gcc.sh is not installed for "
                "'i386'");
  }

  const Run x8664 = inst.run("o64-clang++-gstdc++",
                             {"-isysroot", sdk, "-c", "a.cpp"});
  checkSucceeded(x8664);
  CHECK_EQ(x8664.allArgsAfter("-isystem")[1],
           inst.binDir() + "/../x86_64-apple-darwin17/include/c++/16.1.0/"
                           "x86_64-apple-darwin17");
}

TEST("-foc-use-gcc-libstdc++ is the same as the name") {
  Installation inst;
  inst.installGCCLibstdcxx();
  const Run run = inst.run(ClangXX, {"-foc-use-gcc-libstdc++", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK(run.has("-stdlib=libstdc++"));
  CHECK(!run.has("-foc-use-gcc-libstdc++"));
}

TEST("arm64e cannot use the GCC C++ headers") {
  Installation inst;
  inst.installGCCLibstdcxx();
  checkFailed(inst.run("oa64e-clang++-gstdc++", {"-c", "a.cpp"}),
              "the libstdc++ of ./build_gcc.sh is not installed for "
              "'arm64e'");
}

TEST("gstdc++ selects the system unwinder and heap trampolines") {
  Installation inst(Flavor::STABLE_SDK_27_3);
  inst.installGCCLibstdcxx();
  const std::string libs = inst.root() +
      "/lib/gcc/x86_64-apple-" OSXCROSS_TARGET "/16.1.0";
  const std::string archive = ut::dataDir() + "/tool-probes/inputs/empty.a";

  const Run legacy = inst.run("o64-clang++-gstdc++", {"a.o"});
  checkSucceeded(legacy);
  CHECK(legacy.hasPrefix(inst.binDir() +
                         "/../lib/gcc/x86_64-apple-" OSXCROSS_TARGET
                         "/16.1.0/libgcc_eh.a"));
  CHECK(legacy.has("-Wl,-no_compact_unwind"));

  REQUIRE(ut::makeSymlink(archive, libs + "/libemutls_w.a"));
  const Run noHeap = inst.run("o64-clang++-gstdc++", {"a.o"});
  checkSucceeded(noHeap);
  CHECK(!noHeap.has("-Wl,-no_compact_unwind"));
  for (const auto &arg : noHeap.args) {
    CHECK_NOT_CONTAINS(arg, "libgcc_eh.a");
    CHECK_NOT_CONTAINS(arg, "libheapt_w.a");
  }

  REQUIRE(ut::makeSymlink(archive, libs + "/libheapt_w.a"));
  const Run shared = inst.run("o64-clang++-gstdc++", {"a.o"},
                                {"OSXCROSS_GCC_NO_STATIC_RUNTIME=1"});
  checkSucceeded(shared);
  CHECK_EQ(shared.allArgsAfter("-l"),
           StringVector({"stdc++", "supc++", "gcc", "emutls_w", "heapt_w"}));
}

TEST("-stdlib=libc++ before -foc-use-gcc-libstdc++ gives libstdc++") {
  Installation inst;
  inst.installGCCLibstdcxx();
  const Run run = inst.run(ClangXX, {"-stdlib=libc++", "-foc-use-gcc-libstdc++",
                                     "-arch", "x86_64", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK(run.has("-stdlib=libstdc++"));
  CHECK_EQ(linesWith(run, "ignoring"), 0);
}

TEST("C++ without libc++ options has no unused-arguments markers") {
  Installation inst;
  inst.linkSDK("MacOSX10.13.sdk");
  const Run run = inst.run(
      "o64-clang++-stdc++",
      {"-isysroot", Installation::dataSDK("MacOSX10.13.sdk"),
       "-mmacosx-version-min=10.9", "-c", "a.cpp"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK(!run.has("-Qunused-arguments"));
  CHECK(!run.has("--start-no-unused-arguments"));
}

//
// The libstdc++ of ./build_gcc.sh (-foc-use-gcc-libstdc++, gcc-libstdc++)
//

TEST("the libstdc++ of build_gcc.sh requires clang++ 3.8 or later") {
  // Clang 3.7 and older do not know -femulated-tls.
  Installation inst(Flavor::STABLE_SDK_10_13);
  inst.installGCCLibstdcxx();
  inst.useClang("3.7.1");
  checkFailed(inst.run("o64-clang++-gstdc++", {"-c", "a.cpp"}),
              "'-stdlib=gcc-libstdc++' requires clang 3.8 (or later)");
  checkFailed(inst.run("o64-clang++", {"-stdlib=gcc-libstdc++", "-c", "a.cpp"}),
              "'-stdlib=gcc-libstdc++' requires clang 3.8 (or later)");

  // clang gets no -femulated-tls.
  checkSucceeded(
      inst.run("o64-clang", {"-stdlib=gcc-libstdc++", "-c", "a.cpp"}));

  inst.useClang("3.8.0");
  const Run run = inst.run("o64-clang++-gstdc++", {"-c", "a.cpp"});
  checkSucceeded(run);
  CHECK(run.has("-femulated-tls"));
}

TEST("-foc-use-gcc-libstdc++ wins over the name -libc++") {
  Installation inst;
  inst.installGCCLibstdcxx();
  const Run run = inst.run("x86_64-apple-darwin27.3-clang++-libc++",
                           {"-foc-use-gcc-libstdc++", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK(run.has("-stdlib=libstdc++"));
  CHECK(run.has("-femulated-tls"));
}

TEST("-stdlib=gcc-libstdc++ is the same as -foc-use-gcc-libstdc++") {
  Installation inst;
  inst.installGCCLibstdcxx();
  const Run run =
      inst.run(ClangXX, {"-stdlib=gcc-libstdc++", "-c", "a.cpp"});
  checkSucceeded(run);
  // Clang gets the value that it knows.
  CHECK(run.has("-stdlib=libstdc++"));
  CHECK(!run.has("-stdlib=gcc-libstdc++"));
  CHECK(run.has("-femulated-tls"));
  CHECK_CONTAINS(run.firstArgAfter("-isystem"),
                 "/x86_64-apple-darwin27.3/include/c++/16.1.0");
}

TEST("-stdlib=gcc-libstdc++ is an extension") {
  Installation inst;
  inst.installGCCLibstdcxx();
  const Run run =
      inst.run(ClangXX, {"-stdlib=gcc-libstdc++", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK_CONTAINS(run.diagnostics,
                 "'-stdlib=gcc-libstdc++' is an osxcross extension");

  const Run quiet = inst.run(ClangXX, {"-stdlib=gcc-libstdc++", "-c", "a.cpp"},
                             {"OSXCROSS_NO_EXTENSION_WARNINGS=1"});
  checkSucceeded(quiet);
  CHECK_EQ(quiet.diagnostics, "");

  // -stdlib= itself is a Clang option.
  const Run libcxx = inst.run(ClangXX, {"-stdlib=libc++", "-c", "a.cpp"});
  checkSucceeded(libcxx);
  CHECK(libcxx.diagnostics.find("extension") == std::string::npos);
}

TEST("the last of -stdlib= and -foc-use-gcc-libstdc++ wins") {
  Installation inst;
  inst.installGCCLibstdcxx();
  const Run cxx = inst.run(ClangXX, {"-foc-use-gcc-libstdc++",
                                     "-stdlib=libc++", "-c", "a.cpp"});
  checkSucceeded(cxx);
  CHECK(cxx.has("-stdlib=libc++"));
  CHECK(!cxx.has("-femulated-tls"));
  const Run gcc = inst.run(ClangXX, {"-stdlib=libc++",
                                     "-foc-use-gcc-libstdc++", "-c", "a.cpp"});
  checkSucceeded(gcc);
  CHECK(gcc.has("-stdlib=libstdc++"));
  CHECK(gcc.has("-femulated-tls"));
}

TEST("-stdlib=libc++ wins over the name -gstdc++") {
  Installation inst;
  inst.installGCCLibstdcxx();
  const Run run =
      inst.run("o64-clang++-gstdc++", {"-stdlib=libc++", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK(run.has("-stdlib=libc++"));
  CHECK(!run.has("-femulated-tls"));
}

//
// clang and C++
//

namespace {

// The arguments from the first "--start-no-unused-arguments" up to the next
// "--end-no-unused-arguments"; empty if there is none.
StringVector firstMaybeUnusedGroup(const Run &run) {
  const int start = run.indexOf("--start-no-unused-arguments");

  if (start < 0)
    return StringVector();

  StringVector group;

  for (size_t i = start + 1;
       i < run.args.size() && run.args[i] != "--end-no-unused-arguments"; ++i)
    group.push_back(run.args[i]);

  return group;
}

} // unnamed namespace

// clang compiles a .cpp file as C++, with the C++ library of -stdlib=. The
// wrapper passes the options of the library to clang like to clang++, as
// unused for C. Without them, Clang adds the headers of its default library
// after those of the wrapper.
TEST("clang gets the options of libc++") {
  Installation inst;
  const Run run = inst.run(Clang, {"-c", "a.cpp"});
  checkSucceeded(run);
  CHECK_EQ(firstMaybeUnusedGroup(run),
           StringVector({"-stdlib=libc++", "-nostdinc++"}));
  CHECK_EQ(run.argAfter("-isystem"), inst.sdkPath() + "/usr/include/c++/v1");
  CHECK(run.orderOf("-stdlib=libc++", "-isystem"));
}

TEST("clang gets -stdlib=libstdc++ for the libstdc++ of an SDK") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  const Run run = inst.run(inst.toolName("x86_64", "clang"),
                           {"-stdlib=libstdc++", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK_EQ(firstMaybeUnusedGroup(run), StringVector({"-stdlib=libstdc++"}));
  CHECK_EQ(run.argAfter("-isystem"),
           inst.sdkPath() + "/usr/include/c++/4.2.1");
}

// Emulated TLS would change the thread-local variables of C code, and clang
// links no C++ library, like Apple's clang.
TEST("clang gets the headers of the libstdc++ of build_gcc.sh only") {
  Installation inst;
  inst.installGCCLibstdcxx("16.1.0");
  const std::string base = inst.binDir() + "/../x86_64-apple-darwin27.3";

  for (const bool linking : {false, true}) {
    ut::Context context(linking ? "linking" : "compiling");
    const Run run = inst.run(
        Clang, linking ? StringVector{"-stdlib=gcc-libstdc++", "a.o"}
                       : StringVector{"-stdlib=gcc-libstdc++", "-c", "a.cpp"});
    checkSucceeded(run);
    CHECK(run.has("-stdlib=libstdc++"));
    CHECK(run.has("-nostdinc++"));
    CHECK_EQ(run.argAfter("-isystem"), base + "/include/c++/16.1.0");
    CHECK(!run.has("-femulated-tls"));
    CHECK(!run.has("-nodefaultlibs"));
    CHECK(!run.has(base + "/lib/libstdc++.a"));
  }
}

TEST("clang before 14 gets -Qunused-arguments for the C++ options") {
  Installation inst;
  inst.useClang("13.0.1");
  const Run run = inst.run(Clang, {"-c", "a.c"});
  checkSucceeded(run);
  CHECK(run.has("-stdlib=libc++"));
  CHECK_EQ(run.count("-Qunused-arguments"), 1);
  CHECK(!run.has("--start-no-unused-arguments"));
}

//
// A C++ library for each architecture (-Xarch_<arch> -stdlib=)
//

namespace {

const char *const Start = "--start-no-unused-arguments";
const char *const End = "--end-no-unused-arguments";

// The arguments after each -Xarch_<arch>.
StringVector xarchArgs(const Run &run, const std::string &arch) {
  return run.allArgsAfter("-Xarch_" + arch);
}

// The arguments between the pair of markers around the first occurrence of
// arg; empty if it is not between markers.
StringVector markedGroupWith(const Run &run, const std::string &arg) {
  const int index = run.indexOf(arg);

  if (index < 0)
    return StringVector();

  int start = index;

  while (start >= 0 && run.args[start] != Start) {
    if (run.args[start] == End)
      return StringVector();
    --start;
  }

  if (start < 0)
    return StringVector();

  StringVector group;

  for (size_t i = start + 1; i < run.args.size() && run.args[i] != End; ++i)
    group.push_back(run.args[i]);

  return group;
}

// Each argument of args after -Xarch_<arch>.
StringVector withXarch(const std::string &arch, const StringVector &args) {
  StringVector result;

  for (const std::string &arg : args)
    result.insert(result.end(), {"-Xarch_" + arch, arg});

  return result;
}

StringVector concat(StringVector a, const StringVector &b) {
  a.insert(a.end(), b.begin(), b.end());
  return a;
}

} // unnamed namespace

// Clang 16 and later take -stdlib= and the arguments for the headers and
// libraries after -Xarch_<arch> for that slice (measured with Clang 16.0.6
// to 23.1.6). Clang reads one argument after -Xarch_, so an option and its
// value are joined; -l<name> and input files work there only with -Wl,.
TEST("-Xarch_<arch> -stdlib= sets the library of one architecture") {
  Installation inst;
  inst.installGCCLibstdcxx("16.1.0");
  const Run run =
      inst.run(ClangXX, {"-arch", "x86_64", "-arch", "arm64", "-Xarch_x86_64",
                         "-stdlib=gcc-libstdc++", "-Xarch_arm64",
                         "-stdlib=libc++", "a.o", "-o", "a.out"});
  checkSucceeded(run);
  const std::string base = inst.binDir() + "/../x86_64-apple-darwin27.3";
  const std::string gcc =
      inst.binDir() + "/../lib/gcc/x86_64-apple-darwin27.3/16.1.0";
  const std::string headers = base + "/include/c++/16.1.0";
  const std::string libcxx = inst.sdkPath() + "/usr/include/c++/v1";

  CHECK_EQ(xarchArgs(run, "x86_64"),
           StringVector({"-stdlib=libstdc++", "-nostdinc++", "-femulated-tls",
                         "-nodefaultlibs", "-Wl," + base + "/lib/libstdc++.a",
                         "-Wl," + base + "/lib/libsupc++.a",
                         "-Wl," + gcc + "/libgcc.a",
                         "-Wl," + gcc + "/libgcc_eh.a", "-Wl,-lc",
                         "-isystem" + headers,
                         "-isystem" + headers + "/x86_64-apple-darwin27.3",
                         "-isystem" + headers + "/backward"}));
  CHECK_EQ(xarchArgs(run, "arm64"),
           StringVector({"-stdlib=libc++", "-nostdinc++",
                         "-isystem" + libcxx}));

  // Clang warns about an argument after -Xarch_ that a slice does not use,
  // such as -isystem when it only links, so all of them are marked.
  CHECK_EQ(markedGroupWith(run, "-Xarch_x86_64"),
           concat(withXarch("x86_64", {"-stdlib=libstdc++", "-nostdinc++",
                                       "-femulated-tls", "-nodefaultlibs",
                                       "-Wl," + base + "/lib/libstdc++.a",
                                       "-Wl," + base + "/lib/libsupc++.a",
                                       "-Wl," + gcc + "/libgcc.a",
                                       "-Wl," + gcc + "/libgcc_eh.a",
                                       "-Wl,-lc"}),
                  withXarch("arm64", {"-stdlib=libc++", "-nostdinc++"})));
  CHECK_EQ(markedGroupWith(run, "-isystem" + headers),
           concat(withXarch("x86_64",
                            {"-isystem" + headers,
                             "-isystem" + headers + "/x86_64-apple-darwin27.3",
                             "-isystem" + headers + "/backward"}),
                  withXarch("arm64", {"-isystem" + libcxx})));
  CHECK_EQ(run.count("-stdlib=libc++"), 1);
  CHECK_EQ(run.argAfter("-isysroot"), inst.sdkPath());
  CHECK(run.orderOf("-isysroot", "-stdlib=libstdc++"));
  CHECK_EQ(run.allArgsAfter("-arch"), StringVector({"x86_64", "arm64"}));
}

// Clang keeps the place of an argument after -Xarch_, so in each slice the
// C++ headers come before the intrinsic headers of Clang.
TEST("the C++ headers of each architecture come before Clang's own") {
  Installation inst;
  inst.installGCCLibstdcxx("16.1.0");
  const Run run =
      inst.run(ClangXX, {"-arch", "x86_64", "-arch", "arm64", "-Xarch_arm64",
                         "-stdlib=gcc-libstdc++", "-c", "a.cpp"});
  checkSucceeded(run);
  const std::string clangHeaders =
      Installation::fakeClangBin("23.1.5") + "/../lib/clang/23/include";
  CHECK_EQ(run.allArgsAfter("-isystem"), StringVector({clangHeaders}));
  CHECK(run.orderOf("-isystem" + inst.sdkPath() + "/usr/include/c++/v1",
                    "-isystem"));
  CHECK(run.orderOf("-isystem" + inst.binDir() +
                        "/../aarch64-apple-darwin27.3/include/c++/16.1.0",
                    "-isystem"));
}

TEST("the libstdc++ of build_gcc.sh for each architecture") {
  Installation inst;
  inst.installGCCLibstdcxx("16.1.0");
  const std::string root = inst.binDir() + "/..";

  for (const char *triple :
       {"x86_64-apple-darwin27.3", "aarch64-apple-darwin27.3"}) {
    REQUIRE(ut::writeFile(root + "/lib/gcc/" + triple +
                              "/16.1.0/libemutls_w.a",
                          ""));
  }

  const Run run = inst.run("o64-clang++-gstdc++",
                           {"-arch", "x86_64", "-arch", "arm64", "a.o", "-o",
                            "a.out"},
                           {"OSXCROSS_GCC_NO_STATIC_RUNTIME=1"});
  checkSucceeded(run);
  // Each one after -Xarch_.
  CHECK_EQ(run.count("-stdlib=libstdc++"), 2);

  for (const char *arch : {"x86_64", "arm64"}) {
    ut::Context context(arch);
    const std::string triple = std::string(arch == std::string("x86_64")
                                               ? "x86_64"
                                               : "aarch64") +
                               "-apple-darwin27.3";
    const std::string headers =
        root + "/" + triple + "/include/c++/16.1.0";
    CHECK_EQ(xarchArgs(run, arch),
             StringVector({"-stdlib=libstdc++", "-nostdinc++",
                           "-femulated-tls", "-nodefaultlibs",
                           "-L" + root + "/lib/gcc/" + triple + "/16.1.0",
                           "-L" + root + "/" + triple + "/lib",
                           "-Wl,-lstdc++", "-Wl,-lsupc++", "-Wl,-lgcc",
                           "-Wl,-lemutls_w", "-Wl,-lc",
                           "-isystem" + headers,
                           "-isystem" + headers + "/" + triple,
                           "-isystem" + headers + "/backward"}));
  }
}

TEST("each architecture without the libstdc++ of build_gcc.sh is named") {
  Installation inst;
  const Run run = inst.run("o64-clang++-gstdc++",
                           {"-arch", "x86_64", "-arch", "arm64", "-c",
                            "a.cpp"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK_EQ(run.diagnostics,
           "osxcross: error: the libstdc++ of ./build_gcc.sh is not "
           "installed for 'x86_64'\n"
           "osxcross: error: the libstdc++ of ./build_gcc.sh is not "
           "installed for 'arm64'\n");

  inst.installGCCLibstdcxx();
  const Run arm64e = inst.run(ClangXX, {"-arch", "x86_64", "-arch", "arm64e",
                                        "-stdlib=gcc-libstdc++", "-c",
                                        "a.cpp"});
  checkFailed(arm64e, "the libstdc++ of ./build_gcc.sh is not installed for "
                      "'arm64e'");
  CHECK_NOT_CONTAINS(arm64e.diagnostics, "'x86_64'");
}

// The arguments go out once, without -Xarch_, so the command line is the
// same as with -stdlib= alone.
TEST("the same library for all architectures goes out once") {
  Installation inst;
  inst.installGCCLibstdcxx();
  const StringVector archs = {"-arch", "x86_64", "-arch", "arm64"};

  const Run plain = inst.run(ClangXX, concat(archs, {"-stdlib=libc++", "a.o",
                                                    "-o", "a.out"}));
  const Run xarch = inst.run(
      ClangXX, concat(archs, {"-Xarch_x86_64", "-stdlib=libc++",
                              "-Xarch_arm64", "-stdlib=libc++", "a.o", "-o",
                              "a.out"}));
  checkSucceeded(xarch);
  CHECK_EQ(xarch.args, plain.args);
  CHECK(!xarch.has("-Xarch_x86_64"));

  // One architecture with the libstdc++ of build_gcc.sh.
  const Run one = inst.run(ClangXX, {"-arch", "x86_64", "-Xarch_x86_64",
                                     "-stdlib=gcc-libstdc++", "a.o", "-o",
                                     "a.out"});
  const Run gstdcxx = inst.run("o64-clang++-gstdc++", {"a.o", "-o", "a.out"});
  checkSucceeded(one);
  CHECK_EQ(one.args, gstdcxx.args);
}

// Clang reads the options of each architecture in order, and the last one
// counts.
TEST("the last -stdlib= that applies to an architecture counts") {
  Installation inst;
  inst.installGCCLibstdcxx();
  const StringVector archs = {"-arch", "x86_64", "-arch", "arm64"};

  const Run plainLast = inst.run(
      ClangXX, concat(archs, {"-Xarch_arm64", "-stdlib=gcc-libstdc++",
                              "-stdlib=libc++", "-c", "a.cpp"}));
  checkSucceeded(plainLast);
  CHECK(!plainLast.has("-Xarch_arm64"));
  CHECK(plainLast.has("-stdlib=libc++"));

  const Run xarchLast = inst.run(
      ClangXX, concat(archs, {"-stdlib=libc++", "-Xarch_arm64",
                              "-stdlib=gcc-libstdc++", "-Xarch_arm64",
                              "--stdlib=libc++", "-Xarch_x86_64",
                              "-stdlib=gcc-libstdc++", "-c", "a.cpp"}));
  checkSucceeded(xarchLast);
  CHECK_EQ(xarchArgs(xarchLast, "arm64")[0], "-stdlib=libc++");
  CHECK_EQ(xarchArgs(xarchLast, "x86_64")[0], "-stdlib=libstdc++");

  // -stdlib=default leaves the choice to the wrapper: libc++ here.
  const Run withDefault = inst.run(
      ClangXX, concat(archs, {"-stdlib=gcc-libstdc++", "-Xarch_arm64",
                              "-stdlib=default", "-c", "a.cpp"}));
  checkSucceeded(withDefault);
  CHECK_EQ(xarchArgs(withDefault, "arm64")[0], "-stdlib=libc++");
  CHECK_EQ(xarchArgs(withDefault, "x86_64")[0], "-stdlib=libstdc++");
}

// Without -arch, the architecture of the tool name is built. -Xarch_ with
// another architecture applies to none, as with Clang.
TEST("an unused Xarch -stdlib= gets a warning") {
  Installation inst;
  const Run i386 =
      inst.run(ClangXX, {"-Xarch_i386", "-stdlib=libstdc++", "-c", "a.cpp"});
  checkSucceeded(i386);
  CHECK_EQ(i386.diagnostics,
           "osxcross: warning: argument unused during compilation: "
           "'-Xarch_i386 -stdlib=libstdc++'\n");
  CHECK(i386.has("-stdlib=libc++"));
  CHECK(!i386.has("-Xarch_i386"));

  const Run bogus =
      inst.run(ClangXX, {"-Xarch_bogus", "-stdlib=libc++", "-c", "a.cpp"});
  checkSucceeded(bogus);
  CHECK_EQ(bogus.diagnostics,
           "osxcross: warning: argument unused during compilation: "
           "'-Xarch_bogus -stdlib=libc++'\n");

  checkFailed(inst.run(ClangXX, {"-Xarch_x86_64", "-stdlib=bogus", "-c",
                                 "a.cpp"}),
              "value of '-stdlib=' must be");
  checkFailed(inst.run(ClangXX, {"-Xarch_x86_64", "-stdlib", "-c", "a.cpp"}),
              "expected '-Xarch_x86_64 -stdlib=<val>' instead of "
              "'-Xarch_x86_64 -stdlib'");
}

// Clang 23 applies -Xarch_x86_64 to x86_64h and the other way round, and
// some versions do the same for arm64 and arm64e (see the deployment
// target). The library given last for either of them counts for both.
TEST("the architectures of a pair get the same library") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  const Run x86 = inst.run(inst.toolName("x86_64", "clang++"),
                           {"-arch", "x86_64", "-arch", "x86_64h",
                            "-mmacosx-version-min=10.9", "-Xarch_x86_64h",
                            "-stdlib=libstdc++", "-c", "a.cpp"});
  checkSucceeded(x86);
  CHECK_EQ(x86.diagnostics,
           "osxcross: warning: 'x86_64' and 'x86_64h' cannot have different "
           "C++ libraries; using 'libstdc++' for both\n");
  CHECK(x86.has("-stdlib=libstdc++"));
  CHECK(!x86.has("-Xarch_x86_64h"));

  Installation arm;
  arm.installGCCLibstdcxx();
  const Run arm64e = arm.run(ClangXX, {"-arch", "arm64", "-arch", "arm64e",
                                       "-Xarch_arm64e", "-stdlib=libc++",
                                       "-Xarch_arm64", "-stdlib=gcc-libstdc++",
                                       "-c", "a.cpp"},
                             {"OSXCROSS_NO_EXTENSION_WARNINGS=1"});
  CHECK_EQ(arm64e.proc.exitCode, 1);
  CHECK_EQ(arm64e.diagnostics,
           "osxcross: warning: 'arm64' and 'arm64e' cannot have different "
           "C++ libraries; using 'gcc-libstdc++' for both\n"
           "osxcross: error: the libstdc++ of ./build_gcc.sh is not "
           "installed for 'arm64e'\n");
}

// With only one of x86_64 and x86_64h built, -Xarch_ with the other one
// applies to it, as with Clang 23.
TEST("Xarch -stdlib= of the other x86_64 architecture") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  const Run run = inst.run(inst.toolName("x86_64", "clang++"),
                           {"-arch", "x86_64h", "-arch", "i386",
                            "-Xarch_x86_64", "-stdlib=libc++", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK_EQ(xarchArgs(run, "x86_64h")[0], "-stdlib=libc++");
  CHECK_EQ(xarchArgs(run, "i386")[0], "-stdlib=libstdc++");
}

// libc++ raises the default deployment target to 10.7. With a library for
// each architecture, the other architectures get the default library for
// that target.
TEST("libc++ for one architecture raises the default deployment target") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  const std::string sdk = inst.sdkPath();
  const Run run = inst.run(inst.toolName("x86_64", "clang++"),
                           {"-arch", "i386", "-arch", "x86_64",
                            "-Xarch_x86_64", "-stdlib=libc++", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK(run.has("-mmacosx-version-min=10.7.0"));
  const std::string libstdcxx = sdk + "/usr/include/c++/4.2.1";
  CHECK_EQ(xarchArgs(run, "i386"),
           StringVector({"-stdlib=libstdc++", "-isystem" + libstdcxx,
                         "-isystem" + libstdcxx + "/backward"}));
  CHECK_EQ(xarchArgs(run, "x86_64"),
           StringVector({"-stdlib=libc++", "-nostdinc++",
                         "-isystem" + sdk + "/usr/include/c++/v1"}));

  checkFailed(inst.run(inst.toolName("x86_64", "clang++"),
                       {"-arch", "i386", "-arch", "x86_64",
                        "-mmacosx-version-min=10.6", "-Xarch_x86_64",
                        "-stdlib=libc++", "-c", "a.cpp"}),
              "libc++ requires '-mmacosx-version-min=10.7' (or later)");

  // The deployment target of each architecture counts.
  checkFailed(inst.run(inst.toolName("x86_64", "clang++"),
                       {"-arch", "x86_64", "-arch", "i386",
                        "-mmacosx-version-min=10.6", "-Xarch_x86_64",
                        "-mmacosx-version-min=10.9", "-stdlib=libc++", "-c",
                        "a.cpp"}),
              "libc++ requires '-mmacosx-version-min=10.7' (or later)");
}

// clang links no C++ library and gets no -femulated-tls (see above).
TEST("clang gets the C++ library of each architecture") {
  Installation inst;
  inst.installGCCLibstdcxx();
  const Run run = inst.run(Clang, {"-arch", "x86_64", "-arch", "arm64",
                                   "-Xarch_x86_64", "-stdlib=gcc-libstdc++",
                                   "a.o", "-o", "a.out"});
  checkSucceeded(run);
  const StringVector x86 = xarchArgs(run, "x86_64");
  REQUIRE(x86.size() >= 3);
  const std::string headers =
      inst.binDir() + "/../x86_64-apple-darwin27.3/include/c++/16.1.0";
  CHECK_EQ(StringVector(x86.begin(), x86.begin() + 3),
           StringVector({"-stdlib=libstdc++", "-nostdinc++",
                         "-isystem" + headers}));
  CHECK_NOT_CONTAINS(run.commandLine(), "-femulated-tls");
  CHECK_NOT_CONTAINS(run.commandLine(), "-nodefaultlibs");
}

TEST("-nostdinc++ leaves out the C++ headers of each architecture") {
  Installation inst;
  inst.installGCCLibstdcxx();
  const Run run = inst.run(ClangXX, {"-arch", "x86_64", "-arch", "arm64",
                                     "-Xarch_x86_64", "-stdlib=gcc-libstdc++",
                                     "-nostdinc++", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK_EQ(xarchArgs(run, "arm64"),
           StringVector({"-stdlib=libc++", "-nostdinc++"}));
  CHECK_EQ(run.allArgsAfter("-isystem").size(), 1);
}

// Clang before 16 takes the C++ library of all slices from the arguments
// without -Xarch_ (measured with Clang 3.4 to 15.0.7).
TEST("Clang before 16 takes one C++ library for all architectures") {
  Installation inst;
  inst.useClang("15.0.7");
  inst.installGCCLibstdcxx();
  const Run differ = inst.run(ClangXX, {"-arch", "x86_64", "-arch", "arm64",
                                        "-Xarch_x86_64",
                                        "-stdlib=gcc-libstdc++", "-c",
                                        "a.cpp"},
                              {"OSXCROSS_NO_EXTENSION_WARNINGS=1"});
  CHECK_EQ(differ.proc.exitCode, 1);
  CHECK_EQ(differ.diagnostics,
           "osxcross: error: different C++ libraries for the architectures "
           "('-Xarch_<arch> -stdlib=') require clang 16 (or later)\n"
           "osxcross: note: 'x86_64' uses 'gcc-libstdc++'\n"
           "osxcross: note: 'arm64' uses 'libc++'\n");

  // The same library as the default is fine.
  const Run same = inst.run(ClangXX, {"-arch", "x86_64", "-arch", "arm64",
                                      "-Xarch_arm64", "-stdlib=libc++", "-c",
                                      "a.cpp"});
  checkSucceeded(same);
  CHECK(same.has("-stdlib=libc++"));
  CHECK(!same.has("-Xarch_arm64"));

  inst.useClang("16.0.6");
  const Run clang16 = inst.run(ClangXX, {"-arch", "x86_64", "-arch", "arm64",
                                         "-Xarch_x86_64",
                                         "-stdlib=gcc-libstdc++", "-c",
                                         "a.cpp"},
                               {"OSXCROSS_NO_EXTENSION_WARNINGS=1"});
  checkSucceeded(clang16);
  CHECK_EQ(xarchArgs(clang16, "x86_64")[0], "-stdlib=libstdc++");
}

//
// Order of the header directories
//

// Clang searches the C++ headers before its own headers (clang -v lists
// them in this order), so the wrapper passes them first.
TEST("the C++ headers come before Clang's own headers") {
  Installation inst;
  inst.linkSDK("MacOSX10.13.sdk");
  inst.installGCCLibstdcxx("16.1.0");
  const std::string sdk = Installation::dataSDK("MacOSX10.13.sdk");
  const std::string sdkHeaders = sdk + "/usr/include/c++/4.2.1";
  const std::string gccHeaders =
      inst.binDir() + "/../x86_64-apple-darwin27.3/include/c++/16.1.0";
  const std::string clangHeaders =
      Installation::fakeClangBin("23.1.5") + "/../lib/clang/23/include";

  const struct {
    const char *tool;
    StringVector args;
    StringVector cxxHeaders;
  } cases[] = {
    {"o64-clang++", {"-c", "a.cpp"},
     {inst.sdkPath() + "/usr/include/c++/v1"}},
    {"o64-clang++-stdc++",
     {"-isysroot", sdk, "-mmacosx-version-min=10.9", "-c", "a.cpp"},
     {sdkHeaders, sdkHeaders + "/backward"}},
    {"o64-clang++-gstdc++", {"-c", "a.cpp"},
     {gccHeaders, gccHeaders + "/x86_64-apple-darwin27.3",
      gccHeaders + "/backward"}},
  };

  for (const auto &c : cases) {
    ut::Context context(c.tool);
    const Run run = inst.run(c.tool, c.args);
    checkSucceeded(run);
    StringVector expected = c.cxxHeaders;
    expected.push_back(clangHeaders);
    CHECK_EQ(run.allArgsAfter("-isystem"), expected);
  }
}

//
// Options of the user that turn off the C++ headers
//

namespace {

bool hasCXXHeaderPath(const Run &run, const std::string &part) {
  for (const std::string &dir : run.allArgsAfter("-isystem")) {
    if (dir.find(part) != std::string::npos)
      return true;
  }
  return false;
}

} // unnamed namespace

TEST("clang++ adds no libc++ headers if the compiler adds none") {
  Installation inst;
  const char *const options[] = {"-nostdinc++", "-nostdinc",
                                 "--no-standard-includes", "-nostdlibinc"};

  for (const char *option : options) {
    const Run run = inst.run(ClangXX, {option, "-c", "a.cpp"});
    checkSucceeded(run);
    CHECK_EQ(run.diagnostics, "");
    CHECK(run.has(option));
    CHECK(run.has("-stdlib=libc++"));
    CHECK(!hasCXXHeaderPath(run, "/c++/"));
  }

  // The option decides, not its place, and -isystem of the user stays.
  const Run last = inst.run(ClangXX, {"-isystem", "/x/c++/v1", "-c", "a.cpp",
                                      "-nostdinc++"});
  checkSucceeded(last);
  CHECK(hasCXXHeaderPath(last, "/x/c++/v1"));
  CHECK(!hasCXXHeaderPath(last, inst.sdkPath()));
}

TEST("-nobuiltininc keeps the C++ headers") {
  Installation inst;
  const Run run = inst.run(ClangXX, {"-nobuiltininc", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK_EQ(run.argAfter("-isystem"), inst.sdkPath() + "/usr/include/c++/v1");
}

TEST("the options that turn off C++ headers keep Clang's headers") {
  Installation inst;
  const char *const options[] = {"-nostdinc++", "-nostdlibinc"};

  for (const char *option : options) {
    const Run run = inst.run(ClangXX, {option, "-c", "a.cpp"});
    checkSucceeded(run);
    CHECK(hasCXXHeaderPath(run, "/lib/clang/"));
  }

  // -nostdinc also turns off Clang's own headers.
  const Run all = inst.run(ClangXX, {"-nostdinc", "-c", "a.cpp"});
  CHECK(!hasCXXHeaderPath(all, "/lib/clang/"));
}

TEST("-nostdinc++ is not accepted for one architecture only") {
  Installation inst;
  for (const char *option : {"-nostdinc++", "-nostdlibinc"}) {
    checkFailed(inst.run(ClangXX, {"-Xarch_x86_64", option, "-c", "a.cpp"}),
                std::string("'-Xarch_x86_64 ") + option +
                    "' is not supported");
  }
}

TEST("clang++-gstdc++ adds no libstdc++ headers for -nostdinc++") {
  Installation inst;
  inst.installGCCLibstdcxx("16.1.0");

  for (const char *option : {"-nostdinc++", "-nostdinc", "-nostdlibinc"}) {
    const Run run = inst.run("o64-clang++-gstdc++", {option, "-c", "a.cpp"});
    checkSucceeded(run);
    CHECK(run.has("-stdlib=libstdc++"));
    CHECK(run.has("-femulated-tls"));
    CHECK(!hasCXXHeaderPath(run, "/include/c++/"));
  }
}

TEST("clang++ with libstdc++ of an SDK adds no headers either") {
  Installation inst;
  inst.linkSDK("MacOSX10.13.sdk");
  const std::string sdk = Installation::dataSDK("MacOSX10.13.sdk");
  const Run run = inst.run("o64-clang++-stdc++",
                           {"-isysroot", sdk, "-mmacosx-version-min=10.9",
                            "-nostdinc++", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK(!hasCXXHeaderPath(run, "/usr/include/c++/"));
}

TEST("GCC with libc++ adds no libc++ headers for -nostdinc++") {
  Installation inst;
  inst.installFakeGCC();

  for (const char *option : {"-nostdinc++", "-nostdinc"}) {
    const Run run = inst.run("o64-g++-libc++", {option, "-c", "a.cpp"});
    checkSucceeded(run);
    CHECK(run.has(option));
    CHECK(!hasCXXHeaderPath(run, "/c++/v1"));
  }

  // Without them, the headers are added.
  const Run plain = inst.run("o64-g++-libc++", {"-c", "a.cpp"});
  CHECK(hasCXXHeaderPath(plain, "/c++/v1"));
}

TEST("-nostdinc++ needs no libc++ headers in the SDK") {
  Installation inst;
  inst.makeSDK("MacOSX27.4.sdk", /*libcxx=*/false);
  const Run run = inst.run("o64-clang++-libc++",
                           {"-isysroot", inst.sdkDir() + "/MacOSX27.4.sdk",
                            "-nostdinc++", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK(!hasCXXHeaderPath(run, "/c++/"));
}

// The wrapper adds c++/4.2.1 and its backward directory. The directory of
// the architecture (i686-apple-darwin10 and i686-apple-darwin10/x86_64 in
// the SDK 10.6) is left to Clang, which chooses it for each compile; a name
// made from the tool and its Darwin version would be wrong for -arch i386
// with an x86_64 tool and exists in no SDK for another Darwin version.
TEST("libstdc++ of an SDK leaves the architecture directory to Clang") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  const std::string clangHeaders =
      Installation::fakeClangBin("23.1.5") + "/../lib/clang/23/include";

  for (const char *name : {"MacOSX10.6.sdk", "MacOSX10.13.sdk"}) {
    const std::string sdk = Installation::dataSDK(name);
    const std::string base = sdk + "/usr/include/c++/4.2.1";

    for (const char *arch : {"x86_64", "i386"}) {
      ut::Context context(std::string(name) + " " + arch);
      const Run run = inst.run("o64-clang++-stdc++",
                               {"-isysroot", sdk, "-arch", arch,
                                "-mmacosx-version-min=10.6", "-c", "a.cpp"});
      checkSucceeded(run);
      CHECK_EQ(run.allArgsAfter("-isystem"),
               StringVector({base, base + "/backward", clangHeaders}));
    }
  }
}

//
// Options of the user that turn off the libraries
//

// With -nostdlib, --no-standard-libraries and -nodefaultlibs, Clang 23.1.5
// and GCC 16.1.0 link none of their libraries, with -nostdlib++ only the
// C++ library. Clang 6.0.1 to 23.1.5 apply them after -Xarch_<arch> to that
// slice only (measured with -###).

namespace {

const char *const NoDefaultLibsOptions[] = {"-nostdlib",
                                            "--no-standard-libraries",
                                            "-nodefaultlibs"};

// True if one of the arguments contains part.
bool hasArgWith(const StringVector &args, const std::string &part) {
  for (const std::string &arg : args) {
    if (arg.find(part) != std::string::npos)
      return true;
  }
  return false;
}

} // unnamed namespace

TEST("clang++-gstdc++ links no libraries for -nostdlib and -nodefaultlibs") {
  Installation inst;
  inst.installGCCLibstdcxx("16.1.0");

  for (const char *option : NoDefaultLibsOptions) {
    ut::Context context(option);
    const Run run = inst.run("o64-clang++-gstdc++", {"a.o", option});
    checkSucceeded(run);
    CHECK_EQ(run.args.back(), option);
    CHECK(run.has("-femulated-tls"));
    CHECK(!hasArgWith(run.args, "/lib/lib"));
    CHECK(!run.has("-lc"));

    const Run shared = inst.run("o64-clang++-gstdc++", {option, "a.o"},
                                {"OSXCROSS_GCC_NO_STATIC_RUNTIME=1"});
    checkSucceeded(shared);
    CHECK_EQ(shared.allArgsAfter("-l"), StringVector());
    CHECK(!shared.has("-lc"));
  }
}

TEST("clang++-gstdc++ keeps libgcc and libc for -nostdlib++") {
  Installation inst;
  inst.installGCCLibstdcxx("16.1.0");
  const std::string base = inst.binDir() + "/../x86_64-apple-darwin27.3";
  const std::string gcc = inst.binDir() +
                          "/../lib/gcc/x86_64-apple-darwin27.3/16.1.0";

  const Run run = inst.run("o64-clang++-gstdc++", {"a.o", "-nostdlib++"});
  checkSucceeded(run);
  CHECK_EQ(run.args.back(), "-nostdlib++");
  CHECK(!run.has(base + "/lib/libstdc++.a"));
  CHECK(!run.has(base + "/lib/libsupc++.a"));
  CHECK(run.has(gcc + "/libgcc.a"));
  CHECK(run.has(gcc + "/libgcc_eh.a"));
  CHECK(run.has("-lc"));

  const Run shared = inst.run("o64-clang++-gstdc++", {"a.o", "-nostdlib++"},
                              {"OSXCROSS_GCC_NO_STATIC_RUNTIME=1"});
  checkSucceeded(shared);
  CHECK_EQ(shared.allArgsAfter("-l"), StringVector({"gcc", "gcc_eh"}));
  CHECK(shared.has("-lc"));
}

TEST("-nostdlib turns off the libraries of each architecture") {
  Installation inst;
  inst.installGCCLibstdcxx("16.1.0");

  for (const char *option : NoDefaultLibsOptions) {
    ut::Context context(option);
    const Run run = inst.run(ClangXX, {"-arch", "x86_64", "-arch", "arm64",
                                       "-Xarch_x86_64",
                                       "-stdlib=gcc-libstdc++", "a.o",
                                       option},
                             {"OSXCROSS_NO_EXTENSION_WARNINGS=1"});
    checkSucceeded(run);
    CHECK_EQ(run.args.back(), option);
    const StringVector x86Args = xarchArgs(run, "x86_64");
    CHECK(!x86Args.empty());
    CHECK(!hasArgWith(x86Args, "/lib/lib"));
    CHECK(!hasArgWith(x86Args, "-Wl,-l"));
    CHECK(!hasArgWith(xarchArgs(run, "arm64"), "-Wl,"));
  }
}

TEST("-Xarch_<arch> -nostdlib turns off the libraries of one architecture") {
  Installation inst;
  inst.installGCCLibstdcxx("16.1.0");
  const std::string root = inst.binDir() + "/..";

  for (const char *option : NoDefaultLibsOptions) {
    ut::Context context(option);
    const Run run = inst.run("o64-clang++-gstdc++",
                             {"-arch", "x86_64", "-arch", "arm64",
                              "a.o", "-Xarch_arm64", option});
    checkSucceeded(run);
    REQUIRE(run.args.size() >= 2);
    CHECK_EQ(run.args[run.args.size() - 2], "-Xarch_arm64");
    CHECK_EQ(run.args.back(), option);
    CHECK(!hasArgWith(xarchArgs(run, "arm64"), "/lib/lib"));
    CHECK(!hasArgWith(xarchArgs(run, "arm64"), "-Wl,-l"));
    CHECK(hasArgWith(xarchArgs(run, "x86_64"),
                     root + "/x86_64-apple-darwin27.3/lib/libstdc++.a"));
    CHECK(hasArgWith(xarchArgs(run, "x86_64"), "-Wl,-lc"));
  }

  const Run cxx = inst.run("o64-clang++-gstdc++",
                           {"-arch", "x86_64", "-arch", "arm64",
                            "-Xarch_x86_64", "-nostdlib++", "a.o"});
  checkSucceeded(cxx);
  const StringVector x86Args = xarchArgs(cxx, "x86_64");
  CHECK(!hasArgWith(x86Args, "/libstdc++.a"));
  CHECK(!hasArgWith(x86Args, "/libsupc++.a"));
  CHECK(hasArgWith(x86Args, "/libgcc.a"));
  CHECK(hasArgWith(x86Args, "-Wl,-lc"));
  CHECK(hasArgWith(xarchArgs(cxx, "arm64"), "/libstdc++.a"));

  // An architecture that is not built changes nothing.
  const Run other = inst.run("o64-clang++-gstdc++",
                             {"-Xarch_arm64", "-nostdlib", "a.o"});
  checkSucceeded(other);
  CHECK(hasArgWith(other.args, "/libstdc++.a"));
  CHECK(other.has("-lc"));
}

//
// The default C++ library of Clang
//

namespace {

// The C++ library of a clang++ call with an SDK and a deployment target.
struct DefaultLibrary {
  const char *sdk;
  const char *deploymentTarget;
  const char *stdlib;     // the option that the wrapper passes
  const char *headersDir; // below usr/include/c++ of the SDK
};

} // unnamed namespace

// libc++ is the default if the SDK has it and either the deployment target is
// 10.9 or later or the SDK is 10.14 or later, which has no libstdc++.
TEST("the default C++ library depends on the SDK and the deployment target") {
  const DefaultLibrary rows[] = {
    {"MacOSX10.13.sdk", "10.9", "-stdlib=libc++", "v1"},
    {"MacOSX10.13.sdk", "10.8", "-stdlib=libstdc++", "4.2.1"},
    {"MacOSX10.13.sdk", "10.12", "-stdlib=libc++", "v1"},
    {"MacOSX10.14.sdk", "10.8", "-stdlib=libc++", "v1"},
    {"MacOSX10.14.sdk", "10.9", "-stdlib=libc++", "v1"},
  };

  Installation inst;

  for (const DefaultLibrary &row : rows) {
    ut::Context context(std::string(row.sdk) + " with " +
                        row.deploymentTarget);
    const std::string sdk = Installation::dataSDK(row.sdk);
    const Run run = inst.run(ClangXX,
                             {"-isysroot", sdk,
                              std::string("-mmacosx-version-min=") +
                                  row.deploymentTarget,
                              "-c", "a.cpp"});
    checkSucceeded(run);
    CHECK(run.has(row.stdlib));
    CHECK_EQ(run.firstArgAfter("-isystem"),
             sdk + "/usr/include/c++/" + row.headersDir);
  }
}

TEST("libstdc++ is the default of a build with deployment target 10.6") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  const std::string clangXX = inst.toolName("x86_64", "clang++");

  const Run plain = inst.run(clangXX, {"-c", "a.cpp"});
  checkSucceeded(plain);
  CHECK(plain.has("-stdlib=libstdc++"));
  CHECK_EQ(deploymentTarget(plain), tools::toolchain::OSVersion(10, 6));

  // libc++ needs 10.7, which is what the wrapper chooses for it.
  const Run libcxx = inst.run(inst.toolName("x86_64", "clang++-libc++"),
                              {"-c", "a.cpp"});
  checkSucceeded(libcxx);
  CHECK(libcxx.has("-stdlib=libc++"));
  CHECK_EQ(deploymentTarget(libcxx), tools::toolchain::OSVersion(10, 7));
  CHECK_EQ(libcxx.diagnostics, "");
}

// clang compiles C++ as well, so the check for the deployment target applies
// to it, even for a C compile.
TEST("-stdlib=libc++ with a C compile and deployment target 10.6") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  const std::string clang = inst.toolName("x86_64", "clang");
  checkFailed(inst.run(clang, {"-stdlib=libc++", "-mmacosx-version-min=10.6",
                               "-c", "a.c"}),
              "libc++ requires '-mmacosx-version-min=10.7' (or later)");

  const Run run = inst.run(clang, {"-stdlib=libc++", "-c", "a.c"});
  checkSucceeded(run);
  CHECK(run.has("-stdlib=libc++"));
}

TEST("GCC takes the libstdc++ extensions like its own") {
  Installation inst;
  inst.installFakeGCC();
  const Run plain = inst.run(GccXX, {"-c", "a.cpp"});
  checkSucceeded(plain);
  CHECK_EQ(plain.diagnostics, "");

  struct Case {
    const char *tool;
    StringVector args;
    const char *diagnostics;
  };

  // Only -stdlib=gcc-libstdc++ is an extension that the wrapper warns about.
  const Case cases[] = {
    {"x86_64-apple-darwin27.3-g++", {"-stdlib=gcc-libstdc++"},
     "osxcross: warning: '-stdlib=' is an osxcross extension\n"
     "osxcross: info: you can silence this warning via "
     "'OSXCROSS_NO_EXTENSION_WARNINGS=1' (env)\n"},
    {"x86_64-apple-darwin27.3-g++", {"-foc-use-gcc-libstdc++"}, ""},
    {"x86_64-apple-darwin27.3-g++-gstdc++", {}, ""},
  };

  for (const Case &c : cases) {
    ut::Context context(std::string(c.tool) + " " +
                        (c.args.empty() ? "" : c.args[0]));
    StringVector args = c.args;
    args.push_back("-c");
    args.push_back("a.cpp");
    const Run run = inst.run(c.tool, args);
    checkSucceeded(run);
    CHECK_EQ(run.args, plain.args);
    CHECK_EQ(run.diagnostics, c.diagnostics);
  }
}

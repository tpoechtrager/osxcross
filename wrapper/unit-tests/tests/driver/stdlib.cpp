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

TEST("clang++-gstdc++ uses the first of several architectures") {
  Installation inst;
  inst.installGCCLibstdcxx();
  const Run two = inst.run("o64-clang++-gstdc++", {"-arch", "x86_64", "-arch",
                                                  "arm64", "-c", "a.cpp"});
  checkSucceeded(two);
  CHECK_EQ(two.allArgsAfter("-arch"), (StringVector{"x86_64"}));
  CHECK_CONTAINS(two.diagnostics,
                 "the libstdc++ of ./build_gcc.sh supports one architecture "
                 "only; using 'x86_64'");
  CHECK_CONTAINS(two.firstArgAfter("-isystem"),
                 "/x86_64-apple-darwin27.3/include/c++/16.1.0");
  const Run arm = inst.run("oa64-clang++-gstdc++", {"-c", "a.cpp"});
  checkSucceeded(arm);
  CHECK_CONTAINS(arm.firstArgAfter("-isystem"),
                 "/aarch64-apple-darwin27.3/include/c++/16.1.0");
}

TEST("clang++-gstdc++ for i386 uses the x86_64 installation") {
  // i386 is a multilib of the x86_64 GCC of build_gcc.sh.
  Installation inst(Flavor::STABLE_SDK_10_13);
  inst.linkSDK("MacOSX10.13.sdk");
  inst.installGCCLibstdcxx();
  const Run run = inst.run("o32-clang++-gstdc++",
                           {"-isysroot", inst.sdkPath("MacOSX10.13.sdk"),
                            "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK_EQ(run.argAfter("-arch"), "i386");
  const StringVector headers = run.allArgsAfter("-isystem");
  REQUIRE(!headers.empty());
  CHECK_EQ(headers[0], inst.binDir() +
                           "/../x86_64-apple-darwin17/include/c++/16.1.0");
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

TEST("-foc-use-gcc-libstdc++ wins over the name -libc++") {
  Installation inst;
  inst.installGCCLibstdcxx();
  const Run run = inst.run("x86_64-apple-darwin27.3-clang++-libc++",
                           {"-foc-use-gcc-libstdc++", "-arch", "x86_64",
                            "-arch", "arm64", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK(run.has("-stdlib=libstdc++"));
  CHECK(run.has("-femulated-tls"));
  CHECK_EQ(run.allArgsAfter("-arch"), (StringVector{"x86_64"}));
  CHECK_CONTAINS(run.diagnostics, "supports one architecture only");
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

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


// GCC as the compiler: the driver that the wrapper starts, the
// architectures, and the libraries that it links.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/driver/compiler.h"
#include "tools/toolchain.h"

using namespace harness;
using tools::toolchain::OSVersion;

TEST("GCC is started as the driver of the installation") {
  Installation inst;
  inst.installFakeGCC();
  const Run run = inst.run(GccXX, {"-c", "a.cpp"});
  checkSucceeded(run);
  CHECK_EQ(run.compiler,
           inst.binDir() + "/x86_64-apple-darwin27.3-base-g++");
  CHECK_EQ(run.argv0, "x86_64-apple-darwin27.3-g++");
  CHECK_EQ(run.argAfter("-isysroot"), inst.sdkPath());
  CHECK(run.has("-m64"));
  CHECK(!run.has("-arch"));
  CHECK(!run.has("-target"));
  CHECK_EQ(deploymentTarget(run), OSVersion(12, 0));
}

TEST("GCC for arm64 needs no -m64") {
  Installation inst;
  inst.installFakeGCC();
  const Run run = inst.run("arm64-apple-darwin27.3-gcc", {"-c", "a.c"});
  checkSucceeded(run);
  CHECK(!run.has("-m64"));
  CHECK(!run.has("-m32"));
  CHECK_EQ(run.argv0, "arm64-apple-darwin27.3-gcc");
  CHECK_EQ(run.compiler, inst.binDir() + "/arm64-apple-darwin27.3-base-gcc");
}

TEST("GCC does not know all the architectures") {
  Installation inst;
  inst.installFakeGCC();
  checkFailed(inst.run("arm64e-apple-darwin27.3-gcc", {"-c", "a.c"}),
              "architecture 'arm64e' is not supported!");
}

// SDK 14.5 has arm64, but its GCC is built for x86_64 only (see the
// Makefile), so there is no arm64-apple-darwin23.5-base-gcc to run.
TEST("GCC takes only the architectures it was built for") {
  Installation inst(Flavor::STABLE_SDK_14_5);
  inst.installFakeGCC();

  checkFailed(inst.run("o64-gcc", {"-arch", "arm64", "-c", "a.c"}),
              "architecture 'arm64' is not supported!");
  checkFailed(inst.run("oa64-gcc", {"-c", "a.c"}),
              "architecture 'arm64' is not supported!");
  // Neither the SDK nor GCC has i386.
  checkFailed(inst.run("o64-gcc", {"-m32", "-c", "a.c"}),
              "architecture 'i386' is not supported!");

  const Run run = inst.run("o64-gcc", {"-arch", "x86_64", "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.argv0, "x86_64-apple-darwin23.5-gcc");
}

// GCC builds for one architecture, so the last -arch, -m32 or -m64 counts.
TEST("GCC takes the last -arch, -m32 or -m64") {
  Installation inst;
  inst.installFakeGCC();
  const std::string x86 = inst.binDir() + "/x86_64-apple-darwin27.3-base-gcc";
  const std::string arm = inst.binDir() + "/arm64-apple-darwin27.3-base-gcc";

  const Run toX86 = inst.run(Gcc, {"-arch", "arm64", "-arch", "x86_64", "-c",
                                   "a.c"});
  checkSucceeded(toX86);
  CHECK_EQ(toX86.compiler, x86);
  CHECK(toX86.has("-m64"));

  const Run toArm = inst.run(Gcc, {"-arch", "x86_64", "-arch", "arm64", "-c",
                                   "a.c"});
  checkSucceeded(toArm);
  CHECK_EQ(toArm.compiler, arm);
  CHECK(!toArm.has("-m64"));
  CHECK(!toArm.has("-arch"));

  // An architecture given again counts where it is given last.
  const Run again = inst.run(Gcc, {"-arch", "x86_64", "-arch", "arm64",
                                   "-arch", "x86_64", "-c", "a.c"});
  checkSucceeded(again);
  CHECK_EQ(again.compiler, x86);

  // It warns about each of them.
  CHECK_CONTAINS(toX86.diagnostics, "gcc can compile for one architecture "
                                    "only: using the last '-arch x86_64'");
  CHECK_EQ(toX86.diagnosticLines(), 1);
  CHECK_CONTAINS(toArm.diagnostics, "using the last '-arch arm64'");
  CHECK_CONTAINS(again.diagnostics, "using the last '-arch x86_64'");

  const Run m64First = inst.run(Gcc, {"-m64", "-arch", "arm64", "-c", "a.c"});
  checkSucceeded(m64First);
  CHECK_EQ(m64First.compiler, arm);

  // -arch beats -m64.
  const Run m64Last = inst.run(Gcc, {"-arch", "arm64", "-m64", "-c", "a.c"});
  checkSucceeded(m64Last);
  CHECK_EQ(m64Last.compiler, arm);
  CHECK(!m64Last.has("-m64"));
  CHECK_EQ(m64Last.diagnostics, "");
}

TEST("GCC: the same -arch twice gives no warning") {
  Installation inst;
  inst.installFakeGCC();

  for (const StringVector &args :
       {StringVector{"-arch", "arm64", "-arch", "arm64"},
        StringVector{"-arch", "x86_64", "-arch", "x86_64", "-m64"}}) {
    StringVector all = args;
    all.insert(all.end(), {"-c", "a.c"});
    const Run run = inst.run(GccXX, all);
    checkSucceeded(run);
    CHECK_EQ(run.diagnostics, "");
  }
}

TEST("GCC: several -arch and -m32 give both warnings") {
  Installation inst;
  inst.installFakeGCC();
  const Run run = inst.run(Gcc, {"-arch", "arm64", "-arch", "x86_64", "-m32",
                                 "-c", "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.compiler, inst.binDir() + "/x86_64-apple-darwin27.3-base-gcc");
  CHECK_CONTAINS(run.diagnostics, "using the last '-arch x86_64'");
  CHECK_CONTAINS(run.diagnostics,
                 "'-m32' conflicts with '-arch x86_64' ('-m32' ignored)");
  CHECK_EQ(run.diagnosticLines(), 2);
}

TEST("GCC: -m32 and -m64 change the architecture without -arch") {
  Installation inst;
  inst.installFakeGCC();
  const std::string x86 = inst.binDir() + "/x86_64-apple-darwin27.3-base-gcc";
  const std::string arm = inst.binDir() + "/arm64-apple-darwin27.3-base-gcc";

  const Run x86m64 = inst.run(Gcc, {"-m64", "-c", "a.c"});
  checkSucceeded(x86m64);
  CHECK_EQ(x86m64.compiler, x86);
  CHECK_EQ(x86m64.count("-m64"), 1);
  CHECK_EQ(x86m64.diagnostics, "");

  // GCC for arm64 has no -m64; the wrapper accepts it as Clang does, as an
  // extension, and does not pass it on.
  for (const char *name : {"oa64-gcc", "arm64-apple-darwin27.3-gcc"}) {
    const Run armM64 = inst.run(name, {"-m64", "-c", "a.c"});
    checkSucceeded(armM64);
    CHECK_EQ(armM64.compiler, arm);
    CHECK(!armM64.has("-m64"));
    CHECK(!armM64.has("-m32"));
    CHECK_CONTAINS(armM64.diagnostics,
                   "'-m64' for 'arm64' is an osxcross extension");
  }

  const Run quiet = inst.run("oa64-gcc", {"-m64", "-c", "a.c"},
                             {"OSXCROSS_NO_EXTENSION_WARNINGS=1"});
  checkSucceeded(quiet);
  CHECK_EQ(quiet.compiler, arm);
  CHECK_EQ(quiet.diagnostics, "");

  for (const StringVector &args :
       {StringVector{"-m32"}, StringVector{"-m64", "-m32"}}) {
    StringVector all = args;
    all.insert(all.end(), {"-c", "a.c"});
    const Run armM32 = inst.run("oa64-gcc", all);
    checkFailed(armM32, "'-m32' is not supported for 'arm64': macOS has no "
                        "32-bit ARM");
    CHECK_EQ(armM32.diagnosticLines(), 1);
  }
}

TEST("GCC: -m32 gives i386, the last of -m32 and -m64 counts") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  inst.linkSDK("MacOSX10.13.sdk");
  inst.installFakeGCC();
  const std::string sdk = inst.sdkPath("MacOSX10.13.sdk");

  const Run to32 = inst.run("o64-gcc", {"-m64", "-m32", "-isysroot", sdk,
                                        "-c", "a.c"});
  checkSucceeded(to32);
  CHECK_EQ(to32.count("-m32"), 1);
  CHECK(!to32.has("-m64"));
  CHECK_EQ(to32.argv0, "i386-apple-darwin17-gcc");

  const Run to64 = inst.run("o64-gcc", {"-m32", "-m64", "-isysroot", sdk,
                                        "-c", "a.c"});
  checkSucceeded(to64);
  CHECK_EQ(to64.count("-m64"), 1);
  CHECK(!to64.has("-m32"));

  const Run from32 = inst.run("o32-gcc", {"-m64", "-isysroot", sdk, "-c",
                                          "a.c"});
  checkSucceeded(from32);
  CHECK_EQ(from32.count("-m64"), 1);
}

TEST("GCC: -arch beats -m32 and -m64 and warns about a conflict") {
  Installation inst;
  inst.installFakeGCC();
  const std::string x86 = inst.binDir() + "/x86_64-apple-darwin27.3-base-gcc";
  const std::string arm = inst.binDir() + "/arm64-apple-darwin27.3-base-gcc";

  const struct {
    StringVector args;
    std::string compiler;
    const char *warning; // nullptr: none
  } cases[] = {
    {{"-arch", "x86_64", "-m32"}, x86,
     "'-m32' conflicts with '-arch x86_64' ('-m32' ignored)"},
    {{"-m32", "-arch", "x86_64"}, x86,
     "'-m32' conflicts with '-arch x86_64' ('-m32' ignored)"},
    {{"-arch", "arm64", "-m32"}, arm,
     "'-m32' conflicts with '-arch arm64' ('-m32' ignored)"},
    {{"-arch", "x86_64", "-m64"}, x86, nullptr},
    {{"-arch", "arm64", "-m64"}, arm, nullptr},
    {{"-m64", "-arch", "arm64"}, arm, nullptr},
  };

  for (const auto &c : cases) {
    StringVector args = c.args;
    args.insert(args.end(), {"-c", "a.c"});
    const Run run = inst.run(Gcc, args);
    checkSucceeded(run);
    CHECK_EQ(run.compiler, c.compiler);
    CHECK(!run.has("-m32"));
    CHECK_EQ(run.has("-m64"), c.compiler == x86);

    if (c.warning) {
      CHECK_CONTAINS(run.diagnostics, c.warning);
      CHECK_EQ(run.diagnosticLines(), 1);
    } else {
      CHECK_EQ(run.diagnostics, "");
    }
  }
}

TEST("GCC with libc++ links its libraries") {
  Installation inst;
  inst.installFakeGCC();
  const Run run = inst.run("o64-g++-libc++", {"a.o", "-o", "a.out"});
  checkSucceeded(run);
  CHECK(run.has("-nostdinc++"));
  CHECK(run.has("-lc++"));
  CHECK(run.has("-isystem"));
  CHECK_EQ(run.argAfter("-isystem"), inst.sdkPath() + "/usr/include/c++/v1");
}

TEST("GCC links its own libraries statically") {
  Installation inst;
  inst.installFakeGCC();
  const Run run = inst.run(GccXX, {"a.o", "-o", "a.out"});
  checkSucceeded(run);
  CHECK(run.has("-static-libgcc"));
  CHECK(run.has("-static-libstdc++"));

  const Run shared = inst.run(GccXX, {"a.o", "-o", "a.out"},
                              {"OSXCROSS_GCC_NO_STATIC_RUNTIME=1"});
  CHECK(!shared.has("-static-libgcc"));
  CHECK(!shared.has("-static-libstdc++"));
}

TEST("GCC compiling a header gets neither a static runtime nor a linker "
     "option") {
  Installation inst(Flavor::STABLE_SDK_27_3);
  inst.installFakeGCC();
  const Run run = inst.run(GccXX, {"-x", "c++-header", "a.hpp"});
  checkSucceeded(run);
  CHECK(!run.has("-static-libgcc"));
  CHECK(!run.has("-static-libstdc++"));
  CHECK(!run.has("-Wl,-no_compact_unwind"));

  // A link with the same compiler gets them.
  const Run link = inst.run(GccXX, {"a.o", "-o", "a.out"});
  CHECK(link.has("-static-libgcc"));
  CHECK(link.has("-Wl,-no_compact_unwind"));
}

TEST("GCC for C links its runtime statically, too") {
  Installation inst;
  inst.installFakeGCC();
  const Run run = inst.run(Gcc, {"a.o", "-o", "a.out"});
  checkSucceeded(run);
  CHECK(run.has("-static-libgcc"));
  CHECK(run.has("-static-libstdc++"));
}

TEST("GCC ignores -foc-compiler-path") {
  Installation inst;
  inst.installFakeGCC();
  const Run run = inst.run(Gcc, {"-foc-compiler-path=/somewhere/bin", "-c",
                                 "a.c"});
  checkSucceeded(run);
  CHECK_EQ(run.compiler, inst.binDir() + "/x86_64-apple-darwin27.3-base-gcc");
  CHECK(!run.hasPrefix("-foc-compiler-path"));
}

TEST("GCC of the stable flavor keeps compact unwind info out") {
  Installation stable(Flavor::STABLE_SDK_27_3);
  stable.installFakeGCC();
  const Run run = stable.run(GccXX, {"a.o", "-o", "a.out"});
  checkSucceeded(run);
  CHECK(run.has("-Wl,-no_compact_unwind"));

  Installation llvm(Flavor::LLVM_SDK_27_3);
  llvm.installFakeGCC();
  const Run other = llvm.run(GccXX, {"a.o", "-o", "a.out"});
  checkSucceeded(other);
  CHECK(!other.has("-Wl,-no_compact_unwind"));
}

TEST("a call of GCC without arguments passes no options") {
  // The compiler does not get the wrapper's options without a command line
  // of the user, for the check of the version by autoconf (issue 135).
  Installation inst;
  inst.installFakeGCC();
  const Run bare = inst.run(GccXX, StringVector());
  checkSucceeded(bare);
  CHECK_EQ(bare.args.size(), 0);

  const Run version = inst.run(GccXX, {"-v"});
  checkSucceeded(version);
  CHECK_EQ(version.args, (StringVector{"-v"}));

  const Run more = inst.run(GccXX, {"-v", "-c", "a.c"});
  CHECK(more.has("-isysroot"));
}

TEST("-stdlib= with GCC is an extension") {
  Installation inst;
  inst.installFakeGCC();
  const Run run = inst.run("o64-g++", {"-stdlib=libc++", "-c", "a.cpp"});
  checkSucceeded(run);
  CHECK_CONTAINS(run.diagnostics, "'-stdlib=' is an osxcross extension");
  CHECK_CONTAINS(run.diagnostics, "OSXCROSS_NO_EXTENSION_WARNINGS");
  CHECK(run.has("-lc++"));

  const Run quiet = inst.run("o64-g++", {"-stdlib=libc++", "-c", "a.cpp"},
                             {"OSXCROSS_NO_EXTENSION_WARNINGS=1"});
  checkSucceeded(quiet);
  CHECK_EQ(quiet.diagnostics, "");
}

TEST("GCC i386 uses -m32 and rejects x86_64h") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  inst.linkSDK("MacOSX10.13.sdk");
  inst.installFakeGCC();

  const auto i386 =
      inst.run(inst.toolName("x86_64", "gcc"),
               {"-m32", "-isysroot", inst.sdkPath("MacOSX10.13.sdk"), "-c",
                "a.c"});
  checkSucceeded(i386);
  CHECK_EQ(i386.count("-m32"), 1);
  CHECK(!i386.has("-m64"));

  checkFailed(inst.run("o64h-gcc", {"-c", "a.c"}),
              "architecture 'x86_64h' is not supported!");
}

TEST("GCC linking against libc++ on SDK 10.13 needs libgcc_s") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  inst.linkSDK("MacOSX10.13.sdk");
  inst.installFakeGCC();

  const Run run = inst.run("o64-g++-libc++",
                            {"-isysroot", inst.sdkPath("MacOSX10.13.sdk"),
                             "a.o", "-o", "a.out"});
  checkSucceeded(run);
  CHECK(run.has("-lc++"));
  CHECK(run.has("-lgcc_s.10.5"));

  // SDK 10.14 and later do not have libgcc_s.10.5.
  Installation current;
  current.installFakeGCC();
  const Run newer = current.run("o64-g++-libc++", {"a.o", "-o", "a.out"});
  checkSucceeded(newer);
  CHECK(newer.has("-lc++"));
  CHECK(!newer.has("-lgcc_s.10.5"));
}

TEST("-arch i686 and --target=i686 with GCC build for i386") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  inst.installFakeGCC();
  const std::string tool = inst.toolName("x86_64", "gcc");

  const Run arch = inst.run(tool, {"-arch", "i686", "-c", "a.c"});
  checkSucceeded(arch);
  CHECK(arch.has("-m32"));
  CHECK_EQ(arch.argv0, "i386-apple-darwin17-gcc");

  const Run target = inst.run(tool, {"--target=i686-apple-darwin17", "-c",
                                     "a.c"});
  checkSucceeded(target);
  CHECK(target.has("-m32"));
  CHECK_EQ(target.argv0, "i386-apple-darwin17-gcc");
}

TEST("GCC with one architecture in -arch gets no warning") {
  Installation inst;
  inst.installFakeGCC();
  const Run once = inst.run("x86_64-apple-darwin27.3-g++",
                            {"-arch", "arm64", "-c", "a.cpp"});
  checkSucceeded(once);
  CHECK_EQ(linesWith(once, "-arch"), 0);

  const Run same = inst.run("x86_64-apple-darwin27.3-g++",
                            {"-arch", "arm64", "-arch", "arm64", "-c",
                             "a.cpp"});
  checkSucceeded(same);
  CHECK_EQ(linesWith(same, "-arch"), 0);
}

// libemutls_w.a of a GCC installed by ./build_gcc.sh, which has it since 12.
static void addEmutls(const Installation &inst, const std::string &version) {
  REQUIRE(ut::writeFile(inst.root() + "/lib/gcc/x86_64-apple-darwin27.3/" +
                            version + "/libemutls_w.a",
                        ""));
}

TEST("GCC 12 with libc++ links libemutls_w and libgcc") {
  Installation inst;
  inst.installFakeGCC("12.4.0");
  addEmutls(inst, "12.4.0");
  const Run run = inst.run("x86_64-apple-darwin27.3-g++-libc++",
                           {"a.o", "-o", "a.out"});
  checkSucceeded(run);
  CHECK(run.has("-nodefaultlibs"));
  CHECK(run.orderOf("-lc++", "-lemutls_w"));
  CHECK(run.orderOf("-lemutls_w", "-lgcc"));
}

TEST("GCC before 12 with libc++ links libgcc only") {
  Installation inst;
  inst.installFakeGCC("11.5.0");
  const Run run = inst.run("x86_64-apple-darwin27.3-g++-libc++",
                           {"a.o", "-o", "a.out"});
  checkSucceeded(run);
  CHECK(run.orderOf("-lc++", "-lgcc"));
  CHECK(!run.has("-lemutls_w"));
  // It has an unwinder of its own, which libc++ does not use.
  CHECK(!run.has("-lgcc_eh"));
}

TEST("GCC 12 with libc++ links no libgcc for a header") {
  Installation inst;
  inst.installFakeGCC("12.4.0");
  addEmutls(inst, "12.4.0");
  const Run run = inst.run("x86_64-apple-darwin27.3-g++-libc++",
                           {"-x", "c++-header", "a.hpp"});
  checkSucceeded(run);
  CHECK(!run.has("-lgcc"));
  CHECK(!run.has("-lemutls_w"));
}

TEST("GCC 13 and later with libc++ add no libgcc option") {
  Installation inst;
  inst.installFakeGCC("13.1.0");
  addEmutls(inst, "13.1.0");
  const Run run = inst.run("x86_64-apple-darwin27.3-g++-libc++",
                           {"a.o", "-o", "a.out"});
  checkSucceeded(run);
  // -nostdlib++ leaves out libstdc++ only, so libgcc stays.
  CHECK(run.has("-nostdlib++"));
  CHECK(!run.has("-nodefaultlibs"));
  CHECK(!run.has("-lgcc"));
  CHECK(!run.has("-lemutls_w"));
}

// GCC 16.1.0 links none of its libraries with -nostdlib,
// --no-standard-libraries and -nodefaultlibs, and leaves out only the C++
// library with -nostdlib++ (measured with -###).
TEST("GCC with libc++ links no libraries for -nostdlib and -nodefaultlibs") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  inst.linkSDK("MacOSX10.13.sdk");
  inst.installFakeGCC("12.4.0");
  REQUIRE(ut::writeFile(inst.root() + "/lib/gcc/x86_64-apple-darwin17/"
                                      "12.4.0/libemutls_w.a",
                        ""));
  const std::string sdk = inst.sdkPath("MacOSX10.13.sdk");

  const Run plain = inst.run("o64-g++-libc++",
                             {"-isysroot", sdk, "a.o", "-o", "a.out"});
  checkSucceeded(plain);
  CHECK(plain.has("-lemutls_w"));
  CHECK(plain.has("-lgcc_s.10.5"));

  for (const char *option :
       {"-nostdlib", "--no-standard-libraries", "-nodefaultlibs"}) {
    ut::Context context(option);
    const Run run = inst.run("o64-g++-libc++",
                             {"-isysroot", sdk, "a.o", option});
    checkSucceeded(run);
    CHECK_EQ(run.args.back(), option);

    for (const char *lib :
         {"-lc", "-lc++", "-lemutls_w", "-lgcc", "-lgcc_s.10.5"})
      CHECK(!run.has(lib));
  }
}

TEST("GCC with libc++ keeps libgcc for -nostdlib++") {
  Installation inst(Flavor::STABLE_SDK_10_13);
  inst.linkSDK("MacOSX10.13.sdk");
  inst.installFakeGCC("13.1.0");
  const Run run = inst.run("o64-g++-libc++",
                           {"-isysroot", inst.sdkPath("MacOSX10.13.sdk"),
                            "-nostdlib++", "a.o", "-o", "a.out"});
  checkSucceeded(run);
  CHECK(!run.has("-lc++"));
  CHECK(run.has("-lgcc_s.10.5"));

  // Before GCC 13, the wrapper puts back libc and libgcc itself.
  Installation gcc12;
  gcc12.installFakeGCC("12.4.0");
  addEmutls(gcc12, "12.4.0");
  const Run old = gcc12.run("x86_64-apple-darwin27.3-g++-libc++",
                            {"-nostdlib++", "a.o", "-o", "a.out"});
  checkSucceeded(old);
  CHECK(!old.has("-lc++"));
  CHECK(old.has("-lc"));
  CHECK(old.orderOf("-lemutls_w", "-lgcc"));
}

TEST("GCC takes its version from the installation") {
  // The directory name decides, not what the driver says.
  Installation inst;
  inst.installFakeGCC("12.4.0");
  inst.installGCCLibstdcxx("13");
  const Run run = inst.run("o64-g++-libc++", {"a.o", "-o", "a.out"});
  checkSucceeded(run);
  CHECK(run.has("-nostdlib++"));
}

// GCC 13 is the first with -nostdlib++; the boundary is the major version.
TEST("GCC 12.5 and 13.0 with libc++ differ in -nostdlib++") {
  for (const char *version : {"12.5.0", "13.0.0"}) {
    ut::Context context(version);
    Installation inst;
    inst.installFakeGCC(version);
    const Run run = inst.run("o64-g++-libc++", {"a.o", "-o", "a.out"});
    checkSucceeded(run);
    CHECK_EQ(run.has("-nostdlib++"), std::string(version) == "13.0.0");
    CHECK_EQ(run.has("-nodefaultlibs"), std::string(version) == "12.5.0");
  }
}

TEST("GCC with an unknown version and libc++ has -nodefaultlibs") {
  Installation inst;
  inst.installFakeGCC("unknown");
  const Run run = inst.run("o64-g++-libc++", {"a.o", "-o", "a.out"});
  checkSucceeded(run);
  CHECK(!run.has("-nostdlib++"));
  CHECK(run.has("-nodefaultlibs"));
}

TEST("GCC with libc++ compiles a header without libraries") {
  Installation inst;
  inst.installFakeGCC("16.2.0");
  const Run run = inst.run("o64-g++-libc++", {"-x", "c++-header", "a.h"});
  checkSucceeded(run);
  CHECK(!run.has("-lc++"));
  CHECK(!run.has("-lc"));
}

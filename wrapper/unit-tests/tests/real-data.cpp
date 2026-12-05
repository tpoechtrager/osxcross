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

// Tests with real data, which only run if the data are there; otherwise
// each test counts as skipped.
//
//   OSXCROSS_TEST_TARBALLS=<dir>   a directory with SDK tarballs, MacOSX*.tar.*
//                                  (Apple's SDKs and the Open SDK).
//       The metadata of each SDK (SDKSettings.* and SystemVersion.plist)
//       is extracted into a temporary directory and compared with what
//       Python's json and plistlib read from it, if Python is installed.
//       Nothing of an SDK is kept.
//   OSXCROSS_TEST_CLANG=<bindir>   the bin directory of a real Clang. The
//       wrapper's command line and response files are tested with this Clang.

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include <unistd.h>

#include "framework/harness.h"
#include "framework/test.h"
#include "tools/toolchain.h"
#include "tools/tools.h"

using namespace harness;

namespace {

// The value of an environment variable of the caller; empty if it is not
// set. main() keeps the variables of the tests.
std::string testVariable(const char *name) {
  const char *value = getenv(name);
  return value ? value : "";
}

// What Python reads from the metadata of an SDK: lines "key=value", with
// the Version of SDKSettings.json (or SDKSettings.plist) first.
const char *const Reference =
    "import json, os, plistlib, sys\n"
    "d = sys.argv[1]\n"
    "version = None\n"
    "try:\n"
    "    with open(d + '/SDKSettings.json', 'rb') as f:\n"
    "        version = json.load(f).get('Version')\n"
    "except Exception:\n"
    "    pass\n"
    "if not isinstance(version, str):\n"
    "    version = None\n"
    "    try:\n"
    "        with open(d + '/SDKSettings.plist', 'rb') as f:\n"
    "            version = plistlib.load(f).get('Version')\n"
    "    except Exception:\n"
    "        pass\n"
    "if isinstance(version, str):\n"
    "    print('Version=' + version)\n"
    "try:\n"
    "    p = d + '/System/Library/CoreServices/SystemVersion.plist'\n"
    "    with open(p, 'rb') as f:\n"
    "        for k, v in sorted(plistlib.load(f).items()):\n"
    "            if isinstance(v, str):\n"
    "                print(k + '=' + v)\n"
    "except Exception:\n"
    "    pass\n";

// The first two numbers of a version: the wrapper prints 10.15 for 10.15.4.
std::string majorMinor(const std::string &version) {
  const size_t first = version.find('.');

  if (first == std::string::npos)
    return version + ".0";

  const size_t second = version.find('.', first + 1);
  return second == std::string::npos ? version : version.substr(0, second);
}

std::string lineValue(const std::string &text, const std::string &key) {
  for (const std::string &line : ut::splitLines(text)) {
    if (!line.compare(0, key.size() + 1, key + "="))
      return line.substr(key.size() + 1);
  }

  return "\x01";
}

// Checks the SDK in dir against Python.
void checkSDK(const Installation &inst, const std::string &name,
              const std::string &dir, const std::string &python) {
  const Run run = inst.run("xcodebuild", {"-version", "-sdk", dir});

  if (run.proc.exitCode != 0 || !ut::contains(run.proc.out, "SDKVersion: ")) {
    ut::fail(__FILE__, __LINE__,
             name + ": xcodebuild failed\n" + run.proc.err + run.proc.out);
    return;
  }

  const ut::RunResult reference =
      ut::runProcess({python, "-I", "-c", Reference, dir}, {});

  if (reference.exitCode != 0) {
    ut::fail(__FILE__, __LINE__, name + ": Python failed: " + reference.err);
    return;
  }

  const std::string version = lineValue(reference.out, "Version");

  // An SDK without a version in its files gets the version from its name.
  if (version != "\x01") {
    const std::string expected = majorMinor(version);
    const Run one = inst.run("xcodebuild", {"-version", "-sdk", dir,
                                            "SDKVersion"});

    if (one.proc.out != expected + "\n")
      ut::fail(__FILE__, __LINE__,
               name + ": SDKVersion " + ut::quote(one.proc.out) +
                   ", Python reads " + version);
  }

  for (const char *key : {"ProductName", "ProductVersion",
                          "ProductBuildVersion"}) {
    const std::string expected = lineValue(reference.out, key);

    if (expected == "\x01")
      continue;

    const Run one = inst.run("xcodebuild", {"-version", "-sdk", dir, key});

    if (one.proc.out != expected + "\n")
      ut::fail(__FILE__, __LINE__,
               name + ": " + key + " is " + ut::quote(one.proc.out) +
                   ", Python reads " + ut::quote(expected));
  }
}

} // unnamed namespace

TEST("the metadata of the SDKs of the tarballs") {
  const std::string dir = testVariable("OSXCROSS_TEST_TARBALLS");

  if (dir.empty()) {
    SKIP("OSXCROSS_TEST_TARBALLS is not set");
  }

  std::vector<std::string> tarballs;

  // MacOSX14.5.sdk.tar.xz, and MacOSX26.5-open-sdk-<hash>.tar.xz for the
  // Open SDK.
  for (const std::string &name : tools::listFiles(dir)) {
    if (!name.compare(0, 6, "MacOSX") &&
        name.find(".tar.") != std::string::npos)
      tarballs.push_back(name);
  }

  std::sort(tarballs.begin(), tarballs.end());

  if (tarballs.empty()) {
    SKIP("no MacOSX*.tar.* in " + dir);
  }

  const std::string python = ut::dataDir() + "/tool-probes/bin/python3";
  REQUIRE(tools::isExecutableFile(python));
#ifdef __OpenBSD__
  // The base tar cannot read xz-compressed SDKs.
  const std::string tarProgram = "bsdtar";
  const StringVector tarEnv = {"PATH=/usr/local/bin:/usr/bin:/bin"};
#else
  const std::string tarProgram = "tar";
  const StringVector tarEnv = {"PATH=/usr/bin:/bin:/usr/sbin"};
#endif
  const auto tarVersion = ut::runProcess({tarProgram, "--version"}, tarEnv);
  const bool gnuTar = ut::contains(tarVersion.out, "GNU tar");
  Installation inst;

  for (const std::string &tarball : tarballs) {
    const std::string target = ut::tmpDir() + "/" + tarball;
    REQUIRE(ut::makeDirs(target));

    // Only the metadata: the paths of the other files are matched and not
    // extracted.
    StringVector args = {tarProgram, "-xf", dir + "/" + tarball, "-C", target};
    if (gnuTar)
      args.push_back("--wildcards");
    args.push_back("*/SDKSettings.*");
    args.push_back("*/System/Library/CoreServices/SystemVersion.plist");
    const auto tar = ut::runProcess(args, tarEnv, "", "", 300.0);

    if (tar.exitCode != 0) {
      ut::fail(__FILE__, __LINE__,
               tarball + ": " + tarProgram + " failed: " +
                   tar.err.substr(0, 300));
      continue;
    }

    std::string sdk;

    for (const std::string &name : tools::listFiles(target)) {
      if (!name.compare(0, 6, "MacOSX") && name.size() > 4 &&
          tools::endsWith(name, ".sdk"))
        sdk = target + "/" + name;
    }

    if (sdk.empty()) {
      ut::fail(__FILE__, __LINE__, tarball + ": no MacOSX*.sdk in it");
      continue;
    }

    checkSDK(inst, tarball, sdk, python);
    ut::removeAll(target);
  }
}

namespace {

std::string realClangBin() {
  const std::string dir = testVariable("OSXCROSS_TEST_CLANG");

  if (dir.empty())
    SKIP("no real Clang selected");

  if (!tools::isExecutableFile(dir + "/clang"))
    SKIP(dir + "/clang is not an executable file");

  return dir;
}

void requireLLD(const std::string &clangBin) {
  if (!tools::isExecutableFile(clangBin + "/ld64.lld"))
    SKIP("ld64.lld is missing from the selected Clang installation");
}

// Skips the test if the version of the Clang in dir is known and older than
// major.
void requireClangVersion(const std::string &dir, int major,
                         const std::string &reason) {
  const auto version = ut::runProcess({dir + "/clang", "--version"}, {});
  REQUIRE(version.exitCode == 0);
  const std::string marker = "clang version ";
  const size_t position = version.out.find(marker);

  if (position != std::string::npos &&
      tools::toolchain::parseClangVersion(version.out.c_str() + position +
                                          marker.size()) <
          tools::toolchain::ClangVersion(major, 0))
    SKIP(reason);
}

void requireClangSDKVersion(const std::string &dir) {
  // Older drivers do not report the SDK version this test expects.
  requireClangVersion(dir, 13,
                      "SDK version assertions require Clang 13 or later");
}

// Starts the real Clang with -### and the command line and the variables of
// the wrapper (such as COMPILER_PATH), as it would start the compiler. The
// wrapper starts it with argv[0] set to clang++ for C++, which this does
// with the clang++ next to it.
ut::RunResult runRealClang(const Run &run, const std::string &clangDir) {
  StringVector command;
  command.push_back(clangDir + "/" + run.argv0);
  command.push_back("-###");
  command.insert(command.end(), run.args.begin(), run.args.end());

  StringVector env;
  env.push_back("PATH=" + clangDir + ":/usr/bin:/bin");

  for (const std::string &entry : run.environment) {
    if (entry.find('=') != std::string::npos)
      env.push_back(entry);
  }

  return ut::runProcess(command, env, "", ut::tmpDir(), 30.0);
}

// Runs the wrapper for the tool and checks that the real Clang accepts the
// command line and works with the target and versions that are given: each
// text in expected is in the commands that the real Clang prints.
void checkWithRealClang(Flavor flavor, const std::string &clangDir,
                        const std::string &tool, const StringVector &args,
                        const StringVector &expected) {
  Installation inst(flavor);
  inst.useClangDir(clangDir);

  // The driver looks at the input files, which are in the directory where
  // the programs run.
  for (const char *file : {"a.c", "a.cpp", "a.o"})
    REQUIRE(ut::writeFile(ut::tmpDir() + "/" + file, ""));

  const Run run = inst.run(tool, args);
  const std::string what = tool + " " + (args.empty() ? "" : args[0]);

  if (run.proc.exitCode != 0) {
    ut::fail(__FILE__, __LINE__,
             what + ": the wrapper failed:\n" + run.diagnostics);
    return;
  }

  if (!ut::contains(run.compiler, clangDir)) {
    ut::fail(__FILE__, __LINE__,
             what + ": the wrapper chose " + run.compiler);
    return;
  }

  const ut::RunResult real = runRealClang(run, clangDir);

  // "SDK settings were ignored" means that Clang cannot read the
  // SDKSettings.json of the SDK.
  if (real.exitCode != 0 || ut::contains(real.err, "error:") ||
      ut::contains(real.err, "warning:") ||
      ut::contains(real.err, "unknown argument") ||
      ut::contains(real.err, "unsupported option")) {
    ut::fail(__FILE__, __LINE__,
             what + ": the real Clang does not accept\n    " +
                 run.commandLine() + "\n" + real.err.substr(0, 1500));
    return;
  }

  for (const std::string &text : expected) {
    if (!ut::contains(real.err, text))
      ut::fail(__FILE__, __LINE__,
               what + ": " + ut::quote(text) + " is not in the commands of "
                      "the real Clang:\n" + real.err.substr(0, 1500));
  }
}

} // unnamed namespace

TEST("the real Clang accepts the command line of the wrapper") {
  const std::string dir = realClangBin();
  requireClangSDKVersion(dir);

  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir,
                     "x86_64-apple-darwin27.3-clang",
                     {"-c", "a.c"},
                     {"\"-triple\" \"x86_64-apple-macosx12.0.0\""});
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir, "arm64-apple-darwin27.3-clang",
                     {"-c", "a.c"},
                     {"\"-triple\" \"arm64-apple-macosx12.0.0\""});
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir, "o64-clang++",
                     {"-c", "a.cpp", "-std=c++17"},
                     {"\"-triple\" \"x86_64-apple-macosx12.0.0\"",
                      "\"-stdlib=libc++\""});
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir, "oa64-clang++-libc++",
                     {"-c", "a.cpp"},
                     {"\"-triple\" \"arm64-apple-macosx12.0.0\""});
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir,
                     "x86_64-apple-darwin27.3-clang",
                     {"-mmacosx-version-min=10.15", "-c", "a.c"},
                     {"\"-triple\" \"x86_64-apple-macosx10.15.0\""});
  checkWithRealClang(Flavor::STABLE_SDK_27_3, dir,
                     "x86_64-apple-darwin27.3-clang",
                     {"a.o", "-o", "a.out"},
                     {"\"-platform_version\" \"macos\" \"12.0.0\""});
  checkWithRealClang(Flavor::STABLE_SDK_10_13, dir,
                     "x86_64-apple-darwin17-clang",
                     {"-c", "a.c"},
                     {"\"-triple\" \"x86_64-apple-macosx10.6.0\""});
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir, "o64-clang",
                     {"-isysroot", Installation::dataSDK("MacOSX14.5.sdk"),
                      "-mmacosx-version-min=11.0", "-c", "a.c"},
                     {"\"-triple\" \"x86_64-apple-macosx11.0.0\""});
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir, "o64-clang",
                     {"-arch", "x86_64", "-DFOO=1", "-O2", "-Wall", "-c",
                      "a.c", "-o", "a.o"},
                     {"\"-triple\" \"x86_64-apple-macosx12.0.0\"",
                      "\"-D\" \"FOO=1\""});

  // A target triple of the user gives the architecture and the version; the
  // wrapper passes only its own triple, so that Clang has nothing to warn
  // about, also with -Werror.
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir, "oa64-clang",
                     {"--target=x86_64-apple-macosx12", "-Werror", "-c",
                      "a.c"},
                     {"\"-triple\" \"x86_64-apple-macosx12.0.0\""});
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir, "o64-clang",
                     {"-mmacosx-version-min=12.0", "-target",
                      "x86_64-apple-macos13", "-Werror", "-c", "a.c"},
                     {"\"-triple\" \"x86_64-apple-macosx13.0.0\""});
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir, "o64-clang",
                     {"-target", "arm64-apple-macos13.2", "-Werror", "-c",
                      "a.c"},
                     {"\"-triple\" \"arm64-apple-macosx13.2.0\""});
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir, "o64-clang",
                     {"--target=x86_64-apple-darwin22", "-Werror", "-c",
                      "a.c"},
                     {"\"-triple\" \"x86_64-apple-macosx13.0.0\""});
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir, "o64-clang",
                     {"--target=x86_64-apple-macos", "-Werror", "-c", "a.c"},
                     {"\"-triple\" \"x86_64-apple-macosx12.0.0\""});
  // -mtargetos= becomes -mmacosx-version-min=, which Clang would not allow
  // together with it.
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir, "o64-clang",
                     {"-mtargetos=macos13", "-Werror", "-c", "a.c"},
                     {"\"-triple\" \"x86_64-apple-macosx13.0.0\""});
  // A target for each architecture. With SDK 14.5, the default is 10.13,
  // and arm64 needs 11.0.
  checkWithRealClang(Flavor::STABLE_SDK_14_5, dir,
                     "x86_64-apple-darwin23.5-clang",
                     {"-arch", "x86_64", "-arch", "arm64", "-c", "a.c"},
                     {"\"-triple\" \"x86_64-apple-macosx10.13.0\"",
                      "\"-triple\" \"arm64-apple-macosx11.0.0\""});
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir, "o64-clang",
                     {"-arch", "x86_64", "-arch", "arm64", "-Xarch_arm64",
                      "-mmacosx-version-min=13.0", "-Werror", "-c", "a.c"},
                     {"\"-triple\" \"x86_64-apple-macosx12.0.0\"",
                      "\"-triple\" \"arm64-apple-macosx13.0.0\""});
  // clang compiles C++ with the C++ library of the wrapper; without its
  // options, Clang would add the headers of its default library as well.
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir,
                     "x86_64-apple-darwin27.3-clang",
                     {"-Werror", "-c", "a.cpp"},
                     {"\"-nostdinc++\"", "\"-stdlib=libc++\""});
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir,
                     "x86_64-apple-darwin27.3-clang",
                     {"-Werror", "-c", "a.c"},
                     {"\"-triple\" \"x86_64-apple-macosx12.0.0\""});
  checkWithRealClang(Flavor::STABLE_SDK_10_13, dir,
                     "x86_64-apple-darwin17-clang",
                     {"-stdlib=libstdc++", "-c", "a.cpp"},
                     {"\"-stdlib=libstdc++\""});
  // #443
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir,
                     "arm64-apple-darwin27.3-clang",
                     {"-arch", "arm64", "-m64", "--target=arm64-apple-darwin",
                      "-c", "a.c"},
                     {"\"-triple\" \"arm64-apple-macosx12.0.0\""});
}

// Each slice gets its own C++ library, with no warning about the arguments
// after -Xarch_.
TEST("the real Clang takes a C++ library for each architecture") {
  const std::string dir = realClangBin();
  requireClangVersion(dir, 16,
                      "a C++ library for each architecture requires Clang 16");

  for (const char *mode : {"-c", "link"}) {
    ut::Context context(mode);
    StringVector args = {"-arch", "i386", "-arch", "x86_64", "-Xarch_i386",
                         "-stdlib=libstdc++", "-Xarch_x86_64",
                         "-stdlib=libc++", "-mmacosx-version-min=10.9",
                         "-Werror"};
    const bool link = mode == std::string("link");
    const StringVector rest = link ? StringVector{"a.o", "-o", "a.out"}
                                   : StringVector{"-c", "a.cpp"};
    args.insert(args.end(), rest.begin(), rest.end());
    checkWithRealClang(Flavor::STABLE_SDK_10_13, dir,
                       "x86_64-apple-darwin17-clang++", args,
                       link ? StringVector{"\"-lstdc++\"", "\"-lc++\""}
                            : StringVector{"\"-stdlib=libstdc++\"",
                                           "\"-stdlib=libc++\""});
  }
}

TEST("Clang passes the deployment target and SDK version to LLD") {
  const std::string dir = realClangBin();
  requireLLD(dir);
  requireClangSDKVersion(dir);
  checkWithRealClang(Flavor::LLVM_SDK_27_3, dir,
                     "x86_64-apple-" OSXCROSS_TARGET "-clang",
                     {"a.o", "-o", "a.out"},
                     {"\"-platform_version\" \"macos\" \"12.0.0\" \"27.3\""});
}

TEST("the wrapper preserves Clang response-file arguments") {
  const std::string clangBin = realClangBin();
  const std::string clang = clangBin + "/clang";
  Installation inst;
  inst.useClangDir(clangBin);

  const std::string wrapper = inst.binDir() + "/o64-clang";
  REQUIRE(ut::makeSymlink("wrapper", wrapper));

  const std::string inputs = ut::dataDir() + "/tool-probes/inputs";
  std::string response;
  REQUIRE(ut::readFile(inputs + "/preprocess.rsp", response));

  const long argMax = sysconf(_SC_ARG_MAX);
  REQUIRE(argMax > 0);
  const std::string padding =
      "-DOSXCROSS_PADDING_" + std::string(128, 'X') + "=1\n";
  while (response.size() <= static_cast<size_t>(argMax))
    response += padding;

  const std::string path = inst.workDir() + "/args.rsp";
  REQUIRE(ut::writeFile(path, response));

  const auto env = inst.baseEnv();
  const auto direct = ut::runProcess({clang, "@" + path}, env, "", inputs,
                                    30.0);
  if (direct.timedOut || direct.exitCode != 0)
    FAIL("direct Clang invocation failed:\n" + direct.err.substr(0, 1500));

  const auto wrapped = ut::runProcess(
      {wrapper, "-foc-compiler-path=" + clangBin, "@" + path}, env, "", inputs,
      30.0);
  if (wrapped.timedOut || wrapped.exitCode != 0)
    FAIL("Clang invocation through the wrapper failed:\n" +
         wrapped.err.substr(0, 1500));

  CHECK_CONTAINS(direct.out, "\"hello world\"\n42");
  CHECK_EQ(wrapped.out, direct.out);
}

namespace {

void runMachOTool(const StringVector &args, const StringVector &env,
                  const std::string &dir) {
  const auto result = ut::runProcess(args, env, "", dir, 30.0);
  if (result.timedOut || result.exitCode != 0)
    FAIL(args[0] + " failed:\n" + result.err);
}

void requireMachOAssembler(const std::string &clangBin, const std::string &arch,
                            const Installation &inst) {
  const std::string input = ut::dataDir() + "/tool-probes/inputs/source file.s";
  const auto result = ut::runProcess(
      {clangBin + "/clang", "-target", arch + "-apple-macosx12.0.0",
       "-c", "-x", "assembler", input, "-o", "/dev/null"},
      inst.baseEnv(), "", inst.workDir(), 30.0);
  if (result.exitCode == 0)
    return;
  if (ut::contains(result.err, "unknown target triple") ||
      ut::contains(result.err, "No available targets are compatible"))
    SKIP("the selected Clang cannot assemble Mach-O for " + arch);
  FAIL("direct Clang assembler invocation failed:\n" + result.err);
}

std::string buildDylib(Installation &inst, const std::string &arch) {
  for (const char *tool : {"as", "clang", "ld"})
    inst.installTool(tool, arch);
  const std::string prefix =
      inst.binDir() + "/" + arch + "-apple-" OSXCROSS_TARGET "-";
  const std::string dir = inst.workDir() + "/" + arch;
  REQUIRE(ut::makeDirs(dir));
  const std::string inputs = ut::dataDir() + "/tool-probes/inputs";
  REQUIRE(ut::makeSymlink(inputs + "/source file.s", dir + "/source file.s"));

  const auto env = inst.baseEnv();
  runMachOTool({prefix + "as", "@" + inputs + "/macho-as.rsp"}, env, dir);
  CHECK(!ut::pathExists(dir + "/a.out"));
  runMachOTool({prefix + "ld", "-arch", arch, "@" + inputs + "/macho-ld.rsp"},
              env, dir);
  return dir + "/output file.dylib";
}

uint32_t readMachOWord(const std::string &bytes, size_t offset) {
  REQUIRE(offset <= bytes.size() && bytes.size() - offset >= 4);
  uint32_t result = 0;
  for (unsigned i = 0; i < 4; ++i)
    result |= static_cast<uint32_t>(
        static_cast<unsigned char>(bytes[offset + i])) << (8 * i);
  return result;
}

void checkDylib(const std::string &path, uint32_t cpuType) {
  std::string bytes;
  REQUIRE(ut::readFile(path, bytes));
  // mach_header_64: MH_MAGIC_64, CPU type, MH_DYLIB and load command count.
  REQUIRE(readMachOWord(bytes, 0) == 0xfeedfacf);
  CHECK_EQ(readMachOWord(bytes, 4), cpuType);
  CHECK_EQ(readMachOWord(bytes, 12), 6);
  const uint32_t commands = readMachOWord(bytes, 16);
  size_t offset = 32;
  for (uint32_t i = 0; i < commands; ++i) {
    const uint32_t command = readMachOWord(bytes, offset);
    const uint32_t size = readMachOWord(bytes, offset + 4);
    REQUIRE(size >= 8 && size <= bytes.size() - offset);
    if (command == 0x32) { // LC_BUILD_VERSION
      REQUIRE(size >= 24);
      CHECK_EQ(readMachOWord(bytes, offset + 8), 1); // PLATFORM_MACOS
      CHECK_EQ(readMachOWord(bytes, offset + 12), (12u << 16) | (1u << 8));
      CHECK_EQ(readMachOWord(bytes, offset + 16), (27u << 16) | (3u << 8));
      return;
    }
    offset += size;
  }
  FAIL("the dylib has no LC_BUILD_VERSION command");
}

} // unnamed namespace

TEST("LLVM as and ld produce x86_64 Mach-O from @files") {
  const std::string clangBin = realClangBin();
  requireLLD(clangBin);
  Installation inst;
  inst.useClangDir(clangBin);

  requireMachOAssembler(clangBin, "x86_64", inst);
  checkDylib(buildDylib(inst, "x86_64"), 0x01000007);
}

TEST("LLVM as and ld produce ARM64 Mach-O from @files") {
  const std::string clangBin = realClangBin();
  requireLLD(clangBin);
  Installation inst;
  inst.useClangDir(clangBin);

  requireMachOAssembler(clangBin, "arm64", inst);
  checkDylib(buildDylib(inst, "arm64"), 0x0100000c);
}

TEST("the lipo shim produces a universal library") {
  const std::string clangBin = realClangBin();
  requireLLD(clangBin);
  if (!tools::isExecutableFile(clangBin + "/llvm-lipo"))
    SKIP("llvm-lipo is missing from the selected Clang installation");

  Installation inst;
  inst.useClangDir(clangBin);
  requireMachOAssembler(clangBin, "x86_64", inst);
  requireMachOAssembler(clangBin, "arm64", inst);
  inst.installTool("lipo", "x86_64");
  const std::string lipo =
      inst.binDir() + "/x86_64-apple-" OSXCROSS_TARGET "-lipo";
  const std::string x86 = buildDylib(inst, "x86_64");
  const std::string arm = buildDylib(inst, "arm64");
  const std::string fat = inst.workDir() + "/universal.dylib";
  auto env = inst.baseEnv();
  env.push_back("OSXCROSS_FORCE_LLVM_LIPO=1");
  const StringVector args = {lipo, "-create", x86, arm, "-output", fat};
  runMachOTool(args, env, inst.workDir());

  const auto result = ut::runProcess({lipo, "-archs", fat}, env);
  CHECK_EQ(result.exitCode, 0);
  CHECK_CONTAINS(result.out, "x86_64");
  CHECK_CONTAINS(result.out, "arm64");
}

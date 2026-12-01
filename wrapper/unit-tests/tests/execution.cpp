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

// Run the wrapper under the names of its tools for real, and check the
// arguments of the program that it starts.

#include <algorithm>
#include <csignal>
#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tools/tools.h"

using namespace driver;

namespace {

// The exit code of the tool probe that got its parent to pass SIGTERM on to
// it (PARENT_SIGNALED in scripts/fixtures/fake_tools.py).
const int ProbeParentSignaled = 23;

class ToolInstallation : public Installation {
public:
  explicit ToolInstallation(Flavor flavor = Flavor::LLVM_SDK_27_3)
      : Installation(flavor) {
    useClangDir(ut::dataDir() + "/tool-probes/bin");
  }

  ut::RunResult start(const std::string &tool, const StringVector &args,
                       const StringVector &settings = {}) {
    return exec(toolName("x86_64", tool), args, settings);
  }
};

std::string responseArg(const std::string &file) {
  return "@" + ut::dataDir() + "/tool-probes/inputs/" + file;
}

struct ToolOutput {
  std::string name;
  std::string responsePath;
  StringVector args;

  bool hasArgs(const StringVector &expected) const {
    return std::search(args.begin(), args.end(), expected.begin(),
                       expected.end()) != args.end();
  }

  // Checks that the wrapper wrote the response file into TMPDIR and deleted it.
  void checkResponseFile(const Installation &inst) const {
    CHECK_CONTAINS(responsePath, inst.workDir() + "/osxcross-");
    CHECK(!ut::pathExists(responsePath));
  }
};

ToolOutput readToolOutput(const ut::RunResult &result, int exitCode = 0) {
  if (result.exitCode != exitCode)
    FAIL("tool returned " + std::to_string(result.exitCode) + ":\n" +
         result.err);

  StringVector fields;
  size_t start = 0;
  while (start < result.out.size()) {
    const size_t end = result.out.find('\0', start);
    REQUIRE(end != std::string::npos);
    fields.push_back(result.out.substr(start, end - start));
    start = end + 1;
  }

  REQUIRE(fields.size() >= 2);
  return {fields[0], fields[1], StringVector(fields.begin() + 2, fields.end())};
}

} // unnamed namespace

TEST("Clang receives argument boundaries and returns status") {
  ToolInstallation inst;

  const ToolOutput direct =
      readToolOutput(inst.start("clang", {"-c", "source file.c", "", "a\nb"}));
  CHECK_EQ(direct.name, "clang");
  CHECK_EQ(direct.responsePath, "");
  CHECK(direct.hasArgs({"-c", "source file.c", "", "a\nb"}));

  const ToolOutput response = readToolOutput(
      inst.start("clang", {responseArg("compiler.rsp"), "a\nb"},
                  {"OSXCROSS_TEST_PROBE_EXIT_CODE=7"}), 7);
  CHECK_EQ(response.name, "clang");
  CHECK(response.hasArgs({"-c", "source file.c", "-o", "result file.o", "",
                          "a\nb"}));
  response.checkResponseFile(inst);
}

// The compiler would read MACOSX_DEPLOYMENT_TARGET itself; the wrapper
// passes the deployment target as -mmacosx-version-min= and removes the
// variable before it starts the compiler.
TEST("Clang does not see MACOSX_DEPLOYMENT_TARGET") {
  ToolInstallation inst;
  const StringVector env = {"MACOSX_DEPLOYMENT_TARGET=11.3",
                            "OSXCROSS_TEST_PROBE_VARIABLES="
                            "MACOSX_DEPLOYMENT_TARGET"};

  const ToolOutput used = readToolOutput(inst.start("clang", {"-c", "a.c"},
                                                     env));
  CHECK(used.hasArgs({"-mmacosx-version-min=11.3.0"}));
  CHECK_EQ(used.args.back(), "MACOSX_DEPLOYMENT_TARGET=<unset>");

  // Also when the option or a triple wins over it.
  for (const StringVector &args :
       {StringVector{"-mmacosx-version-min=13.0", "-c", "a.c"},
        StringVector{"--target=x86_64-apple-macos14", "-c", "a.c"},
        StringVector{"-mtargetos=macos14", "-c", "a.c"}}) {
    const ToolOutput run = readToolOutput(inst.start("clang", args, env));
    CHECK_EQ(run.args.back(), "MACOSX_DEPLOYMENT_TARGET=<unset>");
    CHECK(!run.hasArgs({"-mmacosx-version-min=11.3.0"}));
  }
}

TEST("as translates response-file arguments through Clang") {
  ToolInstallation inst;
  inst.installTool("clang", "x86_64");

  const ToolOutput output =
      readToolOutput(inst.start("as", {responseArg("as.rsp")}));
  CHECK_EQ(output.name, "clang");
  CHECK(output.hasArgs({"-x", "assembler", "-o", "result file.o",
                        "source file.s", "-integrated-as", "-c"}));
  for (const char *arg : {"-Q", "-q", "-V", "-", "a.out"})
    CHECK(!output.hasArgs({arg}));

  output.checkResponseFile(inst);
  for (const auto &file : tools::listFiles(inst.workDir()))
    CHECK(file.find("osxcross-") != 0);
}

TEST("ld translates legacy options in a response file") {
  ToolInstallation inst;

  const ToolOutput output = readToolOutput(
      inst.start("ld", {responseArg("ld.rsp")},
                  {"OSXCROSS_TEST_PROBE_EXIT_CODE=7"}), 7);
  CHECK_EQ(output.name, "ld64.lld");
  CHECK(output.hasArgs({"-platform_version", "macos", "11.2", "26.1"}));
  CHECK(output.hasArgs({"-syslibroot", inst.sdkPath()}));
  CHECK(output.hasArgs({"-arch", "arm64", "-Llibrary dir", "-o", "result file",
                        "source file.o"}));
  for (const char *arg : {"-macosx_version_min", "-sdk_version", "-ld_classic",
                          "-ld_new", "-no_compact_unwind"})
    CHECK(!output.hasArgs({arg}));

  output.checkResponseFile(inst);
}

TEST("ld handles a version query inside a response file") {
  ToolInstallation inst;

  const auto result = inst.start("ld", {responseArg("ld-version.rsp")});
  CHECK_EQ(result.exitCode, 0);
  CHECK_CONTAINS(result.out, "@(#)PROGRAM:ld  PROJECT:ld64-");
  CHECK(result.out.find('\0') == std::string::npos);
}

TEST("compiler startup failure reports the attempted command") {
  ToolInstallation inst;
  const std::string missing = inst.workDir() + "/missing";
  const auto result = inst.start(
      "clang", {"-foc-compiler-path=" + missing, "-c", "a.c"});
  CHECK_EQ(result.exitCode, 1);
  CHECK_CONTAINS(result.err, "cannot execute '" + missing + "/clang'");
  CHECK_CONTAINS(result.err, "-c a.c");
}

TEST("LLVM shims stop before they start a program on a response-file cycle") {
  ToolInstallation inst;
  const std::string input = ut::dataDir() + "/tool-probes/inputs/cycle.rsp";
  REQUIRE(ut::makeSymlink(input, inst.workDir() + "/cycle.rsp"));

  for (const char *tool : {"as", "ld"}) {
    const auto result = inst.start(tool, {"@cycle.rsp"});
    CHECK_EQ(result.exitCode, 1);
    CHECK_EQ(result.out, "");
    CHECK_CONTAINS(result.err, "includes itself");
  }
}

TEST("debug output shows the inputs of the shims and the rewritten arguments") {
  ToolInstallation inst;
  inst.installTool("clang", "x86_64");

  const auto assembler = inst.start("as", {responseArg("as.rsp")},
                                     {"OCDEBUG=1"});
  CHECK_EQ(readToolOutput(assembler).name, "clang");
  CHECK_CONTAINS(assembler.err, "--> ");
  CHECK_CONTAINS(assembler.err, "-x assembler");
  CHECK_CONTAINS(assembler.err, "passing the arguments in '");

  const auto linker = inst.start("ld", {responseArg("ld.rsp")},
                                  {"OCDEBUG=1"});
  CHECK_EQ(readToolOutput(linker).name, "ld64.lld");
  CHECK_CONTAINS(linker.err, "--> ");
  CHECK_CONTAINS(linker.err, "<-- ld64.lld -platform_version macos 11.2 26.1");
  CHECK_CONTAINS(linker.err, "passing the arguments in '");
}

TEST("the linker cleans up after a signal of the program it starts") {
  ToolInstallation inst;

  const auto result = inst.start("ld", {responseArg("ld.rsp")},
                                  {"OSXCROSS_TEST_PROBE_SIGNAL=1"});
  CHECK_EQ(result.termSignal, SIGTERM);
  const auto output = readToolOutput(result, -1);
  CHECK_EQ(output.name, "ld64.lld");
  output.checkResponseFile(inst);
}

TEST("the linker passes a signal on to the program it starts") {
  ToolInstallation inst;

  const auto output = readToolOutput(
      inst.start("ld", {responseArg("ld.rsp")},
                  {"OSXCROSS_TEST_PROBE_SIGNAL_PARENT=1"}),
      ProbeParentSignaled);
  CHECK_EQ(output.name, "ld64.lld");
  output.checkResponseFile(inst);
}

TEST("a forwarded LLVM program keeps its arguments and its exit status") {
  ToolInstallation inst;
  const StringVector args = {"-g", "", "input file.o"};
  const auto output = readToolOutput(
      inst.start("nm", args, {"OSXCROSS_TEST_PROBE_EXIT_CODE=19"}), 19);
  CHECK_EQ(output.name, "llvm-nm");
  CHECK_EQ(output.args, args);
}

// The tools that the wrapper does not change start their LLVM program, mostly
// llvm-<tool>, with the arguments unchanged.
TEST("the other LLVM tools start their program with the arguments as given") {
  const struct {
    const char *tool;
    const char *program;
  } tools[] = {
    {"otool", "llvm-otool"}, {"nm", "llvm-nm"}, {"ar", "llvm-ar"},
    {"libtool", "llvm-libtool-darwin"},
    {"install_name_tool", "llvm-install-name-tool"},
    {"ranlib", "llvm-ranlib"}, {"readtapi", "llvm-readtapi"},
    {"objdump", "llvm-objdump"}, {"strip", "llvm-strip"},
    {"strings", "llvm-strings"}, {"size", "llvm-size"},
    {"symbolizer", "llvm-symbolizer"}, {"cov", "llvm-cov"},
    {"profdata", "llvm-profdata"}, {"readobj", "llvm-readobj"},
    {"readelf", "llvm-readelf"}, {"dwarfdump", "llvm-dwarfdump"},
    {"cxxfilt", "llvm-cxxfilt"}, {"objcopy", "llvm-objcopy"},
    {"config", "llvm-config"}, {"dis", "llvm-dis"}, {"link", "llvm-link"},
    {"lto", "llvm-lto"}, {"lto2", "llvm-lto2"},
    {"bcanalyzer", "llvm-bcanalyzer"},
    {"bitcode_strip", "llvm-bitcode-strip"},
  };

  CHECK_EQ(sizeof(tools) / sizeof(tools[0]), 26);

  ToolInstallation inst;
  const StringVector args = {"-x", "input file.o", "", "-o"};

  for (const auto &entry : tools) {
    ut::Context context(entry.tool);
    const auto output = readToolOutput(inst.start(entry.tool, args));
    CHECK_EQ(output.name, entry.program);
    CHECK_EQ(output.responsePath, "");
    CHECK_EQ(output.args, args);
  }
}

TEST("the wrapper program does nothing") {
  ToolInstallation inst;
  const auto result = inst.start("wrapper", {"anything"});
  CHECK_EQ(result.exitCode, 0);
  CHECK_EQ(result.out, "");
  CHECK_EQ(result.err, "");
}

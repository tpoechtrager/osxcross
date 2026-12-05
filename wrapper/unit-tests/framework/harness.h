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

#ifndef OSXCROSS_UNIT_TESTS_FRAMEWORK_HARNESS_H
#define OSXCROSS_UNIT_TESTS_FRAMEWORK_HARNESS_H

// Driver tests run the wrapper as a process, in a small installation that each
// test builds in its own temporary directory:
//
//   bin/wrapper                       the wrapper binary (a hard link)
//   bin/<triple>-base-g++, -gcc       fake GCC drivers, if installed
//   bin/<triple>-<tool>               links to the wrapper, if installed
//   SDK/MacOSX<version>.sdk           links to the SDKs in data/sdk
//   work/                             the working directory, HOME and TMPDIR
//
// The wrapper finds its directory from its own path, so each installation must
// be a directory of its own. OSXCROSS_PROG_NAME sets the tool name. With
// OSXCROSS_UNIT_TEST=2, the wrapper stops before it starts the compiler and
// writes what it would run to the file named by OSXCROSS_UNIT_TEST_OUTPUT: the
// compiler, argv[0], the arguments and some environment variables for the
// compiler. Run holds these values.

#include <string>
#include <vector>

#include "framework/files.h"
#include "framework/process.h"
#include "framework/test.h"

namespace harness {

typedef std::vector<std::string> StringVector;

// One wrapper call can run the compiler several times to query it, which takes
// long on a busy host.
constexpr double WrapperTimeoutSeconds = 6 * ut::DefaultTimeoutSeconds;

// The wrapper binaries. Each one is built with the values that build.sh would
// set for its flavor and SDK; the Makefile writes them to obj/variants.cpp. The
// last two use the stable flavor with older SDKs. The order matches WRAPPERS in
// the Makefile.
enum class Flavor {
  LLVM_SDK_27_3,    // llvm, SDK 27.3 (darwin27.3), default DT 12.0
  STABLE_SDK_27_3,  // stable, SDK 27.3, 12.0
  LATEST_SDK_27_3,  // latest, SDK 27.3, 12.0
  STABLE_SDK_10_13, // stable, SDK 10.13 (darwin17), 10.6, i386, x86_64h
  STABLE_SDK_14_5   // stable, SDK 14.5 (darwin23.5), 10.13, arm64, x86_64h
};

// The result of one wrapper run.
struct Run {
  Run() : hasCommand(false) {}

  ut::RunResult proc;
  bool hasCommand;         // the wrapper would have started a compiler
  std::string compiler;    // the path the wrapper would start
  std::string argv0;       // argv[0] for the compiler, such as "clang"
  StringVector args;       // the other arguments, the wrapper's own first
  std::string diagnostics; // standard error without the debug lines
  // The environment variables for the compiler that the wrapper reports, as
  // "NAME=value", or as "NAME" if the variable is not set.
  StringVector environment;

  // True if the argument is on the command line.
  bool has(const std::string &arg) const;
  // How often the argument is on the command line.
  size_t count(const std::string &arg) const;
  // The index in args of its first occurrence, -1 if there is none.
  int indexOf(const std::string &arg) const;
  // The argument after its first occurrence; "" if there is none.
  std::string argAfter(const std::string &arg) const;
  // Like argAfter(), but ends the test if there is none.
  std::string firstArgAfter(const std::string &arg) const;
  // The arguments after each occurrence.
  StringVector allArgsAfter(const std::string &arg) const;
  // True if both arguments are there and the first one comes first.
  bool orderOf(const std::string &first, const std::string &second) const;
  // True if an argument starts with prefix.
  bool hasPrefix(const std::string &prefix) const;
  // The rest of the first argument that starts with prefix ("-isysroot=").
  std::string valueOfPrefix(const std::string &prefix) const;
  // The value of a variable of the compiler's environment (see
  // environment); "" if it is not set or empty.
  std::string env(const std::string &name) const;
  // True if the variable is set, also to an empty value.
  bool hasEnv(const std::string &name) const;
  // The command line, for failure messages.
  std::string commandLine() const;
  size_t diagnosticLines() const;
};

class Installation {
public:
  explicit Installation(Flavor flavor = Flavor::LLVM_SDK_27_3);

  Installation(const Installation &) = delete;
  Installation &operator=(const Installation &) = delete;

  const std::string &root() const { return rootDir; }
  const std::string &binDir() const { return bin; }
  std::string sdkDir() const { return rootDir + "/SDK"; }
  // The path that the wrapper computes for an SDK it finds by itself, which
  // starts with the directory of the wrapper. Without a name, this is the SDK
  // of the installation, see defaultSDK().
  std::string sdkPath(const std::string &name = std::string()) const {
    return bin + "/../SDK/" + (name.empty() ? defaultSDK() : name);
  }
  // The SDK of the installation: MacOSX27.3.sdk, MacOSX10.13.sdk for
  // STABLE_SDK_10_13 and MacOSX14.5.sdk for STABLE_SDK_14_5.
  std::string defaultSDK() const;
  // The name of a tool of the installation: <arch>-apple-<target>-<tool>.
  std::string toolName(const std::string &arch,
                       const std::string &tool) const {
    return arch + "-apple-" + target() + "-" + tool;
  }
  // The Darwin target of the installation: darwin27.3, darwin17 for
  // STABLE_SDK_10_13 and darwin23.5 for STABLE_SDK_14_5.
  std::string target() const;

  // The path of an SDK in data/sdk.
  static std::string dataSDK(const std::string &name);
  // The bin directory of a fake Clang in data/fake-clang.
  static std::string fakeClangBin(const std::string &version);

  // Links an SDK of data/sdk as SDK/<installedName>. dataName may also be an
  // absolute path. Without installedName, the link has the name of the SDK.
  void linkSDK(const std::string &dataName,
               const std::string &installedName = std::string());
  // Creates an otherwise empty SDK with the include directories of libstdc++
  // and, unless libcxx is false, of libc++. Replaces an SDK of the same name,
  // including a link made by linkSDK().
  void makeSDK(const std::string &installedName, bool libcxx = true);
  // Removes SDK/<name>.
  void removeSDK(const std::string &installedName);

  // Links bin/<triple>-<tool> to the wrapper for arm64-apple-<target> and
  // x86_64-apple-<target>, or only for the given architecture. STABLE_SDK_10_13
  // has no arm64 and gets x86_64 only.
  void installTool(const std::string &tool,
                   const std::string &arch = std::string());
  // Installs fake GCC drivers for the wrapper to start, and the directories
  // that ./build_gcc.sh installs (see installGCCLibstdcxx()). The drivers
  // answer -dumpversion, --version and -dumpmachine for the given version.
  void installFakeGCC(const std::string &version = "16.2.0");
  // Creates the directories of the libstdc++ that build_gcc.sh installs, for
  // clang++-gstdc++.
  void installGCCLibstdcxx(const std::string &version = "16.1.0");
  // Adds the i386 multilib that build_gcc.sh installs next to the x86_64
  // libstdc++ of the given version.
  void installGCCLibstdcxxI386(const std::string &version = "16.1.0");

  // Selects the version of the fake Clang that the wrapper finds in PATH
  // (default 23.1.5).
  void useClang(const std::string &version);
  // Like useClang(), with the bin directory of a real Clang installation.
  void useClangDir(const std::string &binDir);

  // Runs the wrapper as the given tool in a dry run, which stops before it
  // starts a compiler. The environment is baseEnv(tool) with the entries of
  // env: "NAME=value" sets or replaces a variable, "NAME" removes it.
  Run run(const std::string &tool, const StringVector &args,
          const StringVector &env = StringVector()) const;

  // Runs the wrapper as bin/<name> and lets it start its program for real.
  // bin/<name> is linked to the wrapper if it does not exist. The environment
  // is baseEnv() without a tool, with the entries of env as for run().
  ut::RunResult exec(const std::string &name, const StringVector &args,
                     const StringVector &env = StringVector()) const;

  // The environment of a run before the entries of the test are applied:
  //   PATH            the fake Clang, /usr/bin and /bin
  //   HOME, TMPDIR    workDir()
  //   ASAN_OPTIONS, UBSAN_OPTIONS
  // With a tool name, it also has OSXCROSS_UNIT_TEST,
  // OSXCROSS_UNIT_TEST_OUTPUT, OSXCROSS_PROG_NAME and OCDEBUG for the dry run
  // of run().
  StringVector baseEnv(const std::string &tool = std::string()) const;

  // The working directory, HOME and TMPDIR of the programs that a test runs.
  // Each installation has its own, so two installations in one test do not
  // share files.
  const std::string &workDir() const { return work; }

private:
  std::string rootDir;
  std::string bin;
  std::string work;
  std::string clangVersion;
  std::string clangDir;
  Flavor flavor;
};

} // namespace harness

#endif // OSXCROSS_UNIT_TESTS_FRAMEWORK_HARNESS_H

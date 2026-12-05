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

#include "framework/harness.h"

#include <algorithm>
#include <csignal>
#include <cstdlib>
#include <cstring>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "framework/variants.h"
#include "tools/tools.h"

extern char **environ;

namespace harness {

namespace {

const char *const DebugPrefix = "osxcross: debug: ";

// Runs a program of an installation. macOS checks every new program before it
// starts it, and each installation is a new path. Under load, the check can
// fail, and the system kills the program with SIGKILL before it runs. A run
// that ended by SIGKILL without any output is therefore started again, unless
// the timeout killed it; the framework sends no other SIGKILL.
ut::RunResult runInstalled(const StringVector &command,
                           const StringVector &environment,
                           const std::string &cwd) {
  ut::RunResult result = ut::runProcess(command, environment, "", cwd,
                                        WrapperTimeoutSeconds);
#ifdef __APPLE__
  for (int retry = 0; retry < 2 && result.termSignal == SIGKILL &&
                      !result.timedOut && result.out.empty() &&
                      result.err.empty();
       ++retry)
    result = ut::runProcess(command, environment, "", cwd,
                            WrapperTimeoutSeconds);
#endif
  return result;
}

const VariantInfo &variant(Flavor flavor) {
  const size_t index = static_cast<size_t>(flavor);

  if (index >= VariantCount)
    abort();

  return Variants[index];
}

StringVector splitWords(const std::string &text) {
  StringVector words;
  size_t pos = 0;

  while (pos < text.size()) {
    const size_t end = text.find(' ', pos);

    if (end == std::string::npos) {
      words.push_back(text.substr(pos));
      break;
    }

    if (end > pos)
      words.push_back(text.substr(pos, end - pos));

    pos = end + 1;
  }

  return words;
}

bool startsWith(const std::string &text, const std::string &prefix) {
  return !text.compare(0, prefix.size(), prefix);
}

// Reads the file that the wrapper wrote (see writeUnitTestOutput() in
// main.cpp) and the diagnostics into run.
void parseCommand(Run &run, const std::string &outputFile) {
  for (const std::string &line : ut::splitLines(run.proc.err)) {
    if (!startsWith(line, DebugPrefix))
      run.diagnostics += line + "\n";
  }

  std::string data;

  if (!ut::readFile(outputFile, data))
    return;

  // In a dry run, the wrapper exits with 0 after it wrote the file. Any other
  // end means that the file may be incomplete.
  if (run.proc.exitCode != 0) {
    ut::fail(__FILE__, __LINE__,
             "the wrapper wrote its output but did not exit with 0: " +
                 (run.proc.termSignal
                      ? "signal " + std::to_string(run.proc.termSignal)
                      : "exit status " + std::to_string(run.proc.exitCode)));
    return;
  }

  StringVector fields;
  size_t start = 0;

  while (start < data.size()) {
    const size_t end = data.find('\0', start);

    if (end == std::string::npos) {
      ut::fail(__FILE__, __LINE__, "the output of the wrapper is cut off");
      return;
    }

    fields.push_back(data.substr(start, end - start));
    start = end + 1;
  }

  // The number of arguments, in decimal digits.
  const bool hasCount =
      fields.size() >= 3 && !fields[2].empty() && fields[2].size() < 10 &&
      fields[2].find_first_not_of("0123456789") == std::string::npos;
  const size_t count =
      hasCount ? static_cast<size_t>(std::atoi(fields[2].c_str())) : 0;

  if (!hasCount || fields.size() < 3 + count) {
    ut::fail(__FILE__, __LINE__, "the output of the wrapper is malformed");
    return;
  }

  run.hasCommand = true;
  run.compiler = fields[0];
  run.argv0 = fields[1];
  run.args.assign(fields.begin() + 3, fields.begin() + 3 + count);
  run.environment.assign(fields.begin() + 3 + count, fields.end());
}

// A sanitizer that found an error in the wrapper makes the test fail,
// whatever the test is about.
void checkSanitizers(const std::string &command, const ut::RunResult &proc) {
  static const char *const Markers[] = {
    "runtime error:", "AddressSanitizer", "LeakSanitizer",
    "UndefinedBehaviorSanitizer"
  };

  for (const char *marker : Markers) {
    if (ut::contains(proc.err, marker)) {
      ut::fail(__FILE__, __LINE__,
               "a sanitizer reports an error in " + command + ":\n" + proc.err);
      return;
    }
  }
}

// The index of the entry of NAME in env ("NAME=value"), or env.size().
size_t findEntry(const StringVector &env, const std::string &name) {
  for (size_t i = 0; i < env.size(); ++i) {
    if (!env[i].compare(0, name.size() + 1, name + "="))
      return i;
  }

  return env.size();
}

// The tests run in a defined environment: none of the wrapper configuration of
// the caller may leak in.
void cleanEnvironment() {
  std::vector<std::string> unset;

  for (char **e = environ; *e; ++e) {
    if (!strncmp(*e, "OSXCROSS_", 9) && strncmp(*e, "OSXCROSS_TEST_", 14))
      unset.push_back(std::string(*e, strcspn(*e, "=")));
  }

  for (const std::string &name : unset)
    unsetenv(name.c_str());

  unsetenv("OCDEBUG");
  unsetenv("SDKROOT");
  unsetenv("MACOSX_DEPLOYMENT_TARGET");

  // tools::isTerminal() caches whether stderr is a terminal, and the wrapper
  // colors its messages if it is. Call it once while stderr is not a terminal.
  const int saved = dup(2);
  const int null = open("/dev/null", O_WRONLY);

  if (saved >= 0 && null >= 0) {
    dup2(null, 2);
    tools::isTerminal();
    dup2(saved, 2);
  }

  if (null >= 0)
    close(null);

  if (saved >= 0)
    close(saved);
}

const ut::EnvironmentSetup WrapperEnvironment(cleanEnvironment);

} // unnamed namespace

//
// Run
//

bool Run::has(const std::string &arg) const { return indexOf(arg) >= 0; }

size_t Run::count(const std::string &arg) const {
  return static_cast<size_t>(std::count(args.begin(), args.end(), arg));
}

int Run::indexOf(const std::string &arg) const {
  const StringVector::const_iterator it =
      std::find(args.begin(), args.end(), arg);
  return it == args.end() ? -1 : static_cast<int>(it - args.begin());
}

std::string Run::argAfter(const std::string &arg) const {
  const int index = indexOf(arg);
  return index >= 0 && static_cast<size_t>(index) + 1 < args.size()
             ? args[index + 1]
             : std::string();
}

StringVector Run::allArgsAfter(const std::string &arg) const {
  StringVector values;

  for (size_t i = 0; i + 1 < args.size(); ++i) {
    if (args[i] == arg)
      values.push_back(args[i + 1]);
  }

  return values;
}

bool Run::orderOf(const std::string &first, const std::string &second) const {
  const int a = indexOf(first);
  const int b = indexOf(second);
  return a >= 0 && b >= 0 && a < b;
}

bool Run::hasPrefix(const std::string &prefix) const {
  for (const std::string &arg : args) {
    if (startsWith(arg, prefix))
      return true;
  }

  return false;
}

std::string Run::valueOfPrefix(const std::string &prefix) const {
  for (const std::string &arg : args) {
    if (startsWith(arg, prefix))
      return arg.substr(prefix.size());
  }

  return std::string();
}

std::string Run::firstArgAfter(const std::string &arg) const {
  const int index = indexOf(arg);
  REQUIRE(index >= 0 && static_cast<size_t>(index) + 1 < args.size());
  return args[static_cast<size_t>(index) + 1];
}

bool Run::hasEnv(const std::string &name) const {
  for (const std::string &entry : environment) {
    if (startsWith(entry, name + "="))
      return true;
  }

  return false;
}

std::string Run::env(const std::string &name) const {
  for (const std::string &entry : environment) {
    if (startsWith(entry, name + "="))
      return entry.substr(name.size() + 1);
  }

  return std::string();
}

std::string Run::commandLine() const {
  std::string text = compiler + " (" + argv0 + ")";

  for (const std::string &arg : args)
    text += " " + arg;

  return text;
}

size_t Run::diagnosticLines() const {
  return ut::splitLines(diagnostics).size();
}

//
// Installation
//

namespace {

// Each installation gets its own directory, also if a test creates several.
std::string newInstallationDir() {
  const std::string base = ut::tmpDir();
  std::string pattern = base + "/inst-XXXXXX";
  std::vector<char> buf(pattern.begin(), pattern.end());
  buf.push_back('\0');
  REQUIRE(mkdtemp(buf.data()));
  return buf.data();
}

} // unnamed namespace

Installation::Installation(Flavor flavor)
    : rootDir(newInstallationDir()), bin(rootDir + "/bin"),
      work(rootDir + "/work"), clangVersion("23.1.5"), flavor(flavor) {
  REQUIRE(ut::makeDirs(bin));
  REQUIRE(ut::makeDirs(sdkDir()));
  REQUIRE(ut::makeDirs(work));

  const std::string binary =
      ut::executableDir() + "/wrapper-" + variant(flavor).name;

  // A hard link: the wrapper finds its directory from the path it was
  // started with. Copy the file if the directories are on different
  // file systems.
  if (link(binary.c_str(), (bin + "/wrapper").c_str()) != 0) {
    std::string content;
    REQUIRE(ut::readFile(binary, content));
    REQUIRE(ut::writeFile(bin + "/wrapper", content, 0755));
  }

  linkSDK(defaultSDK());
}

std::string Installation::defaultSDK() const {
  return std::string("MacOSX") + variant(flavor).sdkVersion + ".sdk";
}

std::string Installation::target() const { return variant(flavor).target; }

namespace {

// The architectures that get triple-prefixed tools in the installation: arm64
// and x86_64, if the variant supports them.
StringVector tripleArchs(Flavor flavor) {
  StringVector archs;

  for (const std::string &arch : splitWords(variant(flavor).archs)) {
    if (arch == "arm64" || arch == "x86_64")
      archs.push_back(arch);
  }

  return archs;
}

} // unnamed namespace

std::string Installation::dataSDK(const std::string &name) {
  return ut::dataDir() + "/sdk/" + name;
}

std::string Installation::fakeClangBin(const std::string &version) {
  return ut::dataDir() + "/fake-clang/clang-" + version + "/bin";
}

void Installation::linkSDK(const std::string &dataName,
                           const std::string &installedName) {
  const std::string source =
      dataName[0] == '/' ? dataName : dataSDK(dataName);
  const std::string name = installedName.empty()
                               ? dataName.substr(dataName.rfind('/') + 1)
                               : installedName;
  // Replace an existing SDK of the same name.
  removeSDK(name);
  REQUIRE(ut::makeSymlink(source, sdkDir() + "/" + name));
}

void Installation::makeSDK(const std::string &installedName, bool libcxx) {
  const std::string dir = sdkDir() + "/" + installedName;
  // Through a link made by linkSDK(), the directories would be created in
  // data/sdk, which all tests share.
  removeSDK(installedName);
  REQUIRE(ut::makeDirs(dir + "/usr/include"));
  // The headers of libstdc++ in the SDKs before 10.14 (4.0.0 for 10.5).
  REQUIRE(ut::makeDirs(dir + "/usr/include/c++/4.2.1"));
  REQUIRE(ut::makeDirs(dir + "/usr/include/c++/4.0.0"));

  if (libcxx)
    REQUIRE(ut::makeDirs(dir + "/usr/include/c++/v1"));
}

void Installation::removeSDK(const std::string &installedName) {
  ut::removeAll(sdkDir() + "/" + installedName);
}

void Installation::installTool(const std::string &tool,
                               const std::string &arch) {
  for (const std::string &name : tripleArchs(flavor)) {
    if (!arch.empty() && arch != name)
      continue;

    const std::string path =
        bin + "/" + name + "-apple-" + target() + "-" + tool;
    REQUIRE(ut::makeSymlink("wrapper", path));
  }
}

void Installation::installFakeGCC(const std::string &version) {
  for (const std::string &arch : tripleArchs(flavor)) {
    const std::string triple = arch + "-apple-" + target();

    for (const char *driver : {"gcc", "g++"}) {
      const std::string script =
          "#!/bin/sh\n"
          "# A stand-in for GCC " + version + ".\n"
          "case \"$1\" in\n"
          "  -dumpversion) echo " + version + " ;;\n"
          "  --version) echo \"" + triple + "-" + driver + " (GCC) " +
          version + "\" ;;\n"
          "  -dumpmachine) echo " + triple + " ;;\n"
          "  *) echo \"fake gcc: not a compiler\" 1>&2; exit 1 ;;\n"
          "esac\n";
      REQUIRE(ut::writeFile(bin + "/" + triple + "-base-" + driver, script,
                            0755));
    }
  }

  // The wrapper takes the version from the directory names.
  installGCCLibstdcxx(version);
}

void Installation::installGCCLibstdcxx(const std::string &version) {
  // The wrapper looks for the headers in <root>/<triple>/include/c++/<ver>
  // with aarch64 as the name of arm64, and for the libraries next to them.
  for (const std::string &arch : splitWords(variant(flavor).gccArchs)) {
    const std::string triple = arch + "-apple-" + target();
    REQUIRE(ut::makeDirs(rootDir + "/" + triple + "/include/c++/" + version +
                         "/" + triple));
    REQUIRE(ut::makeDirs(rootDir + "/" + triple + "/lib"));
    REQUIRE(ut::makeDirs(rootDir + "/lib/gcc/" + triple + "/" + version));
  }
}

void Installation::installGCCLibstdcxxI386(const std::string &version) {
  const std::string triple = "x86_64-apple-" + target();
  REQUIRE(ut::makeDirs(rootDir + "/" + triple + "/include/c++/" + version +
                       "/" + triple + "/i386"));
  REQUIRE(ut::makeDirs(rootDir + "/" + triple + "/lib/i386"));
  REQUIRE(ut::makeDirs(rootDir + "/lib/gcc/" + triple + "/" + version +
                       "/i386"));
}

void Installation::useClang(const std::string &version) {
  clangVersion = version;
  clangDir.clear();
}

void Installation::useClangDir(const std::string &binDir) {
  clangDir = binDir;
}

StringVector Installation::baseEnv(const std::string &tool) const {
  StringVector env;
  env.push_back("PATH=" +
                (clangDir.empty() ? fakeClangBin(clangVersion) : clangDir) +
                ":/usr/bin:/bin");
  env.push_back("HOME=" + work);
  env.push_back("TMPDIR=" + work);
  if (!tool.empty()) {
    env.push_back("OSXCROSS_UNIT_TEST=2");
    env.push_back("OSXCROSS_UNIT_TEST_OUTPUT=" + rootDir + "/command");
    env.push_back("OSXCROSS_PROG_NAME=" + tool);
    env.push_back("OCDEBUG=1");
  }
  env.push_back("ASAN_OPTIONS=detect_leaks=0:handle_abort=0");
  env.push_back(tool.empty()
                    ? "UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1"
                    : "UBSAN_OPTIONS=print_stacktrace=1");

  // Lets the wrapper write its coverage data, see "Coverage" in README.md.
  if (const char *profile = getenv("LLVM_PROFILE_FILE"))
    env.push_back(std::string("LLVM_PROFILE_FILE=") + profile);

  return env;
}

namespace {

// The environment with the entries of env: "NAME=value" sets or replaces a
// variable, "NAME" removes it.
StringVector withEntries(StringVector environment, const StringVector &env) {
  for (const std::string &entry : env) {
    const size_t equals = entry.find('=');
    const std::string name = entry.substr(0, equals);
    const size_t at = findEntry(environment, name);

    if (equals == std::string::npos) {
      if (at < environment.size())
        environment.erase(environment.begin() + at);
    } else if (at < environment.size()) {
      environment[at] = entry;
    } else {
      environment.push_back(entry);
    }
  }

  return environment;
}

// The command, for failure messages.
std::string describe(const std::string &name, const StringVector &args) {
  std::string text = name;

  for (const std::string &arg : args)
    text += " " + arg;

  return text;
}

} // unnamed namespace

Run Installation::run(const std::string &tool, const StringVector &args,
                      const StringVector &env) const {
  const StringVector environment = withEntries(baseEnv(tool), env);
  StringVector command;
  command.push_back(bin + "/wrapper");
  command.insert(command.end(), args.begin(), args.end());

  // A command of an earlier run must not be taken for this one.
  ut::removeAll(rootDir + "/command");

  Run result;
  result.proc = runInstalled(command, environment, workDir());
  const std::string text = describe(tool, args);

  if (result.proc.timedOut)
    FAIL(text + " did not end within the timeout");

  if (!result.proc.startError.empty())
    FAIL(text + ": " + result.proc.startError);

  checkSanitizers(text, result.proc);
  parseCommand(result, rootDir + "/command");
  return result;
}

ut::RunResult Installation::exec(const std::string &name,
                                 const StringVector &args,
                                 const StringVector &env) const {
  const std::string path = bin + "/" + name;

  if (!ut::pathExists(path))
    REQUIRE(ut::makeSymlink("wrapper", path));

  StringVector command(1, path);
  command.insert(command.end(), args.begin(), args.end());
  const ut::RunResult result =
      runInstalled(command, withEntries(baseEnv(), env), workDir());
  const std::string text = describe(name, args);

  if (result.timedOut)
    FAIL(text + " did not end within the timeout");

  checkSanitizers(text, result);
  return result;
}

} // namespace harness

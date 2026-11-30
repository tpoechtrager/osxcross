/***********************************************************************
 *  OSXCross Compiler Wrapper                                          *
 *  Copyright (C) 2014-2026 by Thomas Poechtrager                      *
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

/*
 * Debug messages can be enabled by setting 'OCDEBUG' (ENV) to >= 1.
 */

#include "compat.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "tools/tools.h"
#include "tools/process.h"
#include "tools/response-file.h"
#include "commandopts.h"
#include "target.h"
#include "programs/programs.h"
#include "upstream-compiler-option-tables/options.h"

using namespace tools;
using namespace target;

int unitTest = 0;
int debug = 0;

namespace {

//
// Command Line Options
//

namespace commandopts {

// Declared in commandopts.h and upstream-compiler-option-tables/options.h
using ::commandopts::ParsedOption;
using ::commandopts::Parser;
using ::commandopts::ValueMode;
using ::commandopts::ParseMode;
using ::commandopts::PassthroughCompilerOptions;
using ::commandopts::PassthroughClangOptions;
using ::commandopts::PassthroughGCCOptions;

bool versionMin(const ParsedOption &opt) {
  opt.target.deploymentTarget = parseOSVersion(opt.val);

  if (!opt.target.deploymentTarget.matchesString(opt.val))
    warn << "'-mmacosx-version-min=' (" << opt.target.deploymentTarget.str()
         << " != " << opt.val << ")" << warn.endl();

  return true;
}

bool arch(const ParsedOption &opt) {
  if (!strcmp(opt.name, "-arch")) {
    const Arch arch = parseArch(opt.val);

    if (arch == Arch::UNKNOWN_ARCH) {
      err << "'-arch': unknown architecture '" << opt.val << "'"
          << err.endl();
      return false;
    }

    const char *name = getArchName(arch);

    if (strcmp(opt.val, name))
      warn << "'-arch': '" << opt.val << "' != '" << name << "'"
           << warn.endl();

    opt.target.addArch(arch);
  } else if (!strcmp(opt.name, "-m32")) {
    opt.target.mArchBits = 32;
  } else if (!strcmp(opt.name, "-m64")) {
    opt.target.mArchBits = 64;
  } else {
    // -m16, -mx32
    err << "'" << opt.name << "' is not supported" << err.endl();
    return false;
  }

  return true;
}

bool stdlib(const ParsedOption &opt) {
  if (opt.target.isGCC())
    warnExtension("'-stdlib='");

  size_t i = 0;

  for (auto stdlibName : StdlibNames) {
    if (!strcmp(opt.val, stdlibName)) {
      opt.target.stdlib = static_cast<Stdlib>(i);
      break;
    }
    ++i;
  }

  if (i == (sizeof(StdlibNames) / sizeof(StdlibNames[0]))) {
    err << "value of '-stdlib=' must be ";

    for (size_t j = 0; j < i; ++j) {
      err << "'" << StdlibNames[j] << "'";

      if (j == i - 2)
        err << " or ";
      else if (j < i - 2)
        err << ", ";
    }

    err << err.endl();
    return false;
  }

  if (opt.target.isClang() && opt.target.stdlib == Stdlib::GCC_LIBSTDCXX)
    warnExtension("'-stdlib=gcc-libstdc++'");

  return true;
}

// -target <triple> and --target=<triple>. The wrapper builds for macOS only,
// so the triple must be one for macOS; anything else is an error. It is read
// into Target::userTriple and left out: the wrapper passes its own triple
// with the architecture and the version of it (see Target::setup()). Clang
// would otherwise look for the linker under the name of the user's triple.
// The last one counts, as with Clang. GCC does not know the options; for it,
// they are an extension of OSXCross.
bool targetTriple(const ParsedOption &opt) {
  const std::string option =
      std::string(opt.name) + (opt.name[1] == '-' ? "=" : " ") + opt.val;
  AppleTriple triple;

  if (!triple.parse(opt.val)) {
    err << "'" << option << "': " << triple.errorMessage << err.endl();
    return false;
  }

  if (!triple.programName.empty()) {
    err << "'" << option << "': unexpected '" << triple.programName
        << "' after the OS '" << triple.os << "'" << err.endl();
    return false;
  }

  if (opt.target.isGCC())
    warnExtension(opt.name[1] == '-' ? "'--target='" : "'-target'");

  opt.target.userTriple = triple;
  return true;
}

// -mtargetos=<os><version>, a newer form of -mmacosx-version-min that also
// names the OS. The wrapper builds for macOS only, so only macos<version> and
// macosx<version> are accepted; setup() takes the version. The last one
// counts, as with Clang.
bool targetOS(const ParsedOption &opt) {
  if (!parseMacOSName(opt.val).num()) {
    err << "'-mtargetos=" << opt.val << "': expected 'macos<version>' or "
        << "'macosx<version>'" << err.endl();
    return false;
  }

  if (opt.target.isGCC())
    warnExtension("'-mtargetos='");

  opt.target.targetOS = opt.val;
  return true;
}

// -darwin-target-variant and -darwin-target-variant-triple add a Mac
// Catalyst variant, which the wrapper does not support. They are left out
// with a warning; Clang would ignore them with the Darwin triple of the
// wrapper anyway.
bool ignoreTargetVariant(const ParsedOption &opt) {
  warn << "ignoring '" << opt.name << " " << opt.val
       << "': Mac Catalyst is not supported" << warn.endl();
  return true;
}

bool language(const ParsedOption &opt) {
  opt.target.language = opt.val;
  return true;
}

bool useGCCLibstdcxx(const ParsedOption &opt) {
  opt.target.stdlib = Stdlib::GCC_LIBSTDCXX;
  return true;
}

bool compilerPath(const ParsedOption &opt) {
  opt.target.compilerPath = opt.val;
  return true;
}

bool intrinsicPath(const ParsedOption &opt) {
  opt.target.intrinsicPathOption = opt.val;
  return true;
}

bool isysroot(const ParsedOption &opt) {
  opt.target.commandLineIsysroot = opt.val;
  return true;
}

bool sysroot(const ParsedOption &opt) {
  opt.target.commandLineSysroot = opt.val;
  return true;
}

bool noStandardHeaders(const ParsedOption &opt) {
  target::Target &target = opt.target;

  if (!strcmp(opt.name, "-nostdinc++"))
    target.noStdincCXX = true;
  else if (!strcmp(opt.name, "-nostdlibinc"))
    target.noStdlibinc = true;
  else if (!strcmp(opt.name, "-nobuiltininc"))
    target.noBuiltininc = true;
  else if (!strcmp(opt.name, "-resource-dir"))
    target.resourceDirGiven = true;
  else if (!strcmp(opt.name, "-nostdinc") ||
           !strcmp(opt.name, "--no-standard-includes"))
    target.noStdinc = true;
  else {
    err << "'" << opt.name << "' is not handled" << err.endl();
    return false;
  }

  return true;
}

bool noLinking(const ParsedOption &opt) {
  opt.target.linking = false;
  return true;
}

// -Xarch_<arch> <arg> changes <arg> for <arch> only. The wrapper applies the
// SDK, the C++ library and its header setup to all architectures, so the
// options that change them cannot be given per architecture.
bool xarch(const ParsedOption &opt) {
  static const char *const Prefixes[] = {
    "-stdlib=", "--stdlib", "-isysroot", "--sysroot", "-foc-compiler-path=",
    "-foc-intrinsic-path=", "-foc-run-prog="
  };
  static const char *const Names[] = {
    "-nostdinc", "--no-standard-includes", "-nostdlibinc", "-nostdinc++",
    "-nobuiltininc", "-foc-use-gcc-libstdc++"
  };

  const char *arg = *opt.args; // nullptr if -Xarch_<arch> is the last one
  const char *rejected = nullptr;

  if (!arg)
    return true;

  for (const char *prefix : Prefixes) {
    if (!strncmp(arg, prefix, strlen(prefix)))
      rejected = prefix;
  }

  for (const char *name : Names) {
    if (!strcmp(arg, name))
      rejected = name;
  }

  if (!rejected)
    return true;

  err << "'" << opt.name << opt.val << " " << arg << "' is not supported"
      << err.endl();
  note << "osxcross applies '" << std::string(rejected, strcspn(rejected, "="))
       << "' to all architectures (a known limitation)" << note.endl();
  return false;
}

bool runProg(const ParsedOption &opt) {
  auto *prog = program::getProg(opt.val);

  if (!prog)
    exit(EXIT_FAILURE);

  std::vector<char *> args;
  args.push_back(const_cast<char *>(opt.val));

  for (char **progArgs = opt.args; *progArgs; ++progArgs)
    args.push_back(*progArgs);
  args.push_back(nullptr);

  (*prog)(args.size() - 1, args.data(), opt.target);
}

bool checkIncludePath(const ParsedOption &opt) {
#ifndef __APPLE__
  constexpr const char *dangerousIncludePaths[] = { "/usr/include",
                                                    "/usr/local/include" };

  static const bool NoIncludePathWarnings =
      !!getenv("OSXCROSS_NO_INCLUDE_PATH_WARNINGS");

  if (NoIncludePathWarnings)
    return true;

  const char *path = opt.val;
  char *resolved = realpath(path, nullptr);
  const char *resolvedPath = resolved ? resolved : path;

  for (const char *dangerousPath : dangerousIncludePaths) {
    if (!strncmp(resolvedPath, dangerousPath, strlen(dangerousPath))) {
      warn << "possibly dangerous include path specified: '" << opt.name
           << " " << path << "'";

      if (strcmp(path, resolvedPath))
        warn << " (" << resolvedPath << ")";

      warn << warn.endl();

      warnInfo << "you can silence this warning via "
               << "'OSXCROSS_NO_INCLUDE_PATH_WARNINGS=1' (env)"
               << warnInfo.endl();
    }
  }

  free(resolved);
#else
  (void)opt;
#endif

  return true;
}

// The wrapper's own options. parse() adds the options of the compiler that
// take a value (upstream-compiler-option-tables/options.cpp), so that their
// values are not taken as options.
Parser options = {{
  {"-mmacos-version-min", versionMin, ValueMode::EQUALS},
  {"-mmacosx-version-min", versionMin, ValueMode::EQUALS},
  {"-mtargetos", targetOS, ValueMode::EQUALS},
  {"-stdlib", stdlib, ValueMode::EQUALS},
  {"--stdlib", stdlib, ValueMode::SEPARATE | ValueMode::EQUALS},
  {"-arch", arch, ValueMode::SEPARATE},
  {"-m16", arch},
  {"-m32", arch},
  {"-mx32", arch},
  {"-m64", arch},
  {"-x", language, ValueMode::JOINED | ValueMode::SEPARATE, ParseMode::FORWARD},
  {"--language", language, ValueMode::SEPARATE | ValueMode::EQUALS,
   ParseMode::FORWARD},
  {"-foc-use-gcc-libstdc++", useGCCLibstdcxx},
  // Mac Catalyst ("zippered" binaries)
  {"-darwin-target-variant", ignoreTargetVariant, ValueMode::SEPARATE},
  {"-darwin-target-variant-triple", ignoreTargetVariant, ValueMode::SEPARATE},
  // The triple of the user (see Target::userTriple)
  {"-target", targetTriple, ValueMode::SEPARATE},
  {"--target", targetTriple, ValueMode::EQUALS},
  // for internal use only
  {"-foc-run-prog", runProg, ValueMode::EQUALS},
  {"-isystem", checkIncludePath, ValueMode::JOINED | ValueMode::SEPARATE,
   ParseMode::FORWARD},
  {"-icxx-isystem", checkIncludePath, ValueMode::JOINED | ValueMode::SEPARATE,
   ParseMode::FORWARD},
  {"-cxx-isystem", checkIncludePath, ValueMode::JOINED | ValueMode::SEPARATE,
   ParseMode::FORWARD},
  {"-I", checkIncludePath, ValueMode::JOINED | ValueMode::SEPARATE,
   ParseMode::FORWARD},
  {"--include-directory", checkIncludePath,
   ValueMode::SEPARATE | ValueMode::EQUALS, ParseMode::FORWARD},
  {"--include-directory-after", checkIncludePath,
   ValueMode::SEPARATE | ValueMode::EQUALS, ParseMode::FORWARD},
  {"-idirafter", checkIncludePath, ValueMode::JOINED | ValueMode::SEPARATE,
   ParseMode::FORWARD},
  {"-iquote", checkIncludePath, ValueMode::JOINED | ValueMode::SEPARATE,
   ParseMode::FORWARD},
  {"-iframework", checkIncludePath, ValueMode::JOINED | ValueMode::SEPARATE,
   ParseMode::FORWARD},
  {"-F", checkIncludePath, ValueMode::JOINED | ValueMode::SEPARATE,
   ParseMode::FORWARD},

  // The SDK (see Target::determineSDK()). Consumed: setup() passes the SDK
  // in use as -isysroot.
  {"-isysroot", isysroot, ValueMode::JOINED | ValueMode::SEPARATE},
  {"--sysroot", sysroot, ValueMode::SEPARATE | ValueMode::EQUALS},

  // Headers that the compiler adds itself, turned off or chosen by the user
  // (see Target::noStdinc)
  {"-nostdinc", noStandardHeaders, ValueMode::NONE, ParseMode::FORWARD},
  {"--no-standard-includes", noStandardHeaders, ValueMode::NONE,
   ParseMode::FORWARD},
  {"-nostdlibinc", noStandardHeaders, ValueMode::NONE, ParseMode::FORWARD},
  {"-nostdinc++", noStandardHeaders, ValueMode::NONE, ParseMode::FORWARD},
  {"-nobuiltininc", noStandardHeaders, ValueMode::NONE, ParseMode::FORWARD},
  {"-resource-dir", noStandardHeaders,
   ValueMode::SEPARATE | ValueMode::EQUALS, ParseMode::FORWARD},

  // Options after which nothing is linked (see Target::linking)
  {"-c", noLinking, ValueMode::NONE, ParseMode::FORWARD},
  {"--compile", noLinking, ValueMode::NONE, ParseMode::FORWARD},
  {"-E", noLinking, ValueMode::NONE, ParseMode::FORWARD},
  {"--preprocess", noLinking, ValueMode::NONE, ParseMode::FORWARD},
  {"-S", noLinking, ValueMode::NONE, ParseMode::FORWARD},
  {"--assemble", noLinking, ValueMode::NONE, ParseMode::FORWARD},
  {"-M", noLinking, ValueMode::NONE, ParseMode::FORWARD},
  {"--dependencies", noLinking, ValueMode::NONE, ParseMode::FORWARD},
  {"-MM", noLinking, ValueMode::NONE, ParseMode::FORWARD},
  {"--user-dependencies", noLinking, ValueMode::NONE, ParseMode::FORWARD},
  {"-fsyntax-only", noLinking, ValueMode::NONE, ParseMode::FORWARD},
  {"--analyze", noLinking, ValueMode::NONE, ParseMode::FORWARD},
  {"--precompile", noLinking, ValueMode::NONE, ParseMode::FORWARD},
  {"-emit-ast", noLinking, ValueMode::NONE, ParseMode::FORWARD},

  // -Xarch_<arch> <arg>: see xarch()
  {"-Xarch_", xarch, ValueMode::JOINED_AND_SEPARATE, ParseMode::FORWARD},

  // sets a custom path for the compiler
  {"-foc-compiler-path", compilerPath, ValueMode::EQUALS},

  // specifies an additional directory to search when looking for clang's
  // intrinsic paths
  {"-foc-intrinsic-path", intrinsicPath, ValueMode::EQUALS},
}, getDebugLevel() > 0};

bool parse(int argc, char **argv, Target &target) {
  // Options in response files (@<file>) apply as well.
  const responsefile::Syntax syntax = target.isClang()
                                          ? responsefile::Syntax::CLANG
                                          : responsefile::Syntax::GCC;

  responsefile::ExpandedArgs expanded;

  if (!responsefile::expand(argc, argv, syntax, expanded))
    return false;

  target.useResponseFile = expanded.fileExpanded;

  // The compiler's options with a value, so that "-c" in "-o -c" is
  // taken as the file name (upstream-compiler-option-tables/options.cpp)
  options.add(PassthroughCompilerOptions);
  options.add(target.isClang() ? PassthroughClangOptions
                               : PassthroughGCCOptions);

  target.userArgs.reserve(expanded.argc);

  for (int i = 1; i < expanded.argc; ++i) {
    char *arg = expanded.argv[i];

    if (*arg != '-') {
      target.userArgs.push_back(arg);
      continue;
    }

    const char *suffix = nullptr;
    const Parser::Option *entry = options.parse(arg, &suffix);

    if (!entry) {
      target.userArgs.push_back(arg);
      continue;
    }

    const ValueMode mode = entry->valueMode;
    const int firstArg = i;
    const char *val = nullptr;
    int numArgs = 0; // following arguments that belong to the option

    if (hasFlag(mode, ValueMode::REMAINING_ARGS)) {
      numArgs = expanded.argc;
    } else if (hasFlag(mode, ValueMode::JOINED_AND_SEPARATE)) {
      val = suffix;
      numArgs = 1;
    } else if (*suffix == '=' && hasFlag(mode, ValueMode::EQUALS)) {
      val = suffix + 1;
    } else if (*suffix) {
      val = suffix;
    } else if (hasFlag(mode, ValueMode::SEPARATE)) {
      numArgs = entry->numArgs;
      val = expanded.argv[i + 1]; // nullptr after the last argument
    } else if (hasFlag(mode, ValueMode::EQUALS)) {
      err << "expected '" << entry->name << "=<val>' "
          << "instead of '" << arg << "'" << err.endl();
      return false;
    } else if (hasFlag(mode, ValueMode::JOINED)) {
      val = suffix;
    }

    // Only for the wrapper's own options; the compiler reports the others.
    if (entry->fun && (!val || !*val) && mode != ValueMode::NONE &&
        !hasFlag(mode, ValueMode::JOINED_AND_SEPARATE)) {
      err << "missing argument for '" << entry->name << "'" << err.endl();
      return false;
    }

    i = std::min(i + numArgs, expanded.argc - 1);

    options.printDebug(*entry, arg, val);

    if (entry->fun &&
        !entry->fun({target, entry->name, val, &expanded.argv[firstArg + 1]}))
      return false;

    if (hasFlag(entry->parseMode, ParseMode::FORWARD)) {
      for (int j = firstArg; j <= i; ++j)
        target.userArgs.push_back(expanded.argv[j]);
    }
  }

  return true;
}

} // namespace commandopts

// Splits the C++ library off the compiler name: clang++-libc++ becomes
// clang++ with libc++, -stdc++ selects libstdc++ and -gstdc++ the libstdc++
// of ./build_gcc.sh. -stdlib= and -foc-use-gcc-libstdc++ win over the name.
void splitCXXStdlibFromCompilerName(Target &target) {
  static const struct {
    const char *ending;
    Stdlib stdlib;
  } Endings[] = {
    {"-libc++", Stdlib::LIBCXX},
    {"-stdc++", Stdlib::LIBSTDCXX},
    {"-gstdc++", Stdlib::GCC_LIBSTDCXX}
  };

  std::string &name = target.compilerName;

  for (const auto &e : Endings) {
    if (name.size() > strlen(e.ending) && endsWith(name, e.ending)) {
      // The ending is no part of the compiler: clang++-libc++ runs clang++.
      name.resize(name.size() - strlen(e.ending));

      if (target.stdlib == Stdlib::UNSET)
        target.stdlib = e.stdlib;

      return;
    }
  }
}

//
// detectTarget():
//  detect target and setup invocation command
//

// Sets target.triple from the name the wrapper was called as, if it has a
// target: an alias such as o64-clang gives the architecture, a triple such as
// x86_64-apple-darwin24.4-clang all of it. The program name is what follows,
// "clang"; it is empty for an alias alone, such as "o64".
static bool readTargetFromCalledName(const char *calledName,
                                      Target &target) {
  // The alias ends with '-' or the name.
  static const struct {
    const char *name;
    Arch arch;
  } ArchAliases[] = {
    {"o32", Arch::I386},     {"o64", Arch::X86_64}, {"o64h", Arch::X86_64H},
    {"oa64", Arch::ARM64},   {"oa64e", Arch::ARM64E}
  };

  for (const auto &archAlias : ArchAliases) {
    const size_t len = strlen(archAlias.name);
    const char *end = calledName + len;

    if (!strncmp(calledName, archAlias.name, len) && (!*end || *end == '-')) {
      target.triple.arch = archAlias.arch;
      target.triple.programName = *end ? end + 1 : "";
      return true;
    }
  }

  if (!target.triple.parse(calledName, /*allowOnlyDarwinAsOsName=*/true,
                           /*requireProgramNameAfterOsName=*/true)) {
    err << "cannot detect the target from '" << calledName
        << "': " << target.triple.errorMessage << err.endl();
    return false;
  }

  return true;
}

// Sets up the target from the name the wrapper was called as and from the
// command line. A program of the wrapper, such as xcrun, runs instead and
// does not return.
bool detectTarget(int argc, char **argv, Target &target) {
  const char *calledName = getFileName(argv[0]);

  // A program without a target, such as xcrun.
  target.triple.programName = calledName;

  if (auto *prog = program::getProg(calledName))
    (*prog)(argc, argv, target);

  if (!readTargetFromCalledName(calledName, target))
    return false;

  const std::string &programName = target.triple.programName;

  // The compiler, or a program such as xcrun in x86_64-apple-darwin24.4-xcrun.
  // Without one, as in "o64", the default compiler is used.
  if (!programName.empty()) {
    if (programName == "cc") {
      target.compiler = getDefaultCompilerIdentifier();
      target.compilerName = getDefaultCompilerName();
    } else if (programName == "c++") {
      target.compiler = getDefaultCXXCompilerIdentifier();
      target.compilerName = getDefaultCXXCompilerName();
    } else {
      target.compiler = getCompilerIdentifier(programName.c_str());
      target.compilerName = programName;

      if (auto *prog = program::getProg(programName))
        (*prog)(argc, argv, target);
    }
  }

  if (target.triple.os != getDefaultTarget())
    warn << "this wrapper was built for target "
         << "'" << getDefaultTarget() << "'" << warn.endl();

  if (!commandopts::parse(argc, argv, target))
    return false;

  splitCXXStdlibFromCompilerName(target);
  return target.setup();
}

//
// Time
//

// Measures the elapsed time, excluding the time between halt() and resume().
class Benchmark {
  typedef std::chrono::steady_clock Clock;

public:
  Benchmark() : start(Clock::now()) {}

  double getMilliseconds() const {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
  }

  void halt() { haltTime = Clock::now(); }
  void resume() { start += Clock::now() - haltTime; }

private:
  Clock::time_point start;
  Clock::time_point haltTime;
};

} // unnamed namespace

//
// Main routine
//

int main(int argc, char **argv) {
  Benchmark b;
  Target target;
  int rc = -1;

  debug = getDebugLevel();

  if (char *p = getenv("OSXCROSS_UNIT_TEST")) {
    unitTest = atoi(p);

    if ((p = getenv("OSXCROSS_PROG_NAME")))
      argv[0] = p;
  }

  if (!detectTarget(argc, argv, target))
    return 1;

  if (debug) {
    b.halt();

    if (debug >= 2) {
      dbg << "detected target triple: " << target.triple.str() << dbg.endl();
      dbg << "detected compiler: " << target.compilerName << dbg.endl();

      dbg << "detected stdlib: " << getStdlibString(target.stdlib)
          << dbg.endl();

      b.resume();
    }
  }

#ifdef __DragonFly__
  // Escape DragonFlyBSD's weird PFS paths.
  prependEnvVariable("COMPILER_PATH", escapePath(target.execDir));
#else
  prependEnvVariable("COMPILER_PATH", target.execDir);
#endif

  auto printCommand = [&]() {
    std::string in;
    std::string out;

    for (int i = 0; i < argc; ++i) {
      in += argv[i];
      in += " ";
    }

    out += target.compilerPath;

    if (target.compilerPath != target.wrapperArgs[0]) {
      out += " (";
      out += target.wrapperArgs[0];
      out += ") ";
    } else {
      out += " ";
    }

    for (size_t i = 1; i < target.wrapperArgs.size(); ++i) {
      out += target.wrapperArgs[i];
      out += " ";
    }

    for (auto &arg : target.userArgs) {
      out += arg;
      out += " ";
    }

    if (!unitTest)
      dbg << "--> " << in << dbg.endl();

    dbg << "<-- " << out << dbg.endl();
  };

  if (debug) {
    const double ms = b.getMilliseconds();

    if (rc == -1)
      printCommand();

    dbg << "=== time spent in wrapper: " << ms << " ms" << dbg.endl();
  }

  if (unitTest == 2)
    return 0;

  if (rc == -1) {
    StringVector compilerArgs = target.wrapperArgs;
    compilerArgs.insert(compilerArgs.end(), target.userArgs.begin(),
                        target.userArgs.end());

    if (target.useResponseFile)
      responsefile::execProgram(target.compilerPath, compilerArgs);
    else
      process::execProgram(target.compilerPath, compilerArgs);

    if (!debug)
      printCommand();

    return 1;
  }

  return rc;
}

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

#include "compat.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "tools/tools.h"
#include "tools/response-file.h"
#include "driver/commandopts.h"
#include "driver/target/target.h"
#include "programs/programs.h"
#include "driver/upstream-commandopts/options.h"

using namespace tools;
using namespace driver::target;

namespace driver {
namespace commandopts {

//
// Handlers of the wrapper's options
//

namespace {

// Returns the version of -mmacosx-version-min=<val>. Warns if val is not
// written as a version.
OSVersion parseVersionMin(const char *val) {
  const OSVersion version = parseOSVersion(val);

  if (!version.matchesString(val))
    warn << "'-mmacosx-version-min=' (" << version.str() << " != " << val
         << ")" << warn.endl();

  return version;
}

// Returns the version of -mtargetos=<val>. The wrapper builds for macOS
// only, so it accepts only macos<version> and macosx<version>. For any
// other value, it prints an error and returns version 0.
OSVersion parseTargetOS(const char *val) {
  const OSVersion version = parseMacOSName(val);

  if (!version.isSet())
    err << "'-mtargetos=" << val << "': expected 'macos<version>' or "
        << "'macosx<version>'" << err.endl();

  return version;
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

    opt.commandLine.addArch(arch);
  } else if (!strcmp(opt.name, "-m32")) {
    opt.commandLine.mArchBits = 32;
  } else if (!strcmp(opt.name, "-m64")) {
    opt.commandLine.mArchBits = 64;
  } else {
    // -m16, -mx32
    err << "'" << opt.name << "' is not supported" << err.endl();
    return false;
  }

  return true;
}

// -target <triple> and --target=<triple>. The wrapper builds for macOS only,
// so the triple must be one for macOS; anything else is an error. It is read
// into CommandLine::userTriple and left out: the wrapper passes its own triple
// with the architecture and the version of it (see
// Target::buildCompilerCommand()). Clang would otherwise look for the linker
// under the name of the user's triple. The last one counts, as with Clang.
// GCC does not know the options; for it, they are an extension of OSXCross.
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

  opt.commandLine.userTriple = triple;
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

// -mtargetos=<os><version> is a newer form of -mmacosx-version-min that also
// names the OS (see parseTargetOS()). Without -Xarch_, it applies to all
// architectures, hence UNKNOWN_ARCH. xarch() reads it for a single
// architecture.
bool targetOS(const ParsedOption &opt) {
  const OSVersion version = parseTargetOS(opt.val);

  if (!version.isSet())
    return false;

  if (opt.target.isGCC())
    warnExtension("'-mtargetos='");

  opt.commandLine.versionMins.push_back(
      {Arch::UNKNOWN_ARCH, version, opt.val});
  return true;
}

// Without -Xarch_, -mmacosx-version-min= applies to all architectures,
// hence UNKNOWN_ARCH. xarch() reads it for a single architecture.
bool versionMin(const ParsedOption &opt) {
  opt.commandLine.versionMins.push_back(
      {Arch::UNKNOWN_ARCH, parseVersionMin(opt.val), nullptr});
  return true;
}

// Reads the value of -stdlib=, also after -Xarch_, into cxxStdlib. Prints an
// error and returns false if it is none of the known values.
bool readCXXStdlib(const Target &target, const char *value,
                   CXXStdlib &cxxStdlib) {
  if (!parseCXXStdlib(value, cxxStdlib)) {
    const StringVector values = getCXXStdlibStrings();
    err << "value of '-stdlib=' must be ";

    for (size_t i = 0; i < values.size(); ++i) {
      if (i > 0)
        err << (i + 1 == values.size() ? " or " : ", ");
      err << "'" << values[i] << "'";
    }

    err << err.endl();
    return false;
  }

  if (target.isClang() && cxxStdlib == CXXStdlib::GCC_LIBSTDCXX) {
    const std::string option =
        std::string("'-stdlib=") +
        getCXXStdlibString(CXXStdlib::GCC_LIBSTDCXX) + "'";
    warnExtension(option.c_str());
  }

  return true;
}

bool cxxStdlib(const ParsedOption &opt) {
  if (opt.target.isGCC())
    warnExtension("'-stdlib='");

  CXXStdlib value;

  if (!readCXXStdlib(opt.target, opt.val, value))
    return false;

  opt.commandLine.cxxStdlib = value;
  opt.commandLine.cxxStdlibOptions.push_back({Arch::UNKNOWN_ARCH, value});
  return true;
}

bool useGCCLibstdcxx(const ParsedOption &opt) {
  opt.commandLine.cxxStdlib = CXXStdlib::GCC_LIBSTDCXX;
  opt.commandLine.cxxStdlibOptions.push_back(
      {Arch::UNKNOWN_ARCH, CXXStdlib::GCC_LIBSTDCXX});
  return true;
}

bool language(const ParsedOption &opt) {
  opt.commandLine.language = opt.val;
  return true;
}

bool compilerPath(const ParsedOption &opt) {
  opt.commandLine.compilerPath = opt.val;
  return true;
}

bool intrinsicPath(const ParsedOption &opt) {
  opt.commandLine.intrinsicPath = opt.val;
  return true;
}

bool isysroot(const ParsedOption &opt) {
  opt.commandLine.isysroot = opt.val;
  return true;
}

bool sysroot(const ParsedOption &opt) {
  opt.commandLine.sysroot = opt.val;
  return true;
}

bool noStandardHeaders(const ParsedOption &opt) {
  CommandLine &commandLine = opt.commandLine;

  if (!strcmp(opt.name, "-nostdinc++"))
    commandLine.noStdincCXX = true;
  else if (!strcmp(opt.name, "-nostdlibinc"))
    commandLine.noStdlibinc = true;
  else if (!strcmp(opt.name, "-nobuiltininc"))
    commandLine.noBuiltininc = true;
  else if (!strcmp(opt.name, "-resource-dir"))
    commandLine.resourceDirGiven = true;
  else if (!strcmp(opt.name, "-nostdinc") ||
           !strcmp(opt.name, "--no-standard-includes"))
    commandLine.noStdinc = true;
  else {
    err << "'" << opt.name << "' is not handled" << err.endl();
    return false;
  }

  return true;
}

// Records -nostdlib, -nodefaultlibs or -nostdlib++ for arch; UNKNOWN_ARCH
// stands for all architectures.
void addNoStandardLibs(CommandLine &commandLine, const char *name,
                       const Arch arch) {
  if (!strcmp(name, "-nostdlib++"))
    commandLine.noStdlibCXX.push_back(arch);
  else
    commandLine.noDefaultLibs.push_back(arch);
}

bool noStandardLibs(const ParsedOption &opt) {
  addNoStandardLibs(opt.commandLine, opt.name, Arch::UNKNOWN_ARCH);
  return true;
}

bool noLinking(const ParsedOption &opt) {
  opt.commandLine.linking = false;
  return true;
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

// Returns the value that is attached to the name of an option, as parse()
// reads it, such as "/x" for "-I/x" or "12.0" for
// "-mmacosx-version-min=12.0". Returns nullptr if there is none.
const char *getJoinedValue(const Parser::Option &entry, const char *suffix) {
  if (*suffix == '=' && hasFlag(entry.valueMode, ValueMode::EQUALS))
    return suffix + 1;

  if (*suffix)
    return suffix;

  return nullptr;
}

// Returns true for the handlers of options that the wrapper applies to all
// architectures, such as those of the SDK, the C++ library and the headers.
// With Clang, xarch() reads -stdlib= for one architecture.
bool appliesToAllArchs(const OptFun fun) {
  static const OptFun Handlers[] = {
    cxxStdlib, isysroot, sysroot, noStandardHeaders, useGCCLibstdcxx,
    compilerPath, intrinsicPath, runProg
  };

  return std::find(std::begin(Handlers), std::end(Handlers), fun) !=
         std::end(Handlers);
}

// Returns true for the handlers of options that select the architectures or
// the target.
bool selectsTarget(const OptFun fun) {
  return fun == arch || fun == targetTriple;
}

extern Parser options;

// -Xarch_<arch> <arg> passes <arg> to the compiler for <arch> only. xarch()
// looks <arg> up in the wrapper's table, but does not run its handler, which
// would apply the option to all architectures. It stores the deployment
// target of -mmacosx-version-min and -mtargetos= and, for Clang, the C++
// library of -stdlib= and -nostdlib and the like for the architecture, and
// it checks an include path.
// The parser does not pass the pair on, so xarch() adds every pair that it
// accepts to userArgs, except a deployment target and a C++ library.
bool xarch(const ParsedOption &opt) {
  const std::string xarchOption = std::string(opt.name) + opt.val;
  const char *arg = *opt.args; // nullptr if -Xarch_<arch> is the last
                               // argument
  StringVector &userArgs = opt.commandLine.userArgs;

  auto passOn = [&]() {
    userArgs.push_back(xarchOption);

    if (arg)
      userArgs.push_back(arg);

    return true;
  };

  if (!arg || *arg != '-')
    return passOn();

  const char *suffix = nullptr;
  const Parser::Option *entry = options.parse(arg, &suffix);
  const OptFun fun = entry ? entry->fun : nullptr;

  auto refuse = [&](const char *name, const bool allArchs) {
    err << "'" << xarchOption << " " << arg << "' is not supported"
        << err.endl();

    if (allArchs)
      note << "osxcross applies '" << name
           << "' to all architectures (a known limitation)" << note.endl();
    else
      note << "'" << name << "' applies to the whole compiler call, not to "
           << "one architecture" << note.endl();

    return false;
  };

  // Clang 16 and later take a C++ library for each architecture, GCC the one
  // of its architecture (see Target::setCXXStdlibsFromOptions()).
  const bool xarchCXXStdlib =
      (opt.target.isClang() || opt.target.isGCC()) && fun == cxxStdlib;

  if (fun && appliesToAllArchs(fun) && !xarchCXXStdlib)
    return refuse(entry->name, /*allArchs=*/true);

  // GCC rejects -Xarch_ itself and builds one architecture. As an extension,
  // the wrapper reads the deployment target and the C++ library after
  // -Xarch_ for GCC, too, and passes everything else on. Other compilers get
  // -Xarch_ unchanged.
  const bool gccExtension =
      opt.target.isGCC() &&
      (fun == versionMin || fun == targetOS || fun == cxxStdlib);

  if (!opt.target.isClang() && !gccExtension)
    return passOn();

  // The table has -target with a separate value only. Clang ignores
  // -target= or reports it as unused.
  if (!strncmp(arg, "-target=", 8))
    return refuse("-target=", /*allArchs=*/false);

  if (fun && selectsTarget(fun))
    return refuse(entry->name, /*allArchs=*/false);

  if (fun == versionMin || fun == targetOS || xarchCXXStdlib) {
    const char *value = getJoinedValue(*entry, suffix);

    if (!value || !*value) {
      err << "expected '" << xarchOption << " " << entry->name
          << "=<val>' instead of '" << xarchOption << " " << arg << "'"
          << err.endl();
      return false;
    }

    // Accepts the names of -arch, such as aarch64 for arm64.
    const Arch xarchArch = parseArch(opt.val);

    // The option is not passed on, because buildCompilerCommand() passes the
    // options of the C++ library of each architecture.
    if (xarchCXXStdlib) {
      CXXStdlib archCXXStdlib;

      if (!readCXXStdlib(opt.target, value, archCXXStdlib))
        return false;

      if (gccExtension)
        warnExtension(("'" + xarchOption + " " + entry->name + "='").c_str());

      if (xarchArch == Arch::UNKNOWN_ARCH)
        warn << "argument unused during compilation: '" << xarchOption << " "
             << arg << "'" << warn.endl();
      else
        opt.commandLine.cxxStdlibOptions.push_back(
            {xarchArch, archCXXStdlib});

      return true;
    }

    const char *targetOSValue = fun == targetOS ? value : nullptr;
    const OSVersion version =
        targetOSValue ? parseTargetOS(value) : parseVersionMin(value);

    if (targetOSValue && !version.isSet())
      return false;

    if (gccExtension)
      warnExtension(("'" + xarchOption + " " + entry->name + "='").c_str());

    // The option is not passed on, because buildCompilerCommand() passes the
    // deployment target of each architecture.
    if (xarchArch == Arch::UNKNOWN_ARCH)
      warn << "argument unused during compilation: '" << xarchOption << " "
           << arg << "'" << warn.endl();
    else
      opt.commandLine.versionMins.push_back({xarchArch, version,
                                             targetOSValue});

    return true;
  }

  // Clang leaves out its libraries for this architecture only.
  if (fun == noStandardLibs) {
    const Arch xarchArch = parseArch(opt.val);

    if (xarchArch != Arch::UNKNOWN_ARCH)
      addNoStandardLibs(opt.commandLine, entry->name, xarchArch);
  }

  if (fun == checkIncludePath) {
    // A separate value, as in "-I /x", is not checked; Clang rejects it.
    if (const char *path = getJoinedValue(*entry, suffix))
      checkIncludePath(
          {opt.target, opt.commandLine, entry->name, path, opt.args + 1});
  }

  return passOn();
}

//
// Table of the wrapper's options
//

// The wrapper's own options. parse() adds the options of the compiler that
// take a value (upstream-commandopts/options.cpp), so that their values are
// not taken as options.
Parser options = {{
  {"-mmacos-version-min", versionMin, ValueMode::EQUALS},
  {"-mmacosx-version-min", versionMin, ValueMode::EQUALS},
  {"-mtargetos", targetOS, ValueMode::EQUALS},
  {"-stdlib", cxxStdlib, ValueMode::EQUALS},
  {"--stdlib", cxxStdlib, ValueMode::SEPARATE | ValueMode::EQUALS},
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
  // The triple of the user (see CommandLine::userTriple)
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

  // The SDK (see Target::resolveSDK()). Consumed: the wrapper passes the
  // SDK in use as -isysroot.
  {"-isysroot", isysroot, ValueMode::JOINED | ValueMode::SEPARATE},
  {"--sysroot", sysroot, ValueMode::SEPARATE | ValueMode::EQUALS},

  // Headers that the compiler adds itself, turned off or chosen by the user
  // (see CommandLine::noStdinc)
  {"-nostdinc", noStandardHeaders, ValueMode::NONE, ParseMode::FORWARD},
  {"--no-standard-includes", noStandardHeaders, ValueMode::NONE,
   ParseMode::FORWARD},
  {"-nostdlibinc", noStandardHeaders, ValueMode::NONE, ParseMode::FORWARD},
  {"-nostdinc++", noStandardHeaders, ValueMode::NONE, ParseMode::FORWARD},
  {"-nobuiltininc", noStandardHeaders, ValueMode::NONE, ParseMode::FORWARD},
  {"-resource-dir", noStandardHeaders,
   ValueMode::SEPARATE | ValueMode::EQUALS, ParseMode::FORWARD},

  // Libraries that the compiler links itself, turned off by the user (see
  // CommandLine::noDefaultLibs)
  {"-nostdlib", noStandardLibs, ValueMode::NONE, ParseMode::FORWARD},
  {"--no-standard-libraries", noStandardLibs, ValueMode::NONE,
   ParseMode::FORWARD},
  {"-nodefaultlibs", noStandardLibs, ValueMode::NONE, ParseMode::FORWARD},
  {"-nostdlib++", noStandardLibs, ValueMode::NONE, ParseMode::FORWARD},

  // Options after which nothing is linked (see CommandLine::linking)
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
  {"-Xarch_", xarch, ValueMode::JOINED_AND_SEPARATE},

  // sets a custom path for the compiler
  {"-foc-compiler-path", compilerPath, ValueMode::EQUALS},

  // specifies an additional directory to search when looking for clang's
  // intrinsic paths
  {"-foc-intrinsic-path", intrinsicPath, ValueMode::EQUALS},
}, getDebugLevel() > 0};

} // unnamed namespace

//
// Parsing the command line
//

bool parse(int argc, char **argv, Target &target, CommandLine &commandLine) {
  // Options in response files (@<file>) apply as well.
  const responsefile::Syntax syntax = target.isClang()
                                          ? responsefile::Syntax::CLANG
                                          : responsefile::Syntax::GCC;

  responsefile::ExpandedArgs expanded;

  if (!responsefile::expand(argc, argv, syntax, expanded))
    return false;

  commandLine.useResponseFile = expanded.fileExpanded;

  // The compiler's options with a value, so that "-c" in "-o -c" is
  // taken as the file name (upstream-commandopts/options.cpp)
  options.add(PassthroughCompilerOptions);
  if (target.isClang())
    options.add(PassthroughClangOptions);
  else if (target.isGCC())
    options.add(PassthroughGCCOptions);

  commandLine.userArgs.reserve(expanded.argc);

  for (int i = 1; i < expanded.argc; ++i) {
    char *arg = expanded.argv[i];

    if (*arg != '-') {
      commandLine.userArgs.push_back(arg);
      continue;
    }

    const char *suffix = nullptr;
    const Parser::Option *entry = options.parse(arg, &suffix);

    if (!entry) {
      commandLine.userArgs.push_back(arg);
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
    } else if (const char *joined = getJoinedValue(*entry, suffix)) {
      val = joined;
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
        !entry->fun({target, commandLine, entry->name, val,
                     &expanded.argv[firstArg + 1]}))
      return false;

    if (hasFlag(entry->parseMode, ParseMode::FORWARD)) {
      for (int j = firstArg; j <= i; ++j)
        commandLine.userArgs.push_back(expanded.argv[j]);
    }
  }

  return true;
}

} // namespace commandopts
} // namespace driver

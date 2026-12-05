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

#ifndef OSXCROSS_WRAPPER_DRIVER_COMMANDOPTS_H
#define OSXCROSS_WRAPPER_DRIVER_COMMANDOPTS_H

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

#include "tools/tools.h"
#include "tools/toolchain.h"

namespace driver {
namespace target {
struct Target;
} // namespace target
} // namespace driver

// Parsing of the compiler command line (parse() in commandopts.cpp).
namespace driver {
namespace commandopts {

using tools::StringVector;
using namespace tools::toolchain;

//
// Command line
//

// The options of the command line that the wrapper reads, as the user gave
// them. parse() fills it; Target::buildCompilerCommand() only reads it.
struct CommandLine {
  // A -mmacosx-version-min=<version> or -mtargetos=macos<version>, for all
  // architectures or, after -Xarch_<arch>, for one.
  struct VersionMin {
    Arch arch;            // UNKNOWN_ARCH: all architectures
    OSVersion version;    // 0: not a version
    const char *targetOS; // the value of -mtargetos=, such as "macos13";
                          // nullptr: -mmacosx-version-min=
  };

  // A -stdlib= or -foc-use-gcc-libstdc++ for all architectures or, after
  // -Xarch_<arch> (Clang only), a -stdlib= for one.
  struct CXXStdlibOption {
    Arch arch; // UNKNOWN_ARCH: all architectures
    CXXStdlib cxxStdlib;
  };

  //
  // Target
  //
  std::vector<Arch> archs; // -arch, in the given order, each once
  int mArchBits = 0;       // -m32: 32, -m64: 64, the last one counts;
                           // 0: neither
  // -mmacosx-version-min= and -mtargetos=, also after -Xarch_. They are kept
  // in the given order, because for each architecture the last one that
  // applies counts.
  std::vector<VersionMin> versionMins;
  // -target or --target=; its arch is UNKNOWN_ARCH if there is none
  AppleTriple userTriple{Arch::UNKNOWN_ARCH, "", ""};

  //
  // SDK
  //
  std::string isysroot; // -isysroot; empty: not given
  std::string sysroot;  // --sysroot; empty: not given

  //
  // Compiler
  //
  std::string compilerPath;  // -foc-compiler-path=: the directory of the
                             // compiler; empty: not given
  std::string intrinsicPath; // -foc-intrinsic-path=; empty: not given
  // Options for the headers the compiler adds itself. They are passed on, and
  // the wrapper leaves out the headers they turn off or, with -resource-dir,
  // its own path of the built-in headers.
  bool noStdinc = false;         // -nostdinc, --no-standard-includes
  bool noStdlibinc = false;      // -nostdlibinc
  bool noStdincCXX = false;      // -nostdinc++
  bool noBuiltininc = false;     // -nobuiltininc
  bool resourceDirGiven = false; // -resource-dir
  // Options for the libraries the compiler links itself, also after -Xarch_
  // (Clang only). They are passed on, and the wrapper leaves out the
  // libraries they turn off. Each entry is the architecture of one option;
  // UNKNOWN_ARCH: all architectures.
  std::vector<Arch> noDefaultLibs; // -nostdlib, -nodefaultlibs,
                                   // --no-standard-libraries
  std::vector<Arch> noStdlibCXX;   // -nostdlib++

  //
  // C++ standard library
  //
  // -stdlib= or -foc-use-gcc-libstdc++ without -Xarch_. toolname::read()
  // sets it from the tool name before the options are parsed, so that these
  // override it. UNSET: the default decides.
  CXXStdlib cxxStdlib = CXXStdlib::UNSET;
  // -stdlib= and -foc-use-gcc-libstdc++, also -stdlib= after -Xarch_. They
  // are kept in the given order, because for each architecture the last one
  // that applies counts. Without one, cxxStdlib counts.
  std::vector<CXXStdlibOption> cxxStdlibOptions;

  //
  // Arguments
  //
  const char *language = nullptr; // -x <language>; nullptr: not given
  bool linking = true;            // false: -c, -E, -fsyntax-only etc.
                                  // given (see commandopts.cpp)
  StringVector userArgs;          // the arguments for the compiler
  bool useResponseFile = false;   // a response file (@<file>) of the user
                                  // was replaced with its arguments, so
                                  // the compiler gets its arguments in one
                                  // as well

  bool hasUserTriple() const { return userTriple.arch != Arch::UNKNOWN_ARCH; }

  // Adds arch to archs; an arch given again moves to the end.
  void addArch(const Arch arch) {
    archs.erase(std::remove(archs.begin(), archs.end(), arch), archs.end());
    archs.push_back(arch);
  }

  // -x names a precompiled header: c-header, c++-header, ...
  bool isGCH() const {
    return language && (!strcmp(language, "c-header") ||
                        !strcmp(language, "c++-header") ||
                        !strcmp(language, "objective-c-header") ||
                        !strcmp(language, "objective-c++-header"));
  }
};

//
// Value modes and parse modes
//

// How an option takes its value. Flags: JOINED | SEPARATE accepts "-Ifoo"
// and "-I foo".
enum class ValueMode : unsigned {
  NONE = 0,                      // No value, e.g. "-m64".
  JOINED = 1 << 0,               // Value attached, e.g. "-Ifoo".
  EQUALS = 1 << 1,               // Value after '=', e.g. "-stdlib=libc++".
  SEPARATE = 1 << 2,             // Value in the next argument (numArgs
                                 // values), e.g. "-arch arm64".
  JOINED_AND_SEPARATE = 1 << 3,  // Attached value and the next argument,
                                 // e.g. "-Xarch_arm64 -O2".
  REMAINING_ARGS = 1 << 4        // All following arguments ("--").
};

// How an option is spelled and what happens to it. Flags.
enum class ParseMode : unsigned {
  NONE = 0,             // The wrapper consumes the option.
  FORWARD = 1 << 0,     // Pass the option and its value on.
  DOUBLE_DASH = 1 << 1  // "--name" works too (for an option "-name").
};

constexpr ValueMode operator|(const ValueMode a, const ValueMode b) {
  return static_cast<ValueMode>(static_cast<unsigned>(a) |
                                static_cast<unsigned>(b));
}

constexpr ParseMode operator|(const ParseMode a, const ParseMode b) {
  return static_cast<ParseMode>(static_cast<unsigned>(a) |
                                static_cast<unsigned>(b));
}

template <typename Flags>
constexpr bool hasFlag(const Flags flags, const Flags flag) {
  return (static_cast<unsigned>(flags) & static_cast<unsigned>(flag)) != 0;
}

//
// Option parser
//

// Parser for compiler options such as -I, -arch, and -stdlib.
template <typename T> struct OptParser {
  struct Option {
    const char *name;
    size_t nameLen;
    T fun;
    ValueMode valueMode;
    ParseMode parseMode;
    int numArgs; // SEPARATE: number of values

    Option(const char *name, T fun, const ValueMode valueMode = ValueMode::NONE,
           const ParseMode parseMode = ParseMode::NONE, const int numArgs = 1)
        : name(name), nameLen(strlen(name)), fun(fun), valueMode(valueMode),
          parseMode(parseMode), numArgs(numArgs) {}

    // Returns the part of arg after the option name ("" if there is none),
    // or nullptr if arg is not this option.
    const char *match(const char *arg) const {
      if (hasFlag(parseMode, ParseMode::DOUBLE_DASH) && !strncmp(arg, "--", 2))
        ++arg;

      if (strncmp(arg, name, nameLen))
        return nullptr;

      const char *suffix = arg + nameLen;

      // The bare option always matches, so that the caller can report a
      // missing value instead of treating the option as unknown.
      if (!*suffix ||
          (*suffix == '=' && hasFlag(valueMode, ValueMode::EQUALS)) ||
          hasFlag(valueMode, ValueMode::JOINED) ||
          hasFlag(valueMode, ValueMode::JOINED_AND_SEPARATE))
        return suffix;

      return nullptr;
    }
  };

  std::vector<Option> options;
  const bool debug;

  OptParser(std::initializer_list<Option> options, const bool debug)
      : options(options), debug(debug) {}

  OptParser(const std::vector<Option> &options, const bool debug)
      : options(options), debug(debug) {}

  void add(const std::vector<Option> &more) {
    options.insert(options.end(), more.begin(), more.end());
  }

  // Returns the option with the longest name that accepts arg, as Clang
  // does: "-isystem-after" is not "-isystem" with the value "-after". Of
  // names with the same length, the first one in the table wins. suffix is
  // set to the part of arg after the name.
  const Option *parse(const char *arg, const char **suffix) const {
    const Option *match = nullptr;

    for (const Option &option : options) {
      const char *optionSuffix = option.match(arg);

      if (optionSuffix && (!match || optionSuffix > *suffix)) {
        match = &option;
        *suffix = optionSuffix;
      }
    }

    return match;
  }

  // Prints the resolved option, its optional value, and its forwarding policy
  // when debugging was enabled while constructing the parser.
  void printDebug(const Option &option, const char *arg,
                  const char *value) const {
    if (!debug)
      return;

    tools::dbg << "parsed option '" << option.name << "'";

    if (value)
      tools::dbg << " with value '" << value << "'";

    tools::dbg << " from argument '" << arg << "' ("
        << (hasFlag(option.parseMode, ParseMode::FORWARD) ? "forwarded"
                                                           : "consumed")
        << ")" << tools::dbg.endl();
  }
};

//
// Options of the wrapper
//

// An option of the wrapper as parse() found it on the command line.
struct ParsedOption {
  target::Target &target;
  CommandLine &commandLine;
  const char *name; // as in the option table, such as "-x"
  const char *val;  // its value; nullptr if it has none
  char **args;      // the arguments after it
};

// Called for an option of the wrapper (see commandopts.cpp).
typedef bool (*OptFun)(const ParsedOption &opt);

typedef OptParser<OptFun> Parser;

//
// Parsing the command line
//

// Reads the wrapper's options from the command line into commandLine and
// adds the arguments for the compiler to commandLine.userArgs. Response
// files (@<file>) are expanded. target gives the compiler, which some
// options depend on. Returns false after an error.
bool parse(int argc, char **argv, target::Target &target,
           CommandLine &commandLine);

} // namespace commandopts
} // namespace driver

#endif // OSXCROSS_WRAPPER_DRIVER_COMMANDOPTS_H

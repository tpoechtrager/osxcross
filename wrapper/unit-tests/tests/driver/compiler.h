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


#ifndef OSXCROSS_UNIT_TESTS_TESTS_DRIVER_COMPILER_H
#define OSXCROSS_UNIT_TESTS_TESTS_DRIVER_COMPILER_H

// Tool names and checks that the tests of the compiler wrapper share.

#include <string>

#include "framework/harness.h"
#include "framework/test.h"
#include "tests/toolchain-text.h"
#include "tools/toolchain.h"

namespace harness {

const char *const Clang = "x86_64-apple-darwin27.3-clang";
const char *const ClangXX = "x86_64-apple-darwin27.3-clang++";
const char *const ArmClang = "arm64-apple-darwin27.3-clang";
const char *const Gcc = "x86_64-apple-darwin27.3-gcc";
const char *const GccXX = "x86_64-apple-darwin27.3-g++";

// The version after -mmacosx-version-min=; 0.0 if there is none.
inline tools::toolchain::OSVersion deploymentTarget(const Run &run) {
  return tools::toolchain::parseOSVersion(
      run.valueOfPrefix("-mmacosx-version-min=").c_str());
}

// Returns the deployment target of an architecture as written, such as
// "11.0.0" or "10.16". It is the one after -Xarch_<arch>, or the plain
// option if the command has no -Xarch_ at all, or "" if there is none.
inline std::string versionMinFor(const Run &run, const std::string &arch) {
  const std::string option = "-mmacosx-version-min=";
  const int index = run.indexOf("-Xarch_" + arch);

  if (index >= 0 && static_cast<size_t>(index) + 1 < run.args.size() &&
      !run.args[index + 1].compare(0, option.size(), option))
    return run.args[index + 1].substr(option.size());

  if (run.hasPrefix("-Xarch_"))
    return "";

  return run.valueOfPrefix(option);
}

// Reports the signal if one ended the wrapper; its exit status is then -1.
inline void checkNoSignal(const Run &run) {
  if (run.proc.termSignal)
    ut::fail(__FILE__, __LINE__,
             "the wrapper was ended by signal " +
                 std::to_string(run.proc.termSignal));
}

// Checks that the wrapper would start the compiler.
inline void checkSucceeded(const Run &run) {
  checkNoSignal(run);
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK(run.hasCommand);
}

// Checks the error exit of the wrapper: status 1, no command line, and the
// message in the diagnostics.
inline void checkFailed(const Run &run, const std::string &message) {
  checkNoSignal(run);
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK(!run.hasCommand);
  CHECK_CONTAINS(run.diagnostics, message);
}

inline void checkLastInclude(const Run &run, const std::string &expected) {
  const StringVector includes = run.allArgsAfter("-isystem");
  REQUIRE(!includes.empty());
  CHECK_EQ(includes.back(), expected);
}

// How many arguments of the compiler start with prefix.
inline size_t countPrefix(const Run &run, const std::string &prefix) {
  size_t n = 0;

  for (const std::string &arg : run.args) {
    if (arg.compare(0, prefix.size(), prefix) == 0)
      ++n;
  }

  return n;
}

// How many lines of the diagnostics contain text.
inline size_t linesWith(const Run &run, const std::string &text) {
  size_t count = 0;

  for (const std::string &line : ut::splitLines(run.diagnostics)) {
    if (line.find(text) != std::string::npos)
      ++count;
  }

  return count;
}

} // namespace harness

#endif // OSXCROSS_UNIT_TESTS_TESTS_DRIVER_COMPILER_H

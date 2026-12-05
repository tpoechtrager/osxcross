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
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "tools/tools.h"
#include "tools/process.h"
#include "tools/response-file.h"
#include "driver/commandopts.h"
#include "driver/tool-name.h"
#include "driver/target/target.h"
#include "programs/programs.h"

using namespace tools;
using namespace driver::target;
using driver::commandopts::CommandLine;

int unitTest = 0;
int debug = 0;

namespace {

// Debug output: the command line of the wrapper and the one of the compiler,
// in unit tests only the latter. argv[0] of the compiler follows its path if
// the two differ.
void printCommand(int argc, char **argv, const std::string &compilerPath,
                  const StringVector &compilerArgs) {
  std::string in = argv[0];
  std::string out = compilerPath;

  for (int i = 1; i < argc; ++i) {
    in += ' ';
    in += argv[i];
  }

  if (compilerArgs[0] != compilerPath)
    out += " (" + compilerArgs[0] + ")";

  for (size_t i = 1; i < compilerArgs.size(); ++i) {
    out += ' ';
    out += compilerArgs[i];
  }

  if (!unitTest)
    dbg << "--> " << in << dbg.endl();

  dbg << "<-- " << out << dbg.endl();
}

// With OSXCROSS_UNIT_TEST=2, the wrapper writes the command that it would run
// and a few variables for the compiler to the file named by
// OSXCROSS_UNIT_TEST_OUTPUT. All values end with a NUL character: the
// compiler path, argv[0] of the compiler, the number of arguments, the
// arguments, and then each of the variables as NAME=value, or as NAME if it
// is not set. Returns false if the file could not be written.
bool writeUnitTestOutput(const std::string &compilerPath,
                         const StringVector &compilerArgs) {
  const char *path = getenv("OSXCROSS_UNIT_TEST_OUTPUT");

  if (!path)
    return true;

  static const char *const Variables[] = {
    "COMPILER_PATH", "OSXCROSS_GCC_LIBSTDCXX", "OSXCROSS_AS_TARGET_VERSION",
    "SDKROOT", "OSXCROSS_SDKROOT", "MACOSX_DEPLOYMENT_TARGET"
  };

  std::string out;
  auto add = [&out](const std::string &field) {
    out += field;
    out += '\0';
  };

  add(compilerPath);
  add(compilerArgs[0]);
  add(std::to_string(compilerArgs.size() - 1));

  for (size_t i = 1; i < compilerArgs.size(); ++i)
    add(compilerArgs[i]);

  for (const char *name : Variables) {
    const char *value = getenv(name);
    add(value ? std::string(name) + "=" + value : name);
  }

  FILE *file = fopen(path, "wb");
  bool written = false;

  if (file) {
    written = fwrite(out.data(), 1, out.size(), file) == out.size();
    written = fclose(file) == 0 && written;
  }

  if (!written)
    err << "cannot write '" << path << "'" << err.endl();

  return written;
}

} // unnamed namespace

//
// Main routine
//

int main(int argc, char **argv) {
  Benchmark b;
  Target target;
  CommandLine commandLine;
  std::vector<char *> unitTestArgv;

  debug = getDebugLevel();

  if (char *p = getenv("OSXCROSS_UNIT_TEST")) {
    unitTest = atoi(p);

    if ((p = getenv("OSXCROSS_PROG_NAME"))) {
      // Not argv[0] itself: on OpenBSD, the wrapper finds its own path from
      // the argument array of the process, which must keep the real name.
      unitTestArgv.assign(argv, argv + argc);
      unitTestArgv[0] = p;
      unitTestArgv.push_back(nullptr);
      argv = unitTestArgv.data();
    }
  }

  const char *toolName = getFileName(argv[0]);

  // A program without a target, such as xcrun. It does not return.
  target.triple.programName = toolName;

  if (auto *prog = program::getProg(toolName))
    (*prog)(argc, argv, target);

  if (!driver::toolname::read(toolName, target, commandLine))
    return 1;

  // A program with a target, such as x86_64-apple-darwin24.4-xcrun.
  if (auto *prog = program::getProg(target.triple.programName))
    (*prog)(argc, argv, target);

  if (target.triple.os != getDefaultTarget())
    warn << "this wrapper was built for target "
         << "'" << getDefaultTarget() << "'" << warn.endl();

  if (!driver::commandopts::parse(argc, argv, target, commandLine))
    return 1;

  if (!target.buildCompilerCommand(commandLine))
    return 1;

  if (debug) {
    b.halt();

    if (debug >= 2) {
      dbg << "detected target triple: " << target.triple.str() << dbg.endl();
      dbg << "detected compiler: " << target.compilerName << dbg.endl();

      // One library, or the library of each architecture if they differ.
      const std::vector<CXXStdlib> &cxxStdlibs = target.cxxStdlibs;
      dbg << "detected stdlib: ";

      if (std::equal(cxxStdlibs.begin() + 1, cxxStdlibs.end(),
                     cxxStdlibs.begin())) {
        dbg << getCXXStdlibString(cxxStdlibs[0]);
      } else {
        for (size_t i = 0; i < cxxStdlibs.size(); ++i)
          dbg << (i ? ", " : "") << getCXXStdlibString(cxxStdlibs[i]) << " ("
              << getArchName(target.archs[i].arch) << ")";
      }

      dbg << dbg.endl();

      b.resume();
    }
  }

#ifdef __DragonFly__
  // Escape DragonFlyBSD's weird PFS paths.
  prependEnvVariable("COMPILER_PATH", escapePath(target.execDir));
#else
  prependEnvVariable("COMPILER_PATH", target.execDir);
#endif

  if (debug) {
    const double ms = b.getMilliseconds();

    printCommand(argc, argv, target.compilerPath, target.compilerArgs);

    dbg << "=== time spent in wrapper: " << ms << " ms" << dbg.endl();
  }

  if (unitTest == 2) {
    const bool written =
        writeUnitTestOutput(target.compilerPath, target.compilerArgs);
    return written ? 0 : 1;
  }

  // Returns only if the compiler could not be run.
  if (commandLine.useResponseFile)
    responsefile::execProgram(target.compilerPath, target.compilerArgs);
  else
    process::execProgram(target.compilerPath, target.compilerArgs);

  if (!debug)
    printCommand(argc, argv, target.compilerPath, target.compilerArgs);

  return 1;
}

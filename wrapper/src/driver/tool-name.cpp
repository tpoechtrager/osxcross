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

#include <cstring>
#include <string>

#include "tools/tools.h"
#include "driver/commandopts.h"
#include "driver/tool-name.h"
#include "driver/target/target.h"

using namespace tools;
using namespace driver::target;

namespace driver {
namespace toolname {

namespace {

// Sets target.triple from a tool name with a target: an alias such as
// o64-clang gives the architecture, a triple such as
// x86_64-apple-darwin24.4-clang all of it. The program name is what follows,
// "clang"; it is empty for an alias alone, such as "o64".
bool readTarget(const char *toolName, Target &target) {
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
    const char *end = toolName + len;

    if (!strncmp(toolName, archAlias.name, len) && (!*end || *end == '-')) {
      target.triple.arch = archAlias.arch;
      target.triple.programName = *end ? end + 1 : "";
      return true;
    }
  }

  if (!target.triple.parse(toolName, /*allowOnlyDarwinAsOsName=*/true,
                           /*requireProgramNameAfterOsName=*/true)) {
    err << "cannot detect the target from '" << toolName
        << "': " << target.triple.errorMessage << err.endl();
    return false;
  }

  return true;
}

// Sets the compiler from the program name. Without one, as in "o64", the
// default compiler is used.
void readCompiler(Target &target) {
  const std::string &programName = target.triple.programName;

  if (programName.empty())
    return;

  if (programName == "cc") {
    target.compiler = getDefaultCompilerIdentifier();
    target.compilerName = getDefaultCompilerName();
  } else if (programName == "c++") {
    target.compiler = getDefaultCXXCompilerIdentifier();
    target.compilerName = getDefaultCXXCompilerName();
  } else {
    target.compiler = getCompilerIdentifier(programName.c_str());
    target.compilerName = programName;
  }
}

// Splits the C++ library off the compiler name: clang++-libc++ becomes
// clang++ with libc++, -stdc++ selects libstdc++ and -gstdc++ the libstdc++
// of ./build_gcc.sh.
void readCXXStdlib(Target &target, CommandLine &commandLine) {
  static const struct {
    const char *ending;
    CXXStdlib cxxStdlib;
  } Endings[] = {
    {"-libc++", CXXStdlib::LIBCXX},
    {"-stdc++", CXXStdlib::LIBSTDCXX},
    {"-gstdc++", CXXStdlib::GCC_LIBSTDCXX}
  };

  std::string &name = target.compilerName;

  for (const auto &e : Endings) {
    if (name.size() > strlen(e.ending) && endsWith(name, e.ending)) {
      // The ending is no part of the compiler: clang++-libc++ runs clang++.
      name.resize(name.size() - strlen(e.ending));
      commandLine.cxxStdlib = e.cxxStdlib;
      return;
    }
  }
}

} // unnamed namespace

bool read(const char *toolName, Target &target, CommandLine &commandLine) {
  if (!readTarget(toolName, target))
    return false;

  readCompiler(target);
  readCXXStdlib(target, commandLine);
  return true;
}

} // namespace toolname
} // namespace driver

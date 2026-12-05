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

#include <string>

#include "tools/tools.h"
#include "driver/commandopts.h"
#include "driver/target/target.h"

namespace driver {
namespace target {

bool Target::isKnownCompiler() const {
  return toolchain::isKnownCompiler(compiler);
}

bool Target::isCXXDriver() const {
  if (isKnownCompiler())
    return (compiler == Compiler::CLANGXX || compiler == Compiler::GXX);

  return endsWith(compilerName, "++");
}

std::string Target::getToolPath(const std::string &tool) const {
  return getToolPath(triple, tool);
}

std::string Target::getToolPath(const AppleTriple &toolTriple,
                                const std::string &tool) const {
  return execDir + PathDiv + toolTriple.str() + "-" + tool;
}

void Target::setCompilerPath(const CommandLine &commandLine) {
  if (isGCC()) {
    compilerPath = getToolPath("base-" + compilerName);
    compilerArgv0 = triple.str() + "-" + compilerName;
  } else {
    // Clang and unknown compilers are looked up in PATH.
    if (!commandLine.compilerPath.empty()) {
      compilerPath = commandLine.compilerPath + "/" + compilerName;
      compilerArgv0 = compilerName;
    } else {
      compilerPath = findExecutableInPath(compilerName, true, ignoreCCACHE);

      if (compilerPath.empty())
        compilerPath = compilerName;

      compilerArgv0 += compilerName;
    }
  }
}

} // namespace target
} // namespace driver

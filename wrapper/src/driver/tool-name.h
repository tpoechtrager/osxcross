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

#ifndef OSXCROSS_WRAPPER_DRIVER_TOOL_NAME_H
#define OSXCROSS_WRAPPER_DRIVER_TOOL_NAME_H

namespace driver {
namespace target {
struct Target;
} // namespace target
} // namespace driver

// The tool name is the name the wrapper was called as, such as
// x86_64-apple-darwin24.4-clang++-libc++, o64-gcc or o64.
namespace driver {
namespace toolname {

// Reads the target and the compiler from the tool name: sets target.triple
// (with programName, the part after the target, such as "clang++-libc++"),
// target.compiler and target.compilerName. Returns false after an error if
// the name has no target.
bool read(const char *toolName, target::Target &target);

// Splits the C++ library off target.compilerName: clang++-libc++ becomes
// clang++ with libc++, -stdc++ selects libstdc++ and -gstdc++ the libstdc++
// of ./build_gcc.sh. Call it after the options were parsed: -stdlib= and
// -foc-use-gcc-libstdc++ win over the name, and -stdlib=default leaves the
// choice to it.
void readCXXStdlib(target::Target &target);

} // namespace toolname
} // namespace driver

#endif // OSXCROSS_WRAPPER_DRIVER_TOOL_NAME_H

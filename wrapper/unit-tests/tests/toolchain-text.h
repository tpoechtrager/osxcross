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

#ifndef OSXCROSS_UNIT_TESTS_TESTS_TOOLCHAIN_TEXT_H
#define OSXCROSS_UNIT_TESTS_TESTS_TOOLCHAIN_TEXT_H

// How a failed check shows the types of tools/toolchain.h. The function is
// found by argument-dependent lookup, see ut::toText().

#include <string>

#include "tools/toolchain.h"

namespace tools {
namespace toolchain {

inline std::string toText(const OSVersion &version) { return version.str(); }

} // namespace toolchain
} // namespace tools

#endif // OSXCROSS_UNIT_TESTS_TESTS_TOOLCHAIN_TEXT_H

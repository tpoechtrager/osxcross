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

#ifndef OSXCROSS_WRAPPER_TOOLS_TOOLCHAIN_H
#define OSXCROSS_WRAPPER_TOOLS_TOOLCHAIN_H

#include <string>

#include "tools/tools.h"

// Target triples: building them and splitting them into their parts.
namespace tools {
namespace toolchain {

//
// macOS names and versions
//

// The version of a macOS name with a version: 13.2 for "macosx13.2", 13.0 for
// "macos13". 0.0 for anything else, such as "macos", "ios16" or "darwin22".
OSVersion parseMacOSName(const std::string &os);

//
// The GCC installation of ./build_gcc.sh
//

// The architecture in the names of the GCC installation of ./build_gcc.sh
// for code of arch: aarch64 for arm64, x86_64 for x86_64 and i386 (a multilib
// of it). UNKNOWN_ARCH if GCC has none for arch, as for arm64e.
Arch getGCCInstallArch(Arch arch);

//
// AppleTriple
//

// A target triple for macOS, such as x86_64-apple-darwin24.4, and what follows
// it in a program name.
struct AppleTriple {
  // The triple of this build: the default architecture, vendor and Darwin
  // version that build.sh set.
  AppleTriple();
  AppleTriple(Arch arch, const std::string &vendor, const std::string &os);

  // <arch>-<vendor>-<os> without the program name, such as
  // x86_64-apple-darwin24.4.
  std::string str() const;

  // Reads str as <arch>-apple-<os>[-<programName>]. False unless the
  // architecture is known and os starts with darwin, macosx or macos, with a
  // valid version or none; then only errorMessage changes. The names the
  // wrapper is called as need both options: with allowOnlyDarwinAsOsName, os
  // must start with darwin, and with requireProgramNameAfterOsName, a
  // program name must follow.
  bool parse(const char *str, bool allowOnlyDarwinAsOsName = false,
             bool requireProgramNameAfterOsName = false);

  // The architecture, which -arch and -m32 or -m64 of GCC and -target of
  // the user change after the program name.
  Arch arch;
  // The program whose name follows the triple: "clang++" in
  // x86_64-apple-darwin24.4-clang++ and o64-clang++, "xcrun" for xcrun.
  std::string programName;

  // The following members are set only by the constructors and parse(),
  // never directly, so that os and osVersion always agree.
  std::string vendor; // "apple", the only one that is accepted
  std::string os;     // "darwin24.4", "macosx12.3", "macos12"
  // The version of os: 12.3 for macosx12.3; for darwin, the macOS version
  // that belongs to it, 15.4 for darwin24.4. 0.0 if os has none, as in
  // "macos".
  OSVersion osVersion;

  // Why parse() returned false, for a message such as
  // "unknown architecture 'armv7'"; empty if it returned true.
  std::string errorMessage;
};

} // namespace toolchain
} // namespace tools

#endif // OSXCROSS_WRAPPER_TOOLS_TOOLCHAIN_H

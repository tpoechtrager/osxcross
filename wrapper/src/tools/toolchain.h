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

#ifndef OSXCROSS_WRAPPER_TOOLS_TOOLCHAIN_H
#define OSXCROSS_WRAPPER_TOOLS_TOOLCHAIN_H

#include <cstring>
#include <string>

#include "tools/tools.h"

// Compilers, architectures, standard libraries, versions and target
// triples.
namespace tools {
namespace toolchain {

//
// Versions
//

#undef major
#undef minor
#undef patch

struct OSVersion {
  constexpr OSVersion(int major, int minor, int patch = 0)
      : major(major), minor(minor), patch(patch) {}
  constexpr OSVersion() : major(), minor(), patch() {}

  constexpr int num() const {
    return major * 10000 + minor * 100 + patch;
  }

  // False for 0.0.0, which stands for an unknown or missing version.
  constexpr bool isSet() const { return num() != 0; }

  constexpr bool operator>(const OSVersion &osNum) const {
    return num() > osNum.num();
  }

  constexpr bool operator>=(const OSVersion &osNum) const {
    return num() >= osNum.num();
  }

  constexpr bool operator<(const OSVersion &osNum) const {
    return num() < osNum.num();
  }

  constexpr bool operator<=(const OSVersion &osNum) const {
    return num() <= osNum.num();
  }

  constexpr bool operator==(const OSVersion &osNum) const {
    return num() == osNum.num();
  }

  constexpr bool operator!=(const OSVersion &osNum) const {
    return num() != osNum.num();
  }

  // True if versionStr is this version written with as many parts as
  // versionStr has, e.g. "10", "10.9" or "10.9.0" for 10.9.0, but not
  // "10.09".
  bool matchesString(const char *versionStr) const;

  std::string str() const { return shortStr() + "." + std::to_string(patch); }

  std::string shortStr() const {
    return std::to_string(major) + "." + std::to_string(minor);
  }

  std::string majorStr() const { return std::to_string(major); }

  // For messages: Show the patch level only if it is not 0 (12.0, 27.3.1).
  std::string displayStr() const { return patch ? str() : shortStr(); }

  int major;
  int minor;
  int patch;
};

static_assert(OSVersion(10, 6) != OSVersion(10, 5), "");

// The version at the start of osVer: 10.4 for "10.4u.sdk". With strict,
// osVer must be one to three numbers separated by dots and nothing else;
// otherwise the result is 0.0, for example for "10.9beta" or "10,14".
OSVersion parseOSVersion(const char *osVer, bool strict = false);

typedef OSVersion GCCVersion;
inline GCCVersion parseGCCVersion(const char *ver) {
  return parseOSVersion(ver);
}

typedef OSVersion ClangVersion;
inline ClangVersion parseClangVersion(const char *ver) {
  return parseOSVersion(ver);
}

// Returns the clang version from the name of a resource directory, e.g. 18
// for lib/clang/18 or 15.0.7 for lib/clang/15.0.7. Other names such as
// 64bit give 0.0 and are ignored; parseClangVersion() alone would read
// 64bit as clang 64.
ClangVersion parseClangVersionFromDirName(const char *name);

typedef OSVersion LLVMVersion;
inline LLVMVersion parseLLVMVersion(const char *ver) {
  return parseOSVersion(ver);
}

//
// Compilers
//

#undef Compiler
#undef CLANG
#undef CLANGXX
#undef GCC
#undef GXX

enum Compiler : int {
  CLANG,
  CLANGXX,
  GCC,
  GXX,
  UNKNOWN_COMPILER
};

inline Compiler getCompilerIdentifier(const char *compilerName) {
  if (!strncmp(compilerName, "clang++", 7))
    return Compiler::CLANGXX;
  if (!strncmp(compilerName, "clang", 5))
    return Compiler::CLANG;
  if (!strncmp(compilerName, "g++", 3))
    return Compiler::GXX;
  if (!strncmp(compilerName, "gcc", 3))
    return Compiler::GCC;
  return Compiler::UNKNOWN_COMPILER;
}

inline bool isClang(const Compiler compiler) {
  return compiler == Compiler::CLANG || compiler == Compiler::CLANGXX;
}

inline bool isGCC(const Compiler compiler) {
  return compiler == Compiler::GCC || compiler == Compiler::GXX;
}

inline bool isKnownCompiler(const Compiler compiler) {
  return compiler != Compiler::UNKNOWN_COMPILER;
}

constexpr const char *getDefaultCompilerName() {
  return "clang";
}

constexpr Compiler getDefaultCompilerIdentifier() {
  return Compiler::CLANG;
}

constexpr const char *getDefaultCXXCompilerName() {
  return "clang++";
}

constexpr Compiler getDefaultCXXCompilerIdentifier() {
  return Compiler::CLANGXX;
}

//
// Architectures
//

enum Arch {
  ARM64,
  ARM64E,
  I386,
  X86_64,
  X86_64H, // Haswell
  UNKNOWN_ARCH
};

// The name of arch, such as "x86_64"; "unknown" for UNKNOWN_ARCH.
const char *getArchName(Arch arch);

// The architecture of a name such as "x86_64"; UNKNOWN_ARCH if there is none.
// "aarch64" is arm64, and "i486", "i586" and "i686" are i386.
Arch parseArch(const char *arch);

// The architecture that -m32 (bits 32) or -m64 (bits 64) makes of arch, as
// with Clang and GCC: i386 and x86_64 change into each other, and x86_64h
// becomes i386 with -m32. arm64 and arm64e stay with -m64; with -m32, the
// result is UNKNOWN_ARCH, since macOS has no 32-bit ARM.
inline Arch applyArchBits(Arch arch, int bits) {
  switch (arch) {
  case Arch::I386:
    return bits == 64 ? Arch::X86_64 : arch;
  case Arch::X86_64:
  case Arch::X86_64H:
    return bits == 32 ? Arch::I386 : arch;
  case Arch::ARM64:
  case Arch::ARM64E:
    return bits == 32 ? Arch::UNKNOWN_ARCH : arch;
  default:
    return arch;
  }
}

// Returns the first macOS version that runs arch, or 0.0 if there is no
// lower limit. arm64 and arm64e need macOS 11.0, and x86_64h needs 10.8.
inline OSVersion getMinDeploymentTargetForArch(Arch arch) {
  switch (arch) {
  case Arch::X86_64H:
    return OSVersion(10, 8);
  case Arch::ARM64:
  case Arch::ARM64E:
    return OSVersion(11, 0);
  default:
    return OSVersion();
  }
}

//
// C++ standard libraries
//

enum CXXStdlib {
  UNSET,
  LIBCXX,
  LIBSTDCXX,
  GCC_LIBSTDCXX // the libstdc++ of ./build_gcc.sh (-foc-use-gcc-libstdc++)
};

// The value of -stdlib= for cxxStdlib: "default", "libc++", "libstdc++" or
// "gcc-libstdc++". "gcc-libstdc++" is an extension of the wrapper, the same
// as -foc-use-gcc-libstdc++.
const char *getCXXStdlibString(CXXStdlib cxxStdlib);

// Reads a value of -stdlib= into cxxStdlib; false if name is none of them.
bool parseCXXStdlib(const char *name, CXXStdlib &cxxStdlib);

// All values of -stdlib=, in the order of CXXStdlib.
StringVector getCXXStdlibStrings();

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
// for code of arch: "aarch64" for arm64, "x86_64" for x86_64 and i386 (a
// multilib of it). nullptr if GCC has none for arch, as for arm64e.
const char *getGCCInstallArchName(Arch arch);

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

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
  AARCH64,
  ARM64E,
  I386,
  I486,
  I586,
  I686,
  X86_64,
  X86_64H, // Haswell
  UNKNOWN_ARCH
};

constexpr const char *ArchNames[] = {
  "arm64",
  "aarch64",
  "arm64e",
  "i386",
  "i486",
  "i586",
  "i686",
  "x86_64",
  "x86_64h",
  "unknown"
};

constexpr const char *getArchName(Arch arch) {
  return ArchNames[arch];
}

inline Arch parseArch(const char *arch) {
  if (!strcmp(arch, "aarch64")) // treat aarch64 as arm64
    return Arch::ARM64;

  size_t i = 0;
  for (auto archName : ArchNames) {
    if (!strcmp(arch, archName)) {
      return static_cast<Arch>(i);
    }
    ++i;
  }

  return Arch::UNKNOWN_ARCH;
}

// The architecture that -m32 (bits 32) or -m64 (bits 64) makes of arch, as
// with Clang and GCC: i386 and x86_64 change into each other, and x86_64h
// becomes i386 with -m32. arm64 and arm64e stay with -m64; with -m32, the
// result is UNKNOWN_ARCH, since macOS has no 32-bit ARM.
Arch applyArchBits(Arch arch, int bits);

// The oldest macOS version that runs the architecture: 11.0 for arm64 and
// arm64e, 10.8 for x86_64h; 0.0 (no limit) for the others.
constexpr OSVersion getMinDeploymentTargetForArch(Arch arch) {
  return arch == Arch::ARM64 || arch == Arch::ARM64E ? OSVersion(11, 0)
         : arch == Arch::X86_64H                     ? OSVersion(10, 8)
                                                     : OSVersion();
}

//
// Standard libraries
//

enum Stdlib {
  UNSET,
  LIBCXX,
  LIBSTDCXX,
  GCC_LIBSTDCXX // the libstdc++ of ./build_gcc.sh (-foc-use-gcc-libstdc++)
};

// The values of -stdlib=. "gcc-libstdc++" is an extension of the wrapper, the
// same as -foc-use-gcc-libstdc++.
constexpr const char *StdlibNames[] = {
  "default",
  "libc++",
  "libstdc++",
  "gcc-libstdc++"
};

constexpr const char *getStdlibString(Stdlib stdlib) {
  return StdlibNames[stdlib];
}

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

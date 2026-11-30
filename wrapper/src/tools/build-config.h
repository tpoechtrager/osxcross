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

#ifndef OSXCROSS_WRAPPER_TOOLS_BUILD_CONFIG_H
#define OSXCROSS_WRAPPER_TOOLS_BUILD_CONFIG_H

#include <cstdlib>
#include <cstring>
#include <vector>

#include "tools/toolchain.h"

// The values that build.sh set when it built the wrapper.
namespace tools {
namespace buildconfig {

using namespace toolchain;

//
// Triple
//

constexpr const char *getDefaultVendor() { return "apple"; }
constexpr const char *getDefaultTarget() { return OSXCROSS_TARGET; }

//
// Architectures
//

// The architectures that build.sh set for the compiler: SUPPORTED_ARCHS for
// Clang, GCC_TARGET_ARCHS for GCC. Other compilers have none and abort.
inline const char *getSupportedArchsString(Compiler compiler) {
  if (isClang(compiler))
    return OSXCROSS_SUPPORTED_ARCHS;
  if (isGCC(compiler))
    return OSXCROSS_GCC_TARGET_ARCHS;
  abort();
}

// The same as a list; the default architecture is the first one.
std::vector<Arch> getSupportedArchs(Compiler compiler);
Arch getDefaultArch(Compiler compiler);

//
// Deployment target
//

#ifndef OSXCROSS_DEFAULT_DEPLOYMENT_TARGET
#error "OSXCROSS_DEFAULT_DEPLOYMENT_TARGET is not defined"
#endif

inline OSVersion getDefaultDeploymentTarget() {
  return parseOSVersion(OSXCROSS_DEFAULT_DEPLOYMENT_TARGET);
}

//
// Tools and paths
//

constexpr const char *getLinkerVersion() { return OSXCROSS_LINKER_VERSION; }

constexpr const char *getBuildDir() { return OSXCROSS_BUILD_DIR; }

constexpr const char *getLibLTOPath() {
#ifdef OSXCROSS_LIBLTO_PATH
  return OSXCROSS_LIBLTO_PATH;
#else
  return nullptr;
#endif
}

//
// OSXCross
//

constexpr const char *getOSXCrossVersion() {
#ifdef OSXCROSS_VERSION
  return OSXCROSS_VERSION[0] ? OSXCROSS_VERSION : "unknown";
#else
  return "unknown";
#endif
}

constexpr const char *getBuildFlavor() {
#ifdef OSXCROSS_BUILD_FLAVOR
  return OSXCROSS_BUILD_FLAVOR[0] ? OSXCROSS_BUILD_FLAVOR : "unknown";
#else
  return "unknown";
#endif
}

class BuildFlavor {
public:
  BuildFlavor(const char *value = getBuildFlavor()) : type(parse(value)) {}

  bool isStable() const { return type == STABLE; }
  bool isLatest() const { return type == LATEST; }
  bool isLLVM() const { return type == LLVM; }
  bool isValid() const { return type != UNKNOWN_FLAVOR; }

private:
  enum {
    STABLE,
    LATEST,
    LLVM,
    UNKNOWN_FLAVOR
  };

  static int parse(const char *value) {
    if (!value || !*value)
      return UNKNOWN_FLAVOR;
    if (!strcmp(value, "stable"))
      return STABLE;
    if (!strcmp(value, "latest"))
      return LATEST;
    if (!strcmp(value, "llvm"))
      return LLVM;
    return UNKNOWN_FLAVOR;
  }

  int type;
};

} // namespace buildconfig
} // namespace tools

#endif // OSXCROSS_WRAPPER_TOOLS_BUILD_CONFIG_H

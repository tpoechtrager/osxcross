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

#ifndef OSXCROSS_UNIT_TESTS_FRAMEWORK_VARIANTS_H
#define OSXCROSS_UNIT_TESTS_FRAMEWORK_VARIANTS_H

// The wrapper binaries of the driver tests. The table is written by the
// Makefile (obj/variants.cpp), in the order of WRAPPERS there.

#include <cstddef>

namespace harness {

struct VariantInfo {
  const char *name;                    // "stable-sdk27.3"
  const char *flavor;                  // "stable"
  const char *sdkVersion;              // "27.3"
  const char *target;                  // "darwin27.3"
  const char *archs;                   // "arm64 arm64e x86_64 x86_64h"
  const char *gccArchs;                // "aarch64 x86_64"
  const char *defaultDeploymentTarget; // "12.0"
};

extern const VariantInfo Variants[];
extern const size_t VariantCount;

} // namespace harness

#endif // OSXCROSS_UNIT_TESTS_FRAMEWORK_VARIANTS_H

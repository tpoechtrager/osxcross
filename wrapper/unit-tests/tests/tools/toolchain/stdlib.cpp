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

// CXXStdlib: the names of the C++ libraries.

#include <string>

#include "framework/test.h"
#include "tools/toolchain.h"

using namespace tools::toolchain;

TEST("names") {
  CHECK_EQ(getCXXStdlibString(CXXStdlib::UNSET), "default");
  CHECK_EQ(getCXXStdlibString(CXXStdlib::LIBCXX), "libc++");
  CHECK_EQ(getCXXStdlibString(CXXStdlib::LIBSTDCXX), "libstdc++");
  CHECK_EQ(getCXXStdlibString(CXXStdlib::GCC_LIBSTDCXX), "gcc-libstdc++");
}

TEST("parseCXXStdlib of every name gives the library") {
  const CXXStdlib cxxStdlibs[] = {CXXStdlib::UNSET, CXXStdlib::LIBCXX,
                                  CXXStdlib::LIBSTDCXX,
                                  CXXStdlib::GCC_LIBSTDCXX};

  for (const CXXStdlib expected : cxxStdlibs) {
    CXXStdlib cxxStdlib =
        CXXStdlib::LIBCXX == expected ? CXXStdlib::UNSET : CXXStdlib::LIBCXX;
    CHECK(parseCXXStdlib(getCXXStdlibString(expected), cxxStdlib));
    CHECK_EQ(cxxStdlib, expected);
  }
}

TEST("parseCXXStdlib of an unknown name leaves the library alone") {
  for (const char *name : {"", "libc", "libc++ ", "LIBC++", "gcc", "unset",
                           "gcc-libstdc++x", "-stdlib=libc++"}) {
    CXXStdlib cxxStdlib = CXXStdlib::LIBSTDCXX;
    CHECK(!parseCXXStdlib(name, cxxStdlib));
    CHECK_EQ(cxxStdlib, CXXStdlib::LIBSTDCXX);
  }
}

TEST("getCXXStdlibStrings lists all names in the order of CXXStdlib") {
  CHECK_EQ(getCXXStdlibStrings(), (tools::StringVector{"default", "libc++",
                                                    "libstdc++",
                                                    "gcc-libstdc++"}));
}

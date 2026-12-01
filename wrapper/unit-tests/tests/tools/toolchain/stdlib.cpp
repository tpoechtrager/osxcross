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

// Stdlib: the names of the C++ libraries.

#include <string>

#include "framework/test.h"
#include "tools/toolchain.h"

using namespace tools::toolchain;

TEST("names") {
  CHECK_EQ(getStdlibString(Stdlib::UNSET), "default");
  CHECK_EQ(getStdlibString(Stdlib::LIBCXX), "libc++");
  CHECK_EQ(getStdlibString(Stdlib::LIBSTDCXX), "libstdc++");
  CHECK_EQ(getStdlibString(Stdlib::GCC_LIBSTDCXX), "gcc-libstdc++");
}

TEST("parseStdlib of every name gives the library") {
  const Stdlib stdlibs[] = {Stdlib::UNSET, Stdlib::LIBCXX, Stdlib::LIBSTDCXX,
                            Stdlib::GCC_LIBSTDCXX};

  for (const Stdlib expected : stdlibs) {
    Stdlib stdlib = Stdlib::LIBCXX == expected ? Stdlib::UNSET : Stdlib::LIBCXX;
    CHECK(parseStdlib(getStdlibString(expected), stdlib));
    CHECK_EQ(stdlib, expected);
  }
}

TEST("parseStdlib of an unknown name leaves the library alone") {
  for (const char *name : {"", "libc", "libc++ ", "LIBC++", "gcc", "unset",
                           "gcc-libstdc++x", "-stdlib=libc++"}) {
    Stdlib stdlib = Stdlib::LIBSTDCXX;
    CHECK(!parseStdlib(name, stdlib));
    CHECK_EQ(stdlib, Stdlib::LIBSTDCXX);
  }
}

TEST("getStdlibStrings lists all names in the order of Stdlib") {
  CHECK_EQ(getStdlibStrings(), (tools::StringVector{"default", "libc++",
                                                    "libstdc++",
                                                    "gcc-libstdc++"}));
}

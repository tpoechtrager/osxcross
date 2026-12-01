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

// Linked with COVERAGE=1 (-Wl,--wrap=execvp -Wl,--wrap=raise). A program that
// replaces itself with execvp(), or that ends by the signal that it raises
// itself, does not run the code that writes its coverage data. The wrapper
// programs that only start another program (pkg-config, as, ld, ...) would
// show no coverage. This writes the data before the exec and before the
// signal.

#include <unistd.h>

// The names are given by the profile runtime and by ld --wrap.
// NOLINTBEGIN(readability-identifier-naming)
extern "C" {
int __llvm_profile_write_file(void);
int __real_execvp(const char *file, char *const argv[]);
int __real_raise(int sig);

int __wrap_execvp(const char *file, char *const argv[]) {
  __llvm_profile_write_file();
  return __real_execvp(file, argv);
}

int __wrap_raise(int sig) {
  __llvm_profile_write_file();
  return __real_raise(sig);
}
}
// NOLINTEND(readability-identifier-naming)

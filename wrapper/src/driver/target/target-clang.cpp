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

#include "compat.h"

#include <cassert>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

#include "tools/tools.h"
#include "tools/process.h"
#include "driver/commandopts.h"
#include "driver/target/target.h"

namespace driver {
namespace target {

bool Target::isClang() const { return toolchain::isClang(compiler); }

bool Target::findClangIntrinsicHeadersAndVersion(
    const CommandLine &commandLine, std::string &path) {
  assert(isClang());

  auto warnHeadersNotFound = [](const std::string &reason) {
    warn << "cannot find clang intrinsic headers or determine the clang "
            "version: " << reason << warn.endl();
    return false;
  };

  auto warnVersionNotFound = [](const std::string &reason) {
    warn << "cannot determine the clang version: " << reason << warn.endl();
  };

  if (compilerPath.empty())
    return warnHeadersNotFound("compiler path is empty");

  static constexpr const char *IntrinHeader = "xmmintrin.h";

  std::string clangBinDir = compilerPath;
  stripFileName(clangBinDir);

  // Every successful lookup ends here.
  auto found = [&](const std::string &intrinDir, const ClangVersion &cv) {
    path = intrinDir;
    clangVersion = cv;
    return true;
  };

  // Returns <dir>/include or <dir>, whichever contains xmmintrin.h, or an
  // empty string.
  auto findHeaderDir = [](const std::string &dir) -> std::string {
    for (const std::string &d : { dir + "/include", dir }) {
      if (fileExists(d + "/" + IntrinHeader))
        return d;
    }

    return std::string();
  };

  // Looks for <dir>/<version>/include/xmmintrin.h or
  // <dir>/<version>/xmmintrin.h; the highest version wins.
  auto tryDir = [&](const std::string &dir) {
    ClangVersion bestVersion;
    std::string bestPath;

    for (const std::string &file : listFiles(dir)) {
      if (file[0] == '.' || !dirExists(dir + "/" + file))
        continue;

      const ClangVersion cv = parseClangVersionFromDirName(file.c_str());

      if (cv == ClangVersion())
        continue;

      const std::string intrinDir = findHeaderDir(dir + "/" + file);

      if (!intrinDir.empty() && cv > bestVersion) {
        bestVersion = cv;
        bestPath = intrinDir;
      }
    }

    if (bestVersion == ClangVersion())
      return false;

    return found(bestPath, bestVersion);
  };

  std::vector<std::string> dirs;

  // -foc-intrinsic-path is an explicit choice, so it is checked first. It
  // has always been appended to the clang bin directory as it is; that
  // stays, and an absolute path or a relative path without a leading '/'
  // is tried as well.
  const std::string &intrinsicPath = commandLine.intrinsicPath;

  if (!intrinsicPath.empty()) {
    dirs.push_back(clangBinDir + intrinsicPath);

    if (intrinsicPath[0] == '/')
      dirs.push_back(intrinsicPath);
    else
      dirs.push_back(clangBinDir + "/" + intrinsicPath);
  }

  dirs.push_back(clangBinDir + "/../lib/clang");

#ifdef __linux__
#ifdef __x86_64__
  // opensuse uses lib64 instead of lib on x86_64
  dirs.push_back(clangBinDir + "/../lib64/clang");
  // Fedora installs clang into /usr/lib64/llvm*
  dirs.push_back(clangBinDir + "/../../../lib/clang/");
  // Gentoo installs clang into /usr/lib/llvm/version
  dirs.push_back(clangBinDir + "/../../../clang/");
#elif __i386__
  dirs.push_back(clangBinDir + "/../lib32/clang");
#endif
#endif

  dirs.push_back(clangBinDir + "/../include/clang");
  dirs.push_back(clangBinDir + "/usr/include/clang");

  // OSXCROSS_FIND_INTRINSICS_VIA_PRINT_RESOURCE_DIR skips the guesses and
  // goes straight to the last resort below (for tests).
  const bool forceResourceDir =
      getenv("OSXCROSS_FIND_INTRINSICS_VIA_PRINT_RESOURCE_DIR") != nullptr;

  if (!forceResourceDir) {
    for (const std::string &dir : dirs) {
      if (tryDir(dir))
        return true;
    }
  }

  // Last resort: ask the compiler for its resource directory. This covers
  // layouts the guesses above do not know, e.g. NixOS, where bin/clang is a
  // wrapper script in a different store path than the headers. It is only
  // the last resort because it starts clang as a separate process (twice if
  // the version has to come from --version), which is much slower than
  // looking at a few directories, and this runs on every wrapper call.
  if (getDebugLevel() > 0) {
    dbg << (forceResourceDir
                ? "OSXCROSS_FIND_INTRINSICS_VIA_PRINT_RESOURCE_DIR is set"
                : "clang intrinsic headers not found in the known directories; "
                  "clang version could not be determined from them")
        << "; asking '" << compilerPath << " -print-resource-dir'"
        << dbg.endl();
  }

  std::string resourceDir;

  if (!process::getProgramOutput({compilerPath, "-print-resource-dir"},
                                 resourceDir))
    return warnHeadersNotFound("'" + compilerPath +
                               " -print-resource-dir' failed");

  while (!resourceDir.empty() &&
         (resourceDir.back() == '\n' || resourceDir.back() == '\r'))
    resourceDir.pop_back();

  if (resourceDir.empty())
    return warnHeadersNotFound("'" + compilerPath +
                               " -print-resource-dir' returned an empty "
                               "resource directory");

  const std::string intrinDir = findHeaderDir(resourceDir);

  if (intrinDir.empty())
    return warnHeadersNotFound("resource directory '" + resourceDir +
                               "' returned by '" + compilerPath +
                               " -print-resource-dir' contains no "
                               "intrinsic headers");

  // The resource directory is usually <prefix>/lib/clang/<version>.
  ClangVersion cv = parseClangVersionFromDirName(getFileName(resourceDir));

  if (cv == ClangVersion()) {
    // No version in the path (NixOS: .../resource-root), so parse
    // "... clang version X.Y.Z ..." or "Apple LLVM version X.Y.Z" from
    // --version. -dumpversion is not used because Clang < 14 prints 4.2.1.
    static const char *const Needles[] = {
      "clang version ", "Apple LLVM version "
    };
    std::string version;

    if (!process::getProgramOutput({compilerPath, "--version"}, version)) {
      warnVersionNotFound("'" + compilerPath + " --version' failed");
    } else {
      for (const char *needle : Needles) {
        const size_t pos = version.find(needle);

        if (pos != std::string::npos) {
          cv = parseClangVersion(version.c_str() + pos + strlen(needle));
          if (cv != ClangVersion())
            break;
        }
      }

      if (cv == ClangVersion())
        warnVersionNotFound("unrecognized output from '" + compilerPath +
                            " --version'");
    }
  }

  return found(intrinDir, cv);
}

} // namespace target
} // namespace driver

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

#ifndef OSXCROSS_WRAPPER_TOOLS_H
#define OSXCROSS_WRAPPER_TOOLS_H

#include <chrono>
#include <cstddef>
#include <iostream>
#include <string>
#include <vector>

namespace tools {

//
// Misc helper tools
//

typedef std::vector<std::string> StringVector;

inline bool startsWith(const std::string &str, const std::string &start) {
  return str.compare(0, start.size(), start) == 0;
}

inline bool endsWith(const std::string &str, const std::string &end) {
  return str.size() >= end.size() &&
         str.compare(str.size() - end.size(), end.size(), end) == 0;
}

size_t constexpr constexprStrLen(const char *str) {
  return *str ? 1 + constexprStrLen(str + 1) : 0;
}

// Appends the Unicode code point code to out, encoded as UTF-8.
void appendUTF8(std::string &out, unsigned code);

//
// Debugging
//

// The debug level set with OCDEBUG: 0 if it is unset, not a number or
// negative, otherwise its value (1 = debug messages, 2 = more of them).
int getDebugLevel();

//
// Time
//

// Measures the elapsed time, excluding the time between halt() and resume().
class Benchmark {
  typedef std::chrono::steady_clock Clock;

public:
  Benchmark() : start(Clock::now()) {}

  double getMilliseconds() const {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
  }

  void halt() { haltTime = Clock::now(); }
  void resume() { start += Clock::now() - haltTime; }

private:
  Clock::time_point start;
  Clock::time_point haltTime;
};

//
// Terminal text colors
//

bool isTerminal();

// http://stackoverflow.com/a/17469726

enum ColorCode {
  FG_DEFAULT = 39,
  FG_BLACK = 30,
  FG_RED = 31,
  FG_GREEN = 32,
  FG_YELLOW = 33,
  FG_BLUE = 34,
  FG_MAGENTA = 35,
  FG_CYAN = 36,
  FG_LIGHT_GRAY = 37,
  FG_DARK_GRAY = 90,
  FG_LIGHT_RED = 91,
  FG_LIGHT_GREEN = 92,
  FG_LIGHT_YELLOW = 93,
  FG_LIGHT_BLUE = 94,
  FG_LIGHT_MAGENTA = 95,
  FG_LIGHT_CYAN = 96,
  FG_WHITE = 97,
  BG_RED = 41,
  BG_GREEN = 42,
  BG_BLUE = 44,
  BG_DEFAULT = 49
};

class Color {
  ColorCode cc;
public:
  Color(ColorCode cc) : cc(cc) {}
  friend std::ostream &
  operator<<(std::ostream &os, const Color &color) {
    if (isTerminal())
      return os << "\033[" << color.cc << "m";
    return os;
  }
};

//
// Error message helper
//

static class Message {
private:
  const char *msg;
  Color color;
  std::ostream &os;
  bool printPrefix;
public:
  static constexpr char endl() { return '\n'; }
  bool isEndl(char c) { return c == '\n'; }
  template<typename T>
  bool isEndl(T&&) { return false; }
  template<typename T>
  Message &operator<<(T &&v) {
    if (printPrefix) {
      os << Color(FG_DARK_GRAY) << "osxcross: " << color << msg << ": "
         << Color(FG_DEFAULT);
      printPrefix = false;
    }
    if (isEndl(v)) {
      printPrefix = true;
      os << std::endl;
    } else {
      os << v;
    }
    return *this;
  }
  Message(const char *msg, Color color = FG_RED, std::ostream &os = std::cerr)
      : msg(msg), color(color), os(os), printPrefix(true) {}
} warn("warning"), err("error"), dbg("debug", FG_LIGHT_MAGENTA),
  info("info", FG_LIGHT_MAGENTA), warnInfo("info", FG_LIGHT_MAGENTA),
  note("note", FG_LIGHT_MAGENTA);

// Warns that extension, such as "'-stdlib='", is an extension of OSXCross,
// unless OSXCROSS_NO_EXTENSION_WARNINGS is set.
void warnExtension(const char *extension);

//
// Executable path
//

// Directory that contains the running executable, without a trailing '/'.
// Returns an empty string on failure.
std::string getExecutableDir();
// Name of the parent process, for example "tcsh"; "unknown" if it cannot
// be determined.
std::string getParentProcessName();

//
// Environment
//

// Puts val in front of the ':'-separated list in the environment variable
// var ("val:<old value>"), or sets var to val if it is unset.
void prependEnvVariable(const char *var, const std::string &val);
// Puts val behind the ':'-separated list in the environment variable var
// ("<old value>:val"), or sets var to val if it is unset or empty.
void appendEnvVariable(const char *var, const std::string &val);
// Backslash before the characters a shell or a ':'-separated list would
// interpret: " ' \ $ ( ) space ; :
std::string escapePath(const std::string &path);
// Elements of a ':'-separated list such as PATH; empty elements are skipped.
std::vector<std::string> splitPath(const std::string &path);
// Joins the elements with ':', each one escaped with escapePath().
std::string joinPath(const std::vector<std::string> &path);
bool hasPath(const std::vector<std::string> &path, const std::string &dir);

//
// Files and directories
//

constexpr char PathDiv = '/';

// Reads the whole file into content; false if it cannot be opened.
bool getFileContent(const std::string &file, std::string &content);
// Reads everything from fd into content; false on a read error, which can
// leave part of the data in content.
bool getFileContent(int fd, std::string &content);
// Writes all of content to fd; false on a write error, with errno set.
bool writeFileContent(int fd, const std::string &content);

// The directory for temporary files: TMPDIR if it is a writable directory,
// otherwise /tmp.
std::string getTempDir();

bool fileExists(const std::string &file);
bool dirExists(const std::string &dir);
// True if file is a regular file that the current user may execute. A symlink
// is judged by its target; a broken symlink is not executable.
bool isExecutableFile(const std::string &file);
// Names of all entries of a directory, including "." and "..", in the
// order of readdir(); empty if the directory cannot be opened.
std::vector<std::string> listFiles(const std::string &dir);

// Searches the PATH directories for an executable file (see
// isExecutableFile()) named <file> and returns its path, or an empty string
// if there is none. If resolve is true, the path is resolved with realpath(),
// so it has no symlinks. If accept() rejects a match, the search goes on.
std::string
findExecutableInPath(const std::string &file, bool resolve = true,
                     bool (*accept)(const std::string &path) = nullptr);
// accept() for findExecutableInPath(): rejects ccache, for example a
// /usr/lib/ccache/clang symlink that resolves to ccache.
bool ignoreCCACHE(const std::string &path);

void stripFileName(std::string &path);

const char *getFileName(const char *file);
inline const char *getFileName(const std::string &file) {
  return getFileName(file.c_str());
}

// Directory part of a file path: everything before the last '/', "/" for
// a file in the root directory and "." for a name without '/'.
std::string getDirName(const std::string &file);

// path, made absolute with the current directory if it is relative. Unlike
// realpath(), it keeps symlinks.
std::string makeAbsolutePath(const std::string &path);

} // namespace tools

#endif // OSXCROSS_WRAPPER_TOOLS_H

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

#include "framework/test.h"

#include <cstring>

#include "framework/runner.h"

#ifndef UT_SOURCE_DIR
#error "UT_SOURCE_DIR (the wrapper/unit-tests directory) is not defined"
#endif

namespace ut {

namespace {

std::vector<TestCase> &registry() {
  static std::vector<TestCase> tests;
  return tests;
}

std::vector<void (*)()> &environmentSetups() {
  static std::vector<void (*)()> setups;
  return setups;
}

// The path of a file relative to the source directory, if it is below it.
std::string relativePath(const std::string &file) {
  const std::string prefix = std::string(UT_SOURCE_DIR) + "/";

  if (!file.compare(0, prefix.size(), prefix))
    return file.substr(prefix.size());

  return file;
}

} // unnamed namespace

detail::TestState &detail::state() {
  static TestState current;
  return current;
}

const std::vector<TestCase> &registeredTests() { return registry(); }

EnvironmentSetup::EnvironmentSetup(void (*setup)()) {
  environmentSetups().push_back(setup);
}

void setUpEnvironment() {
  for (void (*setup)() : environmentSetups())
    setup();
}

std::string displayPath(const std::string &path) { return relativePath(path); }

std::string suiteOfFile(const std::string &file) {
  std::string path = relativePath(file);

  if (!path.compare(0, 6, "tests/"))
    path.erase(0, 6);

  const size_t dot = path.rfind('.');

  if (dot != std::string::npos && path.find('/', dot) == std::string::npos)
    path.erase(dot);

  return path;
}

detail::Registrar::Registrar(const char *name, const char *xfail,
                             void (*function)(), const char *file, int line) {
  registry().push_back(
      {suiteOfFile(file) + ": " + name, xfail ? xfail : "", function, file,
       line});
}

//
// Printing
//

std::string quote(const std::string &text) {
  static const char Hex[] = "0123456789abcdef";
  std::string out = "\"";

  for (const char c : text) {
    const unsigned char u = static_cast<unsigned char>(c);

    switch (c) {
    case '"':
      out += "\\\"";
      break;
    case '\\':
      out += "\\\\";
      break;
    case '\n':
      out += "\\n";
      break;
    case '\r':
      out += "\\r";
      break;
    case '\t':
      out += "\\t";
      break;
    default:
      if (u < 0x20 || u >= 0x7F) {
        out += "\\x";
        out += Hex[u >> 4];
        out += Hex[u & 15];
      } else {
        out += c;
      }
    }
  }

  return out + "\"";
}

std::string quoteBytes(const std::string &data) {
  static const char Hex[] = "0123456789abcdef";
  std::string out = "\"";

  for (const char c : data) {
    const unsigned char u = static_cast<unsigned char>(c);

    if (u == '"' || u == '\\' || u < 0x20 || u >= 0x7F) {
      out += "\\x";
      out += Hex[u >> 4];
      out += Hex[u & 15];
    } else {
      out += c;
    }
  }

  return out + "\"";
}

std::string toText(const char *value) {
  return value ? quote(value) : "(null)";
}

std::string toText(char value) {
  if (value == '\'')
    return "'\\''";

  if (value == '"')
    return "'\"'";

  const std::string text = quote(std::string(1, value));
  return "'" + text.substr(1, text.size() - 2) + "'";
}

//
// Checks
//

void fail(const char *file, int line, const std::string &message) {
  detail::TestState &c = detail::state();
  ++c.failures;
  c.messages += "  " + relativePath(file) + ":" + std::to_string(line) +
                ": " + message + "\n";

  if (!c.contexts.empty()) {
    c.messages += "    context: ";

    for (size_t i = 0; i < c.contexts.size(); ++i)
      c.messages += (i ? ", " : "") + c.contexts[i];

    c.messages += "\n";
  }
}

Context::Context(const std::string &text) {
  detail::state().contexts.push_back(text);
}

Context::~Context() { detail::state().contexts.pop_back(); }

bool detail::isEqual(const char *a, const char *b) {
  if (!a || !b)
    return a == b;

  return !strcmp(a, b);
}

bool detail::check(const char *file, int line, bool value, const char *expr) {
  if (!value)
    fail(file, line, std::string("CHECK(") + expr + ")");

  return value;
}

bool detail::requireTrue(const char *file, int line, bool value,
                         const char *expr) {
  if (!value) {
    fail(file, line, std::string("REQUIRE(") + expr + ")");
    throw Abort();
  }

  return true;
}

bool contains(const std::string &text, const std::string &part) {
  return text.find(part) != std::string::npos;
}

size_t countOf(const std::string &text, const std::string &part) {
  size_t count = 0;

  if (part.empty())
    return 0;

  for (size_t pos = text.find(part); pos != std::string::npos;
       pos = text.find(part, pos + part.size()))
    ++count;

  return count;
}

std::vector<std::string> splitLines(const std::string &text) {
  std::vector<std::string> lines;
  size_t start = 0;

  while (start < text.size()) {
    size_t end = text.find('\n', start);

    if (end == std::string::npos)
      end = text.size();

    lines.push_back(text.substr(start, end - start));
    start = end + 1;
  }

  return lines;
}

bool detail::checkContains(const char *file, int line, const char *exprText,
                           const char *exprPart, const std::string &text,
                           const std::string &part, bool expectContained) {
  if (contains(text, part) == expectContained)
    return true;

  fail(file, line,
       std::string("CHECK_") + (expectContained ? "" : "NOT_") + "CONTAINS(" +
           exprText + ", " + exprPart + ")\n    text: " + quote(text) +
           "\n    part: " + quote(part));
  return false;
}

} // namespace ut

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

#ifndef OSXCROSS_UNIT_TESTS_FRAMEWORK_TEST_H
#define OSXCROSS_UNIT_TESTS_FRAMEWORK_TEST_H

// A small test framework (C++11): self-registering tests and checks that
// print both values. The helpers for files, environment and output are in
// files.h, the process runner and EXPECT_EXIT in process.h.

#include <cstddef>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

namespace ut {

//
// Value printing
//

// The text of a value for a failure message: strings in quotes with
// non-printable characters escaped, numbers as decimals. A type can have its
// own toText() in the namespace of the type, which is found by argument-
// dependent lookup.
std::string quote(const std::string &text);

// Quotes data as scripts/gen-fixtures.py does in the expected values of the
// fixtures: in double quotes, with '"', '\\', control characters and the bytes
// from 0x7F on written as \xNN.
std::string quoteBytes(const std::string &data);

inline std::string toText(const std::string &value) { return quote(value); }
std::string toText(const char *value);
inline std::string toText(char *value) {
  return toText(static_cast<const char *>(value));
}
inline std::string toText(bool value) { return value ? "true" : "false"; }
inline std::string toText(std::nullptr_t) { return "nullptr"; }
// A character as 'x', escaped if it is not printable.
std::string toText(char value);

template <typename T>
typename std::enable_if<std::is_enum<T>::value, std::string>::type
toText(const T &value) {
  return std::to_string(static_cast<long long>(value));
}

template <typename T>
typename std::enable_if<std::is_integral<T>::value &&
                            !std::is_same<T, bool>::value &&
                            !std::is_same<T, char>::value &&
                            std::is_signed<T>::value,
                        std::string>::type
toText(const T &value) {
  return std::to_string(static_cast<long long>(value));
}

template <typename T>
typename std::enable_if<std::is_integral<T>::value &&
                            !std::is_same<T, bool>::value &&
                            !std::is_same<T, char>::value &&
                            !std::is_signed<T>::value,
                        std::string>::type
toText(const T &value) {
  return std::to_string(static_cast<unsigned long long>(value));
}

template <typename T>
typename std::enable_if<std::is_floating_point<T>::value, std::string>::type
toText(const T &value) {
  std::ostringstream oss;
  oss.precision(17);
  oss << value;
  return oss.str();
}

template <typename T>
std::string toText(const std::vector<T> &values) {
  std::string text = "[";

  for (size_t i = 0; i < values.size(); ++i) {
    if (i)
      text += ", ";

    text += toText(values[i]);
  }

  return text + "]";
}

//
// Checks
//

// Records a failure of the running test and prints it. file:line is where
// the check is.
void fail(const char *file, int line, const std::string &message);

// Thrown by REQUIRE(), FAIL() and SKIP() to end the test.
struct Abort {};

struct Skip {
  std::string reason;
};

// Adds text to every failure that is recorded while the object exists, for
// example to name the row in a loop over a table:
//   ut::Context context("darwin=" + std::string(row.darwin));
class Context {
public:
  explicit Context(const std::string &text);
  ~Context();

  Context(const Context &) = delete;
  Context &operator=(const Context &) = delete;
};

bool contains(const std::string &text, const std::string &part);
// A static object of this type registers a function that prepares the
// environment for the tests of one program. The test program runs these
// functions first, before it reads its options. A test program that a test
// starts runs them again.
struct EnvironmentSetup {
  explicit EnvironmentSetup(void (*setup)());
};

// How often part is found in text (without overlapping).
size_t countOf(const std::string &text, const std::string &part);
// Splits text at '\n'. A final line without '\n' counts; the empty text has
// no lines.
std::vector<std::string> splitLines(const std::string &text);

namespace detail {

// Registers a test before main() runs. xfail is nullptr for a normal test,
// otherwise a description of the bug. The name of the suite is made from the
// file, see runner.h.
struct Registrar {
  Registrar(const char *name, const char *xfail, void (*function)(),
            const char *file, int line);
};

// Compares integers of different signedness without sign-compare warnings and
// without converting a negative number to a large unsigned one.
template <typename T> bool isNegative(const T &value, std::true_type) {
  return value < 0;
}

template <typename T> bool isNegative(const T &, std::false_type) {
  return false;
}

template <typename A, typename B>
typename std::enable_if<std::is_integral<A>::value &&
                            std::is_integral<B>::value,
                        bool>::type
isEqual(const A &a, const B &b) {
  if (isNegative(a, std::is_signed<A>()) || isNegative(b, std::is_signed<B>()))
    return isNegative(a, std::is_signed<A>()) &&
           isNegative(b, std::is_signed<B>()) &&
           static_cast<long long>(a) == static_cast<long long>(b);

  return static_cast<unsigned long long>(a) ==
         static_cast<unsigned long long>(b);
}

template <typename A, typename B>
typename std::enable_if<!(std::is_integral<A>::value &&
                          std::is_integral<B>::value),
                        bool>::type
isEqual(const A &a, const B &b) {
  return a == b;
}

// Strings: a const char * is compared by content, nullptr only equals
// nullptr.
bool isEqual(const char *a, const char *b);
inline bool isEqual(char *a, const char *b) {
  return isEqual(static_cast<const char *>(a), b);
}
inline bool isEqual(const char *a, char *b) {
  return isEqual(a, static_cast<const char *>(b));
}
inline bool isEqual(const std::string &a, const char *b) {
  return b && a == b;
}
inline bool isEqual(const char *a, const std::string &b) {
  return a && b == a;
}

bool check(const char *file, int line, bool value, const char *expr);
bool requireTrue(const char *file, int line, bool value, const char *expr);

template <typename A, typename B>
bool checkEq(const char *file, int line, const char *exprA, const char *exprB,
             const A &a, const B &b, bool expectEqual) {
  if (isEqual(a, b) == expectEqual)
    return true;

  fail(file, line,
       std::string("CHECK_") + (expectEqual ? "EQ" : "NE") + "(" + exprA +
           ", " + exprB + ")\n    left:  " + toText(a) + "\n    right: " +
           toText(b));
  return false;
}

bool checkContains(const char *file, int line, const char *exprText,
                   const char *exprPart, const std::string &text,
                   const std::string &part, bool expectContained);

} // namespace detail

#define UT_CONCAT2(a, b) a##b
#define UT_CONCAT(a, b) UT_CONCAT2(a, b)

#define UT_DEFINE_TEST(name, xfail)                                          \
  static void UT_CONCAT(utTest, __LINE__)();                                 \
  static ::ut::detail::Registrar UT_CONCAT(utRegistrar, __LINE__)(           \
      name, xfail, UT_CONCAT(utTest, __LINE__), __FILE__, __LINE__);         \
  static void UT_CONCAT(utTest, __LINE__)()

// TEST("name") { ... }
// The name of the suite is the path of the file below tests/ without the
// extension, so the test is listed as "compiler/arch: name".
#define TEST(name) UT_DEFINE_TEST(name, nullptr)

// A test of a known bug. It checks the correct behavior, so it fails until the
// bug is fixed, and the runner counts the failure as xfail. Once the bug is
// fixed, the test passes, the runner reports xpass as an error, and the marker
// must be removed.
//   TEST_XFAIL("description of the bug", "name") { ... }
#define TEST_XFAIL(reason, name) UT_DEFINE_TEST(name, reason)

// Ends the test as skipped, for example because optional data is missing.
#define SKIP(reason) throw ::ut::Skip{reason}

#define CHECK(expr) ::ut::detail::check(__FILE__, __LINE__, !!(expr), #expr)
#define CHECK_EQ(a, b)                                                       \
  ::ut::detail::checkEq(__FILE__, __LINE__, #a, #b, (a), (b), true)
#define CHECK_NE(a, b)                                                       \
  ::ut::detail::checkEq(__FILE__, __LINE__, #a, #b, (a), (b), false)
// Like CHECK, but ends the test if it fails.
#define REQUIRE(expr)                                                        \
  ::ut::detail::requireTrue(__FILE__, __LINE__, !!(expr), #expr)
// Prints a message (as a failure) and ends the test.
#define FAIL(message)                                                        \
  do {                                                                       \
    ::ut::fail(__FILE__, __LINE__, (message));                               \
    throw ::ut::Abort();                                                     \
  } while (0)

#define CHECK_CONTAINS(text, part)                                           \
  ::ut::detail::checkContains(__FILE__, __LINE__, #text, #part, (text),      \
                              (part), true)
#define CHECK_NOT_CONTAINS(text, part)                                       \
  ::ut::detail::checkContains(__FILE__, __LINE__, #text, #part, (text),      \
                              (part), false)

} // namespace ut

#endif // OSXCROSS_UNIT_TESTS_FRAMEWORK_TEST_H

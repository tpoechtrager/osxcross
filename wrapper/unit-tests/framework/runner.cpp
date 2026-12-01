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

#include "framework/runner.h"

#include <chrono>
#include <exception>
#include <map>

#include "framework/files.h"
#include "framework/test.h"

namespace ut {

namespace {

double nowSeconds() {
  return std::chrono::duration<double>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

} // unnamed namespace

bool nameMatches(const std::string &name,
                 const std::vector<std::string> &filters) {
  if (filters.empty())
    return true;

  for (const std::string &filter : filters) {
    if (filter.empty())
      continue;

    if (filter[filter.size() - 1] != ':') {
      if (name.find(filter) != std::string::npos)
        return true;

      continue;
    }

    // The suite is the part before ": "; it is named by its whole path or
    // by the last parts of it.
    const std::string suite = filter.substr(0, filter.size() - 1);
    const std::string nameSuite = name.substr(0, name.find(": "));

    if (nameSuite == suite ||
        (nameSuite.size() > suite.size() &&
         !nameSuite.compare(nameSuite.size() - suite.size(), suite.size(),
                            suite) &&
         nameSuite[nameSuite.size() - suite.size() - 1] == '/'))
      return true;
  }

  return false;
}

std::string duplicateNames(const std::vector<TestCase> &tests) {
  std::map<std::string, const TestCase *> seen;
  std::string message;

  for (const TestCase &test : tests) {
    const auto inserted = seen.insert(std::make_pair(test.name, &test));

    if (!inserted.second) {
      message += "unit-tests: two tests are named '" + test.name + "':\n  " +
                 displayPath(inserted.first->second->file) + ":" +
                 std::to_string(inserted.first->second->line) + "\n  " +
                 displayPath(test.file) + ":" + std::to_string(test.line) +
                 "\n";
    }
  }

  return message;
}

TestResult runOneTest(const TestCase &test) {
  detail::TestState &c = detail::state();
  c = detail::TestState();
  c.name = test.name;

  TestResult result;
  result.name = test.name;
  bool skipped = false;
  std::string skipReason;
  const double start = nowSeconds();

  try {
    test.function();
  } catch (const Abort &) {
  } catch (const Skip &skip) {
    skipped = true;
    skipReason = skip.reason;
  } catch (const std::exception &e) {
    fail(test.file.c_str(), test.line,
         std::string("uncaught exception: ") + e.what());
  } catch (...) {
    fail(test.file.c_str(), test.line, "uncaught exception");
  }

  result.milliseconds = static_cast<int>((nowSeconds() - start) * 1000);
  result.details = c.messages;

  if (skipped) {
    result.outcome = Outcome::SKIPPED;
    result.details = skipReason;

    if (c.tmpCreated)
      removeAll(c.tmp);

    return result;
  }

  if (!test.xfail.empty())
    result.outcome = c.failures ? Outcome::XFAIL : Outcome::XPASS;
  else
    result.outcome = c.failures ? Outcome::FAILED : Outcome::PASSED;

  if (c.tmpCreated) {
    if (result.outcome == Outcome::FAILED)
      result.keptDirectory = c.tmp;
    else
      removeAll(c.tmp);
  }

  return result;
}

} // namespace ut

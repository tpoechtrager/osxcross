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

// driver::commandopts::OptParser: finding the option that an argument of the
// compiler belongs to, and how the option takes its value.

#include <string>
#include <vector>

#include "driver/commandopts.h"
#include "framework/files.h"
#include "framework/test.h"

using namespace driver::commandopts;

namespace {

typedef OptParser<int> IntParser;

// The id (the function of the option) and the rest of the argument that the
// parser finds, as "id:suffix"; "none" if there is no option.
std::string parse(const IntParser &parser, const char *arg) {
  const char *suffix = "unset";
  const IntParser::Option *option = parser.parse(arg, &suffix);

  if (!option)
    return "none";

  return std::to_string(option->fun) + ":" + suffix;
}

const ValueMode Joined = ValueMode::JOINED;
const ValueMode Equals = ValueMode::EQUALS;
const ValueMode Separate = ValueMode::SEPARATE;
const ValueMode JoinedAndSeparate = ValueMode::JOINED_AND_SEPARATE;

} // unnamed namespace

//
// Flags
//

TEST("value modes combine as flags") {
  const ValueMode both = Joined | Separate;
  CHECK(hasFlag(both, Joined));
  CHECK(hasFlag(both, Separate));
  CHECK(!hasFlag(both, Equals));
  CHECK(!hasFlag(both, JoinedAndSeparate));
  CHECK(!hasFlag(ValueMode::NONE, Joined));
  CHECK(!hasFlag(ValueMode::NONE, ValueMode::NONE));
  CHECK(hasFlag(Equals | Separate | Joined, Equals));
  CHECK(hasFlag(ValueMode::REMAINING_ARGS, ValueMode::REMAINING_ARGS));
}

TEST("parse modes combine as flags") {
  const ParseMode both = ParseMode::FORWARD | ParseMode::DOUBLE_DASH;
  CHECK(hasFlag(both, ParseMode::FORWARD));
  CHECK(hasFlag(both, ParseMode::DOUBLE_DASH));
  CHECK(!hasFlag(ParseMode::FORWARD, ParseMode::DOUBLE_DASH));
  CHECK(!hasFlag(ParseMode::NONE, ParseMode::FORWARD));
}

TEST("an option has defaults") {
  const IntParser::Option option("-x", 1);
  CHECK_EQ(option.nameLen, 2);
  CHECK(option.valueMode == ValueMode::NONE);
  CHECK(option.parseMode == ParseMode::NONE);
  CHECK_EQ(option.numArgs, 1);
  CHECK_EQ(option.fun, 1);
}

//
// Matching
//

TEST("an option without a value matches only itself") {
  const IntParser parser({{"-m64", 1}}, false);
  CHECK_EQ(parse(parser, "-m64"), "1:");
  CHECK_EQ(parse(parser, "-m64x"), "none");
  CHECK_EQ(parse(parser, "-m64=1"), "none");
  CHECK_EQ(parse(parser, "-m6"), "none");
  CHECK_EQ(parse(parser, "m64"), "none");
  CHECK_EQ(parse(parser, "--m64"), "none");
  CHECK_EQ(parse(parser, "-M64"), "none");
  CHECK_EQ(parse(parser, ""), "none");
  CHECK_EQ(parse(parser, "-"), "none");
}

TEST("a joined value follows the name") {
  const IntParser parser({{"-I", 1, Joined}}, false);
  CHECK_EQ(parse(parser, "-I"), "1:");
  CHECK_EQ(parse(parser, "-Ifoo"), "1:foo");
  CHECK_EQ(parse(parser, "-I/usr/include"), "1:/usr/include");
  CHECK_EQ(parse(parser, "-I=foo"), "1:=foo");
  CHECK_EQ(parse(parser, "-I "), "1: ");
  CHECK_EQ(parse(parser, "-i"), "none");
  CHECK_EQ(parse(parser, "I"), "none");
}

TEST("a value after = is not part of the joined form") {
  const IntParser parser({{"-stdlib", 1, Equals}}, false);
  CHECK_EQ(parse(parser, "-stdlib"), "1:");
  CHECK_EQ(parse(parser, "-stdlib=libc++"), "1:=libc++");
  CHECK_EQ(parse(parser, "-stdlib="), "1:=");
  CHECK_EQ(parse(parser, "-stdlibx"), "none");
  CHECK_EQ(parse(parser, "-stdlibcpp"), "none");
  CHECK_EQ(parse(parser, "-stdlib libc++"), "none");
}

TEST("a separate value is in the next argument") {
  const IntParser parser({{"-arch", 1, Separate}}, false);
  // The option matches by itself; the caller takes the next argument.
  CHECK_EQ(parse(parser, "-arch"), "1:");
  CHECK_EQ(parse(parser, "-archx"), "none");
  CHECK_EQ(parse(parser, "-arch=x"), "none");
}

TEST("the value can be joined or separate") {
  const IntParser parser({{"-I", 1, Joined | Separate}}, false);
  CHECK_EQ(parse(parser, "-I"), "1:");
  CHECK_EQ(parse(parser, "-Ifoo"), "1:foo");
}

TEST("the value can be after = or separate") {
  const IntParser parser({{"--stdlib", 1, Separate | Equals}}, false);
  CHECK_EQ(parse(parser, "--stdlib"), "1:");
  CHECK_EQ(parse(parser, "--stdlib=libc++"), "1:=libc++");
  CHECK_EQ(parse(parser, "--stdlibx"), "none");
}

TEST("joined and separate takes the rest of the name") {
  const IntParser parser({{"-Xarch_", 1, JoinedAndSeparate}}, false);
  CHECK_EQ(parse(parser, "-Xarch_arm64"), "1:arm64");
  CHECK_EQ(parse(parser, "-Xarch_"), "1:");
  CHECK_EQ(parse(parser, "-Xarch"), "none");
}

TEST("the remaining arguments are an option by itself") {
  const IntParser parser({{"--", 1, ValueMode::REMAINING_ARGS}}, false);
  CHECK_EQ(parse(parser, "--"), "1:");
  CHECK_EQ(parse(parser, "--x"), "none");
  CHECK_EQ(parse(parser, "-"), "none");
}

TEST("two dashes work for an option that allows them") {
  const IntParser parser(
      {{"-foo", 1, ValueMode::NONE, ParseMode::DOUBLE_DASH},
       {"-bar", 2, Equals | Separate, ParseMode::DOUBLE_DASH},
       {"-baz", 3, ValueMode::NONE, ParseMode::FORWARD},
       {"-qux", 4, Joined, ParseMode::FORWARD | ParseMode::DOUBLE_DASH}},
      false);
  CHECK_EQ(parse(parser, "-foo"), "1:");
  CHECK_EQ(parse(parser, "--foo"), "1:");
  CHECK_EQ(parse(parser, "---foo"), "none");
  CHECK_EQ(parse(parser, "--foox"), "none");
  CHECK_EQ(parse(parser, "-bar=1"), "2:=1");
  CHECK_EQ(parse(parser, "--bar=1"), "2:=1");
  CHECK_EQ(parse(parser, "--bar"), "2:");
  CHECK_EQ(parse(parser, "-baz"), "3:");
  CHECK_EQ(parse(parser, "--baz"), "none");
  CHECK_EQ(parse(parser, "-quxv"), "4:v");
  CHECK_EQ(parse(parser, "--quxv"), "4:v");
}

TEST("an argument that is not an option finds none") {
  const IntParser parser({{"-c", 1}, {"-I", 2, Joined}}, false);
  CHECK_EQ(parse(parser, "x.c"), "none");
  CHECK_EQ(parse(parser, "/usr/include"), "none");
  CHECK_EQ(parse(parser, "@file"), "none");
  CHECK_EQ(parse(parser, "-o"), "none");
}

//
// Choosing among options
//

TEST("the longest name wins") {
  const IntParser parser({{"-isystem", 1, Joined | Separate},
                       {"-isystem-after", 2, Joined | Separate},
                       {"-i", 3, Joined}},
                      false);
  CHECK_EQ(parse(parser, "-isystem"), "1:");
  CHECK_EQ(parse(parser, "-isystem-after"), "2:");
  CHECK_EQ(parse(parser, "-isystem-afterx"), "2:x");
  CHECK_EQ(parse(parser, "-isystemfoo"), "1:foo");
  CHECK_EQ(parse(parser, "-isystem-before"), "1:-before");
  CHECK_EQ(parse(parser, "-iquote"), "3:quote");
}

TEST("the longest name wins in any order of the table") {
  const IntParser reversed({{"-i", 3, Joined},
                         {"-isystem-after", 2, Joined | Separate},
                         {"-isystem", 1, Joined | Separate}},
                        false);
  CHECK_EQ(parse(reversed, "-isystem-after"), "2:");
  CHECK_EQ(parse(reversed, "-isystem"), "1:");
  CHECK_EQ(parse(reversed, "-iquote"), "3:quote");
}

TEST("the first of two options with the same name wins") {
  const IntParser parser({{"-x", 1, Joined}, {"-x", 2, Joined}, {"-x", 3}},
                         false);
  CHECK_EQ(parse(parser, "-x"), "1:");
  CHECK_EQ(parse(parser, "-xy"), "1:y");
}

TEST("an option that does not match hides no other one") {
  // "-Wl,-x" is joined to -Wl,; "-W" does not take a joined value.
  const IntParser parser({{"-W", 1}, {"-Wl,", 2, Joined}}, false);
  CHECK_EQ(parse(parser, "-W"), "1:");
  CHECK_EQ(parse(parser, "-Wl,-x"), "2:-x");
  CHECK_EQ(parse(parser, "-Wall"), "none");
}

TEST("the exact name beats a joined shorter one") {
  const IntParser parser({{"-m", 1, Joined}, {"-m64", 2}}, false);
  CHECK_EQ(parse(parser, "-m64"), "2:");
  CHECK_EQ(parse(parser, "-m32"), "1:32");
  CHECK_EQ(parse(parser, "-m64x"), "1:64x");
}

TEST("two dashes before the name of an option") {
  const IntParser parser({{"-sdk", 1, Separate, ParseMode::DOUBLE_DASH},
                       {"-s", 2, Joined}},
                      false);
  CHECK_EQ(parse(parser, "-sdk"), "1:");
  CHECK_EQ(parse(parser, "--sdk"), "1:");
  CHECK_EQ(parse(parser, "-sdx"), "2:dx");
}

TEST("more options can be added") {
  IntParser parser({{"-a", 1}}, false);
  parser.add({{"-b", 2}, {"-a", 3}});
  CHECK_EQ(parse(parser, "-a"), "1:");
  CHECK_EQ(parse(parser, "-b"), "2:");
  CHECK_EQ(parser.options.size(), 3);
}

TEST("the value of -o is a name and not an option") {
  // "-o -c": the parser reports that -o takes a separate value; the caller
  // takes -c as that value and not as the option -c.
  const IntParser parser({{"-o", 1, Separate}, {"-c", 2}}, false);
  CHECK_EQ(parse(parser, "-o"), "1:");
  CHECK_EQ(parse(parser, "-c"), "2:");
}

//
// Debug output
//

TEST("debug output names the option, value and policy") {
  const IntParser parser(
      {{"-I", 1, Joined | Separate, ParseMode::FORWARD}, {"-c", 2}}, true);
  CHECK(parser.debug);

  const char *suffix = nullptr;
  const IntParser::Option *include = parser.parse("-Ifoo", &suffix);
  REQUIRE(include);
  const IntParser::Option *compile = parser.parse("-c", &suffix);
  REQUIRE(compile);

  ut::CaptureStderr capture;
  parser.printDebug(*include, "-Ifoo", "foo");
  parser.printDebug(*compile, "-c", nullptr);
  const std::vector<std::string> lines = ut::splitLines(capture.str());
  REQUIRE(lines.size() == 2);
  CHECK_CONTAINS(lines[0], "parsed option '-I' with value 'foo' from argument "
                           "'-Ifoo' (forwarded)");
  CHECK_CONTAINS(lines[1], "parsed option '-c' from argument '-c' (consumed)");
  CHECK_NOT_CONTAINS(lines[1], "with value");
}

TEST("no debug output without debugging") {
  const IntParser parser({{"-c", 1}}, false);
  CHECK(!parser.debug);
  const char *suffix = nullptr;
  const IntParser::Option *option = parser.parse("-c", &suffix);
  REQUIRE(option);

  ut::CaptureStderr capture;
  parser.printDebug(*option, "-c", nullptr);
  CHECK_EQ(capture.str(), "");
}

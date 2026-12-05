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

// program::ArgumentParser: how the options of xcrun and xcodebuild are
// read and when their handlers run.

#include <map>
#include <string>
#include <vector>

#include "framework/files.h"
#include "framework/test.h"
#include "programs/argument-parser.h"
#include "driver/target/target.h"

using program::ArgumentParser;
using Kind = ArgumentParser::Kind;
using Value = ArgumentParser::Value;
using driver::target::Target;

namespace {

// What the handlers did, in order: "name" or "name(arg,...)".
std::vector<std::string> callLog;

// The status each handler returns; 0 if it is not listed.
std::map<std::string, int> statuses;

// The target that the last handler got.
Target *lastTarget = nullptr;

int status(const char *name) {
  const std::map<std::string, int>::const_iterator it = statuses.find(name);
  return it == statuses.end() ? 0 : it->second;
}

// A handler that logs its name and, depending on the kind of option, the
// arguments it gets: none, the first one, the first one or "-" if it is
// nullptr, or all of them up to the end of the argument vector.
#define HANDLER_NONE(function, label)                                        \
  int function(Target &target, char **) {                                    \
    lastTarget = &target;                                                    \
    callLog.push_back(label);                                                \
    return status(label);                                                    \
  }

#define HANDLER_ONE(function, label)                                         \
  int function(Target &target, char **args) {                                \
    lastTarget = &target;                                                    \
    callLog.push_back(std::string(label) + "(" + args[0] + ")");             \
    return status(label);                                                    \
  }

#define HANDLER_OPTIONAL(function, label)                                    \
  int function(Target &target, char **args) {                                \
    lastTarget = &target;                                                    \
    callLog.push_back(std::string(label) + "(" + (args ? args[0] : "-") +   \
                      ")");                                                  \
    return status(label);                                                    \
  }

#define HANDLER_REST(function, label)                                        \
  int function(Target &target, char **args) {                                \
    lastTarget = &target;                                                    \
    std::string text = std::string(label) + "(";                             \
    for (char **arg = args; *arg; ++arg)                                     \
      text += std::string(arg == args ? "" : ",") + *arg;                    \
    callLog.push_back(text + ")");                                           \
    return status(label);                                                    \
  }

HANDLER_NONE(setNone, "set-none")
HANDLER_ONE(setOne, "set-one")
HANDLER_OPTIONAL(setOptional, "set-optional")
HANDLER_REST(setRest, "set-rest")
HANDLER_NONE(actNone, "act-none")
HANDLER_ONE(actOne, "act-one")
HANDLER_OPTIONAL(actOptional, "act-optional")
HANDLER_REST(actRest, "act-rest")
HANDLER_NONE(immNone, "imm-none")
HANDLER_ONE(immOne, "imm-one")
HANDLER_OPTIONAL(immOptional, "imm-optional")
HANDLER_REST(immRest, "imm-rest")
HANDLER_NONE(otherAction, "other-action")
HANDLER_NONE(fallbackNone, "fb-none")
HANDLER_ONE(fallbackOne, "fb-one")
HANDLER_OPTIONAL(fallbackOptional, "fb-optional")
HANDLER_OPTIONAL(fallbackOperand, "fb-operand")
HANDLER_NONE(otherFallback, "other-fallback")
HANDLER_ONE(operandSetting, "operand-set")
HANDLER_ONE(operandAction, "operand-act")
HANDLER_REST(operandRest, "operand-rest")
HANDLER_NONE(prepareHandler, "prepare")
HANDLER_NONE(defaultHandler, "default")

// A parser with all combinations of kind and value, and the other options that
// the tests use.
ArgumentParser makeParser(bool singleDash = false) {
  ArgumentParser parser = {
    "prog", 64, singleDash,
    {
      {"set-none", setNone, Kind::SETTING, Value::NONE},
      {"set-one", setOne, Kind::SETTING, Value::ONE},
      {"set-optional", setOptional, Kind::SETTING, Value::OPTIONAL},
      {"set-rest", setRest, Kind::SETTING, Value::REST},
      {"act-none", actNone, Kind::ACTION, Value::NONE},
      {"act-one", actOne, Kind::ACTION, Value::ONE},
      {"act-optional", actOptional, Kind::ACTION, Value::OPTIONAL},
      {"act-rest", actRest, Kind::ACTION, Value::REST},
      {"imm-none", immNone, Kind::IMMEDIATE_ACTION, Value::NONE},
      {"imm-one", immOne, Kind::IMMEDIATE_ACTION, Value::ONE},
      {"imm-optional", immOptional, Kind::IMMEDIATE_ACTION, Value::OPTIONAL},
      {"imm-rest", immRest, Kind::IMMEDIATE_ACTION, Value::REST},
      {"other-action", otherAction, Kind::ACTION},
      {"fb-none", fallbackNone, Kind::FALLBACK_ACTION, Value::NONE},
      {"fb-one", fallbackOne, Kind::FALLBACK_ACTION, Value::ONE},
      {"fb-optional", fallbackOptional, Kind::FALLBACK_ACTION,
       Value::OPTIONAL},
      {"fb-operand", fallbackOperand, Kind::FALLBACK_ACTION, Value::OPERAND},
      {"other-fallback", otherFallback, Kind::FALLBACK_ACTION},
      {"ign-none", Kind::IGNORE},
      {"ign-one", Kind::IGNORE, Value::ONE},
      {"ign-optional", Kind::IGNORE, Value::OPTIONAL},
    },
    ArgumentParser::Option(), // no operands
    nullptr, nullptr
  };
  return parser;
}

struct Result {
  int status;
  std::string err;
  std::vector<std::string> calls;
};

Result execute(const ArgumentParser &parser,
               const std::vector<std::string> &args) {
  std::vector<std::string> storage = args;
  std::vector<char *> argv;

  for (std::string &arg : storage)
    argv.push_back(&arg[0]);

  argv.push_back(nullptr);

  Target target;
  callLog.clear();
  lastTarget = nullptr;
  ut::CaptureStderr capture;
  Result result;
  result.status =
      parser.execute(static_cast<int>(args.size()), argv.data(), target);
  result.err = capture.str();
  result.calls = callLog;

  if (lastTarget)
    CHECK(lastTarget == &target);

  return result;
}

// The result of execute() with no handler status set.
Result run(const std::vector<std::string> &args, bool singleDash = false) {
  statuses.clear();
  return execute(makeParser(singleDash), args);
}

typedef std::vector<std::string> Calls;

// Checks that there is exactly one error line, for the program "prog".
void checkOneError(const Result &result, const std::string &message) {
  CHECK_EQ(result.status, 64);
  CHECK_EQ(ut::countOf(result.err, "\n"), 1);
  CHECK_CONTAINS(result.err, "prog: " + message + "\n");
}

} // unnamed namespace

//
// Kinds
//

TEST("a setting runs while the arguments are read") {
  // The action comes first on the command line but runs after the settings.
  const Result result =
      run({"prog", "-act-none", "-set-one", "a", "-set-none"});
  CHECK_EQ(result.status, 0);
  CHECK_EQ(result.calls, (Calls{"set-one(a)", "set-none", "act-none"}));
}

TEST("only the last action runs") {
  const Result result =
      run({"prog", "-act-one", "first", "-other-action", "-act-one", "last"});
  CHECK_EQ(result.calls, (Calls{"act-one(last)"}));
  const Result other = run({"prog", "-act-one", "first", "-other-action"});
  CHECK_EQ(other.calls, (Calls{"other-action"}));
}

TEST("the status of the action is the status of the run") {
  statuses.clear();
  statuses["act-none"] = 5;
  Result result = execute(makeParser(), {"prog", "-act-none"});
  CHECK_EQ(result.status, 5);
  CHECK_EQ(result.err, "");
}

TEST("a setting with a status ends the run") {
  statuses.clear();
  statuses["set-none"] = 3;
  const Result result = execute(
      makeParser(), {"prog", "-act-none", "-set-none", "-set-one", "x"});
  CHECK_EQ(result.status, 3);
  // The arguments after it are not read, and the action does not run.
  CHECK_EQ(result.calls, (Calls{"set-none"}));
}

TEST("a setting that returns 0 goes on") {
  const Result result = run({"prog", "-set-none", "-set-none", "-act-none"});
  CHECK_EQ(result.calls, (Calls{"set-none", "set-none", "act-none"}));
}

TEST("an immediate action ends the run at once") {
  statuses.clear();
  statuses["imm-none"] = 9;
  // The options after it are not read, so the unknown one is no error.
  const Result result = execute(
      makeParser(),
      {"prog", "-set-none", "-act-none", "-imm-none", "-unknown", "-set-one"});
  CHECK_EQ(result.status, 9);
  CHECK_EQ(result.calls, (Calls{"set-none", "imm-none"}));
  CHECK_EQ(result.err, "");
}

TEST("an immediate action with status 0 also ends the run") {
  const Result result = run({"prog", "-imm-none", "-set-none"});
  CHECK_EQ(result.status, 0);
  CHECK_EQ(result.calls, (Calls{"imm-none"}));
}

TEST("an error before an immediate action wins") {
  const Result result = run({"prog", "-unknown", "-imm-none"});
  checkOneError(result, "unknown argument: '-unknown'");
  CHECK_EQ(result.calls, Calls());
}

TEST("fallback actions run if there is no action") {
  CHECK_EQ(run({"prog", "-fb-none"}).calls, (Calls{"fb-none"}));
  CHECK_EQ(run({"prog", "-fb-none", "-act-none"}).calls, (Calls{"act-none"}));
  CHECK_EQ(run({"prog", "-act-none", "-fb-none"}).calls, (Calls{"act-none"}));
}

TEST("only the last fallback action runs") {
  CHECK_EQ(run({"prog", "-fb-none", "-other-fallback"}).calls,
           (Calls{"other-fallback"}));
  CHECK_EQ(run({"prog", "-other-fallback", "-fb-one", "x", "-fb-none"}).calls,
           (Calls{"fb-none"}));
}

TEST("an ignored option is read and dropped") {
  CHECK_EQ(run({"prog", "-ign-none", "-act-none", "-ign-none"}).calls,
           (Calls{"act-none"}));
  const Result result =
      run({"prog", "-ign-one", "-act-none", "-act-none"});
  // The value of -ign-one is "-act-none".
  CHECK_EQ(result.calls, (Calls{"act-none"}));
  CHECK_EQ(result.status, 0);
}

TEST("an ignored option with a value needs it") {
  checkOneError(run({"prog", "-ign-one"}), "too few arguments for '-ign-one'");
}

//
// Values
//

TEST("Value::NONE takes nothing") {
  const Result result = run({"prog", "-set-none", "-act-none"});
  CHECK_EQ(result.calls, (Calls{"set-none", "act-none"}));
}

TEST("Value::NONE leaves the next argument alone") {
  // "x" is an operand, and there is no operand handler.
  checkOneError(run({"prog", "-set-none", "x"}), "unknown argument: 'x'");
}

TEST("Value::ONE takes the next argument") {
  CHECK_EQ(run({"prog", "-set-one", "value"}).calls, (Calls{"set-one(value)"}));
  CHECK_EQ(run({"prog", "-act-one", "value"}).calls, (Calls{"act-one(value)"}));
  CHECK_EQ(run({"prog", "-imm-one", "value"}).calls, (Calls{"imm-one(value)"}));
}

TEST("Value::ONE takes an argument like an option") {
  CHECK_EQ(run({"prog", "-set-one", "-act-none"}).calls,
           (Calls{"set-one(-act-none)"}));
  CHECK_EQ(run({"prog", "-set-one", "-"}).calls, (Calls{"set-one(-)"}));
  CHECK_EQ(run({"prog", "-set-one", "--"}).calls, (Calls{"set-one(--)"}));
  CHECK_EQ(run({"prog", "-set-one", ""}).calls, (Calls{"set-one()"}));
}

TEST("Value::ONE without an argument is an error") {
  for (const char *option : {"-set-one", "-act-one", "-imm-one"}) {
    const Result result = run({"prog", option});
    checkOneError(result,
                  std::string("too few arguments for '") + option + "'");
    CHECK_EQ(result.calls, Calls());
  }
}

TEST("the error names the option as it was typed") {
  checkOneError(run({"prog", "--set-one"}),
                "too few arguments for '--set-one'");
  checkOneError(run({"prog", "---set-one"}),
                "too few arguments for '---set-one'");
}

TEST("a missing value is no error after the end of the line") {
  // The value is the last argument.
  const Result result = run({"prog", "-act-none", "-set-one", "last"});
  CHECK_EQ(result.status, 0);
}

TEST("Value::OPTIONAL takes an argument that is no option") {
  CHECK_EQ(run({"prog", "-set-optional", "v"}).calls,
           (Calls{"set-optional(v)"}));
  CHECK_EQ(run({"prog", "-act-optional", "v"}).calls,
           (Calls{"act-optional(v)"}));
  CHECK_EQ(run({"prog", "-imm-optional", "v"}).calls,
           (Calls{"imm-optional(v)"}));
  CHECK_EQ(run({"prog", "-set-optional", ""}).calls, (Calls{"set-optional()"}));
}

TEST("Value::OPTIONAL without an argument gives nullptr") {
  CHECK_EQ(run({"prog", "-set-optional"}).calls, (Calls{"set-optional(-)"}));
  CHECK_EQ(run({"prog", "-set-optional", "-set-none"}).calls,
           (Calls{"set-optional(-)", "set-none"}));
  // A lone "-" is an option, too (an unknown one).
  const Result result = run({"prog", "-set-optional", "-"});
  checkOneError(result, "unknown argument: '-'");
  CHECK_EQ(result.calls, (Calls{"set-optional(-)"}));
}

TEST("an ignored option with an optional value") {
  CHECK_EQ(run({"prog", "-ign-optional", "v", "-act-none"}).calls,
           (Calls{"act-none"}));
  CHECK_EQ(run({"prog", "-ign-optional", "-act-none"}).calls,
           (Calls{"act-none"}));
  checkOneError(run({"prog", "-ign-optional", "v", "w"}),
                "unknown argument: 'w'");
}

TEST("Value::REST takes all following arguments") {
  CHECK_EQ(run({"prog", "-set-rest", "a", "-set-none", "-b", "--", ""}).calls,
           (Calls{"set-rest(a,-set-none,-b,--,)"}));
  CHECK_EQ(run({"prog", "-act-rest", "a", "-act-none"}).calls,
           (Calls{"act-rest(a,-act-none)"}));
  CHECK_EQ(run({"prog", "-imm-rest", "a", "b"}).calls,
           (Calls{"imm-rest(a,b)"}));
}

TEST("Value::REST ends the reading") {
  // The settings before it ran, the rest is not parsed, and an action that
  // came earlier still runs after the setting.
  const Result result = run({"prog", "-act-none", "-set-rest", "-unknown"});
  CHECK_EQ(result.status, 0);
  CHECK_EQ(result.calls, (Calls{"set-rest(-unknown)", "act-none"}));
}

TEST("Value::REST needs at least one argument") {
  for (const char *option : {"-set-rest", "-act-rest", "-imm-rest"})
    checkOneError(run({"prog", option}),
                  std::string("too few arguments for '") + option + "'");
}

//
// Operands
//

namespace {

ArgumentParser makeOperandParser(Kind kind, Value value) {
  ArgumentParser parser = makeParser();
  statuses.clear();

  if (kind == Kind::SETTING)
    parser.operand = {nullptr, operandSetting, kind, value};
  else if (value == Value::REST)
    parser.operand = {nullptr, operandRest, kind, value};
  else
    parser.operand = {nullptr, operandAction, kind, value};

  return parser;
}

} // unnamed namespace

TEST("without an operand handler an operand is an error") {
  const Result result = run({"prog", "word"});
  checkOneError(result, "unknown argument: 'word'");
  CHECK_EQ(result.calls, Calls());
  checkOneError(run({"prog", ""}), "unknown argument: ''");
}

TEST("an operand setting runs for each operand") {
  const ArgumentParser parser =
      makeOperandParser(Kind::SETTING, Value::NONE);
  const Result result =
      execute(parser, {"prog", "a", "-set-none", "b", "", "c"});
  CHECK_EQ(result.status, 0);
  CHECK_EQ(result.calls,
           (Calls{"operand-set(a)", "set-none", "operand-set(b)",
                  "operand-set()", "operand-set(c)"}));
}

TEST("an operand is its own value") {
  // The operand gets itself in args[0] with Value::ONE and no argument is
  // taken from the following ones.
  const ArgumentParser parser =
      makeOperandParser(Kind::SETTING, Value::ONE);
  const Result result = execute(parser, {"prog", "a", "b"});
  CHECK_EQ(result.calls, (Calls{"operand-set(a)", "operand-set(b)"}));
}

TEST("an operand action gets the operand") {
  const ArgumentParser parser =
      makeOperandParser(Kind::ACTION, Value::ONE);
  const Result result = execute(parser, {"prog", "-set-none", "word"});
  CHECK_EQ(result.calls, (Calls{"set-none", "operand-act(word)"}));
}

TEST("a second operand action is an error") {
  const ArgumentParser parser =
      makeOperandParser(Kind::ACTION, Value::ONE);
  const Result result = execute(parser, {"prog", "a", "b"});
  checkOneError(result, "unexpected argument: 'b'");
  CHECK_EQ(result.calls, Calls());
}

TEST("an operand action after an action is an error") {
  // "xcrun --show-sdk-path true"
  const ArgumentParser parser =
      makeOperandParser(Kind::ACTION, Value::ONE);
  const Result result = execute(parser, {"prog", "-act-none", "true"});
  checkOneError(result, "unexpected argument: 'true'");
  CHECK_EQ(result.calls, Calls());
}

TEST("an action after an operand action wins") {
  const ArgumentParser parser =
      makeOperandParser(Kind::ACTION, Value::ONE);
  const Result result = execute(parser, {"prog", "word", "-act-none"});
  CHECK_EQ(result.status, 0);
  CHECK_EQ(result.calls, (Calls{"act-none"}));
}

TEST("an operand with Value::REST takes the rest") {
  // "xcrun clang -c x.c": the program name and what follows.
  const ArgumentParser parser =
      makeOperandParser(Kind::ACTION, Value::REST);
  const Result result =
      execute(parser, {"prog", "-set-none", "clang", "-c", "-act-none", "x.c"});
  CHECK_EQ(result.calls,
           (Calls{"set-none", "operand-rest(clang,-c,-act-none,x.c)"}));
}

TEST("an operand with Value::REST and nothing after it") {
  const ArgumentParser parser =
      makeOperandParser(Kind::ACTION, Value::REST);
  CHECK_EQ(execute(parser, {"prog", "clang"}).calls,
           (Calls{"operand-rest(clang)"}));
}

TEST("an operand with Value::REST is used with a status") {
  ArgumentParser parser = makeOperandParser(Kind::ACTION, Value::REST);
  statuses["operand-rest"] = 17;
  CHECK_EQ(execute(parser, {"prog", "clang"}).status, 17);
}

//
// The operand of a fallback action (xcrun -f clang)
//

TEST("-f takes the next operand") {
  const Result result = run({"prog", "-fb-operand", "word"});
  // No operand handler: the word belongs to the fallback action.
  CHECK_EQ(result.status, 0);
  CHECK_EQ(result.calls, (Calls{"fb-operand(word)"}));
}

TEST("-f takes the operand after other options") {
  const Result result =
      run({"prog", "-fb-operand", "-set-one", "x", "-set-none", "word"});
  CHECK_EQ(result.calls,
           (Calls{"set-one(x)", "set-none", "fb-operand(word)"}));
}

TEST("-f without an operand gets nullptr") {
  CHECK_EQ(run({"prog", "-fb-operand"}).calls, (Calls{"fb-operand(-)"}));
  CHECK_EQ(run({"prog", "-fb-operand", "-set-none"}).calls,
           (Calls{"set-none", "fb-operand(-)"}));
}

TEST("-f keeps the first operand") {
  // "xcrun -f clang -f ld" finds clang.
  const Result result = run({"prog", "-fb-operand", "first", "-fb-operand"});
  CHECK_EQ(result.calls, (Calls{"fb-operand(first)"}));
}

TEST("an action beats a fallback with an operand") {
  const Result result = run({"prog", "-fb-operand", "word", "-act-none"});
  CHECK_EQ(result.calls, (Calls{"act-none"}));
  const Result reverse = run({"prog", "-act-none", "-fb-operand", "word"});
  CHECK_EQ(reverse.calls, (Calls{"act-none"}));
}

TEST("-f beats an earlier fallback") {
  const Result result = run({"prog", "-other-fallback", "-fb-operand", "w"});
  CHECK_EQ(result.calls, (Calls{"fb-operand(w)"}));
  // A later fallback action wins over -f, and the operand of -f is not used.
  const Result later = run({"prog", "-fb-operand", "w", "-other-fallback"});
  CHECK_EQ(later.calls, (Calls{"other-fallback"}));
}

TEST("a second operand after -f is an operand action") {
  // "xcrun -f clang true": the operand handler would be a second program.
  ArgumentParser parser = makeOperandParser(Kind::ACTION, Value::REST);
  const Result result =
      execute(parser, {"prog", "-fb-operand", "clang", "true"});
  checkOneError(result, "unexpected argument: 'true'");
}

TEST("an operand action works with -f before it") {
  ArgumentParser parser = makeOperandParser(Kind::ACTION, Value::REST);
  // The operand belongs to -f if -f comes first. Otherwise, the operand action
  // runs and gets the rest, including -f.
  CHECK_EQ(execute(parser, {"prog", "-fb-operand", "clang"}).calls,
           (Calls{"fb-operand(clang)"}));
  CHECK_EQ(execute(parser, {"prog", "clang", "-fb-operand"}).calls,
           (Calls{"operand-rest(clang,-fb-operand)"}));
}

//
// prepare and defaultAction
//

TEST("prepare runs before the action") {
  ArgumentParser parser = makeParser();
  parser.prepare = prepareHandler;
  statuses.clear();
  const Result result = execute(parser, {"prog", "-set-none", "-act-none"});
  CHECK_EQ(result.calls, (Calls{"set-none", "prepare", "act-none"}));
}

TEST("prepare runs before a fallback action") {
  ArgumentParser parser = makeParser();
  parser.prepare = prepareHandler;
  statuses.clear();
  CHECK_EQ(execute(parser, {"prog", "-fb-none"}).calls,
           (Calls{"prepare", "fb-none"}));
}

TEST("a failing prepare stops the action") {
  ArgumentParser parser = makeParser();
  parser.prepare = prepareHandler;
  statuses.clear();
  statuses["prepare"] = 4;
  const Result result = execute(parser, {"prog", "-act-none"});
  CHECK_EQ(result.status, 4);
  CHECK_EQ(result.calls, (Calls{"prepare"}));
}

TEST("prepare does not run without an action") {
  ArgumentParser parser = makeParser();
  parser.prepare = prepareHandler;
  statuses.clear();
  CHECK_EQ(execute(parser, {"prog", "-set-none"}).calls, (Calls{"set-none"}));
  CHECK_EQ(execute(parser, {"prog"}).calls, Calls());
}

TEST("prepare does not run for an immediate action") {
  ArgumentParser parser = makeParser();
  parser.prepare = prepareHandler;
  statuses.clear();
  CHECK_EQ(execute(parser, {"prog", "-imm-none"}).calls, (Calls{"imm-none"}));
}

TEST("the default action runs if no action was given") {
  ArgumentParser parser = makeParser();
  parser.defaultAction = defaultHandler;
  statuses.clear();
  CHECK_EQ(execute(parser, {"prog"}).calls, (Calls{"default"}));
  CHECK_EQ(execute(parser, {"prog", "-set-none"}).calls,
           (Calls{"set-none", "default"}));
  CHECK_EQ(execute(parser, {"prog", "-act-none"}).calls, (Calls{"act-none"}));
  CHECK_EQ(execute(parser, {"prog", "-fb-none"}).calls, (Calls{"fb-none"}));
}

TEST("the default action is no action for prepare") {
  ArgumentParser parser = makeParser();
  parser.defaultAction = defaultHandler;
  parser.prepare = prepareHandler;
  statuses.clear();
  CHECK_EQ(execute(parser, {"prog"}).calls, (Calls{"default"}));
}

TEST("the status of the default action is the status") {
  ArgumentParser parser = makeParser();
  parser.defaultAction = defaultHandler;
  statuses.clear();
  statuses["default"] = 64;
  CHECK_EQ(execute(parser, {"prog"}).status, 64);
}

TEST("no default action means status 0") {
  const Result result = run({"prog"});
  CHECK_EQ(result.status, 0);
  CHECK_EQ(result.calls, Calls());
  CHECK_EQ(run({"prog", "-set-none"}).status, 0);
}

//
// Spelling of options
//

TEST("an option has one dash or more") {
  CHECK_EQ(run({"prog", "-act-none"}).calls, (Calls{"act-none"}));
  CHECK_EQ(run({"prog", "--act-none"}).calls, (Calls{"act-none"}));
  CHECK_EQ(run({"prog", "---act-none"}).calls, (Calls{"act-none"}));
}

TEST("with singleDash an option has exactly one") {
  CHECK_EQ(run({"prog", "-act-none"}, /*singleDash=*/true).calls,
           (Calls{"act-none"}));
  checkOneError(run({"prog", "--act-none"}, /*singleDash=*/true),
                "unknown argument: '--act-none'");
  checkOneError(run({"prog", "---act-none"}, /*singleDash=*/true),
                "unknown argument: '---act-none'");
}

TEST("option names are compared in full and by case") {
  const char *const unknown[] = {"-act", "-act-non", "-act-nonee", "-ACT-NONE",
                                 "-act-none=1", "-", "--", "-act none"};

  for (const char *arg : unknown) {
    const Result result = run({"prog", arg});
    CHECK_EQ(result.status, 64);
    CHECK_CONTAINS(result.err, std::string("unknown argument: '") + arg + "'");
  }
}

TEST("the first of two options with a name is used") {
  ArgumentParser parser = makeParser();
  parser.options.insert(parser.options.begin(),
                        {"act-none", otherAction, Kind::ACTION});
  statuses.clear();
  CHECK_EQ(execute(parser, {"prog", "-act-none"}).calls,
           (Calls{"other-action"}));
}

TEST("an unknown option is an error with one line") {
  const Result result = run({"prog", "-set-none", "-unknown", "-act-none"});
  checkOneError(result, "unknown argument: '-unknown'");
  // What came before ran, the action did not.
  CHECK_EQ(result.calls, (Calls{"set-none"}));
}

TEST("an error comes with the status usageError") {
  ArgumentParser parser = makeParser();
  parser.usageError = 2;
  statuses.clear();
  CHECK_EQ(execute(parser, {"prog", "-unknown"}).status, 2);
  CHECK_EQ(execute(parser, {"prog", "-set-one"}).status, 2);
}

TEST("the messages name the program") {
  ArgumentParser parser = makeParser();
  parser.program = "xcodebuild";
  statuses.clear();
  const Result result = execute(parser, {"prog", "-unknown"});
  CHECK_CONTAINS(result.err, "xcodebuild: unknown argument: '-unknown'");
}

TEST("the handlers get the target of the call") {
  // execute() checks it for every handler that ran.
  const Result result = run({"prog", "-set-none", "-act-none"});
  CHECK_EQ(result.calls.size(), 2);
}

TEST("argv[0] is not read") {
  const Result result = run({"-unknown", "-act-none"});
  CHECK_EQ(result.status, 0);
  CHECK_EQ(result.calls, (Calls{"act-none"}));
}

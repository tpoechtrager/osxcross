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

// The JSON reader (tools/json.h), RFC 8259.

#include <algorithm>
#include <string>
#include <vector>

#include "framework/files.h"
#include "framework/test.h"
#include "tools/json.h"
#include "tools/tools.h"

using namespace tools;

namespace {

std::string canonical(const json::Value &value) {
  switch (value.type) {
  case json::Value::NONE:
    return "null";
  case json::Value::BOOLEAN:
    return value.boolean ? "true" : "false";
  case json::Value::NUMBER:
    return "N" + value.string;
  case json::Value::STRING:
    return ut::quoteBytes(value.string);
  case json::Value::ARRAY: {
    std::string out = "[";

    for (size_t i = 0; i < value.values.size(); ++i)
      out += (i ? "," : "") + canonical(value.values[i]);

    return out + "]";
  }
  case json::Value::OBJECT: {
    std::string out = "{";

    for (size_t i = 0; i < value.values.size(); ++i)
      out += (i ? "," : "") + ut::quoteBytes(value.keys[i]) + ":" +
             canonical(value.values[i]);

    return out + "}";
  }
  }

  return "?";
}

// The result of parsing text: the canonical text, or "reject".
std::string parseToText(const std::string &text) {
  json::Value value;

  if (!json::parse(text, value))
    return "reject";

  return canonical(value);
}

bool parses(const std::string &text, json::Value &value) {
  return json::parse(text, value);
}

} // unnamed namespace

//
// The documents in data/json/cases
//

namespace {

void checkCases(const std::string &prefix) {
  const std::string dir = ut::dataDir() + "/json/cases";
  std::vector<std::string> names = listFiles(dir);
  std::sort(names.begin(), names.end());
  int count = 0;

  for (const std::string &name : names) {
    if (!endsWith(name, ".json") || name.compare(0, prefix.size(), prefix))
      continue;

    const std::string base = name.substr(0, name.size() - 5);
    std::string document, expected;
    REQUIRE(getFileContent(dir + "/" + name, document));
    REQUIRE(getFileContent(dir + "/" + base + ".expected", expected));

    while (!expected.empty() && expected.back() == '\n')
      expected.pop_back();

    // The name of the case says which file it is.
    const std::string actual = parseToText(document);

    if (actual != expected)
      ut::fail(__FILE__, __LINE__,
               "case " + base + ":\n    expected: " + expected.substr(0, 200) +
                   "\n    actual:   " + actual.substr(0, 200));

    ++count;
  }

  // Make sure that the fixtures were found.
  CHECK(count > 10);
}

} // unnamed namespace

TEST("valid documents give the value Python reads") {
  checkCases("valid-");
}

TEST("invalid documents are rejected") { checkCases("invalid-"); }

//
// Values
//

TEST("types of the values") {
  json::Value value;
  REQUIRE(parses("[null, true, false, 1, \"s\", [], {}]", value));
  REQUIRE(value.isArray());
  REQUIRE(value.size() == 7);
  CHECK_EQ(value[0].type, json::Value::NONE);
  CHECK_EQ(value[1].type, json::Value::BOOLEAN);
  CHECK(value[1].boolean);
  CHECK_EQ(value[2].type, json::Value::BOOLEAN);
  CHECK(!value[2].boolean);
  CHECK_EQ(value[3].type, json::Value::NUMBER);
  CHECK_EQ(value[3].string, "1");
  CHECK(value[4].isString());
  CHECK_EQ(value[4].string, "s");
  CHECK(value[5].isArray());
  CHECK_EQ(value[5].size(), 0);
  CHECK(value[6].isObject());
  CHECK_EQ(value[6].size(), 0);
}

TEST("numbers are kept as written") {
  json::Value value;
  REQUIRE(parses("[1E+2, -0, 0.10, 1e-0, 12345678901234567890123]", value));
  CHECK_EQ(value[0].string, "1E+2");
  CHECK_EQ(value[1].string, "-0");
  CHECK_EQ(value[2].string, "0.10");
  CHECK_EQ(value[3].string, "1e-0");
  CHECK_EQ(value[4].string, "12345678901234567890123");
}

TEST("a string is UTF-8") {
  json::Value value;
  REQUIRE(parses("\"\\u00e9\\u20ac\\ud83d\\ude00\"", value));
  CHECK_EQ(value.string, "\xc3\xa9\xe2\x82\xac\xf0\x9f\x98\x80");
}

TEST("a string may contain NUL through an escape") {
  json::Value value;
  REQUIRE(parses("\"a\\u0000b\"", value));
  CHECK_EQ(value.string, std::string("a\0b", 3));
}

//
// Lookup
//

TEST("operator[] finds members and elements") {
  json::Value root;
  REQUIRE(parses("{\"a\": {\"b\": [10, 20, {\"c\": \"deep\"}]}, \"d\": 1}",
                 root));
  CHECK_EQ(root["a"]["b"][0].string, "10");
  CHECK_EQ(root["a"]["b"][1].string, "20");
  CHECK_EQ(root["a"]["b"][2]["c"].string, "deep");
  CHECK_EQ(root["d"].string, "1");
  CHECK_EQ(root.size(), 2);
  CHECK_EQ(root["a"]["b"].size(), 3);
}

TEST("a lookup that fails gives an empty value") {
  json::Value root;
  REQUIRE(parses("{\"a\": [1], \"s\": \"text\"}", root));

  CHECK_EQ(root["missing"].type, json::Value::NONE);
  CHECK_EQ(root["missing"]["deeper"]["still"][3].type, json::Value::NONE);
  CHECK_EQ(root["a"][1].type, json::Value::NONE);
  CHECK_EQ(root["a"][-1].type, json::Value::NONE);
  CHECK_EQ(root["a"][1000000].type, json::Value::NONE);
  // An index into an object, a key into an array, both into a string.
  CHECK_EQ(root[0].type, json::Value::NONE);
  CHECK_EQ(root["a"]["x"].type, json::Value::NONE);
  CHECK_EQ(root["s"][0].type, json::Value::NONE);
  CHECK_EQ(root["s"]["x"].type, json::Value::NONE);
  CHECK_EQ(root["s"].size(), 0);
  CHECK(!root["missing"].isString());
  CHECK(!root["missing"].isObject());
  CHECK(!root["missing"].isArray());
  CHECK_EQ(root["missing"].string, "");
}

TEST("the last of repeated keys counts") {
  json::Value root;
  REQUIRE(parses("{\"a\": 1, \"b\": 2, \"a\": 3}", root));
  CHECK_EQ(root["a"].string, "3");
  CHECK_EQ(root["b"].string, "2");
  // All members stay, in file order.
  REQUIRE(root.keys.size() == 3);
  CHECK_EQ(root.keys[0], "a");
  CHECK_EQ(root.keys[1], "b");
  CHECK_EQ(root.keys[2], "a");
  CHECK_EQ(root.values[0].string, "1");
}

TEST("keys are compared as bytes") {
  json::Value root;
  REQUIRE(parses("{\"A\": 1, \"\\u00e9\": 2, \"\": 3}", root));
  CHECK_EQ(root["a"].type, json::Value::NONE);
  CHECK_EQ(root["A"].string, "1");
  CHECK_EQ(root["\xc3\xa9"].string, "2");
  CHECK_EQ(root[""].string, "3");
}

//
// parse()
//

TEST("a failed parse resets the value") {
  json::Value value;
  REQUIRE(parses("{\"a\": [1, 2]}", value));
  REQUIRE(value.isObject());

  CHECK(!parses("[1, 2", value));
  CHECK_EQ(value.type, json::Value::NONE);
  CHECK_EQ(value.size(), 0);
  CHECK(value.keys.empty());
  CHECK(value.string.empty());
}

TEST("a second parse replaces the value") {
  json::Value value;
  REQUIRE(parses("{\"a\": 1}", value));
  REQUIRE(parses("[true]", value));
  CHECK(value.isArray());
  CHECK(value.keys.empty());
  CHECK_EQ(value.size(), 1);
}

TEST("null at the top level is a successful parse") {
  json::Value value;
  value.type = json::Value::STRING;
  value.string = "old";
  CHECK(parses("null", value));
  CHECK_EQ(value.type, json::Value::NONE);
}

TEST("depth limit counts arrays and objects together") {
  std::string text;

  for (int i = 0; i < 64; ++i)
    text += (i % 2) ? "{\"a\":" : "[";

  text += "1";

  for (int i = 63; i >= 0; --i)
    text += (i % 2) ? "}" : "]";

  json::Value value;
  CHECK(parses(text, value));

  text = "[" + text + "]";
  CHECK(!parses(text, value));
}

TEST("a document of 200000 elements") {
  std::string text = "[";

  for (int i = 0; i < 200000; ++i)
    text += i ? ",1" : "1";

  text += "]";
  json::Value value;
  REQUIRE(parses(text, value));
  CHECK_EQ(value.size(), 200000);
}

TEST("input that stops in the middle of every construct") {
  const std::string document =
      "{\"k\": [1, -2.5e3, true, false, null, \"s\\u00e9\\n\"], \"o\": {}}";
  json::Value value;
  REQUIRE(parses(document, value));

  // Every proper prefix is incomplete: the closing brace is the last
  // character.
  for (size_t length = 0; length < document.size(); ++length) {
    json::Value prefix;

    if (parses(document.substr(0, length), prefix))
      ut::fail(__FILE__, __LINE__,
               "accepted the prefix " + ut::quote(document.substr(0, length)));
  }
}

TEST("a single changed byte never crashes the reader") {
  const std::string document =
      "{\"k\": [1, -2.5e3, true, false, null, \"s\\u00e9\\n\"], \"o\": {}}";

  for (size_t i = 0; i < document.size(); ++i) {
    for (int byte = 0; byte < 256; byte += 5) {
      std::string changed = document;
      changed[i] = static_cast<char>(byte);
      json::Value value;
      parses(changed, value);
    }
  }
}

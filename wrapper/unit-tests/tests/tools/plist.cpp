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

// The property list reader (tools/plist.h): XML and binary (bplist00).

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "framework/files.h"
#include "framework/process.h"
#include "framework/test.h"
#include "tools/plist.h"
#include "tools/tools.h"

using namespace tools;

namespace {

std::string canonical(const plist::Value &value) {
  switch (value.type) {
  case plist::Value::NONE:
    return "none";
  case plist::Value::BOOLEAN:
    return value.boolean ? "T" : "F";
  case plist::Value::INTEGER:
    return "I" + value.string;
  case plist::Value::REAL:
    return "R" + value.string;
  case plist::Value::DATE:
    return "D" + value.string;
  case plist::Value::UID:
    return "U" + value.string;
  case plist::Value::DATA:
    return "X" + ut::quoteBytes(value.string);
  case plist::Value::STRING:
    return "S" + ut::quoteBytes(value.string);
  case plist::Value::ARRAY: {
    std::string out = "[";

    for (size_t i = 0; i < value.values.size(); ++i)
      out += (i ? "," : "") + canonical(value.values[i]);

    return out + "]";
  }
  case plist::Value::DICT: {
    std::string out = "{";

    for (size_t i = 0; i < value.values.size(); ++i)
      out += (i ? "," : "") + ut::quoteBytes(value.keys[i]) + ":" +
             canonical(value.values[i]);

    return out + "}";
  }
  }

  return "?";
}

// The result of parsing data: the canonical text, or "reject".
std::string parseToText(const std::string &data) {
  plist::Value value;

  if (!plist::parse(data, value))
    return "reject";

  return canonical(value);
}

bool parses(const std::string &data, plist::Value &value) {
  return plist::parse(data, value);
}

std::string xmlDocument(const std::string &body) {
  return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\">" +
         body + "</plist>\n";
}

// The documents in data/plist/cases that known bugs affect, with the reason.
// Each of them has a test of its own (TEST_XFAIL); the loops skip them.
struct KnownIssue {
  const char *name;
  const char *issue;
};

const KnownIssue KnownIssues[] = {
  {"invalid-xml-invalid-utf8", "NEW: bytes that are not UTF-8 in XML"},
  {"invalid-xml-truncated-utf8", "NEW: bytes that are not UTF-8 in XML"},
  {"invalid-bin-depth-empty-array-65", "NEW: depth limit of binary lists"},
};

bool isKnownIssue(const std::string &name) {
  for (const KnownIssue &issue : KnownIssues) {
    if (name == issue.name)
      return true;
  }

  return false;
}

// Parses one document of data/plist/cases and compares it with the file
// with the expected result. Returns true if they agree.
bool checkCase(const std::string &name) {
  const std::string dir = ut::dataDir() + "/plist/cases/";
  std::string document, expected;

  if (!getFileContent(dir + name + ".plist", document) ||
      !getFileContent(dir + name + ".expected", expected)) {
    ut::fail(__FILE__, __LINE__, "case " + name + ": no files");
    return false;
  }

  while (!expected.empty() && expected.back() == '\n')
    expected.pop_back();

  const std::string actual = parseToText(document);

  if (actual == expected)
    return true;

  ut::fail(__FILE__, __LINE__,
           "case " + name + ":\n    expected: " + expected.substr(0, 300) +
               "\n    actual:   " + actual.substr(0, 300));
  return false;
}

// Checks all documents whose name starts with prefix, except those of the known
// issues and those that start with exclude.
void checkCases(const std::string &prefix, const char *exclude = nullptr) {
  const std::string dir = ut::dataDir() + "/plist/cases";
  std::vector<std::string> names = listFiles(dir);
  std::sort(names.begin(), names.end());
  int count = 0;

  for (const std::string &name : names) {
    if (!endsWith(name, ".plist") || name.compare(0, prefix.size(), prefix) ||
        (exclude && !name.compare(0, strlen(exclude), exclude)))
      continue;

    const std::string base = name.substr(0, name.size() - 6);

    if (isKnownIssue(base))
      continue;

    checkCase(base);
    ++count;
  }

  CHECK(count > 10);
}

} // unnamed namespace

//
// The documents in data/plist/cases
//

TEST("XML documents give the value plistlib reads") {
  checkCases("xml-");
}

TEST("binary documents give the value plistlib reads") {
  checkCases("bin-");
}

TEST("invalid XML documents are rejected") {
  checkCases("invalid-xml-");
}

TEST("invalid binary documents are rejected") {
  checkCases("invalid-bin-");
}

//
// Known bugs
//

// "XML input is expected to be UTF-8" (plist.h), but a string with bytes
// that are not UTF-8 comes out as it is. plistlib rejects such a document,
// and so does CoreFoundation ("Unable to convert string to correct
// encoding", plutil of macOS 26).
TEST("XML text that is not UTF-8 is rejected") {
  checkCase("invalid-xml-invalid-utf8");
  checkCase("invalid-xml-truncated-utf8");
}

// 64 nested arrays are accepted in both formats, and 65 in neither, but a
// binary list with 65 nested arrays is accepted if the innermost one is
// empty: the limit counts the values inside the arrays and not the arrays.
TEST("the depth limit is the same in both formats") {
  checkCase("invalid-bin-depth-empty-array-65");
}

//
// Limits and strictness
//

// A binary list can refer to one object many times, and the parsed tree
// holds a copy for each reference. A list of a few hundred kilobytes can
// stand for gigabytes. The reader must stop at its budget before it
// allocates, so each of these returns quickly (a child process ends it
// after five seconds otherwise).
TEST("the memory budget is checked before allocating") {
  const char *const names[] = {
    "invalid-bin-expansion-array-of-big-string",
    "invalid-bin-expansion-array-of-big-data",
    "invalid-bin-expansion-array-of-big-utf16",
    "invalid-bin-expansion-billion-laughs",
    "invalid-bin-expansion-dict-keys",
    "invalid-bin-array-count-2-48",
    "invalid-bin-array-count-2-63",
    "invalid-bin-array-count-uint64-max",
    "invalid-bin-dict-count-2-48",
    "invalid-bin-dict-count-2-62",
    "invalid-bin-dict-count-2-63",
    "invalid-bin-set-count-2-48",
    "invalid-bin-data-count-2-48",
    "invalid-bin-string-count-2-48",
    "invalid-bin-utf16-count-2-48",
    "invalid-bin-utf16-count-2-63",
  };

  for (const char *name : names) {
    EXPECT_EXIT(0, "") {
      CHECK(checkCase(name));
    };
  }

  // Within the budget, shared objects are accepted and give the expected
  // result.
  CHECK(checkCase("bin-expansion-small"));
  CHECK(checkCase("bin-expansion-refs-to-medium-string"));
  CHECK(checkCase("bin-shared-object-is-copied"));
  CHECK(checkCase("bin-shared-container"));
}

// The integers of both formats go from -2^63 to 2^64 - 1. A binary integer
// of 16 bytes holds the numbers from 2^63 on, and 8 bytes are signed.
TEST("integers from INT64_MIN to UINT64_MAX in both formats") {
  CHECK(checkCase("bin-py-int-uint64-max"));
  CHECK(checkCase("bin-py-int-2-63"));
  CHECK(checkCase("bin-py-int-int64-min"));
  CHECK(checkCase("bin-py-int-int64-max"));
  CHECK(checkCase("bin-int-16-byte-uint64-max"));
  CHECK(checkCase("bin-int-16-byte-2-63"));
  CHECK(checkCase("bin-int-16-byte-minus-one"));
  CHECK(checkCase("bin-int-16-byte-int64-min"));
  CHECK(checkCase("bin-int-8-byte-uint64-max-is-signed"));
  CHECK(checkCase("invalid-bin-int-16-byte-2-64"));
  CHECK(checkCase("invalid-bin-int-16-byte-high-bit"));
  CHECK(checkCase("invalid-bin-int-16-byte-below-int64-min"));

  CHECK(checkCase("xml-integer-uint64-max"));
  CHECK(checkCase("xml-integer-int64-min"));
  CHECK(checkCase("invalid-xml-integer-above-uint64"));
  CHECK(checkCase("invalid-xml-integer-below-int64"));
}

// XML is read strictly: an end tag has nothing after its name, character
// references are valid ones, and base64 has no characters from outside its
// alphabet, no data after the padding and no group of one character.
TEST("strict XML and base64") {
  CHECK(checkCase("invalid-xml-string-end-with-junk"));
  CHECK(checkCase("invalid-xml-string-end-with-attribute"));
  CHECK(checkCase("invalid-xml-entity-numeric-upper-x"));
  CHECK(checkCase("invalid-xml-entity-numeric-nul"));
  CHECK(checkCase("invalid-xml-entity-numeric-surrogate-low"));
  CHECK(checkCase("invalid-xml-entity-numeric-above-unicode"));

  const char *const rejected[] = {
    "Q", "QUJDQ", "QQ=", "QQ===", "====", "=QQ=", "QUJD=", "QQ==QQ==",
    "QQ=A", "QQ-_", "QQ!!", "QU!JD", "QU=JD"
  };

  for (const char *text : rejected) {
    ut::Context context("base64 " + ut::quote(text));
    plist::Value value;
    CHECK(!parses(xmlDocument(std::string("<data>") + text + "</data>"),
                  value));
  }

  const struct {
    const char *text;
    const char *bytes;
  } accepted[] = {
    {"", ""}, {"QQ==", "A"}, {"QUI=", "AB"}, {"QUJD", "ABC"},
    {"QUI", "AB"}, {"QQ", "A"}, {" Q U\nJ\tD ", "ABC"}, {"QQ = =", "A"}
  };

  for (const auto &entry : accepted) {
    plist::Value value;
    REQUIRE(parses(xmlDocument(std::string("<data>") + entry.text +
                               "</data>"),
                   value));
    CHECK_EQ(value.type, plist::Value::DATA);
    CHECK_EQ(value.string, entry.bytes);
  }
}

//
// Values
//

TEST("types of the values of an XML list") {
  plist::Value value;
  REQUIRE(parses(xmlDocument("<array><string>s</string><integer>7</integer>"
                             "<real>1.5</real><true/><false/>"
                             "<date>2001-01-01T00:00:00Z</date>"
                             "<data>QQ==</data><array/><dict/></array>"),
                 value));
  REQUIRE(value.isArray());
  REQUIRE(value.size() == 9);
  CHECK_EQ(value[0].type, plist::Value::STRING);
  CHECK_EQ(value[1].type, plist::Value::INTEGER);
  CHECK_EQ(value[2].type, plist::Value::REAL);
  CHECK_EQ(value[3].type, plist::Value::BOOLEAN);
  CHECK(value[3].boolean);
  CHECK_EQ(value[4].type, plist::Value::BOOLEAN);
  CHECK(!value[4].boolean);
  CHECK_EQ(value[5].type, plist::Value::DATE);
  CHECK_EQ(value[6].type, plist::Value::DATA);
  CHECK(value[7].isArray());
  CHECK(value[8].isDict());
}

TEST("operator[] finds members and elements") {
  plist::Value root;
  REQUIRE(parses(xmlDocument(
                     "<dict><key>a</key><dict><key>b</key><array>"
                     "<string>x</string><dict><key>c</key><string>deep"
                     "</string></dict></array></dict><key>d</key>"
                     "<integer>1</integer></dict>"),
                 root));
  CHECK_EQ(root["a"]["b"][0].string, "x");
  CHECK_EQ(root["a"]["b"][1]["c"].string, "deep");
  CHECK_EQ(root["d"].string, "1");
  CHECK_EQ(root.size(), 2);
}

TEST("a lookup that fails gives an empty value") {
  plist::Value root;
  REQUIRE(parses(xmlDocument("<dict><key>a</key><array><true/></array>"
                             "<key>s</key><string>t</string></dict>"),
                 root));
  CHECK_EQ(root["missing"].type, plist::Value::NONE);
  CHECK_EQ(root["missing"]["x"][2].type, plist::Value::NONE);
  CHECK_EQ(root["a"][1].type, plist::Value::NONE);
  CHECK_EQ(root["a"][-1].type, plist::Value::NONE);
  CHECK_EQ(root["a"]["x"].type, plist::Value::NONE);
  CHECK_EQ(root["s"][0].type, plist::Value::NONE);
  CHECK_EQ(root["s"]["x"].type, plist::Value::NONE);
  CHECK_EQ(root[0].type, plist::Value::NONE);
  CHECK(!root["missing"].isString());
  CHECK(!root["missing"].isDict());
  CHECK(!root["missing"].isArray());
}

TEST("the last of repeated keys counts, in both formats") {
  // plistlib does the same; the members all stay in file order.
  const char *const names[] = {"xml-dict-repeated-key",
                               "bin-dict-last-key-wins"};

  for (const char *name : names) {
    std::string document;
    REQUIRE(getFileContent(ut::dataDir() + "/plist/cases/" + name + ".plist",
                           document));
    plist::Value root;
    REQUIRE(parses(document, root));
    CHECK_EQ(root.size(), root.keys.size());
    CHECK(root.size() >= 2);
  }

  plist::Value root;
  REQUIRE(parses(xmlDocument("<dict><key>a</key><integer>1</integer>"
                             "<key>a</key><integer>3</integer></dict>"),
                 root));
  CHECK_EQ(root["a"].string, "3");
  CHECK_EQ(root.size(), 2);

  std::string binary;
  REQUIRE(getFileContent(
      ut::dataDir() + "/plist/cases/bin-dict-last-key-wins.plist", binary));
  REQUIRE(parses(binary, root));
  CHECK_EQ(root["k"].string, "2");
}

TEST("a failed parse resets the value") {
  plist::Value value;
  REQUIRE(parses(xmlDocument("<dict><key>a</key><true/></dict>"), value));
  REQUIRE(value.isDict());

  CHECK(!parses("<plist><dict>", value));
  CHECK_EQ(value.type, plist::Value::NONE);
  CHECK_EQ(value.size(), 0);
  CHECK(value.keys.empty());
  CHECK(value.string.empty());

  REQUIRE(parses(xmlDocument("<dict><key>a</key><true/></dict>"), value));
  CHECK(!parses("bplist00", value));
  CHECK_EQ(value.type, plist::Value::NONE);
}

TEST("a second parse replaces the value") {
  plist::Value value;
  REQUIRE(parses(xmlDocument("<dict><key>a</key><true/></dict>"), value));
  REQUIRE(parses(xmlDocument("<array><true/></array>"), value));
  CHECK(value.isArray());
  CHECK(value.keys.empty());
  CHECK_EQ(value.size(), 1);
}

// The input text may be the string of the value that receives the result.
TEST("parsing the text that the result will replace") {
  plist::Value value;
  value.type = plist::Value::STRING;
  value.string = xmlDocument("<dict><key>a</key><string>b</string></dict>");
  REQUIRE(parses(value.string, value));
  CHECK_EQ(value["a"].string, "b");

  value = plist::Value();
  value.string = xmlDocument("<dict><key>a</key><string>b</string></dict>");
  CHECK(parses(value.string, value));

  value = plist::Value();
  value.string = "<plist><dict>";
  CHECK(!parses(value.string, value));
  CHECK_EQ(value.type, plist::Value::NONE);
  CHECK(value.string.empty());
}

TEST("the format is found from the first bytes") {
  std::string binary;
  REQUIRE(getFileContent(
      ut::dataDir() + "/plist/cases/bin-py-dict-simple.plist", binary));
  plist::Value value;
  REQUIRE(parses(binary, value));
  CHECK_EQ(value["a"].string, "1");

  // Anything that starts with "bplist" is binary, and only bplist00 is read.
  CHECK(!parses("bplist00", value));
  CHECK(!parses("bplist", value));
  CHECK(!parses("bplist15" + binary.substr(8), value));
  CHECK(!parses("bplist00<plist><true/></plist>", value));
  // A text that only looks like it is XML.
  CHECK(parses("  <plist><true/></plist>", value));
  CHECK_EQ(value.type, plist::Value::BOOLEAN);
}

TEST("a document of an empty string is not valid") {
  plist::Value value;
  CHECK(!parses("", value));
  CHECK(!parses(" ", value));
  CHECK(!parses(std::string("\0", 1), value));
}

TEST("a changed byte in a valid document never crashes the reader") {
  const char *const names[] = {"xml-py-sdk-like", "bin-py-sdk-like",
                               "bin-py-array-mixed", "xml-py-array-mixed"};

  for (const char *name : names) {
    std::string document;
    REQUIRE(getFileContent(ut::dataDir() + "/plist/cases/" + name + ".plist",
                           document));

    for (size_t i = 0; i < document.size(); ++i) {
      for (int byte = 0; byte < 256; byte += 17) {
        std::string changed = document;
        changed[i] = static_cast<char>(byte);
        plist::Value value;
        parses(changed, value);
      }
    }
  }
}

TEST("no prefix of a valid document is accepted") {
  const char *const names[] = {"xml-py-sdk-like", "bin-py-sdk-like",
                               "xml-py-dict-nested", "bin-py-dict-nested"};

  for (const char *name : names) {
    std::string document;
    REQUIRE(getFileContent(ut::dataDir() + "/plist/cases/" + name + ".plist",
                           document));

    for (size_t length = 0; length < document.size(); ++length) {
      plist::Value value;

      // The XML document ends with a newline after </plist>, which is
      // optional.
      if (length >= document.size() - 1 && document.back() == '\n')
        continue;

      if (parses(document.substr(0, length), value))
        ut::fail(__FILE__, __LINE__,
                 std::string(name) + ": accepted the first " +
                     std::to_string(length) + " bytes");
    }
  }
}

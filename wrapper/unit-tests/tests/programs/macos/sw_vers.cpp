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

// sw_vers: the output for the version and the product that a build asks for.

#include <map>
#include <string>

#include "framework/harness.h"
#include "framework/test.h"

using namespace harness;

namespace {

// The lines "Key: value" of the output of sw_vers, or of osxcross-conf
// ("export OSXCROSS_KEY="value""), as a map.
std::map<std::string, std::string> keyValues(const std::string &text,
                                             char separator) {
  std::map<std::string, std::string> values;

  for (const std::string &line : ut::splitLines(text)) {
    const size_t at = line.find(separator);

    if (at == std::string::npos)
      continue;

    std::string value = line.substr(at + 1);
    const size_t first = value.find_first_not_of(" \t");
    values[line.substr(0, at)] =
        first == std::string::npos ? "" : value.substr(first);
  }

  return values;
}

} // unnamed namespace

//
// sw_vers
//

TEST("without arguments it prints the three lines") {
  Installation inst;
  const Run run = inst.run("sw_vers", StringVector());
  CHECK_EQ(run.proc.exitCode, 0);
  const std::vector<std::string> lines = ut::splitLines(run.proc.out);
  REQUIRE(lines.size() == 3);
  CHECK_EQ(lines[0].compare(0, 12, "ProductName:"), 0);
  CHECK_EQ(lines[1].compare(0, 15, "ProductVersion:"), 0);
  CHECK_EQ(lines[2].compare(0, 13, "BuildVersion:"), 0);
  const std::map<std::string, std::string> values =
      keyValues(run.proc.out, ':');
  CHECK_EQ(values.at("ProductVersion"), "12.0");
  CHECK_EQ(values.at("BuildVersion"), "0CFFFF");
}

TEST("-productVersion is the default deployment target") {
  Installation inst;
  CHECK_EQ(inst.run("sw_vers", {"-productVersion"}).proc.out, "12.0\n");
  Installation old(Flavor::STABLE_SDK_10_13);
  CHECK_EQ(old.run("sw_vers", {"-productVersion"}).proc.out, "10.6\n");
}

TEST("the selected SDK does not change the default deployment "
     "target") {
  Installation inst(Flavor::LATEST_SDK_27_3);
  inst.linkSDK("MacOSX14.5.sdk");
  const Run run = inst.run("sw_vers", {"-productVersion"},
                            {"SDKROOT=" + inst.sdkPath("MacOSX14.5.sdk")});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "12.0\n");
}

TEST("-buildVersion") {
  Installation inst;
  const Run run = inst.run("sw_vers", {"-buildVersion"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "0CFFFF\n");
}

TEST("OSXCROSS_SW_VERS_OSX_VERSION sets the version") {
  Installation inst;
  CHECK_EQ(inst.run("sw_vers", {"-productVersion"},
                    {"OSXCROSS_SW_VERS_OSX_VERSION=10.11"})
               .proc.out,
           "10.11\n");
  const Run all = inst.run("sw_vers", StringVector(),
                           {"OSXCROSS_SW_VERS_OSX_VERSION=10.11"});
  CHECK_EQ(keyValues(all.proc.out, ':').at("ProductVersion"), "10.11");
}

TEST("MACOSX_DEPLOYMENT_TARGET sets the version") {
  Installation inst;
  CHECK_EQ(inst.run("sw_vers", {"-productVersion"},
                    {"MACOSX_DEPLOYMENT_TARGET=10.15"})
               .proc.out,
           "10.15\n");
  // OSXCROSS_SW_VERS_OSX_VERSION comes first.
  CHECK_EQ(inst.run("sw_vers", {"-productVersion"},
                    {"MACOSX_DEPLOYMENT_TARGET=10.15",
                     "OSXCROSS_SW_VERS_OSX_VERSION=10.9"})
               .proc.out,
           "10.9\n");
}

// A build that asks for 10.13.6 gets 10.13 as the product version.
TEST("a version with a patch level") {
  Installation inst;
  const Run run = inst.run("sw_vers", {"-productVersion"},
                           {"MACOSX_DEPLOYMENT_TARGET=10.13.6"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "10.13.6\n");
}

// Apple's sw_vers prints the ProductName of SystemVersion.plist, which is
// "Mac OS X" up to 10.15 and "macOS" from 11.0 on: the SDKs 10.8, 10.10,
// 10.12 and 10.14 have "Mac OS X", the SDKs from 11.0 on have "macOS". The
// marketing names "OS X" and "macOS" of 10.8 to 10.15 are not used there.
TEST("the product name before 11.0 is Mac OS X") {
  Installation inst;
  for (const char *version :
       {"10.6", "10.7.5", "10.8", "10.11.6", "10.12", "10.15"}) {
    const Run run = inst.run("sw_vers", {"-productName"},
                             {std::string("MACOSX_DEPLOYMENT_TARGET=") +
                              version});
    CHECK_EQ(run.proc.out, "Mac OS X\n");
  }
}

TEST("the product name from 11.0 on is macOS") {
  Installation inst;
  for (const char *version : {"11.0", "12.0", "27.3"}) {
    const Run run = inst.run("sw_vers", {"-productName"},
                             {std::string("MACOSX_DEPLOYMENT_TARGET=") +
                              version});
    CHECK_EQ(run.proc.out, "macOS\n");
  }

  const Run all = inst.run("sw_vers", StringVector());
  CHECK_EQ(keyValues(all.proc.out, ':').at("ProductName"), "macOS");
}

TEST("both spellings of each option") {
  Installation inst;
  const struct {
    const char *option;
    const char *output;
  } options[] = {
    {"-productName", "macOS\n"}, {"--productName", "macOS\n"},
    {"-productVersion", "12.0\n"}, {"--productVersion", "12.0\n"},
    {"-productVersionExtra", "\n"}, {"--productVersionExtra", "\n"},
    {"-buildVersion", "0CFFFF\n"}, {"--buildVersion", "0CFFFF\n"},
  };

  for (const auto &entry : options) {
    ut::Context context(entry.option);
    const Run run = inst.run("sw_vers", {entry.option});
    CHECK_EQ(run.proc.exitCode, 0);
    CHECK_EQ(run.proc.out, entry.output);
  }
}

// A value that is not a version is replaced by the version of the SDK.
TEST("a version that is no version is the one of the SDK") {
  Installation inst;
  CHECK_EQ(inst.run("sw_vers", {"-productVersion"},
                    {"OSXCROSS_SW_VERS_OSX_VERSION=foo"}).proc.out,
           "27.3\n");
  CHECK_EQ(inst.run("sw_vers", {"-productVersion"},
                    {"MACOSX_DEPLOYMENT_TARGET=foo"}).proc.out,
           "27.3\n");
}

TEST("more than one option prints nothing") {
  Installation inst;
  const Run run = inst.run("sw_vers", {"-productName", "-productVersion"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "");
}

TEST("an option that it does not know fails") {
  Installation inst;
  const Run run = inst.run("sw_vers", {"-nonsense"});
  CHECK_EQ(run.proc.exitCode, 1);
  CHECK_EQ(run.proc.out, "");
}

TEST("with a target in the name") {
  Installation inst;
  const Run run = inst.run("x86_64-apple-darwin27.3-sw_vers",
                           {"-productVersion"});
  CHECK_EQ(run.proc.exitCode, 0);
  CHECK_EQ(run.proc.out, "12.0\n");
}

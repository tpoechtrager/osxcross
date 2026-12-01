#!/usr/bin/env python3
#
# Generates the test data of wrapper/unit-tests:
#
#   json            JSON documents and the values a correct reader gives
#   plist           property lists and the values a correct reader gives
#   response-files  response files and the arguments read from them
#   sdk             small SDK directories
#   fake-clang      scripts that stand in for Clang, with their headers
#   tool-probes     tools that record arguments and response-file inputs
#
# The data is not in the repository: the Makefile runs this script and
# writes it to obj/data, which the tests read. The generators are in the
# modules of scripts/fixtures. To write it by hand:
#
#   python3 -I wrapper/unit-tests/scripts/gen-fixtures.py [--out DIR] \
#     [json|plist|rsp|sdk|fake-clang|tool-probes]...
#
# The output is the same on every run. Needs Python 3.4 or later and only
# the standard library.
#
# The expected values come from Python's json and plistlib modules. Where
# Python differs from RFC 8259 or from the documentation of the wrapper's
# reader (tools/json.h, tools/plist.h), the case states the expected result
# itself and says why.

import os
import sys

# python -I does not put the directory of the script in sys.path.
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
# The modules would write __pycache__ into the source tree.
sys.dont_write_bytecode = True

from fixtures import common  # noqa: E402
from fixtures.fake_tools import (  # noqa: E402
    generate_fake_clang, generate_tool_probes)
from fixtures.json_cases import generate_json  # noqa: E402
from fixtures.plist_cases import generate_plist  # noqa: E402
from fixtures.rsp_cases import generate_rsp, verify_rsp  # noqa: E402
from fixtures.sdk import generate_sdk  # noqa: E402


TARGETS = {
    'json': generate_json,
    'plist': generate_plist,
    'rsp': generate_rsp,
    'rsp-verify': verify_rsp,
    'sdk': generate_sdk,
    'fake-clang': generate_fake_clang,
    'tool-probes': generate_tool_probes,
}

# What runs without arguments
DEFAULT_TARGETS = ['json', 'plist', 'rsp', 'sdk', 'fake-clang', 'tool-probes']


def main(argv):
    args = argv[1:]

    if args[:1] == ['--out']:
        if len(args) < 2:
            sys.stderr.write('--out needs a directory\n')
            return 2

        common.DATA_DIR = os.path.abspath(args[1])
        args = args[2:]

    names = args or DEFAULT_TARGETS

    for name in names:
        if name not in TARGETS:
            sys.stderr.write('unknown target: %s\n' % name)
            return 2

    for name in names:
        count = TARGETS[name]()

        if count:
            print('%s: %d cases' % (name, count))

    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))

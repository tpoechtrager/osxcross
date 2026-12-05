# Fake compilers and the tools that record their arguments.

import os
import sys
from fixtures import common
from fixtures.common import clean_dir, write_file


# The fake compilers: scripts that the wrapper finds in the PATH, and the
# directory with the headers of a Clang installation.
FAKE_CLANGS = [
    # version, name of the directory in lib/clang
    ('23.1.5', '23'),
    ('17.0.6', '17'),
    ('16.0.6', '16'),
    ('15.0.7', '15'),
    ('14.0.6', '14.0.6'),
    ('13.0.1', '13.0.1'),
    ('12.0.1', '12.0.1'),
    ('10.0.1', '10.0.1'),
    ('3.8.0', '3.8.0'),
    ('3.7.1', '3.7.1'),
    ('3.4.0', '3.4.0'),
]

FAKE_CLANG_SCRIPT = '''#!/bin/sh
# A stand-in for clang %(version)s. The wrapper tests never compile anything;
# the wrapper only looks at the directories around this file, and asks for
# the version and the resource directory if it does not find the headers.
dir=$(cd "$(dirname "$0")/.." && pwd)
case "$1" in
  --version)
    echo "clang version %(version)s"
    echo "Target: x86_64-unknown-linux-gnu"
    ;;
  -print-resource-dir)
    echo "$dir/lib/clang/%(resource)s"
    ;;
  *)
    echo "fake clang %(version)s: not a compiler" 1>&2
    exit 1
    ;;
esac
'''


def generate_fake_clang():
    root = os.path.join(common.DATA_DIR, 'fake-clang')
    clean_dir(root)

    for version, resource in FAKE_CLANGS:
        base = os.path.join(root, 'clang-' + version)
        script = FAKE_CLANG_SCRIPT % {'version': version,
                                      'resource': resource}

        for tool in ('clang', 'clang++'):
            path = os.path.join(base, 'bin', tool)
            write_file(path, script)
            os.chmod(path, 0o755)

        write_file(os.path.join(base, 'lib', 'clang', resource, 'include',
                                'xmmintrin.h'), b'')

    # A Clang with several directories in lib/clang: the highest version that
    # has the headers wins, so 22 (without them) and "notes" are skipped.
    base = os.path.join(root, 'clang-several-versions')
    script = FAKE_CLANG_SCRIPT % {'version': '20.1.0', 'resource': '20'}

    for tool in ('clang', 'clang++'):
        path = os.path.join(base, 'bin', tool)
        write_file(path, script)
        os.chmod(path, 0o755)

    for resource in ('18', '20'):
        write_file(os.path.join(base, 'lib', 'clang', resource, 'include',
                                'xmmintrin.h'), b'')

    write_file(os.path.join(base, 'lib', 'clang', '22', 'include',
                            'stdint.h'), b'')
    write_file(os.path.join(base, 'lib', 'clang', 'notes', 'include',
                            'xmmintrin.h'), b'')

    return len(FAKE_CLANGS) + 1


# The exit codes of a probe that sends SIGTERM to its parent: the signal
# arrived at the probe's parent while it waited, or it did not. The same
# values are in tests/execution.cpp.
PARENT_SIGNALED = 23
PARENT_NOT_SIGNALED = 24

# The probes find python3 next to them (see generate_tool_probes()), so the
# line does not name the interpreter by its path, which can be longer than
# the kernel allows for a line like this one.
PROBE_HEADER = ('#!/usr/bin/env python3\n'
                'PARENT_SIGNALED = %d\nPARENT_NOT_SIGNALED = %d\n' %
                (PARENT_SIGNALED, PARENT_NOT_SIGNALED))

TOOL_PROBE = '''"""Report the tool, response-file path and arguments as NUL-separated bytes."""

import os
import select
import shlex
import signal
import socket
import sys

tool = os.path.basename(sys.argv[0])
args = sys.argv[1:]

if tool == "clang":
    if args == ["--version"]:
        print(os.environ.get("OSXCROSS_TEST_PROBE_VERSION",
                             "clang version 23.1.5"))
        sys.exit(0)
    if args == ["-print-resource-dir"]:
        default = os.path.join(os.path.dirname(sys.argv[0]), "../lib/clang/23")
        print(os.environ.get("OSXCROSS_TEST_PROBE_RESOURCE_DIR", default))
        sys.exit(0)

response = ""
if len(args) == 1 and args[0].startswith("@"):
    response = args[0][1:]
    with open(response) as stream:
        args = shlex.split(stream.read())

fields = [tool, response] + args
for name in os.environ.get("OSXCROSS_TEST_PROBE_VARIABLES", "").split():
    fields.append(name + "=" + os.environ.get(name, "<unset>"))
sys.stdout.buffer.write(b"\\0".join(os.fsencode(field) for field in fields)
                        + b"\\0")
sys.stdout.buffer.flush()

if os.environ.get("OSXCROSS_TEST_PROBE_SIGNAL"):
    os.kill(os.getpid(), signal.SIGTERM)

if (os.path.basename(response).startswith("osxcross-")
        and os.environ.get("OSXCROSS_TEST_PROBE_SIGNAL_PARENT")):
    reader, writer = socket.socketpair()
    with reader, writer:
        # Keep signals delivered before select() starts.
        writer.setblocking(False)
        signal.signal(signal.SIGTERM, lambda *_: None)
        signal.set_wakeup_fd(writer.fileno())
        try:
            os.kill(os.getppid(), signal.SIGTERM)
            try:
                ready, _, _ = select.select([reader], [], [], 3)
            except InterruptedError:  # Python 3.4 can return EINTR.
                ready, _, _ = select.select([reader], [], [], 3)
        finally:
            signal.set_wakeup_fd(-1)
    sys.exit(PARENT_SIGNALED if ready else PARENT_NOT_SIGNALED)

sys.exit(int(os.environ.get("OSXCROSS_TEST_PROBE_EXIT_CODE", "0")))
'''


# The LLVM programs that the wrapper starts for the tools that it does not
# change (see Programs in programs.cpp), besides llvm-nm and llvm-lipo.
LLVM_PROGRAMS = (
    'llvm-otool', 'llvm-ar', 'llvm-libtool-darwin', 'llvm-install-name-tool',
    'llvm-ranlib', 'llvm-readtapi', 'llvm-objdump', 'llvm-strip',
    'llvm-strings', 'llvm-size', 'llvm-symbolizer', 'llvm-cov',
    'llvm-profdata', 'llvm-readobj', 'llvm-readelf', 'llvm-dwarfdump',
    'llvm-cxxfilt', 'llvm-objcopy', 'llvm-config', 'llvm-dis', 'llvm-link',
    'llvm-lto', 'llvm-lto2', 'llvm-bcanalyzer', 'llvm-bitcode-strip',
)


TOOL_PROBE_INPUTS = {
    'compiler.rsp': '-c "source file.c" -o "result file.o" ""\n',
    'as.rsp': '-Q -q -V -o "result file.o" "source file.s"\n',
    'ld.rsp': ('-arch arm64 -macosx_version_min 11.2 -sdk_version 26.1\n'
               '"-Llibrary dir" -o "result file" "source file.o"\n'),
    'ld-version.rsp': '-v\n',
    'cycle.rsp': '@cycle.rsp\n',
    'empty.a': '!<arch>\n',
    'input file.c': 'MESSAGE\nNUMBER\n',
    'preprocess.rsp': ('-E -P -x c\n"-DMESSAGE=\\"hello world\\""\n'
                       '-DNUMBER=42\n"input file.c"\n'),
    'source file.s': ('.text\n.globl _wrapper_test\n.p2align 2\n'
                     '_wrapper_test:\n.long 0\n'),
    'macho-as.rsp': '-Q -V -o "output file.o" "source file.s"\n',
    'macho-ld.rsp': ('-dylib -macos_version_min 12.1 -sdk_version 27.3 '
                     '-o "output file.dylib" "output file.o"\n'),
}


def generate_tool_probes():
    root = os.path.join(common.DATA_DIR, 'tool-probes')
    clean_dir(root)

    tools = ('clang', 'ld64.lld', 'llvm-lipo', 'llvm-nm', 'man',
             'osxcross-cctools-lipo', 'pkg-config') + LLVM_PROGRAMS
    for tool in tools:
        path = os.path.join(root, 'bin', tool)
        write_file(path, PROBE_HEADER + TOOL_PROBE)
        os.chmod(path, 0o755)
    os.symlink(sys.executable, os.path.join(root, 'bin', 'python3'))

    write_file(os.path.join(root, 'lib', 'clang', '23', 'include',
                            'xmmintrin.h'), b'')
    write_file(os.path.join(root, 'resource-root', 'include', 'xmmintrin.h'),
               b'')
    for name, data in sorted(TOOL_PROBE_INPUTS.items()):
        write_file(os.path.join(root, 'inputs', name), data)

    return len(tools) + len(TOOL_PROBE_INPUTS)

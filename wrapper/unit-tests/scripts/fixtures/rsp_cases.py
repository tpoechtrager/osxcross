# Response files and the arguments that Clang and GCC read from them.

import os
import shutil
from fixtures import common
from fixtures.common import clean_dir, quote_bytes, write_file


#
# Response files
#

# Each case is a response file and the arguments that each program reads
# from it. The expected results are written to <name>.clang and <name>.gcc:
#
#   [<arg>,...]   the arguments, quoted as in the JSON files
#   unread        the wrapper leaves @<file> as it is
#
# ld64.lld reads files as Clang does, so .clang is also the result for it.
# A case without a .gcc file is not tested with GCC, for example one with a
# NUL byte that Clang and ld64.lld do not read the same way.
#
# "python3 -I gen-fixtures.py rsp-verify" runs the real compilers on every
# case and compares how they split the file with the expected arguments:
# Clang and GCC 16 and 9.5 with -###, where the paths are given by the
# environment variables UT_CLANG, UT_GCC and UT_OLD_GCC.

RSP_CASES = []


def rsp(name, content, clang, gcc='same'):
    """clang and gcc: a list of arguments, 'unread', 'same' (as for clang)
    or None (not tested)."""
    if isinstance(content, str):
        content = content.encode('utf-8')

    RSP_CASES.append((name, content, clang, gcc))


def args_text(value):
    if value == 'unread':
        return 'unread'

    return '[' + ','.join(
        quote_bytes(a if isinstance(a, bytes) else a.encode('utf-8'))
        for a in value) + ']'


def define_rsp_cases():
    # Separators
    rsp('simple', '-DA=1 -DB=2\n', ['-DA=1', '-DB=2'])
    rsp('separators', '-DA\t-DB\n-DC\r\n-DD  -DE\n\n\n-DF',
        ['-DA', '-DB', '-DC', '-DD', '-DE', '-DF'])
    rsp('crlf', '-DA\r\n-DB\r\n', ['-DA', '-DB'])
    rsp('empty-file', '', [])
    rsp('whitespace-only', ' \t\r\n \n', [])
    rsp('leading-and-trailing-space', '  \n -DA \t\n ', ['-DA'])
    rsp('one-argument-without-newline', '-DA', ['-DA'])
    # GCC also splits at a vertical tab and a form feed, LLVM does not
    rsp('form-feed-and-vertical-tab', '-DA\f-DB\v-DC',
        ['-DA\f-DB\x0b-DC'], gcc=['-DA', '-DB', '-DC'])

    # Quotes
    rsp('double-quotes', '"-DA=b c" -DD', ['-DA=b c', '-DD'])
    rsp('single-quotes', "'-DA=b c' -DD", ['-DA=b c', '-DD'])
    rsp('quote-inside-a-word', '-DA="b c"d', ['-DA=b cd'])
    rsp('mixed-quotes', '"-DA=\'b\'" \'-DB="c"\'', ["-DA='b'", '-DB="c"'])
    rsp('empty-quotes', '-DA "" -DB', ['-DA', '', '-DB'])
    rsp('empty-single-quotes', "-DA '' -DB", ['-DA', '', '-DB'])
    rsp('adjacent-quotes', '-DA="b""c"\'d\'', ['-DA=bcd'])
    rsp('newline-in-quotes', '"-DA=b\nc" -DD', ['-DA=b\nc', '-DD'])
    rsp('tab-in-quotes', '"-DA=b\tc"', ['-DA=b\tc'])
    rsp('unterminated-double-quote', '"-DA=b c', ['-DA=b c'])
    rsp('unterminated-single-quote', "'-DA=b c", ['-DA=b c'])
    rsp('quote-after-quote', '"a"b"c d"e', ['abc de'])

    # Backslashes: all GCC versions read these the same way
    rsp('backslash-space', '-DA=b\\ c', ['-DA=b c'])
    rsp('backslash-quote', '-DA=\\"b', ['-DA="b'])
    rsp('backslash-single-quote', "-DA=\\'b", ["-DA='b"])
    rsp('backslash-backslash', '-DA=b\\\\c', ['-DA=b\\c'])
    rsp('backslash-letter-outside-quotes', '-DA=b\\c', ['-DA=bc'])
    rsp('backslash-at-sign', '-DA=\\@x', ['-DA=@x'])
    rsp('backslash-in-double-quotes',
        '"-DA=\\"b\\\\c\\$d\\`e"', ['-DA="b\\c$d`e'])
    rsp('backslash-at-the-end', '-DA\\', ['-DA\\'], gcc=['-DA'])
    rsp('backslash-at-the-end-in-double-quotes', '"-DA=a\\',
        ['-DA=a\\'], gcc=['-DA=a'])
    rsp('backslash-after-newline-at-the-end', '-DA\n-DB\\', ['-DA', '-DB\\'],
        gcc=['-DA', '-DB'])
    rsp('backslash-only', '\\', ['\\'], gcc=[''])
    rsp('empty-argument-from-backslash', '-DA \\"\\" -DB',
        ['-DA', '""', '-DB'])

    # Backslashes that GCC 14 and GCC 15 read differently: the wrapper
    # leaves the file to GCC
    rsp('backslash-letter-in-double-quotes', '"-DA=b\\nc"', ['-DA=bnc'],
        gcc='unread')
    rsp('backslash-in-single-quotes', "'-DA=b\\nc'", ['-DA=bnc'],
        gcc='unread')
    rsp('backslash-escaped-quote-in-single-quotes', "'-DA=b\\'c'",
        ["-DA=b'c"], gcc='unread')
    rsp('backslash-newline', '-DA=b\\\nc', ['-DA=b\nc'], gcc='unread')
    rsp('backslash-crlf', '-DA=b\\\r\nc', ['-DA=b\r', 'c'])
    rsp('backslash-newline-in-double-quotes', '"-DA=b\\\nc"',
        ['-DA=b\nc'], gcc='unread')
    rsp('backslash-at-the-end-in-single-quotes', "'-DA=a\\", ['-DA=a\\'],
        gcc='unread')
    rsp('backslash-letter-after-a-good-line',
        '-DA\n"-DB=\\\\"\n"-DC=\\x"\n-DD', ['-DA', '-DB=\\', '-DC=x', '-DD'],
        gcc='unread')

    # Byte order marks and encodings
    rsp('utf8-byte-order-mark', b'\xef\xbb\xbf-DA -DB', ['-DA', '-DB'],
        gcc=[b'\xef\xbb\xbf-DA', '-DB'])
    rsp('utf8-byte-order-mark-only', b'\xef\xbb\xbf', [], gcc=[b'\xef\xbb\xbf'])
    rsp('utf8-byte-order-mark-in-the-middle', b'-DA \xef\xbb\xbf-DB',
        ['-DA', b'\xef\xbb\xbf-DB'])
    rsp('utf16-le', b'\xff\xfe-\x00D\x00A\x00\n\x00', 'unread',
        gcc=[b'\xff\xfe-'])
    rsp('utf16-be', b'\xfe\xff\x00-\x00D\x00A', 'unread', gcc=[b'\xfe\xff'])
    rsp('utf16-bom-only', b'\xff\xfe', 'unread', gcc=[b'\xff\xfe'])
    rsp('one-byte-like-a-utf16-bom', b'\xff -DA', [b'\xff', '-DA'])
    rsp('utf8-text', '-DA=é€ "-DB=中 文" \U0001f600', ['-DA=é€', '-DB=中 文',
                                                       '\U0001f600'])
    rsp('latin1-bytes', b'-DA=\xe9 -DB', [b'-DA=\xe9', '-DB'])

    # NUL bytes: GCC reads the file as a C string
    rsp('nul-byte', b'-DA\x00-DB\n', None, gcc=['-DA'])
    rsp('nul-byte-first', b'\x00-DA', None, gcc=[])
    rsp('nul-byte-in-quotes', b'"-DA=b\x00c"', None, gcc=['-DA=b'])

    # @ in a file: no file of that name
    rsp('at-sign-in-the-middle', '-DA=@x a@b', ['-DA=@x', 'a@b'])

    # A lot of data
    rsp('many-arguments', ''.join('-DM%d=%d\n' % (i, i) for i in range(20000)),
        ['-DM%d=%d' % (i, i) for i in range(20000)])
    rsp('long-argument', '-DA=' + 'x' * 100000, ['-DA=' + 'x' * 100000])
    rsp('long-quoted-argument', '"-DA=' + 'x y' * 30000 + '"',
        ['-DA=' + 'x y' * 30000])


def generate_rsp():
    define_rsp_cases()
    out = os.path.join(common.DATA_DIR, 'response-files', 'cases')
    clean_dir(out)
    seen = set()

    for name, content, clang, gcc in sorted(RSP_CASES, key=lambda c: c[0]):
        assert name not in seen, name
        seen.add(name)
        write_file(os.path.join(out, name + '.rsp'), content)

        if clang is not None:
            write_file(os.path.join(out, name + '.clang'),
                       args_text(clang) + '\n')

        if gcc == 'same':
            gcc = clang

        if gcc is not None:
            write_file(os.path.join(out, name + '.gcc'),
                       args_text(gcc) + '\n')

    return len(seen)


def verify_rsp():
    """Compares the expected arguments with the real compilers."""
    import subprocess
    import tempfile

    define_rsp_cases()
    compilers = [
        ('clang', os.environ.get('UT_CLANG', '/opt/llvm/23.1.5/bin/clang')),
        ('gcc', os.environ.get('UT_GCC', '/usr/bin/gcc')),
        ('gcc', os.environ.get('UT_OLD_GCC', '/opt/gcc/9.5.0/bin/gcc'))]
    work = tempfile.mkdtemp(prefix='gen-fixtures-')
    problems = []
    checked = 0

    with open(os.path.join(work, 'x.c'), 'w') as f:
        f.write('int x;\n')

    for name, content, clang, gcc in sorted(RSP_CASES, key=lambda c: c[0]):
        if gcc == 'same':
            gcc = clang

        with open(os.path.join(work, 'case.rsp'), 'wb') as f:
            f.write(content)

        for kind, path in compilers:
            expected = clang if kind == 'clang' else gcc

            if expected is None or expected == 'unread' or \
                    not os.path.exists(path):
                continue

            base = [path, '-###', '-fsyntax-only']

            def run(arguments):
                r = subprocess.run(base + arguments + ['x.c'], cwd=work,
                                   stdout=subprocess.PIPE,
                                   stderr=subprocess.PIPE)
                # The tokens of a file are decoded as Latin-1 above, which
                # makes them bytes again here
                return r.stderr

            def run_bytes():
                argv = [path.encode(), b'-###', b'-fsyntax-only']

                for a in expected:
                    argv.append(a if isinstance(a, bytes)
                                else a.encode('utf-8'))

                argv.append(b'x.c')
                return subprocess.run(argv, cwd=work, stdout=subprocess.PIPE,
                                      stderr=subprocess.PIPE).stderr

            checked += 1
            from_file = run(['@case.rsp'])
            from_tokens = run_bytes()

            if from_file != from_tokens:
                problems.append('%s with %s: the file and the expected '
                                'arguments give different commands'
                                % (name, path))

    shutil.rmtree(work)
    print('rsp-verify: %d comparisons' % checked)

    if problems:
        raise SystemExit('\n'.join(problems))

    return 0

# JSON documents and the values a correct reader gives.

import json
import os
from fixtures import common
from fixtures.common import clean_dir, quote_bytes, write_file


#
# JSON
#

# The canonical text of a value, which the C++ test builds from the parsed
# value in the same way (see tests/tools/json.cpp):
#
#   null, true, false
#   N<number as written>
#   "<string>"       bytes below 0x20, '"', '\' and from 0x7f on as \xHH
#   [<value>,...]
#   {<key>:<value>,...}   in file order, repeated keys included


class Num(str):
    """A number, kept as written."""


class Obj(list):
    """An object: a list of (key, value) pairs, repeated keys included."""


def canonical(value):
    if value is None:
        return 'null'

    if value is True:
        return 'true'

    if value is False:
        return 'false'

    if isinstance(value, Num):
        return 'N' + str(value)

    if isinstance(value, str):
        return quote_bytes(value.encode('utf-8'))

    if isinstance(value, Obj):
        return '{' + ','.join(
            quote_bytes(k.encode('utf-8')) + ':' + canonical(v)
            for k, v in value) + '}'

    if isinstance(value, list):
        return '[' + ','.join(canonical(v) for v in value) + ']'

    raise ValueError('unexpected value %r' % (value,))


def reject_constant(name):
    # NaN and Infinity are not JSON (RFC 8259); Python reads them anyway.
    raise ValueError(name)


def python_expectation(data):
    """What Python's json module says about the document, as text."""
    try:
        text = data.decode('utf-8')
        value = json.loads(text, object_pairs_hook=Obj, parse_int=Num,
                           parse_float=Num, parse_constant=reject_constant)
    except (ValueError, RuntimeError):
        return 'reject'

    return canonical(value)


def nested(open_char, close_char, depth, inner='1'):
    return open_char * depth + inner + close_char * depth


def nested_objects(depth):
    return '{"a":' * depth + '1' + '}' * depth


# (name, document, expected); expected None: use Python's answer.
JSON_CASES = []


def case(name, document, expected=None):
    if isinstance(document, str):
        document = document.encode('utf-8')

    JSON_CASES.append((name, document, expected))


def define_json_cases():
    # Scalars at the top level (RFC 8259 allows them)
    for name, text in [
            ('null', 'null'), ('true', 'true'), ('false', 'false'),
            ('zero', '0'), ('negative-zero', '-0'), ('int', '42'),
            ('negative-int', '-17'), ('fraction', '1.5'),
            ('negative-fraction', '-0.25'), ('exponent', '1e5'),
            ('exponent-upper', '1E5'), ('exponent-plus', '1E+2'),
            ('exponent-minus', '1e-2'), ('fraction-exponent', '-1.5e10'),
            ('zero-fraction', '0.0'), ('zero-exponent', '0e0'),
            ('big-int', '123456789012345678901234567890'),
            ('big-float', '1.7976931348623157e308'),
            ('tiny-float', '5e-324'),
            ('empty-string', '""'), ('string', '"abc"'),
            ('string-with-spaces', '"a b  c"')]:
        case('valid-scalar-' + name, text)

    # Whitespace
    case('valid-space-around', '  \t\r\n  [1]  \t\r\n ')
    case('valid-space-inside', '[ 1 ,\t2 ,\r\n3 ]')
    case('valid-space-object', '{ "a" : 1 ,\n "b"\t:\r2 }')
    case('valid-space-newline-end', '{}\n')

    # Strings and escapes
    case('valid-escapes', r'"\" \\ \/ \b \f \n \r \t"')
    case('valid-unicode-escape', r'"\u00e9 \u00E9 \u20ac \u0041"')
    case('valid-unicode-escape-nul', r'"a\u0000b"')
    case('valid-unicode-escape-control', r'"\u001f\u007f\u0080"')
    case('valid-surrogate-pair', r'"\ud83d\ude00 \uD83D\uDE00"')
    case('valid-surrogate-pair-max', r'"\udbff\udfff"')
    case('valid-surrogate-pair-min', r'"\ud800\udc00"')
    case('valid-boundary-escapes', r'"\u007f \u0080 \u07ff \u0800 \uffff"')
    case('valid-raw-utf8', '"\u00e9\u20ac\U0001f600"')
    case('valid-raw-del', '"a\x7fb"')
    case('valid-raw-slash', '"a/b"')
    case('valid-long-string', '"' + 'x' * 20000 + '"')
    case('valid-escaped-quote-at-end', r'"abc\\"')

    # Arrays
    case('valid-array-empty', '[]')
    case('valid-array-numbers', '[1, 2.5, -3, 4e2]')
    case('valid-array-mixed', '[null, true, false, "s", 1, [], {}]')
    case('valid-array-nested', '[[[]], [[1], [2, [3]]]]')
    case('valid-array-large', '[' + ','.join(str(i) for i in range(2000)) + ']')

    # Objects
    case('valid-object-empty', '{}')
    case('valid-object-simple', '{"a": 1, "b": "two", "c": [3]}')
    case('valid-object-nested', '{"a": {"b": {"c": {"d": null}}}}')
    case('valid-object-empty-key', '{"": 1}')
    case('valid-object-escaped-key', r'{"a\nb": 1, "\u00e9": 2}')
    case('valid-object-duplicate-keys', '{"a": 1, "b": 2, "a": 3, "a": 4}')
    case('valid-object-duplicate-keys-types',
         '{"a": {"x": 1}, "a": [1], "a": "s"}')
    case('valid-object-sdk-like',
         '{"Version": "27.3", "DisplayName": "macOS 27.3", '
         '"SupportedTargets": {"macosx": {"Archs": ["arm64", "x86_64"], '
         '"MinimumDeploymentTarget": "12.0"}}}')

    # Depth: the reader accepts up to 64 nested arrays or objects
    case('valid-depth-array-64', nested('[', ']', 64))
    case('valid-depth-object-64', nested_objects(64))
    case('valid-depth-mixed-64',
         '[{"a":' * 32 + '1' + '}]' * 32)
    case('invalid-depth-array-65', nested('[', ']', 65), 'reject')
    case('invalid-depth-object-65', nested_objects(65), 'reject')
    case('invalid-depth-array-1000', nested('[', ']', 1000), 'reject')
    case('invalid-depth-array-unclosed', '[' * 5000, 'reject')

    # Syntax errors
    for name, text in [
            ('empty', ''), ('space-only', ' \t\r\n'),
            ('open-array', '['), ('close-array', ']'),
            ('open-object', '{'), ('close-object', '}'),
            ('array-unclosed', '[1'), ('array-unclosed-comma', '[1,'),
            ('object-unclosed', '{"a":1'),
            ('array-trailing-comma', '[1,]'),
            ('array-leading-comma', '[,1]'),
            ('array-double-comma', '[1,,2]'),
            ('array-missing-comma', '[1 2]'),
            ('object-trailing-comma', '{"a":1,}'),
            ('object-missing-value', '{"a":}'),
            ('object-missing-colon', '{"a" 1}'),
            ('object-missing-comma', '{"a":1 "b":2}'),
            ('object-key-only', '{"a"}'),
            ('object-number-key', '{1:2}'),
            ('object-unquoted-key', '{a:1}'),
            ('object-single-quote-key', "{'a':1}"),
            ('single-quote-string', "'abc'"),
            ('unterminated-string', '"abc'),
            ('trailing-garbage', '{} x'),
            ('two-values', '1 2'),
            ('two-arrays', '[] []'),
            ('trailing-comma-top', '1,'),
            ('line-comment', '// c\n1'),
            ('block-comment', '/* c */ 1'),
            ('stray-colon', ':'),
            ('stray-comma', ','),
            ('bare-word', 'abc'),
            ('upper-true', 'True'),
            ('upper-null', 'NULL'),
            ('partial-true', 'tru'),
            ('partial-false', 'fals'),
            ('partial-null', 'nul'),
            ('true-suffix', 'trueX'),
            ('null-suffix', '[nullx]'),
            ('hex-number', '0x10'),
            ('octal-number', '010'),
            ('leading-zero', '01'),
            ('leading-zero-fraction', '00.5'),
            ('negative-leading-zero', '-01'),
            ('plus-number', '+1'),
            ('minus-only', '-'),
            ('minus-space', '- 1'),
            ('trailing-dot', '1.'),
            ('leading-dot', '.5'),
            ('empty-exponent', '1e'),
            ('empty-exponent-sign', '1e+'),
            ('exponent-dot', '1e1.5'),
            ('double-minus', '--1'),
            ('number-in-array-leading-zero', '[01]'),
            ('underscore-number', '1_000'),
            ('escape-unknown', r'"a\x41"'),
            ('escape-single-quote', r'"\'"'),
            ('escape-at-end', '"abc\\'),
            ('escape-quote-unterminated', r'"abc\"'),
            ('unicode-short', r'"\u12"'),
            ('unicode-non-hex', r'"\u12G4"'),
            ('unicode-upper-u', r'"\U0041"'),
            ('unicode-empty', r'"\u"'),
            ('raw-newline-in-string', '"a\nb"'),
            ('raw-tab-in-string', '"a\tb"'),
            ('raw-cr-in-string', '"a\rb"'),
            ('raw-control-in-string', '"a\x01b"'),
            ('raw-us-in-string', '"a\x1fb"'),
            ('form-feed-space', '\x0c[]'),
            ('vertical-tab-space', '\x0b[]'),
            ('nbsp-space', '\u00a0[]'),
            ('ideographic-space', '\u3000[]'),
            ('nul-after-value', '1\x00'),
            ('nul-before-value', '\x001'),
            ('nul-in-array', '[\x00]')]:
        case('invalid-' + name, text, 'reject')

    # Python reads these; RFC 8259 and tools/json.h do not
    for name, text in [('nan', 'NaN'), ('infinity', 'Infinity'),
                       ('negative-infinity', '-Infinity'),
                       ('nan-in-array', '[NaN]')]:
        case('invalid-' + name, text, 'reject')

    # Unpaired surrogates: Python gives a string with a lone surrogate,
    # tools/json.h rejects them (the result could not be UTF-8)
    for name, text in [
            ('lone-high-surrogate', r'"\ud83d"'),
            ('lone-low-surrogate', r'"\ude00"'),
            ('high-surrogate-then-text', r'"\ud83dx"'),
            ('high-surrogate-then-escape', r'"\ud83d\u0041"'),
            ('high-surrogate-then-high', r'"\ud83d\ud83d"'),
            ('low-then-high-surrogate', r'"\ude00\ud83d"'),
            ('high-surrogate-at-end', r'"\ud83d')]:
        case('invalid-' + name, text, 'reject')

    # A byte order mark: RFC 8259 lets a reader skip it, tools/json.h
    # expects none (Python's json.loads() skips it for bytes)
    case('invalid-bom', b'\xef\xbb\xbf{}', 'reject')
    case('invalid-bom-in-text', b'{"a": \xef\xbb\xbf1}', 'reject')
    case('invalid-utf16-bom', b'\xff\xfe[\x00]\x00', 'reject')
    case('invalid-utf16-be', b'\x00[\x00]', 'reject')

    # Bytes that are not UTF-8 inside a string: tools/json.h copies
    # unescaped bytes as supplied
    case('valid-raw-invalid-utf8', b'"\xff\xfe"',
         '"\\xff\\xfe"')
    case('valid-raw-truncated-utf8', b'"a\xc3"', '"a\\xc3"')
    case('valid-raw-overlong-utf8', b'"\xc0\x80"', '"\\xc0\\x80"')
    case('valid-raw-surrogate-utf8', b'"\xed\xa0\x80"', '"\\xed\\xa0\\x80"')
    case('valid-raw-invalid-utf8-key', b'{"\xff": 1}', '{"\\xff":N1}')


def generate_json():
    define_json_cases()
    out = os.path.join(common.DATA_DIR, 'json', 'cases')
    clean_dir(out)
    seen = set()

    for name, document, expected in sorted(JSON_CASES, key=lambda c: c[0]):
        assert name not in seen, name
        seen.add(name)

        if expected is None:
            expected = python_expectation(document)

        # A name that says valid must be accepted, one that says invalid
        # rejected: catches a case that is in the wrong group.
        assert (expected == 'reject') == name.startswith('invalid-'), name

        write_file(os.path.join(out, name + '.json'), document)
        write_file(os.path.join(out, name + '.expected'), expected + '\n')

    return len(seen)

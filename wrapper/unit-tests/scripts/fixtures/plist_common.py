# Property lists: the tree, its canonical text, and the list of cases.

import plistlib
from fixtures.common import quote_bytes


#
# Property lists
#

# A value is a tuple, the "tree" of a property list:
#
#   ('none',)  ('bool', b)  ('int', text)  ('real', text)  ('date', text)
#   ('data', bytes)  ('str', text)  ('uid', text)
#   ('arr', [tree, ...])  ('dict', [(key, tree), ...])
#
# The .expected files hold its canonical text, which the C++ test builds from
# the parsed value in the same way (see tests/tools/plist.cpp):
#
#   none  T  F  I<text>  R<text>  U<text>  D<text>
#   X"<bytes>"  S"<bytes>"      bytes as in the JSON files
#   [<value>,...]  {<key>:<value>,...}     in file order, repeated keys kept
#
# Integers, reals and dates of XML files are kept as written, those of
# binary files are written in decimal, as the shortest text that reads back
# (reals) and as ISO 8601 (dates).


def NONE():
    return ('none',)


def BOOL(b):
    return ('bool', b)


def INT(n):
    return ('int', str(n))


def REAL(text):
    return ('real', text)


def DATE(text):
    return ('date', text)


def DATA(b):
    return ('data', bytes(b))


def STR(s):
    return ('str', s)


def UIDV(n):
    return ('uid', str(n))


def ARR(items):
    return ('arr', list(items))


def DICT(pairs):
    return ('dict', list(pairs))


def pcanon(tree):
    kind = tree[0]

    if kind == 'none':
        return 'none'

    if kind == 'bool':
        return 'T' if tree[1] else 'F'

    if kind == 'int':
        return 'I' + tree[1]

    if kind == 'real':
        return 'R' + tree[1]

    if kind == 'date':
        return 'D' + tree[1]

    if kind == 'uid':
        return 'U' + tree[1]

    if kind == 'data':
        return 'X' + quote_bytes(tree[1])

    if kind == 'str':
        return 'S' + quote_bytes(tree[1].encode('utf-8'))

    if kind == 'arr':
        return '[' + ','.join(pcanon(t) for t in tree[1]) + ']'

    if kind == 'dict':
        return '{' + ','.join(
            quote_bytes(k.encode('utf-8')) + ':' + pcanon(t)
            for k, t in tree[1]) + '}'

    raise ValueError(kind)


def format_real(x):
    """The shortest text that reads back as x, as the wrapper writes it."""
    if x != x:
        return 'nan'

    if x in (float('inf'), float('-inf')):
        return '-infinity' if x < 0 else '+infinity'

    for precision in range(1, 18):
        text = '%.*g' % (precision, x)

        if float(text) == x:
            break

    return text


def format_date(d):
    return '%04d-%02d-%02dT%02d:%02d:%02dZ' % (
        d.year, d.month, d.day, d.hour, d.minute, d.second)


def from_python(value, xml, sort=False):
    """The tree of a value that plistlib gave or takes."""
    import datetime

    if value is None:
        return NONE()

    if isinstance(value, bool):
        return BOOL(value)

    if isinstance(value, int):
        return INT(value)

    if isinstance(value, float):
        return REAL(repr(value) if xml else format_real(value))

    if isinstance(value, str):
        return STR(value)

    if isinstance(value, (bytes, bytearray)):
        return DATA(value)

    if isinstance(value, datetime.datetime):
        return DATE(format_date(value))

    if isinstance(value, plistlib.UID):
        return UIDV(value.data)

    if isinstance(value, list):
        return ARR(from_python(v, xml, sort) for v in value)

    if isinstance(value, dict):
        items = sorted(value.items()) if sort else value.items()
        return DICT((k, from_python(v, xml, sort)) for k, v in items)

    raise ValueError(repr(value))


def to_python_input(value):
    return value


def normalize(tree):
    """Makes the trees of Python and of the files comparable: numbers by
    value (XML keeps the text, Python the number)."""
    kind = tree[0]

    if kind == 'real':
        return ('real', repr(float(tree[1])))

    if kind == 'int':
        return ('int', str(int(tree[1], 0) if tree[1].lstrip('+-')[:2].lower()
                           == '0x' else int(tree[1])))

    if kind == 'arr':
        return ('arr', [normalize(t) for t in tree[1]])

    if kind == 'dict':
        # Python keeps the last value of a repeated key at the first place.
        merged = {}
        order = []

        for k, t in tree[1]:
            if k not in merged:
                order.append(k)

            merged[k] = normalize(t)

        return ('dict', [(k, merged[k]) for k in order])

    return tree


def check_with_python(name, data, expected, xml):
    """Asserts that plistlib says the same as the expected result."""
    try:
        value = plistlib.loads(data)
    except Exception:
        value = REJECT

    if expected == 'reject':
        assert value is REJECT, '%s: plistlib accepts it' % name
        return

    assert value is not REJECT, '%s: plistlib rejects it' % name
    got = normalize(from_python(value, xml))
    want = normalize(expected)
    assert pcanon(got) == pcanon(want), (
        '%s: plistlib says %s, expected %s' % (name, pcanon(got), pcanon(want)))


REJECT = object()

# (name, file content, expected tree or 'reject', checked against plistlib)
PLIST_CASES = []


def pcase(name, data, expected, check=True, xml=None):
    """check: plistlib must agree; False for results that follow the
    documentation of tools/plist.h and not plistlib (say why in a comment)."""
    if isinstance(data, str):
        data = data.encode('utf-8')

    if xml is None:
        xml = not data.startswith(b'bplist')

    PLIST_CASES.append((name, data, expected, check, xml))


def from_chain(levels, kind, leaf):
    tree = leaf

    for i in range(levels):
        tree = ARR([tree])

    return tree

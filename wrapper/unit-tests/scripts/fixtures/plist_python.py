# Property list cases written by plistlib.

import plistlib
from fixtures.plist_common import ARR, DICT, from_python, INT, pcase, UIDV


# ---- Written by plistlib -------------------------------------------------

def python_values():
    import datetime

    big = 'x' * 65600
    values = [
        ('str-empty', ''),
        ('str-ascii', 'Hello, world'),
        ('str-14', 'a' * 14),
        ('str-15', 'a' * 15),
        ('str-16', 'a' * 16),
        ('str-long', 'abc' * 100),
        ('str-65600', big),
        ('str-bmp', 'é€中文'),
        ('str-emoji', 'a\U0001f600b\U0001f468\u200d\U0001f469'),
        ('str-all-planes', 'a\x7f\x80\u07ff\u0800\ufffd\U00010000'
                           '\U0010ffff'),
        ('str-xml-chars', '<a href="x">&\'</a>'),
        ('str-whitespace', ' \t\n  trailing  '),
        ('str-bmp-long', 'é' * 40),
        ('int-0', 0), ('int-1', 1), ('int-255', 255), ('int-256', 256),
        ('int-65535', 65535), ('int-65536', 65536),
        ('int-uint32-max', 2 ** 32 - 1), ('int-2-32', 2 ** 32),
        ('int-neg-1', -1), ('int-neg-129', -129),
        ('int-neg-2-31', -2 ** 31), ('int-int64-max', 2 ** 63 - 1),
        ('int-int64-min', -2 ** 63), ('int-2-63', 2 ** 63),
        ('int-uint64-max', 2 ** 64 - 1),
        ('real-1-5', 1.5), ('real-0-1', 0.1), ('real-neg', -2.5e-300),
        ('real-1e100', 1e100), ('real-1e8', 100000000.0),
        ('real-denormal', 5e-324), ('real-max', 1.7976931348623157e308),
        ('real-zero', 0.0), ('real-neg-zero', -0.0),
        ('real-third', 1.0 / 3.0), ('real-pi', 3.141592653589793),
        ('bool-true', True), ('bool-false', False),
        ('date-2026', datetime.datetime(2026, 11, 19, 12, 0, 0)),
        ('date-2001', datetime.datetime(2001, 1, 1, 0, 0, 0)),
        ('date-1970', datetime.datetime(1970, 1, 1, 0, 0, 0)),
        ('date-1999', datetime.datetime(1999, 12, 31, 23, 59, 59)),
        ('date-leap', datetime.datetime(2024, 2, 29, 6, 7, 8)),
        ('date-1900', datetime.datetime(1900, 3, 1, 0, 0, 0)),
        ('date-year-1', datetime.datetime(1, 1, 1, 0, 0, 0)),
        ('date-year-9999', datetime.datetime(9999, 12, 31, 23, 59, 59)),
        ('data-empty', b''),
        ('data-bytes', bytes(range(256))),
        ('data-14', b'd' * 14),
        ('data-15', b'd' * 15),
        ('data-65600', b'a' * 65600),
        ('array-empty', []),
        ('array-ints', [1, 2, 3]),
        ('array-14', list(range(14))),
        ('array-15', list(range(15))),
        ('array-16', list(range(16))),
        ('array-300', list(range(300))),
        ('array-mixed', ['a', 1, 2.5, True, b'x', [], {}]),
        ('array-nested', [[[]], [[1], [2, [3]]]]),
        ('array-same-string', ['same string value'] * 50),
        ('dict-empty', {}),
        ('dict-simple', {'a': 1, 'b': 'two', 'c': [3]}),
        ('dict-14', dict(('k%02d' % i, i) for i in range(14))),
        ('dict-15', dict(('k%02d' % i, i) for i in range(15))),
        ('dict-16', dict(('k%02d' % i, i) for i in range(16))),
        ('dict-300', dict(('key%04d' % i, str(i)) for i in range(300))),
        ('dict-unicode-keys', {'é': 1, '中': 2, '': 3, 'a b': 4}),
        ('dict-nested', {'a': {'b': {'c': {'d': []}}}}),
        ('dict-same-value', {'a': 'v' * 40, 'b': 'v' * 40, 'c': 'v' * 40}),
        ('sdk-like', {
            'CanonicalName': 'macosx27.3', 'DisplayName': 'macOS 27.3',
            'Version': '27.3', 'MaximumDeploymentTarget': '27.3.99',
            'SupportedTargets': {'macosx': {
                'Archs': ['arm64', 'x86_64'],
                'MinimumDeploymentTarget': '12.0'}},
            'IsBaseSDK': True, 'DefaultProperties': {'PLATFORM_NAME':
                                                     'macosx'}}),
        ('system-version', {
            'ProductName': 'macOS', 'ProductVersion': '27.3',
            'ProductBuildVersion': 'TEST27A1'}),
    ]

    # Nested containers: 64 are accepted, with a value inside
    deep = 1

    for i in range(64):
        deep = [deep]

    values.append(('depth-array-64', deep))
    deep = 1

    for i in range(64):
        deep = {'a': deep}

    values.append(('depth-dict-64', deep))
    return values


def define_python_cases():
    for name, value in python_values():
        for fmt, prefix, xml in [(plistlib.FMT_XML, 'xml-py-', True),
                                 (plistlib.FMT_BINARY, 'bin-py-', False)]:
            data = plistlib.dumps(value, fmt=fmt)
            tree = from_python(value, xml, sort=True)
            pcase(prefix + name, data, tree, xml=xml)

    # UIDs exist in binary files only
    for n in [0, 5, 255, 256, 65535, 65536, 2 ** 32 - 1, 2 ** 32, 2 ** 40,
              2 ** 63, 2 ** 64 - 1]:
        data = plistlib.dumps(plistlib.UID(n), fmt=plistlib.FMT_BINARY)
        pcase('bin-py-uid-%d' % n, data, UIDV(n), xml=False)

    data = plistlib.dumps({'CF$UID': 1, 'k': [plistlib.UID(1)]},
                          fmt=plistlib.FMT_BINARY)
    pcase('bin-py-uid-in-containers', data,
          DICT([('CF$UID', INT(1)), ('k', ARR([UIDV(1)]))]), xml=False)

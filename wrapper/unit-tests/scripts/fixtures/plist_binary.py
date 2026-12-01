# Binary property list cases made by hand.

import struct
from fixtures.plist_common import (ARR, BOOL, DATA, DATE, DICT, format_date,
                                   format_real, from_chain, INT, NONE, pcase,
                                   REAL, STR)


# ---- Binary property lists made by hand ----------------------------------

def bp_uint(n, size=None):
    """An integer object (marker 0x1n)."""
    if size is None:
        size = 1 if n < 256 else 2 if n < 65536 else 4 if n < 2 ** 32 else 8

    return bytes([0x10 | {1: 0, 2: 1, 4: 2, 8: 3, 16: 4}[size]]) + \
        n.to_bytes(size, 'big')


def bp_count(high, n):
    if n < 15:
        return bytes([high | n])

    return bytes([high | 0xF]) + bp_uint(n)


def bp_ascii(s):
    return bp_count(0x50, len(s)) + s.encode('latin-1')


def bp_utf16(s):
    units = s.encode('utf-16-be')
    return bp_count(0x60, len(units) // 2) + units


def bp_utf16_units(units):
    return bp_count(0x60, len(units)) + b''.join(
        struct.pack('>H', u) for u in units)


def bp_data(b):
    return bp_count(0x40, len(b)) + b


def bp_real(x, size=8):
    if size == 4:
        return b'\x22' + struct.pack('>f', x)

    return b'\x23' + struct.pack('>d', x)


def bp_date(seconds):
    return b'\x33' + struct.pack('>d', seconds)


def bp_array(refs, marker=0xA0):
    return lambda rs: bp_count(marker, len(refs)) + b''.join(
        r.to_bytes(rs, 'big') for r in refs)


def bp_dict(keys, values):
    return lambda rs: bp_count(0xD0, len(keys)) + b''.join(
        r.to_bytes(rs, 'big') for r in list(keys) + list(values))


def assemble(objects, top=0, ref_size=1, offset_size=None,
             header=b'bplist00', num_objects=None, table_offset=None,
             trailer_offset_size=None, trailer_ref_size=None):
    """A binary property list; objects are bytes or functions of the
    reference size. The trailer values can be overridden to make an invalid
    file."""
    body = header
    offsets = []

    for obj in objects:
        offsets.append(len(body))
        body += obj(ref_size) if callable(obj) else obj

    if offset_size is None:
        offset_size = 1

        while max(offsets + [len(body)]) >= 1 << (8 * offset_size):
            offset_size += 1

    table = b''.join(o.to_bytes(offset_size, 'big') for o in offsets)
    position = len(body) if table_offset is None else table_offset
    count = len(objects) if num_objects is None else num_objects
    trailer = b'\0' * 6 + bytes([
        offset_size if trailer_offset_size is None else trailer_offset_size,
        ref_size if trailer_ref_size is None else trailer_ref_size]) + \
        struct.pack('>QQQ', count, top, position)
    return body + table + trailer


def define_binary_cases():
    # Sizes of references and of offsets: 1 to 8 bytes
    for size in range(1, 9):
        pcase('bin-ref-and-offset-size-%d' % size,
              assemble([bp_array([1, 2]), bp_ascii('a'), bp_uint(1)],
                       ref_size=size, offset_size=size),
              ARR([STR('a'), INT(1)]))

    pcase('bin-ref-size-1-offset-size-8',
          assemble([bp_array([1]), bp_ascii('x')], ref_size=1, offset_size=8),
          ARR([STR('x')]))
    pcase('bin-ref-size-8-offset-size-1',
          assemble([bp_array([1]), bp_ascii('x')], ref_size=8, offset_size=1),
          ARR([STR('x')]))

    # Marker 0xC (set) and 0xB (ordered set): arrays in the result, not
    # supported by plistlib.
    for name, marker in [('set', 0xC0), ('ordered-set', 0xB0)]:
        pcase('bin-%s' % name,
              assemble([bp_array([1, 2], marker), bp_uint(1), bp_uint(2)]),
              ARR([INT(1), INT(2)]), check=False)

    # Null is a value that does not exist
    pcase('bin-null', assemble([b'\x00']), NONE())
    pcase('bin-null-in-array', assemble([bp_array([1]), b'\x00']),
          ARR([NONE()]))
    pcase('bin-bool-in-array',
          assemble([bp_array([1, 2]), b'\x09', b'\x08']),
          ARR([BOOL(True), BOOL(False)]))
    # The fill byte is not an object (plistlib reads it as empty data)
    pcase('invalid-bin-fill-byte', assemble([b'\x0f']), 'reject',
          check=False)
    for marker in [0x01, 0x07, 0x0A, 0x0E, 0x70, 0x90, 0xE0, 0xF0]:
        pcase('invalid-bin-unknown-marker-%02x' % marker,
              assemble([bytes([marker])]), 'reject')

    # Integers
    pcase('bin-int-8-byte-negative',
          assemble([b'\x13' + struct.pack('>q', -5)]), INT(-5))
    pcase('bin-int-8-byte-uint64-max-is-signed',
          assemble([b'\x13' + b'\xff' * 8]), INT(-1))
    pcase('bin-int-16-byte-uint64-max',
          assemble([b'\x14' + bytes(8) + b'\xff' * 8]), INT(2 ** 64 - 1))
    pcase('bin-int-16-byte-2-63',
          assemble([b'\x14' + bytes(8) + b'\x80' + bytes(7)]), INT(2 ** 63))
    pcase('bin-int-16-byte-zero',
          assemble([b'\x14' + bytes(16)]), INT(0))
    pcase('bin-int-16-byte-minus-one',
          assemble([b'\x14' + b'\xff' * 16]), INT(-1))
    pcase('bin-int-16-byte-int64-min',
          assemble([b'\x14' + b'\xff' * 8 + b'\x80' + bytes(7)]),
          INT(-2 ** 63))
    # Outside 64 bits: plistlib reads 128 bits, the wrapper does not
    pcase('invalid-bin-int-16-byte-2-64',
          assemble([b'\x14' + bytes(7) + b'\x01' + bytes(8)]), 'reject',
          check=False)
    pcase('invalid-bin-int-16-byte-high-bit',
          assemble([b'\x14' + b'\x80' + bytes(15)]), 'reject', check=False)
    pcase('invalid-bin-int-16-byte-below-int64-min',
          assemble([b'\x14' + b'\xff' * 8 + b'\x7f' + b'\xff' * 7]),
          'reject', check=False)
    pcase('invalid-bin-int-32-byte', assemble([b'\x15' + bytes(32)]),
          'reject')
    pcase('invalid-bin-int-truncated', assemble([b'\x12\x00\x00']), 'reject',
          check=False)

    # Reals
    pcase('bin-real-4-byte', assemble([bp_real(1.5, 4)]), REAL('1.5'))
    pcase('bin-real-4-byte-0-1', assemble([bp_real(0.1, 4)]),
          REAL(format_real(struct.unpack('>f', struct.pack('>f', 0.1))[0])))
    pcase('bin-real-8-byte', assemble([bp_real(-0.001)]), REAL('-0.001'))
    pcase('bin-real-infinity', assemble([bp_real(float('inf'))]),
          REAL('+infinity'), check=False)
    pcase('bin-real-negative-infinity', assemble([bp_real(float('-inf'))]),
          REAL('-infinity'), check=False)
    pcase('bin-real-nan', assemble([bp_real(float('nan'))]), REAL('nan'),
          check=False)
    pcase('invalid-bin-real-1-byte', assemble([b'\x20\x00']), 'reject')
    pcase('invalid-bin-real-2-byte', assemble([b'\x21\x00\x00']), 'reject',
          check=False)
    pcase('invalid-bin-real-16-byte', assemble([b'\x24' + bytes(16)]),
          'reject', check=False)
    pcase('invalid-bin-real-truncated', assemble([b'\x23\x00\x00']), 'reject',
          check=False)

    # Dates: seconds since 2001-01-01 00:00:00 UTC
    import datetime
    base = datetime.datetime(2001, 1, 1)

    def date_case(name, seconds):
        when = base + datetime.timedelta(seconds=seconds)
        pcase('bin-date-' + name, assemble([bp_date(seconds)]),
              DATE(format_date(when)))

    date_case('epoch', 0.0)
    date_case('fraction-dropped', 86400.9)
    date_case('negative-fraction', -0.5)
    date_case('before-1970', -1e9)
    date_case('leap-day', 24 * 365.25 * 86400 / 2 + 59 * 86400)
    date_case('year-9999',
              (datetime.datetime(9999, 12, 31, 23, 59, 59) - base)
              .total_seconds())
    date_case('year-1', (datetime.datetime(1, 1, 1) - base).total_seconds())
    # Years the wrapper cannot write; plistlib has no such dates either
    pcase('invalid-bin-date-year-10000', assemble([bp_date(252455616000.0)]),
          'reject', check=False)
    pcase('invalid-bin-date-huge', assemble([bp_date(1e300)]), 'reject',
          check=False)
    pcase('invalid-bin-date-nan', assemble([bp_date(float('nan'))]),
          'reject', check=False)
    pcase('invalid-bin-date-infinity', assemble([bp_date(float('inf'))]),
          'reject', check=False)
    pcase('invalid-bin-date-4-byte', assemble([b'\x32\x00\x00\x00\x00']),
          'reject')

    # Strings
    pcase('bin-ascii-nul', assemble([bp_ascii('a\x00b')]), STR('a\x00b'))
    pcase('bin-ascii-empty', assemble([bp_ascii('')]), STR(''))
    pcase('bin-ascii-127', assemble([bp_ascii('\x7f' * 20)]), STR('\x7f' * 20))
    pcase('bin-utf16-empty', assemble([bp_utf16('')]), STR(''))
    pcase('bin-utf16-bmp', assemble([bp_utf16('é€')]),
          STR('é€'))
    pcase('bin-utf16-surrogate-pair',
          assemble([bp_utf16('\U0001f600\U0010ffff\U00010000')]),
          STR('\U0001f600\U0010ffff\U00010000'))
    pcase('bin-utf16-bom-is-a-character',
          assemble([bp_utf16('\ufeffa')]), STR('\ufeffa'))
    pcase('bin-utf16-nul', assemble([bp_utf16('a\x00')]), STR('a\x00'))
    pcase('bin-utf16-long',
          assemble([bp_utf16('中' * 20)]), STR('中' * 20))
    pcase('bin-utf16-just-below-surrogates',
          assemble([bp_utf16_units([0xD7FF, 0xE000])]),
          STR('퟿'))
    pcase('invalid-bin-utf16-lone-high',
          assemble([bp_utf16_units([0xD83D])]), 'reject')
    pcase('invalid-bin-utf16-lone-low',
          assemble([bp_utf16_units([0xDE00])]), 'reject')
    pcase('invalid-bin-utf16-high-then-ascii',
          assemble([bp_utf16_units([0xD83D, 0x0041])]), 'reject')
    pcase('invalid-bin-utf16-high-then-high',
          assemble([bp_utf16_units([0xD83D, 0xD83D])]), 'reject')
    pcase('invalid-bin-utf16-low-then-high',
          assemble([bp_utf16_units([0xDE00, 0xD83D])]), 'reject')
    pcase('invalid-bin-ascii-high-byte', assemble([b'\x51\xe9']), 'reject')
    pcase('invalid-bin-ascii-utf8-bytes',
          assemble([b'\x52\xc3\xa9']), 'reject')
    pcase('invalid-bin-string-too-short', assemble([b'\x5a' + b'abc']),
          'reject')
    pcase('invalid-bin-utf16-too-short', assemble([b'\x64\x00a']), 'reject')
    pcase('invalid-bin-data-too-short', assemble([b'\x4a' + b'abc']),
          'reject')

    # Data
    pcase('bin-data-nul', assemble([bp_data(b'\x00\x01\x00')]),
          DATA(b'\x00\x01\x00'))

    # Containers
    pcase('bin-dict-last-key-wins',
          assemble([bp_dict([1, 1], [2, 3]), bp_ascii('k'), bp_uint(1),
                    bp_uint(2)]),
          DICT([('k', INT(1)), ('k', INT(2))]))
    pcase('bin-dict-order-kept',
          assemble([bp_dict([1, 2, 3], [4, 4, 4]), bp_ascii('z'),
                    bp_ascii('a'), bp_ascii('m'), bp_uint(0)]),
          DICT([('z', INT(0)), ('a', INT(0)), ('m', INT(0))]))
    pcase('bin-shared-object-is-copied',
          assemble([bp_array([1, 1, 1]), bp_ascii('shared')]),
          ARR([STR('shared')] * 3))
    pcase('bin-shared-container',
          assemble([bp_array([1, 1]), bp_array([2]), bp_uint(7)]),
          ARR([ARR([INT(7)]), ARR([INT(7)])]))
    # Keys must be strings (plistlib builds a dictionary with number keys)
    pcase('invalid-bin-dict-int-key',
          assemble([bp_dict([1], [2]), bp_uint(5), bp_uint(6)]), 'reject',
          check=False)
    pcase('invalid-bin-dict-array-key',
          assemble([bp_dict([1], [2]), bp_array([]), bp_uint(6)]), 'reject',
          check=False)
    pcase('invalid-bin-array-ref-out-of-range',
          assemble([bp_array([5])]), 'reject')
    pcase('invalid-bin-dict-ref-out-of-range',
          assemble([bp_dict([1], [9]), bp_ascii('k')]), 'reject')
    pcase('invalid-bin-array-refs-beyond-table',
          assemble([b'\xa5\x00']), 'reject', check=False)
    pcase('invalid-bin-dict-refs-beyond-table',
          assemble([b'\xd3\x00\x00']), 'reject', check=False)

    # Cycles: the depth limit ends them
    pcase('invalid-bin-cycle-array', assemble([bp_array([0])]), 'reject',
          check=False)
    pcase('invalid-bin-cycle-two-arrays',
          assemble([bp_array([1]), bp_array([0])]), 'reject', check=False)
    pcase('invalid-bin-cycle-dict',
          assemble([bp_dict([1], [0]), bp_ascii('k')]), 'reject',
          check=False)
    pcase('invalid-bin-array-contains-itself-twice',
          assemble([bp_array([0, 0])]), 'reject', check=False)

    # Depth: 64 nested containers and a value inside are accepted
    def chain(levels, marker='arr'):
        objects = []

        for i in range(levels):
            if marker == 'arr':
                objects.append(bp_array([i + 1]))
            else:
                objects.append(bp_dict([levels + 1], [i + 1]))

        return objects

    pcase('bin-depth-array-64',
          assemble(chain(64) + [bp_uint(1)], ref_size=2),
          from_chain(64, 'arr', INT(1)), check=False)
    pcase('invalid-bin-depth-array-65',
          assemble(chain(65) + [bp_uint(1)], ref_size=2), 'reject',
          check=False)
    pcase('invalid-bin-depth-array-200',
          assemble(chain(200) + [bp_uint(1)], ref_size=2), 'reject',
          check=False)
    pcase('bin-depth-empty-array-64',
          assemble(chain(63) + [bp_array([])], ref_size=2),
          from_chain(63, 'arr', ARR([])), check=False)
    pcase('invalid-bin-depth-empty-array-65',
          assemble(chain(64) + [bp_array([])], ref_size=2), 'reject',
          check=False)

    # Sizes and counts that do not fit
    huge = [
        ('array-count-2-48', b'\xaf' + bp_uint(2 ** 48, 8)),
        ('array-count-2-63', b'\xaf' + bp_uint(2 ** 63, 8)),
        ('array-count-uint64-max', b'\xaf\x13' + b'\xff' * 8),
        ('dict-count-2-48', b'\xdf' + bp_uint(2 ** 48, 8)),
        ('dict-count-2-63', b'\xdf' + bp_uint(2 ** 63, 8)),
        ('dict-count-2-62', b'\xdf' + bp_uint(2 ** 62, 8)),
        ('set-count-2-48', b'\xcf' + bp_uint(2 ** 48, 8)),
        ('data-count-2-48', b'\x4f' + bp_uint(2 ** 48, 8)),
        ('data-count-uint64-max', b'\x4f\x13' + b'\xff' * 8),
        ('string-count-2-48', b'\x5f' + bp_uint(2 ** 48, 8)),
        ('utf16-count-2-48', b'\x6f' + bp_uint(2 ** 48, 8)),
        ('utf16-count-2-63', b'\x6f' + bp_uint(2 ** 63, 8)),
        ('array-count-not-an-int', b'\xaf\x51a'),
        ('array-count-int-truncated', b'\xaf\x13\x00\x00'),
        ('array-count-int-16-byte', b'\xaf\x14' + bytes(16)),
    ]

    for name, obj in huge:
        pcase('invalid-bin-' + name, assemble([obj]), 'reject', check=False)

    # Many references to one large string: the tree would be far larger than
    # the file (20000 * 64 KiB = 1.3 GB); the reader stops at a budget
    pcase('invalid-bin-expansion-array-of-big-string',
          assemble([bp_array([1] * 20000), bp_ascii('s' * 65536)]),
          'reject', check=False)
    pcase('invalid-bin-expansion-array-of-big-data',
          assemble([bp_array([1] * 20000), bp_data(b'd' * 65536)]),
          'reject', check=False)
    pcase('invalid-bin-expansion-array-of-big-utf16',
          assemble([bp_array([1] * 20000), bp_utf16('中' * 10000)]),
          'reject', check=False)
    # A billion laughs: each level has 10 references to the next
    levels = 9
    laugh = [bp_array([i + 1] * 10) for i in range(levels)] + [bp_ascii('x')]
    pcase('invalid-bin-expansion-billion-laughs', assemble(laugh), 'reject',
          check=False)
    # The same structure, small enough to be accepted
    small = [bp_array([i + 1] * 3) for i in range(4)] + [bp_ascii('x')]
    tree = STR('x')

    for i in range(4):
        tree = ARR([tree] * 3)

    pcase('bin-expansion-small', assemble(small), tree)
    pcase('bin-expansion-refs-to-medium-string',
          assemble([bp_array([1] * 100), bp_ascii('m' * 1000)]),
          ARR([STR('m' * 1000)] * 100))
    # A dictionary needs the memory of its keys, too
    pcase('invalid-bin-expansion-dict-keys',
          assemble([bp_dict([1] * 10000, [2] * 10000), bp_ascii('k' * 20000),
                    bp_uint(1)], ref_size=2),
          'reject', check=False)

    # Header and trailer
    base = assemble([bp_ascii('ok')])
    pcase('bin-trailer-unused-bytes-ignored',
          base[:-32] + b'\x01\x02\x03\x04\x05\x06' + base[-26:], STR('ok'),
          check=False)
    for version in ['15', '16', '17', '99', '0\x00']:
        pcase('invalid-bin-header-bplist%s' % version.replace('\x00', 'nul'),
              b'bplist' + version.encode('latin-1') + base[8:], 'reject',
              check=False)

    pcase('invalid-bin-header-only', b'bplist00', 'reject')
    pcase('invalid-bin-header-short', b'bplist0', 'reject')
    pcase('invalid-bin-header-and-trailer-only',
          b'bplist00' + bytes(32), 'reject', check=False)
    pcase('invalid-bin-too-short-for-trailer', base[:30], 'reject')
    pcase('invalid-bin-truncated-trailer', base[:-1], 'reject', check=False)
    pcase('invalid-bin-truncated-in-half', base[:len(base) // 2], 'reject')
    pcase('invalid-bin-lowercase-header', b'BPLIST00' + base[8:], 'reject',
          check=False)
    pcase('invalid-bin-offset-size-0',
          assemble([bp_ascii('ok')], trailer_offset_size=0), 'reject',
          check=False)
    pcase('invalid-bin-offset-size-9',
          assemble([bp_ascii('ok')], trailer_offset_size=9), 'reject',
          check=False)
    pcase('invalid-bin-ref-size-0',
          assemble([bp_ascii('ok')], trailer_ref_size=0), 'reject',
          check=False)
    pcase('invalid-bin-ref-size-9',
          assemble([bp_ascii('ok')], trailer_ref_size=9), 'reject',
          check=False)
    pcase('invalid-bin-no-objects',
          assemble([bp_ascii('ok')], num_objects=0), 'reject', check=False)
    pcase('invalid-bin-top-object-out-of-range',
          assemble([bp_ascii('ok')], top=1), 'reject', check=False)
    pcase('invalid-bin-top-object-huge',
          assemble([bp_ascii('ok')], top=2 ** 63), 'reject', check=False)
    pcase('invalid-bin-too-many-objects',
          assemble([bp_ascii('ok')], num_objects=2), 'reject', check=False)
    pcase('invalid-bin-huge-object-count',
          assemble([bp_ascii('ok')], num_objects=2 ** 62), 'reject',
          check=False)
    pcase('invalid-bin-object-count-overflow',
          assemble([bp_ascii('ok')], num_objects=2 ** 64 - 1), 'reject',
          check=False)
    pcase('invalid-bin-table-offset-in-header',
          assemble([bp_ascii('ok')], table_offset=4), 'reject', check=False)
    pcase('invalid-bin-table-offset-past-trailer',
          assemble([bp_ascii('ok')], table_offset=1000), 'reject',
          check=False)
    pcase('invalid-bin-table-offset-huge',
          assemble([bp_ascii('ok')], table_offset=2 ** 64 - 1), 'reject',
          check=False)
    pcase('invalid-bin-table-offset-inside-object',
          assemble([bp_ascii('ok')], table_offset=10), 'reject',
          check=False)

    # An offset that does not point into the objects
    good = assemble([bp_ascii('ok')])
    table = len(good) - 32 - 1

    for name, value in [('into-header', 3), ('past-objects', 200),
                        ('at-table', table)]:
        bad = bytearray(good)
        bad[table] = value
        pcase('invalid-bin-object-offset-' + name, bytes(bad), 'reject',
              check=False)

    # The top object is not the first one
    pcase('bin-top-object-is-not-first',
          assemble([bp_ascii('a'), bp_ascii('b')], top=1), STR('b'))
    # Objects that nothing refers to are ignored
    pcase('bin-unreferenced-object',
          assemble([bp_ascii('a'), b'\xff'], top=0), STR('a'), check=False)
    # Trailing bytes after the trailer: the trailer is the last 32 bytes, so
    # the extra bytes are read as a trailer and the file is invalid
    pcase('invalid-bin-bytes-after-trailer', base + b'\x00', 'reject',
          check=False)

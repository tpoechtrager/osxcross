# Writes the property list cases and checks them against plistlib.

import os
from fixtures import common
from fixtures.common import clean_dir, write_file
from fixtures.plist_common import check_with_python, pcanon, PLIST_CASES
from fixtures.plist_python import define_python_cases
from fixtures.plist_binary import define_binary_cases
from fixtures.plist_xml import define_xml_cases


# Cases where the reader follows tools/plist.h and plistlib is more lenient:
# plistlib ignores what it does not know, has no depth limit and does not
# check the sizes in binary files. The reader is strict on purpose.
PLISTLIB_IS_LENIENT = {
    'attributes of a value element': [
        'invalid-xml-array-attribute', 'invalid-xml-dict-attribute',
        'invalid-xml-dict-key-attribute', 'invalid-xml-integer-attribute',
        'invalid-xml-string-attribute', 'invalid-xml-true-attribute'],
    'content that is not part of the format': [
        'invalid-xml-array-text', 'invalid-xml-dict-text',
        'invalid-xml-dict-key-nested', 'invalid-xml-integer-nested-element',
        'invalid-xml-string-nested-element', 'invalid-xml-unknown-element',
        'invalid-xml-unknown-element-with-text',
        'invalid-xml-upper-case-element', 'invalid-xml-cdata-outside-string',
        'invalid-xml-true-text', 'invalid-xml-text-after-value',
        'invalid-xml-text-before-value', 'invalid-xml-plist-with-text',
        'invalid-xml-two-roots', 'invalid-xml-plist-two-values',
        'invalid-xml-nested-plist', 'invalid-xml-plist-empty',
        'invalid-xml-plist-self-closing', 'invalid-xml-empty-plist-body',
        'invalid-xml-bom-in-the-middle'],
    'entities that are not defined': [
        'invalid-xml-entity-unknown', 'invalid-xml-entity-unknown-name',
        'invalid-xml-entity-upper-case-entity'],
    'no depth limit': [
        'invalid-xml-depth-array-1000', 'invalid-xml-depth-array-65',
        'invalid-xml-depth-array-empty-65', 'invalid-xml-depth-dict-65'],
    'XML in UTF-16': ['invalid-xml-utf16-be', 'invalid-xml-utf16-le'],
    'sizes in binary files': [
        'invalid-bin-data-too-short', 'invalid-bin-int-32-byte',
        'invalid-bin-string-too-short', 'invalid-bin-utf16-too-short'],
}

LENIENT_NAMES = set(n for names in PLISTLIB_IS_LENIENT.values()
                    for n in names)


def generate_plist():
    define_python_cases()
    define_binary_cases()
    define_xml_cases()
    out = os.path.join(common.DATA_DIR, 'plist', 'cases')
    clean_dir(out)
    seen = set()
    problems = []

    for name, data, expected, check, xml in sorted(
            PLIST_CASES, key=lambda c: c[0]):
        assert name not in seen, name
        seen.add(name)
        text = 'reject' if expected == 'reject' else pcanon(expected)

        # A name that says invalid must be rejected, and no other
        assert (expected == 'reject') == ('invalid-' in name), name

        if check and name not in LENIENT_NAMES:
            try:
                check_with_python(name, data, expected, xml)
            except AssertionError as e:
                problems.append(str(e))

        write_file(os.path.join(out, name + '.plist'), data)
        write_file(os.path.join(out, name + '.expected'), text + '\n')

    if problems:
        raise SystemExit('plistlib disagrees with the expected results:\n  '
                         + '\n  '.join(problems))

    return len(seen)

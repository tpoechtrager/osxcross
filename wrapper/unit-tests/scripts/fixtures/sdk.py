# Small SDK directories.

import json
import os
import plistlib
from fixtures import common
from fixtures.common import clean_dir, write_file


#
# Small SDKs and fake compilers for the driver tests
#

# Only what the wrapper reads, with invented values: the names, versions and
# build numbers are not those of Apple's SDKs.

def write_sdk_plist(path, value, binary):
    fmt = plistlib.FMT_BINARY if binary else plistlib.FMT_XML
    write_file(path, plistlib.dumps(value, fmt=fmt))


def write_system_version(sdk, name, version, build):
    write_file(os.path.join(sdk, 'System', 'Library', 'CoreServices',
                            'SystemVersion.plist'),
               plistlib.dumps({'ProductName': name, 'ProductVersion': version,
                               'ProductBuildVersion': build},
                              fmt=plistlib.FMT_XML))


def write_keep(path):
    write_file(os.path.join(path, '.keep'), b'')


def make_sdk(root, name, version, system_name, plist=None, json_file=False,
             minimum=None, maximum=None, cxx_old=None, libcxx=True,
             plist_display=None):
    """plist: None, 'xml' or 'binary'. json_file: write SDKSettings.json.
    cxx_old: the version of the old libstdc++ headers and the triples of
    the directories in them."""
    sdk = os.path.join(root, name)
    short = version if version.count('.') else version + '.0'
    canonical = 'macosx' + short
    build = 'TEST' + short.replace('.', '') + 'A1'

    if plist:
        # This DisplayName differs from the name that the wrapper uses: the
        # wrapper ignores it for SDKs without a JSON file.
        write_sdk_plist(os.path.join(sdk, 'SDKSettings.plist'), {
            'CanonicalName': canonical,
            'DisplayName': plist_display or '%s %s' % (system_name, short),
            'Version': version,
            'MaximumDeploymentTarget': maximum or version,
            'IsBaseSDK': True,
            'DefaultProperties': {'PLATFORM_NAME': 'macosx'},
        }, plist == 'binary')

    if json_file:
        settings = {
            'CanonicalName': canonical,
            'DisplayName': 'macOS ' + short,
            'Version': version,
            'MaximumDeploymentTarget': maximum or (short + '.99'),
            'IsBaseSDK': True,
            # Clang reads the triple of the target from here; it ignores
            # an SDKSettings.json that has no such keys.
            'SupportedTargets': {'macosx': {
                'Archs': ['arm64', 'x86_64'],
                'DeploymentTargetSettingName': 'MACOSX_DEPLOYMENT_TARGET',
                'LLVMTargetTripleEnvironment': '',
                'LLVMTargetTripleSys': 'macos',
                'LLVMTargetTripleVendor': 'apple',
                'MinimumDeploymentTarget': minimum or '10.9',
                'PlatformFamilyName': 'macOS',
            }},
        }
        write_file(os.path.join(sdk, 'SDKSettings.json'),
                   json.dumps(settings, indent=2, sort_keys=True) + '\n')

    write_system_version(sdk, system_name, short, build)
    write_keep(os.path.join(sdk, 'usr', 'include'))

    if libcxx:
        write_keep(os.path.join(sdk, 'usr', 'include', 'c++', 'v1'))

    if cxx_old:
        base = os.path.join(sdk, 'usr', 'include', 'c++', cxx_old[0])

        for triple in cxx_old[1:]:
            write_keep(os.path.join(base, triple))

        write_keep(os.path.join(base, 'backward'))


# The value of an entry of BROKEN_SDKS that is a directory, not a file.
DIRECTORY = None

BROKEN_SDKS = [
    # name, files
    ('json-invalid/MacOSX12.1.sdk',
     {'SDKSettings.json': b'{ "Version": "12.1", '}),
    ('json-empty/MacOSX12.2.sdk', {'SDKSettings.json': b''}),
    ('json-bad-version/MacOSX12.3.sdk',
     {'SDKSettings.json': b'{"Version": "12.3beta"}'}),
    ('json-no-version/MacOSX12.4.sdk',
     {'SDKSettings.json': b'{"DisplayName": "macOS 99"}'}),
    ('json-number-version/MacOSX12.5.sdk',
     {'SDKSettings.json': b'{"Version": 99.5}'}),
    ('json-is-a-directory/MacOSX12.6.sdk', {'SDKSettings.json': DIRECTORY}),
    ('json-not-an-object/MacOSX12.7.sdk', {'SDKSettings.json': b'[1, 2]'}),
    ('json-bad-targets/MacOSX12.8.sdk', {
        'usr/include/c++/v1/.keep': b'',
        'SDKSettings.json': json.dumps({
            'Version': '12.8', 'MaximumDeploymentTarget': 12.8,
            'DisplayName': ['x'], 'CanonicalName': 7,
            'SupportedTargets': {'macosx': {
                'MinimumDeploymentTarget': 10}}}).encode()}),
    ('json-and-plist-invalid/MacOSX12.9.sdk', {
        'SDKSettings.json': b'nope', 'SDKSettings.plist': b'nope'}),
    ('plist-invalid/MacOSX10.7.sdk', {'SDKSettings.plist': b'<plist><dict>'}),
    ('plist-empty/MacOSX10.8.sdk', {'SDKSettings.plist': b''}),
    ('plist-truncated-binary/MacOSX10.9.sdk',
     {'SDKSettings.plist': b'bplist00\xd1\x01\x02'}),
    ('plist-no-version/MacOSX10.10.sdk', {
        'SDKSettings.plist': plistlib.dumps({'DisplayName': 'x'})}),
    ('plist-number-version/MacOSX10.11.sdk', {
        'SDKSettings.plist': plistlib.dumps({'Version': 99})}),
    ('no-settings/MacOSX13.1.sdk', {'usr/include/.keep': b''}),
    ('no-version-anywhere/Something.sdk', {'usr/include/.keep': b''}),
    ('no-version-in-name/MacOSX.sdk', {'usr/include/.keep': b''}),
    ('long-version/MacOSX10.4u.sdk', {'usr/include/.keep': b''}),
    ('dir-name-without-minor/MacOSX15.sdk', {'usr/include/.keep': b''}),
    ('json-exact-version/MacOSX15.sdk', {
        'SDKSettings.json': b'{"Version": "15.5"}'}),
    ('json-wins-over-plist/MacOSX11.9.sdk', {
        'SDKSettings.json': b'{"Version": "11.5"}',
        'SDKSettings.plist': plistlib.dumps({'Version': '11.2'})}),
    ('plist-wins-over-dir-name/MacOSX10.1.sdk', {
        'SDKSettings.plist': plistlib.dumps({'Version': '10.12'})}),
]


def generate_sdk():
    root = os.path.join(common.DATA_DIR, 'sdk')
    clean_dir(root)

    make_sdk(root, 'MacOSX10.6.sdk', '10.6', 'Mac OS X', plist='xml',
             libcxx=False,
             cxx_old=('4.2.1', 'x86_64-apple-darwin10', 'i686-apple-darwin10'))
    make_sdk(root, 'MacOSX10.13.sdk', '10.13', 'macOS', plist='xml',
             maximum='10.13.99', plist_display='OS X 10.13',
             cxx_old=('4.2.1', 'x86_64-apple-darwin10', 'i686-apple-darwin10'))
    make_sdk(root, 'MacOSX10.14.sdk', '10.14', 'macOS', plist='binary',
             plist_display='Mac OS X 10.14')
    make_sdk(root, 'MacOSX11.0.sdk', '11.0', 'macOS', plist='binary',
             plist_display='OS X 11.0', json_file=True, minimum='10.9')
    make_sdk(root, 'MacOSX14.5.sdk', '14.5', 'macOS', plist='binary',
             plist_display='OS X 14.5', json_file=True, minimum='10.13')
    make_sdk(root, 'MacOSX27.3.sdk', '27.3', 'macOS', plist='binary',
             plist_display='OS X 27.3', json_file=True, minimum='12.0')

    for name, files in BROKEN_SDKS:
        path = os.path.join(root, 'broken', name)

        for rel, data in sorted(files.items()):
            if data is DIRECTORY:
                os.makedirs(os.path.join(path, rel))
            else:
                write_file(os.path.join(path, rel), data)

    count = 0

    for _, _, names in os.walk(root):
        count += len(names)

    return count

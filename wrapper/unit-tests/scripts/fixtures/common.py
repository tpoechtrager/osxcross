# Shared by the fixture generators: where the data goes and how it is written.

import os
import shutil

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# Where the data goes (--out)
DATA_DIR = os.path.join(os.path.dirname(HERE), 'obj', 'data')


def write_file(path, data):
    """Writes bytes (or str as UTF-8), creating the directory."""
    if isinstance(data, str):
        data = data.encode('utf-8')

    directory = os.path.dirname(path)

    if not os.path.isdir(directory):
        os.makedirs(directory)

    with open(path, 'wb') as f:
        f.write(data)


def clean_dir(path):
    """Empties a generated directory so that removed cases disappear."""
    if os.path.isdir(path):
        shutil.rmtree(path)

    os.makedirs(path)


def quote_bytes(data):
    out = ['"']

    for b in bytearray(data):
        if b in (0x22, 0x5c) or b < 0x20 or b >= 0x7f:
            out.append('\\x%02x' % b)
        else:
            out.append(chr(b))

    out.append('"')
    return ''.join(out)

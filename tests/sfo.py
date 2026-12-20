"""Verify the SFO actually shipped in the VPK."""
import struct
import sys
import zipfile

with zipfile.ZipFile(sys.argv[1]) as pkg:
    sfo = pkg.read('sce_sys/param.sfo')
magic, version, keys, data, count = struct.unpack_from('<4s4I', sfo)
if magic != b'\0PSF' or count > 256:
    raise ValueError('Invalid SFO')
for i in range(count):
    key, fmt, length, capacity, offset = struct.unpack_from('<HHIII', sfo, 20 + i * 16)
    if sfo[keys+key:].split(b'\0', 1)[0] == b'ATTRIBUTE2':
        value, = struct.unpack_from('<I', sfo, data+offset)
        if fmt != 0x404 or length != 4 or value != 12:
            raise ValueError('Bad ATTRIBUTE2')
        print('VPK ATTRIBUTE2=12')
        break
else:
    raise ValueError('Missing ATTRIBUTE2')

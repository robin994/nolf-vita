"""Regression cases for DAT MoveToFloor against converted collision data."""
from pathlib import Path
from tempfile import TemporaryDirectory
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'port'))
from placement import Floor, user_dims

with TemporaryDirectory() as directory:
    path = Path(directory) / 'scene.col'
    with path.open('wb') as f:
        f.write(struct.pack('<I9f', 1, 0,0,0, 10,10,0, 0,0,10))
        f.write(struct.pack('<4sIII', b'DYN2', 2, 0, 0))
        for top, solid in [(8, 1), (12, 0)]:
            door = bytearray(172)
            struct.pack_into('<6f', door, 96, 3,0,0, 5,top,5)
            struct.pack_into('<I', door, 160, solid)
            f.write(door)
    floor = Floor({'model': None}, path)
    abc = struct.pack('<H9sII3fH5s', 9, b'Animation', 38, 1, 1,2,1, 5, b'World')
    floor.cache['model'] = user_dims(abc)

    def place(x, y, enabled=True):
        obj = dict(Pos=(x,y,1), Scale=(1,2,1), MoveToFloor=enabled)
        return floor.position(obj, 'model')[1]

    assert place(2, 20) == 6.1
    assert place(4, 20) == 12.1
    assert place(4, 8) == 8
    assert place(2, 6) == 6
    assert place(2, 20, False) == 20
    assert place(20, 20) == 20
    assert place(2, 10003) == 10003
print('MoveToFloor placement verified')

"""Export the AI volumes independently of the visible world BSP."""
import contextlib
import io
import struct
import sys
from pathlib import Path
from dynamics import bounds
from objects import objects
from rez import assets, read
from world import bsp


def convert(data, output):
    boxes = []
    for obj in objects(data):
        if obj['class'] != 'AIVolume':
            continue
        if obj.get('Vertical'):
            raise ValueError('Vertical volumes require a new NAV revision')
        with contextlib.redirect_stdout(io.StringIO()):
            try:
                _, vertices = bsp(data, obj['Name'].encode('latin1'))
            except KeyError:
                continue
        boxes.append(bounds(vertices))
    if not boxes:
        output.unlink(missing_ok=True)
        return
    if len(boxes)>=1024:
        raise ValueError(output)
    with output.open('wb') as f:
        f.write(struct.pack('<4sI', b'NAV1', len(boxes)))
        for b in boxes:
            f.write(struct.pack('<6f', *b))
    print(output.name, len(boxes), 'AI volumes')


if __name__ == '__main__':
    index = assets(Path(sys.argv[1]))
    from campaign import chapters
    for _,level,_,_ in chapters(index):
        convert(read(index['WORLDS/'+level+'.DAT']), Path(sys.argv[2])/(level+'.nav'))

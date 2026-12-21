"""Build the single-player order from the local European GOTY archives."""
import re
import struct
import sys
from pathlib import Path
import rez

def chapters(index):
    text=rez.read(index['ATTRIBUTES/MISSIONS.TXT']).decode('latin1')
    levels=re.findall(r'"([MT]\d\dS\d\d)"',Path(__file__).with_name('levels.inc').read_text())
    seen=set()
    for block in re.split(r'(?im)^\[Mission\d+\]',text)[1:]:
        block=block.split('[')[0]
        title=block.strip().splitlines()[0].lstrip('/ \t').split(' - Mission')[0]
        scenes=re.findall(r'(?im)^Level\d+\s*=\s*"Worlds[\\/]([MT]\d\dS\d\d)"',block)
        objectives=re.search(r'(?im)^ObjectiveIds\s*=\s*"([^"]*)"',block)
        goals=[int(n) for n in re.findall(r'\d+',objectives[1])] if objectives else []
        for scene in scenes:
            scene=scene.upper()
            if scene in seen:raise ValueError(scene)
            seen.add(scene)
            yield levels.index(scene),scene,title,goals
    if seen!=set(levels):raise ValueError(set(levels)-seen)

def write(index,out):
    scenes=list(chapters(index))
    with (out/'campaign.bin').open('wb') as f:
        f.write(struct.pack('<4sI',b'CMP1',len(scenes)))
        for i,name,title,goals in scenes:
            if len(title)>63 or len(goals)>10:raise ValueError(name)
            f.write(struct.pack('<I64s10I',i,title.encode('ascii'),*(goals+[0]*(10-len(goals)))))
    print(len(scenes),'campaign scenes')

if __name__=='__main__':
    write(rez.assets(Path(sys.argv[1])),Path(sys.argv[2]))

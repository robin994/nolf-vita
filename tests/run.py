from pathlib import Path
import struct
import subprocess as sp
out=Path('build/tests')
out.mkdir(exist_ok=True,parents=True)
assets=Path('upstream/nolf/assets/modern/rez')
raw=(assets/'MENU/SPRTEX/MAINMENU1B.dtx').read_bytes()
data=bytearray(168)+raw
data[0]=13
data[63]=10
data[126]=26
entry=struct.pack('<7I',0,168,len(raw),0,1,0x445458,2)+b'MAINMENU1\0test\0'+bytes(8)
for name in (b'SPRTEX',b'MENU'):
    pos=len(data)
    data+=entry
    entry=struct.pack('<4I',1,pos,len(entry),0)+name+b'\0'
struct.pack_into('<III',data,127,1,len(data),len(entry))
data+=entry
(out/'sample.REZ').write_bytes(data)
(out/'bad-truncated.REZ').write_bytes(data[:-1])
struct.pack_into('<I',data,131,0xfffffffe)
(out/'bad-offset.REZ').write_bytes(data)
sp.run(['c++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
        '-Iport','tests/check.cpp','-o',out/'check'],check=True)
sp.run([out/'check',*assets.rglob('*.dtx'),*out.glob('*.REZ')],check=True)

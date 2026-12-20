"""Read-only GOTY asset index. Keep all extracted data outside git."""
from pathlib import Path
import struct
import sys

def index(path):
    with open(path,'rb') as f:
        length=path.stat().st_size
        def walk(pos,size,prefix):
            if pos+size>length or prefix.count('/')>32:
                raise ValueError('Bad directory')
            f.seek(pos)
            data=f.read(size)
            i=0
            while i<size:
                tag,at,n,time=struct.unpack_from('<IIII',data,i)
                if at+n>length or tag>1:
                    raise ValueError('Bad entry')
                i+=16
                if not tag:
                    _,ext,keys=struct.unpack_from('<I4sI',data,i)
                    i+=12
                end=data.index(0,i)
                name=prefix+data[i:end].decode('latin1').upper()
                i=end+1
                if tag:
                    yield from walk(at,n,name+'/')
                else:
                    i=data.index(0,i)+1+keys*4
                    if i>size: raise ValueError('Bad keys')
                    yield name+'.'+ext.rstrip(b'\0')[::-1].decode('latin1').upper(),(path,at,n)
        f.seek(127)
        version,root,size=struct.unpack('<III',f.read(12))
        if version!=1: raise ValueError(path)
        yield from walk(root,size,'')

def assets(root):
    result={}
    for name in ['NOLF.REZ','NOLF2.REZ','NOLFGOTY.REZ','nolfu003.rez']:
        result.update(index(root/name))
    return result

def read(entry):
    path,pos,size=entry
    with path.open('rb') as f:
        f.seek(pos)
        return f.read(size)

if __name__=='__main__':
    for name,(path,pos,size) in assets(Path(sys.argv[1])).items():
        print(name,path.name,pos,size)

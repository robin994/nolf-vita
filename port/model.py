"""Pack v12 ABC bind geometry for a single indexed draw per detail level."""
from pathlib import Path
import math
import struct
import io


def convert(data,skin_weights=None,selected=0):
    src = io.BytesIO(data)

    def read(fmt):
        fmt = '<'+fmt
        return struct.unpack(fmt,src.read(struct.calcsize(fmt)))

    def string():
        return read(str(read('H')[0])+'s')[0]

    if string()!=b'Header':
        raise ValueError('Missing ABC header')
    pieces,version=read('II')
    if version!=12 or pieces>=len(data):
        raise ValueError('Expected ABC v12')
    src.seek(68)
    string()
    radius,extra=read('fI')
    if extra>8 or not 0<radius<10000:
        raise ValueError('Bad ABC bounds')
    src.seek(pieces)
    if string()!=b'Pieces':
        raise ValueError('Missing Pieces')
    end,total_weights,count=read('III')
    if not 0<count<=256:
        raise ValueError('Invalid piece count')
    lods=[([],[[],[]]) for _ in range(extra+1)]
    weights=0
    for part in range(count):
        skin,_,_,_,skip=read('HffIH')
        src.seek(skip*4,1)
        name=string()
        for level,(vertices,indices) in enumerate(lods):
            bones=[]
            triangles=read('I')[0]
            if triangles>65535:
                raise ValueError('Too many triangles')
            corners=[read('ffH') for _ in range(triangles*3)]
            n=read('I')[0]
            points=[]
            base=len(vertices)
            if base+n>65535:
                raise ValueError('Vertex buffer exceeds uint16 range')
            for _ in range(n):
                nw,replacement=read('HH')
                weights+=nw
                if skin_weights is not None and level==selected:
                    bones.append([read('I4f') for _ in range(nw)])
                else:
                    src.seek(nw*20,1)
                x,y,z,nx,ny,nz=read('6f')
                if not all(math.isfinite(v) for v in (x,y,z,nx,ny,nz)):
                    raise ValueError((src.tell(),x,y,z,nx,ny,nz))
                light=.28+.72*max(0,min(1,.35*nx+.78*ny+.51*nz))
                rgb=(255,255,255)
                points.append(struct.pack('<fff4B',x,y,z,*(int(c*light) for c in rgb),255))
            remap={}
            for u,v,index in corners:
                if index>=n:
                    raise ValueError(f'Bad triangle index in {name}')
                key=(u,v,index)
                if key not in remap:
                    if bones:skin_weights.append(bones[index])
                    remap[key]=len(vertices)
                    vertices.append(points[index]+struct.pack('<ff',u,v))
                indices[skin].append(remap[key])
    if src.tell()!=end or weights!=total_weights:
        raise ValueError('ABC piece boundary or weight count mismatch')
    blob=bytearray(struct.pack('<4sI',b'ABC1',len(lods)))
    for vertices,indices in lods:
        blob+=struct.pack('<III',len(vertices),len(indices[0]),len(indices[1]))
        indices=indices[0]+indices[1]
        print(len(vertices),'vertices',len(indices)//3,'triangles')
        blob+=b''.join(vertices)+struct.pack('<%dH'%len(indices),*indices)
    return blob


if __name__=='__main__':
    src=Path('upstream/nolf/assets/modern/rez/CHARS/MODELS/MULTI/COSMONAUT_STYLE2_MULTI.abc')
    Path('build/generated/model.bin').write_bytes(convert(src.read_bytes()))

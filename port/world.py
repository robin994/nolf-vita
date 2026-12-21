"""Read LithTech 66 world geometry following engine/server/worldbsp.cpp."""
from pathlib import Path
import struct
import io
import sys
import rez

def bsp(data,name,lighting=None):
    tag=struct.pack('<H',len(name))+name
    # The object section also contains names for models omitted by the BSP compiler.
    end,=struct.unpack_from('<I',data,4)
    start=data.find(tag,0,end)
    if start<0:raise KeyError(name)
    pos=start+len(tag)
    src=io.BytesIO(data)
    src.seek(pos)
    def get(fmt):
        fmt='<'+fmt
        return struct.unpack(fmt,src.read(struct.calcsize(fmt)))
    def skip(n):
        src.seek(n,1)
    points,planes,surfs,chunks,polys,groups,_,_,_,nodes,_,_=get('12I')
    skip(36)
    length,num=get('II')
    names=src.read(length).rstrip(b'\0').split(b'\0')
    assert len(names)==num
    counts=[get('BB') for _ in range(polys)]
    for _ in range(groups):
        k,=get('H')
        if k==65535: skip(2)
        else:
            for j in range(k):
                skip(get('HH')[1])
        skip(4*get('I')[0]+4)
    normals=[get("4f")[:3] for _ in range(planes)]
    surface_planes=[]
    mats=[]
    for i in range(surfs):
        params=get('9f')
        tex,plane,flags=get('HII')
        skip(4)
        if get('B')[0]==1:
            for j in range(2):skip(get('H')[0])
        skip(2)
        assert plane<planes and tex<num,(i,plane,tex,src.tell())
        surface_planes.append(normals[plane])
        mats.append((names[tex].decode('latin1').upper().replace('\\','/'),params,flags))
    faces=[]
    for j,(n,m) in enumerate(counts):
        lm=get("3fHH")
        skip(get('H')[0]*4)
        mat,=get('I')
        assert mat<surfs,(j,mat,src.tell())
        corners=[get('HBBB') for i in range(n+m)]
        if lighting is not None:lighting.append((lm,surface_planes[mat]))
        faces.append((mats[mat],corners[:n]))
    skip(nodes*14)
    for i in range(chunks):skip(get('H')[0]+30)
    xyz=[get('6f')[:3] for _ in range(points)]
    print(name,len(faces),len(names),src.tell(),xyz[:2])
    return faces,xyz

def convert(root,output,level):
    index=rez.assets(root)
    data=rez.read(index['WORLDS/'+level+'.DAT'])
    if struct.unpack_from('<I',data)[0]!=66: raise ValueError('Expected DAT 66')
    obj=io.BytesIO(data)
    obj.seek(data.index(b'\x0e\0GameStartPoint')+16)
    attrs={}
    for _ in range(struct.unpack('<I',obj.read(4))[0]):
        name=obj.read(struct.unpack('<H',obj.read(2))[0])
        kind,flags,size=struct.unpack('<BIH',obj.read(7))
        attrs[name]=obj.read(size)
    px,py,pz=struct.unpack('<3f',attrs[b'Pos'])
    yaw=struct.unpack('<4f',attrs[b'Rotation'])[1]
    print('spawn',px,py,pz,yaw)
    faces,xyz=bsp(data,b'VisBSP')
    batches={}
    for (name,axes,flags),corners in faces:
        if flags & 0x14 or len(corners)<3:continue
        if name not in index:
            print("Missing surface",name)
            continue
        if name not in batches:
            raw=rez.read(index[name])
            if len(raw)<164 or raw[:8]!=struct.pack("<Ii",0,-5) or raw[26] not in (0,3,4,5,6):
                print("Unsupported surface",name)
                continue
            w,h=struct.unpack_from('<HH',raw,8)
            scale=1<<(raw[28]&15)
            batches[name]=(scale/w,scale/h,[],[])
        u,v,vertices,indices=batches[name]
        base=len(vertices)
        for point,r,g,b in corners:
            p=xyz[point]
            d=[p[i]-axes[i] for i in range(3)]
            s=sum(d[i]*axes[3+i] for i in range(3))*u
            t=sum(d[i]*axes[6+i] for i in range(3))*v
            vertices.append(struct.pack('<3f4B2f',*p,r,g,b,255,s,t))
        for i in range(1,len(corners)-1):
            indices.extend((base,base+i,base+i+1))
    output.parent.mkdir(exist_ok=True,parents=True)
    with output.open('wb') as f:
        f.write(struct.pack('<4s4fI',b'DAT1',px,py,pz,yaw,len(batches)))
        for name,(_,_,verts,idx) in batches.items():
            path,offset,size=index[name]
            if len(verts)>65535 or len(path.name)>31: raise ValueError(name)
            f.write(struct.pack('<32s4I',path.name.encode(),offset,size,len(verts),len(idx)))
            f.write(b''.join(verts))
            f.write(struct.pack('<%dH'%len(idx),*idx))
    polys,points=bsp(data,b'PhysicsBSP')
    triangles=[]
    for (_,_,flags),corners in polys:
        if not flags&1: continue
        for i in range(1,len(corners)-1):
            triangles.append(struct.pack('<9f',*(x for k in (0,i,i+1) for x in points[corners[k][0]])))
    output.with_suffix('.col').write_bytes(struct.pack('<I',len(triangles))+b''.join(triangles))
    from dynamics import append_collision
    append_collision(data,output.with_suffix('.col'))
    print(len(triangles),'collision triangles')
    print(output,len(batches),'batches',sum(len(b[3])//3 for b in batches.values()),'triangles')

def all_levels(root,out):
    for name in sorted(assets_name[7:-4] for assets_name in rez.assets(root)
                       if assets_name.startswith("WORLDS/") and assets_name.count('/')==1
                       and assets_name.endswith('.DAT')):
        convert(root,out/(name+".bin"),name)

if __name__=='__main__' and sys.argv[1:2]==['--all']:
    all_levels(Path(sys.argv[2]),Path(sys.argv[3]))
elif __name__=='__main__':
    convert(Path(sys.argv[1]),Path(sys.argv[2]),'M01S01')

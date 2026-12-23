"""Check the actual deployment files, including all lightmap UVs and ABC poses."""
from pathlib import Path
import struct
import numpy as np

root=Path("build/data/NOLF10001")


def fields(f,fmt):
    return struct.unpack('<'+fmt,f.read(struct.calcsize('<'+fmt)))


def scene(path):
    morocco=path.stem.startswith('M01')
    with path.with_suffix('.col').open('rb') as f:
        triangles,=fields(f,'I')
        f.seek(36*triangles,1)
        tag,doors,water,blockers=fields(f,'4sIII')
        assert tag==b'DYN2' and doors in range(int(morocco),129) and blockers<=triangles
        names=[fields(f,'48s124x')[0].rstrip(b'\0') for _ in range(doors)]
        assert len(f.read(24*water))==24*water
        tag=f.read(4)
        if tag:
            assert tag==b'BSP1'
            count,=fields(f,'I')
            assert 0<count<=doors
            for _ in range(count):
                slot,n=fields(f,'II')
                assert slot<doors and 0<n<=65535
                data=np.fromfile(f,'<f4',n*9)
                assert data.size==n*9 and np.isfinite(data).all()
            assert not f.read()
    rendered=set()
    with path.open('rb') as f:
        magic,count,sky,width,height=fields(f,'4s16x4I')
        assert magic==b'DAT3' and int(morocco)<=sky<count<=512
        assert width in (1024,2048) and height==1024
        f.seek(width*height*4,1)
        foliage=0
        items=set()
        cameras=set()
        for i in range(count):
            name,offset,size,nv,ni=fields(f,'32s4I')
            name=name.rstrip(b'\0').decode()
            foliage+=nv>>31
            door=(nv>>16)&32767
            if door&0x4000:
                assert not morocco and i>=sky and (door&0x3fff)<32
                items.add(door&0x3fff)
            elif door&0x2000:
                assert not morocco and i>=sky and door<0x2180
                cameras.add(door-0x2000)
            elif door:
                assert i>=sky and door<=doors
                rendered.add(door)
            nv&=65535
            assert 0<nv<=65535 and 0<ni<=196605 and not ni%3
            data=np.fromfile(f,'<f4',nv*8).reshape(nv,8)
            assert np.isfinite(data[:,[0,1,2,4,5,6,7]]).all()
            assert data[:,6:].min()>=0 and data[:,6:].max()<=1
            ix=np.fromfile(f,'<u2',ni)
            assert ix.size==ni and ix.max()<nv
            if name=='inline':
                assert f.tell()==offset and offset+size<=path.stat().st_size
                f.seek(size,1)
            else:
                assert name in ('NOLF.REZ','NOLF2.REZ')
                assert offset+size<=(root/name).stat().st_size
        assert not f.read(1) and (not morocco or foliage>0)
        # fireFX is a non-solid effect anchor using only TEX/INVISIBLE.DTX.
        if path.stem=='T01S03':assert items==set(range(25)),items
        if morocco:assert {names[i-1] for i in range(1,doors+1) if i not in rendered}==({b'firefx'} if path.stem=="M01S04" else set())
        print(path.name,count,'materials',sky,'sky',foliage,'cutouts')
        assert cameras==set(range(len(cameras)))
        return len(items),len(cameras)


def cast():
    with (root/'poses.bin').open('rb') as f,(root/'cast.bin').open('rb') as mesh:
        assert f.read(4)==b'ABCC'
        for i in range(26):
            nv,a,b=fields(mesh,'3I')
            assert 0<nv<=4096 and 0<a+b<=8192
            mesh.seek(24*nv,1)
            assert max(fields(mesh,f'{a+b}H'))<nv
            for _ in range(2 if i<22 else 1):
                size,=fields(mesh,'I')
                assert size>164 and fields(mesh,'Ii')==(0,-5)
                mesh.seek(size-8,1)
            if i==25:continue
            assert fields(f,'I')==(nv,)
            ends={}
            for clip in range(18 if i==3 else 17 if i==23 else 4 if i in (0,21) else 3):
                n,=fields(f,'I')
                times=fields(f,f'{n}I')
                assert 2<=n<=512 and times[0]==0 and times[-1]>0 and tuple(sorted(times))==times
                poses=np.fromfile(f,'<f4',3*n*nv)
                assert len(poses)==3*n*nv and np.isfinite(poses).all()
                assert np.abs(poses).max()<256
                poses=np.reshape(poses,(n,nv,3))
                ends[clip]=poses[0].mean(0),poses[-1].mean(0)
            # Stepping out must end where the aiming pose begins. A missing
            # AnimBindings offset would separate them by about 45 units.
            if i in (3,23):
                first=6 if i==3 else 5
                for step,aim in ((first,first+4),(first+1,first+5)):
                    assert np.abs(ends[step][1]-ends[aim][0]).max()<3,(i,step,aim)
        assert not f.read(1) and not mesh.read(1)
        print('26 meshes, 106 clips verified')


if __name__=='__main__':
    paths=sorted(root.glob('???S??.lit'))
    assert len(paths)==61
    items,cameras=zip(*(scene(path) for path in paths))
    assert sum(items)==402 and sum(cameras)==360 and sum(bool(n) for n in cameras)==22
    cast()

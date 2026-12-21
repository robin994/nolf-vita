"""Initial PC Prop::InitialUpdate and MoveObjectToFloor on converted BSP data."""
import struct
import numpy as np
import rez


def user_dims(data):
    # v12 Animation records contain the user dimensions before the name.
    offset=0
    while offset<len(data):
        size,=struct.unpack_from('<H',data,offset)
        name=data[offset+2:offset+2+size]
        offset+=size+2
        end,=struct.unpack_from('<I',data,offset)
        if name==b'Animation':
            count,=struct.unpack_from('<I',data,offset+4)
            if not count:return None
            first=struct.unpack_from('<3f',data,offset+8)
            # Locate World even when it follows another animation.
            if data[offset+22:offset+27].lower()==b'world' or count==1:return first
            from poses import Skeleton
            return Skeleton(data).dims.get('world',first)
        if end<=offset:break
        offset=end
    return None


class Floor:
    def __init__(self,index,path):
        self.index=index
        self.cache={}
        with path.open('rb') as f:
            count,=struct.unpack('<I',f.read(4))
            faces=np.fromfile(f,'<f4',9*count).reshape(-1,3,3).astype(float)
            magic,doors,_,_=struct.unpack('<4sIII',f.read(16))
            if magic!=b'DYN2':raise ValueError(path)
            self.boxes=[]
            for _ in range(doors):
                rec=f.read(172)
                if struct.unpack_from('<I',rec,160)[0]:
                    self.boxes.append(struct.unpack_from('<6f',rec,96))
        a,b,c=faces.transpose(1,2,0)
        u=b-a
        v=c-a
        det=u[0]*v[2]-u[2]*v[0]
        keep=np.abs(det)>1e-8
        self.a=a[:,keep]
        self.u=u[:,keep]
        self.v=v[:,keep]
        self.det=det[keep]

    def position(self,o,model):
        pos=o['Pos']
        if not o.get('MoveToFloor') or model not in self.index:return pos
        if model not in self.cache:
            self.cache[model]=user_dims(rez.read(self.index[model]))
        dims=self.cache[model]
        if not dims:return pos
        x,y,z=pos
        dx=x-self.a[0]
        dz=z-self.a[2]
        u=(dx*self.v[2]-dz*self.v[0])/self.det
        v=(dz*self.u[0]-dx*self.u[2])/self.det
        h=self.a[1]+u*self.u[1]+v*self.v[1]
        hit=(u>=-1e-7)&(v>=-1e-7)&(u+v<=1.0000001)&(h<=y)&(h>=y-10000)
        floor=h[hit].max(initial=-np.inf)
        for left,_,front,right,top,back in self.boxes:
            if left<=x<=right and front<=z<=back and y-10000<=top<=y:
                floor=max(floor,top)
        height=dims[1]*o['Scale'][1]
        if np.isfinite(floor) and y-floor>height:return (x,float(floor+height+.1),z)
        return pos

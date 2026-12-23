"""Sample the actual ABC keyframes in model space before deployment."""
import io
import struct
import numpy as np


class Skeleton:
    def __init__(self,data):
        f=io.BytesIO(data)
        def unpack(fmt):
            return struct.unpack('<'+fmt,f.read(struct.calcsize('<'+fmt)))
        def string():
            return f.read(unpack('H')[0]).decode('latin1')
        def seek(section):
            f.seek(0)
            while True:
                name=string()
                end=unpack('I')[0]
                if name==section:return end
                f.seek(end)
        self.names=[]
        self.parents=[]
        def node(parent):
            name=string()
            index,flags,*mat,count=unpack('HB16fI')
            assert index==len(self.names)
            self.parents.append(parent)
            self.names.append(name.lower())
            for _ in range(count):node(index)
        seek('Nodes')
        node(-1)
        end=seek('Animation')
        self.clips={}
        self.dims={}
        for i in range(unpack('I')[0]):
            dims=unpack('3f')
            name=string()
            self.dims[name.lower()]=dims
            _,_,n=unpack('III')
            keys=[]
            for _ in range(n):
                keys.append(unpack('I')[0])
                string()
            size=len(self.names)*n*28
            transforms=np.frombuffer(f.read(size),'<f4').reshape(len(self.names),n,7)
            self.clips[name.lower()]=(keys,transforms)
        assert f.tell()==end
        # The binding offset moves a whole clip relative to the object. Corner
        # poses rely on it, since the server has already moved the object.
        self.offsets={}
        seek('AnimBindings')
        for _ in range(unpack('I')[0]):
            name=string().lower()
            self.offsets[name]=unpack('6f')[3:]
        # A character file continues with the bindings of its child model.

    def matrices(self,name):
        times,t=self.clips[name]
        x,y,z,w=t[:,:,3:].T.swapaxes(1,2)
        scale=2/np.maximum(x*x+y*y+z*z+w*w,1e-10)
        m=np.zeros((*x.shape,4,4),dtype='f4')
        m[:,:,3,3]=1
        m[:,:,:3,3]=t[:,:,:3]
        m[:,:,0,0]=1-(y*y+z*z)*scale
        m[:,:,1,1]=1-(x*x+z*z)*scale
        m[:,:,2,2]=1-(x*x+y*y)*scale
        m[:,:,0,1]=(x*y-w*z)*scale
        m[:,:,1,0]=(x*y+w*z)*scale
        m[:,:,0,2]=(x*z+w*y)*scale
        m[:,:,2,0]=(x*z-w*y)*scale
        m[:,:,1,2]=(y*z-w*x)*scale
        m[:,:,2,1]=(y*z+w*x)*scale
        for i,parent in enumerate(self.parents):
            if parent>=0:m[i]=m[parent]@m[i]
        m[:,:,:3,3]+=np.array(self.offsets.get(name,(0,0,0)),dtype='f4')
        return m

    def sample(self,name,weights):
        m=self.matrices(name)
        points=np.zeros((m.shape[1],len(weights),4),dtype='f4')
        for i,w in enumerate(weights):
            for node,x,y,z,a in w:points[:,i]+=m[node]@np.array([x,y,z,a],dtype='f4')
        if not np.all(points[:,:,3]>.0001):raise ValueError('Unweighted vertex')
        return points[:,:,:3]/points[:,:,3:4]

"""Pack v66 LightAnim_BASE frame zero and the source SkyBox for M01."""
from pathlib import Path
import struct
import sys
import rez
from objects import objects
from world import bsp


def cross(a,b):
    return tuple(a[i-2]*b[i-1]-a[i-1]*b[i-2] for i in range(3))


def dot(a,b):
    return sum(x*y for x,y in zip(a,b))


def delta(a,b):
    return tuple(x-y for x,y in zip(a,b))


def unpack_lightmap(raw,w,h):
    result=bytearray()
    i=0
    while i<len(raw):
        c,=struct.unpack_from('<H',raw,i)
        i+=2
        n=1
        if c&32768:
            n=raw[i]
            i+=1
        rgba=bytes([(c>>shift&31)*255//31 for shift in (10,5,0)]+[255])
        result.extend(rgba*n)
    if len(result)!=4*w*h:
        raise ValueError((len(result),w,h))
    return result


def base_maps(data,info):
    start=data.index(b'LightAnim_BASE')+14
    shadow,frames,count=struct.unpack_from('<III',data,start)
    if shadow or frames!=1: raise ValueError('Unexpected base frame')
    refs=list(struct.iter_unpack('<HH',data[start+12:start+12+count*4]))
    model=max(m for m,p in refs)
    offset=start+12+count*4
    maps={}
    for m,p in refs:
        size,=struct.unpack_from('<I',data,offset)
        offset+=4
        if m==model:
            (_,_,_,w,h),normal=info[p]
            if not (0<w<=32 and 0<h<=32): raise ValueError((m,p,w,h))
            maps[p]=(w,h,unpack_lightmap(data[offset:offset+size],w,h))
        offset+=size
    return maps


def atlas(maps):
    w=1024 if sum((a+2)*(b+2) for a,b,_ in maps.values())<900000 else 2048
    h=1024
    pixels=bytearray(b'\xff'*(w*h*4))
    x,y,row=0,2,0
    coords={}
    for key,(a,b,raw) in sorted(maps.items(),key=lambda item:-item[1][1]):
        if x+a+2>w:
            x,y,row=0,y+row,0
        if y+b+2>h:raise ValueError('Atlas overflow')
        for j in range(-1,b+1):
            t=max(0,min(j,b-1))*a*4
            line=raw[t:t+a*4]
            dest=((y+j+1)*w+x)*4
            pixels[dest:dest+4*(a+2)]=line[:4]+line+line[-4:]
        coords[key]=(x+1.5,y+1.5)
        x+=a+2
        row=max(row,b+2)
    return w,h,pixels,coords


# DAT3 bit 14 selects independently visible props in the T01S03 scene.
TRAINING_PROPS=('Armor0','Lock1','Lock2','Dummy1','Petri1','Walther1','Delisle1',
                'Lockpick','Barrette','Coin','Decay')

def scenery(idx,data,batches,width,height,level,floor):
    import contextlib
    import io
    import math
    import model
    cache={}
    count=0
    def path(name):
        return name.strip().upper().replace('\\','/').lstrip('/')
    import intelligence,devices
    placed=list(objects(data))
    slots=intelligence.slots(level,placed) if not level.startswith('M01') else {}
    intel=intelligence.definitions(idx) if slots else {}
    tools=devices.slots(level,placed,slots)
    attachments=[dict(o,**devices.handheld('CODEDEC'),attachment=tools[id(o)])
                 for o in placed if o['class']=='KeyPad' and id(o) in tools]
    socket=devices.socket(idx) if attachments else None
    cameras=[o for o in placed if o['class']=='SecurityCamera' and not level.startswith('M01')]
    camera_ids={id(o):3*j for j,o in enumerate(cameras)}
    variants=[]
    if cameras:
        disabler=devices.socket(idx,'SECURITYCAM',b'Disabler','cam2xport')
        for j,o in enumerate(cameras):
            broken=dict(o,Filename=o['DestroyedFilename'],Skin=o['DestroyedSkin'])
            tool=dict(o,**devices.handheld('CAMERADIS'),disabler=True)
            variants.extend((broken,tool))
            camera_ids[id(broken)]=3*j+1
            camera_ids[id(tool)]=3*j+2
    for o in placed+attachments+variants:
        group=0
        if id(o) in camera_ids:
            if not o['Visible']:continue
            group=0x2000+camera_ids[id(o)]
        elif id(o) in slots:
            if not o['Visible'] or o['Type']=='Dims Only':continue
            group=0x4000+slots[id(o)]
            o=dict(o,**intel[o['Type']])
        elif level=='T01S03' and o['Name'] in TRAINING_PROPS:
            group=0x4000+14+TRAINING_PROPS.index(o['Name'])
        elif 'attachment' in o:group=0x4000+o['attachment']
        elif id(o) in tools and o['class']!='KeyPad':
            group=0x4000+tools[id(o)]
            if devices.tool(o):o=dict(o,**devices.handheld(devices.tool(o)))
        elif not level.startswith('M01') and o['class']=='KeyPad' and o['Visible']:pass
        elif o['class'] not in ('Prop','PropType','ZipHook','Alarm') or not o.get('Visible'):continue
        name=path(o['Filename'])
        skins=[path(k) for k in o['Skin'].split(';')]
        if name not in idx or not all(k in idx for k in skins):
            if group:raise ValueError((level,name,skins))
            continue
        if name not in cache:
            with contextlib.redirect_stdout(io.StringIO()):
                cache[name]=model.convert(rez.read(idx[name]))
        raw=cache[name]
        origin=floor.position(o,name) if floor else o['Pos']
        nv,a,b=struct.unpack_from('<III',raw,8)
        offset=20+24*nv
        vertices=[]
        pitch,yaw,roll,_=o['Rotation']
        cp,cy,cr=map(math.cos,(pitch,yaw,roll))
        sp,sy,sr=map(math.sin,(pitch,yaw,roll))
        for x,y,z,r,g,blue,alpha,u,v in struct.iter_unpack('<3f4B2f',raw[20:offset]):
            if 'disabler' in o:x,y,z,_=disabler@[x,y,z,1]
            if 'attachment' in o:x,y,z,_=socket@[x,y,z,1]
            x,y,z=[c*s for c,s in zip((x,y,z),o['Scale'])]
            x,y=x*cr-y*sr,x*sr+y*cr
            y,z=y*cp-z*sp,y*sp+z*cp
            x,z=x*cy+z*sy,z*cy-x*sy
            pos=[c+d for c,d in zip((x,y,z),origin)]
            rgb=[round(c*t/255) for c,t in zip((r,g,blue),o.get('ObjectColor',(255,255,255)))]
            vertices.append(struct.pack('<3f4B4f',*pos,*rgb,alpha,u,v,.5/width,.5/height))
        for j,size in enumerate((a,b)):
            if not size:continue
            key=(group,skins[min(j,len(skins)-1)])
            _,_,out,indices=batches.setdefault(key,(0,0,[],[]))
            base=len(out)
            out.extend(vertices)
            indices.extend(base+k for k in struct.unpack_from('<%dH'%size,raw,offset))
            offset+=size*2
        count+=1
    print(count,'visible props')


def convert(idx,level,out):
    data=rez.read(idx['WORLDS/'+level+'.DAT'])
    grid,=struct.unpack_from('<f',data,48+struct.unpack_from('<I',data,44)[0])
    info=[]
    faces,xyz=bsp(data,b'PhysicsBSP',info)
    maps=base_maps(data,info)
    width,height,pixels,coords=atlas(maps)
    skies=[o for o in objects(data) if o.get('SkyObjectName')]
    boxes=[o for o in skies if o['SkyObjectName'].lower()=='skybox']
    if boxes:skies=boxes
    batches={}
    up=((0,0,-1),(0,0,1),(0,1,0),(0,-1,0),(0,-1,0),(0,-1,0))
    def batch(faces,verts,is_sky,door=0,main_world=False):
        for i,((name,axes,flags),corners) in enumerate(faces):
            if flags&0x14 or name.endswith("/INVISIBLE.DTX") or len(corners)<3:continue
            if name not in idx:print("Missing",name);continue
            key=(-1 if is_sky else door),name
            if key not in batches:
                raw=rez.read(idx[name])
                if raw[:8]!=struct.pack('<Ii',0,-5) or raw[26] not in (0,3,4,5,6):
                    print('Skip',name)
                    continue
                w,h=struct.unpack_from('<HH',raw,8)
                scale=1<<(raw[28]&15)
                batches[key]=(scale/w,scale/h,[],[])
            u,v,vertices,indices=batches[key]
            lit=main_world and i in coords
            if lit:
                origin,normal=info[i]
                # Runtime populates the high three bits from the dominant normal.
                nx,ny,nz=normal
                dots=(ny,-ny,nz,-nz,nx,-nx)
                p=cross(up[dots.index(max(dots))],normal)
                q=cross(normal,p)
                ox,oy=coords[i]
            base=len(vertices)
            for point,r,g,b in corners:
                pos=verts[point]
                d=delta(pos,axes)
                s,t=dot(d,axes[3:6])*u,dot(d,axes[6:])*v
                lu,lv=.5,.5
                if lit:
                    ld=delta(pos,origin)
                    lu,lv=ox+dot(ld,p)/grid,oy+dot(ld,q)/grid
                    w,h,_=maps[i]
                    if not (-.05<=lu-ox<=w-.95 and -.05<=lv-oy<=h-.95):
                        # Keep extended faces inside their atlas region.
                        lu=max(ox,min(ox+w-1,lu))
                        lv=max(oy,min(oy+h-1,lv))
                    r=g=b=255
                if is_sky:pos=delta(pos,center)
                vertices.append(struct.pack('<3f4B4f',*pos,r,g,b,255,s,t,lu/width,lv/height))
            for j in range(1,len(corners)-1):indices.extend((base,base+j,base+j+1))
    for sky in skies:
        try:
            faces_sky,sky_xyz=bsp(data,sky['SkyObjectName'].encode('latin1'))
        except KeyError:
            continue
        center=sky['Pos']
        batch(faces_sky,sky_xyz,True)
    sky_count=len(batches)
    batch(faces,xyz,False,main_world=True)
    import dynamics
    door=0
    for o,polys,points in dynamics.models(data,level):
        if o['class']=='Water':continue
        dynamic=dynamics.moving(o)
        if dynamic:door+=1
        batch(polys,points,False,door if dynamic else 0)
    import placement
    floor=None if level.startswith('M01') else placement.Floor(idx,out/(level+'.col'))
    scenery(idx,data,batches,width,height,level,floor)
    print(level,len(maps),'maps',len(batches),'materials',sky_count,'sky faces')
    with (out/(level+'.lit')).open('wb') as f:
        f.write(b'DAT3'+(out/(level+'.bin')).read_bytes()[4:20])
        f.write(struct.pack('<4I',len(batches),sky_count,width,height))
        f.write(pixels)
        for (group,name),(_,_,v,indices) in batches.items():
            path,offset,size=idx[name]
            embed=path.name not in ('NOLF.REZ','NOLF2.REZ')
            if embed:offset=f.tell()+48+32*len(v)+2*len(indices)
            if len(v)>65535 or len(path.name)>31:raise ValueError(name)
            cutout=any(s in name for s in ('/TREE','/PLANT','/BUSH','/IVY','/GRASS'))
            f.write(struct.pack('<32s4I',b'inline' if embed else path.name.encode(),offset,size,len(v)|(int(cutout)<<31)|(max(0,group)<<16),len(indices)))
            f.write(b''.join(v))
            f.write(struct.pack('<%dH'%len(indices),*indices))
            if embed:f.write(rez.read(idx[name]))


if __name__=='__main__':
    idx=rez.assets(Path(sys.argv[1]))
    from campaign import chapters
    for _,level,_,_ in chapters(idx):
        convert(idx,level,Path(sys.argv[2]))

"""Extract placed BSP models from a mission, sharing indices across graphics and collision."""
from objects import objects
from world import bsp
import io
import contextlib
import struct


def models(data):
    for o in objects(data):
        tag=o['class']
        if tag not in ('HingedDoor','RotatingDoor','Door','Water','Terrain'):continue
        if tag not in ('Water','Terrain') and (not o.get('Visible') or o['Name']=='SkyBox'):continue
        with contextlib.redirect_stdout(io.StringIO()):
            faces,points=bsp(data,o['Name'].encode('latin1'))
        yield o,faces,points


def moving(o):
    return o['class'] in ('HingedDoor','RotatingDoor') or (o['class']=='Door' and o['MoveDist']>0)


def bounds(points):
    return [fn(axis) for fn in (min,max) for axis in zip(*points)]


def append_collision(data,path):
    doors=[]
    water=[]
    extra=[]
    blockers=[]
    for o,faces,points in models(data):
        if o['class']=='Water':
            water.append(struct.pack('<6f',*bounds(points)))
        elif moving(o):
            yaw=o.get('RotationAngles',(0,0,0))[1]
            direction=[x*o['MoveDist'] for x in o['MoveDir']]
            doors.append(struct.pack('<48s48s14f5I',o['Name'].lower().encode(),o.get('DoorLink','').lower().encode(),*bounds(points),
                *o.get('RotationPoint',o['Pos']),*direction,yaw,o['Speed'],int(o['Waveform']),
                o['Locked'],o.get('Solid',True),o.get('OpenAway',False),o['ActivateTrigger']))
        elif o['class']=='Terrain' or o.get('Solid'):
            for (tex,_,flags),c in faces:
                target=blockers if tex.endswith('/INVISIBLE.DTX') else extra
                if flags&1:
                    for i in range(1,len(c)-1):
                        target.append(struct.pack('<9f',*(v for j in (0,i,i+1) for v in points[c[j][0]])))
    with path.open('r+b') as f:
        n,=struct.unpack('<I',f.read(4))
        f.seek(0)
        f.write(struct.pack('<I',n+len(extra)+len(blockers)))
        f.seek(4+36*n)
        f.write(b''.join(extra+blockers))
        f.write(struct.pack('<4sIII',b'DYN2',len(doors),len(water),len(blockers)))
        f.write(b''.join(doors+water))
    print(path,len(doors),'doors',len(water),'water volumes',len(extra),'extra triangles')

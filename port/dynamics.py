"""Extract placed BSP models from a mission, sharing indices across graphics and collision."""
from objects import objects
from world import bsp
import io
import contextlib
import struct


def models(data,level=None):
    import keyframes
    placed=list(objects(data))
    controlled=keyframes.controlled(placed) if level and not level.startswith('M01') and level!='T01S03' else set()
    for o in placed:
        tag=o['class']
        if tag in keyframes.models and o['Name'].lower() in controlled:
            o=dict(o,TrackModel=True)
        elif tag=='TranslucentWorldModel' and level and not level.startswith('M01'):
            if not (o.get('Visible') and o.get('Solid') and o.get('NeverDestroy')
                    and not o.get('IsKeyframed') and o.get('Alpha')==1):continue
        elif tag=='Switch' and (level=='T01S03' or o['Name'].lower()=='garagedoorswitch'):
            # Render the original button and explosive housings. Their own
            # collision would mask the activation point behind the front face.
            o=dict(o,Solid=False)
        elif tag not in ('HingedDoor','RotatingDoor','Door','Water','Terrain'):continue
        if tag not in ('Water','Terrain') and (not o.get('Visible') or o['Name']=='SkyBox'):continue
        with contextlib.redirect_stdout(io.StringIO()):
            try:
                faces,points=bsp(data,o['Name'].encode('latin1'))
            except KeyError:
                continue
        if level=='T01S03' and o.get('IsKeyframed') and o.get('DamageTriggerMessage'):
            o['RangeTarget']=True
        yield o,faces,points


def moving(o):
    return o.get('TrackModel',False) or o.get('RangeTarget',False) or o['class'] in ('HingedDoor','RotatingDoor') or (o['class']=='Door' and o['MoveDist']>0)


def bounds(points):
    return [fn(axis) for fn in (min,max) for axis in zip(*points)]


def append_collision(data,path):
    doors=[]
    meshes=[]
    water=[]
    extra=[]
    blockers=[]
    for o,faces,points in models(data,path.stem):
        if o['class']=='Water':
            water.append(struct.pack('<6f',*bounds(points)))
        elif moving(o):
            if o.get('TrackModel'):
                if o.get('Solid') and not o.get('BoxPhysics'):
                    triangles=[struct.pack('<9f',*(v for j in (0,i,i+1) for v in points[c[j][0]]))
                               for (_,_,flags),c in faces if flags&1 for i in range(1,len(c)-1)]
                    if triangles:meshes.append((len(doors),triangles))
                o=dict(o,RotationPoint=o['Pos'],MoveDir=(0,0,0),MoveDist=0,RotationAngles=(0,0,0),
                       Speed=0,Waveform=0,Locked=False,ActivateTrigger=False)
            yaw=o.get('RotationAngles',(0,0,0))[1]
            direction=[x*o['MoveDist'] for x in o['MoveDir']]
            box=bounds(points)
            # Hollow lift cabins have a ceiling above the player. Find
            # the deck spanning the object origin, allowing BSP rounding.
            if (path.stem,o['Name']) in {('M14S02','Lift1'),('T01S02','mainlift')}:
                x,y,z=o['Pos']
                surfaces=[bounds([points[v[0]] for v in c]) for _,c in faces]
                box[4]=max(hi for left,lo,front,right,hi,back in surfaces
                           if hi-lo<.001 and hi<=y and left<=x<=right and front<=z<=back)
            doors.append(struct.pack('<48s48s14f5I',o['Name'].lower().encode(),o.get('DoorLink','').lower().encode(),*box,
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
        if meshes:
            f.write(struct.pack('<4sI',b'BSP1',len(meshes)))
            for slot,triangles in meshes:
                f.write(struct.pack('<II',slot,len(triangles)))
                f.write(b''.join(triangles))
    print(path,len(doors),'doors',len(water),'water volumes',len(extra),'extra triangles')

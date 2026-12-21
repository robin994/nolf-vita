"""Export KeyFramer tracks for world models shared by collision and rendering."""
import math
import re
import struct

models={'Door','RotatingDoor','HingedDoor','TranslucentWorldModel'}


def tracks(placed):
    named={o['Name'].lower():o for o in placed}
    keys={o['Name'].lower():o for o in placed if o['class']=='Key'}
    for t in placed:
        if t['class']!='KeyFramer':continue
        model=named.get(t['ObjectName'].lower())
        if not model or model['class'] not in models or not model['Visible']:continue
        base=t['BaseKeyName'].lower()
        if not base:continue
        seq=[]
        for n in range(129):
            key=keys.get(base+('0' if n==0 else f'{n:02d}'))
            if not key:break
            seq.append(key)
        if len(seq)>=2:yield t,model,seq


def controlled(placed):
    names=set()
    for _,model,seq in tracks(placed):
        names.add(model['Name'].lower())
        for key in seq:
            names.update(re.findall(r'(?i)\bmsg\s+(\w+)\s+\(solid\b',key['MessageName'].lower()))
    return names


def text(f,value):
    raw=value.encode('latin1')
    if len(raw)>2048:raise ValueError(value)
    f.write(struct.pack('<H',len(raw))+raw)


def write(f,track,model,seq):
    name=model['Name'].lower()
    if len(seq)>128 or len(name)>=48:raise ValueError(name)
    flags=sum(int(track[k])<<i for i,k in enumerate(('StartActive','Looping','StartPaused','PushObjects')))
    wave=max((i for i,k in enumerate(('Linear','Sine','SlowOff','SlowOn')) if track[k]),default=0)
    rot={'SINE':1,'SLOWOFF':2,'SLOWON':3}.get(track['RotationWave'].upper(),0)
    f.write(struct.pack('<48s40s4fIIi3fI',track['Name'].lower().encode(),b'KeyFramer',
                        *track['Pos'],0,1,0,0,0,0,0,0))
    f.write(struct.pack('<48sIBBBf',name.encode(),len(seq),flags,wave,rot,track['TotalPathTime']))
    origin=model['Pos'] if track['IgnoreOffsets'] else seq[0]['Pos']
    for k in seq:
        delta=[a-b for a,b in zip(k['Pos'],origin)]
        angles=[math.remainder(a-(0 if track['IgnoreOffsets'] else b),2*math.pi)
                for a,b in zip(k['Rotation'][:3],seq[0]['Rotation'])]
        f.write(struct.pack('<13f',*delta,*angles,*k['BezierPrev'],*k['BezierNext'],k['TimeStamp']))
        text(f,k['Name'].lower())
        cmd=k['MessageName'].strip()
        if cmd and k['MessageTarget'] and not re.match(r'(?i)^(msg|delay|delayid|repeat|loop|abort|rand)\s',cmd):
            cmd=f"msg {k['MessageTarget']} ({cmd})"
        text(f,cmd)

"""Shared DAT visibility slots for tools, locks and decoder attachments."""
import struct
import rez

def tool(o):
    if o['class']=='GearItem' and o.get('GearType')=='SCUBA Gear':return 'SCUBA'
    if o['class']=='AmmoBox' and any(o.get('AmmoType'+str(j))=='Spear' for j in range(1,11)):return 'SPEARS'
    if o['class']!='WeaponItem':return None
    name=o['WeaponType'].lower().split(',')[0]
    return {'speargun':'SPEARGUN','zipcord':'BUCKLEZIP','camera disabler':'CAMERADIS','lighter':'LIGHTER','code breaker':'CODEDEC','space code breaker':'CODEDEC'}.get(name)


def slots(level,placed,intel):
    if level.startswith('M01'):return {}
    start=25 if level=='T01S03' else len(intel)
    result={}
    for o in placed:
        if o['class']=='Lock' and level=='T01S03':
            result[id(o)]={'lock1':15,'lock2':16}[o['Name'].lower()]
            continue
        if not (o['class']=='Lock' or (o['class']=='KeyPad' and o['DisabledCmd']) or tool(o)):continue
        if start>=32:raise ValueError((level,o['Name']))
        result[id(o)]=start
        start+=1
    return result


def handheld(name):
    if name in ('SCUBA','SPEARS'):
        obj='SCUBAGEAR' if name=='SCUBA' else 'AMMOBOX'
        return dict(Filename='POWERUPS/MODELS/'+obj+'.ABC',Skin='POWERUPS/SKINS/'+obj+'.DTX')
    return dict(Filename='GUNS/MODELS_HH/'+name+'_HH.ABC',Skin='GUNS/SKINS_HH/'+name+'_HH.DTX')


def socket(index,model='KEYPAD',name=b'Decipher',clip='keypad'):
    import numpy as np
    from poses import Skeleton
    data=rez.read(index['PROPS/MODELS/'+model+'.ABC'])
    pos=data.index(name,data.index(b'Sockets'))
    bone,=struct.unpack_from('<I',data,pos-6)
    x,y,z,w,tx,ty,tz=struct.unpack_from('<7f',data,pos+len(name))
    local=np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w),tx],
                    [2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w),ty],
                    [2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y),tz],
                    [0,0,0,1]],dtype='f4')
    return Skeleton(data).matrices(clip)[bone,0]@local

"""Pack only local GOTY data. Run after prepare-data's manifest check."""
from pathlib import Path
import struct
import io
import wave
import sys
import model
import rez
from objects import objects


def actors(index, out):
    from poses import Skeleton
    import numpy as np
    base=Skeleton(rez.read(index['CHARS/MODELS/BASEMODEL.ABC']))
    names=['OVERCOATAGENT_ACTION','UNITYCOUNCIL_ACTION','MALEBYSTANDER_CASUAL',
           'MOROCCANAGENT_ACTION','WALTHER','DRAGUNOV','FEMALEBYSTANDER_ACTION','MALEBYSTANDER_STYLE6']
    with (out/'cast.bin').open('wb') as f, (out/'poses.bin').open('wb') as anim:
        anim.write(b'ABC3')
        for actor in names:
            weapon=actor in ('WALTHER','DRAGUNOV')
            if weapon:
                path='GUNS/MODELS_PV/'+actor+'_PV.ABC'
                skins=['GUNS/SKINS_PV/'+s+'_PV.DTX' for s in [actor,'CASUALHANDS']]
                clips=['idle_0','fire','reload']
            else:
                path='CHARS/MODELS/'+actor+'.ABC'
                skins=['CHARS/SKINS/'+actor+s+'.DTX' for s in ['', '_HEAD']]
                clips=['3stgd','3stwagd','stpn']
                if 'AGENT' in actor:
                    prefix='2' if actor.startswith('OVERCOAT') else '1'
                    clips=[prefix+s for s in ('stguai','strugd','stgufi')]
            src=rez.read(index[path])
            skeleton=Skeleton(src)
            bindings=[]
            blob=model.convert(src,bindings)
            nv,a,b=struct.unpack_from('<III',blob,8)
            if nv>4096 or a+b>8192 or nv!=len(bindings):raise ValueError(path)
            f.write(blob[8:8+12+24*nv+2*(a+b)])
            for name in skins:
                data=rez.read(index[name])
                f.write(struct.pack('<I',len(data)))
                f.write(data)
            if not weapon and skeleton.parents!=base.parents:raise ValueError(path)
            anim.write(struct.pack('<I',nv))
            for clip in clips:
                bank=skeleton if weapon else base
                times=bank.clips[clip][0]
                frames=bank.sample(clip,bindings)
                if not np.isfinite(frames).all():raise ValueError(clip)
                anim.write(struct.pack('<I',len(times)))
                anim.write(struct.pack('<%dI'%len(times),*times))
                anim.write(frames.astype('<f4').tobytes())
        # Bake the RightHand socket onto each hostile's matching keyframes.
        for actor,gun,prefix in [('OVERCOATAGENT_ACTION','DRAGUNOV','2'),('MOROCCANAGENT_ACTION','WALTHER','1')]:
            src=rez.read(index['CHARS/MODELS/'+actor+'.ABC'])
            start=src.index(b'RightHand',src.index(b'Sockets'))
            bone,=struct.unpack_from('<I',src,start-6)
            x,y,z,w,tx,ty,tz=struct.unpack_from('<7f',src,start+9)
            local=np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w),tx],
                            [2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w),ty],
                            [2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y),tz],
                            [0,0,0,1]],dtype='f4')
            blob=model.convert(rez.read(index['GUNS/MODELS_HH/'+gun+'_HH.ABC']))
            nv,a,b=struct.unpack_from('<III',blob,8)
            assert not b and nv<=4096 and a<=8192
            f.write(blob[8:8+12+24*nv+2*a])
            data=rez.read(index['GUNS/SKINS_HH/'+gun+'_HH.DTX'])
            f.write(struct.pack('<I',len(data))+data)
            points=np.ones((4,nv),dtype='f4')
            points[:3]=np.array(list(struct.iter_unpack('<3f12x',blob[20:20+24*nv]))).T
            anim.write(struct.pack('<I',nv))
            for clip in [prefix+s for s in ('stguai','strugd','stgufi')]:
                times=base.clips[clip][0]
                frames=base.matrices(clip)[bone]@local@points
                anim.write(struct.pack('<I',len(times)))
                anim.write(struct.pack('<%dI'%len(times),*times))
                anim.write(frames[:,:3].transpose(0,2,1).astype('<f4').tobytes())
    for weapon in ['P38','DRAGUNOV']:
        with wave.open(io.BytesIO(rez.read(index['GUNS/SND/'+weapon+'/FIRE.WAV']))) as w:
            assert (w.getframerate(),w.getnchannels(),w.getsampwidth())==(22050,1,2)
            (out/(weapon+'.pcm')).write_bytes(w.readframes(w.getnframes()))


def weapons(index):
    import re
    data=rez.read(index['ATTRIBUTES/WEAPONS.TXT']).decode('latin1')
    result=bytearray(b'EVT3')
    for gun in ('P38','Dragunov'):
        block=next(b for b in data.split('[') if re.search(r'(?m)^Name\s*=\s*"'+gun+'"',b))
        values=dict(re.findall(r'(?m)^(\w+)\s*=\s*([0-9.]+)',block))
        result.extend(struct.pack('<5i2f',*(int(values[k]) for k in
            ['MinPerturb','MaxPerturb','Range','ShotsPerClip','FireDelay']),
            float(values['FireRecoilPitch']),float(values['FireRecoilDecay'])))
    return result


def logic(index,out):
    from campaign import chapters
    for scene,level,_,_ in chapters(index):
        generic=scene>=4
        data=rez.read(index['WORLDS/'+level+'.DAT'])
        with (out/(level+'.evt')).open('wb') as f:
            guns=weapons(index)
            f.write(b'EVT5'+guns[4:] if generic else guns)
            for o in objects(data):
                tag=o['class']
                if generic and o.get('ClosedCommand'):
                    cmd=o['ClosedCommand'].encode('latin1')
                    f.write(struct.pack('<48s40s4fIIi3fIH',o['Name'].lower().encode('latin1'),
                        b'DoorClosed',*o['Pos'],0,1,1,0,0,0,0,2*int(bool(o.get('TriggerClose'))),len(cmd))+cmd)
                if not ((generic and tag in ('GameStartPoint','GadgetTarget','Intelligence','KeyPad','PickupItem')) or tag.startswith('AI_') or o.get('OpenedCommand') or tag in ('Trigger','Switch','CinematicTrigger','TeleportPoint','Spawner','AINode','ExitTrigger')):
                    continue
                name=o['Name'].lower()
                props=[]
                if generic and tag=='GameStartPoint' and o.get('TriggerMessage'):
                    props.append(o['TriggerMessage'].encode('latin1'))
                if tag.startswith("AI_") and o.get("DeathTriggerMessage"):
                    msg=o["DeathTriggerMessage"]
                    if msg.lower()=="trigger" and o.get("DeathTriggerTarget"):msg="msg "+o["DeathTriggerTarget"]+" trigger"
                    props.append(msg.encode("latin1"))
                for k,v in o.items():
                    if not v or not isinstance(v,str): continue
                    if generic and tag=='CinematicTrigger':
                        if k!='CleanUpTriggerMsg' or not o.get('CleanUpTriggerTarget'):continue
                        if v.strip().lower() in ('trigger','on','off','unlock','lock','remove'):
                            v=f"msg {o['CleanUpTriggerTarget']} ({v})"
                    elif k.startswith('MessageName'):
                        target=o.get('TargetName'+k[11:],'')
                        commands=('msg','delay','repeat','loop','abort')
                        if generic:commands+=('delayid','repeatid','loopid')
                        if v.lower().split(' ')[0] not in commands and not v.lower().startswith('rand'):
                            if not target: continue
                            v=f'msg {target} ({v})'
                    elif k not in ('CleanUpTriggerMsg','OnTriggerMessage','OpenedCommand','DefaultSpawn'):continue
                    props.append(v.encode('latin1'))
                f.write(struct.pack('<48s40s4fII',name.encode('latin1'),tag.encode('latin1'),*o['Pos'],o['Rotation'][1],int(o.get('ActivationCount',1)),len(props)))
                limit=int(o.get('NumberOfActivations',1)) if tag=='Trigger' else 0
                f.write(struct.pack('<i',limit))
                if generic:
                    bits=int(bool(o.get('Locked')))|2*int(bool(o.get('PlayerTriggerable')))|4*int(bool(o.get('Hidden')))
                    if tag=='CinematicTrigger':
                        for flag,key in enumerate(('StartOn','CanSkip','OneTimeOnly','CreateCamera'),3):
                            if o.get(key):bits|=1<<flag
                    f.write(struct.pack('<3fI',*o.get('Dims',(0,0,0)),bits))
                for v in props:
                    f.write(struct.pack('<H',len(v))+v)
        print(level,'event bytes',(out/(level+'.evt')).stat().st_size)


if __name__=='__main__':
    root,out=map(Path,sys.argv[1:3])
    idx=rez.assets(root)
    logic(idx,out)
    actors(idx,out)
    # Convert the PC HUD's black-keyed bitmap strips into a texture atlas.
    from PIL import Image
    from itertools import groupby
    def pcx(name):
        return Image.open(io.BytesIO(rez.read(idx[name+'.PCX']))).convert('RGB')
    font=pcx('INTERFACE/FONTS/MSGFONTFORE')
    widths=bytearray(128)
    atlas=Image.new("RGBA",(512,256),(255,255,255,0))
    def ink(x):
        return any(font.getpixel((x,y))!=(0,0,0) for y in range(font.height))
    glyphs=[list(g) for visible,g in groupby(range(font.width),ink) if visible]
    if len(glyphs)!=94:raise ValueError('Expected printable ASCII font strip')
    for code,columns in enumerate(glyphs,33):
        widths[code]=len(columns)
        for i,col in enumerate(columns):
            for y in range(font.height):
                atlas.putpixel((code%16*32+i,code//16*32+y),(255,255,255,font.getpixel((col,y))[0]))
    atlas.paste('white',(0,0,10,10))
    atlas.paste(pcx('STATBAR/ART/BAR_HEALTH'),(16,0))
    icon=pcx('INTERFACE/PHOTOS/AMMO/BULLET_DEF_SM')
    for y in range(icon.height):
        for x in range(icon.width):
            rgb=icon.getpixel((x,y))
            if rgb!=icon.getpixel((0,0)):atlas.putpixel((32+x,y),(*rgb,255))
    (out/'hud.bin').write_bytes(atlas.tobytes()+widths)

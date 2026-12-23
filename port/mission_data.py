"""Pack only local GOTY data. Run after prepare-data's manifest check."""
from pathlib import Path
import struct
import io
import wave
import sys
import model
import rez
from objects import objects


# These indices are shared by the guard and its RightHand socket.
COVER_CLIPS=('1stgucv','1stgucv-1stgucolnew','1stgucv-1stgucornew',
             '1stgucol-1stgucvnew','1stgucor-1stgucvnew',
             '1stguaicolnew','1stguaicornew','1stguficolnew','1stguficornew',
             '1crgd-1crguaiov','1crguaiov-1crgd','1crguaiov','1crgufiov')


def write_clip(anim,times,frames):
    if len(times)==1:
        # A static aiming pose has only the key at time zero.
        times=[0,1]
        frames=frames.repeat(2,axis=0)
    anim.write(struct.pack('<I',len(times)))
    anim.write(struct.pack('<%dI'%len(times),*times))
    anim.write(frames.astype('<f4').tobytes())


def actors(index, out):
    from poses import Skeleton
    import numpy as np
    base=Skeleton(rez.read(index['CHARS/MODELS/BASEMODEL.ABC']))
    # Transition lengths drive the actor movement on the server.
    for slot,ms in ((1,650),(2,700),(3,650),(4,700),(9,450),(10,450)):
        if base.clips[COVER_CLIPS[slot]][0][-1]!=ms:raise ValueError(COVER_CLIPS[slot])
    names=['OVERCOATAGENT_ACTION','UNITYCOUNCIL_ACTION','MALEBYSTANDER_CASUAL',
           'MOROCCANAGENT_ACTION','WALTHER','DRAGUNOV','FEMALEBYSTANDER_ACTION','MALEBYSTANDER_STYLE6','S&W','DELISLE','MALEBYSTANDER_STYLE4','UNITYAGENT_ACTION',
           'BARRET','COIN','DECAY','LIGHTER','CODEDEC','CODEDEC2','CAMERADIS','BUCKLEZIP','SPEARGUN','FROGMAN_ACTION']
    with (out/'cast.bin').open('wb') as f, (out/'poses.bin').open('wb') as anim:
        anim.write(b'ABCC')
        for actor in names:
            weapon=actor in ('WALTHER','DRAGUNOV','S&W','DELISLE','BARRET','COIN','DECAY','LIGHTER','CODEDEC','CODEDEC2','CAMERADIS','BUCKLEZIP','SPEARGUN')
            if weapon:
                path='GUNS/MODELS_PV/'+actor+'_PV.ABC'
                skins=['GUNS/SKINS_PV/'+s+'_PV.DTX' for s in ['CODEDEC' if actor=='CODEDEC2' else actor,'ACTIONHANDS' if actor=='DECAY' else 'CASUALHANDS']]
                clips=['idle_0','fire','reload']
                if actor in ('BARRET','LIGHTER'):clips=['idle_0','fire','altfire']
                if actor in ('COIN','DECAY','CODEDEC','CODEDEC2','CAMERADIS','BUCKLEZIP'):clips=['idle_0','fire','select']
            else:
                path='CHARS/MODELS/'+actor+'.ABC'
                skins=['CHARS/SKINS/'+actor+s+'.DTX' for s in ['', '_HEAD']]
                clips=['3stgd','3stwagd','stpn']
                if actor=='MALEBYSTANDER_STYLE4':clips[2]='dt'
                if 'AGENT' in actor or actor=='FROGMAN_ACTION':
                    prefix='2' if actor.startswith('OVERCOAT') else '1'
                    clips=[prefix+s for s in ('stguai','strugd','stgufi')]
            if actor in ('OVERCOATAGENT_ACTION','MOROCCANAGENT_ACTION','FROGMAN_ACTION'):clips.append('dt')
            if actor=='MOROCCANAGENT_ACTION':clips.extend(('1crguai',*COVER_CLIPS))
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
                write_clip(anim,times,frames)
        # Bake the RightHand socket onto each hostile's matching keyframes.
        for actor,gun,prefix in [('OVERCOATAGENT_ACTION','DRAGUNOV','2'),('MOROCCANAGENT_ACTION','WALTHER','1'),('FROGMAN_ACTION','SPEARGUN','1')]:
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
            held=[prefix+s for s in ('stguai','strugd','stgufi')]
            if gun=='WALTHER':held.extend(('1crguai',*COVER_CLIPS))
            for clip in held:
                times=base.clips[clip][0]
                frames=base.matrices(clip)[bone]@local@points
                write_clip(anim,times,frames[:,:3].transpose(0,2,1))
        spear=model.convert(rez.read(index['GUNS/PROJECTILES/MODELS/SPEAR.ABC']))
        nv,a,b=struct.unpack_from('<III',spear,8)
        f.write(spear[8:8+12+24*nv+2*(a+b)])
        skin=rez.read(index['GUNS/PROJECTILES/SKINS/SPEAR.DTX'])
        f.write(struct.pack('<I',len(skin))+skin)
    sounds={name:name+'/FIRE' for name in ['P38','DRAGUNOV','S&W','DELISLE','SUNGLASSES','LIGHTER','SPEARGUN']}
    sounds.update(ZIPFIRE='ZIPCORD/FIRE',ZIPMISS='ZIPCORD/NOTARGET',ZIPLOOP='ZIPCORD/ZIPCORD')
    sounds.update(CAMERADIS='CAM_DIS/ACTIVATE',WELDER='LIGHTER/ALTFIRE',CODEDEC='CODE_DEC/ACTIVATE')
    for weapon,sample in sounds.items():
        with wave.open(io.BytesIO(rez.read(index['GUNS/SND/'+sample+'.WAV']))) as w:
            assert (w.getframerate(),w.getnchannels(),w.getsampwidth())==(22050,1,2)
            (out/(weapon+'.pcm')).write_bytes(w.readframes(w.getnframes()))


def weapons(index,generic=False):
    import re
    data=rez.read(index['ATTRIBUTES/WEAPONS.TXT']).decode('latin1')
    result=bytearray(b'EVT3')
    integrated=set()
    for mod in re.split(r'(?m)^\[Mod\d+\]',data)[1:]:
        mod=mod.split('[')[0]
        if re.search(r'(?m)^Integrated\s*=\s*1',mod) and re.search(r'(?im)^Socket\s*=\s*"Silencer"',mod):
            integrated.add(re.search(r'(?m)^Name\s*=\s*"([^"]+)"',mod)[1].lower())
    noise=bytearray()
    for gun in (('P38','Dragunov','Revolver','Delisle','SpearGun') if generic else ('P38','Dragunov')):
        block=next(b for b in data.split('[') if re.search(r'(?m)^Name\s*=\s*"'+gun+'"',b))
        values=dict(re.findall(r'(?m)^(\w+)\s*=\s*([0-9.]+)',block))
        result.extend(struct.pack('<5i2f',*(int(values[k]) for k in
            ['MinPerturb','MaxPerturb','Range','ShotsPerClip','FireDelay']),
            float(values['FireRecoilPitch']),float(values['FireRecoilDecay'])))
        mods=re.findall(r'(?m)^ModName\d+\s*=\s*"([^"]+)"',block)
        noise.extend(struct.pack('<fB',float(values['AIFireSndRadius']),any(m.lower() in integrated for m in mods)))
    if generic:result.extend(noise)
    return result


def write_target(f,track,placed):
    name=track['ObjectName'].lower()
    target=next(o for o in placed if o['Name'].lower()==name)
    prefix=track['BaseKeyName'].lower()
    keys=sorted((o for o in placed if o['class']=='Key' and o['Name'].lower().startswith(prefix)),
                key=lambda o:int(o['Name'][len(prefix):]))
    # The four range targets have only translations. The first key is the
    # track origin, offset from the world model pivot.
    if len(keys)<2 or any(any(k['Rotation']) for k in keys):raise ValueError(name)
    # GOTY misses the closing parenthesis of the outer Fade command on
    # all four targets. Otherwise the parser swallows the stop unlock.
    damage=target['DamageTriggerMessage']
    first,sep,rest=damage.partition(';')
    if first.count('(')==first.count(')')+1 and 'Fade Color' in first:first+=')'
    damage=(first+sep+rest).encode('latin1')
    f.write(struct.pack('<48s40s4fIIi3fI',track['Name'].lower().encode(),b'RangeTrack',
                        *track['Pos'],0,1,1,0,0,0,0,0))
    f.write(struct.pack('<48sI',name.encode(),len(keys)))
    for k in keys:
        command=k.get('MessageName','').encode('latin1')
        delta=[a-b for a,b in zip(k['Pos'],keys[0]['Pos'])]
        f.write(struct.pack('<4fH',*delta,k.get('TimeStamp',0),len(command))+command)
    f.write(struct.pack('<H',len(damage))+damage)


def logic(index,out):
    from campaign import chapters
    import dialogue,intelligence,placement,re,keyframes,devices
    attributes=rez.read(index['ATTRIBUTES/AIBUTES.TXT']).decode('latin1')
    near=float(re.search(r'(?m)^NoFOVDistance\s*=\s*([\d.]+)',attributes)[1])
    death_delay=float(re.search(r'(?im)^SeeAllyDeathReactionDelay\s*=\s*([0-9.]+)',attributes)[1])
    fire_delay=float(re.search(r'(?im)^HearEnemyWeaponFireReactionDelay\s*=\s*([0-9.]+)',attributes)[1])
    # The five GOTY brains share the same cover and vantage intervals.
    intervals=[]
    for field in ('CoverCoverTime','CoverCoverTimeRandom','CoverUncoverTime',
                  'CoverUncoverTimeRandom','VantageAttackTime','VantageAttackTimeRandom',
                  'CoverReactionTime'):
        values=set(map(float,re.findall(r'(?im)^AttackFrom'+field+r'\s*=\s*([\d.]+)',attributes)))
        if len(values)!=1:raise ValueError(field)
        intervals.append(values.pop())
    hearing={}
    death_sight={}
    sight={}
    for section in re.split(r'(?m)^\[AttributeTemplate\d+\]',attributes)[1:]:
        fields=dict(re.findall(r'(?im)^(Name|SeeEnemyDistance|CanSeeEnemy|SeeAllyDeathDistance|CanSeeAllyDeath|HearEnemyWeaponFireDistance|CanHearEnemyWeaponFire)\s*=\s*"?([\w.]+)',section.split('[')[0]))
        if "SeeEnemyDistance" not in fields:continue
        if 'HearEnemyWeaponFireDistance' in fields:
            hearing[fields['Name'].lower()]=(float(fields['HearEnemyWeaponFireDistance']),fields['CanHearEnemyWeaponFire'].lower()=='true')
        if 'SeeAllyDeathDistance' in fields:
            death_sight[fields['Name'].lower()]=(float(fields['SeeAllyDeathDistance']),fields['CanSeeAllyDeath'].lower()=='true')
        sight[fields['Name'].lower()]=(float(fields['SeeEnemyDistance']),fields['CanSeeEnemy'].lower()=='true')
    intel=intelligence.definitions(index)
    hook=placement.user_dims(rez.read(index['PROPS/MODELS/ZIPHOOK.ABC']))
    server=rez.read(index['ATTRIBUTES/SERVERBUTES.TXT']).decode('latin1')
    speed=float(re.search(r'(?im)^ZipCordSpeed\s*=\s*([0-9.]+)',server)[1])
    loadouts={}
    missions=rez.read(index['ATTRIBUTES/MISSIONS.TXT']).decode('latin1')
    for block in re.split(r'(?im)^\[Mission\d+\]',missions)[1:]:
        block=block.split('[')[0]
        def mask(field,names):
            rows=re.findall(r'(?im)^(?:Required|Default)'+field+r'\s*=\s*"([^"]*)"',block)
            items={item.strip().lower() for row in rows for item in row.split(',')}
            return sum(1<<j for j,name in enumerate(names) if name in items)
        arms=mask('Weapons',('p38','dragunov','revolver','delisle','speargun'))
        arms|=mask('Gear',('scuba gear',))<<5
        tools=mask('Gadgets',('barrette','coin','decay powder','barrettepoison','sunglasses','lighter','welder','code breaker'))
        if mask('Ammo',('welder',)):tools|=64
        for name in re.findall(r'(?im)^Level\d+\s*=.*?([MT]\d\dS\d\d)',block):
            loadouts[name.upper()]=(arms,tools,5*mask('Gadgets',('camera disabler',)),mask('Gadgets',('zipcord',)))
    captions=dialogue.subtitles()
    for scene,level,_,_ in chapters(index):
        generic=scene>=4
        data=rez.read(index['WORLDS/'+level+'.DAT'])
        with (out/(level+'.evt')).open('wb') as f:
            guns=weapons(index,generic)
            f.write(b'EVTM'+guns[4:]+bytes(loadouts[level]) if generic else guns)
            placed=list(objects(data))
            if generic:
                ai_doors=[o['Name'].lower().encode('latin1') for o in placed
                          if o['class'] in ('HingedDoor','RotatingDoor','Door') and o.get('AITriggerable')]
                f.write(struct.pack('<H',len(ai_doors)))
                for name in ai_doors:
                    f.write(struct.pack('<H',len(name))+name)
            if generic and level!='T01S03':
                for track,model_obj,seq in keyframes.tracks(placed):
                    keyframes.write(f,track,model_obj,seq)
            slots=intelligence.slots(level,placed) if generic else {}
            device_slots=devices.slots(level,placed,slots)
            floor=placement.Floor(index,out/(level+'.col')) if slots or device_slots else None
            for o in placed:
                if level=='T01S03' and o['class']=='KeyFramer':
                    write_target(f,o,placed)
                tag=o['class']
                if devices.tool(o) in ('SCUBA','SPEARS'):
                    tag='WeaponItem'
                if level=='T01S03' and tag=='Prop' and o['Name']=='Dummy1':
                    cmd=o['DeathTriggerMessage'].encode('latin1')
                    f.write(struct.pack('<48s40s4fIIi3fIH',b'dummy1',b'PoisonDummy',*o['Pos'],0,
                             int(o['HitPoints']),1,0,0,0,0,0,len(cmd))+cmd)
                    continue
                if generic and tag=='EventCounter':
                    f.write(struct.pack('<48s40s4fIIi3fI',o['Name'].lower().encode('latin1'),
                        b'EventCounter',*o['Pos'],0,1,0,0,0,0,0,int(bool(o.get('Locked')))))
                    f.write(struct.pack('<i',int(o['StartingValue'])))
                    for j in range(1,6):
                        key=f'Event{j}'
                        f.write(struct.pack('<i',int(o[key+'Value'])))
                        for direction in ('Inc','Dec'):
                            cmd=o[key+direction+'ToValCmd'].encode('latin1')
                            f.write(struct.pack('<H',len(cmd))+cmd)
                    continue
                if generic and o.get('ClosedCommand'):
                    cmd=o['ClosedCommand'].encode('latin1')
                    f.write(struct.pack('<48s40s4fIIi3fIH',o['Name'].lower().encode('latin1'),
                        b'DoorClosed',*o['Pos'],0,1,1,0,0,0,0,2*int(bool(o.get('TriggerClose'))),len(cmd))+cmd)
                if not ((generic and tag in ('Alarm','ZipHook','SecurityCamera','Group','AIGroup','GameStartPoint','GadgetTarget','Intelligence','KeyPad','PickupItem','WeaponItem','Lock')) or tag.startswith('AI_') or o.get('OpenedCommand') or tag in ('Trigger','Switch','CinematicTrigger','TeleportPoint','Spawner','AINode','ExitTrigger')):
                    continue
                name=o['Name'].lower()
                props=[]
                if generic and tag in ('Group','AIGroup'):
                    prefix='Member' if tag=='AIGroup' else 'Object'
                    props=[v.lower().encode('latin1') for k,v in o.items() if k.startswith(prefix) and k[len(prefix):].isdigit() and v]
                if generic and tag=='Alarm':
                    msg=o['ActivateMessage'].strip()
                    if msg.lower()=='trigger':msg='msg '+o['ActivateTarget']+' trigger'
                    if msg:props.append(msg.encode('latin1'))
                if generic and tag=='SecurityCamera':
                    msg=o['SpotMessage'].strip()
                    if msg.lower()=='trigger' and o['SpotTarget']:
                        msg='msg '+o['SpotTarget']+' trigger'
                    if msg:props.append(msg.encode('latin1'))
                if generic and tag=='Intelligence':
                    if o['Visible'] and o['Type']!='Dims Only':
                        model_name=intel[o['Type']]['Filename'].upper().replace(chr(92),'/')
                        o['Pos']=floor.position(o,model_name)
                    info=int(o['InfoId']) or intel[o['Type']]['default']
                    text=captions.get(info,'') if o['ShowPopup'] else ''
                    props.append(text.encode('latin1'))
                    if o.get('PickedUpCommand'):props.append(o['PickedUpCommand'].encode('latin1'))
                if generic and tag=='KeyPad' and o['DisabledCmd']:
                    props.append(o['DisabledCmd'].encode('latin1'))
                if generic and tag=='WeaponItem':
                    if devices.tool(o):
                        o['Pos']=floor.position(o,devices.handheld(devices.tool(o))['Filename'])
                    item=o.get('WeaponType','').lower()
                    if devices.tool(o)=='SCUBA':item='scuba gear'
                    if devices.tool(o)=='SPEARS':
                        count=sum(int(o['AmmoCount'+str(j)]) for j in range(1,11) if o.get('AmmoType'+str(j))=='Spear')
                        item='spears '+str(count)
                    if item=='speargun':item+=' '+str(int(o['AmmoAmount']))
                    props.append(item.encode('latin1'))
                    if o.get('PickupTriggerMessage'):props.append(o['PickupTriggerMessage'].encode('latin1'))
                if generic and tag=='Lock' and o.get('UnlockCommand'):
                    props.append(o['UnlockCommand'].encode('latin1'))
                if generic and tag=='AINode' and o.get('TrainingFailureCmd'):
                    props.append(o['TrainingFailureCmd'].encode('latin1'))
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
                            # ProcessMsg parses the recipient list a second time.
                            # A DAT TargetName is a single literal object name.
                            if generic and ' ' in target:target=f'(({target}))'
                            # A raw trigger message is already addressed. Each
                            # statement must reach the same object. ConParse
                            # treats ';' as a separator even inside parentheses.
                            v=';'.join(f'msg {target} ({part.strip()})'
                                       for part in v.split(';') if part.strip())
                    elif k not in ('CleanUpTriggerMsg','OnTriggerMessage','OpenedCommand','DefaultSpawn'):continue
                    props.append(v.encode('latin1'))
                f.write(struct.pack('<48s40s4fII',name.encode('latin1'),tag.encode('latin1'),*o['Pos'],o['Rotation'][1],int(o.get('UnlockHitPts',1) if generic and tag=='Lock' else o.get('ActivationCount',1)),len(props)))
                limit=int(o.get('NumberOfActivations',1)) if tag=='Trigger' else 0
                f.write(struct.pack('<i',limit))
                if generic:
                    bits=int(bool(o.get('Locked')))|2*int(bool(o.get('PlayerTriggerable')))|4*int(bool(o.get('Hidden')))
                    if tag.startswith('AI_BAD_'):
                        reaction=o.get('ISE','').lower()
                        if reaction.startswith('attack from cover'):bits|=512
                        if reaction.startswith('attack from vantage'):bits|=1024
                    if tag=='TeleportPoint' and o.get('MoveToFloor',True):bits|=8
                    if tag.startswith('AI_BAD_') and o.get('IHEDisturbance')=='Investigate and return':
                        bits|=128
                    if level=='T01S03' and tag.startswith('AI_BAD_'):
                        for bit,key in enumerate(('ISE','IHEFootstep','ISEFlashlight','IHEWeaponImpact'),3):
                            if o.get(key)=='Training failure':bits|=1<<bit
                        if 'senses 0' in o.get('Initial','').lower() or 'senses false' in o.get('Initial','').lower():bits|=256
                    if tag=='CinematicTrigger':
                        for flag,key in enumerate(('StartOn','CanSkip','OneTimeOnly','CreateCamera'),3):
                            if o.get(key):bits|=1<<flag
                    f.write(struct.pack('<3fI',*o.get('Dims',(0,0,0)),bits))
                    if tag=='Alarm':
                        f.write(bytes([o['PlayerUsable']]))
                    if tag in ('Trigger','ExitTrigger'):
                        f.write(struct.pack('<4fB',*(o.get(k,0) for k in
                            ('SendDelay','TriggerDelay','MinTriggerTime','MaxTriggerTime')),bool(o.get('TimedTrigger'))))
                    if tag=='AINode':
                        keyframes.text(f,o.get('UseObject','').lower())
                        modes=(o.get('Duck'),o.get('BlindFire'),o.get('1WayStep') or o.get('1WayRoll'),
                               o.get('2WayStep') or o.get('2WayRoll'),o.get('Vantage'))
                        flags=sum(1<<j for j,enabled in enumerate(modes) if enabled)
                        f.write(bytes([flags]))
                        if flags:
                            for kind in ('Cover','Vantage'):
                                f.write(struct.pack('<3fB',o[kind+'Radius'],o[kind+'ThreatRadius'],
                                    o[kind+'Fov'],o['Ignore'+kind+'Dir']))
                                keyframes.text(f,o[kind+'ThreatRadiusReaction'].strip().lower())
                                keyframes.text(f,o[kind+'DamageCmd'].strip().lower())
                            # Designers roll a node by 180 degrees to step left.
                            f.write(struct.pack('<2f',o['Rotation'][0],o['Rotation'][2]))
                            f.write(struct.pack('<8f',o['CoverTimeout'],*intervals))
                            keyframes.text(f,o['CoverTimeoutCmd'].strip().lower())
                    if tag=='ZipHook':
                        f.write(struct.pack('<4f',*(d*scale for d,scale in zip(hook,o['Scale'])),speed))
                    if tag=='SecurityCamera':
                        f.write(struct.pack('<8f',o['Rotation'][0],o['FOV'],o['VisualRange'],o['Yaw1'],
                                            o['Yaw2'],o['YawTime'],o['Yaw1PauseTime'],o['Yaw2PauseTime']))
                        if o['Armor'] or o['HitPoints']!=1:raise ValueError(o['Name'])
                        f.write(bytes([o['CanDamage'] and not o['NeverDestroy']]))
                        for event in ('Damage','Death'):
                            cmd=o[event+'TriggerMessage'].strip()
                            if cmd.lower()=='trigger':cmd='msg '+o[event+'TriggerTarget']+' trigger'
                            keyframes.text(f,cmd)
                    if tag in ('Lock','KeyPad','WeaponItem'):
                        f.write(struct.pack('<B',device_slots.get(id(o),255)))
                    if tag=='Lock':
                        ammo=27 if o['Weldable'] else 22 if o['Lightable'] else 28
                        f.write(struct.pack('<BBff',ammo,o['RemoveWhenUnlocked'],o['MinUnlockHitPts'],o['MaxUnlockHitPts']))
                    if tag=='KeyPad':
                        f.write(struct.pack('<Bff',bool(o.get('SpaceCodeBreaker')),o['MinPickTime'],o['MaxPickTime']))
                    if tag=='Switch':
                        keyframes.text(f,o.get('OffTriggerMessage',''))
                    if tag=='Intelligence':
                        f.write(struct.pack('<4B3f',slots[id(o)],o['PhotoOnly'],o['StartHidden'],
                                            o['Visible'],*o['Scale']))
                    if tag.startswith('AI_'):
                        distance,enabled=sight.get(tag.lower(),(1500,True))
                        distance=float(o.get('SeeEnemyDistance') or distance)
                        if o.get('CanSeeEnemy','')!='':enabled=o['CanSeeEnemy'].lower() not in ('0','false')
                        switches=re.findall(r'(?i)\bsenses\s+(true|false|1|0)\b',o.get('Initial',''))
                        active=not switches or switches[-1].lower() in ('true','1')
                        f.write(struct.pack('<ffBB',distance,near,enabled,active))
                        if tag.startswith('AI_BAD_'):
                            reach,can=death_sight.get(tag.lower(),(500,True))
                            reach=float(o.get('SeeAllyDeathDistance') or reach)
                            if o.get('CanSeeAllyDeath'):can=o['CanSeeAllyDeath'].lower() not in ('0','false')
                            f.write(struct.pack('<ff',reach if can else 0,death_delay))
                            for key in ('ISADeath1st','ISADeath','GSADeath1st','GSADeath'):
                                keyframes.text(f,o.get(key,'Nothing').lower())
                            radius,enabled=hearing.get(tag.lower(),(200,True))
                            radius=float(o.get('HearEnemyWeaponFireDistance') or radius)
                            if o.get('CanHearEnemyWeaponFire'):enabled=o['CanHearEnemyWeaponFire'].lower() not in ('0','false')
                            f.write(struct.pack('<ffB',radius,fire_delay,enabled))
                            for key in ('IHEWeaponFire1st','IHEWeaponFire','GHEWeaponFire1st','GHEWeaponFire'):
                                keyframes.text(f,o.get(key,'Nothing').lower())
                        patrol=next((cmd.strip().lower() for cmd in reversed(o.get('Initial','').split(';'))
                                     if cmd.strip().lower().startswith('patrol ')),'').encode('latin1')
                        f.write(struct.pack('<H',len(patrol))+patrol)
                        f.write(struct.pack('<B',bool(o.get('PreserveActiveCmds'))))
                        for key in ('ActivateOn','ActivateOff'):
                            command=o.get(key,'').encode('latin1')
                            f.write(struct.pack('<H',len(command))+command)
                    if tag=='CinematicTrigger':
                        dialogue.write(f,o,out,captions)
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

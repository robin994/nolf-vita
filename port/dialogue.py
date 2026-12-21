"""Convert GOTY spoken lines and retain the original per-line script hooks."""
from pathlib import Path
import concurrent.futures
import re
import subprocess
import sys
import rez
from objects import objects
from campaign import chapters

def lines(o):
    for n in range(1,21):
        raw=o.get('Dialogue'+str(n),'').strip()
        if not raw:break
        yield str(n),int(raw) if raw.isdigit() else 0

def subtitles():
    rc=Path(__file__).resolve().parents[1]/'upstream/nolf/src/game/ClientRes/ClientRes.rc'
    names=dict(re.findall(r'(?m)^#define\s+(IDS_\w+)\s+(\d+)\s*$',rc.with_suffix('.h').read_text(encoding='latin1')))
    return {int(names[key]):' '.join(text.replace('""','"').split()) for key,text in
            re.findall(r'(?m)^\s*(IDS_\w+)\s+"(.*)"',rc.read_text(encoding='latin1')) if key in names}

def choices(o,n):
    if not o.get('Decisions'+n):return
    cols=[o[key+n].split(';') for key in ('Decisions','RepliesTriggerTarget','RepliesTriggerMsg','Replies')]
    if len(set(map(len,cols)))!=1 or len(cols[0])>8:raise ValueError(o['Name'])
    for choice,target,msg,reply in zip(*cols):
        if not choice.isdigit() or not target or msg.lower() not in ('trigger','on'):
            raise ValueError((o['Name'],choice,target,msg))
        reply_id=0 if reply.lower()=='none' else int(reply.split()[1])
        yield int(choice),reply_id,f'msg {target} {msg.lower()}'

def convert(index,out,only_missing=False):
    ids=set()
    for scene,level,_,_ in chapters(index):
        if scene<4:continue
        for o in objects(rez.read(index['WORLDS/'+level+'.DAT'])):
            if o['class']!='CinematicTrigger':continue
            for n,i in lines(o):
                if i:ids.add(i)
                for choice,reply,_ in choices(o,n):
                    for voice in (choice,reply):
                        if voice and f'VOICE/{voice}.WAV' in index:ids.add(voice)
    out.mkdir(exist_ok=True,parents=True)
    def decode(i):
        key=f'VOICE/{i}.WAV'
        if key not in index:return 0
        if only_missing and (out/f'{i}.pcm').exists():return 1
        data=rez.read(index[key])
        pcm=subprocess.run(['ffmpeg','-v','error','-i','pipe:0','-ac','1','-ar','22050','-f','s16le','pipe:1'],
                           input=data,stdout=subprocess.PIPE,check=True).stdout
        if not pcm:raise ValueError(key)
        (out/f'{i}.pcm').write_bytes(pcm)
        return 1
    with concurrent.futures.ThreadPoolExecutor(5) as pool:
        print(sum(pool.map(decode,sorted(ids))),'voices for',len(ids),'dialogue IDs')

if __name__=='__main__':
    convert(rez.assets(Path(sys.argv[1])),Path(sys.argv[2])/'voice')

def write(f,o,out,captions):
    import struct
    def string(value):
        data=value.encode('latin1',errors='replace')
        if len(data)>2048:raise ValueError(o['Name'])
        f.write(struct.pack('<H',len(data))+data)
    def command(prefix,n):
        target=o.get(prefix+'Target'+n)
        msg=o.get(prefix+'Msg'+n,'').strip()
        if not target or not msg:return ''
        if msg.lower() in ('trigger','on','off','lock','unlock','remove'):return f'msg {target} ({msg})'
        return msg
    rows=list(lines(o))
    f.write(struct.pack('<I',len(rows)))
    string(command('DialogueDoneTrigger',''))
    for n,i in rows:
        path=out/'voice'/f'{i}.pcm'
        text=captions.get(i,'')
        duration=path.stat().st_size/44100 if path.exists() else max(1.0,len(text)/15)
        f.write(struct.pack('<Iff',i,o.get('Delay'+n,0),duration))
        string(text)
        # DialogueStartTrigger fires once, StartDialogueTriggerN once per line.
        start=command('StartDialogueTrigger',n)
        if n=='1':
            start=';'.join(c.rstrip(';') for c in (command('DialogueStartTrigger',''),start) if c)
        string(start)
        options=list(choices(o,n))
        f.write(struct.pack('<I',len(options)))
        for choice,reply,action in options:
            string(captions[choice])
            string(action)
            for voice in (choice,reply):
                path=out/'voice'/f'{voice}.pcm'
                if voice and path.exists():
                    f.write(struct.pack('<If',voice,path.stat().st_size/44100))
                    string(captions[voice])
                else:f.write(struct.pack('<I',0))

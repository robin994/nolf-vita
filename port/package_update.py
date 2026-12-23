"""Build and validate the private GOTY update after prepare-data and release."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
import re
import tempfile

root=Path(__file__).resolve().parents[1]
out=root/'build/release'
data=root/'build/data/NOLF10001'
vpk=out/'NOLF10001.vpk'
archive=out/'NOLF-Vita-00.26-update.zip'


def contents():
    levels=re.findall(r'"([MT]\d\dS\d\d)"',(root/'port/levels.inc').read_text())
    if len(set(levels))!=61:raise ValueError('Incomplete scene list')
    with ZipFile(vpk) as pkg:
        if pkg.read('eboot.bin')!=(out/'eboot.bin').read_bytes() or pkg.testzip():
            raise ValueError('VPK does not match release')
        if b'00.26\0' not in pkg.read('sce_sys/param.sfo'):raise ValueError('Wrong VPK version')
    yield vpk,vpk.name
    files=['SPEARGUN.pcm','ZIPFIRE.pcm','ZIPMISS.pcm','ZIPLOOP.pcm','CAMERADIS.pcm','LIGHTER.pcm','WELDER.pcm','CODEDEC.pcm','SUNGLASSES.pcm','cast.bin','poses.bin','P38.pcm','DRAGUNOV.pcm','S&W.pcm','DELISLE.pcm']
    with (data/'poses.bin').open('rb') as f:
        if f.read(4)!=b'ABCC':raise ValueError('Regenerate poses')
    for level in levels:
        if not level.startswith('M01'):files.extend([level+'.lit',level+'.col'])
        name=level+'.evt'
        with (data/name).open('rb') as f:
            if f.read(4)!=(b'EVT3' if level.startswith('M01') else b'EVTM'):
                raise ValueError(name)
        files.append(name)
    voices=sorted(p for p in (data/'voice').glob('*.pcm') if p.stem.isdecimal())
    if len(voices)!=2824:raise ValueError('Unexpected GOTY voice set')
    for p in [data/name for name in files]+voices:
        if not p.stat().st_size or (p.suffix=='.pcm' and p.stat().st_size%2):
            raise ValueError(p)
        yield p,p.relative_to(root/'build').as_posix()


def main():
    entries=list(contents())
    with tempfile.TemporaryDirectory(dir=out) as folder:
        tmp=Path(folder)/archive.name
        with ZipFile(tmp,'w',ZIP_DEFLATED,compresslevel=1) as package:
            for path,name in entries:package.write(path,name)
        with ZipFile(tmp) as package:
            if package.namelist()!=[name for _,name in entries]:raise ValueError('Wrong archive structure')
            for path,name in entries:
                if package.read(name)!=path.read_bytes():raise ValueError(name)
        tmp.replace(archive)
    print(archive,len(entries),'files',archive.stat().st_size,'bytes')


if __name__=='__main__':main()

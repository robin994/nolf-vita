"""Check an installed GOTY Europe data directory without modifying it."""
from pathlib import Path
import hashlib
import sys

if len(sys.argv)!=2:
    sys.exit("Usage: python3 port/check_data.py DIRECTORY")
root=Path(sys.argv[1])
files={f.name.casefold(): f for f in root.iterdir() if f.is_file()}
failed=False
manifest=Path("upstream/nolf/build/retail-files.txt")
for line in manifest.read_text().splitlines():
    fields=line.split("\t")
    if fields[0]!="F" or not fields[1].lower().endswith(".rez"):
        continue
    name,size,sha=fields[1:4]
    file=files.get(name.casefold())
    if not file:
        result="missing"
    elif file.stat().st_size!=int(size):
        result="different size"
    else:
        digest=hashlib.sha256()
        with file.open("rb") as stream:
            for chunk in iter(lambda: stream.read(1024*1024),b""):
                digest.update(chunk)
        result="OK" if digest.hexdigest()==sha else "different SHA256"
    print(name,result)
    failed |= result!="OK"
sys.exit(int(failed))

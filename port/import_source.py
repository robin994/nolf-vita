"""Install the pinned source archive in the ignored upstream directory."""
import hashlib
from pathlib import Path
import sys
import stat
import os
import tempfile
import zipfile

archive=Path(sys.argv[1]) if len(sys.argv)>1 else Path.home()/"Downloads/nolfsrc-f5bdcc130c4bbd71ef9f4ad184f5e697b41b14bb.zip"
target=Path("upstream/nolf")
if hashlib.sha256(archive.read_bytes()).hexdigest()!="e2f06533a9a5886218997b7ac07909f72919463d161d0aefa0c5393873e6a156":
    sys.exit("Expected original f5bdcc1 zipball")
target.parent.mkdir(exist_ok=True)
with zipfile.ZipFile(archive) as z:
    if target.exists():
        for item in z.infolist():
            if item.is_dir():
                continue
            path=target / item.filename.split("/",1)[1]
            if stat.S_ISLNK(item.external_attr >> 16) and path.is_symlink() and os.readlink(path)==z.read(item).decode():
                continue
            if not path.is_file() or path.read_bytes()!=z.read(item):
                sys.exit(f"Upstream differs at {path}, refusing to overwrite")
    else:
        with tempfile.TemporaryDirectory(dir=target.parent) as tmp:
            z.extractall(tmp)
            for item in z.infolist():
                if stat.S_ISLNK(item.external_attr >> 16):
                    link=Path(tmp)/item.filename
                    link.unlink()
                    link.symlink_to(z.read(item).decode())
            (Path(tmp)/"nolffan-nolfsrc-f5bdcc1").rename(target)
print("Verified nolfsrc f5bdcc1")

#!/usr/bin/env python3
"""relink_kit.py VPK VITAGL_SRC USCITA: il kit per ricollegare il programma con altre librerie LGPL (tools/relink).
Oggetti senza simboli di debug; la riga di collegamento è quella di vpk.sh. L'eboot del VPK viene sostituito con
quello collegato dal kit: l'ordine dei ponti ARM/Thumb del linker cambia con i nomi dei file, il codice no."""
import hashlib, json, re, shutil, subprocess, sys, tempfile, zipfile
from pathlib import Path
N = Path(__file__).resolve().parent.parent; B = N.parent / "build/native"; SDK = Path(subprocess.check_output("dirname $(dirname $(which arm-vita-eabi-gcc))", shell=True, text=True).strip()) / "arm-vita-eabi/lib"
vpk, src, out = map(Path, sys.argv[1:]); out.mkdir(parents=True); (out / "objects").mkdir(); (out / "libs").mkdir()
def segments(p):
    import struct
    d = p.read_bytes(); o = struct.unpack_from("<I", d, 28)[0]; s, c = struct.unpack_from("<HH", d, 42); r = []
    for i in range(c):
        k, a, v, _, l, m, f, g = struct.unpack_from("<8I", d, o + i * s); r.append([k, v, l, m, f, g, hashlib.sha256(d[a:a + l]).hexdigest()])
    return r
t = (N / "tools/vpk.sh").read_text(); W = []
for m in re.finditer(r"for f in ([\w ]+); do W\+=(\S+); done", t, re.M): W += [m[2].replace("$f", f) for f in m[1].split()]
W += re.search(r"^W\+=\((.*)\)$", t, re.M)[1].split()
libs = re.findall(r"-l[\w+]+", t[t.index("-lvitaGL"):t.index("arm-vita-eabi-size")])
KEEP = {"vitaGL", "vitashark", "SceShaccCgExt", "mpg123", "pthread", "mathneon", "z"}
objs = [*sorted((B / "platform").glob("*.o")), *sorted((B / "render").glob("*.o")), *(B / "link" / f"{x}.o" for x in ("engine", "object", "cshell"))]
line = ["-Wl,-q", "-Wl,--gc-sections", *W, "-Wl,--wrap=gpu_alloc_mapped_aligned_for_gpu"]
for o in objs:
    n = o.parent.name + "_" + o.name; subprocess.run(["arm-vita-eabi-objcopy", "--strip-debug", "--strip-unneeded", "-w", "-K", "$a*", "-K", "$t*", "-K", "$d*", o, out / "objects" / n], check=True); line.append("objects/" + n)
for l in libs:
    n = l[2:]
    if n in KEEP: shutil.copy(SDK / f"lib{n}.a", out / "libs"); line.append(f"@lib/lib{n}.a")
    else: line.append(l)
with tempfile.TemporaryDirectory() as t:
    t = Path(t); e = t / "nolf.elf"
    subprocess.run(["arm-vita-eabi-g++", *[str((out / "libs" / x[5:]).resolve()) if x.startswith("@lib/") else x for x in line], "-o", e], cwd=out, check=True, stderr=subprocess.DEVNULL)
    subprocess.run(["vita-elf-create", e, t / "nolf.velf"], check=True, stdout=subprocess.DEVNULL); subprocess.run(["vita-make-fself", "-c", t / "nolf.velf", t / "eboot.bin"], check=True)
    seg = segments(t / "nolf.velf"); own = segments(B / "vpk/nolf.velf")
    if [x[:6] for x in seg] != [x[:6] for x in own] or seg[1] != own[1]: sys.exit("il kit non riproduce il programma")
    with zipfile.ZipFile(vpk) as a, zipfile.ZipFile(t / "x.vpk", "w") as b:
        for x in a.infolist(): b.writestr(x, (t / "eboot.bin").read_bytes() if x.filename == "eboot.bin" else a.read(x))
    shutil.copy(t / "x.vpk", vpk)
(out / "kit.json").write_text(json.dumps({"vpk": vpk.name, "vpk_sha256": hashlib.sha256(vpk.read_bytes()).hexdigest(), "link": line, "segments": seg}, indent=1))
shutil.copy(N / "tools/relink/relink.py", out); shutil.copytree(src, out / "vitaGL", ignore=shutil.ignore_patterns(".git*", "*.o", "*.a", "*.d", "samples"))

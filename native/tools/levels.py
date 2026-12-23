#!/usr/bin/env python3
"""Prova i livelli nell'emulatore, N alla volta, ognuno in un clone del profilo.
  levels.py [-j N] [-t SECONDI] LIVELLO...   (senza livelli: tutti quelli del gioco singolo)
Riporta crash, funzioni mancanti, fotogrammi e vertici; i registri in build/levels/."""
import concurrent.futures as cf, os, queue, re, shutil, signal, subprocess, sys, time
N = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); B = os.path.dirname(N) + "/build"
E = B + "/emu006"; OUT = B + "/levels"; os.makedirs(OUT, exist_ok=True)
a = sys.argv[1:]; J, T = 3, 34
while a and a[0] in ("-j", "-t"):
    if a[0] == "-j": J = int(a[1])
    else: T = int(a[1])
    a = a[2:]
levels = a or [f"M{m:02}S{s:02}" for m, n in ((1,4),(2,3),(3,2),(4,2),(5,5),(6,3),(7,3),(8,6),(9,3),(10,4),(11,2),(12,4),(13,4),(14,2),(15,2)) for s in range(1, n+1)] \
    + [f"T{t:02}S{s:02}" for t in range(1, 11) for s in range(1, 4 if t == 1 else 2)] + [f"GOTY\\M16S0{i}" for i in range(1, 5)]
PAD = "\n".join(f"{t} {t+250} 4000 128 128 128 128" for t in range(9000, 23000, 2500)) + "\n" + "\n".join(f"{t} {t+1500} 200 128 60 160 128" for t in range(24000, 60000, 2500)) + "\n"
free = queue.Queue()
for i in range(J):
    d = f"{OUT}/emu{i}"
    if os.path.isdir(d): shutil.rmtree(d)
    subprocess.run(["cp", "-Rc", E + "/fs", d], check=True) if not os.path.isdir(d) else None
    app = d + "/ux0/app/NOLF10002"
    shutil.copy(B + "/native/vpk/eboot.bin", app)
    c = open(E + "/config.yml").read(); open(f"{OUT}/config{i}.yml", "w").write(re.sub(r"(?m)^pref-path:.*", f"pref-path: {d}/", c))
    free.put(i)
def run(lv):
    i = free.get()
    try:
        d = f"{OUT}/emu{i}/ux0/data/nolf"; log = d + "/log.txt"
        for f in (log,):
            if os.path.exists(f): os.remove(f)
        world = lv.split("#")[0]
        open(d + "/args.txt", "w").write(f"+LoadScreenWait 0 +VSync 0 +runworld worlds\\{world}\n"); open(d + "/pad.txt", "w").write(PAD); open(d + "/shots.txt", "w").write("5\n"); open(d + "/hang.txt", "w").write("8\n")
        name = lv.replace("\\", "_"); er = f"{OUT}/{name}.emu"
        with open(er, "w") as o:
            p = subprocess.Popen(["/Applications/Vita3K.app/Contents/MacOS/Vita3K", "--frontend", "sdl", "-c", f"{OUT}/config{i}.yml", "-r", "NOLF10002"], stdout=o, stderr=o, cwd=B)
            t = time.time()
            while time.time() - t < T and p.poll() is None: time.sleep(.5)
            dead = p.poll() is not None; el = time.time() - t
            if not dead: p.kill()
            p.wait()
        L = open(log, errors="replace").read() if os.path.exists(log) else ""
        open(f"{OUT}/{name}.log", "w").write(L)
        e = open(er, errors="replace").read()
        shots = re.findall(r"^shot \d+: (\d+) fotogrammi in (\d+) ms.*vertici (\d+)", L, re.M)
        miss = sorted(set(re.findall(r"manca\w* (\S+)|missing[^\n]*?(\?\S+)", L)))
        exc = re.search(r"ExceptionRaised[^\n]*|Invalid (?:read|write)[^\n]*", e)
        pc = re.findall(r"(?:PC|LR): (0x81[0-9a-f]+)", e)[:2]
        w = ""
        if pc:
            w = " <- ".join(subprocess.run(["arm-vita-eabi-addr2line", "-fse", B + "/native/vpk/nolf.elf", hex(int(x, 16) - 0x1000)], capture_output=True, text=True).stdout.replace("\n", " ").strip() for x in pc)
        mem = re.findall(r"^memoria: heap (\d+) MB, texture (\d+) KB", L, re.M)
        mm = f"heap {max(int(m[0]) for m in mem)} MB texture {max(int(m[1]) for m in mem)>>10} MB" if mem else ""
        big = [s for s in shots if int(s[2]) / max(1, int(s[0])) > 700]
        fps = min((int(s[0]) * 1000 // int(s[1]) for s in big), default=0)
        ok = "OK   " if big and not dead and not pc else "CRASH" if dead or pc else "NERO "
        return f"{ok} {lv:12} {el:3.0f}s 3D {len(big)}/{len(shots)} min {fps} fps max {max((int(s[2])//max(1,int(s[0])) for s in shots), default=0)} vert/f {mm} {w} {(exc[0][:110] if exc else '') if pc or dead else ''} {miss[:4] or ''}"
    finally: free.put(i)
with cf.ThreadPoolExecutor(J) as x:
    for r in x.map(run, levels): print(r, flush=True)

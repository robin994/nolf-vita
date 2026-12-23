#!/usr/bin/env python3
"""Percorre la campagna nell'emulatore usando le uscite vere dei livelli.
  campaign.py [-t SEC per livello] [-e SEC tra eventi] [-m MINUTI] [-x ARGOMENTI] [-b CARTELLA della build] TRATTO...
TRATTO è PRIMA-ULTIMA missione (0-25): ognuno gira in un emulatore suo. Registri in build/campaign/."""
import os, re, shutil, subprocess, sys, time
N = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); B = os.path.dirname(N) + "/build"
E = B + "/emu006"; a = sys.argv[1:]; o = {"-t": "10", "-e": "0", "-m": "30", "-x": "", "-o": "campaign", "-s": "5 0", "-b": ""}  # -s: statistiche ogni N secondi; "5 2" anche immagini
while a and a[0] in o: o[a[0]] = a[1]; a = a[2:]
OUT = B + "/" + o["-o"]; os.makedirs(OUT, exist_ok=True)
run = []; extra = 0
def start(i, tr, name):
    f, l = map(int, tr.split("-")) if not tr.startswith("c") else (-1, 99); d = f"{OUT}/emu{i}"
    if os.path.isdir(d): shutil.rmtree(d)
    subprocess.run(["cp", "-Rc", E + "/fs", d], check=True)
    shutil.copy(EB, d + "/ux0/app/NOLF10002")
    c = open(E + "/config.yml").read(); open(f"{OUT}/config{i}.yml", "w").write(re.sub(r"(?m)^pref-path:.*", f"pref-path: {d}/", c))
    D = d + "/ux0/data/nolf"
    for x in ("log.txt", "pad.txt"):
        if os.path.exists(f"{D}/{x}"): os.remove(f"{D}/{x}")
    if f >= 0:                                            # solo nella copia: niente salvataggi di prove precedenti
        for x in os.listdir(D + "/Save"): os.remove(f"{D}/Save/{x}")
    open(D + "/args.txt", "w").write(f"+LoadScreenWait 0 +VSync 0 +AutoPlay {o['-t']} +AutoStart {f} +AutoSweep {o['-e']} {o['-x']}\n")
    open(D + "/shots.txt", "w").write(o["-s"] + "\n"); open(D + "/hang.txt", "w").write("12\n")
    if "AutoSave" in o["-x"] or "AutoDeath" in o["-x"]: open(D + "/pad.txt", "w").write("".join(f"{t} {t+200} 4000 128 128 128 128\n" for t in range(15000, 3000000, 2500)))  # Croce: salta le scene
    w = open(f"{OUT}/{name}.emu", "w")
    p = subprocess.Popen(["/Applications/Vita3K.app/Contents/MacOS/Vita3K", "--frontend", "sdl", "-c", f"{OUT}/config{i}.yml", "-r", "NOLF10002"], stdout=w, stderr=w, cwd=B)
    run.append([name, l, p, D + "/log.txt", None, i])
EB = OUT + "/eboot.bin"; V = o["-b"] or B + "/native/vpk"; shutil.copy(V + "/eboot.bin", EB); shutil.copy(V + "/nolf.elf", OUT + "/nolf.elf")
def fault(name): return re.findall(r"\[fault\]: ([^\n]*)", open(f"{OUT}/{name}.emu", errors="replace").read())
def report(r):
    if r[2].poll() is None: r[2].kill()
    r[2].wait(); L = open(r[3], errors="replace").read() if os.path.exists(r[3]) else ""; open(f"{OUT}/{r[0]}.log", "w").write(L)
    m = [(int(h), int(t) >> 10) for h, t in re.findall(r"^memoria: heap (\d+) MB, texture (\d+) KB", L, re.M)]
    lv = ' '.join(re.findall(r'auto: livello (\S+)', L))
    print(f"{r[4] or 'TEMPO'} {r[0]}: livelli {lv} | eventi {len(re.findall('^evento', L, re.M))} | uscite ritentate {len(re.findall('tentativo [2-5]', L))} forzate {L.count('FORZATA')} raggiunte dagli eventi {L.count('raggiunta')} | salvataggi ripresi {L.count('auto: ripreso')} rifiutati {L.count('SALVATAGGIO')} falliti {L.count('FALLITA')} | nemici {len(set(re.findall('^nemico (.*)', L, re.M)))} armi {len(set(re.findall('^arma (.*)', L, re.M)))} morti {L.count('il giocatore muore')} ripartiti {len(re.findall('di nuovo in gioco .*morto 0', L))} | heap max {max([x[0] for x in m], default=0)} fine {m[-1][0] if m else 0} texture max {max([x[1] for x in m], default=0)}", flush=True)
    if r[4] in ("CRASH", "BLOCCO", "FERMO"):
        print("    " + "\n    ".join([l for l in L.splitlines() if not l.startswith(("shot", "memoria", "audio"))][-3:]))
        for x in fault(r[0])[:2]:
            pc = re.search(r"pc (0x[0-9a-f]+)", x); print("   ", x[:90], subprocess.run(["arm-vita-eabi-addr2line", "-Cfse", OUT + "/nolf.elf", hex(int(pc[1], 16) - 0x1000)], capture_output=True, text=True).stdout.replace("\n", " ") if pc else "", flush=True)
    return int(lv.split()[-1].split(".")[0]) if lv else None
for i, tr in enumerate(a or ["0-25"]): start(i, tr, tr)
t0 = time.time()
while any(r[4] is None for r in run) and time.time() - t0 < float(o["-m"]) * 60:
    time.sleep(2)
    for r in list(run):
        if r[4]: continue
        L = open(r[3], errors="replace").read() if os.path.exists(r[3]) else ""
        lv = [int(x) for x in re.findall(r"auto: livello (\d+)\.", L)]
        if r[2].poll() is not None or fault(r[0]): r[4] = "CRASH"
        elif lv and lv[-1] > r[1] or lv and max(lv) >= 25 and re.search(r"auto: stato 7 cartella 1$", L.split("auto: livello")[-1], re.M): r[4] = "FINITO"
        elif len(re.findall("^BLOCCO", L, re.M)) > 0: r[4] = "BLOCCO"
        if len(r) < 8: r += [0, time.time()]                # quanti livelli visti, e da quando
        if len(lv) != r[6]: r[6:8] = [len(lv), time.time()]
        elif not r[4] and time.time() - r[7] > 3 * float(o["-t"]) + 240: r[4] = "FERMO"
        if r[4]:
            n = report(r)
            if r[4] != "FINITO" and n is not None and n < r[1] < 99 and extra < 12: extra += 1; start(r[5], f"{n+1}-{r[1]}", f"{n+1}-{r[1]}")
for r in run:
    if r[4] is None: report(r)

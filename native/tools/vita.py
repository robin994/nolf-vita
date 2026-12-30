#!/usr/bin/env python3
"""vita.py: copia, avvia e legge NOLF su PS Vita (VitaCompanion: FTP 1337, comandi 1338).
Tocca solo ux0:data/nolf e il titolo NOLF10002. Il primo VPK si installa a mano con VitaShell.
  vita.py stato | dati | vpk | eboot | avvia [argomenti] | chiudi | log | prendi NOME FILE | segui MINUTI"""
import sys, os, io, time, socket, ftplib
H = os.environ.get("VITA", "192.168.1.79"); ID = "NOLF10002"; D = "/ux0:/data/nolf"; A = "/ux0:/app/" + ID
R = os.path.abspath(__file__ + "/../../.."); G = R + "/build/emu006/fs/ux0/data/nolf"; V = os.environ.get("NOLF_VPK", R + "/build/native/vpk")
FILES = ["NOLF.REZ", "NOLF2.REZ", "NOLFGOTY.REZ", "NOLFCRES003.REZ", "nolfu003.rez", "FontData.fnt", "autoexec.cfg", "defaults.cfg", "defctrls.cfg", "d3d.ren", "d3d9.ren", "ltmsg.dll"]
def ftp(): f = ftplib.FTP(); f.connect(H, 1337, timeout=60); f.login(); return f
def cmd(s):
    with socket.create_connection((H, 1338), timeout=10) as c:
        c.settimeout(3); c.sendall((s + "\n").encode())
        try: return c.recv(4096).decode(errors="replace").strip()
        except socket.timeout: return ""
def ls(f, d):
    o = []
    try: f.retrlines("LIST " + d, o.append)
    except ftplib.all_errors: return {}
    return {" ".join(x.split()[8:]): int(x.split()[4]) for x in o if len(x.split()) > 8}
def mk(f, d):
    try: f.mkd(d)
    except ftplib.all_errors: pass
def put(f, src, dst):
    n = os.path.getsize(src); t = time.time()
    with open(src, "rb") as h: f.storbinary("STOR " + dst, h, 256 * 1024)
    got = ls(f, os.path.dirname(dst)).get(os.path.basename(dst)); s = time.time() - t
    print(f"{os.path.basename(dst)}: {n} byte in {s:.0f} s ({n / 1e6 / max(s, .01):.1f} MB/s)", "ok" if got == n else f"DIMENSIONE DIVERSA: {got}", flush=True)
    if got != n: sys.exit(1)
def text(f, name, s): f.storbinary("STOR " + D + "/" + name, io.BytesIO(s.encode()))
c = sys.argv[1] if len(sys.argv) > 1 else "stato"
if c in ("avvia", "chiudi"):
    if c == "avvia":
        f = ftp()
        if "eboot.bin" not in ls(f, A): sys.exit("NOLF10002 non è installato")
        cmd("screen on"); cmd("kill " + ID); time.sleep(3)                       # se è già aperta, launch non la riavvia
        if "log.txt" in ls(f, D): f.delete(D + "/log.txt")
        text(f, "args.txt", " ".join(sys.argv[2:]) + "\n"); text(f, "shots.txt", os.environ.get("SHOTS", "5 0") + "\n"); text(f, "hang.txt", "20\n"); f.quit()
    print(cmd(("launch " if c == "avvia" else "kill ") + ID)); sys.exit()
f = ftp()
if c == "stato": print("app", ls(f, A)); print("dati", ls(f, D))
elif c == "dati":
    mk(f, D); mk(f, D + "/Save"); mk(f, D + "/temp"); have = ls(f, D)
    for x in FILES:
        if have.get(x) != os.path.getsize(f"{G}/{x}"): put(f, f"{G}/{x}", f"{D}/{x}")
elif c == "vpk": mk(f, D); put(f, V + "/nolf.vpk", D + "/nolf.vpk")
elif c == "eboot":
    if "eboot.bin" not in ls(f, A): sys.exit("NOLF10002 non è installato")
    put(f, V + "/eboot.bin", A + "/eboot.bin")
    for d in ("lang", "data"):
        if not os.path.isdir(V + "/" + d): continue
        mk(f, A + "/" + d)
        for x in sorted(os.listdir(V + "/" + d)): put(f, f"{V}/{d}/{x}", f"{A}/{d}/{x}")
elif c == "log": f.retrbinary("RETR " + D + "/log.txt", sys.stdout.buffer.write)
elif c == "prendi": f.retrbinary("RETR " + D + "/" + sys.argv[2], open(sys.argv[3], "wb").write)
elif c == "segui":                                        # finché non finisce il tempo, il gioco si ferma o cade
    import re
    O = R + "/build/vita"; os.makedirs(O, exist_ok=True)
    dumps = lambda: {k: v for k, v in ls(f, "/ux0:/data").items() if ".psp2dmp" in k}
    known = set(open(O + "/dump-visti.txt").read().split()) if os.path.exists(O + "/dump-visti.txt") else set(dumps())
    end = time.time() + 60 * float(sys.argv[2]); size, still, why = -1, 0, "tempo"
    while time.time() < end:
        time.sleep(10); new = set(dumps()) - known; n = ls(f, D).get("log.txt", 0)
        still = still + 1 if n == size else 0; size = n
        if new:
            time.sleep(8); why = "CRASH " + " ".join(new); known |= new
            for x in new: f.retrbinary("RETR /ux0:/data/" + x, open(f"{O}/{x}", "wb").write)
            break
        if still >= 9: why = "FERMO: registro muto da 90 s"; break
        t = io.BytesIO()
        try: f.retrbinary("RETR " + D + "/log.txt", t.write, rest=max(0, n - 20000))
        except ftplib.all_errors: continue
        if b"BLOCCO" in t.getvalue(): why = "BLOCCO"; time.sleep(5); break
        if b"auto: livello 25.3" in t.getvalue(): why = "FINITO"; time.sleep(25); break
    open(O + "/dump-visti.txt", "w").write("\n".join(known)); b = io.BytesIO(); f.retrbinary("RETR " + D + "/log.txt", b.write); L = b.getvalue().decode(errors="replace"); open(O + "/ultimo.log", "w").write(L)
    print(why)
    p = re.split(r"auto: livello (\S+)", L)
    for l, t in zip(p[1::2], p[2::2]):
        x = [int(a) * 1000 / int(m) for a, m, d in re.findall(r"^shot \d+: (\d+) fotogrammi in (\d+) ms.*?primitive (\d+)", t.split("auto: uscita")[0], re.M) if int(m) < 7000]
        h = [int(a) for a in re.findall(r"heap (\d+) MB", t)]
        print(l, "fps", " ".join(f"{v:.0f}" for v in x), "| heap max", max(h, default=0))

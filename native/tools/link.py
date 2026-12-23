#!/usr/bin/env python3
"""Collega i moduli originali (motore, Object.lto, CShell.dll) come oggetti
rilocabili chiusi: ognuno con le proprie copie delle librerie, come su Windows.
Al motore applica alias e vtable della ricostruzione (tools/aliases.py)."""
import concurrent.futures, glob, os, subprocess, sys
N = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
B = os.path.dirname(N) + "/build/native"; L = B + "/link"
LLVM = os.environ.get("NOLF_LLVM", "/opt/homebrew/opt/llvm@18/bin")
P = "arm-vita-eabi-"
EXPORTS = {
    "object": ["ObjectDLLSetup", "GetServerShellFunctions", "GetServerShellVersion", "SetInstanceHandle"],
    "cshell": ["GetClientShellFunctions", "GetClientShellVersion", "SetInstanceHandle"],
    "engine": ["WinMain"]}
def run(c, **k):
    r = subprocess.run(c, capture_output=True, text=True, **k)
    if r.returncode: sys.exit(" ".join(c)[:300] + "\n" + (r.stdout + r.stderr)[-6000:])
    return r.stdout
def newer(out, ins): return not os.path.exists(out) or any(os.path.getmtime(i) > os.path.getmtime(out) for i in ins)
def nm(*a): return run([P + "nm", "--format=just-symbols", *a]).split("\n")
def module(name):
    objs = sorted(glob.glob("%s/%s/*.o" % (B, name))); libs = sorted(glob.glob("%s/%s.lib/*.o" % (B, name)))
    crt = "%s/crt_%s.o" % (L, name)
    src = N + "/platform/crt_module.cpp"
    if newer(crt, [src]): run([N + "/tools/nolfcc", crt, src, *[l.strip() for l in open(N + "/flags.txt") if l.strip() and l[0] != "#"]])
    if name == "engine":
        s = N + "/src/engine/lithtech/link/"
        rsp = L + "/all.rsp"; open(rsp, "w").write(open(s + "aliases.rsp").read() + open(N + "/link/extra.rsp").read())
        print(run([sys.executable, "-I", N + "/tools/aliases.py", L, rsp, s + "vtables.txt"] + objs + libs).strip())
        run([P + "as", L + "/vtables.s", "-o", L + "/vtables.o"])
        def redo(o, d):
            os.makedirs(d, exist_ok=True); t = d + "/" + os.path.basename(o)
            run([LLVM + "/llvm-objcopy", "--redefine-syms=" + L + "/aliases.txt", o, t]); return t
        with concurrent.futures.ThreadPoolExecutor(8) as ex:
            objs = list(ex.map(lambda o: redo(o, L + "/o"), objs)); libs = list(ex.map(lambda o: redo(o, L + "/l"), libs))
        objs.insert(0, L + "/vtables.o")
    ar = "%s/lib%s.a" % (L, name)
    if os.path.exists(ar): os.remove(ar)
    run([P + "ar", "rcs", ar, crt] + libs)
    tmp, out = "%s/%s.r.o" % (L, name), "%s/%s.o" % (L, name)
    run([P + "ld", "-r", "--force-group-allocation", "-o", tmp] + objs + ["--start-group", ar, "--end-group"])
    have = set(nm("--defined-only", "-g", tmp)); ex = [e for e in EXPORTS[name] if e in have]
    if ex != EXPORTS[name]: print(name, "esportazioni mancanti:", set(EXPORTS[name]) - set(ex))
    c = [P + "objcopy"]
    for e in ex: c += ["--redefine-sym", "%s=nolf_%s_%s" % (e, name, e)]
    run(c + [tmp, tmp]); c = [P + "objcopy"]
    for e in ex: c += ["--keep-global-symbol", "nolf_%s_%s" % (name, e)]
    run(c + [tmp, out]); os.remove(tmp)
    und = sorted(set(nm("-u", out)) - {""}); open("%s/%s.undefined.txt" % (L, name), "w").write("\n".join(und) + "\n")
    return "%s: %d oggetti, %d simboli esterni, C++ non risolti: %s" % (name, len(objs), len(und), " ".join([u for u in und if u.startswith("?")][:25]) or "nessuno")
with concurrent.futures.ThreadPoolExecutor(3) as ex:
    for r in ex.map(module, sys.argv[1:] or EXPORTS): print(r)

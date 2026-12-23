#!/usr/bin/env python3
"""Genera build/native/build.ninja dalle liste del progetto originale (build.mk e i .dsp)."""
import glob, os, re, sys
N = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = N + "/src"; B = os.path.dirname(N) + "/build/native"; SDK = os.environ.get("VITASDK", "/usr/local/vitasdk")
flags = [l.strip() for l in open(N + "/flags.txt") if l.strip() and not l.startswith("#")]
flags += ["-include", N + "/compat/vita_compat.h", "-I" + N + "/compat"]
SYS = ["-isystem", SDK + "/arm-vita-eabi/include"]
MK = open(os.path.dirname(N) + "/upstream/nolf/build/build.mk").read()

def mkvar(name):
    v = re.search(r"^%s :=((?:.*\\\n)*.*)" % name, MK, re.M).group(1)
    return [x.replace("\\", "/") for x in v.replace("\\\n", " ").split()]

def dsp(d, f):
    out, lines = [], open("%s/%s/%s" % (S, d, f), encoding="latin-1").read().splitlines()
    for i, l in enumerate(lines):
        m = re.match(r'SOURCE="?([^"]+?)"?\s*$', l)
        if not m or not m.group(1).lower().endswith(".cpp"): continue
        body, rel, ex = "", True, False
        for k in lines[i + 1:]:
            if k.startswith("# End Source File"): break
            c = re.match(r'!(?:ELSE)?IF\s+"\$\(CFG\)" == "(.*)"', k)
            if c: rel = c.group(1).endswith("Win32 Release")
            elif k.startswith("!ENDIF"): rel = True
            elif "Exclude_From_Build 1" in k and rel: ex = True
        if not ex: out.append(os.path.normpath(m.group(1).replace("\\", "/")))
    return out

L = S + "/LT2/lithshared/"; SD = S + "/LT2/sdk/inc"
def glb(d): return sorted(os.path.basename(x) for x in glob.glob("%s/%s/*.cpp" % (S, d)))
mods = {}
def add(mod, d, files, incs, defs=()):
    mods.setdefault(mod, []).append((d, files, list(incs) + ["."], list(defs)))

eng = mkvar("LITHTECH_SRC") + ["../server/localdriver.cpp", "controlfile.cpp",
    "../../modern/engine/p7_gamepad.cpp", "../../modern/engine/p1_mousebutton.cpp"]
add("engine", "engine/lithtech", eng, [SD, "../server"])
LIB = dict(
  stdlith=("lithshared/stdlith", "abstractio dynarray fileio goodlinklist helpers l_allocator linklist lithexception memory memoryio stringholder struct_bank".split(), [L+"stdlith", L+"lith", ".", "sys/win", "../zlib"], []),
  cryptmgr=("lithshared/CryptMgr", ["cryptmgr", "blowfish"], [L+"cryptmgr", L+"incs"], []),
  lith=("lithshared/lith", ["basehash", "baselist", "virtlist"], [], []),
  rezmgr=("lithshared/rezmgr", "rezmgr rezmgr2 rezfile rezemu rezdir rezhash".split(), [L+"incs"], []),
  regmgr=("lithshared/RegMgr", ["regmgr"], [L+"incs"], []),
  mfcstub=("lithshared/MFCStub", ["mfcs_string", "mfcs_rect", "mfcs_point"], [L+"mfcstub", L+"incs", L+"lith"], []),
  ltguimgr=("lithshared/ltguimgr", None, [L+"ltguimgr", L+"incs", L+"mfcstub", L+"lith", SD], ["_NOMFC", "_LITHTECH2"]),
  lithfontmgr=("lithshared/lithfontmgr", None, [L+"lithfontmgr", L+"incs", SD], ["_LITHTECH2"]),
  ztools=("lithshared/ztools", None, [L+"incs"], ["_NOMFC"]),
  butemgr=("lithshared/ButeMgr", ["butemgr"], [L+"butemgr", L+"mfcstub", L+"incs", L+"lith", L+"cryptmgr"], ["_NOMFC"]),
  gamespy=("lithshared/gamespy", ["GameSpyMgr", "GameSpyClientMgr"], [L+"incs", L+"mfcstub"], []))
for m, libs in dict(engine="rezmgr stdlith lith",
                    object="stdlith lith cryptmgr mfcstub ztools butemgr gamespy regmgr",
                    cshell="regmgr stdlith lith cryptmgr lithfontmgr ltguimgr mfcstub ztools butemgr gamespy").items():
    for l in libs.split():
        d, f, i, D = LIB[l]
        add(m + ".lib", d, [x + ".cpp" for x in f] if f else glb(d), i, D)
G = ["NDEBUG", "_NOLFBUILD", "_REZFILE", "_FINAL"]
obj = [f for f in dsp("game/ObjectDLL", "Object.dsp") if f.lower() not in ("stdafx.cpp", "../shared/stdafx.cpp")]
for x in ("AnimationLex.cpp", "AnimationParse.cpp"):
    if x not in obj: obj.append(x)
add("object", "game/ObjectDLL", obj + ["../../modern/object/" + f for f in glb("modern/object")], [SD, L+"incs", "../Shared", ".", "../../modern"], G)
csh = [f for f in dsp("game/ClientShellDLL", "ClientShellDLL.dsp") if f.lower() not in ("stdafx.cpp", "../shared/stdafx.cpp")]
add("cshell", "game/ClientShellDLL", csh + ["../../modern/cshell/" + f for f in glb("modern/cshell")], ["../Shared", SD, L+"incs", ".", "../../modern"], G + ["_CLIENTBUILD"])

w = ["ninja_required_version = 1.8", "builddir = " + B,
     "rule cc\n  command = %s/tools/nolfcc $out $in $flags\n  depfile = $out.d\n  deps = gcc\n  description = $out" % N,
     "rule gen\n  command = python3 -I %s/tools/gen.py\n  generator = 1" % N,
     "build %s/build.ninja: gen | %s/tools/gen.py %s/flags.txt" % (B, N, N)]
for m, groups in mods.items():
    objs = []
    for d, files, incs, defs in groups:
        inc = ["-I" + os.path.normpath(i if i.startswith("/") else "%s/%s/%s" % (S, d, i)) for i in incs] + ["-I" + S + "/nolfsrc"]
        for f in files:
            p = os.path.normpath("%s/%s/%s" % (S, d, f))
            o = "%s/%s/%s.o" % (B, m, os.path.relpath(p, S)[:-4].replace("/", "."))
            objs.append(o)
            w.append("build %s: cc %s | %s/tools/nolfcc\n  flags = %s" % (o, p, N, " ".join(flags + inc + SYS + ["-D" + x for x in defs])))
    w.append("build %s: phony %s" % (m, " ".join(objs)))
    print(m, len(objs))
os.makedirs(B, exist_ok=True)
open(B + "/build.ninja", "w").write("\n".join(w) + "\n")

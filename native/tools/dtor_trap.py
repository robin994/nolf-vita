#!/usr/bin/env python3
"""Filtro IR di nolfcc: clang mette un trap nel distruttore "deleting" delle
classi astratte, ma nel motore ricostruito quelle vtable servono davvero (gli
oggetti si creano tramite classi vista). Rimette il corpo di MSVC: distruttore
completo e, con il bit 0 di flag, operator delete."""
import re, sys
# Classi senza un distruttore proprio nell'unità: quello che esegue la base.
BASE = {"CSoundInstance1": "CSoundInstanceView", "CSoundInstance2": "CSoundInstanceView"}
ir = sys.stdin.read()
if 'define' in ir and '@"??_G' in ir:
    need, needdel = {}, False
    def fix(m):
        global needdel
        head, name, body = m[1], m[2], m[3]
        if "@llvm.trap" not in body: return m[0]
        x = re.match(r"\?\?_G(.*?@@)(\w)AAPAXI@Z", name)
        cls = x[1]
        cand = [d for d in (f'??1{cls}{a}AA@XZ' for a in "UEMQIA") if f'@"{d}"(' in ir]
        if not cand:
            b = BASE.get(cls[:-2])
            d = f"??1{b}@@UAA@XZ" if b else None
            if b and f'@"{d}"(' not in ir: need[d] = 1
            if not b:
                sys.stderr.write(f"dtor_trap: {cls[:-2]} senza distruttore proprio: solo delete\n")
        else: d = cand[0]
        needdel = True
        call = f'  call arm_aapcs_vfpcc void @"{d}"(ptr %nolf.this)\n' if d else ""
        return (f'define weak_odr arm_aapcs_vfpcc ptr @"{name}"(ptr %nolf.this, i32 %nolf.flag) unnamed_addr comdat {{\n{call}'
                "  %nolf.bit = and i32 %nolf.flag, 1\n  %nolf.no = icmp eq i32 %nolf.bit, 0\n  br i1 %nolf.no, label %nolf.end, label %nolf.del\n"
                'nolf.del:\n  call arm_aapcs_vfpcc void @"??3@YAXPAX@Z"(ptr %nolf.this)\n  br label %nolf.end\nnolf.end:\n  ret ptr %nolf.this\n}\n')
    ir = re.sub(r'^(define [^\n]*@"(\?\?_G[^"]+)"\([^\n]*\{\n)(.*?)^\}\n', fix, ir, flags=re.S | re.M)
    if needdel and '@"??3@YAXPAX@Z"(' not in re.sub(r'^nolf\.del:.*?\n.*?\n', "", ir, flags=re.M): need["??3@YAXPAX@Z"] = 0
    for d, isd in need.items(): ir += f'\ndeclare arm_aapcs_vfpcc void @"{d}"(ptr)\n'
sys.stdout.write(ir)

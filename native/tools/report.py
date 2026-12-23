#!/usr/bin/env python3
"""report.py: aggiorna docs/stato-port.html. I testi stanno in docs/stato-port.json; i risultati
per livello si leggono dai registri di build/ e si accumulano nello stesso file."""
import json, re, glob, os, time, html
R = os.path.abspath(__file__ + "/../../.."); J = R + "/docs/stato-port.json"; d = json.load(open(J)); P = d["prove"]
T = [("percorso", "Percorso", "si carica e si passa al successivo"), ("eventi", "Eventi", "porte, dialoghi, scene attivati"), ("salva", "Salvataggi", "salvato e ricaricato"),
     ("lotta", "Combattimento", "affrontati i nemici presenti"), ("morte", "Morte", "sconfitta e ripresa del livello"), ("console", "Console", "provato su PS Vita")]
def logs(*n): return [f for x in n for f in glob.glob(f"{R}/build/{x}/*.log") + glob.glob(f"{R}/build/{x}/emu*/ux0/data/nolf/log.txt")]
def parts(f):
    s = re.split(r"auto: livello (\d+\.\d+)", open(f, errors="replace").read()); return list(zip(s[1::2], s[2::2]))
def ok(t, l): P.setdefault(t, {}).setdefault(l, time.strftime("%Y-%m-%d"))
for f in logs("campagna"):
    p = parts(f)
    for i, (l, b) in enumerate(p):
        if i + 1 < len(p) or "cartella 1\n" in b: ok("percorso", l)
for f in logs("eventi*"):
    for l, b in parts(f):
        if "tutti gli eventi" in b: ok("eventi", l)
for f in logs("salva*"):
    for l, b in parts(f):
        if "auto: ripreso" in b: ok("salva", l)
for f in logs("lotta*"):
    for l, b in parts(f):
        if "nemici finiti" in b or len(re.findall("^nemico", b, re.M)) >= 8: ok("lotta", l)
        if re.search(r"di nuovo in gioco \d+, morto 0", b): ok("morte", l)
json.dump(d, open(J, "w"), ensure_ascii=False, indent=1)
L = sorted(P["percorso"], key=lambda x: tuple(map(int, x.split(".")))); N = len(L); e = html.escape
cnt = {t: len([l for l in L if l in P.get(t, {})]) for t, *_ in T}
bars = "".join(f'<li><b>{cnt[t]}<small>/{N}</small></b><span>{n}</span><i><u style="width:{cnt[t]*100/N:.1f}%"></u></i><em>{x}</em></li>' for t, n, x in T)
def row(m):
    c = ""
    for l in [x for x in L if x.split(".")[0] == m]:
        k = [t for t, *_ in T[:5] if l in P.get(t, {})]; miss = [n for t, n, _ in T[:5] if t not in k]
        c += f'<span class="q{len(k)}" title="{l}: {"tutte le prove" if not miss else "manca " + e(", ".join(miss).lower())}">{l}<small>{len(k)}/5</small></span>'
    return f'<div><h3>Missione {m}</h3><p>{c}</p></div>'
st = lambda s: f'<mark class="{ {"fatto":"ok","Risolto":"ok","Chiuso":"ok","in corso":"mid","Media":"mid"}.get(s, "mid" if s.startswith("Causa") else "todo") }">{e(s)}</mark>'
open(R + "/docs/stato-port.html", "w").write(f'''<!DOCTYPE html><html lang="it"><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>Stato del port NOLF</title>
<style>:root{{color-scheme:light dark;--bg:light-dark(#fff,#1b1420);--ink:light-dark(#24160a,#fbeedd);--soft:light-dark(#6b5846,#c9b6a4);--line:light-dark(#ecdcc6,#40324a);--or:light-dark(#f7941d,#b85a08);--ye:#ffd83a;--bl:light-dark(#1c7fd6,#55aef5)}}
*{{box-sizing:border-box;min-width:0}}body{{margin:0;background:var(--bg);color:var(--ink);font:16px/1.55 "Avenir Next",Avenir,"Segoe UI",sans-serif;overflow-x:clip}}
.band{{padding:clamp(28px,4vw,56px) max(5vw,16px)}}.in{{max-width:1160px;margin:auto}}header{{background:var(--or);color:light-dark(#24160a,#fff);position:relative;overflow:hidden}}
header svg{{position:absolute;right:-70px;top:-70px;width:min(46vw,470px)}}header .in{{position:relative}}h1{{font:800 clamp(30px,4.4vw,50px)/1.06 "Avenir Next",sans-serif;margin:0 0 14px;max-width:17em;text-wrap:balance}}header p{{max-width:62ch;margin:0 0 6px}}
ul.k{{list-style:none;padding:0;margin:30px 0 0;display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:22px}}.k b{{display:block;font-size:38px;line-height:1;font-weight:800}}.k small{{font-size:17px;font-weight:600}}.k span{{font-weight:700}}.k i{{display:block;height:10px;border-radius:9px;background:#0003;margin:6px 0;overflow:hidden}}.k u{{display:block;height:100%;background:var(--ye)}}.k em{{font-style:normal;font-size:14px;line-height:1.35;display:block}}
h2{{font-size:27px;line-height:1.15;margin:0 0 6px}}section+section{{border-top:1px solid var(--line)}}section p.n{{color:var(--soft);margin:0 0 20px;max-width:68ch}}
.m{{display:grid;grid-template-columns:repeat(auto-fill,minmax(230px,1fr));gap:18px 28px}}.m h3{{font-size:15px;margin:0 0 5px}}.m p{{margin:0;display:flex;flex-wrap:wrap;gap:5px}}.m span{{padding:4px 8px;border-radius:7px;font-weight:700;font-size:15px;line-height:1.2;text-align:center}}.m small{{display:block;font-weight:500;font-size:13px}}
.q5{{background:var(--bl);color:light-dark(#fff,#10202f)}}.q4{{background:light-dark(#b9dbf8,#28537a)}}.q3{{background:light-dark(#dcedfb,#263c52)}}.q2,.q1,.q0{{background:light-dark(#ffe9a8,#5a4614)}}
.r{{display:grid;grid-template-columns:minmax(0,1fr) auto;gap:2px 16px;padding:13px 0;border-top:1px solid var(--line)}}.r p{{grid-column:1/-1;margin:0;color:var(--soft);max-width:80ch}}
mark{{font-size:14px;font-weight:700;padding:2px 10px;border-radius:20px;height:max-content;white-space:nowrap}}mark.ok{{background:var(--bl);color:light-dark(#fff,#10202f)}}mark.mid{{background:var(--ye);color:#24160a}}mark.todo{{background:none;color:inherit;box-shadow:inset 0 0 0 1.5px currentColor}}
.two{{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,420px),1fr));gap:36px 56px}}ol{{padding-left:1.4em;margin:0}}ol li{{padding:9px 0}}ol mark{{margin-left:8px}}
@media(max-width:560px){{.r{{grid-template-columns:1fr}}mark{{justify-self:start}}}}</style>
<header class="band"><svg viewBox="-100 -100 200 200" aria-hidden="true">{"".join(f'<ellipse cx="0" cy="-52" rx="25" ry="44" fill="#ffd83a" opacity=".8" transform="rotate({a})"/>' for a in range(10, 370, 72))}<circle r="17" fill="#f26a1b"/></svg>
<div class="in"><h1>{e(d["titolo"])}</h1><p>{e(d["sintesi"])}</p><p><b>Aggiornato il {time.strftime("%d/%m/%Y alle %H:%M")}</b></p><ul class="k">{bars}</ul></div></header>
<section class="band"><div class="in"><h2>Livelli verificati</h2><p class="n">Il numero indica quante delle cinque prove nell'emulatore il livello ha superato almeno una volta. Passando sopra si legge che cosa manca.</p><div class="m">{"".join(row(m) for m in dict.fromkeys(x.split(".")[0] for x in L))}</div></div></section>
<section class="band"><div class="in two"><div><h2>Stato delle aree</h2>{"".join(f'<div class="r"><b>{e(a)}</b>{st(s)}<p>{e(n)}</p></div>' for a, s, n in d["aree"])}</div>
<div><h2>Piano</h2><ol>{"".join(f'<li>{e(a)}{st(s)}</li>' for a, s in d["piano"])}</ol></div></div></section>
<section class="band"><div class="in two"><div><h2>Punti aperti</h2>{"".join(f'<div class="r"><b>{e(a)}</b>{st(s)}<p>{e(n)}</p></div>' for a, s, n in d["aperti"])}</div>
<div><h2>Problemi trovati</h2>{"".join(f'<div class="r"><b>{e(a)}</b>{st(s)}<p>{e(g)}. {e(n)}</p></div>' for g, a, s, n in d["problemi"])}</div></div></section></html>''')
print("livelli", N, cnt)

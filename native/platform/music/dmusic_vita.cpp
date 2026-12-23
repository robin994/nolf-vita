// dmusic_vita.cpp -- la musica interattiva di NOLF senza DirectMusic.
//
// Il gioco parla con ILTDirectMusicMgr (src/LT2/sdk/inc/iltdirectmusic.h); qui
// c'è la stessa interfaccia sopra un lettore dei file originali: controllo
// .TXT (intensità, transizioni, motivi), segmenti .SGT, stili .STY e banchi
// .DLS. Il mixer (platform/miles) chiede i campioni con nolf_music_mix.
// Le regole di intensità e transizioni sono quelle di clientmusic.cpp.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <algorithm>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

extern "C" void nolf_log(const char*, ...);

namespace {

using std::string; using std::vector;
enum { RATE = 24000, SLICE = 64, VOICES = 48, PCHAN = 512, PPQ = 768 };
enum { INVALID, DEFAULT, IMMEDIATE, BEAT, MEASURE, GRID, SEGMENT };

string Upper(string s) { for (char& c : s) c = c == '/' ? '\\' : (char)toupper((unsigned char)c); return s; }

// ---- i file MUSIC\ dentro gli archivi ------------------------------------------
struct Entry { int rez; uint32_t pos, size; };
struct Archive
{
	vector<string> names; std::map<string, Entry> files;
	void Walk(FILE* f, int rez, uint32_t pos, uint32_t size, const string& dir, int depth)
	{
		if (depth > 8 || size > 8u << 20) return;
		vector<char> d(size + 1);
		if (fseek(f, pos, SEEK_SET) || fread(d.data(), 1, size, f) != size) return;
		for (uint32_t i = 0; i + 17 <= size;)
		{
			uint32_t h[4], keys = 0; char ext[5] = {};
			memcpy(h, &d[i], 16); i += 16;
			if (!h[0]) { if (i + 12 > size) return; for (int k = 0; k < 4; k++) ext[k] = d[i + 7 - k]; memcpy(&keys, &d[i + 8], 4); i += 12; }
			string name = Upper(&d[i]); i += name.size() + 1;
			if (h[0]) { if (depth || name == "MUSIC") Walk(f, rez, h[1], h[2], dir + name + "\\", depth + 1); continue; }
			i += strnlen(&d[i], size - i) + 1 + keys * 4;
			const char* e = ext; while (!*e && e < ext + 4) e++;
			if (depth) files[dir + name + "." + Upper(e)] = { rez, h[1], h[2] };
		}
	}
	void Open()
	{
		if (!names.empty()) return;
		names = { "NOLF.REZ", "NOLF2.REZ", "NOLFGOTY.REZ", "nolfu003.rez" };
		for (size_t r = 0; r < names.size(); r++)
		{
			FILE* f = fopen(names[r].c_str(), "rb");
			if (!f) continue;
			uint32_t h[3];
			if (!fseek(f, 127, SEEK_SET) && fread(h, 4, 3, f) == 3 && h[0] == 1) Walk(f, (int)r, h[1], h[2], "", 0);
			fclose(f);
		}
		nolf_log("musica: %u file negli archivi", (unsigned)files.size());
	}
	const Entry* Find(const string& name) const { auto i = files.find(Upper(name)); return i == files.end() ? nullptr : &i->second; }
	vector<uint8_t> Read(const string& name)
	{
		vector<uint8_t> v;
		const Entry* e = Find(name);
		FILE* f = e ? fopen(names[e->rez].c_str(), "rb") : nullptr;
		if (!f) return v;
		v.resize(e->size);
		if (fseek(f, e->pos, SEEK_SET) || fread(v.data(), 1, v.size(), f) != v.size()) v.clear();
		fclose(f);
		return v;
	}
} s_Arc;

// ---- RIFF -----------------------------------------------------------------------
struct Chunk { const uint8_t* p; uint32_t n; uint32_t id; };     // liste: id = il tipo della lista
#define ID(a) (uint32_t)((a)[0] | (a)[1] << 8 | (a)[2] << 16 | (uint32_t)(a)[3] << 24)
uint32_t U32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
uint16_t U16(const uint8_t* p) { uint16_t v; memcpy(&v, p, 2); return v; }
int32_t I32(const uint8_t* p) { return (int32_t)U32(p); }
int16_t I16(const uint8_t* p) { return (int16_t)U16(p); }
vector<Chunk> Children(const uint8_t* p, uint32_t n)
{
	vector<Chunk> v;
	for (uint32_t i = 0; i + 8 <= n;)
	{
		uint32_t id = U32(p + i), s = U32(p + i + 4);
		if (s > n - i - 8) s = n - i - 8;
		if ((id == ID("RIFF") || id == ID("LIST")) && s >= 4) v.push_back({ p + i + 12, s - 4, U32(p + i + 8) });
		else v.push_back({ p + i + 8, s, id });
		i += 8 + s + (s & 1);
	}
	return v;
}
vector<Chunk> Children(const Chunk& c) { return Children(c.p, c.n); }
string Text(const Chunk& c) { string s; for (uint32_t i = 0; i + 1 < c.n && U16(c.p + i); i += 2) s += (char)c.p[i]; return s; }

// ---- DLS ------------------------------------------------------------------------
struct Wsmp { bool set; int unity, fine, atten; uint32_t loopStart, loopLen; };
Wsmp ReadWsmp(const Chunk& c)
{
	Wsmp w = {};
	if (c.n < 20) return w;
	w.set = true; w.unity = U16(c.p + 4); w.fine = I16(c.p + 6); w.atten = I32(c.p + 8);
	uint32_t h = U32(c.p);
	if (U32(c.p + 16) && h + 16 <= c.n) { w.loopStart = U32(c.p + h + 8); w.loopLen = U32(c.p + h + 12); }
	return w;
}
struct Wave { vector<int16_t> pcm; int rate; Wsmp smp; };
struct Art   // tempi in secondi, livelli 0..1, altezze in centesimi
{
	float a1 = 0, d1 = 0, s1 = 1, r1 = 0, velA1 = 0, keyD1 = 0;
	float a2 = 0, d2 = 0, s2 = 1, r2 = 0, eg2Pitch = 0;
	float lfoHz = 5, lfoDelay = 0.01f, lfoPitch = 0, lfoAtt = 0, modPitch = 0, modAtt = 0, pan = 0, cutoff = 0;
	void Read(const Chunk& c)
	{
		if (c.n < 8) return;
		uint32_t h = U32(c.p), n = U32(c.p + 4);
		for (uint32_t i = 0; i < n && h + 12 * i + 12 <= c.n; i++)
		{
			const uint8_t* q = c.p + h + 12 * i;
			int src = U16(q), ctl = U16(q + 2), dst = U16(q + 4); int32_t raw = I32(q + 8);
			float v = raw / 65536.0f, sec = raw == (int32_t)0x80000000 ? 0 : powf(2, v / 1200);
			if (src == 0 && !ctl) switch (dst)
			{
				case 0x104: lfoHz = 440 * powf(2, (v - 6900) / 1200); break;
				case 0x105: lfoDelay = sec; break;
				case 0x206: a1 = sec; break; case 0x207: d1 = sec; break; case 0x209: r1 = sec; break; case 0x20a: s1 = v / 1000; break;
				case 0x30a: a2 = sec; break; case 0x30b: d2 = sec; break; case 0x30d: r2 = sec; break; case 0x30e: s2 = v / 1000; break;
				case 4: pan = v / 1000; break;
				case 0x500: cutoff = 440 * powf(2, (v - 6900) / 1200); break;
			}
			else if (src == 1) { if (dst == 3) (ctl == 0x81 ? modPitch : lfoPitch) = v; else if (dst == 1) (ctl == 0x81 ? modAtt : lfoAtt) = v / 10; }
			else if (src == 2 && dst == 0x206) velA1 = v;
			else if (src == 3 && dst == 0x207) keyD1 = v;
			else if (src == 5 && dst == 3) eg2Pitch = v;
		}
	}
};
struct Region { int lo, hi, vlo, vhi, group; Wsmp smp; uint32_t cue; Wave* wave; Art art; };
struct Inst { uint32_t bank, patch; vector<Region> reg; bool loaded; };
struct Bank { string name; vector<Inst> inst; std::map<uint32_t, std::unique_ptr<Wave>> waves; vector<uint32_t> cues; uint32_t pool; };

bool ReadBank(Bank& b)
{
	// Tutto tranne i campioni, che si leggono solo per gli strumenti usati.
	const Entry* e = s_Arc.Find(b.name);
	FILE* f = e ? fopen(s_Arc.names[e->rez].c_str(), "rb") : nullptr;
	if (!f) return false;
	for (uint32_t i = 12; i + 12 <= e->size;)
	{
		uint8_t h[12];
		if (fseek(f, e->pos + i, SEEK_SET) || fread(h, 1, 12, f) != 12) break;
		uint32_t id = U32(h), n = U32(h + 4), type = U32(h + 8);
		if (id == ID("LIST") && type == ID("wvpl")) b.pool = e->pos + i + 12;
		else if ((id == ID("LIST") && type == ID("lins")) || id == ID("ptbl"))
		{
			vector<uint8_t> d(n);
			fseek(f, e->pos + i + 8, SEEK_SET);
			if (n > 8u << 20 || fread(d.data(), 1, n, f) != n) break;
			if (id == ID("ptbl")) { uint32_t hs = U32(&d[0]), c = U32(&d[4]); for (uint32_t k = 0; k < c && hs + 4 * k + 4 <= n; k++) b.cues.push_back(U32(&d[hs + 4 * k])); }
			else for (Chunk& ci : Children(d.data() + 4, n - 4)) if (ci.id == ID("ins "))
			{
				Inst in = {}; Art art;
				vector<Chunk> k = Children(ci);
				for (Chunk& c : k) if (c.id == ID("lart")) for (Chunk& a : Children(c)) if (a.id == ID("art1") || a.id == ID("art2")) art.Read(a);
				for (Chunk& c : k)
				{
					if (c.id == ID("insh") && c.n >= 12) { in.bank = U32(c.p + 4); in.patch = U32(c.p + 8) & 127; }
					if (c.id == ID("lrgn")) for (Chunk& r : Children(c)) if (r.id == ID("rgn ") || r.id == ID("rgn2"))
					{
						Region g = {}; g.art = art; g.cue = ~0u; bool own = false;
						for (Chunk& x : Children(r))
						{
							if (x.id == ID("rgnh") && x.n >= 12) { g.lo = U16(x.p); g.hi = U16(x.p + 2); g.vlo = U16(x.p + 4); g.vhi = U16(x.p + 6); g.group = U16(x.p + 10); }
							if (x.id == ID("wsmp")) g.smp = ReadWsmp(x);
							if (x.id == ID("wlnk") && x.n >= 12) g.cue = U32(x.p + 8);
							if (x.id == ID("lart")) for (Chunk& a : Children(x)) if (a.id == ID("art1") || a.id == ID("art2")) { if (!own) { g.art = Art(); own = true; } g.art.Read(a); }
						}
						if (!g.vhi) g.vhi = 127;
						in.reg.push_back(g);
					}
				}
				b.inst.push_back(in);
			}
		}
		i += 8 + n + (n & 1);
	}
	fclose(f);
	return !b.inst.empty();
}

size_t LoadInst(Bank& b, Inst& in)
{
	if (in.loaded) return 0;
	in.loaded = true;
	const Entry* e = s_Arc.Find(b.name);
	FILE* f = fopen(s_Arc.names[e->rez].c_str(), "rb");
	if (!f) return 0;
	size_t total = 0;
	for (Region& r : in.reg)
	{
		if (r.cue >= b.cues.size()) continue;
		std::unique_ptr<Wave>& w = b.waves[r.cue];
		if (!w)
		{
			w.reset(new Wave());
			uint8_t h[12];
			uint32_t at = b.pool + b.cues[r.cue];
			if (fseek(f, at, SEEK_SET) || fread(h, 1, 12, f) != 12 || U32(h + 8) != ID("wave")) continue;
			uint32_t n = U32(h + 4);
			for (uint32_t i = 12; i < n + 8;)
			{
				if (fseek(f, at + i, SEEK_SET) || fread(h, 1, 8, f) != 8) break;
				uint32_t id = U32(h), s = U32(h + 4); uint8_t d[64];
				if (id == ID("fmt ") && s <= 64 && fread(d, 1, s, f) == s) w->rate = (int)U32(d + 4);
				if (id == ID("wsmp") && s <= 64 && fread(d, 1, s, f) == s) w->smp = ReadWsmp({ d, s, id });
				if (id == ID("data") && s < 16u << 20) { w->pcm.resize(s / 2 + 2); if (fread(w->pcm.data(), 1, s & ~1u, f) != (s & ~1u)) w->pcm.clear(); total += s; }
				i += 8 + s + (s & 1);
			}
		}
		if (w->pcm.size() > 4 && w->rate) r.wave = w.get();
	}
	fclose(f);
	return total;
}

// ---- stili e segmenti -------------------------------------------------------------
struct TimeSig { int beats, unit, grids; int Beat() const { return PPQ * 4 / (unit ? unit : 256); } int Measure() const { return Beat() * beats; } };
TimeSig ReadSig(const uint8_t* p) { TimeSig t = { p[0] ? p[0] : 4, p[1], U16(p + 2) ? U16(p + 2) : 1 }; return t; }
int GridTime(const TimeSig& t, int grid) { return grid / t.grids * t.Beat() + grid % t.grids * t.Beat() / t.grids; }

struct Ref { Bank* bank; Inst* inst; };
struct BandInst { int chan, flags, pan, volume, transpose, bend; string file; uint32_t patch; Ref ref; };
struct Band { string name; vector<BandInst> inst; };
struct Note { int time, dur; uint32_t var; int value, vel, velRange, mode; };
struct Curve { int time, dur; uint32_t var; int from, to, reset, type, shape, cc, flags; };
struct Part { uint8_t guid[16]; TimeSig sig; uint32_t choice[32]; int measures, mode; vector<Note> notes; vector<Curve> curves; };
struct PartRef { int part, chan, lock, level, random; };
struct Pattern { string name; TimeSig sig; int lo, hi, emb, measures; vector<PartRef> parts; int repeats, start, loopA, loopB; };
struct Style { string name; TimeSig sig; double tempo; vector<Part> parts; vector<Pattern> pat; vector<Band> bands; vector<unsigned> seq; };
struct Sub { uint32_t chord, scale, levels; int root; };
struct Chord { int time; vector<Sub> sub; };
struct Seq { int time, dur, chan; uint8_t st, b1, b2; };
struct Seg
{
	string name; int repeats, length; TimeSig sig; Style* style;
	vector<std::pair<int, double>> tempo; vector<std::pair<int, int>> groove; vector<std::pair<int, Band>> bands;
	vector<Chord> chords; vector<Seq> seq; std::vector<std::pair<int, std::pair<int, int>>> mutes;
};

Band ReadBand(const Chunk& c)
{
	Band b;
	for (Chunk& x : Children(c))
	{
		if (x.id == ID("UNFO")) for (Chunk& y : Children(x)) if (y.id == ID("UNAM")) b.name = Text(y);
		if (x.id == ID("lbil")) for (Chunk& y : Children(x)) if (y.id == ID("lbin"))
		{
			BandInst i = {};
			for (Chunk& z : Children(y))
			{
				if (z.id == ID("bins") && z.n >= 36) { i.patch = U32(z.p); i.chan = (int)U32(z.p + 24); i.flags = (int)U32(z.p + 28); i.pan = z.p[32]; i.volume = z.p[33]; i.transpose = I16(z.p + 34); i.bend = z.n >= 42 && i.flags & 0x2000 ? I16(z.p + 40) : 2; }
				if (z.id == ID("DMRF")) for (Chunk& w : Children(z)) if (w.id == ID("file")) i.file = Text(w);
			}
			b.inst.push_back(i);
		}
	}
	return b;
}

struct Level
{
	string dir;
	std::map<string, std::unique_ptr<Bank>> banks; std::map<string, std::unique_ptr<Style>> styles; std::map<string, std::unique_ptr<Seg>> segs;
	struct Intensity { int loops, next; vector<Seg*> list; };
	struct Trans { int enact; Seg* seg; };
	struct Motif { Style* style; Pattern* pat; int enact; };
	vector<Intensity> inten; std::map<std::pair<int, int>, Trans> trans; std::map<string, Motif> motifs;
	int initial = 0, volume = 0; bool reverb = false; float mix = -10, time = 1000;
	size_t bytes = 0;

	string Path(string f)
	{
		size_t s = f.find_last_of("\\/"); if (s != string::npos) f = f.substr(s + 1);
		f = Upper(f);
		if (s_Arc.Find(dir + f)) return dir + f;
		for (auto& e : s_Arc.files) if (e.first.size() > f.size() && e.first.compare(e.first.size() - f.size(), string::npos, f) == 0 && e.first[e.first.size() - f.size() - 1] == '\\') return e.first;
		return dir + f;
	}
	void Resolve(Band& b)
	{
		for (BandInst& i : b.inst)
		{
			if (i.file.empty()) continue;
			string p = Path(i.file);
			std::unique_ptr<Bank>& k = banks[p];
			if (!k) { k.reset(new Bank()); k->name = p; if (!ReadBank(*k)) nolf_log("musica: banco %s non leggibile", p.c_str()); }
			uint32_t bank = i.patch >> 8 & 0x7f7f; bool drum = i.patch >> 31;
			for (Inst& n : k->inst) if ((n.bank & 0x7f7f) == bank && n.patch == (i.patch & 127) && (n.bank >> 31) == drum) { i.ref = { k.get(), &n }; break; }
			if (i.ref.inst) bytes += LoadInst(*k, *i.ref.inst); // un banco senza lo strumento chiesto resta muto, come in DirectMusic
		}
	}
	Style* GetStyle(const string& file)
	{
		string p = Path(file);
		auto it = styles.find(p);
		if (it != styles.end()) return it->second.get();
		vector<uint8_t> d = s_Arc.Read(p);
		if (d.size() < 12) { nolf_log("musica: stile %s assente", p.c_str()); styles[p] = nullptr; return nullptr; }
		std::unique_ptr<Style> s(new Style()); s->name = p; s->tempo = 120; s->sig = { 4, 4, 4 };
		vector<Chunk> top = Children(d.data() + 12, (uint32_t)d.size() - 12);
		for (Chunk& c : top) if (c.id == ID("part"))
		{
			Part q = {};
			for (Chunk& x : Children(c))
			{
				if (x.id == ID("prth") && x.n >= 151) { q.sig = ReadSig(x.p); memcpy(q.choice, x.p + 4, 128); memcpy(q.guid, x.p + 132, 16); q.measures = U16(x.p + 148); q.mode = x.p[150]; }
				if (x.id == ID("note") && x.n > 4)
					for (uint32_t z = U32(x.p), i = 4; z >= 22 && i + z <= x.n; i += z)
					{
						const uint8_t* n = x.p + i;
						q.notes.push_back({ GridTime(q.sig, I32(n)) + I16(n + 12), I32(n + 8), U32(n + 4), U16(n + 14), n[16], n[19], n[21] });
					}
				if (x.id == ID("crve") && x.n > 4)
					for (uint32_t z = U32(x.p), i = 4; z >= 28 && i + z <= x.n; i += z)
					{
						const uint8_t* n = x.p + i;
						if (n[24] == 3 || n[24] == 4) q.curves.push_back({ GridTime(q.sig, I32(n)) + I16(n + 16), I32(n + 8), U32(n + 4), I16(n + 18), I16(n + 20), I16(n + 22), n[24], n[25], n[26], n[27] });
					}
			}
			s->parts.push_back(std::move(q));
		}
		for (Chunk& c : top)
		{
			if (c.id == ID("styh") && c.n >= 12) { s->sig = ReadSig(c.p); memcpy(&s->tempo, c.p + 4, 8); }
			if (c.id == ID("DMBD")) s->bands.push_back(ReadBand(c));
			if (c.id == ID("pttn"))
			{
				Pattern p = {};
				for (Chunk& x : Children(c))
				{
					if (x.id == ID("ptnh") && x.n >= 10) { p.sig = ReadSig(x.p); p.lo = x.p[4]; p.hi = x.p[5]; p.emb = U16(x.p + 6); p.measures = U16(x.p + 8); }
					if (x.id == ID("UNFO")) for (Chunk& y : Children(x)) if (y.id == ID("UNAM")) p.name = Text(y);
					if (x.id == ID("mtfs") && x.n >= 16) { p.repeats = I32(x.p); p.start = I32(x.p + 4); p.loopA = I32(x.p + 8); p.loopB = I32(x.p + 12); }
					if (x.id == ID("pref")) for (Chunk& y : Children(x)) if (y.id == ID("prfc") && y.n >= 22)
						for (size_t k = 0; k < s->parts.size(); k++) if (!memcmp(s->parts[k].guid, y.p, 16)) { p.parts.push_back({ (int)k, U16(y.p + 16), y.p[18], y.p[19], y.p[21] }); break; }
				}
				s->pat.push_back(std::move(p));
			}
		}
		for (Band& b : s->bands) Resolve(b);
		s->seq.resize(s->parts.size());
		return (styles[p] = std::move(s)).get();
	}
	Seg* GetSeg(const string& file)
	{
		string p = Path(file);
		auto it = segs.find(p);
		if (it != segs.end()) return it->second.get();
		vector<uint8_t> d = s_Arc.Read(p);
		if (d.size() < 12) { nolf_log("musica: segmento %s assente", p.c_str()); segs[p] = nullptr; return nullptr; }
		std::unique_ptr<Seg> s(new Seg()); s->name = p; s->repeats = 0; s->length = 3072; s->style = nullptr; s->sig = { 0, 4, 4 };
		for (Chunk& c : Children(d.data() + 12, (uint32_t)d.size() - 12))
		{
			if (c.id == ID("segh") && c.n >= 8) { s->repeats = I32(c.p); s->length = std::max(1, I32(c.p + 4)); }
			if (c.id == ID("trkl")) for (Chunk& t : Children(c)) for (Chunk& x : Children(t))
			{
				uint32_t z = x.n >= 4 ? U32(x.p) : 0;
				if (x.id == ID("cmnd")) { for (uint32_t i = 4; z >= 10 && i + z <= x.n; i += z) if (x.p[i + 7] == 0) s->groove.push_back({ I32(x.p + i), x.p[i + 8] }); }
				else if (x.id == ID("tetr")) { for (uint32_t i = 4; z >= 16 && i + z <= x.n; i += z) { double v; memcpy(&v, x.p + i + 8, 8); s->tempo.push_back({ I32(x.p + i), v }); } }
				else if (x.id == ID("tims") || x.id == ID("TIMS")) { const uint8_t* q = nullptr; if (x.id == ID("tims") && x.n >= 12) q = x.p + 8; else for (Chunk& y : Children(x)) if (y.id == ID("tims") && y.n >= 12) q = y.p + 8; if (q) s->sig = ReadSig(q); }
				else if (x.id == ID("mute")) { for (uint32_t i = 4; z >= 12 && i + z <= x.n; i += z) s->mutes.push_back({ I32(x.p + i), { I32(x.p + i + 4), I32(x.p + i + 8) } }); }
				else if (x.id == ID("sttr")) { for (Chunk& y : Children(x)) if (y.id == ID("strf")) for (Chunk& w : Children(y)) if (w.id == ID("DMRF")) for (Chunk& v : Children(w)) if (v.id == ID("file") && !s->style) s->style = GetStyle(Text(v)); }
				else if (x.id == ID("DMBT")) { for (Chunk& y : Children(x)) if (y.id == ID("lbdl")) for (Chunk& w : Children(y)) if (w.id == ID("lbnd")) { int at = 0; for (Chunk& v : Children(w)) { if (v.id == ID("bdih") || v.id == ID("bd2h")) at = I32(v.p); if (v.id == ID("DMBD")) { Band b = ReadBand(v); Resolve(b); s->bands.push_back({ at, std::move(b) }); } } } }
				else if (x.id == ID("cord")) { for (Chunk& y : Children(x)) if (y.id == ID("crdb") && y.n > 8)
				{
					uint32_t cs = U32(y.p); if (cs + 12 > y.n) continue;
					Chord k; k.time = I32(y.p + 4 + 32);
					uint32_t n = U32(y.p + 4 + cs), ss = U32(y.p + 8 + cs);
					for (uint32_t i = 0; i < n && ss >= 17 && 12 + cs + ss * (i + 1) <= y.n; i++) { const uint8_t* q = y.p + 12 + cs + ss * i; k.sub.push_back({ U32(q), U32(q + 4), U32(q + 12), q[16] }); }
					if (!k.sub.empty()) s->chords.push_back(k);
				} }
				else if (x.id == ID("seqt")) { for (Chunk& y : Children(x)) if (y.id == ID("evtl") && y.n > 4) for (uint32_t w = U32(y.p), i = 4; w >= 17 && i + w <= y.n; i += w) s->seq.push_back({ I32(y.p + i) + I16(y.p + i + 12), I32(y.p + i + 4), I32(y.p + i + 8), y.p[i + 14], y.p[i + 15], y.p[i + 16] }); }
			}
		}
		if (!s->sig.beats) s->sig = s->style ? s->style->sig : TimeSig{ 4, 4, 4 };
		return (segs[p] = std::move(s)).get();
	}
	static int Enact(const string& s)
	{
		static const char* const n[] = { "INVALID", "DEFAULT", "IMMEDIATE", "BEAT", "MEASURE", "GRID", "SEGMENT" };
		string u = Upper(s); if (u.compare(0, 4, "NEXT") == 0) u = u.substr(4);
		if (u == "IMMEDIATLY") return IMMEDIATE;
		for (int i = 0; i < 7; i++) if (u == n[i]) return i;
		return DEFAULT;
	}
	bool Load(const char* sDir, const char* sFile)
	{
		dir = Upper(sDir); while (!dir.empty() && dir.back() == '\\') dir.pop_back(); dir += "\\";
		vector<uint8_t> d = s_Arc.Read(dir + Upper(sFile));
		if (d.empty()) { nolf_log("musica: %s%s assente", dir.c_str(), sFile); return false; }
		d.push_back('\n');
		string line;
		for (uint8_t c : d)
		{
			if (c != '\n') { line += (char)c; continue; }
			size_t sc = line.find(';'); if (sc != string::npos) line.resize(sc);
			vector<string> t; string w;
			for (char k : line + " ") if (k == ' ' || k == '\t' || k == ',' || k == '\r') { if (!w.empty()) t.push_back(w); w.clear(); } else w += k;
			line.clear();
			if (t.size() < 2) continue;
			string k = Upper(t[0]); int n = atoi(t[1].c_str());
			if (k == "NUMINTENSITIES") inten.resize(std::max(0, std::min(n, 255)) + 1);
			else if (k == "INITIALINTENSITY") initial = n; else if (k == "INITIALVOLUME") volume = n;
			else if (k == "REVERB") reverb = Upper(t[1]) == "ON"; else if (k == "REVERBMIX") mix = (float)atof(t[1].c_str()); else if (k == "REVERBTIME") time = (float)atof(t[1].c_str());
			else if (k == "STYLE") GetStyle(t[1]);
			else if (k == "INTENSITY" && t.size() >= 4 && n > 0 && n < (int)inten.size()) { Intensity& q = inten[n]; q.loops = atoi(t[2].c_str()); q.next = atoi(t[3].c_str()); for (size_t i = 4; i < t.size(); i++) if (Seg* s = GetSeg(t[i])) q.list.push_back(s); }
			else if (k == "TRANSITION" && t.size() >= 4) { Trans r = { Enact(t[3]), nullptr }; if (t.size() >= 6 && Upper(t[4]) == "MANUAL") r.seg = GetSeg(t[5]); trans[{ n, atoi(t[2].c_str()) }] = r; }
			else if (k == "SECONDARYSEGMENT") GetSeg(t[1]);
			else if (k == "MOTIF" && t.size() >= 3) if (Style* s = GetStyle(t[1])) for (Pattern& p : s->pat) if (p.emb & 16 && Upper(p.name) == Upper(t[2])) motifs[Upper(t[2])] = { s, &p, t.size() > 3 ? Enact(t[3]) : MEASURE };
		}
		return inten.size() > 1;
	}
};

// ---- esecuzione -------------------------------------------------------------------
enum { EV_NOTE, EV_CC, EV_BEND, EV_CURVE, EV_BAND, EV_MUTE };
struct Event { int type; int64_t at; int dur, chan, a, b; const Curve* curve; const BandInst* band; };
struct Playing { Seg* seg; Pattern* motif; int64_t start, end; vector<Event> ev; size_t i; int left; int id; };
struct Chan { Inst* inst; float vol, exp, pan; int transpose, bend, range, mod, to; bool pedal; struct { const Curve* c; int64_t at; } curve[4]; float glVol; };
struct Voice
{
	bool on, held, off; int chan, owner; int note; int64_t end; const Region* r;
	uint32_t pos; uint32_t frac; uint32_t loopA, loopB, len; const int16_t* pcm;
	float gl, gr, amp, pitch, lp, k; float env, e2, lfo, age; int st, st2; float att, dec, att2;
};

std::mutex s_Mtx;
std::unique_ptr<Level> s_Lv;
bool s_bPlaying, s_bPaused; float s_fMaster = 1;
double s_Tick, s_Tempo = 120; int s_nId;
Chan s_Ch[PCHAN]; Voice s_V[VOICES];
std::unique_ptr<Playing> s_Main; vector<std::unique_ptr<Playing>> s_Side;
int s_nCur, s_nLoops; vector<Seg*> s_Queue; size_t s_nQ;
bool s_bSwitch; int64_t s_SwitchAt; vector<std::pair<int, Level::Motif>> s_WaitMotif;
unsigned s_Seed = 1;
unsigned Rand() { s_Seed = s_Seed * 1103515245 + 12345; return s_Seed >> 16 & 0x7fff; }

int ToMidi(const Seg* s, int t, int value, int mode, int level)
{
	if (!mode) return value & 0x7f;
	Sub u = { 0x91, 0xab5ab5, ~0u, 12 };
	if (s) for (const Chord& c : s->chords) if (c.time <= t) { u = c.sub[0]; for (const Sub& x : c.sub) if (x.levels >> level & 1) { u = x; break; } }
	int root = (mode & 2 ? u.root : 12) - 12, oct = value >> 12, ci = value >> 8 & 15, si = value >> 4 & 15, acc = value & 15;
	if (acc & 8) acc -= 16;
	int bits[24], n = 0, add = 0;
	if (mode & 8) { for (int i = 0; i < 24; i++) if (u.chord >> i & 1) bits[n++] = i; if (n) add = bits[ci % n] + ci / n * 12; }
	int base = mode & 2 ? u.root : 0;
	for (int k = 0; si > 0 && k < 128; k++) { add++; if (u.scale >> ((base + add) % 12) & 1) si--; }
	return oct * 12 + root + add + acc;
}

void AddPattern(Playing& p, Style* s, const Pattern& pat, const Seg* seg, int64_t base, int from, int limit)
{
	int len = std::max(1, pat.measures * pat.sig.Measure()), locks[256]; memset(locks, -1, sizeof locks);
	for (const PartRef& r : pat.parts)
	{
		const Part& q = s->parts[r.part];
		int en[32], n = 0;
		for (int i = 0; i < 32; i++) if (q.choice[i] & 0x1fffffff) en[n++] = i;
		if (!n || r.chan >= PCHAN) continue;
		int v = -1;
		if (r.lock && locks[r.lock] >= 0) v = locks[r.lock];
		if (v < 0 || !(q.choice[v] & 0x1fffffff)) v = en[(r.random ? Rand() : s->seq[r.part]++) % n];
		if (r.lock) locks[r.lock] = v;
		int plen = std::max(1, q.measures * q.sig.Measure());
		for (int at = 0; at < len; at += plen)
		{
			for (const Note& o : q.notes) if (o.var >> v & 1)
			{
				int t = from + at + o.time;
				if (at + o.time >= len || t >= limit) continue;
				int mode = o.mode & 16 ? q.mode : o.mode, vel = o.vel;
				if (o.velRange) vel += (int)(Rand() % (o.velRange + 1)) - o.velRange / 2;
				p.ev.push_back({ EV_NOTE, base + t, o.dur, r.chan, ToMidi(seg, t, o.value, mode, r.level), std::max(1, std::min(vel, 127)), nullptr, nullptr });
			}
			for (const Curve& o : q.curves) if (o.var >> v & 1)
			{
				int t = from + at + o.time;
				if (at + o.time < len && t < limit) p.ev.push_back({ EV_CURVE, base + t, o.dur, r.chan, 0, 0, &o, nullptr });
			}
		}
	}
}
void Sort(Playing& p) { std::stable_sort(p.ev.begin(), p.ev.end(), [](const Event& a, const Event& b) { return a.at < b.at || (a.at == b.at && a.type > b.type); }); }

void Expand(Playing& p, int64_t base)
{
	Seg* s = p.seg;
	p.ev.erase(p.ev.begin(), p.ev.begin() + p.i); p.i = 0;
	p.start = base; p.end = base + s->length;
	for (auto& b : s->bands) for (BandInst& i : b.second.inst) if (i.chan < PCHAN) p.ev.push_back({ EV_BAND, base + std::max(0, b.first), 0, i.chan, 0, 0, nullptr, &i });
	for (auto& m : s->mutes) if (m.second.first < PCHAN) p.ev.push_back({ EV_MUTE, base + m.first, 0, m.second.first, m.second.second, 0, nullptr, nullptr });
	for (Seq& q : s->seq) if (q.chan < PCHAN)
	{
		int k = q.st & 0xf0;
		if (k == 0x90) p.ev.push_back({ EV_NOTE, base + q.time, q.dur, q.chan, q.b1, q.b2, nullptr, nullptr });
		if (k == 0xb0) p.ev.push_back({ EV_CC, base + q.time, 0, q.chan, q.b1, q.b2, nullptr, nullptr });
		if (k == 0xe0) p.ev.push_back({ EV_BEND, base + q.time, 0, q.chan, q.b1 | q.b2 << 7, 0, nullptr, nullptr });
	}
	if (s->style) for (int t = 0; t < s->length;)
	{
		int g = 1, next = s->length;
		for (auto& c : s->groove) { if (c.first <= t) g = c.second; else next = std::min(next, c.first); }
		vector<const Pattern*> m;
		for (const Pattern& x : s->style->pat) if (!x.emb && x.lo <= g && g <= x.hi && x.measures) m.push_back(&x);
		if (m.empty()) { t = next; continue; }
		const Pattern* x = m[Rand() % m.size()];
		AddPattern(p, s->style, *x, s, base, t, s->length);
		t += std::max(1, x->measures * x->sig.Measure());
	}
	Sort(p);
}

void StopNotes(int owner) { for (Voice& v : s_V) if (v.on && v.owner == owner) { v.off = true; v.held = false; } }
void StartMain(Seg* s, int64_t at)
{
	s_Main.reset(new Playing()); s_Main->seg = s; s_Main->left = s->repeats; s_Main->i = 0; s_Main->id = 1;
	s_Tempo = s->style ? s->style->tempo : s_Tempo;
	Expand(*s_Main, at);
}
void Fill() { s_Queue = s_Lv->inten[s_nCur].list; s_nQ = 0; }
void NextMain(int64_t at)
{
	for (int guard = 0; guard < 8; guard++)
	{
		if (s_nQ < s_Queue.size()) { StartMain(s_Queue[s_nQ++], at); return; }
		if (s_nCur <= 0 || s_nCur >= (int)s_Lv->inten.size()) break;
		Level::Intensity& n = s_Lv->inten[s_nCur];
		if (s_nLoops) { if (s_nLoops > 0) s_nLoops--; Fill(); if (s_Queue.empty()) break; }
		else if (n.next > 0 && n.next < (int)s_Lv->inten.size()) { s_nCur = n.next; s_nLoops = s_Lv->inten[s_nCur].loops; Fill(); }
		else { s_nCur = 0; break; }
	}
	s_Main.reset();
}
int64_t Boundary(int enact)
{
	int64_t now = (int64_t)ceil(s_Tick);
	if (!s_Main || enact == IMMEDIATE) return now;
	const TimeSig& g = s_Main->seg->sig;
	int64_t u = enact == BEAT ? g.Beat() : enact == GRID ? std::max(1, g.Beat() / g.grids) : enact == SEGMENT ? 0 : g.Measure();
	if (enact == SEGMENT) return s_Main->end;
	int64_t t = s_Main->start + (now - s_Main->start + u - 1) / u * u;
	return std::min(t, s_Main->end);
}

void NoteOn(int owner, int c, int note, int vel, int64_t end)
{
	Chan& h = s_Ch[c];
	if (h.to != c) { if (h.to < 0) return; return NoteOn(owner, h.to, note, vel, end); }
	note += h.transpose;
	if (!h.inst || note < 0 || note > 127) return;
	for (const Region& r : h.inst->reg) if (r.wave && note >= r.lo && note <= r.hi && vel >= r.vlo && vel <= r.vhi)
	{
		if (r.group) for (Voice& v : s_V) if (v.on && v.chan == c && v.r->group == r.group && v.note != note) v.off = true, v.held = false, v.st = 4;
		Voice* b = nullptr;
		for (Voice& v : s_V) if (!v.on) { b = &v; break; }
		if (!b) { b = &s_V[0]; for (Voice& v : s_V) if ((v.off != b->off ? v.off : v.env * v.amp < b->env * b->amp)) b = &v; }
		const Wsmp& s = r.smp.set ? r.smp : r.wave->smp; const Art& a = r.art;
		Voice& v = *b; memset(&v, 0, sizeof v);
		v.on = true; v.chan = c; v.owner = owner; v.note = note; v.end = end; v.r = &r;
		v.pcm = r.wave->pcm.data(); v.len = (uint32_t)r.wave->pcm.size() - 2;
		if (s.loopLen && s.loopStart + s.loopLen <= v.len) { v.loopA = s.loopStart; v.loopB = s.loopStart + s.loopLen; }
		v.pitch = (note - (s.set ? s.unity : 60)) * 100.0f + (s.set ? s.fine : 0);
		v.k = (float)r.wave->rate / RATE;
		float f = vel / 127.0f; v.amp = f * f * powf(10, -s.atten / 655360.0f / 20);
		if (s.atten < 0) v.amp = f * f * powf(10, s.atten / 655360.0f / 20);
		v.att = a.a1 * (a.velA1 ? powf(2, a.velA1 * vel / 128 / 1200) : 1); v.dec = a.d1 * (a.keyD1 ? powf(2, a.keyD1 * note / 128 / 1200) : 1);
		v.att2 = a.a2; v.lp = a.cutoff && a.cutoff < RATE * 0.4f ? 1 - expf(-2 * (float)M_PI * a.cutoff / RATE) : 0; v.gl = -1;
		return;
	}
}
float Shape(int s, float x) { return s == 1 ? 1 : s == 2 ? x * x : s == 3 ? sqrtf(x) : s == 4 ? (sinf((x - 0.5f) * (float)M_PI) + 1) / 2 : x; }
void Control(int c, int cc, int v)
{
	Chan& h = s_Ch[c];
	if (cc == 7) h.vol = v / 127.0f; else if (cc == 11) h.exp = v / 127.0f; else if (cc == 10) h.pan = v / 127.0f; else if (cc == 1) h.mod = v;
	else if (cc == 64) { h.pedal = v >= 64; if (!h.pedal) for (Voice& x : s_V) if (x.on && x.chan == c && x.held) { x.held = false; x.off = true; } }
}
int Slot(const Curve* c) { return c->type == 3 ? 0 : c->cc == 7 ? 1 : c->cc == 11 ? 2 : 3; }
void Fire(Playing& p)
{
	for (; p.i < p.ev.size() && p.ev[p.i].at <= (int64_t)s_Tick; p.i++)
	{
		const Event& e = p.ev[p.i]; Chan& h = s_Ch[e.chan];
		switch (e.type)
		{
			case EV_NOTE: NoteOn(p.id, e.chan, e.a, e.b, e.at + e.dur); break;
			case EV_CC: Control(e.chan, e.a, e.b); break;
			case EV_BEND: h.bend = e.a - 8192; break;
			case EV_MUTE: h.to = e.a < 0 ? -1 : e.a < PCHAN ? e.a : e.chan; break;
			case EV_CURVE: { auto& k = h.curve[Slot(e.curve)]; k.c = e.curve; k.at = e.at; break; }
			case EV_BAND:
				if (e.band->ref.inst) h.inst = e.band->ref.inst;
				if (e.band->flags & 0x20) h.pan = e.band->pan / 127.0f;
				if (e.band->flags & 0x40) h.vol = e.band->volume / 127.0f;
				if (e.band->flags & 0x80) h.transpose = e.band->transpose;
				h.range = e.band->bend ? e.band->bend : 2;
				break;
		}
	}
}

void ResetChannels() { for (int i = 0; i < PCHAN; i++) { memset(&s_Ch[i], 0, sizeof(Chan)); s_Ch[i].vol = 100 / 127.0f; s_Ch[i].exp = 1; s_Ch[i].pan = 0.5f; s_Ch[i].range = 2; s_Ch[i].to = i; } }

void Sequence()
{
	if (s_bSwitch && s_Tick >= s_SwitchAt)
	{
		s_bSwitch = false; StopNotes(1);
		for (Chan& h : s_Ch) { h.pedal = false; for (auto& k : h.curve) { if (k.c && k.c->flags & 1) { if (k.c->type == 3) h.bend = k.c->reset - 8192; else Control((int)(&h - s_Ch), k.c->cc, k.c->reset); } k.c = nullptr; } }
		NextMain(s_SwitchAt);
	}
	if (s_Main && s_Tick >= s_Main->end)
	{
		int64_t at = s_Main->end;
		Fire(*s_Main);
		if (s_Main->left > 0) { s_Main->left--; Expand(*s_Main, at); } else NextMain(at);
	}
	if (s_Main)
	{
		for (auto& t : s_Main->seg->tempo) if (s_Main->start + t.first <= s_Tick && t.second > 1) s_Tempo = t.second;
		Fire(*s_Main);
	}
	for (size_t i = 0; i < s_Side.size();)
	{
		Playing& p = *s_Side[i];
		if (p.start <= s_Tick) Fire(p);
		if (s_Tick >= p.end) s_Side.erase(s_Side.begin() + i); else i++;
	}
	for (int c = 0; c < PCHAN; c++) for (auto& k : s_Ch[c].curve) if (k.c)
	{
		float x = k.c->dur > 0 ? (float)(s_Tick - k.at) / k.c->dur : 1; bool done = x >= 1; if (done) x = 1; if (x < 0) x = 0;
		float v = k.c->from + (k.c->to - k.c->from) * (done ? 1 : Shape(k.c->shape, x));
		if (k.c->type == 3) s_Ch[c].bend = (int)v - 8192; else Control(c, k.c->cc, (int)v);
		if (done) k.c = nullptr;
	}
}

// Riverbero di Schroeder: quattro pettini e due passa-tutto per lato.
struct Reverb
{
	static constexpr int L[2][6] = { { 713, 811, 887, 971, 241, 83 }, { 733, 829, 907, 991, 251, 89 } };
	float buf[2][6][1000]; int at[2][6]; float lp[2][4], g[4], wet; bool on;
	void Set(bool b, float mix, float ms) { memset(this, 0, sizeof *this); on = b; wet = powf(10, mix / 20); for (int i = 0; i < 4; i++) g[i] = powf(10, -3 * (L[0][i] / (float)RATE) / std::max(0.1f, ms / 1000)); }
	void Run(const float* in, float* out, int n)
	{
		for (int s = 0; s < 2; s++) for (int i = 0; i < n; i++)
		{
			float x = (in[i * 2] + in[i * 2 + 1]) * 0.25f, y = 0;
			for (int c = 0; c < 4; c++) { float& b = buf[s][c][at[s][c]]; y += b; lp[s][c] = b * 0.6f + lp[s][c] * 0.4f; b = x + lp[s][c] * g[c]; if (++at[s][c] == L[s][c]) at[s][c] = 0; }
			for (int c = 4; c < 6; c++) { float& b = buf[s][c][at[s][c]]; float z = b - 0.5f * y; b = y + 0.5f * z; y = z; if (++at[s][c] == L[s][c]) at[s][c] = 0; }
			out[i * 2 + s] += y * wet;
		}
	}
} s_Rev;
constexpr int Reverb::L[2][6];

void RenderVoice(Voice& v, float* out)
{
	const Art& a = v.r->art; const Chan& h = s_Ch[v.chan]; const float dt = SLICE / (float)RATE;
	if (!v.off && !v.held && s_Tick >= v.end) { if (h.pedal) v.held = true; else v.off = true; }
	if (v.held && !h.pedal) v.off = true;
	// Inviluppo 1: attacco lineare in ampiezza, decadimento e rilascio lineari in dB (96 dB nel tempo indicato).
	if (v.off && v.st < 3) v.st = 3;
	switch (v.st)
	{
		case 0: v.env = v.att > dt ? v.env + dt / v.att : 1; if (v.env >= 1) { v.env = 1; v.st = 1; } break;
		case 1: { float s = a.s1 >= 1 ? 1 : a.s1 <= 0 ? 0 : powf(10, -96 * (1 - a.s1) / 20); v.env = v.dec > dt ? v.env * powf(10, -4.8f * dt / v.dec) : s; if (v.env <= s) { v.env = s; v.st = 2; } break; }
		case 3: v.env = a.r1 > 0.01f ? v.env * powf(10, -4.8f * dt / a.r1) : v.env * 0.3f; break;
		case 4: v.env *= 0.2f; break;
	}
	if (v.env < 0.0004f && v.st) { v.on = false; return; }
	if (a.eg2Pitch) switch (v.off ? 3 : v.st2)
	{
		case 0: v.e2 = v.att2 > dt ? v.e2 + dt / v.att2 : 1; if (v.e2 >= 1) { v.e2 = 1; v.st2 = 1; } break;
		case 1: v.e2 = a.d2 > dt ? v.e2 - dt / a.d2 : a.s2; if (v.e2 <= a.s2) { v.e2 = a.s2; v.st2 = 2; } break;
		case 3: v.e2 = a.r2 > dt ? std::max(0.0f, v.e2 - dt / a.r2) : 0; break;
	}
	v.age += dt;
	float lfo = 0, mp = a.lfoPitch + a.modPitch * h.mod / 127, ma = a.lfoAtt + a.modAtt * h.mod / 127;
	if ((mp || ma) && v.age > a.lfoDelay) { lfo = sinf(2 * (float)M_PI * v.lfo); v.lfo += a.lfoHz * dt; if (v.lfo >= 1) v.lfo -= 1; }
	float cents = v.pitch + h.bend / 8192.0f * h.range * 100 + mp * lfo + a.eg2Pitch * v.e2;
	uint32_t step = (uint32_t)(v.k * powf(2, cents / 1200) * 65536);
	float g = v.amp * v.env * h.vol * h.vol * h.exp * h.exp * (ma ? powf(10, ma * lfo / 20) : 1), pan = std::max(0.0f, std::min(1.0f, h.pan + a.pan));
	float tl = g * cosf(pan * (float)M_PI / 2), tr = g * sinf(pan * (float)M_PI / 2);
	if (v.gl < 0) { v.gl = v.st ? tl : 0; v.gr = v.st ? tr : 0; v.k = v.k; }
	float l = v.gl, r = v.gr, dl = (tl - l) / SLICE, dr = (tr - r) / SLICE; static float s_Lp[VOICES]; float& z = s_Lp[&v - s_V]; if (v.age <= dt * 1.5f) z = 0;
	uint32_t pos = v.pos, fr = v.frac, end = v.loopB ? v.loopB : v.len;
	for (int i = 0; i < SLICE; i++)
	{
		if (pos >= end) { if (!v.loopB) { v.on = false; break; } pos = v.loopA + (pos - v.loopA) % (v.loopB - v.loopA); }
		int s0 = v.pcm[pos], s1 = v.loopB && pos + 1 >= v.loopB ? v.pcm[v.loopA] : v.pcm[pos + 1];
		float x = s0 + (s1 - s0) * (fr * (1 / 65536.0f));
		if (v.lp) { z += (x - z) * v.lp; x = z; }
		out[i * 2] += x * l; out[i * 2 + 1] += x * r; l += dl; r += dr;
		fr += step; pos += fr >> 16; fr &= 0xffff;
	}
	v.pos = pos; v.frac = fr; v.gl = tl; v.gr = tr;
}

// ---- interfaccia -------------------------------------------------------------------
struct Mgr   // stesso ordine di ILTDirectMusicMgr
{
	virtual int Init() { std::lock_guard<std::mutex> l(s_Mtx); s_Arc.Open(); return s_Arc.files.empty(); }
	virtual int Term() { return TermLevel(); }
	virtual int InitLevel(const char* sDir, const char* sFile, const char*, const char*, const char*)
	{
		TermLevel();
		std::unique_ptr<Level> n(new Level());
		if (!n->Load(sDir, sFile)) return 1;
		nolf_log("musica: %s%s, %u segmenti, %u banchi, %u KB di campioni", n->dir.c_str(), sFile, (unsigned)n->segs.size(), (unsigned)n->banks.size(), (unsigned)(n->bytes >> 10));
		std::lock_guard<std::mutex> l(s_Mtx);
		ResetChannels(); s_Rev.Set(n->reverb, n->mix, n->time); s_Lv = std::move(n); s_nCur = 0;
		for (auto& s : s_Lv->styles) if (s.second) for (Band& b : s.second->bands) for (BandInst& i : b.inst) if (i.chan < PCHAN && !s_Ch[i.chan].inst)
		{ Chan& h = s_Ch[i.chan]; h.inst = i.ref.inst; h.pan = i.pan / 127.0f; h.vol = i.volume / 127.0f; h.transpose = i.transpose; }
		s_fMaster = powf(10, s_Lv->volume / 2000.0f);
		return 0;
	}
	virtual int TermLevel()
	{
		std::unique_ptr<Level> old;
		std::lock_guard<std::mutex> l(s_Mtx);
		old = std::move(s_Lv); Clear();
		return 0;
	}
	void Clear() { s_Main.reset(); s_Side.clear(); s_Queue.clear(); s_nQ = 0; s_nCur = 0; s_nLoops = 0; s_bSwitch = s_bPlaying = s_bPaused = false; for (Voice& v : s_V) v.on = false; }
	virtual int Play() { int n; { std::lock_guard<std::mutex> l(s_Mtx); if (!s_Lv) return 1; s_bPlaying = true; s_bPaused = false; n = s_Lv->initial; } return ChangeIntensity(n, INVALID); }
	virtual int Stop(int)
	{
		std::lock_guard<std::mutex> l(s_Mtx);
		s_Main.reset(); s_Side.clear(); s_Queue.clear(); s_nQ = 0; s_nCur = 0; s_bSwitch = false; for (Voice& v : s_V) v.off = true;
		return 0;
	}
	virtual int Pause(int) { std::lock_guard<std::mutex> l(s_Mtx); s_bPaused = true; return 0; }
	virtual int UnPause() { std::lock_guard<std::mutex> l(s_Mtx); s_bPaused = false; return 0; }
	virtual int SetVolume(long n) { std::lock_guard<std::mutex> l(s_Mtx); s_fMaster = n <= -9600 ? 0 : powf(10, n / 2000.0f); return 0; }
	virtual int ChangeIntensity(int n, int enact)
	{
		if (!n) return Stop(enact);
		std::lock_guard<std::mutex> l(s_Mtx);
		if (!s_Lv || n < 0 || n >= (int)s_Lv->inten.size()) return 1;
		if (n == s_nCur) return 0;
		auto t = s_Lv->trans.find({ s_nCur, n });
		Seg* via = t == s_Lv->trans.end() ? nullptr : t->second.seg;
		if (enact <= DEFAULT) enact = t == s_Lv->trans.end() ? MEASURE : t->second.enact;
		if (enact <= DEFAULT) enact = MEASURE;
		s_nCur = n; s_nLoops = s_Lv->inten[n].loops; Fill();
		if (via) s_Queue.insert(s_Queue.begin(), via);
		s_SwitchAt = Boundary(enact); s_bSwitch = true;
		return 0;
	}
	virtual int PlaySecondary(const char* sName, int enact)
	{
		std::lock_guard<std::mutex> l(s_Mtx);
		if (!s_Lv || !sName) return 1;
		auto i = s_Lv->segs.find(s_Lv->Path(sName));
		if (i == s_Lv->segs.end() || !i->second) return 1;
		std::unique_ptr<Playing> p(new Playing()); p->seg = i->second.get(); p->i = 0; p->id = 2 + (++s_nId & 0xffff);
		Expand(*p, Boundary(enact <= DEFAULT ? MEASURE : enact)); s_Side.push_back(std::move(p));
		return 0;
	}
	virtual int StopSecondary(const char* sName, int) { return StopSide(sName, false); }
	virtual int PlayMotif(const char*, const char* sName, int enact)
	{
		std::lock_guard<std::mutex> l(s_Mtx);
		if (!s_Lv || !sName) return 1;
		auto i = s_Lv->motifs.find(Upper(sName));
		if (i == s_Lv->motifs.end()) return 1;
		Level::Motif& m = i->second; Pattern& t = *m.pat;
		std::unique_ptr<Playing> p(new Playing()); p->motif = &t; p->i = 0; p->id = 2 + (++s_nId & 0xffff);
		int len = t.measures * t.sig.Measure(), reps = std::max(0, std::min(t.repeats, 32));
		int64_t at = Boundary(enact <= DEFAULT ? m.enact : enact); p->start = at;
		for (int r = 0; r <= reps; r++) AddPattern(*p, m.style, t, s_Main ? s_Main->seg : nullptr, at, r * len, (r + 1) * len);
		Sort(*p); p->end = at + (int64_t)(reps + 1) * len; s_Side.push_back(std::move(p));
		return 0;
	}
	virtual int StopMotif(const char*, const char* sName, int) { return StopSide(sName, true); }
	int StopSide(const char* sName, bool motif)
	{
		std::lock_guard<std::mutex> l(s_Mtx);
		string n = sName ? Upper(sName) : "";
		for (size_t i = 0; i < s_Side.size();)
		{
			Playing& p = *s_Side[i];
			bool hit = motif == (p.motif != nullptr) && (n.empty() || (motif ? Upper(p.motif->name) == n : p.seg->name.size() >= n.size() && !p.seg->name.compare(p.seg->name.size() - n.size(), string::npos, n)));
			if (hit) { StopNotes(p.id); s_Side.erase(s_Side.begin() + i); } else i++;
		}
		return 0;
	}
	virtual int GetCurIntensity() { return s_nCur; }
	virtual int StringToEnactType(const char* s) { return s ? Level::Enact(s) : INVALID; }
	virtual void EnactTypeToString(int n, char* s) { static const char* const k[] = { "Invalid", "Default", "Immediatly", "NextBeat", "NextMeasure", "NextGrid", "NextSegment" }; strcpy(s, k[n < 0 || n > 6 ? 0 : n]); }
	virtual int GetNumIntensities() { return s_Lv ? (int)s_Lv->inten.size() - 1 : 0; }
	virtual int GetInitialIntensity() { return s_Lv ? s_Lv->initial : 0; }
	virtual long GetInitialVolume() { return s_Lv ? s_Lv->volume : 0; }
} s_Mgr;

} // namespace

extern "C" void* nolf_GetMusicMgr() { return &s_Mgr; }

// Somma la musica nel blocco del mixer: 48 kHz, stereo interlacciato.
extern "C" void nolf_music_mix(int32_t* out, int frames)
{
	static float buf[SLICE * 2], wet[SLICE * 2], last[2]; static int have = 0, at = 0;
	std::unique_lock<std::mutex> l(s_Mtx, std::try_to_lock);
	if (!l.owns_lock() || !s_Lv || !s_bPlaying || s_bPaused) return;
	for (int i = 0; i < frames; i += 2)
	{
		if (at >= have)
		{
			memset(buf, 0, sizeof buf); memset(wet, 0, sizeof wet);
			Sequence();
			for (Voice& v : s_V) if (v.on) RenderVoice(v, buf);
			if (s_Rev.on) s_Rev.Run(buf, wet, SLICE);
			s_Tick += SLICE / (double)RATE * s_Tempo / 60 * PPQ;
			have = SLICE; at = 0;
		}
		for (int c = 0; c < 2; c++)
		{
			float x = (buf[at * 2 + c] + wet[at * 2 + c]) * s_fMaster * 0.45f;
			out[i * 2 + c] += (int32_t)((x + last[c]) * 0.5f); out[i * 2 + 2 + c] += (int32_t)x; last[c] = x;
		}
		at++;
	}
}

#ifdef DMUSIC_TEST   // sul PC: dmtest CARTELLA FILE.TXT INTENSITÀ SECONDI USCITA.WAV
#include <stdarg.h>
#include <time.h>
extern "C" void nolf_log(const char* f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); fputc('\n', stderr); }
int main(int, char** v)
{
	s_Mgr.Init();
	if (s_Mgr.InitLevel(v[1], v[2], 0, 0, 0)) return 1;
	s_Mgr.Play(); if (atoi(v[3])) s_Mgr.ChangeIntensity(atoi(v[3]), IMMEDIATE);
	int n = atoi(v[4]) * 48000 / 512; vector<int16_t> o; int peak = 0, most = 0; double e = 0; clock_t t = clock(); std::map<string, int> seen;
	for (int i = 0; i < n; i++)
	{
		int32_t m[1024] = {}; nolf_music_mix(m, 512); int on = 0; for (Voice& x : s_V) on += x.on; most = std::max(most, on);
		if (s_Main) seen[s_Main->seg->name.substr(s_Main->seg->name.rfind('\\') + 1)]++;
		for (int x : m) { peak = std::max(peak, abs(x)); e += (double)x * x; o.push_back((int16_t)std::max(-32768, std::min(32767, x))); }
	}
	fprintf(stderr, "picco %d rms %.0f voci %d, %.1f%% di un core;", peak, sqrt(e / o.size()), most, 100.0 * (clock() - t) / CLOCKS_PER_SEC / atoi(v[4]));
	for (auto& s : seen) fprintf(stderr, " %s:%d", s.first.c_str(), s.second); fputc('\n', stderr);
	FILE* f = fopen(v[5], "wb"); uint32_t b = (uint32_t)o.size() * 2, h[11] = { 0x46464952, b + 36, 0x45564157, 0x20746d66, 16, 1 | 2 << 16, 48000, 192000, 4 | 16 << 16, 0x61746164, b };
	fwrite(h, 4, 11, f); fwrite(o.data(), 2, o.size(), f); fclose(f);
}
#endif

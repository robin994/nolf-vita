// miles_vita.cpp -- le AIL_* di Miles usate dal motore, su sceAudioOut.
//
// Nessun provider 3D: il motore calcola allora da sé volume e bilanciamento
// dei suoni nel mondo e usa solo campioni 2D e stream. Ogni voce legge la sua
// sorgente (PCM, IMA ADPCM, MP3; memoria o file) un blocco alla volta nel
// thread del mixer: il gioco non aspetta mai una decodifica.
#include <psp2/audioout.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <mpg123.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" {
void nolf_log(const char*, ...);
int ReadFile(void*, void*, unsigned, unsigned*, void*);
unsigned SetFilePointer(void*, long, long*, unsigned);
// La musica (platform/music) si somma qui, se c'è: stereo interlacciato.
__attribute__((weak)) void nolf_music_mix(int32_t* out, int frames);
}

namespace {

enum { RATE = 48000, GRAIN = 512, BLOCK = 1152 * 2, PREFS = 64 };

SceKernelLwMutexWork s_Lock __attribute__((aligned(8)));
bool s_bLock, s_bRun, s_bOpen;
SceUID s_Thread, s_OutThread = -1;
int s_Port = -1, s_nMaster = 127, s_Prefs[PREFS];

struct Lock
{
	Lock() { if (s_bLock) sceKernelLockLwMutex(&s_Lock, 1, 0); }
	~Lock() { if (s_bLock) sceKernelUnlockLwMutex(&s_Lock, 1); }
};

struct Source
{
	const uint8_t* mem;       // in memoria, oppure
	void* file; uint32_t base, filePos;
	uint32_t size, pos;       // byte dei dati, posizione
	int tag, channels, bits, rate, block;
	mpg123_handle* mp3;
	uint8_t* cache; uint32_t cacheAt, cacheLen;
};

enum { CACHE = 32768 };

uint32_t Fetch(Source& s, void* out, uint32_t n)
{
	if (s.pos >= s.size) return 0;
	if (n > s.size - s.pos) n = s.size - s.pos;
	if (s.mem) { memcpy(out, s.mem + s.pos, n); s.pos += n; return n; }
	uint32_t done = 0;
	while (done < n)
	{
		if (s.pos < s.cacheAt || s.pos >= s.cacheAt + s.cacheLen)
		{
			if (!s.cache && !(s.cache = (uint8_t*)malloc(CACHE))) break;
			SetFilePointer(s.file, (long)(s.base + s.pos), nullptr, 0);
			unsigned want = s.size - s.pos < CACHE ? s.size - s.pos : CACHE, got = 0;
			if (!ReadFile(s.file, s.cache, want, &got, nullptr) || !got) { s.cacheLen = 0; break; }
			s.cacheAt = s.pos; s.cacheLen = got;
		}
		uint32_t k = s.cacheAt + s.cacheLen - s.pos;
		if (k > n - done) k = n - done;
		memcpy((uint8_t*)out + done, s.cache + (s.pos - s.cacheAt), k);
		s.pos += k; done += k;
	}
	return done;
}

ssize_t Mp3Read(void* h, void* p, size_t n) { return (ssize_t)Fetch(*(Source*)h, p, n); }
off_t Mp3Seek(void* h, off_t at, int whence)
{
	Source& s = *(Source*)h;
	off_t n = whence == SEEK_SET ? at : whence == SEEK_CUR ? (off_t)s.pos + at : (off_t)s.size + at;
	if (n < 0 || n > (off_t)s.size) return -1;
	s.pos = (uint32_t)n;
	return n;
}

// Le maniglie di mpg123 si riusano: crearne una costa.
mpg123_handle* s_Pool[16];
int s_nPool;

void CloseSource(Source& s)
{
	if (s.mp3) { mpg123_close(s.mp3); if (s_nPool < 16) s_Pool[s_nPool++] = s.mp3; else mpg123_delete(s.mp3); }
	free(s.cache);
	memset(&s, 0, sizeof s);
}

bool OpenMp3(Source& s)
{
	mpg123_handle* h = s_nPool ? s_Pool[--s_nPool] : mpg123_new(nullptr, nullptr);
	if (!h) return false;
	mpg123_param(h, MPG123_ADD_FLAGS, MPG123_QUIET, 0);
	mpg123_replace_reader_handle(h, Mp3Read, Mp3Seek, nullptr);
	s.pos = 0;
	long rate; int ch, enc;
	if (mpg123_open_handle(h, &s) != MPG123_OK || mpg123_getformat(h, &rate, &ch, &enc) != MPG123_OK || enc != MPG123_ENC_SIGNED_16)
	{
		mpg123_close(h); mpg123_delete(h);
		return false;
	}
	s.mp3 = h; s.rate = (int)rate; s.channels = ch;
	return true;
}

// Trova fmt e data in un'immagine o in un file RIFF.
bool OpenWave(Source& s)
{
	uint8_t h[12], f[20];
	uint32_t pos = 12;
	bool fmt = false;
	uint32_t whole = s.size;
	if (Fetch(s, h, 12) != 12 || memcmp(h, "RIFF", 4)) return false;
	if (!whole || whole == 0x7fffffff) { uint32_t n; memcpy(&n, h + 4, 4); s.size = n + 8; }
	for (;;)
	{
		uint32_t n;
		s.pos = pos;
		if (Fetch(s, h, 8) != 8) return false;
		memcpy(&n, h + 4, 4);
		if (!memcmp(h, "fmt ", 4))
		{
			if (Fetch(s, f, 16) != 16) return false;
			s.tag = f[0] | f[1] << 8; s.channels = f[2]; memcpy(&s.rate, f + 4, 4);
			s.block = f[12] | f[13] << 8; s.bits = f[14] | f[15] << 8; fmt = true;
		}
		else if (!memcmp(h, "data", 4))
		{
			if (!fmt) return false;
			uint32_t at = pos + 8, left = s.size > at ? s.size - at : 0;
			if (s.mem) s.mem += at; else { s.base += at; s.cacheLen = 0; }
			s.size = n < left ? n : left; s.pos = 0;
			return s.tag == 0x55 ? OpenMp3(s) : s.tag == 1 || s.tag == 0x11;
		}
		pos += 8 + n + (n & 1);
	}
}

const int s_Step[89] = { 7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767 };
const int s_Index[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

int Ima(int n, int& p, int& i)
{
	int st = s_Step[i], d = st >> 3;
	if (n & 1) d += st >> 2;
	if (n & 2) d += st >> 1;
	if (n & 4) d += st;
	p += n & 8 ? -d : d;
	p = p > 32767 ? 32767 : p < -32768 ? -32768 : p;
	i += s_Index[n & 7];
	i = i < 0 ? 0 : i > 88 ? 88 : i;
	return p;
}

// Riempie out (campioni interlacciati, al massimo max); 0 = finito.
int Decode(Source& s, int16_t* out, int max)
{
	if (s.mp3)
	{
		size_t done = 0;
		int e = mpg123_read(s.mp3, (unsigned char*)out, max * 2, &done);
		if (e == MPG123_NEW_FORMAT && !done) e = mpg123_read(s.mp3, (unsigned char*)out, max * 2, &done);
		return (int)(done / 2);
	}
	if (s.tag == 0x11)
	{
		static uint8_t b[4096]; // solo sotto il lock
		int ch = s.channels, bs = s.block;
		if (bs < 4 * ch || bs > (int)sizeof b) return 0;
		int n = (int)Fetch(s, b, bs), o = 0;
		if (n < 4 * ch) return 0;
		int p[2], ix[2];
		for (int c = 0; c < ch; c++) { p[c] = (int16_t)(b[c * 4] | b[c * 4 + 1] << 8); ix[c] = b[c * 4 + 2] > 88 ? 88 : b[c * 4 + 2]; out[o++] = (int16_t)p[c]; }
		if (ch == 1)
			for (int i = 4; i < n && o + 2 <= max; i++) { out[o++] = Ima(b[i] & 15, p[0], ix[0]); out[o++] = Ima(b[i] >> 4, p[0], ix[0]); }
		else
			for (int i = 8; i + 8 <= n && o + 16 <= max; i += 8, o += 16)
				for (int c = 0; c < 2; c++)
					for (int k = 0; k < 8; k++) { int v = b[i + c * 4 + k / 2]; out[o + k * 2 + c] = Ima(k & 1 ? v >> 4 : v & 15, p[c], ix[c]); }
		return o;
	}
	if (s.bits == 8)
	{
		int n = (int)Fetch(s, out, max);
		uint8_t* b = (uint8_t*)out;
		for (int i = n - 1; i >= 0; i--) out[i] = (int16_t)((b[i] - 128) << 8);
		return n;
	}
	return (int)Fetch(s, out, max * 2) / 2;
}

struct Voice
{
	Voice* next;
	bool stream, playing;
	uint32_t user[8];
	Source src;
	int type, rate, volume, pan, loops;   // loops 0 = per sempre
	int loopStart, loopEnd;               // byte, -1 = fino in fondo
	uint32_t total;                       // byte dei dati compressi (per il ciclo)
	int16_t* buf; int len, at;            // blocco decodificato, in campioni
	uint32_t frac;
	int16_t prev[2], cur[2];
	float gl, gr;                         // guadagni correnti, per non scattare
	bool fresh;
};
Voice* s_Voices;

int Align(const Source& s, int byte) { int a = s.channels * s.bits / 8; return a > 1 ? byte - byte % a : byte; }

// Porta la voce a un byte dei dati.
void SeekByte(Voice& v, uint32_t byte)
{
	Source& s = v.src;
	v.len = v.at = 0; v.frac = 0x10000; v.prev[0] = v.prev[1] = v.cur[0] = v.cur[1] = 0;
	if (s.mp3)
	{
		off_t to = 0;
		if (byte && s.size) { off_t len = mpg123_length(s.mp3); if (len > 0) to = (off_t)((float)byte / s.size * len); }
		mpg123_seek(s.mp3, to, SEEK_SET);
	}
	else if (s.tag == 0x11) s.pos = s.block ? byte - byte % s.block : 0;
	else s.pos = Align(s, byte);
}

void SeekMs(Voice& v, int ms)
{
	Source& s = v.src;
	if (s.mp3)
	{
		SeekByte(v, 0);
		if (ms > 0) mpg123_seek(s.mp3, (off_t)((float)ms * s.rate / 1000), SEEK_SET);
		return;
	}
	float frames = (float)(ms > 0 ? ms : 0) * (v.rate ? v.rate : s.rate) / 1000;
	if (s.tag == 0x11) { int per = (s.block - 4 * s.channels) * 2 / s.channels + 1; SeekByte(v, per > 0 ? (uint32_t)(frames / per) * s.block : 0); }
	else SeekByte(v, (uint32_t)frames * (s.channels * s.bits / 8));
}

bool Refill(Voice& v)
{
	Source& s = v.src;
	if (!v.buf && !(v.buf = (int16_t*)malloc(BLOCK * 4 * sizeof(int16_t)))) return false;
	bool tail = v.loopEnd >= 0 && v.loopEnd - v.loopStart <= 2; // il "tappo" di fine suono
	for (int tries = 0; tries < 2; tries++)
	{
		int max = BLOCK;
		if (s.tag == 0x11) max = BLOCK * 4;
		else if (!s.mp3 && v.loops != 1 && !tail && v.loopEnd > 0)
		{
			int left = (Align(s, v.loopEnd) - (int)s.pos) / (s.bits / 8);
			if (left < max) max = left < 0 ? 0 : left;
		}
		v.at = 0;
		v.len = max ? Decode(s, v.buf, max) : 0;
		if (v.len > 0) return true;
		if (v.loops == 1 || tail) return false;
		if (v.loops > 1) v.loops--;
		uint32_t f = v.frac; int16_t p0 = v.prev[0], p1 = v.prev[1], c0 = v.cur[0], c1 = v.cur[1];
		SeekByte(v, v.loopStart > 0 ? v.loopStart : 0);
		v.frac = f; v.prev[0] = p0; v.prev[1] = p1; v.cur[0] = c0; v.cur[1] = c1;
	}
	return false;
}

void Gains(const Voice& v, float& l, float& r)
{
	float g = v.volume * s_nMaster / (127.0f * 127.0f);
	l = g * (v.pan <= 64 ? 1.0f : (127 - v.pan) / 63.0f);
	r = g * (v.pan >= 64 ? 1.0f : v.pan / 64.0f);
}

void MixVoice(Voice& v, int32_t* out)
{
	Source& s = v.src;
	int ch = s.channels;
	float tl, tr;
	Gains(v, tl, tr);
	if (v.fresh) { v.gl = tl; v.gr = tr; v.fresh = false; }
	int gl = (int)(v.gl * 32768), gr = (int)(v.gr * 32768);
	int dl = ((int)(tl * 32768) - gl) / GRAIN, dr = ((int)(tr * 32768) - gr) / GRAIN;
	uint32_t step = (uint32_t)((uint64_t)(v.rate > 0 ? v.rate : s.rate) * 65536 / RATE);
	for (int i = 0; i < GRAIN; i++)
	{
		while (v.frac >= 0x10000)
		{
			if (v.at + ch > v.len && !Refill(v)) { v.playing = false; return; }
			v.prev[0] = v.cur[0]; v.prev[1] = v.cur[1];
			v.cur[0] = v.buf[v.at]; v.cur[1] = ch > 1 ? v.buf[v.at + 1] : v.cur[0];
			v.at += ch; v.frac -= 0x10000;
		}
		int f = v.frac >> 2;
		int a = v.prev[0] + ((v.cur[0] - v.prev[0]) * f >> 14), b = v.prev[1] + ((v.cur[1] - v.prev[1]) * f >> 14);
		out[i * 2] += a * gl >> 15; out[i * 2 + 1] += b * gr >> 15;
		gl += dl; gr += dr; v.frac += step;
	}
	v.gl = tl; v.gr = tr;
}

// Il mixer lavora in anticipo di QUEUE blocchi: una lettura lenta dalla
// scheda (streaming) o un blocco pesante della musica non si sentono.
enum { QUEUE = 4 };
int16_t s_Out[QUEUE + 1][GRAIN * 2] __attribute__((aligned(64)));
SceUID s_Full, s_Free;
int OutThread(SceSize, void*)
{
	for (int k = 0;; k = (k + 1) % (QUEUE + 1))
	{
		sceKernelWaitSema(s_Full, 1, nullptr);
		if (!s_bRun) return 0;
		sceAudioOutOutput(s_Port, s_Out[k]);   // torna quando il blocco precedente è finito
		sceKernelSignalSema(s_Free, 1);
	}
}

int MixThread(SceSize, void*)
{
	static int32_t mix[GRAIN * 2];
	uint64_t busy = 0, worst = 0; unsigned blocks = 0; int peak = 0, most = 0;
	for (int k = 0; s_bRun; k = (k + 1) % (QUEUE + 1))
	{
		sceKernelWaitSema(s_Free, 1, nullptr);
		uint64_t t = sceKernelGetProcessTimeWide();
		memset(mix, 0, sizeof mix);
		int n = 0;
		{
			Lock l;
			if (s_bOpen) for (Voice* v = s_Voices; v; v = v->next) if (v->playing) { MixVoice(*v, mix); n++; }
		}
		if (nolf_music_mix) nolf_music_mix(mix, GRAIN);
		for (int i = 0; i < GRAIN * 2; i++)
		{
			int x = mix[i]; x = x > 32767 ? 32767 : x < -32768 ? -32768 : x;
			s_Out[k][i] = (int16_t)x; if (x > peak) peak = x;
		}
		t = sceKernelGetProcessTimeWide() - t; busy += t; if (t > worst) worst = t; if (n > most) most = n;
		if (++blocks == RATE / GRAIN * 10)
		{
			nolf_log("audio: picco %d, voci %d, mixer %u us a blocco (max %u, disponibili %u)", peak, most, (unsigned)(busy / blocks), (unsigned)worst, 1000000 * QUEUE * GRAIN / RATE);
			busy = worst = 0; blocks = 0; peak = most = 0;
		}
		sceKernelSignalSema(s_Full, 1);
	}
	return 0;
}

Voice* NewVoice(bool stream)
{
	Voice* v = (Voice*)calloc(1, sizeof(Voice));
	if (!v) return nullptr;
	v->stream = stream; v->volume = 127; v->pan = 64; v->loops = 1; v->loopEnd = -1;
	Lock l;
	v->next = s_Voices; s_Voices = v;
	return v;
}
void FreeVoice(Voice* v)
{
	if (!v) return;
	Lock l;
	for (Voice** p = &s_Voices; *p; p = &(*p)->next) if (*p == v) { *p = v->next; break; }
	CloseSource(v->src); free(v->buf); free(v);
}
void Play(Voice* v) { v->fresh = true; v->playing = v->src.channels == 1 || v->src.channels == 2; }

// Decodifica tutto in un'immagine WAV, come le AIL_decompress_*.
int Decompress(Source& s, void** ppOut, uint32_t* pSize)
{
	uint32_t cap = s.size * 4 + 65536, len = 44;
	uint8_t* p = (uint8_t*)malloc(cap);
	while (p)
	{
		if (len + BLOCK * 8 > cap) { uint8_t* q = (uint8_t*)realloc(p, cap += cap / 2); if (!q) { free(p); p = nullptr; break; } p = q; }
		int n = Decode(s, (int16_t*)(p + len), BLOCK * 4);
		if (n <= 0) break;
		len += n * 2;
	}
	int ch = s.channels, rate = s.rate;
	CloseSource(s);
	if (!p) return 0;
	uint32_t h[11] = { 0x46464952, len - 8, 0x45564157, 0x20746d66, 16, 1u | ch << 16, (uint32_t)rate, (uint32_t)(rate * ch * 2), (uint32_t)(ch * 2) | 16u << 16, 0x61746164, len - 44 };
	memcpy(p, h, 44);
	*ppOut = p; *pSize = len;
	return 1;
}

} // namespace

#define V(h) Voice* v = (Voice*)(h); Lock l; if (!v) return
extern "C" {

struct AILSOUNDINFO { int32_t format; void* data_ptr; uint32_t data_len, rate; int32_t bits, channels; uint32_t samples, block_size; void* initial_ptr; };

int AIL_startup()
{
	if (s_bRun) return 1;
	if (!s_bLock) { sceKernelCreateLwMutex(&s_Lock, "miles", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, nullptr); s_bLock = true; mpg123_init(); }
	s_Port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, GRAIN, RATE, SCE_AUDIO_OUT_MODE_STEREO);
	if (s_Port < 0) { nolf_log("audio: porta %08x", s_Port); return 0; }
	s_bRun = true;
	s_Thread = sceKernelCreateThread("miles_mixer", MixThread, 0x50, 0x10000, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr);
	// QUEUE - 1: un blocco resta sempre in mano a sceAudioOut
	s_Full = sceKernelCreateSema("miles_full", 0, 0, QUEUE + 2, nullptr); s_Free = sceKernelCreateSema("miles_free", 0, QUEUE - 1, QUEUE + 2, nullptr);
	s_OutThread = sceKernelCreateThread("miles_out", OutThread, 0x40, 0x4000, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr);
	sceKernelStartThread(s_Thread, 0, nullptr); sceKernelStartThread(s_OutThread, 0, nullptr);
	nolf_log("audio: mixer a %d Hz avviato", RATE);
	return 1;
}
void AIL_shutdown()
{
	if (!s_bRun) return;
	s_bRun = false;
	sceKernelSignalSema(s_Free, 1); sceKernelSignalSema(s_Full, 1);
	sceKernelWaitThreadEnd(s_Thread, nullptr, nullptr); sceKernelDeleteThread(s_Thread);
	sceKernelWaitThreadEnd(s_OutThread, nullptr, nullptr); sceKernelDeleteThread(s_OutThread);
	sceKernelDeleteSema(s_Full); sceKernelDeleteSema(s_Free);
	sceAudioOutReleasePort(s_Port); s_Port = -1;
}
void AIL_lock() { if (s_bLock) sceKernelLockLwMutex(&s_Lock, 1, 0); }
void AIL_unlock() { if (s_bLock) sceKernelUnlockLwMutex(&s_Lock, 1); }
uint32_t AIL_ms_count() { return (uint32_t)(sceKernelGetProcessTimeWide() / 1000); }
uint32_t AIL_set_preference(uint32_t n, int value) { if (n >= PREFS) return 0; int o = s_Prefs[n]; s_Prefs[n] = value; return o; }
int AIL_get_preference(uint32_t n) { return n < PREFS ? s_Prefs[n] : 0; }
int AIL_waveOutOpen(void** ph, void*, int, void*) { if (!s_bRun) return 1; *ph = &s_Port; s_bOpen = true; return 0; }
void AIL_waveOutClose(void*) { s_bOpen = false; }
int AIL_digital_handle_release(void*) { s_bOpen = false; return 1; }
int AIL_digital_handle_reacquire(void*) { s_bOpen = true; return 1; }
void AIL_set_digital_master_volume(void*, int n) { s_nMaster = n < 0 ? 0 : n > 127 ? 127 : n; }
int AIL_digital_master_volume(void*) { return s_nMaster; }
void* AIL_mem_alloc_lock(uint32_t n) { return malloc(n); }
void AIL_mem_free_lock(void* p) { free(p); }

int AIL_decompress_ADPCM(const AILSOUNDINFO* i, void** ppOut, uint32_t* pSize)
{
	Lock l; Source s = {};
	s.mem = (const uint8_t*)i->data_ptr; s.size = i->data_len; s.tag = 0x11; s.bits = 4; s.channels = i->channels; s.rate = i->rate; s.block = i->block_size;
	return Decompress(s, ppOut, pSize);
}
int AIL_decompress_ASI(const void* p, uint32_t n, const char*, void** ppOut, uint32_t* pSize, void*)
{
	Lock l; Source s = {};
	s.mem = (const uint8_t*)p; s.size = n; s.tag = 0x55; s.bits = 16;
	return OpenMp3(s) ? Decompress(s, ppOut, pSize) : 0;
}

// ---- campioni ----
void* AIL_allocate_sample_handle(void*) { return NewVoice(false); }
void AIL_release_sample_handle(void* h) { FreeVoice((Voice*)h); }
void AIL_init_sample(void* h)
{
	V(h);
	v->playing = false; CloseSource(v->src);
	v->rate = 0; v->volume = 127; v->pan = 64; v->loops = 1; v->loopStart = 0; v->loopEnd = -1; v->len = v->at = 0; v->frac = 0x10000;
}
void AIL_set_sample_type(void* h, int type, uint32_t) { V(h); v->type = type; }
void AIL_set_sample_address(void* h, const void* p, uint32_t n)
{
	V(h); CloseSource(v->src);
	Source& s = v->src;
	s.mem = (const uint8_t*)p; s.size = n; s.tag = 1; s.bits = v->type & 1 ? 16 : 8; s.channels = v->type & 2 ? 2 : 1; s.rate = 22050;
	SeekByte(*v, 0);
}
int AIL_set_sample_file(void* h, const void* p, int)
{
	V(h) 0; CloseSource(v->src);
	v->src.mem = (const uint8_t*)p; v->src.size = 0x7fffffff;
	if (!OpenWave(v->src)) { CloseSource(v->src); return 0; }
	v->len = v->at = 0; v->frac = 0x10000;
	return 1;
}
void AIL_set_sample_playback_rate(void* h, int n) { V(h); v->rate = n; }
void AIL_set_sample_volume(void* h, int n) { V(h); v->volume = n; }
int AIL_sample_volume(void* h) { V(h) 0; return v->volume; }
void AIL_set_sample_pan(void* h, int n) { V(h); v->pan = n; }
int AIL_sample_pan(void* h) { V(h) 64; return v->pan; }
void AIL_set_sample_loop_count(void* h, int n) { V(h); v->loops = n; }
void AIL_set_sample_loop_block(void* h, int a, int b) { V(h); v->loopStart = a; v->loopEnd = b; }
void AIL_set_sample_ms_position(void* h, int ms) { V(h); if (ms > 0 || v->src.pos) SeekMs(*v, ms); }
void AIL_resume_sample(void* h) { V(h); Play(v); }
void AIL_stop_sample(void* h) { V(h); v->playing = false; }
void AIL_set_sample_user_data(void* h, uint32_t i, uint32_t n) { V(h); if (i < 8) v->user[i] = n; }
uint32_t AIL_sample_user_data(void* h, uint32_t i) { V(h) 0; return i < 8 ? v->user[i] : 0; }

// ---- stream: "\\N", N la HANDLE di un file già portato all'inizio del WAV ----
void* AIL_open_stream(void*, const char* name, int)
{
	while (*name == '\\') name++;
	Voice* v = NewVoice(true);
	if (!v) return nullptr;
	Lock l;
	v->src.file = (void*)(intptr_t)strtoll(name, nullptr, 10);
	v->src.base = SetFilePointer(v->src.file, 0, nullptr, 1); v->src.size = 0x7fffffff;
	if (!OpenWave(v->src)) { nolf_log("audio: stream %s non leggibile", name); FreeVoice(v); return nullptr; }
	v->frac = 0x10000;
	return v;
}
void AIL_close_stream(void* h) { FreeVoice((Voice*)h); }
void AIL_start_stream(void* h) { V(h); SeekMs(*v, 0); Play(v); }
void AIL_pause_stream(void* h, int on) { V(h); if (on) v->playing = false; else Play(v); }
void AIL_set_stream_ms_position(void* h, int ms) { V(h); SeekMs(*v, ms); }
void AIL_set_stream_playback_rate(void* h, int n) { AIL_set_sample_playback_rate(h, n); }
void AIL_set_stream_volume(void* h, int n) { AIL_set_sample_volume(h, n); }
int AIL_stream_volume(void* h) { return AIL_sample_volume(h); }
void AIL_set_stream_pan(void* h, int n) { AIL_set_sample_pan(h, n); }
int AIL_stream_pan(void* h) { return AIL_sample_pan(h); }
void AIL_set_stream_loop_count(void* h, int n) { AIL_set_sample_loop_count(h, n); }
void AIL_set_stream_user_data(void* h, uint32_t i, uint32_t n) { AIL_set_sample_user_data(h, i, n); }

} // extern "C"

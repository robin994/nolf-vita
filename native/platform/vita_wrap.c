/* Le risorse GXM allineate alla pagina vanno su pagine host distinte da 16 KiB
 * (prototipo 00.26); il puntatore resta di vitaGL. */
#include <stdint.h>
void *__real_gpu_alloc_mapped_aligned_for_gpu(uint32_t alignment, uint32_t size);
void *__wrap_gpu_alloc_mapped_aligned_for_gpu(uint32_t alignment, uint32_t size) {
	if (alignment == 4096 && size <= UINT32_MAX - 16383) { alignment = 16384; size = (size + 16383u) & ~16383u; }
	return __real_gpu_alloc_mapped_aligned_for_gpu(alignment, size);
}

/* vitaGL libera le texture da un suo thread mentre il gioco ne carica altre: un lock solo per
 * gli heap della memoria grafica (sceClibMspace). */
#include <psp2/kernel/clib.h>
#include <psp2/kernel/threadmgr.h>
static SceKernelLwMutexWork s_Lock __attribute__((aligned(8)));
static int s_bLock;
#define LOCK()   do { if (s_bLock) sceKernelLockLwMutex(&s_Lock, 1, NULL); } while (0)
#define UNLOCK() do { if (s_bLock) sceKernelUnlockLwMutex(&s_Lock, 1); } while (0)
#define MS(ret, name, args, call) ret __real_sceClibMspace##name args; \
	ret __wrap_sceClibMspace##name args { LOCK(); ret r = __real_sceClibMspace##name call; UNLOCK(); return r; }
SceClibMspace __real_sceClibMspaceCreate(void *base, SceSize size);
SceClibMspace __wrap_sceClibMspaceCreate(void *base, SceSize size) {
	if (!s_bLock) s_bLock = sceKernelCreateLwMutex(&s_Lock, "vgl_heap", 2, 0, NULL) >= 0;
	return __real_sceClibMspaceCreate(base, size);
}
#ifdef VGL_GUARD
/* Diagnosi: 64 byte di guardia dopo ogni blocco, controllati a ogni operazione. */
#include <string.h>
#include <malloc.h>
void nolf_log(const char *fmt, ...);
void *__real_sceClibMspaceMalloc(SceClibMspace m, SceSize n); void *__real_sceClibMspaceMemalign(SceClibMspace m, SceSize a, SceSize n);
void *__real_sceClibMspaceRealloc(SceClibMspace m, void *p, SceSize n); void __real_sceClibMspaceFree(SceClibMspace m, void *p);
typedef struct { uint8_t *p; uint32_t n; void *who, *who2; uint32_t id; } Blk;
static Blk s_B[8192]; static int s_nB; static uint32_t s_nId, s_nBad;
static void Check(const char *op) {
	for (int i = 0; i < s_nB; i++) { uint32_t *g = (uint32_t *)(s_B[i].p + ((s_B[i].n + 3) & ~3u));
		for (int k = 0; k < 16; k++) if (g[k] != 0xC0DEC0DE) {
			if (s_nBad++ < 12) nolf_log("GUARDIA %s: blocco %p di %u (op %u di %u) da %p/%p, parola %d = %08x", op, s_B[i].p, (unsigned)s_B[i].n, (unsigned)s_B[i].id, (unsigned)s_nId, s_B[i].who, s_B[i].who2, k, (unsigned)g[k]);
			for (int j = 0; j < 16; j++) g[j] = 0xC0DEC0DE; break; } }
}
static void Add(void *p, uint32_t n, void *w, void *w2) { if (!p || s_nB >= 8192) return; uint32_t *g = (uint32_t *)((uint8_t *)p + ((n + 3) & ~3u)); for (int k = 0; k < 16; k++) g[k] = 0xC0DEC0DE; s_B[s_nB++] = (Blk){p, n, w, w2, ++s_nId}; }
static uint32_t Del(void *p, const char *op) { for (int i = 0; i < s_nB; i++) if (s_B[i].p == p) { uint32_t n = s_B[i].n; s_B[i] = s_B[--s_nB]; return n; } if (p && s_nBad++ < 12) nolf_log("GUARDIA %s: %p non allocato", op, p); return 0; }
#define W __builtin_return_address(0), 0
void *__wrap_sceClibMspaceMalloc(SceClibMspace m, SceSize n) { LOCK(); Check("malloc"); void *r = __real_sceClibMspaceMalloc(m, n + 72); Add(r, n, W); UNLOCK(); return r; }
void *__wrap_sceClibMspaceCalloc(SceClibMspace m, SceSize c, SceSize n) { void *r = __wrap_sceClibMspaceMalloc(m, c * n); if (r) memset(r, 0, c * n); return r; }
void *__wrap_sceClibMspaceMemalign(SceClibMspace m, SceSize a, SceSize n) { LOCK(); Check("memalign"); void *r = __real_sceClibMspaceMemalign(m, a, n + 72); Add(r, n, W); UNLOCK(); return r; }
void *__wrap_sceClibMspaceRealloc(SceClibMspace m, void *p, SceSize n) { LOCK(); Check("realloc"); uint32_t o = Del(p, "realloc"); void *r = __real_sceClibMspaceRealloc(m, p, n + 72); if (r) Add(r, n, W); else Add(p, o, W); if (r && r != p) nolf_log("sposta %p -> %p, %u -> %u", p, r, (unsigned)o, (unsigned)n); UNLOCK(); return r; }
void __wrap_sceClibMspaceFree(SceClibMspace m, void *p) { LOCK(); Check("free"); if (Del(p, "free") || !p) __real_sceClibMspaceFree(m, p); UNLOCK(); }
#else
MS(void *, Malloc, (SceClibMspace m, SceSize n), (m, n))
MS(void *, Calloc, (SceClibMspace m, SceSize c, SceSize n), (m, c, n))
MS(void *, Realloc, (SceClibMspace m, void *p, SceSize n), (m, p, n))
MS(void *, Memalign, (SceClibMspace m, SceSize a, SceSize n), (m, a, n))
void __real_sceClibMspaceFree(SceClibMspace m, void *p);
void __wrap_sceClibMspaceFree(SceClibMspace m, void *p) { LOCK(); __real_sceClibMspaceFree(m, p); UNLOCK(); }
#endif

/* I trasferimenti della GPU sono asincroni: uno in ritardo scriveva in un blocco gia' riassegnato
 * e rompeva l'heap nei cambi di livello. Le copie si attendono; i mipmap li carica il renderer. */
#include <psp2/gxm.h>
int nolf_skip_downscale;
int __real_sceGxmTransferDownscale(SceGxmTransferFormat sf, const void *s, unsigned sx, unsigned sy, unsigned sw, unsigned sh, int ss, SceGxmTransferFormat df, void *d, unsigned dx, unsigned dy, int ds, SceGxmSyncObject *so, unsigned fl, const SceGxmNotification *n);
int __wrap_sceGxmTransferDownscale(SceGxmTransferFormat sf, const void *s, unsigned sx, unsigned sy, unsigned sw, unsigned sh, int ss, SceGxmTransferFormat df, void *d, unsigned dx, unsigned dy, int ds, SceGxmSyncObject *so, unsigned fl, const SceGxmNotification *n) {
	if (nolf_skip_downscale) return 0;
	int r = __real_sceGxmTransferDownscale(sf, s, sx, sy, sw, sh, ss, df, d, dx, dy, ds, so, fl, n); sceGxmTransferFinish(); return r;
}
int __real_sceGxmTransferCopy(unsigned w, unsigned h, unsigned ck, unsigned cm, SceGxmTransferColorKeyMode km, SceGxmTransferFormat sf, SceGxmTransferType st, const void *s, unsigned sx, unsigned sy, int ss, SceGxmTransferFormat df, SceGxmTransferType dt, void *d, unsigned dx, unsigned dy, int ds, SceGxmSyncObject *so, unsigned fl, const SceGxmNotification *n);
int __wrap_sceGxmTransferCopy(unsigned w, unsigned h, unsigned ck, unsigned cm, SceGxmTransferColorKeyMode km, SceGxmTransferFormat sf, SceGxmTransferType st, const void *s, unsigned sx, unsigned sy, int ss, SceGxmTransferFormat df, SceGxmTransferType dt, void *d, unsigned dx, unsigned dy, int ds, SceGxmSyncObject *so, unsigned fl, const SceGxmNotification *n) {
	int r = __real_sceGxmTransferCopy(w, h, ck, cm, km, sf, st, s, sx, sy, ss, df, dt, d, dx, dy, ds, so, fl, n); sceGxmTransferFinish(); return r;
}
#ifdef STRLEN_TRAP
size_t __real_strlen(const char *p); void nolf_log(const char *fmt, ...); int snprintf(char *, size_t, const char *, ...);
size_t __wrap_strlen(const char *p) {
	uint32_t a = (uint32_t)p; static int n;
	if (a < 0x60000000 || a >= 0xC0000000) { if (n++ < 6) { uint32_t *sp = (uint32_t *)__builtin_frame_address(0); char b[900]; int k = 0;
		for (int i = 0; i < 700 && k < 840; i++) if (sp[i] >= 0x81000000 && sp[i] < 0x81320000 && (sp[i] & 1)) k += snprintf(b + k, sizeof(b) - k, " %08x", (unsigned)sp[i]);
		nolf_log("PILA strlen(%08x) %08x%s", (unsigned)a, (unsigned)__builtin_return_address(0), b); } return 0; }
	return __real_strlen(p);
}
#endif

/* Tempi della riga "tempi": 0 server, 1 scena, 2 invio primitive, 3 presentazione,
 * 4 visibilità, 5 cielo e luci, 6 mondo, 7 oggetti, 8-11 dentro gli oggetti (mr_models.cpp). */
#include <psp2/kernel/processmgr.h>
unsigned nolf_obj[24]; /* mr_objects.cpp */
unsigned nolf_prof[18];
unsigned nolf_lap[12]; /* GameClientShell.cpp: interfaccia, movimento, giocatore, camera, disegno, effetti, dopo */
unsigned nolf_us(void) { return sceKernelGetProcessTimeLow(); }

/* Conti delle operazioni sulla scheda, per la riga "scheda" del registro. */
#include <psp2/io/fcntl.h>
#include <psp2/kernel/processmgr.h>
unsigned nolf_io[8]; /* letture, KB, ms; scritture, KB, ms; spostamenti, ms */
static unsigned s_us[3];
#define TIMED(call, us, ms) unsigned t = sceKernelGetProcessTimeLow(); call; us += sceKernelGetProcessTimeLow() - t; ms += us / 1000; us %= 1000;
int __real_sceIoRead(SceUID fd, void *p, SceSize n); int __real_sceIoWrite(SceUID fd, const void *p, SceSize n);
SceOff __real_sceIoLseek(SceUID fd, SceOff o, int w); long __real_sceIoLseek32(SceUID fd, long o, int w);
int __wrap_sceIoRead(SceUID fd, void *p, SceSize n) { TIMED(int r = __real_sceIoRead(fd, p, n), s_us[0], nolf_io[2]) nolf_io[0]++; if (r > 0) nolf_io[1] += r; return r; }
int __wrap_sceIoWrite(SceUID fd, const void *p, SceSize n) { TIMED(int r = __real_sceIoWrite(fd, p, n), s_us[1], nolf_io[5]) nolf_io[3]++; if (r > 0) nolf_io[4] += r; return r; }
SceOff __wrap_sceIoLseek(SceUID fd, SceOff o, int w) { TIMED(SceOff r = __real_sceIoLseek(fd, o, w), s_us[2], nolf_io[7]) nolf_io[6]++; return r; }
long __wrap_sceIoLseek32(SceUID fd, long o, int w) { TIMED(long r = __real_sceIoLseek32(fd, o, w), s_us[2], nolf_io[7]) nolf_io[6]++; return r; }

/* L'attesa della GPU: beginScene si ferma finche' un fotogramma precedente non e' finito. */
int __real_sceGxmBeginScene(SceGxmContext *c, unsigned f, const SceGxmRenderTarget *r, const SceGxmValidRegion *v, SceGxmSyncObject *vs, SceGxmSyncObject *fs, const SceGxmColorSurface *cs, const SceGxmDepthStencilSurface *ds);
int __wrap_sceGxmBeginScene(SceGxmContext *c, unsigned f, const SceGxmRenderTarget *r, const SceGxmValidRegion *v, SceGxmSyncObject *vs, SceGxmSyncObject *fs, const SceGxmColorSurface *cs, const SceGxmDepthStencilSurface *ds) {
	unsigned t = nolf_us(); int e = __real_sceGxmBeginScene(c, f, r, v, vs, fs, cs, ds); nolf_prof[14] += nolf_us() - t; return e;
}

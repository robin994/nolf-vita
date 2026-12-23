/* Profilo per funzione del thread principale (tools/profilo.sh; vuoto nella build normale).
 * Ogni funzione strumentata mette il suo indirizzo su una pila ombra; un campionatore la legge
 * ogni 0,3 ms da un altro core e ogni 5 s accoda i conteggi (sua, compresa) a prof.bin. */
#ifdef NOLF_PROF
#include <stdint.h>
#include <string.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/threadmgr.h>
#define NI __attribute__((no_instrument_function))
static uint32_t s_St[1024]; static volatile uint32_t s_n;
#ifdef NOLF_PROF_TLS        /* il thread da seguire: nolf_server_tls o nolf_scene_tls invece del principale */
extern uint32_t NOLF_PROF_TLS;
#define s_Main NOLF_PROF_TLS
#else
static uint32_t s_Main;
#endif
static inline NI uint32_t Tls(void) { uint32_t t; __asm__("mrc p15, 0, %0, c13, c0, 3" : "=r"(t)); return t; }
#ifdef NOLF_CORSE
/* Funzioni eseguite dai due thread mentre il server lavora in parallelo: 1 principale, 2 server. */
extern volatile int nolf_par; extern int nolf_on_server(void);
static uint32_t s_C[16384][3];
static NI void Corsa(uint32_t f, uint32_t from, int b) { uint32_t i = (f >> 1) * 2654435761u >> 18; while (s_C[i][0] && s_C[i][0] != f) i = (i + 1) & 16383; s_C[i][0] = f; if (!(s_C[i][1] & b)) { s_C[i][1] |= b; if (b == 1) s_C[i][2] = from; } }
NI void nolf_corse_dump(void) { SceUID f = sceIoOpen("ux0:data/nolf/corse.bin", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666); if (f >= 0) { uint32_t a = (uint32_t)nolf_corse_dump; sceIoWrite(f, &a, 4); sceIoWrite(f, s_C, sizeof s_C); sceIoClose(f); } }
extern uint32_t nolf_server_tls;
#ifdef NOLF_CORSE_SCENA      /* il principale contro il thread che disegna una scena copiata (mr_scene.cpp) */
extern volatile int nolf_drawing; extern uint32_t nolf_scene_tls;
#define nolf_par nolf_drawing
#define nolf_server_tls nolf_scene_tls
#endif
#define CORSA(f, c) if (nolf_par) { uint32_t t = Tls(); if (t == s_Main) Corsa((uint32_t)f, (uint32_t)c, 1); else if (t == nolf_server_tls) Corsa((uint32_t)f, (uint32_t)c, 2); }
#else
#define CORSA(f, c)
void nolf_corse_dump(void) {}
#endif
NI void __cyg_profile_func_enter(void* f, void* c) { CORSA(f, c) if (Tls() != s_Main) return; uint32_t n = s_n; s_St[n & 1023] = (uint32_t)f; s_n = n + 1; }
NI void __cyg_profile_func_exit(void* f, void* c)  { if (Tls() == s_Main) s_n--; }
enum { H = 8192 };
static uint32_t s_H[H][3], s_Out[H * 3 + 4];
static NI uint32_t* Slot(uint32_t a) { uint32_t i = (a >> 1) * 2654435761u >> 19; while (s_H[i][0] && s_H[i][0] != a) i = (i + 1) & (H - 1); s_H[i][0] = a; return s_H[i]; }
static NI int Sampler(SceSize z, void* p)
{
	uint32_t tot = 0; SceUInt64 last = sceKernelGetSystemTimeWide();
	for (;;)
	{
		sceKernelDelayThread(300);
		uint32_t n = s_n, st[96]; if (n > 1024) continue;
		uint32_t b = n > 96 ? n - 96 : 0; for (uint32_t i = b; i < n; i++) st[i - b] = s_St[i];
		n -= b; tot++;
		if (n) Slot(st[n - 1])[1]++;
		for (uint32_t i = 0; i < n; i++) { uint32_t j = 0; while (j < i && st[j] != st[i]) j++; if (j == i) Slot(st[i])[2]++; }
		SceUInt64 now = sceKernelGetSystemTimeWide(); if (now - last < 5000000) continue;
		last = now; uint32_t k = 4;
		for (int i = 0; i < H; i++) if (s_H[i][1] | s_H[i][2]) { memcpy(s_Out + k, s_H[i], 12); k += 3; s_H[i][1] = s_H[i][2] = 0; }
		s_Out[0] = 0x50524f46; s_Out[1] = (uint32_t)__cyg_profile_func_enter; s_Out[2] = tot; s_Out[3] = (k - 4) / 3; tot = 0;
		SceUID f = sceIoOpen("ux0:data/nolf/prof.bin", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666); if (f >= 0) { sceIoWrite(f, s_Out, k * 4); sceIoClose(f); }
	}
	return 0;
}
NI void nolf_sprof_start(void)
{
	sceIoRemove("ux0:data/nolf/prof.bin"); s_Main = Tls();
	SceUID t = sceKernelCreateThread("nolf_prof", Sampler, 0x40, 0x4000, 0, SCE_KERNEL_CPU_MASK_USER_2, 0); sceKernelStartThread(t, 0, 0);
}
#else
void nolf_sprof_start(void) {}
void nolf_corse_dump(void) {}
#endif

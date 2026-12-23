/* Profilo degli allineamenti (tools/align.py): 1 = visto allineato, 2 = visto disallineato. */
#include <stdint.h>
#include <psp2/io/fcntl.h>
#define N (1 << 17)
static uint32_t s_Id[N]; static uint8_t s_St[N], s_Out[N];
void nolf_al(uint32_t id, uintptr_t p) {
	uint32_t i = id & (N - 1);
	while (s_Id[i] != id) { if (!s_Id[i]) { s_Id[i] = id; break; } i = (i + 1) & (N - 1); }
	uint8_t b = p & 3 ? 2 : 1; if (!(s_St[i] & b)) s_St[i] |= b;
}
void nolf_al_dump(void) {
	static uint32_t b[1024]; int n = 0; SceUID f = -1;
	for (int i = 0; i < N; i++) if (s_St[i] != s_Out[i]) {
		if (f < 0 && (f = sceIoOpen("ux0:data/nolf/align.bin", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666)) < 0) return;
		b[n++] = s_Id[i]; b[n++] = s_Out[i] = s_St[i]; if (n == 1024) { sceIoWrite(f, b, n * 4); n = 0; }
	}
	if (f >= 0) { if (n) sceIoWrite(f, b, n * 4); sceIoClose(f); }
}

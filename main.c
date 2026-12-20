#include <psp2/kernel/cpu.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/display.h>
#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <vitaGL.h>
#include <stdio.h>
#include <stdint.h>

#define DIR "ux0:data/" TITLE_ID
#ifdef NOLF_PROFILE
enum { CORE3 = SCE_KERNEL_CPU_MASK_SYSTEM, WARMUP = 180, COUNT = 3600 };
static struct { uint32_t submit, swap, blanks; } frames[COUNT];

static int check_mask(SceSize size, void *arg) {
    (void)size;
    (void)arg;
    return sceKernelGetThreadCpuAffinityMask(sceKernelGetThreadId());
}

static int probe_core(void) {
    SceUID id = sceKernelCreateThread("probe3", check_mask, 0x10000100, 32768, 0, CORE3, NULL);
    if (id < 0) return id;
    int result = 0;
    int rc = sceKernelStartThread(id, 0, NULL);
    if (rc >= 0) rc = sceKernelWaitThreadEnd(id, &result, NULL);
    sceKernelDeleteThread(id);
    return rc < 0 ? rc : result;
}

#endif
int boot_renderer(void);
void draw_frame(unsigned,int,int,int,int);
void present(void);
void shutdown_renderer(void);


int main(void) {
#ifdef NOLF_PROFILE
    int mask = probe_core();
#endif
    sceIoMkdir(DIR, 0777);
    vglInitExtended(2 * 1024 * 1024, 960, 544, 16 * 1024 * 1024, SCE_GXM_MULTISAMPLE_NONE);
    if (!boot_renderer()) return 2;
#ifdef NOLF_PROFILE
    FILE *flag = fopen(DIR "/bench.flag","rb");
    int benchmark = flag != NULL;
    if (flag) fclose(flag);
    unsigned prev = sceDisplayGetVcount();
    uint64_t start = sceKernelGetProcessTimeWide();
    int n = 0;
    for (unsigned i = 0; !benchmark || i < WARMUP + COUNT; ++i) {
#else
    for (;;) {
#endif
        SceCtrlData pad = {0};
        if (sceCtrlPeekBufferPositive(0, &pad, 1) <= 0) pad.lx=pad.ly=pad.rx=pad.ry=128;
        if (pad.buttons & SCE_CTRL_START) break;
        draw_frame(pad.buttons,(int)pad.lx-128,(int)pad.ly-128,(int)pad.rx-128,(int)pad.ry-128);
#ifdef NOLF_PROFILE
        uint64_t mid = sceKernelGetProcessTimeWide();
#endif
        present();
#ifdef NOLF_PROFILE
        unsigned now = sceDisplayGetVcount();
        uint64_t end = sceKernelGetProcessTimeWide();
        if (i >= WARMUP && n < COUNT) {
            frames[n].submit = mid - start;
            frames[n].swap = end - mid;
            frames[n++].blanks = now - prev;
        }
        start = end;
        prev = now;
#endif
    }
    shutdown_renderer();
#ifdef NOLF_PROFILE
    FILE *f = fopen(DIR "/frames.csv", "w");
    if (!f) return 1;
    fprintf(f, "submit_us,swap_us,vblanks,affinity\n");
    for (int i = 0; i < n; ++i)
        fprintf(f, "%u,%u,%u,%d\n", (unsigned)frames[i].submit,
                (unsigned)frames[i].swap, (unsigned)frames[i].blanks, mask);
    return fclose(f) != 0;
#else
    return 0;
#endif
}

// Keep GXM page-aligned resources on separate 16 KiB host pages.
// The original pointer still belongs to vitaGL and uses its normal free path.
void *__real_gpu_alloc_mapped_aligned_for_gpu(uint32_t alignment, uint32_t size);
void *__wrap_gpu_alloc_mapped_aligned_for_gpu(uint32_t alignment, uint32_t size) {
    if (alignment == 4096 && size <= UINT32_MAX-16383) {
        alignment = 16384;
        size = (size + 16383u) & ~16383u;
    }
    return __real_gpu_alloc_mapped_aligned_for_gpu(alignment, size);
}

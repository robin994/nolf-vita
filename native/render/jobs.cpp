// Lavori per gli altri core: vedi src/modern/render/mrjobs.h.
// Il principale sta sul core 0; gli aiutanti sull'1 e sul 2 (dove il mixer audio ha la precedenza).
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <malloc.h>
#include "mrjobs.h"
#include "rdqueue.h"
extern "C" { void nolf_log(const char*, ...); unsigned nolf_us(void); extern unsigned nolf_prof[18]; }
struct Job { MRJobFn fn; const void* p; };
enum { NJOBS = 4096, ARENA = 1536 * 1024 };
static Job s_J[NJOBS]; static volatile unsigned s_nHead, s_nTail, s_nDone, s_nIdle;
static SceUID s_Sem = -1; static uint8_t* s_pArena; static unsigned s_nArena; static bool s_bOff;
unsigned nolf_jobs[4][2];   // per posto: lavori e us
static bool One(int t)
{
    for (;;)
    {
        unsigned h = __atomic_load_n(&s_nHead, __ATOMIC_ACQUIRE); if (h == __atomic_load_n(&s_nTail, __ATOMIC_ACQUIRE)) return false;
        Job j = s_J[h % NJOBS];
        if (!__atomic_compare_exchange_n(&s_nHead, &h, h + 1, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) continue;
        unsigned u = nolf_us(); j.fn(j.p, t); nolf_jobs[t][0]++; nolf_jobs[t][1] += nolf_us() - u;
        __asm__ volatile("dsb");        // i vertici stanno in memoria della GPU: fuori dai buffer di scrittura di questo core
        __atomic_fetch_add(&s_nDone, 1, __ATOMIC_ACQ_REL); return true;
    }
}
static void Wake()
{
    unsigned n = __atomic_load_n(&s_nIdle, __ATOMIC_SEQ_CST);
    while (n) if (__atomic_compare_exchange_n(&s_nIdle, &n, n - 1, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) { sceKernelSignalSema(s_Sem, 1); break; }
}
// Il server divide il core 1 con un aiutante, che si fa da parte finché lui lavora:
// un server lento lo aspetterebbe il principale. 0 libero, 1 al lavoro, 2 e l'aiutante aspetta.
static volatile int s_nBusy; static SceUID s_Free = -1;
static void Yield()
{
    int e = 1; if (!__atomic_compare_exchange_n(&s_nBusy, &e, 2, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return;
    if (__atomic_load_n(&s_nHead, __ATOMIC_SEQ_CST) != __atomic_load_n(&s_nTail, __ATOMIC_SEQ_CST)) Wake();   // il segnale era forse per un lavoro: all'altro
    sceKernelWaitSema(s_Free, 1, NULL);
}
static int Helper(SceSize, void* a)
{
    int t = *(int*)a;
    for (;;)
    {
        for (int i = 0; i < 400; i++) { if (!t && s_nBusy) Yield(); if (One(t)) i = 0; else __asm__ volatile("yield"); }
        __atomic_fetch_add(&s_nIdle, 1, __ATOMIC_SEQ_CST);
        if (__atomic_load_n(&s_nHead, __ATOMIC_SEQ_CST) == __atomic_load_n(&s_nTail, __ATOMIC_SEQ_CST)) sceKernelWaitSema(s_Sem, 1, NULL);
        else
        {   // un lavoro arrivato proprio ora: ci si toglie dal conto, o si consuma il segnale già partito
            unsigned n = __atomic_load_n(&s_nIdle, __ATOMIC_SEQ_CST); bool b = false;
            while (n && !(b = __atomic_compare_exchange_n(&s_nIdle, &n, n - 1, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))) {}
            if (!b) sceKernelWaitSema(s_Sem, 1, NULL);
        }
    }
    return 0;
}
static void Init()
{
    s_pArena = (uint8_t*)memalign(64, ARENA); s_Sem = sceKernelCreateSema("nolf_jobs", 0, 0, 1000, NULL); s_Free = sceKernelCreateSema("nolf_free", 0, 0, 1, NULL);
    if (!s_pArena || s_Sem < 0 || s_Free < 0) { s_bOff = true; return; }
    for (int i = 0; i < 2; i++)
    {
        SceUID t = sceKernelCreateThread("nolf_job", Helper, 0x10000100, 0x10000, 0, i ? SCE_KERNEL_CPU_MASK_USER_2 : SCE_KERNEL_CPU_MASK_USER_1, NULL);
        int e = sceKernelStartThread(t, sizeof i, &i); if (e < 0) nolf_log("lavori: thread %d non partito %08x", i, (unsigned)e);
    }
    nolf_log("lavori: due core in aiuto");
}
void* mr_JobAlloc(uint32_t n)
{
    if (!s_pArena && !s_bOff) Init();
    n = (n + 15) & ~15u; if (s_bOff || s_nArena + n > ARENA) return NULL;
    void* p = s_pArena + s_nArena; s_nArena += n; return p;
}
void mr_QueueJob(MRJobFn fn, const void* p)
{
    unsigned t = s_nTail; if (t - __atomic_load_n(&s_nDone, __ATOMIC_ACQUIRE) >= NJOBS - 4) { fn(p, 2); __asm__ volatile("dsb"); return; }
    s_J[t % NJOBS] = { fn, p }; __atomic_store_n(&s_nTail, t + 1, __ATOMIC_SEQ_CST);
    Wake();
}
void mr_WaitJobs(bool bEnd)
{
    unsigned u = nolf_us();
    while (One(2)) {}
    // Mai a vuoto per sempre: chi disegna può essere il thread della schermata di caricamento, sullo stesso core
    // e con la stessa priorità dell'aiutante che ha il lavoro, che così non ripartirebbe più.
    for (int i = 0; __atomic_load_n(&s_nDone, __ATOMIC_ACQUIRE) != s_nTail; i++) { if (i < 20000) __asm__ volatile("yield"); else sceKernelDelayThread(50); }
    if (bEnd) s_nArena = 0;
    nolf_prof[16] += nolf_us() - u;
}

// Il server del gioco sul core 1 mentre il principale disegna (clientshell.cpp, mr_scene.cpp).
// Stato: 0 niente, 1 un aggiornamento attende la scena, 2 la scena l'ha preso, 3 già eseguito sul principale.
static void (*nolf_server_run)(void);
extern "C" void nolf_server_set(void (*p)(void)) { nolf_server_run = p; }   // il motore esporta solo il suo ingresso
static volatile int s_nServer; static bool s_bRunning, s_bNoServer; static SceUID s_Go = -1, s_Did = -1; static uint32_t s_Fpscr; static SceUID s_ServerTh = -1;
extern "C" int nolf_server_state(int n) { int o = s_nServer; if (n >= 0) s_nServer = n; return o; }
extern "C" { unsigned nolf_vis[2][8]; }   // le visite di client e server (fntdraw.cpp): numero, nodi, foglie, oggetti, us di piano, foglie, scansione, oggetti
extern "C" { volatile int nolf_par; uint32_t nolf_server_tls; }   // per il controllo delle corse (platform/sprof.c)
static int Server(SceSize, void*)
{
    __asm__ volatile("mrc p15, 0, %0, c13, c0, 3" : "=r"(nolf_server_tls));
    for (;;) { sceKernelWaitSema(s_Go, 1, NULL); __asm__ volatile("vmsr fpscr, %0" :: "r"(s_Fpscr)); nolf_server_run(); if (__atomic_exchange_n(&s_nBusy, 0, __ATOMIC_SEQ_CST) == 2) sceKernelSignalSema(s_Free, 1); sceKernelSignalSema(s_Did, 1); }
    return 0;
}
extern "C" void nolf_server_kick(void)
{
    static unsigned n; if (!(n++ & 63)) sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);   // si gioca: niente schermo spento durante le scene senza tasti
    if (s_nServer == 3) { s_nServer = 2; return; }      // conta solo che la scena c'è stata
    if (s_nServer != 1) return;
    s_nServer = 2;
    if (s_Go < 0 && !s_bNoServer)
    {
        s_Go = sceKernelCreateSema("nolf_go", 0, 0, 1, NULL); s_Did = sceKernelCreateSema("nolf_did", 0, 0, 1, NULL);
        SceUID t = s_ServerTh = sceKernelCreateThread("nolf_server", Server, 0x10000100, 512 * 1024, 0, SCE_KERNEL_CPU_MASK_USER_1, NULL);
        if (s_Go < 0 || s_Did < 0 || t < 0 || sceKernelStartThread(t, 0, NULL) < 0) { s_bNoServer = true; nolf_log("server: thread non partito"); }
        else nolf_log("server: sul core 1");
    }
    if (s_bNoServer) { nolf_server_run(); return; }
    __asm__ volatile("vmrs %0, fpscr" : "=r"(s_Fpscr)); s_bRunning = true; nolf_par = 1; __atomic_store_n(&s_nBusy, 1, __ATOMIC_SEQ_CST); sceKernelSignalSema(s_Go, 1);
}
extern "C" int nolf_on_server(void) { return s_bRunning && sceKernelGetThreadId() == s_ServerTh; }
// Il principale (posto 3) fra un'attesa e l'altra; uno solo alla volta: la schermata di caricamento ha un thread suo.
static volatile int s_nHelp;
bool rdq_help()
{
    int e = 0; if (!__atomic_compare_exchange_n(&s_nHelp, &e, 1, false, __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE)) return false;
    bool b = One(3); __atomic_store_n(&s_nHelp, 0, __ATOMIC_RELEASE); return b;
}
extern "C" void nolf_server_join(void)
{
    if (!s_bRunning || nolf_on_server()) return;
    unsigned u = nolf_us(); const int me = !rdq::calls.bThread || rdq::calls.Mine() ? 2 : 3;   // intanto si aiuta coi vertici della scena
    while (sceKernelPollSema(s_Did, 1) < 0) if (!(me == 2 ? One(2) : rdq_help())) { if (me == 2) { sceKernelWaitSema(s_Did, 1, NULL); break; } sceKernelDelayThread(60); }
    s_bRunning = false; nolf_par = 0; nolf_prof[17] += nolf_us() - u;
}

#include <psp2/kernel/sysmem.h>
static SceKernelLwMutexWork s_Lock; static volatile int s_nLock;
extern "C" void nolf_file_lock(void)
{
    int e = 0;
    if (s_nLock != 2) { if (__atomic_compare_exchange_n(&s_nLock, &e, 1, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) { sceKernelCreateLwMutex(&s_Lock, "nolf_file", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL); s_nLock = 2; } else while (s_nLock != 2) sceKernelDelayThread(100); }
    sceKernelLockLwMutex(&s_Lock, 1, NULL);
}
extern "C" void nolf_file_unlock(void) { sceKernelUnlockLwMutex(&s_Lock, 1); }

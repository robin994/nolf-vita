// Vedi rdqueue.h.
#include <malloc.h>
#include <psp2/kernel/threadmgr.h>
#include "rdqueue.h"
extern "C" { void nolf_log(const char*, ...); unsigned nolf_us(void); }
bool rdq_help();                // jobs.cpp: un lavoro della scena, se ce n'è
namespace rdq
{
Queue calls = { "nolf_scene", 32 * 1024 }, gl = { "nolf_render", 64 * 1024 };
enum { MAXBLOB = 3 * 1024 * 1024 };

void Queue::Run(Slot& s)
{
    unsigned t = nolf_us();
    for (size_t i = 0; i < s.n;) { const Head* h = (const Head*)(s.p + i); size_t n = h->nBytes; h->fn(h + 1); i += n; }
    s.n = 0; nWorkUs += nolf_us() - t;
}
void Queue::Loop()
{
    for (unsigned i = 0;; i = (i + 1) % SLOTS)
    {
        sceKernelWaitSema(nReady, 1, NULL); Run(S[i]);
        __atomic_fetch_add(&nDone, 1, __ATOMIC_ACQ_REL);
        sceKernelSignalSema(nFree, 1); sceKernelSetEventFlag(nDoneEv, 1);
    }
}
static uint32_t s_Fpscr;
static int Entry(SceSize, void* a) { __asm__ volatile("vmsr fpscr, %0" :: "r"(s_Fpscr)); (*(Queue**)a)->Loop(); return 0; }
void Queue::Start(bool bWant, int nPrio, size_t nStack, int nCoreMask)
{
    if (bMade) return;
    bMade = true; nThread = -1;
    for (Slot& s : S) if (!(s.p = (uint8_t*)memalign(64, nSlot))) { nolf_log("%s: memoria esaurita", pName); __builtin_trap(); }
    if (!bWant) return;
    __asm__ volatile("vmrs %0, fpscr" : "=r"(s_Fpscr));
    nReady = sceKernelCreateSema("nolf_q_ready", 0, 0, SLOTS, NULL); nFree = sceKernelCreateSema("nolf_q_free", 0, SLOTS - 1, SLOTS, NULL);
    nFrame = sceKernelCreateSema("nolf_q_frame", 0, FRAMES, FRAMES + 1, NULL); nDoneEv = sceKernelCreateEventFlag("nolf_q_done", 0, 0, NULL);
    nThread = sceKernelCreateThread(pName, Entry, nPrio, nStack, 0, nCoreMask, NULL); Queue* q = this;
    if (nReady < 0 || nFree < 0 || nFrame < 0 || nDoneEv < 0 || nThread < 0) { nolf_log("%s: thread non creato %08x", pName, (unsigned)nThread); return; }
    bThread = true;
    if (sceKernelStartThread(nThread, sizeof q, &q) < 0) { bThread = false; nolf_log("%s: thread non partito", pName); return; }
    nolf_log("%s: thread suo, core %x, %d blocchi da %d KB", pName, (unsigned)nCoreMask >> 16, SLOTS, (int)(nSlot >> 10));
}
bool Queue::Mine() const { return bThread && sceKernelGetThreadId() == nThread; }
void Queue::Publish()
{
    Slot& s = S[nW]; nDraws = 0; if (!s.n) return;
    nPub++; nBytes += s.n;
    __asm__ volatile("dsb");            // i vertici scritti da questo core stanno in memoria della GPU
    if (!bThread) { Run(s); return; }
    nIssued++; sceKernelSignalSema(nReady, 1);
    unsigned t = nolf_us(); sceKernelWaitSema(nFree, 1, NULL); nWaitUs += nolf_us() - t;
    nW = (nW + 1) % SLOTS;
}
void* Queue::Room(size_t n)
{
    if (n > nSlot) { nolf_log("%s: pacchetto di %u byte", pName, (unsigned)n); __builtin_trap(); }
    if (S[nW].n + n > nSlot) Publish();
    Slot& s = S[nW]; void* p = s.p + s.n; s.n += n; return p;
}
void Queue::Drain()
{
    Publish(); if (!bThread) return;
    unsigned t = nolf_us();
    while (__atomic_load_n(&nDone, __ATOMIC_ACQUIRE) != nIssued)
    {
        unsigned nBits, nMax = 2000;    // il segnale può essere di un blocco precedente
        sceKernelWaitEventFlag(nDoneEv, 1, SCE_EVENT_WAITOR | SCE_EVENT_WAITCLEAR_PAT, &nBits, &nMax);
    }
    nWaitUs += nolf_us() - t;
}
void Queue::DrawPut() { if (++nDraws >= 32) Publish(); }
void Queue::FramePut()
{
    Publish(); if (!bThread) return; unsigned t = nolf_us();
    if (this == &calls && !Mine()) { while (sceKernelPollSema(nFrame, 1) < 0) if (!rdq_help()) sceKernelDelayThread(60); }   // chi disegna è indietro: gli si dà una mano
    else sceKernelWaitSema(nFrame, 1, NULL);
    nWaitUs += nolf_us() - t;
}
void Queue::FrameDone() { if (bThread) sceKernelSignalSema(nFrame, 1); }
void* Queue::BlobAlloc(size_t n)
{
    if (__atomic_load_n(&nBlob, __ATOMIC_ACQUIRE) + n > MAXBLOB) Drain();
    void* p = malloc(n); if (!p) { Drain(); p = malloc(n); }
    if (!p) { nolf_log("%s: %u byte non disponibili", pName, (unsigned)n); __builtin_trap(); }
    __atomic_fetch_add(&nBlob, n, __ATOMIC_ACQ_REL); return p;
}
void Queue::BlobFree(const void* p, size_t n) { free((void*)p); __atomic_fetch_sub(&nBlob, n, __ATOMIC_ACQ_REL); }
}

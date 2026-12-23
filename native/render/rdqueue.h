// Il renderer in tre stadi, ognuno su un suo core.
//
//   gioco (principale) --calls--> scena (nolf_scene) --gl--> vitaGL (nolf_render, o la scena stessa)
//
// Una coda porta pacchetti: comandi con una copia di tutto ciò che serve a eseguirli. Pubblicato un
// blocco, nessuno lo modifica più; chi consuma li legge in ordine. `calls` porta le chiamate del motore
// al renderer (src/modern/render/mr_main.cpp), `gl` quelle a vitaGL (vitagl_device.cpp).
//
// Schema ripreso da gx_command_buffer.h e gx_backend.inc di re4 (Rinnegatamante, CC0). Lì il frontend si
// ferma a ogni scambio dei buffer; qui può stare avanti di un fotogramma (FRAMES).
#ifndef RDQUEUE_H
#define RDQUEUE_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <new>
#include <type_traits>
#include <utility>

namespace rdq
{
enum { SLOTS = 12, FRAMES = 1, INLINE = 8 * 1024 };
struct alignas(16) Head { void (*fn)(const void*); uint32_t nBytes; };
struct Slot { uint8_t* p; size_t n; };

struct Queue
{
    const char* pName; size_t nSlot;                    // byte di un blocco
    Slot S[SLOTS]; unsigned nW, nIssued; int nDraws; bool bThread, bMade;
    int nReady, nFree, nFrame, nDoneEv, nThread; volatile unsigned nDone, nBlob;
    unsigned nWorkUs, nWaitUs, nPub, nBytes;            // per il registro: esecuzione, attesa di chi scrive

    void  Start(bool bThread, int nPrio, size_t nStack, int nCoreMask);   // senza thread si esegue a ogni Publish
    bool  Mine() const;                                 // chi chiama è il thread che esegue
    void* Room(size_t n);                               // spazio nel blocco in scrittura (lo pubblica se è pieno)
    void  Publish();
    void  Drain();                                      // finché tutto non è eseguito
    void  DrawPut();                                    // un disegno in più: ogni tanto si pubblica
    void  FramePut();                                   // dopo lo scambio: aspetta solo se chi esegue è indietro di oltre FRAMES
    void  FrameDone();                                  // da chi esegue
    void* BlobAlloc(size_t n);                          // dati grandi, fuori dai blocchi; aspetta se ne restano troppi
    void  BlobFree(const void* p, size_t n);
    void  Run(Slot& s); void Loop();

    // Un pacchetto: F è un oggetto senza riferimenti, chiamabile da const, seguito da nExtra byte.
    template<class F> void* Put(const F& f, size_t nExtra = 0)
    {
        static_assert(std::is_trivially_copyable<F>::value && std::is_trivially_destructible<F>::value && alignof(F) <= 16, "pacchetto");
        size_t n = (sizeof(Head) + sizeof(F) + nExtra + 15) & ~size_t(15);
        Head* h = (Head*)Room(n); h->nBytes = n;
        h->fn = [](const void* p) { (*(const F*)p)(); };
        new (h + 1) F(f); return (uint8_t*)(h + 1) + sizeof(F);
    }
    // Eseguito dopo tutto il resto, e aspettato: solo qui f può avere riferimenti.
    template<class F> void Sync(const F& f) { const F* p = &f; Put([p] { (*p)(); }); Drain(); }
};
extern Queue calls, gl;
}
#endif

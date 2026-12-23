#include <map>
#include <vector>
#include <malloc.h>
#include <psp2/kernel/sysmem.h>
// Adapted from nolfsrc f5bdcc1 src/modern/render/gl/gl_device.cpp.
#include "mr.h"
#include <vitaGL.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/display.h>
#include <psp2/gxm.h>
#include "rdqueue.h"
// In questo file le funzioni che finiscono in GL (e le lambda dei pacchetti) girano sul backend, l'unico
// a usare vitaGL; tutto il resto è il frontend. Vedi rdqueue.h.
template<class F> static void* Put(const F& f, size_t n = 0) { return rdq::gl.Put(f, n); }
template<class F> static void Sync(const F& f) { rdq::gl.Sync(f); }
extern unsigned nolf_why[6]; extern unsigned nolf_scene[4];     // mr_collect.cpp: us di raccolta, scene copiate, aspettate, byte
extern "C" { extern int nolf_render_thread; extern SceGxmNotification query_fence; }   // rdqueue.cpp, vita_main.cpp, vitaGL (una tacca a ogni scena finita)
template<class F> struct WithData { F f; void operator()() const { f((const uint8_t*)this + sizeof(WithData)); } };
template<class F> static void PutData(const void* p, size_t n, const F& f)
{
    if (!p) { Put([f] { f((const uint8_t*)0); }); return; }
    if (n <= rdq::INLINE) { memcpy(Put(WithData<F>{ f }, n), p, n); return; }
    void* c = rdq::gl.BlobAlloc(n); memcpy(c, p, n); Put([f, c, n] { f((const uint8_t*)c); rdq::gl.BlobFree(c, n); });
}
static unsigned s_nFinish, s_nMid;
extern "C" void nolf_corse_dump(void); extern "C" void nolf_al_dump(void);   // platform/align.c: vuoto senza profilo
extern "C" { extern unsigned nolf_vis[2][8], nolf_skins[3]; }
extern unsigned nolf_jobs[4][2];
extern "C" void nolf_log(const char*, ...); extern "C" void nolf_log_stat(const char*, ...); extern "C" void nolf_log_go(void);
extern "C" { extern unsigned nolf_obj[24]; extern unsigned nolf_prof[18]; unsigned nolf_us(void); }   // vita_wrap.c
const char g_RDDll[] = "d3d9.ren";
const char g_RDLog[] = "renderer.log";
const char g_RDCard[] = "PS Vita";
RDCaps g_RDCaps;
extern "C" int nolf_msaa;   // vita_main.cpp
static int s_nHeight;
void plat_EnumModes(PlatModeFn fn, void* user) { fn(960,544,32,user); }
void plat_OpenWindow(void*,uint32_t,uint32_t,bool* windowed) { *windowed = false; }
void plat_CloseWindow() {}
static void InitState();
bool rd_CreateDevice(void*,uint32_t w,uint32_t h,bool,int interval,int) {
    if (w != 960 || h != 544) return false;
    s_nHeight = h;
    rdq::gl.Start(nolf_render_thread & 1, 0x100000FF, 1024 * 1024, nolf_render_thread == 1 ? 0x40000 : 0x20000); InitState();
    g_RDCaps = {2048, 2, true, false, false, 1, false, false, 1, true}; g_RDCaps.nSamples = nolf_msaa ? nolf_msaa : 1;
    Sync([=] {
    vglWaitVblankStart(interval != 0);
    glViewport(0,0,w,h);
    glEnable(GL_DEPTH_TEST);
    glFogi(GL_FOG_MODE, GL_LINEAR); // il predefinito, GL_EXP con densità 1, è nebbia piena ovunque
    glDepthFunc(GL_LEQUAL);
    glClearColor(0,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); });
    return true;
}
void rd_SetVSync(bool bOn) { static int s_n = -1; if (s_n != bOn) { s_n = bOn; Put([bOn] { vglWaitVblankStart(bOn); }); nolf_log("limite a 60: %s", bOn ? "sì" : "no"); } }
void rd_DestroyDevice() { rdq::gl.Drain(); } // vglInit and shutdown belong to the application
// Diagnostica: se la cartella dei dati ha shots.txt (secondi fra gli scatti)
// salva il fotogramma in shotNN.bmp, a meta' risoluzione.
static bool s_bTrace; static unsigned s_nShotDone;
#define TR(...) ((void)0)
extern "C" int nolf_skip_downscale;   // vita_wrap.c
static unsigned s_nBegin, s_nDraws, s_nVerts, s_nTex, s_nClear;
#include "mrjobs.h"
static void Flush(); static void NextBuffer(); static volatile unsigned s_nGLError;
static std::map<uint32_t, std::map<int, unsigned>> s_TexBytes;   // solo per la riga "memoria" del registro
static unsigned TexTotal() { unsigned n = 0; for (auto& t : s_TexBytes) for (auto& l : t.second) n += l.second; return n; }

extern "C" { unsigned nolf_same; extern volatile unsigned nolf_shot_now; }
static unsigned s_Sub[6];   // aggiornamenti di texture: numero, pixel, us; riletture: numero, us
static void Shot()
{
    static float s_nEvery = -1; static int s_nShot, s_nFrames, s_nMode = 2; static SceUInt64 s_Last;
    if (s_nEvery < 0)
    {
        s_nEvery = 0;
        if (FILE* f = fopen("shots.txt", "r")) { if (fscanf(f, "%f %d", &s_nEvery, &s_nMode) < 1) s_nEvery = 0;   fclose(f); }   // modo: 0 solo registro, 1 rilettura senza file, 2 immagine
    }
    s_nFrames++;
    SceUInt64 now = sceKernelGetProcessTimeWide();
    if (nolf_shot_now) nolf_shot_now = 0;   // chiesto dal copione
    else if (s_nEvery <= 0 || now - s_Last < (SceUInt64)(s_nEvery * 1000000)) return;
    static int s_nTot; s_nTot += s_nFrames; if (s_nMode != 1 || s_nShot % 50 == 0) {
    nolf_log_stat("shot %02d: %d fotogrammi in %u ms, errore GL %x, primitive %u in %u disegni, vertici %u texture %u clear %u", s_nShot, s_nFrames, (unsigned)((now - s_Last) / 1000), s_nGLError, s_nBegin, s_nDraws, s_nVerts, s_nTex, s_nClear);
    nolf_al_dump(); nolf_corse_dump();
    struct mallinfo mi = mallinfo(); SceKernelFreeMemorySizeInfo fm; fm.size = sizeof(fm); sceKernelGetFreeMemorySize(&fm);
    { extern unsigned nolf_io[8]; unsigned* n = nolf_io; nolf_log_stat("scheda: letture %u, %u KB, %u ms; scritture %u, %u KB, %u ms; spostamenti %u, %u ms", n[0], n[1] >> 10, n[2], n[3], n[4] >> 10, n[5], n[6], n[7]); memset(n, 0, sizeof nolf_io); }
    { unsigned* p = nolf_prof; float k = 1000.0f * s_nFrames; nolf_log_stat("tempi: fotogramma %.1f ms, server %.1f, scena %.1f (di cui invio %.1f), presentazione %.1f, attesa GPU %.1f, attesa core %.1f, attesa server %.1f, client con scena %.1f", (now - s_Last) / k, p[0] / k, p[1] / k, p[2] / k, p[3] / k, p[14] / k, p[16] / k, p[17] / k, p[15] / k); nolf_log_stat("scena: visibilità %.1f, cielo %.1f, mondo %.1f (luci %.1f, carico %.1f), oggetti %.1f (nodi %.1f, luci %.1f, pelle %.1f, vertici %.1f)", p[4] / k, p[5] / k, p[6] / k, p[12] / k, p[13] / k, p[7] / k, p[8] / k, p[9] / k, p[10] / k, p[11] / k); memset(p, 0, sizeof nolf_prof); }
    { const float k = 1000.0f * s_nFrames; rdq::Queue &g = rdq::gl, &c = rdq::calls;
      nolf_log_stat("renderer: vitaGL %.1f ms, atteso %.1f, %u blocchi e %u KB a fotogramma; scena %.1f ms, attesa dal gioco %.1f; raccolta %.1f ms, scene copiate %u e aspettate %u, %u KB",
        g.nWorkUs / k, g.nWaitUs / k, g.nPub / s_nFrames, (g.nBytes >> 10) / s_nFrames, c.nWorkUs / k, c.nWaitUs / k, nolf_scene[0] / k, nolf_scene[1], nolf_scene[2], nolf_scene[3] >> 10);
      if (nolf_scene[2] || nolf_why[3]) nolf_log_stat("aspettate: menu %u, mondo nuovo %u, seconda del fotogramma %u, spazio %u; specchi copiati %u", nolf_why[0], nolf_why[1], nolf_why[2], nolf_why[5], nolf_why[3]); memset(nolf_why, 0, sizeof nolf_why);
      g.nWorkUs = g.nWaitUs = g.nPub = g.nBytes = c.nWorkUs = c.nWaitUs = 0; memset(nolf_scene, 0, sizeof nolf_scene); }
    { extern unsigned nolf_lap[12]; unsigned* p = nolf_lap; float k = 1000.0f * s_nFrames; nolf_log_stat("client: interfaccia %.1f, movimento %.1f, giocatore %.1f, camera %.1f, disegno %.1f (arma %.1f, speciali %.1f, 3D %.1f, 2D %.1f), effetti %.1f, dopo %.1f", p[0] / k, p[1] / k, p[2] / k, p[3] / k, p[4] / k, p[7] / k, p[8] / k, p[9] / k, p[10] / k, p[5] / k, p[6] / k); memset(p, 0, sizeof nolf_lap); }
    { unsigned (*p)[2] = nolf_jobs; float k = 1000.0f * s_nFrames; nolf_log_stat("modelli pronti: %u pezzi, %u KB, %u alla vecchia maniera", nolf_skins[0], nolf_skins[1], nolf_skins[2]); nolf_log_stat("lavori: core 1 %.2f ms (%u), core 2 %.2f (%u), scena %.2f (%u), principale %.2f (%u)", p[0][1] / k, p[0][0] / s_nFrames, p[1][1] / k, p[1][0] / s_nFrames, p[2][1] / k, p[2][0] / s_nFrames, p[3][1] / k, p[3][0] / s_nFrames); memset(p, 0, sizeof nolf_jobs); }
    { for (int i = 0; i < 2; i++) { unsigned* p = nolf_vis[i]; float k = 1000.0f * s_nFrames; unsigned n = p[0] ? p[0] : 1; nolf_log_stat("visita %s: %.2f a fotogramma, nodi %u, foglie %u, oggetti %u; piano %.2f ms, foglie %.2f, scansione %.2f, oggetti %.2f", i ? "server" : "client", (float)p[0] / s_nFrames, p[1] / n, p[2] / n, p[3] / n, p[4] / k, p[5] / k, p[6] / k, p[7] / k); memset(p, 0, sizeof nolf_vis[i]); } }
    { unsigned* p = nolf_obj; float k = 1000.0f * s_nFrames, c = s_nFrames; nolf_log_stat("oggetti: modelli di mondo %.1f (%.0f), personaggi %.1f (%.0f), griglie %.1f (%.0f), traforati %.1f (%.0f), specchi %.1f, trasparenti %.1f (%.0f), vicini %.1f (%.0f); foglie %.1f",
        p[0] / k, p[1] / c, p[2] / k, p[3] / c, p[4] / k, p[5] / c, p[6] / k, p[7] / c, p[8] / k, p[10] / k, p[11] / c, p[12] / k, p[13] / c, p[14] / k); memset(p, 0, sizeof nolf_obj); }
    nolf_log_stat("aggiornamenti %u, %u Kpixel, %u ms (uguali %u); riletture %u, %u ms; attese per i vertici %u, a metà scena %u", s_Sub[0], s_Sub[1] >> 10, s_Sub[2] / 1000, nolf_same, s_Sub[3], s_Sub[4] / 1000, s_nFinish, s_nMid); nolf_same = 0; memset(s_Sub, 0, sizeof s_Sub);
    nolf_log_stat("memoria: heap %u MB, texture %u KB in %u; liberi RAM %u CDRAM %u PHYCONT %u KB", (unsigned)mi.uordblks >> 20, TexTotal() >> 10, (unsigned)s_TexBytes.size(), fm.size_user >> 10, fm.size_cdram >> 10, fm.size_phycont >> 10);
    nolf_log_go();
    }
    s_nBegin = s_nDraws = s_nVerts = s_nTex = s_nClear = 0;
    s_Last = now; s_nFrames = 0; s_nShotDone++;
    if (!s_nMode) { s_nShot++; return; }
    const int w = 960, h = 544; uint8_t* p = (uint8_t*)malloc(w * h * 4); if (!p) return;
    Sync([&] { glFinish(); glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, p); });
    if (s_nMode == 1) { s_nShot++; free(p); return; }
    char name[32]; snprintf(name, sizeof(name), "shot%02d.bmp", s_nShot++ % 40);
    if (FILE* f = fopen(name, "wb"))
    {
        const int d = s_nMode == 3 ? 1 : 2, W = w / d, H = h / d;   // 3: a piena risoluzione
        uint8_t hd[54] = { 'B', 'M' }; uint32_t v[] = { 54 + W * H * 3u, 0, 54, 40, (uint32_t)W, (uint32_t)H, 1 | 24 << 16 };
        memcpy(hd + 2, v, sizeof(v)); fwrite(hd, 1, 54, f);
        uint8_t* o = p;   // le righe compattate sul posto, poi una scrittura sola
        for (int y = 0; y < h; y += d) for (int x = 0; x < W; x++, o += 3) { const uint8_t* q = p + (y * w + x * d) * 4; const uint8_t r = q[0], g = q[1], b = q[2]; o[0] = b; o[1] = g; o[2] = r; }
        fwrite(p, 1, o - p, f);
        fclose(f);
    }
    free(p);
}
extern "C" { volatile unsigned nolf_frames; }   // letto dal rilevatore di blocchi (vita_main.cpp)
// I fotogrammi finiti dalla GPU: il backend segna a ogni scambio la tacca dell'ultima scena.
static volatile unsigned s_nSwapped, s_FrameScene[32];
static bool FrameFree(unsigned f)
{
    if ((int)(__atomic_load_n(&s_nSwapped, __ATOMIC_ACQUIRE) - f) < 0) return false;
    return (int)(*(volatile unsigned*)query_fence.address - s_FrameScene[f & 31]) >= 0;
}
static void PresentGL(unsigned f)
{
    vglSwapBuffers(GL_FALSE); if (unsigned e = glGetError()) s_nGLError = e;
    s_FrameScene[f & 31] = query_fence.value; __atomic_store_n(&s_nSwapped, f, __ATOMIC_RELEASE); rdq::gl.FrameDone();
}
void rd_Present()
{
    mr_WaitJobs(true); Flush(); Shot();
    unsigned f = ++nolf_frames, t = nolf_us();
    Put([f] { PresentGL(f); }); rdq::gl.FramePut();     // il principale passa al fotogramma dopo
    nolf_prof[3] += nolf_us() - t; NextBuffer();
}
const char* rd_Describe() { return g_RDCard; }
void rd_PrintInfo(void (*print)(const char*, ...)) { print("%s", g_RDCard); }
void rd_NearDepth(float,float,float,float) {} // capability disabled
static const GLenum s_Caps[RD_CAP_COUNT] = {
    GL_BLEND, GL_ALPHA_TEST, GL_DEPTH_TEST, GL_FOG, GL_SCISSOR_TEST, GL_TEXTURE_2D, 0,
    GL_STENCIL_TEST
};
// Lo stato, tenuto qui: glPopAttrib di vitaGL rilegge la voce sbagliata dello
// stack (stack[n--] invece di stack[--n]) e non salva le texture.
struct State
{
    bool cap[RD_CAP_COUNT];               // RD_TEXTURE_2D sta in tex[]
    bool bCull, bFlip, bDepthMask, bColorMask;
    RDBlend eSrc, eDst; float fAlpha; RDDepthFunc eDepth; float clear[4];
    float fog[3], fFogS, fFogE; int view[4]; float range[2]; int rect[4];
    RDStencilFunc eSFunc; int nSRef; RDStencilOp eSOp;
    int nUnit; struct { bool bOn, bCombine; uint32_t nTex; RDTexEnv eEnv; RDCombine comb; } tex[2];
};
// Il renderer cambia e ripristina lo stato attorno a ogni sprite: qui le rd_
// scrivono solo in S. Apply, prima di aggiungere geometria, lo confronta con A
// (ciò che vitaGL ha già) e chiude il lotto solo se qualcosa è davvero diverso.
static State S = { {}, false, false, true, true, RD_ONE, RD_ZERO, 0, RD_LEQUAL, { 0, 0, 0, 1 }, {}, 0, 1, { 0, 0, 960, 544 }, { 0, 1 }, {}, RD_STENCIL_ALWAYS, 0, RD_STENCIL_KEEP, 0, {} };
static State A;                         // ciò che il backend avrà quando arriva a questo punto
static State B; static int s_nUnitGL;   // ciò che vitaGL ha davvero (backend)
static bool s_bDirty, s_bForce;
struct Mat { float m[16]; };
static const Mat s_Id = { { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 } };
enum { MATS = 4, MATDEPTH = 32 };       // vista, proiezione, texture 0 e 1
static Mat s_Mat[MATS][MATDEPTH], s_MatGL[MATS]; static int s_nMat[MATS], s_nMode; static unsigned s_nMatDirty;
static void InitState()
{
    S.cap[RD_DEPTH_TEST] = true; s_bDirty = s_bForce = true;
    for (int i = 0; i < MATS; i++) { s_Mat[i][0] = s_MatGL[i] = s_Id; s_nMat[i] = 0; }
}
// Lo scissor di vitaGL passa dalla maschera del depth/stencil, che dopo l'uso
// resta sporca e ritaglia tutto il resto. Qui non si usa: il renderer ne ha
// bisogno solo per pulire un rettangolo (rd_Clear lo disegna) e per
// risparmiare riempimento nei portali.
static bool s_bScissor; static int s_Rect[4];

// I vertici: la modalità immediata di vitaGL copia un centinaio di byte per
// vertice e fa un disegno per poligono. Qui ne scrive 32 in un buffer della GPU
// e i poligoni si uniscono finché non cambia lo stato: ogni funzione che lo
// tocca passa prima da Flush().
struct Vtx { float x, y, z; uint32_t c; float t[2][2]; };
// Un glFinish a metà fotogramma chiude la scena e perde la profondità: ciò che segue copre i muri.
// Un buffer si riusa quando la GPU ha finito il fotogramma che lo ha usato (FrameFree).
enum { MAXV = 20000, NBUF = 10 };
static unsigned s_BufFrame[NBUF];
static GLuint s_Buf[NBUF][2]; static Vtx* s_pBufV[NBUF]; static uint16_t* s_pBufI[NBUF];
static int s_nBuf = -1; static Vtx* s_pV; static uint16_t* s_pI; static Vtx s_Cur = { 0, 0, 0, 0xffffffff };
static unsigned s_nV, s_nI, s_nI0, s_nFirst; static bool s_bLines; static RDPrim s_ePrim;
static_assert(sizeof(RDVtx) == sizeof(Vtx), "RDVtx");
static void DrawGL(bool bLines, unsigned nFirst, unsigned n)
{
    unsigned t = nolf_us();
    glDrawElements(bLines ? GL_LINES : GL_TRIANGLES, n, GL_UNSIGNED_SHORT, (void*)(nFirst * 2));
    nolf_prof[2] += nolf_us() - t;
}
static void Flush()
{
    if (s_nI == s_nI0) return;
    Put([b = s_bLines, i = s_nI0, n = s_nI - s_nI0] { DrawGL(b, i, n); });
    s_nI0 = s_nI; s_nDraws++; rdq::gl.DrawPut();
}
static void BufferGL(int n)
{
    glBindBuffer(GL_ARRAY_BUFFER, s_Buf[n][0]); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_Buf[n][1]);
    glVertexPointer(3, GL_FLOAT, sizeof(Vtx), (void*)0); glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vtx), (void*)12);
    for (int u = 0; u < 2; u++) { glClientActiveTexture(GL_TEXTURE0 + u); glTexCoordPointer(2, GL_FLOAT, sizeof(Vtx), (void*)(16 + 8 * u)); }
}
static void NextBuffer()
{
    if (s_nBuf < 0) Sync([] {
        for (int i = 0; i < NBUF; i++)
        {
            glGenBuffers(2, s_Buf[i]);
            glBindBuffer(GL_ARRAY_BUFFER, s_Buf[i][0]); glBufferData(GL_ARRAY_BUFFER, MAXV * sizeof(Vtx), 0, GL_STATIC_DRAW); s_pBufV[i] = (Vtx*)glMapBuffer(GL_ARRAY_BUFFER, GL_WRITE_ONLY);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_Buf[i][1]); glBufferData(GL_ELEMENT_ARRAY_BUFFER, MAXV * 6, 0, GL_STATIC_DRAW); s_pBufI[i] = (uint16_t*)glMapBuffer(GL_ELEMENT_ARRAY_BUFFER, GL_WRITE_ONLY);
            if (!s_pBufV[i] || !s_pBufI[i]) { nolf_log("vertici: memoria grafica esaurita"); abort(); }
        }
        glEnableClientState(GL_VERTEX_ARRAY); glEnableClientState(GL_COLOR_ARRAY);
        for (int u = 0; u < 2; u++) { glClientActiveTexture(GL_TEXTURE0 + u); glEnableClientState(GL_TEXTURE_COORD_ARRAY); }
    });
    s_nBuf = (s_nBuf + 1) % NBUF; const unsigned f = nolf_frames + 1; unsigned& o = s_BufFrame[s_nBuf];
    if (o == f)
    {   // tutti usati in questo solo fotogramma: la GPU deve finire qui (spezza la scena, costa)
        mr_WaitJobs(false); Flush(); Sync([] { glFinish(); }); memset(s_BufFrame, 0, sizeof s_BufFrame); s_nMid++;
    }
    else if (o && !FrameFree(o))
    {   // la GPU lo sta forse ancora leggendo: aspetta solo il frontend, la scena non si tocca
        s_nFinish++; rdq::gl.Publish(); int i = 0; while (!FrameFree(o) && ++i < 5000) sceKernelDelayThread(100);
        if (i >= 5000) { nolf_log("vertici: fotogramma %u mai finito", o); Sync([] { glFinish(); }); }
    }
    o = f; s_pV = s_pBufV[s_nBuf]; s_pI = s_pBufI[s_nBuf]; s_nV = s_nI = s_nI0 = 0;
    Put([n = s_nBuf] { BufferGL(n); });
}
static void UnitGL(int n) { if (s_nUnitGL != n) { s_nUnitGL = n; glActiveTexture(GL_TEXTURE0 + n); } }
static void EnvGL(const RDCombine& c);
static void StateGL(const State& S, bool f)
{
    static const RDCap caps[] = { RD_BLEND, RD_ALPHA_TEST, RD_DEPTH_TEST, RD_FOG, RD_STENCIL_TEST };
    for (RDCap c : caps) if (f || S.cap[c] != B.cap[c]) { if (S.cap[c]) glEnable(s_Caps[c]); else glDisable(s_Caps[c]); }
    if (f || S.bCull != B.bCull || (S.bCull && S.bFlip != B.bFlip))
    {
       
        if (S.bCull) { glCullFace(GL_BACK); glFrontFace(S.bFlip ? GL_CCW : GL_CW); glEnable(GL_CULL_FACE); } else glDisable(GL_CULL_FACE);
    }
    if (f || S.eSrc != B.eSrc || S.eDst != B.eDst)
    {
        static const GLenum blend[] = {
            GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR,
            GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_SRC_ALPHA_SATURATE
        };
        glBlendFunc(blend[S.eSrc], blend[S.eDst]);
    }
    if (f || S.fAlpha != B.fAlpha) { glAlphaFunc(GL_GREATER, S.fAlpha); }
    static const GLenum func[] = { GL_LESS, GL_LEQUAL, GL_ALWAYS };
    if (f || S.eDepth != B.eDepth) { glDepthFunc(func[S.eDepth]); }
    if (f || S.bDepthMask != B.bDepthMask) { glDepthMask(S.bDepthMask ? GL_TRUE : GL_FALSE); }
    if (f || S.bColorMask != B.bColorMask) { GLboolean b = S.bColorMask ? GL_TRUE : GL_FALSE; glColorMask(b, b, b, b); }
    if (f || memcmp(S.fog, B.fog, sizeof S.fog)) { const float c[4] = { S.fog[0], S.fog[1], S.fog[2], 1.0f }; glFogfv(GL_FOG_COLOR, c); }
    if (f || S.fFogS != B.fFogS || S.fFogE != B.fFogE) { glFogf(GL_FOG_START, S.fFogS); glFogf(GL_FOG_END, S.fFogE); }
    if (f || memcmp(S.view, B.view, sizeof S.view)) { glViewport(S.view[0], s_nHeight - S.view[1] - S.view[3], S.view[2], S.view[3]); }
    if (f || memcmp(S.range, B.range, sizeof S.range)) { glDepthRange(S.range[0], S.range[1]); }
    if (f || S.eSFunc != B.eSFunc || S.nSRef != B.nSRef) { glStencilFunc(S.eSFunc == RD_STENCIL_EQUAL ? GL_EQUAL : GL_ALWAYS, S.nSRef, 0xff); }
    if (f || S.eSOp != B.eSOp) { glStencilOp(GL_KEEP, GL_KEEP, S.eSOp == RD_STENCIL_REPLACE ? GL_REPLACE : S.eSOp == RD_STENCIL_ZERO ? GL_ZERO : GL_KEEP); }
    for (int i = 0; i < 2; i++)
    {
        const auto& t = S.tex[i]; auto& a = B.tex[i];
        if (f || t.bOn != a.bOn) { UnitGL(i); if (t.bOn) glEnable(GL_TEXTURE_2D); else glDisable(GL_TEXTURE_2D); a.bOn = t.bOn; }
        if (!t.bOn && !f) continue;     // spenta: il resto si applica quando servirà
        if (f || t.nTex != a.nTex) { UnitGL(i); glBindTexture(GL_TEXTURE_2D, t.nTex); a.nTex = t.nTex; }
        if (f || t.bCombine != a.bCombine || (t.bCombine ? memcmp(&t.comb, &a.comb, sizeof t.comb) != 0 : t.eEnv != a.eEnv))
        {
            UnitGL(i);
            if (t.bCombine) EnvGL(t.comb); else glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, t.eEnv == RD_ENV_REPLACE ? GL_REPLACE : GL_MODULATE);
            a.bCombine = t.bCombine; a.eEnv = t.eEnv; a.comb = t.comb;
        }
    }
    decltype(B.tex) k; memcpy(&k, &B.tex, sizeof k); B = S; memcpy(&B.tex, &k, sizeof k);
}
static bool Same(const State& a, const State& b)
{
    if (memcmp(a.cap, b.cap, sizeof a.cap) || a.bCull != b.bCull || (a.bCull && a.bFlip != b.bFlip) || a.eSrc != b.eSrc || a.eDst != b.eDst || a.fAlpha != b.fAlpha
        || a.eDepth != b.eDepth || a.bDepthMask != b.bDepthMask || a.bColorMask != b.bColorMask || memcmp(a.fog, b.fog, sizeof a.fog) || a.fFogS != b.fFogS || a.fFogE != b.fFogE
        || memcmp(a.view, b.view, sizeof a.view) || memcmp(a.range, b.range, sizeof a.range) || a.eSFunc != b.eSFunc || a.nSRef != b.nSRef || a.eSOp != b.eSOp) return false;
    for (int i = 0; i < 2; i++)
    {
        const auto &s = a.tex[i], &t = b.tex[i]; if (s.bOn != t.bOn) return false;
        if (s.bOn && (s.nTex != t.nTex || s.bCombine != t.bCombine || (s.bCombine ? memcmp(&s.comb, &t.comb, sizeof s.comb) != 0 : s.eEnv != t.eEnv))) return false;
    }
    return true;
}
static void ApplyState()
{
    const bool f = s_bForce; s_bDirty = s_bForce = false; if (!f && Same(S, A)) return;
    Flush(); Put([s = S, f] { StateGL(s, f); });
    decltype(A.tex) k; memcpy(&k, &A.tex, sizeof k); A = S;
    for (int i = 0; i < 2; i++) if (!f && !S.tex[i].bOn) { memcpy(&A.tex[i], &k[i], sizeof k[i]); A.tex[i].bOn = false; }   // spenta: il backend non l'ha toccata
}
static void MatGL(int i, const Mat& m)
{
    if (i >= 2) UnitGL(i - 2);
    static const GLenum mode[] = { GL_MODELVIEW, GL_PROJECTION, GL_TEXTURE, GL_TEXTURE };
    glMatrixMode(mode[i]); glLoadMatrixf(m.m); if (i) glMatrixMode(GL_MODELVIEW);
}
static void ApplyMats()
{
    unsigned d = s_nMatDirty; s_nMatDirty = 0;
    for (int i = 0; i < MATS; i++) if (d >> i & 1)
    {
        const Mat& m = s_Mat[i][s_nMat[i]]; if (!memcmp(&m, &s_MatGL[i], sizeof m)) continue;
        Flush(); s_MatGL[i] = m; Put([i, m] { MatGL(i, m); });
    }
}
static inline void Apply() { if (s_bDirty) ApplyState(); if (s_nMatDirty) ApplyMats(); }
// Le funzioni sulle texture lavorano su quella legata.
static void BindGL(int u, uint32_t n) { UnitGL(u); if (B.tex[u].nTex != n) { B.tex[u].nTex = n; glBindTexture(GL_TEXTURE_2D, n); } }
struct Bound { int u; uint32_t n; };
static Bound BindNow() { Flush(); return { S.nUnit, A.tex[S.nUnit].nTex = S.tex[S.nUnit].nTex }; }

static void SetCap(RDCap eCap, bool b)
{
    if (eCap == RD_SCISSOR_TEST) { s_bScissor = b; return; }
    bool& o = eCap == RD_TEXTURE_2D ? S.tex[S.nUnit].bOn : S.cap[eCap]; if (o != b) { o = b; s_bDirty = true; }
}
void rd_Enable(RDCap eCap)  { SetCap(eCap, true); }
void rd_Disable(RDCap eCap) { SetCap(eCap, false); }
void rd_CullBack(bool bOn)          { S.bCull = bOn; s_bDirty = true; }
void rd_FrontFaceFlip(bool bFlip)   { S.bFlip = bFlip; s_bDirty = true; }
void rd_BlendFunc(RDBlend eSrc, RDBlend eDst) { S.eSrc = eSrc; S.eDst = eDst; s_bDirty = true; }
void rd_AlphaGreater(float fRef)    { S.fAlpha = fRef; s_bDirty = true; }
void rd_DepthFunc(RDDepthFunc eFunc) { S.eDepth = eFunc; s_bDirty = true; }
void rd_DepthMask(bool bWrite)      { S.bDepthMask = bWrite; s_bDirty = true; }
void rd_ColorMask(bool bWrite)      { S.bColorMask = bWrite; s_bDirty = true; }
void rd_FogColor(float r, float g, float b) { S.fog[0] = r; S.fog[1] = g; S.fog[2] = b; s_bDirty = true; }
void rd_FogRange(float fStart, float fEnd)  { S.fFogS = fStart; S.fFogE = fEnd; s_bDirty = true; }
void rd_Viewport(int x, int y, int w, int h) { S.view[0] = x; S.view[1] = y; S.view[2] = w; S.view[3] = h; s_bDirty = true; }
void rd_DepthRange(float fNear, float fFar) { S.range[0] = fNear; S.range[1] = fFar; s_bDirty = true; }
void rd_Scissor(int x, int y, int w, int h) { s_Rect[0] = x; s_Rect[1] = s_nHeight - y - h; s_Rect[2] = w; s_Rect[3] = h; }
void rd_StencilFunc(RDStencilFunc eFunc, int nRef) { S.eSFunc = eFunc; S.nSRef = nRef; s_bDirty = true; }
void rd_StencilOp(RDStencilOp ePass) { S.eSOp = ePass; s_bDirty = true; }

// glClipPlane takes the plane through the inverse of the modelview it is
// given under: under the identity it is in eye space as it is.
void rd_ClipPlane(const float* pPlane)
{
    Flush();
    if (!pPlane) { Put([] { glDisable(GL_CLIP_PLANE0); }); return; }
    struct { GLdouble eq[4]; } e = { { pPlane[0], pPlane[1], pPlane[2], pPlane[3] } };
    s_MatGL[0] = s_Id; s_nMatDirty |= 1;
    Put([e] { glMatrixMode(GL_MODELVIEW); glLoadIdentity(); glClipPlane(GL_CLIP_PLANE0, e.eq); glEnable(GL_CLIP_PLANE0); });
}

static struct { uint32_t nMask; State st; bool bScissor; } s_Stack[32]; static int s_nStack;
void rd_PushAttrib(uint32_t nMask)
{
    TR("push %x", (unsigned)nMask);
    if (s_nStack >= 32) { nolf_log("rd_PushAttrib: stack pieno"); abort(); }
    s_Stack[s_nStack].nMask = nMask; s_Stack[s_nStack].bScissor = s_bScissor;
    memcpy(S.rect, s_Rect, sizeof(S.rect)); s_Stack[s_nStack++].st = S;
}
void rd_PopAttrib(void)
{
    if (s_nStack <= 0) { nolf_log("rd_PopAttrib: stack vuoto"); abort(); }
    const State& o = s_Stack[--s_nStack].st; const uint32_t m = s_Stack[s_nStack].nMask; s_bDirty = true;
    if (m & (RD_ATTR_COLOR | RD_ATTR_ENABLE))   { S.cap[RD_BLEND] = o.cap[RD_BLEND]; S.cap[RD_ALPHA_TEST] = o.cap[RD_ALPHA_TEST]; }
    if (m & (RD_ATTR_DEPTH | RD_ATTR_ENABLE))   S.cap[RD_DEPTH_TEST] = o.cap[RD_DEPTH_TEST];
    if (m & (RD_ATTR_FOG | RD_ATTR_ENABLE))     S.cap[RD_FOG] = o.cap[RD_FOG];
    if (m & (RD_ATTR_STENCIL | RD_ATTR_ENABLE)) S.cap[RD_STENCIL_TEST] = o.cap[RD_STENCIL_TEST];
    if (m & (RD_ATTR_SCISSOR | RD_ATTR_ENABLE)) s_bScissor = s_Stack[s_nStack].bScissor;
    if (m & RD_ATTR_SCISSOR) memcpy(s_Rect, o.rect, sizeof(s_Rect));
    if (m & RD_ATTR_COLOR)
    {
        S.eSrc = o.eSrc; S.eDst = o.eDst; S.fAlpha = o.fAlpha; S.bColorMask = o.bColorMask;
        if (memcmp(S.clear, o.clear, sizeof S.clear)) rd_ClearColor(o.clear[0], o.clear[1], o.clear[2], o.clear[3]);
    }
    if (m & RD_ATTR_DEPTH)    { S.eDepth = o.eDepth; S.bDepthMask = o.bDepthMask; }
    if (m & RD_ATTR_FOG)      { memcpy(S.fog, o.fog, sizeof S.fog); S.fFogS = o.fFogS; S.fFogE = o.fFogE; }
    if (m & RD_ATTR_VIEWPORT) { memcpy(S.view, o.view, sizeof S.view); memcpy(S.range, o.range, sizeof S.range); }
    if (m & RD_ATTR_STENCIL)  { S.eSFunc = o.eSFunc; S.nSRef = o.nSRef; S.eSOp = o.eSOp; }
    if (m & RD_ATTR_TEXTURE)  { memcpy(&S.tex, &o.tex, sizeof S.tex); S.nUnit = o.nUnit; }
    else if (m & RD_ATTR_ENABLE) for (int i = 0; i < 2; i++) S.tex[i].bOn = o.tex[i].bOn;
    // glPushAttrib(GL_ENABLE_BIT) comprende il culling
    if (m & RD_ATTR_ENABLE)   { S.bFlip = o.bFlip; S.bCull = o.bCull; }
}

// ---- texture units ------------------------------------------------------------------

void rd_ActiveTexture(int nUnit) { S.nUnit = nUnit; }
void rd_TexEnv(RDTexEnv eEnv) { S.tex[S.nUnit].bCombine = false; S.tex[S.nUnit].eEnv = eEnv; s_bDirty = true; }
void rd_TexCombine(const RDCombine& c) { S.tex[S.nUnit].bCombine = true; S.tex[S.nUnit].comb = c; s_bDirty = true; }
static void EnvGL(const RDCombine& c)
{
    static const GLenum op[] = { GL_REPLACE, GL_MODULATE, GL_ADD, GL_ADD_SIGNED };
    static const GLenum arg[] = { GL_TEXTURE, GL_PRIMARY_COLOR, GL_PREVIOUS };
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, op[c.eColorOp]);
    glTexEnvi(GL_TEXTURE_ENV, GL_SRC0_RGB, arg[c.eColor0]);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_SRC1_RGB, arg[c.eColor1]);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_COLOR);
    glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, c.fScale);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, op[c.eAlphaOp]);
    glTexEnvi(GL_TEXTURE_ENV, GL_SRC0_ALPHA, arg[c.eAlpha0]);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, GL_SRC1_ALPHA, arg[c.eAlpha1]);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_ALPHA, GL_SRC_ALPHA);
}

// ---- textures -----------------------------------------------------------------------

static std::map<uint32_t, std::pair<int, int>> s_TexSize;   // backend

// I nomi si chiedono a gruppi: ognuno costerebbe un'attesa del backend.
uint32_t rd_GenTexture(void)
{
    static GLuint s_Names[64]; static int s_n;
    if (!s_n) { Sync([] { glGenTextures(64, s_Names); }); s_n = 64; }
    return s_Names[--s_n];
}

void rd_DeleteTexture(uint32_t nTex)
{
    Flush();
    for (State* p : { &S, &A }) for (auto& t : p->tex) if (t.nTex == nTex) t.nTex = 0;
    s_bDirty = true; s_TexBytes.erase(nTex);
    Put([nTex] { for (auto& t : B.tex) if (t.nTex == nTex) t.nTex = 0; GLuint n = nTex; s_TexSize.erase(n); glDeleteTextures(1, &n); });
}

void rd_BindTexture(uint32_t nTex) { S.tex[S.nUnit].nTex = nTex; s_bDirty = true; }

static void gl_Pixels(RDPixels ePixels, GLenum* pFormat, GLenum* pType)
{
    switch (ePixels)
    {
    case RD_PIX_BGRA: *pFormat = GL_BGRA; *pType = GL_UNSIGNED_BYTE; break;
    case RD_PIX_RGBA: *pFormat = GL_RGBA; *pType = GL_UNSIGNED_BYTE; break;
    case RD_PIX_RGB:  *pFormat = GL_RGB;  *pType = GL_UNSIGNED_BYTE; break;
    case RD_PIX_565:  *pFormat = GL_RGB;  *pType = GL_UNSIGNED_SHORT_5_6_5; break;
    }
}

// vitaGL converte BGRA un pixel per volta: qui si gira in memoria veloce e la copia resta un memcpy.
static const void* ToRGBA(const void* pData, unsigned n, GLenum* pFormat)
{
    static std::vector<uint32_t> s_T; if (s_T.size() < n) s_T.resize(n);
    const uint32_t* a = (const uint32_t*)pData; uint32_t* b = s_T.data();
    for (unsigned i = 0; i < n; i++) { uint32_t v = a[i]; b[i] = (v & 0xff00ff00) | (v >> 16 & 255) | (v & 255) << 16; }
    *pFormat = GL_RGBA; return b;
}
static void ImageGL(Bound b, int nLevel, RDFormat eFormat, int w, int h, RDPixels ePixels, const void* pData,
                 int nRowPixels)
{
    BindGL(b.u, b.n);
    GLint nInternal = eFormat == RD_FMT_RGB ? GL_RGB : eFormat == RD_FMT_RGB8 ? GL_RGB8 : GL_RGBA8;
    GLenum nFormat, nType;
    gl_Pixels(ePixels, &nFormat, &nType);
    if (nLevel == 0) s_TexSize[b.n] = { w, h };
    if (ePixels == RD_PIX_BGRA && nInternal == GL_RGBA8 && pData && !nRowPixels) pData = ToRGBA(pData, w * h, &nFormat);
    if (nRowPixels)
        glPixelStorei(GL_UNPACK_ROW_LENGTH, nRowPixels);
    // vitaGL ignora i dati dei livelli > 0 e li ricava con un trasferimento asincrono della GPU, che
    // puo' finire quando il blocco e' gia' di un'altra texture: la catena si alloca e i mip originali li copia la CPU.
    static int s_w0, s_h0;
    if (nLevel == 0) { s_w0 = w; s_h0 = h; }
    if (nLevel == 0 || ((s_w0 >> nLevel) == w && (s_h0 >> nLevel) == h)) // oltre 1xN la catena di vitaGL finisce
    {
        nolf_skip_downscale = nLevel > 0;
        glTexImage2D(GL_TEXTURE_2D, nLevel, nInternal, w, h, 0, nFormat, nType, pData);
        nolf_skip_downscale = 0;
        if (nLevel > 0 && pData)
            glTexSubImage2D(GL_TEXTURE_2D, nLevel, 0, 0, w, h, nFormat, nType, pData);
    }
    if (nRowPixels)
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
}

static unsigned PixBytes(RDPixels e) { return e == RD_PIX_RGB ? 3 : e == RD_PIX_565 ? 2 : 4; }
void rd_TexImage(int nLevel, RDFormat eFormat, int w, int h, RDPixels ePixels, const void* pData, int nRowPixels)
{
    Bound b = BindNow(); s_nTex++; s_TexBytes[b.n][nLevel] = w * h * (ePixels == RD_PIX_565 ? 2 : 4);
    PutData(pData, ((h - 1) * (nRowPixels ? nRowPixels : w) + w) * PixBytes(ePixels), [=](const void* p) { ImageGL(b, nLevel, eFormat, w, h, ePixels, p, nRowPixels); });
}

static void SubImageGL(Bound b, int nLevel, int x, int y, int w, int h, RDPixels ePixels, const void* pData)
{
    BindGL(b.u, b.n);
    GLenum nFormat, nType;
    gl_Pixels(ePixels, &nFormat, &nType);
    unsigned t = nolf_us(); auto it = s_TexSize.find(b.n);
    // Tutta la texture: una nuova al posto della vecchia, che glTexSubImage2D prima copierebbe.
    if (ePixels == RD_PIX_BGRA && !nLevel && !x && !y && it != s_TexSize.end() && it->second == std::make_pair(w, h))
    { pData = ToRGBA(pData, w * h, &nFormat); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, nFormat, nType, pData); }
    else glTexSubImage2D(GL_TEXTURE_2D, nLevel, x, y, w, h, nFormat, nType, pData);
    s_Sub[0]++; s_Sub[1] += w * h; s_Sub[2] += nolf_us() - t;
}
void rd_TexSubImage(int nLevel, int x, int y, int w, int h, RDPixels ePixels, const void* pData)
{
    Bound b = BindNow(); PutData(pData, w * h * PixBytes(ePixels), [=](const void* p) { SubImageGL(b, nLevel, x, y, w, h, ePixels, p); });
}

// Righe RGB scritte direttamente nella texture legata (512x512 lineare, RGB8): vedi mr_UploadAtlases.
static void WriteRGBGL(Bound b, int nSize, int x, int y, int w, int h, const uint8_t* q)
{
    BindGL(b.u, b.n);
    uint8_t* p = (uint8_t*)vglGetTexDataPointer(GL_TEXTURE_2D);
    if (p) for (int i = 0; i < h; i++) memcpy(p + ((y + i) * nSize + x) * 3, q + i * w * 3, w * 3);
}
void rd_TexWriteRGB(int nSize, int x, int y, int w, int h, const uint8_t* pRGB)
{
    if (w <= 0 || h <= 0) return;
    Bound b = BindNow(); const size_t n = w * h * 3;     // il principale continua a cambiare pRGB: si copia il riquadro
    auto f = [=](const uint8_t* q) { WriteRGBGL(b, nSize, x, y, w, h, q); };
    void* c = n <= rdq::INLINE ? Put(WithData<decltype(f)>{ f }, n) : rdq::gl.BlobAlloc(n);
    for (int i = 0; i < h; i++) memcpy((uint8_t*)c + i * w * 3, pRGB + ((y + i) * nSize + x) * 3, w * 3);
    if (n > rdq::INLINE) Put([f, c, n] { f((const uint8_t*)c); rdq::gl.BlobFree(c, n); });
}

static void CompressedGL(Bound b, int nLevel, RDFormat eFormat, int w, int h, uint32_t nBytes, const void* pData)
{
    BindGL(b.u, b.n);
    GLenum nFormat = eFormat == RD_FMT_DXT1  ? GL_COMPRESSED_RGB_S3TC_DXT1_EXT :
                     eFormat == RD_FMT_DXT1A ? GL_COMPRESSED_RGBA_S3TC_DXT1_EXT :
                     eFormat == RD_FMT_DXT3  ? GL_COMPRESSED_RGBA_S3TC_DXT3_EXT :
                                               GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
    glCompressedTexImage2D(GL_TEXTURE_2D, nLevel, nFormat, w, h, 0, nBytes, pData);
}
void rd_CompressedTexImage(int nLevel, RDFormat eFormat, int w, int h, uint32_t nBytes, const void* pData)
{
    Bound b = BindNow(); s_nTex++; s_TexBytes[b.n][nLevel] = nBytes;
    PutData(pData, nBytes, [=](const void* p) { CompressedGL(b, nLevel, eFormat, w, h, nBytes, p); });
}

void rd_TexFilter(RDFilter eMin, RDFilter eMag)
{
    Bound b = BindNow();
    static const GLint filter[] = {
        GL_NEAREST, GL_LINEAR, GL_NEAREST_MIPMAP_NEAREST, GL_LINEAR_MIPMAP_NEAREST,
        GL_NEAREST_MIPMAP_LINEAR, GL_LINEAR_MIPMAP_LINEAR
    };
    const GLint a = filter[eMin], g = filter[eMag];
    Put([=] { BindGL(b.u, b.n); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, a); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, g); });
}

void rd_TexWrap(bool bRepeatS, bool bRepeatT)
{
    Bound b = BindNow();
    Put([=] { BindGL(b.u, b.n); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, bRepeatS ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, bRepeatT ? GL_REPEAT : GL_CLAMP_TO_EDGE); });
}

void rd_TexMaxLevel(int) { // vitaGL derives this from uploaded levels
}
void rd_TexAniso(float fAniso)  { Bound b = BindNow(); Put([=] { BindGL(b.u, b.n); glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, fAniso); }); }

// ---- matrices ---------------------------------------------------------------------------

// Come in OpenGL: per colonne, e ogni operazione moltiplica a destra.
void rd_MatrixMode(RDMatrixMode eMode) { s_nMode = eMode; }
static inline int MatI() { return s_nMode == RD_TEXTURE ? 2 + S.nUnit : s_nMode; }
static inline Mat& Top() { int i = MatI(); s_nMatDirty |= 1 << i; return s_Mat[i][s_nMat[i]]; }
void rd_LoadIdentity(void)          { Top() = s_Id; }
void rd_LoadMatrix(const float* m)  { memcpy(Top().m, m, sizeof(Mat)); }
void rd_MultMatrix(const float* b)
{
    Mat& t = Top(); const Mat a = t;
    for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++)
        t.m[c * 4 + r] = a.m[r] * b[c * 4] + a.m[4 + r] * b[c * 4 + 1] + a.m[8 + r] * b[c * 4 + 2] + a.m[12 + r] * b[c * 4 + 3];
}
void rd_PushMatrix(void)
{
    int i = MatI(); if (s_nMat[i] + 1 >= MATDEPTH) { nolf_log("rd_PushMatrix: stack pieno"); abort(); }
    s_Mat[i][s_nMat[i] + 1] = s_Mat[i][s_nMat[i]]; s_nMat[i]++;
}
void rd_PopMatrix(void)
{
    int i = MatI(); if (!s_nMat[i]) { nolf_log("rd_PopMatrix: stack vuoto"); abort(); }
    s_nMat[i]--; s_nMatDirty |= 1 << i;
}
void rd_Ortho(double l, double r, double b, double t, double n, double f)
{
    const float m[16] = { (float)(2 / (r - l)), 0, 0, 0, 0, (float)(2 / (t - b)), 0, 0, 0, 0, (float)(-2 / (f - n)), 0,
        (float)(-(r + l) / (r - l)), (float)(-(t + b) / (t - b)), (float)(-(f + n) / (f - n)), 1 };
    rd_MultMatrix(m);
}

// ---- drawing ------------------------------------------------------------------------------

bool rd_ReserveMoves(uint32_t nVerts, uint32_t nIndices);
void rd_Begin(RDPrim ePrim)
{
    s_nBegin++; Apply();
    if (rd_ReserveMoves(8192, 24576)) { Flush(); NextBuffer(); }
    if ((ePrim == RD_LINES) != s_bLines) { Flush(); s_bLines = ePrim == RD_LINES; }
    s_ePrim = ePrim; s_nFirst = s_nV;
}
void rd_End()
{
    unsigned n = s_nV - s_nFirst, a = s_nFirst; uint16_t* p = s_pI + s_nI;
    if (s_ePrim == RD_TRIANGLES || s_ePrim == RD_LINES) { n -= n % (s_ePrim == RD_LINES ? 2 : 3); for (unsigned i = 0; i < n; i++) *p++ = a + i; }
    else if (s_ePrim == RD_TRIANGLE_FAN) for (unsigned i = 2; i < n; i++) { *p++ = a; *p++ = a + i - 1; *p++ = a + i; }
    else for (unsigned i = 0; i + 3 < n; i += 4) { *p++ = a + i; *p++ = a + i + 1; *p++ = a + i + 2; *p++ = a + i; *p++ = a + i + 2; *p++ = a + i + 3; }
    s_nI = p - s_pI;
}
bool rd_ReserveMoves(uint32_t nVerts, uint32_t nIndices) { return !s_pV || s_nV + nVerts > MAXV || s_nI + nIndices > MAXV * 3; }
// Vertici e indici che riempirà un altro core (mrjobs.h).
bool rd_Reserve(uint32_t nVerts, uint32_t nIndices, RDRange* r)
{
    if (nVerts > 8192 || nIndices > 24576) return false;
    Apply();
    if (rd_ReserveMoves(nVerts, nIndices)) { Flush(); NextBuffer(); }
    if (s_bLines) { Flush(); s_bLines = false; }
    s_ePrim = RD_TRIANGLES;
    r->m_pVerts = (uint8_t*)(s_pV + s_nV); r->m_pIndices = s_pI + s_nI; r->m_nBase = s_nV;
    s_nV += nVerts; s_nI += nIndices; s_nVerts += nVerts; s_nBegin++; return true;
}
static inline uint8_t Unit(float f) { return f <= 0 ? 0 : f >= 1 ? 255 : (uint8_t)(f * 255.0f + 0.5f); }
void rd_Color4ub(uint8_t r, uint8_t g, uint8_t b, uint8_t a) { s_Cur.c = r | g << 8 | b << 16 | (uint32_t)a << 24; }
void rd_Color4f(float r, float g, float b, float a)         { rd_Color4ub(Unit(r), Unit(g), Unit(b), Unit(a)); }
void rd_TexCoord2f(float s, float t)                        { s_Cur.t[0][0] = s; s_Cur.t[0][1] = t; }
void rd_TexCoord4f(float s, float t, float r, float q)      { rd_TexCoord2f(s/q, t/q); }
void rd_MultiTexCoord2f(int nUnit, float s, float t)        { if (nUnit < 2) { s_Cur.t[nUnit][0] = s; s_Cur.t[nUnit][1] = t; } }
void rd_Vertex3f(float x, float y, float z)                 { if (s_nV >= MAXV) return; s_nVerts++; s_Cur.x = x; s_Cur.y = y; s_Cur.z = z; s_pV[s_nV++] = s_Cur; }
void rd_Vertex2f(float x, float y)                          { rd_Vertex3f(x, y, 0); }

// ---- the frame buffer ---------------------------------------------------------------------

void rd_ClearColor(float r, float g, float b, float a)
{
    const float c[4] = { r, g, b, a }; if (!memcmp(c, S.clear, sizeof c)) return;
    memcpy(S.clear, c, sizeof c); Put([=] { glClearColor(r, g, b, a); });
}

static void ClearRect(bool bColor, bool bDepth)
{
    rd_PushAttrib(RD_ATTR_ALL);
    const int nMode = s_nMode;
    for (RDMatrixMode e : { RD_PROJECTION, RD_MODELVIEW }) { rd_MatrixMode(e); rd_PushMatrix(); rd_LoadIdentity(); }
    rd_Viewport(s_Rect[0], s_nHeight - s_Rect[1] - s_Rect[3], s_Rect[2], s_Rect[3]);
    rd_DepthRange(0, 1);
    for (int i = 1; i >= 0; i--) { rd_ActiveTexture(i); rd_Disable(RD_TEXTURE_2D); }
    rd_Disable(RD_BLEND); rd_Disable(RD_ALPHA_TEST); rd_Disable(RD_FOG); rd_Disable(RD_STENCIL_TEST); rd_CullBack(false);
    if (bDepth) { rd_Enable(RD_DEPTH_TEST); rd_DepthFunc(RD_ALWAYS); rd_DepthMask(true); } else rd_Disable(RD_DEPTH_TEST);
    rd_ColorMask(bColor);
    rd_Color4f(S.clear[0], S.clear[1], S.clear[2], S.clear[3]);
    rd_Begin(RD_QUADS); rd_Vertex3f(-1, -1, 1); rd_Vertex3f(1, -1, 1); rd_Vertex3f(1, 1, 1); rd_Vertex3f(-1, 1, 1); rd_End(); Flush();
    for (RDMatrixMode e : { RD_MODELVIEW, RD_PROJECTION }) { rd_MatrixMode(e); rd_PopMatrix(); }
    s_nMode = nMode;
    rd_PopAttrib();
}

void rd_Clear(uint32_t nWhat)
{
    Flush();
    GLbitfield bits = 0;
    if (nWhat & RD_CLEAR_COLOR)
        bits |= GL_COLOR_BUFFER_BIT;
    if (nWhat & RD_CLEAR_DEPTH)
        bits |= GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT;
    s_nClear++; TR("clear %x (primitive fin qui %u)", (unsigned)nWhat, s_nBegin);
    if (s_bScissor) { ClearRect(nWhat & RD_CLEAR_COLOR, nWhat & RD_CLEAR_DEPTH); return; }
    Apply(); Put([bits] { glClear(bits); });
}

// GL reads bottom-up: read, then turn the rows over in place.
void rd_ReadPixels(int x, int y, int w, int h, RDPixels ePixels, void* pDest, bool bFront)
{
    mr_WaitJobs(false); Flush();
    GLenum nFormat, nType;
    gl_Pixels(ePixels, &nFormat, &nType);
    static int s_nReads; if (s_nReads++ < 20) nolf_log("lettura dello schermo %d: %dx%d", s_nReads, w, h);
    Sync([&] { glReadPixels(x, s_nHeight-y-h,w,h,nFormat,nType,pDest); });
    uint32_t nPitch = w * (ePixels == RD_PIX_565 ? 2 : ePixels == RD_PIX_RGB ? 3 : 4);
    uint8_t* pRow = (uint8_t*)malloc(nPitch);
    if (!pRow)
        return;
    uint8_t* p = (uint8_t*)pDest;
    for (int i = 0; i < h / 2; i++)
    {
        memcpy(pRow, p + i * nPitch, nPitch);
        memcpy(p + i * nPitch, p + (h - 1 - i) * nPitch, nPitch);
        memcpy(p + (h - 1 - i) * nPitch, pRow, nPitch);
    }
    free(pRow);
}

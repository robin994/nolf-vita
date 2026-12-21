#include "mr.h"
#include "resources.hpp"
#include <vitaGL.h>
extern "C" void RenderDLLSetup(RenderStruct*);
static RenderStruct api;
static SharedTexture image, skins[2];
namespace play {static void init();static void close();}
static bool load_model();
static bool load_world();
static void free_world();
static void release_materials();
static bool world;
static FILE* logFile;
bool read_resource(FILE*,nolf::Range,void*);
static bool load(FILE* f,nolf::Range range,SharedTexture& image,int* alpha=nullptr) {
    if (!range.size || range.size>24*1024*1024) return false;
    auto bytes=static_cast<uint8_t*>(malloc(range.size));
    nolf::Level levels[8];
    if (!bytes || !read_resource(f,range,bytes) || !nolf::parse(bytes,range.size,levels)) {
        free(bytes);
        return false;
    }
    TextureData data{};
    memcpy(&data.m_Header,bytes,sizeof(DtxHeader));
    if(alpha)*alpha=nolf::alphaRef(data.m_Header.m_CommandString);
    for (unsigned i=0;i<data.m_Header.m_nMipmaps;i++) {
        const auto& m=levels[i];
        data.m_Mips[i]={m.width,m.height,bytes+m.offset,m.pitch,nullptr,0};
    }
    image.m_pEngineData=&data;
    api.BindTexture(&image,1);
    image.m_pEngineData=nullptr;
    free(bytes);
    return image.m_pRenderData!=nullptr;
}
extern "C" int boot_renderer() {
    logFile=fopen("ux0:data/NOLF10001/boot.log","w");
    RenderDLLSetup(&api);
    api.GetParameter=[](const char*) -> HCONSOLEVAR { return nullptr; };
    api.RunConsoleString=[](const char*) {};
    api.GetTexture=[](SharedTexture* t){return t->m_pEngineData;};
    api.FreeTexture=[](SharedTexture*){};
    RenderStructInit init{};
    init.m_hWnd=&api;
    init.m_Mode.m_Width=960;
    init.m_Mode.m_Height=544;
    init.m_Mode.m_BitDepth=32;
    if (api.Init(&init)) return 0;
    vglWaitVblankStart(GL_TRUE);
    FILE* f=fopen("ux0:data/NOLF10001/NOLF2.REZ","rb");
    nolf::Range entry{};
    bool archive=f && nolf::lookup(f,"MENU/SPRTEX/MAINMENU1.DTX",entry) && load(f,entry,image);
    if (f) fclose(f);
    if (!archive) {
        f=fopen("app0:menu.dtx","rb");
        if (f) {
            fseek(f,0,SEEK_END);
            load(f,{0,uint32_t(ftell(f))},image);
            fclose(f);
        }
    }
    bool model=load_model();
    play::init();
    world=load_world();
    if (logFile) {
        fprintf(logFile,"renderer=%s version=%u archive=%d model=%d world=%d texture_bytes=%u gl_error=%x\n",
            rd_Describe(),unsigned(init.m_nVersion),archive,model,world,unsigned(api.m_nBytes[2]),unsigned(glGetError()));
        fclose(logFile);logFile=nullptr;
    }
    rd_Disable(RD_DEPTH_TEST);
    rd_MatrixMode(RD_PROJECTION);
    rd_LoadIdentity();
    rd_Ortho(0,960,544,0,-1,1);
    rd_MatrixMode(RD_MODELVIEW);
    rd_LoadIdentity();
    return image.m_pRenderData!=nullptr;
}
extern "C" void draw_menu() {
    auto tex=static_cast<MRTexture*>(image.m_pRenderData);
    rd_ClearColor(.02f,.025f,.03f,1);
    rd_Clear(RD_CLEAR_COLOR);
    rd_Enable(RD_TEXTURE_2D);
    rd_BindTexture(tex->m_Id);
    rd_Color4f(1,1,1,1);
    rd_Begin(RD_TRIANGLE_FAN);
    rd_TexCoord2f(0,0); rd_Vertex2f(208,0);
    rd_TexCoord2f(1,0); rd_Vertex2f(752,0);
    rd_TexCoord2f(1,1); rd_Vertex2f(752,544);
    rd_TexCoord2f(0,1); rd_Vertex2f(208,544);
    rd_End();
}
extern "C" void present() { api.SwapBuffers(0); }
extern "C" void shutdown_renderer() {
    if (image.m_pRenderData) api.UnbindTexture(&image);
    for (auto& skin:skins) if (skin.m_pRenderData) api.UnbindTexture(&skin);
    free_world();
    release_materials();
    play::close();
    api.Term();
}

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
struct Vertex { float xyz[3]; uint8_t rgba[4]; float uv[2]; };
static_assert(sizeof(Vertex)==24);
struct Mesh {
    Vertex vertices[4096];
    uint16_t indices[8192];
    uint32_t count[2];
};
static Mesh mesh[5];
static bool ready;

static bool load_model() {
    FILE* file=fopen("app0:model.bin","rb");
    if (!file) return false;
    uint32_t header[2];
    bool ok=fread(header,4,2,file)==2 && header[0]==0x31434241 && header[1]==5;
    for (auto& lod : mesh) {
        uint32_t nv;
        ok=ok && fread(&nv,4,1,file)==1 && fread(lod.count,4,2,file)==2 &&
            nv<=4096 && lod.count[0]<=4096 && lod.count[1]<=4096-lod.count[0] &&
            fread(lod.vertices,sizeof(Vertex),nv,file)==nv &&
            fread(lod.indices,2,lod.count[0]+lod.count[1],file)==lod.count[0]+lod.count[1];
        if (!ok) break;
        for (unsigned i=0;i<lod.count[0]+lod.count[1];i++)
            if (lod.indices[i]>=nv) ok=false;
    }
    fclose(file);
    if (!ok) return false;
    file=fopen("ux0:data/NOLF10001/NOLF.REZ","rb");
    if (file) {
        const char* names[]={"CHARS/SKINS/COSMONAUT_ACTION.DTX","CHARS/SKINS/COSMONAUT_ACTION_HEAD.DTX"};
        for (int i=0;i<2;++i) {
            nolf::Range r;
            if (nolf::lookup(file,names[i],r)) load(file,r,skins[i]);
        }
        fclose(file);
    }
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    ready=true;
    return true;
}

#include <cmath>
#include "world.inc"
#include "play.inc"
#include "action.hpp"
#ifdef NOLF_VERIFY
#include "../tests/verify.inc"
#endif
extern "C" void draw_frame(unsigned buttons,int lx,int ly,int rx,int ry) {
    static unsigned old=0,lod=0;
    static bool menu=false,spin=true;
    static float yaw=0,pitch=0;
    static uint64_t last=0;
    unsigned press=buttons&~old;
    old=buttons;

    if (press&SCE_CTRL_TRIANGLE) spin=!spin;
    if (press&SCE_CTRL_RIGHT) lod=(lod+1)%5;
    if (press&SCE_CTRL_LEFT) lod=(lod+4)%5;
    const auto now=sceKernelGetProcessTimeWide();
    float dt=last ? fminf(.1f,(now-last)*.000001f) : 0;
    last=now;
    if (!tourFrame) {
        FILE* flag=fopen("ux0:data/NOLF10001/tour.flag","rb");
        tour=flag!=nullptr;
        play::start();
        if (flag) fclose(flag);
    }
    ++tourFrame;
    bool advance=tour && tourFrame%10==0 && tourFrame/10<levelCount;
#ifdef NOLF_VERIFY
    press=verify::complete && !verify::stopped ? SCE_CTRL_CROSS : 0;
#endif
    int selected=-1;
#ifndef NOLF_VERIFY
    if(!tour){
        bool wasChoosing=play::choosing;
        selected=play::choose(press);
        if(play::choosing){render_world();play::drawCatalog();return;}
        if(wasChoosing){press=buttons=0;dt=0;}
    }
#endif
    bool toggle=(press&SCE_CTRL_SELECT) && (!play::catalog.ready || !play::available);
    if(toggle)play::explore=!play::explore;
    int next=play::catalog.next(level);
    bool resume=play::active && (press&SCE_CTRL_CROSS) && (mission::s.failed || (mission::s.exit && next>=0));
    if (selected>=0 || toggle || resume || advance || (play::explore && (press&(SCE_CTRL_UP|SCE_CTRL_DOWN)))) {
        glFinish();
        free_world();
        auto entry=script::Entry::Fresh;
        if(resume && mission::s.failed)entry=script::Entry::Retry;
        else if(resume && !strncmp(levels[level],levels[next],3))
            entry=script::Entry::Continue;
        if(selected>=0)level=selected;
        else if(resume){if(!mission::s.failed)level=next;}
        else if(!toggle)level=(level+((press&SCE_CTRL_DOWN)?levelCount-1:1))%levelCount;
        tilt=0;
        world=load_world();
#ifdef NOLF_VERIFY
        play::start(entry);
#else
        play::start(entry,play::restoring?&play::saves.latest.player:nullptr);
        if(!tour && resume && selected<0 && entry!=script::Entry::Retry && play::active)
            play::saves.write(play::saveDir,mission::entrance());
#endif
        menu=false;
        press=0;dt=0;
    }
    if(play::active){
#ifdef NOLF_VERIFY
        for(unsigned i=0;i<NOLF_VERIFY_STEPS;++i){
            verify::run();
            if(verify::complete || verify::stopped)break;
        }
        render_world();
        play::draw();
        return;
#endif
        auto& state=mission::s;
        if(!state.choices.empty()){
            unsigned size=state.choices.size();
            if(press&SCE_CTRL_UP)state.selection=(state.selection+size-1)%size;
            if(press&SCE_CTRL_DOWN)state.selection=(state.selection+1)%size;
            press&=SCE_CTRL_CROSS;
        }
        if((press&SCE_CTRL_DOWN) && !state.failed && !state.exit)play::paused=!play::paused;
        if(play::paused){render_world();play::draw();return;}
        if(state.sunglasses && !state.failed && !state.exit && !mission::inCinema() &&
           (buttons&SCE_CTRL_LTRIGGER) && (press&SCE_CTRL_TRIANGLE)){
            state.cameraActive=!state.cameraActive;
            state.cameraZoom=0;play::scopeToggle=false;
            press&=~SCE_CTRL_TRIANGLE;
        }
        if((press&SCE_CTRL_UP) && (buttons&SCE_CTRL_LTRIGGER) && state.zip.owned &&
           !state.cameraActive && !state.failed && !state.exit && !mission::inCinema()){
            state.equip(state.gadget==mission::Gadget::Zipcord?mission::Gadget::None:mission::Gadget::Zipcord,2);
            play::scopeToggle=false;
            press&=~SCE_CTRL_UP;
        }
        if(press&SCE_CTRL_UP){
            if(state.cameraActive)state.cameraZoom=(state.cameraZoom+1)%3;
            else play::scopeToggle=!play::scopeToggle;
        }
        if(press&SCE_CTRL_RIGHT){
            if(state.scene==52 && (buttons&SCE_CTRL_LTRIGGER))state.flashlight=!state.flashlight;
            else play::assist=!play::assist;
        }
        zoom=(state.weapons && state.gadget==mission::Gadget::None && (play::scopeToggle || (buttons&SCE_CTRL_LTRIGGER)))?(state.gun%2?4.f:1.6f):1.f;
        // Match the PC 20 and 7 degree horizontal fields on a 4:3 viewport
        // while keeping the vertical field unchanged on the wider Vita.
        if(state.cameraActive)zoom=state.cameraZoom==0?1.f:1.f/tanf((state.cameraZoom==1?10.f:3.5f)*.0174532925f);
        if(state.failed || state.exit)dt=0;
        state.spread=zoom>1 ? 0.f : std::min(1.f,.25f+fabsf(axis(lx))+fabsf(axis(ly)));
        float yaw=camera[3]+axis(rx)*dt*2.5f/zoom;
        tilt=std::clamp(tilt-axis(ry)*dt*2/zoom,-1.5f,1.5f);
        float pitch=std::clamp(tilt+state.recoil,-1.5f,1.5f);
        auto action=play::controls.sample(axis(lx),axis(ly),yaw,pitch,map.body.swimming,
            buttons&SCE_CTRL_CIRCLE,buttons&SCE_CTRL_LEFT,buttons&SCE_CTRL_RTRIGGER,
            press&SCE_CTRL_SQUARE,press&SCE_CTRL_CROSS);
        // D-pad left already selects the PC duck control. On land it
        // also lets a digital stick approach guards below running speed.
        if(state.scene==52 && !map.body.swimming && (buttons&SCE_CTRL_LEFT)){
            action.x*=.4f;action.z*=.4f;
        }
        if(state.coin && !state.cameraActive && (buttons&SCE_CTRL_LTRIGGER) && (press&SCE_CTRL_SQUARE)){
            action.reload=0;
            if(!state.failed && !state.exit && !mission::inCinema())mission::throwCoin(pitch);
        }
        int shot=mission::simulate(map,camera,dt,action,press&SCE_CTRL_TRIANGLE);
        if(shot>=0)play::sound=shot;
        walking=state.grounded;
        float view=tilt;tilt=pitch;
        render_world();
        play::draw();
        tilt=view;
        return;
    }
    if (press&SCE_CTRL_CROSS) menu=!menu;
    if ((press&SCE_CTRL_SQUARE) && batchCount) world=!world;
    if (world && !menu) {
        draw_world(buttons,lx,ly,rx,ry,dt);
        return;
    }
    if (!ready || menu) {
        rd_Disable(RD_DEPTH_TEST);
        rd_MatrixMode(RD_PROJECTION);
        rd_LoadIdentity();
        rd_Ortho(0,960,544,0,-1,1);
        rd_MatrixMode(RD_MODELVIEW);
        rd_LoadIdentity();
        draw_menu();
        return;
    }
    yaw+=dt*((spin?24:0)+(abs(rx)>20?rx:0));
    pitch+=dt*(abs(ry)>20?ry:0);
    if (pitch>80) pitch=80;
    if (pitch< -80) pitch=-80;
    rd_Enable(RD_DEPTH_TEST);
    rd_ClearColor(.045f,.075f,.12f,1);
    rd_Clear(RD_CLEAR_COLOR|RD_CLEAR_DEPTH);
    rd_MatrixMode(RD_PROJECTION);
    rd_LoadIdentity();
    rd_Ortho(-102,102,-58,58,-120,120);
    rd_MatrixMode(RD_MODELVIEW);
    rd_LoadIdentity();
    glRotatef(pitch,1,0,0);
    glRotatef(yaw,0,1,0);
    const auto& m=mesh[lod];
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3,GL_FLOAT,sizeof(Vertex),m.vertices->xyz);
    glColorPointer(4,GL_UNSIGNED_BYTE,sizeof(Vertex),m.vertices->rgba);
    for (int i=0;i<2;++i) {
        auto tex=static_cast<MRTexture*>(skins[i].m_pRenderData);
        if (tex) {
            rd_Enable(RD_TEXTURE_2D);
            rd_BindTexture(tex->m_Id);
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            glTexCoordPointer(2,GL_FLOAT,sizeof(Vertex),m.vertices->uv);
        } else rd_Disable(RD_TEXTURE_2D);
        glDrawElements(GL_TRIANGLES,m.count[i],GL_UNSIGNED_SHORT,m.indices+(i?m.count[0]:0));
        if (tex) glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

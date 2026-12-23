#include "game.hpp"
#include "checkpoint.hpp"
#include "replication.hpp"
#include "controls.hpp"
#include "navigation.hpp"
#include <psp2/audioout.h>
#include <atomic>
#include "campaign.hpp"
namespace play {
static campaign::Catalog catalog;
#ifndef NOLF_VERIFY
static mission::Saves saves;
static constexpr auto saveDir="ux0:data/NOLF10001/";
static bool restoring;
#endif
static_assert(levelCount==campaign::Catalog::size);
static Mesh cast[26];
static SharedTexture look[26][2];
static bool available,active,explore;
static GLuint atlas;
static unsigned char widths[128];
static SharedTexture scope,cable;
static std::atomic<bool> pulling{false};
static bool assist,paused,scopeToggle;
static mission::client::Controls controls;
static std::vector<short> samples[13];
static std::atomic<int> decoderVolume{0};
static std::atomic<int> voiceRequest{-1};
static std::atomic<bool> quiet{false};
static unsigned voiceSerial;
static std::atomic<int> sound{-1};
static std::atomic<bool> stop{false};
static int thread=-1;
static int mixer(SceSize,void*){
    int port=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM,512,22050,SCE_AUDIO_OUT_MODE_MONO);
    if(port<0)return port;
    FILE* voice=nullptr;
    int gun=-1;
    unsigned pos=0,loop=0,cord=0;
    while(!stop.load()){
        short pcm[512]={};
        int line=voiceRequest.exchange(-1);
        if(line>=0){
            if(voice)fclose(voice);
            voice=nullptr;
            if(line){
                char path[80];
                snprintf(path,sizeof(path),"ux0:data/NOLF10001/voice/%d.pcm",line);
                voice=fopen(path,"rb");
            }
        }
        if(voice && !quiet && fread(pcm,2,512,voice)<512){fclose(voice);voice=nullptr;}
        int next=sound.exchange(-1);
        if(next>=0){gun=next;pos=0;}
        if(gun>=0)for(auto& x:pcm){
            if(pos>=samples[gun].size()){gun=-1;break;}
            x=std::clamp(int(x)+samples[gun][pos++],-32768,32767);
        }
        int gain=decoderVolume.load();
        if(!gain)loop=0;
        else if(!quiet && !samples[7].empty())for(auto& x:pcm){
            x=std::clamp(int(x)+gain*samples[7][loop]/256,-32768,32767);
            if(++loop==samples[7].size())loop=0;
        }
        if(!pulling)cord=0;
        else if(!quiet && !samples[11].empty())for(auto& x:pcm){
            x=std::clamp(int(x)+samples[11][cord],-32768,32767);
            if(++cord==samples[11].size())cord=0;
        }
        if(sceAudioOutOutput(port,pcm)<0)break;
    }
    if(voice)fclose(voice);
    sceAudioOutReleasePort(port);
    return 0;
}
struct Clip {
    std::vector<unsigned> times;
    std::vector<float> positions;
};
static Clip clips[26][18];
static unsigned vertices[26];
static bool load_poses(FILE* f){
    char magic[4];
    if(!fread(magic,4,1,f)||memcmp(magic,"ABCC",4))return false;
    size_t budget=24*1024*1024;
    for(int id=0;id<25;id++){
        unsigned n;
        if(!fread(&n,4,1,f)||n!=vertices[id])return false;
        for(int motion=0;motion<(id==3?18:id==23?17:(id==0 || id==21)?4:3);motion++){
            auto& clip=clips[id][motion];
            unsigned count;
            if(!fread(&count,4,1,f)||count<2||count>512||count*n*12>budget)return false;
            budget-=count*n*12;
            clip.times.resize(count);
            clip.positions.resize(count*n*3);
            if(fread(clip.times.data(),4,count,f)!=count || clip.times.front()!=0 ||
               !clip.times.back() || !std::is_sorted(clip.times.begin(),clip.times.end()) ||
               fread(clip.positions.data(),12,count*n,f)!=count*n)return false;
        }
    }
    return true;
}
static void pose(int id,int motion,float t){
    auto& clip=clips[id][motion];
    unsigned n=vertices[id];
    float ms=fmodf(fmaxf(0,t)*1000.f,float(clip.times.back()));
    unsigned b=std::upper_bound(clip.times.begin(),clip.times.end(),ms)-clip.times.begin();
    if(b>=clip.times.size())b=clip.times.size()-1;
    unsigned a=b-1;
    float mix=(ms-clip.times[a])/std::max(1u,clip.times[b]-clip.times[a]);
    auto prev=clip.positions.data()+3*n*a;
    auto next=clip.positions.data()+3*n*b;
    for(unsigned i=0;i<n;++i){
        for(float& p:cast[id].vertices[i].xyz){
            p=*prev+(*next-*prev)*mix;
            ++prev;++next;
        }
    }
}
static bool meshes(FILE* f){
    int slot=0;
    for(auto& m:cast){
        unsigned n;
        if(!fread(&n,4,1,f)||!n||n>4096||fread(m.count,4,2,f)!=2 ||
           m.count[0]>8192||m.count[1]>8192-m.count[0])return false;
        vertices[slot]=n;
        unsigned count=m.count[0]+m.count[1];
        if(fread(m.vertices,24,n,f)!=n||fread(m.indices,2,count,f)!=count)return false;
        for(unsigned j=0;j<count;j++)if(m.indices[j]>=n)return false;
        for(int k=0;k<(slot>=22?1:2);++k){
            auto& skin=look[slot][k];
            unsigned bytes;
            if(!fread(&bytes,4,1,f))return false;
            unsigned offset=ftell(f);
            if(!load(f,{offset,bytes},skin)||fseek(f,offset+bytes,SEEK_SET))return false;
        }
        ++slot;
    }
    return true;
}
static void init(){
    if(FILE* index=fopen("ux0:data/NOLF10001/campaign.bin","rb")){
        catalog.load(index);
        fclose(index);
    }
    FILE* f=fopen("ux0:data/NOLF10001/cast.bin","rb");
    if(!f)return;
    bool ok=meshes(f);fclose(f);
    if(!ok)return;
    f=fopen("ux0:data/NOLF10001/poses.bin","rb");
    if(!f)return;
    ok=load_poses(f);fclose(f);
    if(!ok)return;
    f=fopen("ux0:data/NOLF10001/hud.bin","rb");
    if(!f)return;
    std::vector<unsigned> pixels(512*256);
    ok=fread(pixels.data(),4,pixels.size(),f)==pixels.size() && fread(widths,1,128,f)==128;
    fclose(f);
    f=fopen("ux0:data/NOLF10001/NOLF2.REZ","rb");
    if(f){
        nolf::Range r;
        if(nolf::lookup(f,"SFX/TEST/ZIPCORD.DTX",r))load(f,r,cable);
        if(nolf::lookup(f,"STATBAR/SPRTEX/SCOPE1_FADE.DTX",r))load(f,r,scope);
        fclose(f);
    }
    if(!ok)return;
    glGenTextures(1,&atlas);glBindTexture(GL_TEXTURE_2D,atlas);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,512,256,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    available=true;
#ifdef NOLF_VERIFY
    if(FILE* intro=fopen("ux0:data/NOLF10001/intro.flag","rb")){
        if(catalog.ready)level=catalog.scenes[0].level;
        fclose(intro);
    }
#else
    if(catalog.ready){
        FILE* flag=fopen("ux0:data/NOLF10001/tour.flag","rb");
        if(!flag)flag=fopen("ux0:data/NOLF10001/walk.flag","rb");
        if(flag)fclose(flag);
        else {level=catalog.scenes[0].level;saves.read(saveDir);}
    }
#endif
    const char* guns[]={"P38","DRAGUNOV","S&W","DELISLE","SUNGLASSES","LIGHTER","WELDER","CODEDEC","CAMERADIS","ZIPFIRE","ZIPMISS","ZIPLOOP","SPEARGUN"};
    for(int i=0;i<13;i++){
        char path[80];
        snprintf(path,sizeof(path),"ux0:data/NOLF10001/%s.pcm",guns[i]);
        f=fopen(path,"rb");
        if(f){
            samples[i].resize(22050*5);
            samples[i].resize(fread(samples[i].data(),2,samples[i].size(),f));
            fclose(f);
        }
    }
    thread=sceKernelCreateThread("NOLF audio",mixer,0x10000100,32768,0,0,nullptr);
    if(thread>=0 && sceKernelStartThread(thread,0,nullptr)<0){sceKernelDeleteThread(thread);thread=-1;}
}
static void close(){
    if(thread>=0){
        stop=true;sceKernelWaitThreadEnd(thread,nullptr,nullptr);sceKernelDeleteThread(thread);
    }
    if(cable.m_pRenderData)api.UnbindTexture(&cable);
    if(scope.m_pRenderData)api.UnbindTexture(&scope);
    if(atlas)glDeleteTextures(1,&atlas);
    for(auto& pair:look)for(auto& t:pair)if(t.m_pRenderData)api.UnbindTexture(&t);
}
static void start(script::Entry entry=script::Entry::Fresh,const mission::Checkpoint* saved=nullptr){
    pulling=false;decoderVolume=0;voiceRequest=0;voiceSerial=0;quiet=false;
    active=false;zoom=1;paused=scopeToggle=false;controls={};
    if(!available || explore || replay || (level>=4 && !catalog.ready) || !world || !hasCollision)return;
    char path[80];
    snprintf(path,sizeof(path),"ux0:data/NOLF10001/%s.evt",levels[level]);
    FILE* f=fopen(path,"rb");
    if(!f)return;
    active=mission::begin(f,level+1,map,camera,entry,saved);
    fclose(f);
    if(active)walking=mission::s.grounded;
    snprintf(path,sizeof(path),"ux0:data/NOLF10001/%s.nav",levels[level]);
    f=fopen(path,"rb");
    bool nav=navigation::load(f,map);
    if(f)fclose(f);
    f=fopen("ux0:data/NOLF10001/mission.log","a");
    if(f){
        fprintf(f,"%s active=%d ground=%d actors=%u objective=%d nav=%d gl=%x\n",levels[level],active,walking,unsigned(mission::s.actors.size()),script::has(5001),nav,unsigned(glGetError()));
        fclose(f);
    }
}
static void drawMesh(int id){
    auto& m=cast[id];
    glVertexPointer(3,GL_FLOAT,sizeof(Vertex),m.vertices->xyz);
    glColorPointer(4,GL_UNSIGNED_BYTE,sizeof(Vertex),m.vertices->rgba);
    glTexCoordPointer(2,GL_FLOAT,sizeof(Vertex),m.vertices->uv);
    for(int k=0;k<2;k++){
        if(!m.count[k])continue;
        rd_BindTexture(static_cast<MRTexture*>(look[id][k].m_pRenderData)->m_Id);
        glDrawElements(GL_TRIANGLES,m.count[k],GL_UNSIGNED_SHORT,m.indices+(k?m.count[0]:0));
    }
}
static Vertex hud[1536];
static unsigned used;
static uint8_t tint[4];
static void color(float r,float g,float b,float a){
    tint[0]=r*255;tint[1]=g*255;tint[2]=b*255;tint[3]=a*255;
}
static void quad(float x,float y,float w,float h,float u=4,float v=4,float du=0,float dv=0){
    if(used+6>1536)return;
    for(int k:{0,1,2,0,2,3}){
        float i=k==1 || k==2,j=k>=2;
        auto& p=hud[used++];
        p={{x+w*i,y+h*j,0},{},{(u+du*i)/512,(v+dv*j)/256}};
        memcpy(p.rgba,tint,4);
    }
}
static void flush(){
    glEnableClientState(GL_VERTEX_ARRAY);glEnableClientState(GL_COLOR_ARRAY);glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glVertexPointer(3,GL_FLOAT,sizeof(Vertex),hud->xyz);
    glColorPointer(4,GL_UNSIGNED_BYTE,sizeof(Vertex),hud->rgba);
    glTexCoordPointer(2,GL_FLOAT,sizeof(Vertex),hud->uv);
    glDrawArrays(GL_TRIANGLES,0,used);
    glDisableClientState(GL_VERTEX_ARRAY);glDisableClientState(GL_COLOR_ARRAY);glDisableClientState(GL_TEXTURE_COORD_ARRAY);
}
static void label(float x,float y,const char* text){
    for(;*text;++text){
        unsigned c=(unsigned char)*text;
        if(c>=128 || !widths[c]){x+=6;continue;}
        float w=widths[c];
        quad(x,y,w*1.13f,21,c%16*32,c/16*32,w,19);
        x+=roundf(w*1.13f)+2;
    }
}
#ifndef NOLF_VERIFY
static bool choosing;
static int selected;
static int choose(unsigned press){
    restoring=false;
    if(!available || !catalog.ready)return -1;
    if(press&SCE_CTRL_SELECT){
        choosing=!choosing;
        selected=catalog.rank(level);
    }
    if(!choosing)return -1;
    if(press&SCE_CTRL_CIRCLE){choosing=false;return -1;}
    int count=catalog.size;
    if(press&SCE_CTRL_UP)selected=(selected+count-1)%count;
    if(press&SCE_CTRL_DOWN)selected=(selected+1)%count;
    if(press&(SCE_CTRL_LEFT|SCE_CTRL_RIGHT)){
        int step=press&SCE_CTRL_LEFT?-1:1;
        auto title=catalog.scenes[selected].title;
        for(int i=0;i<count;i++){
            selected=(selected+step+count)%count;
            if(strcmp(title,catalog.scenes[selected].title))break;
        }
        while(selected && !strcmp(catalog.scenes[selected-1].title,catalog.scenes[selected].title))--selected;
    }
    if((press&SCE_CTRL_SQUARE) && saves.latest.serial){
        choosing=explore=false;
        restoring=true;
        return saves.latest.player.scene-1;
    }
    if(press&(SCE_CTRL_CROSS|SCE_CTRL_TRIANGLE)){
        choosing=false;
        explore=press&SCE_CTRL_TRIANGLE;
        return catalog.scenes[selected].level;
    }
    return -1;
}
static void drawCatalog(){
    quiet=true;
    glDisable(GL_DEPTH_TEST);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,960,544,0,-1,1);
    glMatrixMode(GL_MODELVIEW);glLoadIdentity();glBindTexture(GL_TEXTURE_2D,atlas);
    used=0;
    color(.02f,.03f,.05f,.94f);quad(88,56,784,432);
    color(1,.83f,.3f,1);label(128,85,"CAMPAIGN    /    SCENE SELECT");
    if(saves.latest.serial){
        char text[48];
        snprintf(text,sizeof text,"Square  Resume %s",levels[saves.latest.player.scene-1]);
        label(558,85,text);
    }
    if(saves.failed)label(128,111,"Checkpoint write failed");
    for(int i=-3;i<=3;i++){
        int index=selected+i;
        if(index<0 || index>=catalog.size)continue;
        float y=250+i*36;
        auto& row=catalog.scenes[index];
        if(!i){color(.45f,.19f,.04f,1);quad(112,y-6,736,32);}
        color(1,1,1,i?.65f:1);
        label(130,y,levels[row.level]);label(252,y,row.title);
        if(!i)label(690,y,row.level<4?"Prototype":"Experimental");
        flush();used=0;
    }
    color(1,.83f,.3f,1);label(128,406,"Up/Down  Scene     Left/Right  Chapter");
    color(1,1,1,1);label(128,440,"X  Start     Triangle  Explore     Circle  Back");
    if(used)flush();
    glDisable(GL_BLEND);glColor4f(1,1,1,1);
}
#endif
static void marker(walk::Point pos,bool enemy){
    auto p=mission::eye();
    float x=pos.x-p.x,z=pos.z-p.z,y=pos.y-p.y;
    float f=x*sinf(camera[3])+z*cosf(camera[3]);
    float h=x*cosf(camera[3])-z*sinf(camera[3]);
    float depth=f*cosf(tilt)+y*sinf(tilt);
    float u=480+362.6667f*zoom*h/fmaxf(1,depth);
    float v=272-335.9f*zoom*(y*cosf(tilt)-f*sinf(tilt))/fmaxf(1,depth);
    if(depth<=0)u=h<0?22:938;
    u=std::clamp(u,22.f,938.f);v=std::clamp(v,80.f,460.f);
    color(1,enemy?.16f:.83f,enemy?.10f:.2f,1);
    quad(u-6,v-3,12,5);quad(u-2,v,4,6);
}
static unsigned wrapText(const std::string& text,std::string* rows){
    size_t i=0;
    unsigned count=0;
    while(count<5 && i<text.size()){
        unsigned width=0;
        size_t end=i,space=i;
        while(end<text.size()){
            unsigned c=(unsigned char)text[end];
            width+=c<128 && widths[c]?unsigned(roundf(widths[c]*1.13f))+2:6;
            if(width>836)break;
            if(c==' ')space=end;
            ++end;
        }
        if(end<text.size() && space>i)end=space;
        rows[count++]=text.substr(i,end-i);
        i=end;
        while(i<text.size() && text[i]==' ')++i;
    }
    return count;
}
static void caption(const std::string& text){
    if(text.empty())return;
    if(used)flush();
    used=0;
    std::string rows[5];
    unsigned count=wrapText(text,rows);
    float y=460-count*23;
    color(0,0,0,.78f);quad(46,y-6,868,count*23+10);
    color(1,1,1,1);
    for(unsigned j=0;j<count;j++){
        label(62,y+23*j,rows[j].c_str());
        flush();used=0;
    }
}
static void draw(){
    quiet=paused;
    pulling=mission::s.zip.active>=0;
    decoderVolume=mission::s.decoderVolume;
    if(voiceSerial!=mission::s.voiceSerial){
        voiceSerial=mission::s.voiceSerial;
        voiceRequest=mission::s.voice;
    }
    auto& s=mission::s;
    glEnableClientState(GL_VERTEX_ARRAY);glEnableClientState(GL_TEXTURE_COORD_ARRAY);glEnableClientState(GL_COLOR_ARRAY);
    mission::client::publish(s.actors);
    for(auto& a:mission::client::entities())if(a.hp && mission::distance(a.pos,mission::eye())<4000){
        int motion=a.walking || mission::distance(a.pos,a.goal)>=1 ? 1 : a.hostile() && a.timer>0 && !a.assassin ? 2 : 0;
        float clock=motion==2?.30f-a.timer:s.time+fabsf(a.pos.x)*.0001f;
        if(a.duck && a.model==3)motion=4;
        if(a.motion>=0){
            motion=a.motion;clock=a.motionTime;
            // Steps and shots hold their final frame instead of looping.
            if(motion!=4 && motion!=5 && motion!=10 && motion!=11 && motion!=16)
                clock=std::min(clock,(clips[a.model][motion].times.back()-1)*.001f);
        }
        pose(a.model,motion,clock);
        glPushMatrix();glTranslatef(a.pos.x,a.pos.y,a.pos.z);
        glRotatef(a.yaw*57.29578f,0,1,0);drawMesh(a.model);
        if(a.hostile()){
            int held=a.model==0?22:a.model==21?24:23;
            pose(held,motion>=4?motion-1:motion,clock);drawMesh(held);
        }
        glPopMatrix();
    }
    for(auto& a:mission::client::entities())if(a.body && a.hostile() && mission::distance(a.pos,mission::eye())<4000){
        float duration=(clips[a.model][3].times.back()-1)*.001f;
        pose(a.model,3,std::min(duration,s.time-a.deathTime));
        float low=1e6f;
        for(unsigned j=0;j<vertices[a.model];++j)low=std::min(low,cast[a.model].vertices[j].xyz[1]);
        glPushMatrix();glTranslatef(a.pos.x,a.pos.y-45-low,a.pos.z);
        glRotatef(a.yaw*57.29578f,0,1,0);drawMesh(a.model);glPopMatrix();
    }
    if(s.corpse){
        for(auto& a:s.actors)if(a.name=="decayai"){
            pose(a.model,2,(clips[a.model][2].times.back()-1)*.001f);
            float ground=a.pos.y;
            map.stand(a.pos.x,a.pos.z,ground);
            float low=1e6f;
            for(unsigned j=0;j<vertices[a.model];++j)low=std::min(low,cast[a.model].vertices[j].xyz[1]);
            glPushMatrix();glTranslatef(a.pos.x,ground-45-low,a.pos.z);
            glRotatef(a.yaw*57.29578f,0,1,0);
            drawMesh(a.model);glPopMatrix();
        }
    }
    for(auto& dart:s.spears){
        glPushMatrix();glTranslatef(dart.pos.x,dart.pos.y,dart.pos.z);
        glRotatef(atan2f(dart.dir.x,dart.dir.z)*57.29578f,0,1,0);
        glRotatef(-asinf(std::clamp(dart.dir.y,-1.f,1.f))*57.29578f,1,0,0);
        glScalef(20,20,20);drawMesh(25);glPopMatrix();
    }
    if(s.zip.active>=0 && cable.m_pRenderData){
        // CharacterFX uses the player origin when the PV model has no ZipCord socket.
        auto end=s.zip.hooks[s.zip.active].pos;
        float dx=end.x-camera[0],dz=end.z-camera[2],len=hypotf(dx,dz);
        float x=len>.001f?dz/len:cosf(camera[3]),z=len>.001f?-dx/len:-sinf(camera[3]);
        Vertex strip[4];
        for(int i=0;i<4;i++){
            float side=(i&1)?1.f:-1.f;
            walk::Point p=i<2?walk::Point{camera[0],camera[1],camera[2]}:end;
            strip[i]={{p.x+x*side,p.y,p.z+z*side},{255,255,255,255},{float(i/2),float(i&1)}};
        }
        glDisable(GL_DEPTH_TEST);
        rd_BindTexture(static_cast<MRTexture*>(cable.m_pRenderData)->m_Id);
        glVertexPointer(3,GL_FLOAT,sizeof(Vertex),strip->xyz);
        glColorPointer(4,GL_UNSIGNED_BYTE,sizeof(Vertex),strip->rgba);
        glTexCoordPointer(2,GL_FLOAT,sizeof(Vertex),strip->uv);
        glDrawArrays(GL_TRIANGLE_STRIP,0,4);
        glEnable(GL_DEPTH_TEST);
    }
    bool gadget=s.gadget!=mission::Gadget::None;
    if(!s.cameraActive && zoom==1 && (s.weapons || gadget)){
        glClear(GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION);glLoadIdentity();
        glFrustumf(-.0132353f,.0132353f,-.008098f,.008098f,.01f,16);
        glMatrixMode(GL_MODELVIEW);glLoadIdentity();
        glScalef(1,1,-1);
        int weapon=s.gun==4?20:s.gun<2?4+s.gun:6+s.gun;
        if(gadget){
            // First-person Pos values from GOTY WEAPONS.TXT.
            static constexpr float offsets[][3]={{.4f,-.8f,1.9f},{.3f,-.5f,1.9f},{.3f,-.8f,1.8f},
                {.4f,-.7f,1.8f},{.3f,-1.f,1.9f},{.3f,-1.f,1.9f},{.3f,-.9f,2.2f},{.3f,-1.f,2.3f}};
            unsigned index=unsigned(s.gadget)-1;
            weapon=12+index;
            auto p=offsets[index];
            glTranslatef(p[0],p[1],p[2]);
            float elapsed=s.time-s.gadgetStart;
            int motion=elapsed*1000<clips[weapon][s.gadgetMotion].times.back()?s.gadgetMotion:0;
            pose(weapon,motion,elapsed);
        }else{
            if(s.gun==4)glTranslatef(.3f,-.8f,.5f);
            else glTranslatef(.4f,s.gun%2?-1.f:-.5f,s.gun%2?.7f:1.3f);
            if(s.reload>0)pose(weapon,2,(s.gun==4?2.2f:1.55f)-s.reload);
            else if(s.sinceShot*1000<clips[weapon][1].times.back())pose(weapon,1,s.sinceShot);
            else pose(weapon,0,s.time);
        }
        drawMesh(weapon);
    }
    glDisableClientState(GL_VERTEX_ARRAY);glDisableClientState(GL_TEXTURE_COORD_ARRAY);glDisableClientState(GL_COLOR_ARRAY);
    glDisable(GL_DEPTH_TEST);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,960,544,0,-1,1);
    glMatrixMode(GL_MODELVIEW);glLoadIdentity();glBindTexture(GL_TEXTURE_2D,atlas);
    used=0;
    if(s.flashlight){
        color(1,.95f,.65f,1);label(740,25,"Flashlight on");
    }
    if(s.hurt>0){color(1,0,0,.24f);quad(0,0,960,544);}
    if(assist && s.marked){
        auto mark=s.mark;
        if(s.scene==4 && s.phase && camera[0]<-2800){
            if(camera[1]>-1000)mark={-4864,-300,-6240};
            else if(camera[0]<-4150)mark={-4096,-1264,-6528};
            else mark={-2768,-1210,-6256};
        }
        marker(mark,false);
    }
    if(assist)for(auto& a:mission::client::entities())if(a.hp && a.hostile() && (a.assassin || mission::distance(a.pos,mission::eye())<850)){
        auto p=a.pos;p.y+=61;marker(p,true);
    }
    if(s.cameraActive){
        color(0,0,0,.7f);quad(21,24,257,31);
        color(1,1,1,1);label(29,29,"Camera Mode Active");
        quad(468,271,24,2);quad(479,260,2,24);
        if(s.shutter>.38f){color(0,0,0,.8f);quad(0,0,960,544);}
        label(380,496,s.hint);
    }else if(zoom>2){
        if(scope.m_pRenderData){
            if(used)flush();
            glBindTexture(GL_TEXTURE_2D,static_cast<MRTexture*>(scope.m_pRenderData)->m_Id);
            used=0;color(1,1,1,1);quad(117,0,726,544,0,0,512,256);flush();
            glBindTexture(GL_TEXTURE_2D,atlas);used=0;
        }
        color(0,0,0,1);quad(0,0,117,544);quad(843,0,117,544);
        // PlayerStats::DrawScope, default 4:3 mask and type 1 posts.
        quad(217,270,241,4);quad(502,270,241,4);quad(478,28,4,222);quad(478,294,4,222);
        quad(458,272,44,1);quad(480,250,1,44);
        color(140.f/255,128.f/255,20.f/255,1);
        quad(217,271,240,2);quad(503,271,240,2);quad(479,28,2,221);quad(479,295,2,221);
    }else{
        float gap=int(5+3*s.spread);
        color(1,1,1,1);
        quad(480-2*gap,271,gap,2);quad(480+gap,271,gap,2);
        quad(479,272-2*gap,2,gap);quad(479,272+gap,2,gap);
        // HUDLayout0, with 640x480 offsets anchored to widescreen edges.
        color(0,0,0,.52f);quad(18,505,116,16);
        color(1,1,1,.65f);quad(19,506,s.health*1.13f,14,16.5f,.5f,2,11);
        if(s.weapons && !gadget){
            color(1,1,1,1);quad(833,492,27,27,32,0,24,24);
            char ammo[32];
            snprintf(ammo,sizeof(ammo),"%d/%d",s.ammo[s.gun],s.reserve[s.gun]);
            color(0,0,0,1);label(864,494,ammo);
            color(.94f,.94f,.5f,1);label(863,493,ammo);
            if(s.reload>0)label(840,465,"Reload");
        }
        if(s.goal && (s.time<4 || assist)){
            color(0,0,0,1);label(26,24,script::label(s.goal));
            color(1,1,1,1);label(25,23,script::label(s.goal));
        }
        const char* hint=s.hint;
        if(assist && !*hint && s.scene==4 && s.phase && camera[0]<-4150)hint="Dive into the well";
        if(s.air<100){
            color(0,0,0,.52f);quad(18,484,116,12);
            color(.4f,.85f,1,.85f);quad(19,485,s.air*1.13f,10);
        }
        if(map.body.swimming){
            color(.02f,.24f,.33f,.34f);quad(0,0,960,544);
            if(!mission::inCinema())hint="Circle  Swim up    Left  Dive";
        }
        color(0,0,0,1);label(405,497,hint);
        color(1,1,1,1);label(404,496,hint);
    }
    caption(s.time<s.intelUntil && s.subtitle.empty()?s.intelText:s.subtitle);
    if(!s.choices.empty()){
        if(used){flush();used=0;}
        float y=42;
        color(0,0,0,.92f);quad(46,y-4,868,33);
        color(1,.82f,.3f,1);label(62,y,"Up / Down     X  Select");
        y+=33;
        for(unsigned j=0;j<s.choices.size();j++){
            std::string rows[5];
            unsigned count=wrapText(s.choices[j],rows);
            if(j==s.selection)color(.55f,.2f,.04f,1);
            else color(.02f,.03f,.05f,.94f);
            quad(46,y-4,868,23*count+10);
            color(1,1,1,1);
            for(unsigned k=0;k<count;++k){
                label(62,y,rows[k].c_str());y+=23;
                flush();used=0;
            }
            y+=10;
        }
    }
    if(paused){
        color(.02f,.03f,.05f,.85f);quad(360,32,240,40);
        color(1,.83f,.3f,1);label(435,41,"PAUSED");
    }
    if(s.failed || s.exit){
        color(.02f,.03f,.05f,.9f);quad(280,235,400,74);
        color(1,.83f,.3f,1);
        label(323,259,s.failed?"MISSION FAILED    X Retry":catalog.next(level)<0?"END OF CAMPAIGN":"X    NEXT SCENE");
    }
    if(used)flush();
    glDisable(GL_BLEND);glColor4f(1,1,1,1);
}
}

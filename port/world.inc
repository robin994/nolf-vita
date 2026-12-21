// Fixed geometry from the GOTY VisBSP, grouped by source texture.
#include "walk.hpp"
#include "game.hpp"
#include "levels.inc"
static unsigned level;
static constexpr unsigned levelCount=sizeof(levels)/sizeof(levels[0]);
static bool tour;
static unsigned tourFrame;
static walk::Collision map;
static bool walking,hasCollision;
static float zoom=1;
static bool replay;
static unsigned tick;
struct Batch {
    GLuint buffers[2];
    SharedTexture tex;
    MRTexture* material;
    Vertex* verts;
    uint16_t* indices;
    unsigned count;
    int alpha;
    unsigned door;
};
static Batch batches[512];
static GLuint lightmap,atlases[4];
struct Material {
    unsigned archive,offset,size;
    int alpha;
    SharedTexture tex;
};
static Material materials[1024];
static unsigned materialCount;
static void release_materials(){
    for(unsigned i=0;i<materialCount;++i){
        api.UnbindTexture(&materials[i].tex);
        materials[i]={};
    }
    materialCount=0;
    glDeleteTextures(4,atlases);
    for(auto& id:atlases)id=0;
}
// M01 shares texture ranges across doors, props, retries and scene changes.
// Retain one handle per archive entry, including embedded scene-local textures.
static bool bind_material(Batch& b,FILE* file,unsigned archive,nolf::Range r,bool lit){
    SharedTexture* tex=&b.tex;
    if(lit){
        for(unsigned j=0;j<materialCount;++j){
            auto& m=materials[j];
            if(m.archive==archive && m.offset==r.pos && m.size==r.size){
                if(m.alpha>=0)b.alpha=m.alpha;
                b.material=static_cast<MRTexture*>(m.tex.m_pRenderData);
                return b.material!=nullptr;
            }
        }
        if(materialCount>=1024)return false;
        auto& m=materials[materialCount++];
        m.archive=archive;m.offset=r.pos;m.size=r.size;
        tex=&m.tex;
    }
    int ref=-1;
    if(!load(file,r,*tex,&ref))return false;
    if(lit)materials[materialCount-1].alpha=ref;
    if(ref>=0)b.alpha=ref;
    b.material=static_cast<MRTexture*>(tex->m_pRenderData);
    return true;
}
static unsigned skyCount;
// Upload the next scene's lighting separately from the material draws.
// The black loading frame samples one texel, so staging has finished
// before the first full scene binds the atlas on texture unit 1.
static void stage_atlas(unsigned first=0,unsigned count=0){
    static const Vertex quad[]={
        {{-1,-1,0},{0,0,0,255},{0,0}},
        {{ 3,-1,0},{0,0,0,255},{0,0}},
        {{-1, 3,0},{0,0,0,255},{0,0}}
    };
    glActiveTexture(GL_TEXTURE0);glClientActiveTexture(GL_TEXTURE0);
    glEnable(GL_TEXTURE_2D);glDisable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);glLoadIdentity();
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glVertexPointer(3,GL_FLOAT,sizeof(Vertex),quad->xyz);
    glColorPointer(4,GL_UNSIGNED_BYTE,sizeof(Vertex),quad->rgba);
    glTexCoordPointer(2,GL_FLOAT,sizeof(Vertex),quad->uv);
    if(!count)glDrawArrays(GL_TRIANGLES,0,3);
    for(unsigned i=first;i<first+count;i++){
        rd_BindTexture(batches[i].material->m_Id);
        glDrawArrays(GL_TRIANGLES,0,3);
    }
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    api.SwapBuffers(0);
    glFinish();
}
static bool read_atlas(FILE* f,unsigned n){
    unsigned w,h;
    if(!fread(&skyCount,4,1,f)||skyCount>=n||skyCount>32||
       !fread(&w,4,1,f)||!fread(&h,4,1,f)||(w!=1024 && w!=2048)||h!=1024)return false;
    if(atlases[level%4]){
        lightmap=atlases[level%4];
        return !fseek(f,w*h*4,SEEK_CUR);
    }
    auto pixels=static_cast<uint8_t*>(malloc(w*h*4));
    if(!pixels)return false;
    bool ok=fread(pixels,4,w*h,f)==w*h;
    if(ok){
        glGenTextures(1,&lightmap);
        glBindTexture(GL_TEXTURE_2D,lightmap);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        if(level)stage_atlas();
        ok=glGetError()==GL_NO_ERROR;
        if(ok)atlases[level%4]=lightmap;
        else glDeleteTextures(1,&lightmap);
    }
    free(pixels);
    return ok;
}
static unsigned batchCount;
static float camera[4],tilt;
static bool load_world() {
    char path[80];
    snprintf(path,sizeof(path),"ux0:data/NOLF10001/%s.lit",levels[level]);
    static unsigned previous=0;
    // M01 and T01 fit the four atlas slots independently. Reusing the
    // scene textures avoids recycling pages still sampled by the renderer.
    bool shared=(level<4 && previous<4) ||
                (!strncmp(levels[level],"T01",3) && !strncmp(levels[previous],"T01",3));
    if(materialCount && !shared && previous!=level)release_materials();
    previous=level;
    FILE* f=fopen(path,"rb");
    bool lit=f!=nullptr;
    if(!lit && materialCount)release_materials();
    if(!lit){
        snprintf(path,sizeof(path),"ux0:data/NOLF10001/%s.bin",levels[level]);
        f=fopen(path,"rb");
    }
    unsigned stride=lit?32:24;
    walking=replay=false;
    tilt=0;
    if (!f) return false;
    FILE* rez=fopen("ux0:data/NOLF10001/NOLF.REZ","rb");
    FILE* rez2=fopen("ux0:data/NOLF10001/NOLF2.REZ","rb");
    unsigned magic,n;
    bool ok=rez && fread(&magic,4,1,f)==1 && magic==(lit?0x33544144u:0x31544144u) &&
        fread(camera,4,4,f)==4 && fread(&n,4,1,f)==1 && n>0 && n<=512 && (!lit || read_atlas(f,n));
    for (unsigned i=0;ok && i<n;++i) {
        char name[32];
        nolf::Range r;
        unsigned nv,ni;
        if (fread(name,1,32,f)!=32 || (strncmp(name,"NOLF.REZ",32) && strncmp(name,"NOLF2.REZ",32) && strncmp(name,"inline",32)) ||
            fread(&r,8,1,f)!=1 || fread(&nv,4,1,f)!=1 || fread(&ni,4,1,f)!=1 ||
            !(nv&65535u) || !ni || ni>196605 || ni%3) {ok=false;break;}
        auto& b=batches[i];
        b.alpha=lit && (nv>>31)?115:-1;b.door=(nv>>16)&32767;nv&=65535;
        if(b.door>128 && !(lit && strncmp(levels[level],"M01",3) &&
                           ((b.door>=0x4000 && b.door<0x4000+32) || (b.door>=0x2000 && b.door<0x2180)))){ok=false;break;}
        b.verts=(Vertex*)malloc(nv*stride);
        b.indices=(uint16_t*)malloc(ni*2);
        b.count=ni;
        ok=b.verts && b.indices && fread(b.verts,stride,nv,f)==nv &&
            fread(b.indices,2,ni,f)==ni;
        if(ok && !strcmp(name,"inline"))ok=lit && ftell(f)==long(r.pos) && bind_material(b,f,level+2,r,lit) && !fseek(f,r.pos+r.size,SEEK_SET);
        else if(ok)ok=name[4]=='2' ? rez2 && bind_material(b,rez2,1,r,lit) : bind_material(b,rez,0,r,lit);
        for (unsigned k=0;ok && k<ni;k++) ok=b.indices[k]<nv;
        if (ok) {
            glGenBuffers(2,b.buffers);
            glBindBuffer(GL_ARRAY_BUFFER,b.buffers[0]);
            glBufferData(GL_ARRAY_BUFFER,nv*stride,b.verts,GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,b.buffers[1]);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER,ni*2,b.indices,GL_STATIC_DRAW);
            glBindBuffer(GL_ARRAY_BUFFER,0);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
            free(b.verts); b.verts=nullptr;
            free(b.indices); b.indices=nullptr;
        }
        batchCount=i+1;
    }
    // Bound the number of new texture uploads in one GXM scene. The
    // training range adds ten batches for the moving targets.
    if(ok && lit && !strncmp(levels[level],"T01S0",5)){
        for(unsigned i=0;i<batchCount;i+=24)stage_atlas(i,std::min(24u,batchCount-i));
    }
    if (rez) fclose(rez);
    if (rez2) fclose(rez2);
    fclose(f);
    if (ok) {
        snprintf(path,sizeof(path),"ux0:data/NOLF10001/%s.col",levels[level]);
        FILE* col=fopen(path,"rb");
        hasCollision=col && map.load(col);
        walking=hasCollision && map.spawn(camera);
        if (col) fclose(col);
        FILE* test=fopen("ux0:data/NOLF10001/walk.flag","rb");
        replay=test && walking && level==0;
        if (test) fclose(test);
        if (logFile) fprintf(logFile,"walk=%d test=%d groups=%u\n",walking,replay,batchCount);
    }
    if (!ok) free_world();
    FILE* event=fopen("ux0:data/NOLF10001/levels.log","a");
    if (event) {
        fprintf(event,"%s loaded=%d walk=%d groups=%u gl=%x lit=%d\n",levels[level],ok,walking,batchCount,unsigned(glGetError()),lit);
        fclose(event);
    }
    return ok;
}
static void free_world() {
    for (unsigned i=0;i<batchCount;++i) {
        auto& b=batches[i];
        if (b.tex.m_pRenderData) api.UnbindTexture(&b.tex);
        if (b.buffers[0]) glDeleteBuffers(2,b.buffers);
        free(b.verts);
        free(b.indices);
        b={};
    }

    lightmap=0;skyCount=0;
    batchCount=0;
}
static float axis(int value) {
    return value>20 ? (value-20)/107.f : value< -20 ? (value+20)/108.f : 0;
}
static void render_world();
static void draw_world(unsigned buttons,int lx,int ly,int rx,int ry,float dt) {
    if (replay && tick<180) {
        dt=1.f/60;
        rx=ry=0;
        lx=tick>=40 && tick<58 ? 107 : 0;
        ly=tick<40 || (tick>=58 && tick<133) ? -128 : 0;
        if (tick==0 || tick==40 || tick==58 || tick==133) {
            FILE* log=fopen("ux0:data/NOLF10001/walk.log",tick ? "a" : "w");
            if (log) {
                fprintf(log,"%u %.1f %.1f %.1f gl=%x\n",tick,camera[0],camera[1],camera[2],unsigned(glGetError()));
                fclose(log);
            }
        }
        ++tick;
    }
    float& yaw=camera[3];
    yaw+=axis(rx)*dt*2.5f/zoom;
    tilt=fmaxf(-1.5f,fminf(1.5f,tilt-axis(ry)*dt*2/zoom));
    float speed=dt*240;
    float dx=speed*(axis(lx)*cosf(yaw)-axis(ly)*sinf(yaw));
    float dz=-speed*(axis(lx)*sinf(yaw)+axis(ly)*cosf(yaw));
    if (walking) {
        if(!replay)map.advance(camera,dx,dz,dt,buttons&SCE_CTRL_CIRCLE,buttons&SCE_CTRL_LEFT);
        else if (dx || dz)map.move(camera,dx,dz);
    } else {
        camera[0]+=dx;
        camera[2]+=dz;
        if (buttons&SCE_CTRL_RTRIGGER) camera[1]+=speed;
        if (buttons&SCE_CTRL_LTRIGGER) camera[1]-=speed;
    }
    render_world();
}
static void render_world(){
    float yaw=camera[3];
    rd_Enable(RD_DEPTH_TEST);
    rd_ClearColor(.25f,.42f,.66f,1);
    rd_Clear(RD_CLEAR_COLOR|RD_CLEAR_DEPTH);
    rd_MatrixMode(RD_PROJECTION);
    rd_LoadIdentity();
    glFrustumf(-2.64706f/zoom,2.64706f/zoom,-1.61957f/zoom,1.61957f/zoom,2,12000);
    rd_MatrixMode(RD_MODELVIEW);
    rd_LoadIdentity();
    glRotatef(-tilt*57.29578f,1,0,0);
    glScalef(1,1,-1);
    glRotatef(-yaw*57.29578f,0,1,0);
    unsigned stride=lightmap?32:24;

    if(skyCount)glDisable(GL_DEPTH_TEST);
    rd_Enable(RD_TEXTURE_2D);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    for (unsigned i=0;i<batchCount;++i) {
        if(i==skyCount){
            glEnable(GL_DEPTH_TEST);
            glTranslatef(-camera[0],-camera[1]-25,-camera[2]);
            if(lightmap){
                glActiveTexture(GL_TEXTURE1);glEnable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D,lightmap);
                glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
                glActiveTexture(GL_TEXTURE0);
                glClientActiveTexture(GL_TEXTURE1);
                glEnableClientState(GL_TEXTURE_COORD_ARRAY);
                glClientActiveTexture(GL_TEXTURE0);
            }
        }
        const auto& b=batches[i];
        // DAT3 group bit 14 selects a removable training item.
        bool item=b.door&0x4000;
        if(item){
            unsigned slot=b.door&0x3fff;
            if(slot>=32 || ((mission::s.collected|mission::s.hiddenProps)&(1u<<slot)))continue;
        }else if(b.door&0x2000){
            unsigned index=(b.door-0x2000)/3,part=(b.door-0x2000)%3;
            if(index<mission::s.cameras.size()){
                const auto& c=mission::s.cameras[index];
                if(part==2 ? !c.disabled : (part==1)!=c.broken())continue;
            }else if(part)continue;
            glPushMatrix();
            if(index<mission::s.cameras.size()){
                const auto& c=mission::s.cameras[index];
                glTranslatef(c.pos.x,c.pos.y,c.pos.z);
                glRotatef((c.m_fYaw-c.baseYaw)*57.29578f,0,1,0);
                glTranslatef(-c.pos.x,-c.pos.y,-c.pos.z);
            }
        }else if(b.door){
            if(b.door>map.doors.size())continue;
            auto& d=map.doors[b.door-1];
            auto p=d.data.pivot;
            glPushMatrix();
            glTranslatef(p.x+d.offset.x,p.y+d.offset.y,p.z+d.offset.z);
            glRotatef(d.yaw*57.29578f,0,1,0);
            if(d.pitch)glRotatef(d.pitch*57.29578f,1,0,0);
            if(d.roll)glRotatef(d.roll*57.29578f,0,0,1);
            glTranslatef(-p.x,-p.y,-p.z);
        }
        if(b.alpha>=0){glAlphaFunc(GL_GREATER,b.alpha/255.f);glEnable(GL_ALPHA_TEST);}
        rd_BindTexture(b.material->m_Id);
        glBindBuffer(GL_ARRAY_BUFFER,b.buffers[0]);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,b.buffers[1]);
        glVertexPointer(3,GL_FLOAT,stride,nullptr);
        glColorPointer(4,GL_UNSIGNED_BYTE,stride,(void*)12);
        glTexCoordPointer(2,GL_FLOAT,stride,(void*)16);
        if(lightmap && i>=skyCount){
            glClientActiveTexture(GL_TEXTURE1);
            glTexCoordPointer(2,GL_FLOAT,stride,(void*)24);
            glClientActiveTexture(GL_TEXTURE0);
        }
        glDrawElements(GL_TRIANGLES,b.count,GL_UNSIGNED_SHORT,nullptr);
        if(b.door && !item)glPopMatrix();
        if(b.alpha>=0)glDisable(GL_ALPHA_TEST);
    }
    glBindBuffer(GL_ARRAY_BUFFER,0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
    if(lightmap){
        glDisable(GL_ALPHA_TEST);
        glClientActiveTexture(GL_TEXTURE1);glDisableClientState(GL_TEXTURE_COORD_ARRAY);glClientActiveTexture(GL_TEXTURE0);
        glActiveTexture(GL_TEXTURE1);glDisable(GL_TEXTURE_2D);glActiveTexture(GL_TEXTURE0);
    }
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

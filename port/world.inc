// Fixed geometry from the GOTY VisBSP, grouped by source texture.
#include "walk.hpp"
#include "levels.inc"
static unsigned level;
static constexpr unsigned levelCount=sizeof(levels)/sizeof(levels[0]);
static bool tour;
static unsigned tourFrame;
static walk::Collision map;
static bool walking;
static bool replay;
static unsigned tick;
struct Batch {
    GLuint buffers[2];
    SharedTexture tex;
    Vertex* verts;
    uint16_t* indices;
    unsigned count;
};
static Batch batches[256];
static unsigned batchCount;
static float camera[4],tilt;
static bool load_world() {
    char path[80];
    snprintf(path,sizeof(path),"ux0:data/NOLF10001/%s.bin",levels[level]);
    FILE* f=fopen(path,"rb");
    walking=replay=false;
    tilt=0;
    if (!f) return false;
    FILE* rez=fopen("ux0:data/NOLF10001/NOLF.REZ","rb");
    FILE* rez2=fopen("ux0:data/NOLF10001/NOLF2.REZ","rb");
    unsigned magic,n;
    bool ok=rez && fread(&magic,4,1,f)==1 && magic==0x31544144 &&
        fread(camera,4,4,f)==4 && fread(&n,4,1,f)==1 && n>0 && n<=256;
    for (unsigned i=0;ok && i<n;++i) {
        char name[32];
        nolf::Range r;
        unsigned nv,ni;
        if (fread(name,1,32,f)!=32 || (strncmp(name,"NOLF.REZ",32) && strncmp(name,"NOLF2.REZ",32)) ||
            fread(&r,8,1,f)!=1 || fread(&nv,4,1,f)!=1 || fread(&ni,4,1,f)!=1 ||
            !nv || nv>65535 || !ni || ni>196605 || ni%3) {ok=false;break;}
        auto& b=batches[i];
        b.verts=(Vertex*)malloc(nv*sizeof(Vertex));
        b.indices=(uint16_t*)malloc(ni*2);
        b.count=ni;
        ok=b.verts && b.indices && fread(b.verts,sizeof(Vertex),nv,f)==nv &&
            fread(b.indices,2,ni,f)==ni && (name[4]=='2' ? rez2 && load(rez2,r,b.tex) : load(rez,r,b.tex));
        for (unsigned k=0;ok && k<ni;k++) ok=b.indices[k]<nv;
        if (ok) {
            glGenBuffers(2,b.buffers);
            glBindBuffer(GL_ARRAY_BUFFER,b.buffers[0]);
            glBufferData(GL_ARRAY_BUFFER,nv*sizeof(Vertex),b.verts,GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,b.buffers[1]);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER,ni*2,b.indices,GL_STATIC_DRAW);
            glBindBuffer(GL_ARRAY_BUFFER,0);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
            free(b.verts); b.verts=nullptr;
            free(b.indices); b.indices=nullptr;
        }
        batchCount=i+1;
    }
    if (rez) fclose(rez);
    if (rez2) fclose(rez2);
    fclose(f);
    if (ok) {
        snprintf(path,sizeof(path),"ux0:data/NOLF10001/%s.col",levels[level]);
        FILE* col=fopen(path,"rb");
        walking=col && map.load(col) && map.spawn(camera);
        if (col) fclose(col);
        FILE* test=fopen("ux0:data/NOLF10001/walk.flag","rb");
        replay=test && walking && level==0;
        if (test) fclose(test);
        if (logFile) fprintf(logFile,"walk=%d test=%d groups=%u\n",walking,replay,batchCount);
    }
    if (!ok) free_world();
    FILE* event=fopen("ux0:data/NOLF10001/levels.log","a");
    if (event) {
        fprintf(event,"%s loaded=%d walk=%d groups=%u gl=%x\n",levels[level],ok,walking,batchCount,unsigned(glGetError()));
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
    batchCount=0;
}
static float axis(int value) {
    return value>20 ? (value-20)/107.f : value< -20 ? (value+20)/108.f : 0;
}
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
    yaw+=axis(rx)*dt*2.5f;
    tilt=fmaxf(-1.5f,fminf(1.5f,tilt-axis(ry)*dt*2));
    float speed=dt*240;
    float dx=speed*(axis(lx)*cosf(yaw)-axis(ly)*sinf(yaw));
    float dz=-speed*(axis(lx)*sinf(yaw)+axis(ly)*cosf(yaw));
    if (walking) {
        if (dx || dz) map.move(camera,dx,dz);
    } else {
        camera[0]+=dx;
        camera[2]+=dz;
        if (buttons&SCE_CTRL_RTRIGGER) camera[1]+=speed;
        if (buttons&SCE_CTRL_LTRIGGER) camera[1]-=speed;
    }
    rd_Enable(RD_DEPTH_TEST);
    rd_ClearColor(.25f,.42f,.66f,1);
    rd_Clear(RD_CLEAR_COLOR|RD_CLEAR_DEPTH);
    rd_MatrixMode(RD_PROJECTION);
    rd_LoadIdentity();
    glFrustumf(-2,2,-1.133333f,1.133333f,2,12000);
    rd_MatrixMode(RD_MODELVIEW);
    rd_LoadIdentity();
    glRotatef(-tilt*57.29578f,1,0,0);
    glScalef(1,1,-1);
    glRotatef(-yaw*57.29578f,0,1,0);
    glTranslatef(-camera[0],-camera[1]-25,-camera[2]);
    rd_Enable(RD_TEXTURE_2D);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    for (unsigned i=0;i<batchCount;++i) {
        const auto& b=batches[i];
        rd_BindTexture(static_cast<MRTexture*>(b.tex.m_pRenderData)->m_Id);
        glBindBuffer(GL_ARRAY_BUFFER,b.buffers[0]);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,b.buffers[1]);
        glVertexPointer(3,GL_FLOAT,sizeof(Vertex),nullptr);
        glColorPointer(4,GL_UNSIGNED_BYTE,sizeof(Vertex),(void*)12);
        glTexCoordPointer(2,GL_FLOAT,sizeof(Vertex),(void*)16);
        glDrawElements(GL_TRIANGLES,b.count,GL_UNSIGNED_SHORT,nullptr);
    }
    glBindBuffer(GL_ARRAY_BUFFER,0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

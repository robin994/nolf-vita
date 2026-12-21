#pragma once
#include "doors.hpp"
#include <cmath>
#include <cstdio>
#include <vector>
#include <algorithm>

namespace walk {

float verticalMove(float& vy,float dt,bool swimming);
struct Triangle {Point a,b,c;};
static_assert(sizeof(Triangle)==36);
class Collision {
    static constexpr int side=192;
    static constexpr float cell=192;
    std::vector<Triangle> triangles;
    struct Mesh {
        unsigned slot;
        std::vector<Triangle> local,world;
        Leaf last;
        bool ready=false;
    };
    std::vector<Mesh> meshes;
    template<class Test> bool checkColumn(float x,float y,float z,Test test)const{
        for(auto id:grid[bin(x)*side+bin(z)])if(!test(triangles[id]))return false;
        for(auto& m:meshes){
            auto& d=doors[m.slot];
            if(!d.data.solid || d.range({x,y,z})>110)continue;
            for(auto& tri:m.world)if(!test(tri))return false;
        }
        return true;
    }
    std::vector<unsigned> grid[side*side];
    static int bin(float x) {return std::clamp(int(floorf(x/cell))+side/2,0,side-1);}
    static float segment(float x,float z,const Point& a,const Point& b) {
        float dx=b.x-a.x,dz=b.z-a.z;
        float len=dx*dx+dz*dz;
        float t=len>0 ? std::clamp(((x-a.x)*dx+(z-a.z)*dz)/len,0.f,1.f) : 0;
        float u=x-a.x-t*dx,v=z-a.z-t*dz;
        return u*u+v*v;
    }
    // A vertical BSP triangle projects to a line in XZ. Only the part
    // inside the body's height interval can obstruct its footprint.
    static bool wall(float x,float z,float bottom,float top,const Triangle& tri){
        auto& [a,b,c]=tri;
        if(std::min({a.y,b.y,c.y})>=top || std::max({a.y,b.y,c.y})<=bottom)return false;
        if(x+12<=std::min({a.x,b.x,c.x}) || x-12>=std::max({a.x,b.x,c.x}) ||
           z+12<=std::min({a.z,b.z,c.z}) || z-12>=std::max({a.z,b.z,c.z}))return false;
        bool alongX=std::max(fabsf(b.x-a.x),fabsf(c.x-a.x))>
                    std::max(fabsf(b.z-a.z),fabsf(c.z-a.z));
        auto axis=[&](Point p){return alongX?p.x:p.z;};
        Point lo{},hi{};
        bool found=false;
        auto add=[&](Point p){
            if(!found || axis(p)<axis(lo))lo=p;
            if(!found || axis(p)>axis(hi))hi=p;
            found=true;
        };
        auto edge=[&](Point p,Point q){
            if(p.y>=bottom && p.y<=top)add(p);
            for(float h:{bottom,top})if((p.y<h && q.y>h) || (p.y>h && q.y<h)){
                float t=(h-p.y)/(q.y-p.y);
                add({p.x+t*(q.x-p.x),h,p.z+t*(q.z-p.z)});
            }
        };
        edge(a,b);edge(b,c);edge(c,a);
        return found && segment(x,z,lo,hi)<12*12;
    }
public:
    std::vector<Leaf> doors;
    std::vector<Box> liquids;
    bool hasAIFlags=false;
    struct Body {float vy=0;bool airborne=false,swimming=false;} body;
    // Vertical segment used by CAIHuman::UpdateMovement for cheap movement.
    // Query solid geometry only, without shifting the actor laterally.
    void placeHuman(Point& p,float halfHeight)const{
        float bottom=p.y-3*halfHeight,top=p.y+halfHeight;
        float hit=bottom-1;
        checkColumn(p.x,p.y,p.z,[&](const Triangle& tri){
            const auto& [a,b,c]=tri;
            float dx=b.x-a.x,dz=b.z-a.z,ex=c.x-a.x,ez=c.z-a.z;
            float det=dx*ez-ex*dz;
            if(fabsf(det)<.01f)return true;
            float u=((p.x-a.x)*ez-(p.z-a.z)*ex)/det;
            float v=((p.z-a.z)*dx-(p.x-a.x)*dz)/det;
            if(u<-.00001f || v<-.00001f || u+v>1.00001f)return true;
            float h=a.y+u*(b.y-a.y)+v*(c.y-a.y);
            if(h>=bottom && h<=top)hit=std::max(hit,h);
            return true;
        });
        if(hit>=bottom)p.y=hit+halfHeight;
    }
    bool supportedBy(const Leaf& d,Point p)const{
        if(!d.data.solid || d.range(p)>90)return false;
        for(auto& m:meshes)if(&doors[m.slot]==&d){
            for(auto& t:m.world){
                auto& [a,b,c]=t;
                float dx=b.x-a.x,dz=b.z-a.z,ex=c.x-a.x,ez=c.z-a.z;
                float det=dx*ez-ex*dz;
                if(fabsf(det)<.01f)continue;
                float u=((p.x-a.x)*ez-(p.z-a.z)*ex)/det;
                float v=((p.z-a.z)*dx-(p.x-a.x)*dz)/det;
                if(u<-.00001f || v<-.00001f || u+v>1.00001f)continue;
                float y=a.y+u*(b.y-a.y)+v*(c.y-a.y);
                if(fabsf(y+45-p.y)<.2f)return true;
            }
        }
        return false;
    }
    void syncModels(){
        for(auto& m:meshes){
            auto& d=doors[m.slot];
            auto& last=m.last;
            if(m.ready && d.yaw==last.yaw && d.pitch==last.pitch && d.roll==last.roll &&
                d.offset.x==last.offset.x && d.offset.y==last.offset.y && d.offset.z==last.offset.z)continue;
            m.world.resize(m.local.size());
            for(size_t j=0;j<m.local.size();++j){
                auto& t=m.local[j];
                m.world[j]={d.toWorld(t.a),d.toWorld(t.b),d.toWorld(t.c)};
            }
            last=d;m.ready=true;
        }
    }
    bool blocked(Point p)const{
        for(auto& d:doors)if(!d.mesh && d.blocks(p))return true;
        return false;
    }
    Leaf* nearDoor(Point p){
        Leaf* found=nullptr;
        float range=100;
        for(auto& door:doors){
            if(!door.data.interactive)continue;
            auto& box=door.data.box;
            if(p.y<box.lo.y-10 || p.y>box.hi.y+10)continue;
            float d=door.range(p);
            if(d<range){found=&door;range=d;}
        }
        return found;
    }
    void request(Leaf& door,bool opening,Point player){
        door.request(opening,player);
        if(door.data.link[0] && !door.data.locked)
            for(auto& d:doors)if(!strcmp(d.data.name,door.data.link))d.request(opening,player);
    }
    void message(const char* name,const char* msg,Point player){
        for(auto& door:doors)if(!strcmp(door.data.name,name)){
            if(!strcmp(msg,"solid 0") || !strcmp(msg,"solid false"))door.data.solid=0;
            if(!strcmp(msg,"solid 1") || !strcmp(msg,"solid true"))door.data.solid=1;
            if(!strcmp(msg,"unlock"))door.data.locked=0;
            if(!strcmp(msg,"lock"))door.data.locked=1;
            if(!strcmp(msg,"trigger") || !strcmp(msg,"triggeropen"))request(door,true,player);
            if(!strcmp(msg,"triggerclose"))request(door,false,player);
        }
    }
    unsigned rayCount=0;
    bool visible(Point from,Point to) const {
        for(auto& d:doors)if(!d.mesh && d.intersects(from,to))return false;
        auto sub=[](Point a,Point b){return Point{a.x-b.x,a.y-b.y,a.z-b.z};};
        auto cross=[](Point a,Point b){return Point{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
        auto dot=[](Point a,Point b){return a.x*b.x+a.y*b.y+a.z*b.z;};
        Point d=sub(to,from);
        auto clear=[&](const Triangle& triangle){
            const auto& [a,b,c]=triangle;
            Point e=sub(b,a),f=sub(c,a),h=cross(d,f);
            float det=dot(e,h);
            if (fabsf(det)<.00001f) return true;
            Point s=sub(from,a);
            float u=dot(s,h)/det;
            if (u<0 || u>1) return true;
            Point q=cross(s,e);
            float v=dot(d,q)/det;
            if (v<0 || u+v>1) return true;
            float t=dot(f,q)/det;
            if (t>.0001f && t<.9999f) return false;
            return true;
        };
        for(unsigned i=0;i<rayCount;i++)if(!clear(triangles[i]))return false;
        for(auto& m:meshes)if(doors[m.slot].intersects(from,to)){
            for(auto& t:m.world)if(!clear(t))return false;
        }
        return true;
    }
    bool load(FILE* f) {
        hasAIFlags=false;
        unsigned n;
        if (fread(&n,4,1,f)!=1 || n>65535 || n==0) return false;
        triangles.resize(n);
        if (fread(triangles.data(),sizeof(Triangle),n,f)!=n) return false;
        body={};doors.clear();liquids.clear();meshes.clear();
        rayCount=n;
        unsigned header[4];
        size_t bytes=fread(header,1,16,f);
        if(bytes){
            if(bytes!=16 || header[3]>n || header[0]!=0x324e5944 || header[1]>128 || header[2]>64)return false;
            rayCount-=header[3];
            doors.resize(header[1]);liquids.resize(header[2]);
            for(auto& d:doors){
                if(!fread(&d.data,sizeof(DoorData),1,f) || d.data.name[47] || d.data.link[47] || d.data.wave>3)return false;
            }
            for(auto& b:liquids)if(!fread(&b,sizeof(Box),1,f))return false;
        }
        unsigned meshHeader[2];
        if(size_t nread=fread(meshHeader,1,8,f)){
            if(nread!=8 || meshHeader[0]!=0x31505342 || meshHeader[1]>doors.size())return false;
            meshes.resize(meshHeader[1]);
            unsigned total=0;
            for(auto& m:meshes){
                unsigned size;
                if(!fread(&m.slot,4,1,f) || m.slot>=doors.size() || doors[m.slot].mesh ||
                   !fread(&size,4,1,f) || !size || size>65535 || (total+=size)>65535)return false;
                m.local.resize(size);
                if(fread(m.local.data(),sizeof(Triangle),size,f)!=size)return false;
                for(auto& t:m.local)for(auto p:{t.a,t.b,t.c})
                    if(!(fabsf(p.x)<131072 && fabsf(p.y)<131072 && fabsf(p.z)<131072))return false;
                doors[m.slot].mesh=true;
            }
            syncModels();
        }
        if(ferror(f) || fgetc(f)!=EOF)return false;
        for (auto& cells:grid) cells.clear();
        unsigned entries=0;
        for (unsigned i=0;i<n;++i) {
            const auto& [a,b,c]=triangles[i];
            for (auto p:{a,b,c})
                if (!(fabsf(p.x)<131072 && fabsf(p.z)<131072 && fabsf(p.y)<131072)) return false;
            for (int j=bin(std::min({a.x,b.x,c.x})-17);j<=bin(std::max({a.x,b.x,c.x})+17);j++)
                for (int k=bin(std::min({a.z,b.z,c.z})-17);k<=bin(std::max({a.z,b.z,c.z})+17);k++) {
                    if (++entries>400000) return false;
                    grid[j*side+k].push_back(i);
                }
        }
        return true;
    }
    bool stand(float x,float z,float& y) const {
        const float feet=y-45;
        float ground=-100000;
        if(!checkColumn(x,y,z,[&](const Triangle& tri){
            const auto& [a,b,c]=tri;
            if (std::max({a.y,b.y,c.y})<feet-35 || std::min({a.y,b.y,c.y})>feet+88) return true;
            float dx=b.x-a.x,dz=b.z-a.z,ex=c.x-a.x,ez=c.z-a.z;
            float det=dx*ez-ex*dz;
            if(fabsf(det)<.01f)return !wall(x,z,feet+19,feet+86,tri);
            float u=((x-a.x)*ez-(z-a.z)*ex)/det;
            float v=((z-a.z)*dx-(x-a.x)*dz)/det;
            if (u<-.00001f || v<-.00001f || u+v>1.00001f) return true;
            float h=a.y+u*(b.y-a.y)+v*(c.y-a.y);
            if (h>feet+19 && h<feet+88) return false;
            if (h<=feet+19) ground=std::max(ground,h);
            return true;
        }))return false;
        for(auto& d:doors)if(d.data.solid && d.data.slide.y && d.range({x,y,z})<12){
            float top=d.data.box.hi.y+d.offset.y;
            if(top<=feet+19)ground=std::max(ground,top);
        }
        if (ground<feet-35) return false;
        if(blocked({x,ground+45,z}))return false;
        y=ground+45;
        return true;
    }
    // GameStartPoint may be suspended above the floor or close to a wall.
    // Prefer a nearby surface to placing the player on another storey.
    bool spawn(float* pos) const {
        for (int drop=0; drop<=350; drop+=10) {
            for (int radius=0;radius<=32;radius+=8) {
                for (int dx=-radius;dx<=radius;dx+=8) {
                    for (int dz=-radius;dz<=radius;dz+=8) {
                        if (std::max(abs(dx),abs(dz))!=radius) continue;
                        float y=pos[1]-drop;
                        if (!stand(pos[0]+dx,pos[2]+dz,y)) continue;
                        float check=y;
                        if (!stand(pos[0]+dx,pos[2]+dz,check) || fabsf(check-y)>1) continue;
                        pos[0]+=dx; pos[1]=y; pos[2]+=dz;
                        return true;
                    }
                }
            }
        }
        return false;
    }
    // Follow the ground on stairs, integrate vertical motion over gaps.
    // Test each axis in short substeps, including the head and feet.
    void advance(float* p,float dx,float dz,float dt,bool jump,bool dive=false){
        if(dt<=0)return;
        int n=std::max(1,int(ceilf(dt*120)));
        float step=dt/n;
        for(int i=0;i<n;++i){
            body.swimming=false;
            for(auto& b:liquids)if(p[0]>=b.lo.x && p[0]<=b.hi.x && p[2]>=b.lo.z && p[2]<=b.hi.z &&
                    p[1]>=b.lo.y && p[1]<b.hi.y+25){body.swimming=true;break;}
            if(body.swimming){
                body.vy=jump?410:dive?-175:0;
                body.airborne=true;
            }else if(jump && !body.airborne && !i){
                body.vy=630;body.airborne=true;
            }
            auto tryAxis=[&](float x,float z){
                float y=p[1];
                if(!body.airborne && stand(x,z,y)){p[0]=x;p[1]=y;p[2]=z;return;}
                if(!clearColumn(x,z,p[1]))return;
                p[0]=x;p[2]=z;body.airborne=true;
            };
            if(dx)tryAxis(p[0]+dx/n,p[2]);
            if(dz)tryAxis(p[0],p[2]+dz/n);
            if(!body.airborne)continue;
            float next=p[1]+verticalMove(body.vy,step,body.swimming);
            if(clearColumn(p[0],p[2],next)){p[1]=next;continue;}
            if(body.vy<=0){
                float y=p[1];
                if(stand(p[0],p[2],y))p[1]=y;
                body.airborne=false;
            }
            body.vy=0;
        }
    }
    bool clearColumn(float x,float z,float y) const{
        if(blocked({x,y,z}))return false;
        if(!checkColumn(x,y,z,[&](const Triangle& tri){
            const auto& [a,b,c]=tri;
            if(std::max({a.y,b.y,c.y})<=y-44.9f || std::min({a.y,b.y,c.y})>=y+41)return true;
            float dx=b.x-a.x,dz=b.z-a.z,ex=c.x-a.x,ez=c.z-a.z;
            float det=dx*ez-ex*dz;
            if(fabsf(det)<.01f)return !wall(x,z,y-44.9f,y+41,tri);
            float u=((x-a.x)*ez-(z-a.z)*ex)/det;
            float v=((z-a.z)*dx-(x-a.x)*dz)/det;
            if(u<-.00001f || v<-.00001f || u+v>1.00001f)return true;
            float h=a.y+u*(b.y-a.y)+v*(c.y-a.y);
            if(h>y-44.9f && h<y+41)return false;
            return true;
        }))return false;
        return true;
    }
    void move(float* camera,float dx,float dz) const {
        int steps=1+int(std::max(fabsf(dx),fabsf(dz))/6);
        for (int s=0;s<steps;s++) {
            float x=camera[0]+dx/steps,z=camera[2]+dz/steps;
            if (stand(x,camera[2],camera[1])) camera[0]=x;
            if (stand(camera[0],z,camera[1])) camera[2]=z;
        }
    }
};
}

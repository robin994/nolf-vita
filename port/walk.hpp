#pragma once
#include <cmath>
#include <cstdio>
#include <vector>
#include <algorithm>

namespace walk {
struct Point {float x,y,z;};
struct Triangle {Point a,b,c;};
static_assert(sizeof(Triangle)==36);
class Collision {
    static constexpr int side=64;
    static constexpr float cell=192;
    std::vector<Triangle> triangles;
    std::vector<unsigned> grid[side*side];
    static int bin(float x) {return std::clamp(int(floorf(x/cell))+side/2,0,side-1);}
    static float segment(float x,float z,const Point& a,const Point& b) {
        float dx=b.x-a.x,dz=b.z-a.z;
        float len=dx*dx+dz*dz;
        float t=len>0 ? std::clamp(((x-a.x)*dx+(z-a.z)*dz)/len,0.f,1.f) : 0;
        float u=x-a.x-t*dx,v=z-a.z-t*dz;
        return u*u+v*v;
    }
public:
    bool visible(Point from,Point to) const {
        auto sub=[](Point a,Point b){return Point{a.x-b.x,a.y-b.y,a.z-b.z};};
        auto cross=[](Point a,Point b){return Point{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
        auto dot=[](Point a,Point b){return a.x*b.x+a.y*b.y+a.z*b.z;};
        Point d=sub(to,from);
        for (const auto& [a,b,c]:triangles) {
            Point e=sub(b,a),f=sub(c,a),h=cross(d,f);
            float det=dot(e,h);
            if (fabsf(det)<.00001f) continue;
            Point s=sub(from,a);
            float u=dot(s,h)/det;
            if (u<0 || u>1) continue;
            Point q=cross(s,e);
            float v=dot(d,q)/det;
            if (v<0 || u+v>1) continue;
            float t=dot(f,q)/det;
            if (t>.0001f && t<.9999f) return false;
        }
        return true;
    }
    bool load(FILE* f) {
        unsigned n;
        if (fread(&n,4,1,f)!=1 || n>50000 || n==0) return false;
        triangles.resize(n);
        if (fread(triangles.data(),sizeof(Triangle),n,f)!=n) return false;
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
        for (unsigned index:grid[bin(x)*side+bin(z)]) {
            const auto& [a,b,c]=triangles[index];
            if (std::max({a.y,b.y,c.y})<feet-35 || std::min({a.y,b.y,c.y})>feet+88) continue;
            float dx=b.x-a.x,dz=b.z-a.z,ex=c.x-a.x,ez=c.z-a.z;
            float det=dx*ez-ex*dz;
            if (fabsf(det)<.01f) {
                if (std::max({a.y,b.y,c.y})>feet+15 &&
                    std::min({segment(x,z,a,b),segment(x,z,b,c),segment(x,z,c,a)})<16*16)
                    return false;
                continue;
            }
            float u=((x-a.x)*ez-(z-a.z)*ex)/det;
            float v=((z-a.z)*dx-(x-a.x)*dz)/det;
            if (u<-.00001f || v<-.00001f || u+v>1.00001f) continue;
            float h=a.y+u*(b.y-a.y)+v*(c.y-a.y);
            if (h>feet+15 && h<feet+88) return false;
            if (h<=feet+15) ground=std::max(ground,h);
        }
        if (ground<feet-35) return false;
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

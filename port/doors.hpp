#pragma once
#include <cmath>
#include <algorithm>
#include <cstring>
#include <vector>
namespace walk {
struct Point {float x,y,z;};
struct Box {Point lo,hi;};
struct DoorData {
    char name[48],link[48];
    Box box;
    Point pivot,slide;
    float angle,speed;
    unsigned wave,locked,solid,away,interactive;
};
static_assert(sizeof(DoorData)==172);
struct Leaf {
    DoorData data{};
    Point offset{};
    float yaw=0,sign=1,pitch=0,roll=0;
    bool open=false,notified=false;
    bool closing=false,aiTriggerable=false,mesh=false;
    bool closedEvent(){
        if(open){closing=true;return false;}
        if(!closing || yaw!=0 || fabsf(offset.x)+fabsf(offset.y)+fabsf(offset.z)>.01f)return false;
        closing=false;
        return true;
    }
    bool openedEvent(){
        if(!open){notified=false;return false;}
        if(notified)return false;
        if(data.angle){
            if(fabsf(yaw-data.angle*sign*.0174532925f)>.0001f)return false;
        }else if(fabsf(offset.x-data.slide.x)+fabsf(offset.y-data.slide.y)+fabsf(offset.z-data.slide.z)>.01f)return false;
        notified=true;
        return true;
    }
    Point toWorld(Point p)const{
        auto q=data.pivot;
        float x=p.x-q.x,y=p.y-q.y,z=p.z-q.z;
        float xx=cosf(roll)*x-sinf(roll)*y,yy=sinf(roll)*x+cosf(roll)*y;
        float zz=sinf(pitch)*yy+cosf(pitch)*z;
        return {q.x+offset.x+cosf(yaw)*xx+sinf(yaw)*zz,
                q.y+offset.y+cosf(pitch)*yy-sinf(pitch)*z,
                q.z+offset.z-sinf(yaw)*xx+cosf(yaw)*zz};
    }
    Point local(Point p)const{
        auto q=data.pivot;
        float x=p.x-q.x-offset.x,z=p.z-q.z-offset.z;
        float y=p.y-q.y-offset.y;
        float xx=cosf(yaw)*x-sinf(yaw)*z,zz=sinf(yaw)*x+cosf(yaw)*z;
        if(!pitch && !roll)return {q.x+xx,p.y-offset.y,q.z+zz};
        float yy=cosf(pitch)*y+sinf(pitch)*zz;
        return {q.x+cosf(roll)*xx+sinf(roll)*yy,q.y-sinf(roll)*xx+cosf(roll)*yy,
                q.z-sinf(pitch)*y+cosf(pitch)*zz};
    }
    float range(Point p)const{
        auto b=data.box;
        auto v=local(p);
        return hypotf(v.x-std::clamp(v.x,b.lo.x,b.hi.x),v.z-std::clamp(v.z,b.lo.z,b.hi.z));
    }
    bool blocks(Point p,float radius=12)const{
        if(!data.solid)return false;
        if(pitch || roll){
            // Transform the character column into model coordinates.
            Point feet=p,head=p;feet.y-=43;head.y+=40;
            return intersects(feet,head,nullptr,radius);
        }
        return p.y+40>data.box.lo.y+offset.y && p.y-43<data.box.hi.y+offset.y && range(p)<radius;
    }
    bool intersects(Point a,Point b,float* hit=nullptr,float expand=0)const{
        if(!data.solid)return false;
        a=local(a);b=local(b);
        float enter=0,leave=1;
        auto slab=[&](float x,float y,float lo,float hi){
            if(fabsf(y-x)<.00001f)return x>=lo && x<=hi;
            float u=(lo-x)/(y-x),v=(hi-x)/(y-x);
            enter=std::max(enter,std::min(u,v));leave=std::min(leave,std::max(u,v));
            return enter<=leave;
        };
        auto box=data.box;
        if(expand){
            box.lo.x-=expand;box.hi.x+=expand;
            box.lo.z-=expand;box.hi.z+=expand;
        }
        bool inside=slab(a.x,b.x,box.lo.x,box.hi.x) && slab(a.y,b.y,box.lo.y,box.hi.y) && slab(a.z,b.z,box.lo.z,box.hi.z);
        if(inside && hit)*hit=enter;
        return inside;
    }
    void request(bool opening,Point player){
        if(opening && data.locked)return;
        if(opening && !open && yaw==0 && data.away){
            Point q=data.pivot;
            float x=(data.box.hi.x+data.box.lo.x)*.5f-q.x;
            float z=(data.box.hi.z+data.box.lo.z)*.5f-q.z;
            sign=((player.x-q.x)*z-(player.z-q.z)*x)*data.angle>0?-1:1;
        }
        open=opening;
    }
    void update(float,Point);
};
}

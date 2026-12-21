#include "navigation.hpp"
#include <cassert>
#include <string>
using namespace navigation;
using walk::Point;
using walk::Box;

static walk::Collision map;
static void check(const std::vector<Step>& steps,Point goal){
    assert(!steps.empty());
    for(const auto& step:steps){
        auto p=step.point;
        assert(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
        if(step.type==Step::Open || step.type==Step::Wait){
            assert(step.doors[0]>=0 && unsigned(step.doors[0])<map.doors.size());
        }
    }
    const auto& end=steps.back();
    assert(end.type==Step::Move && end.point.x==goal.x && end.point.y==goal.y && end.point.z==goal.z);
}
int main(){
    std::vector<Step> path;
    FILE* f=tmpfile();
    assert(f);
    unsigned header[]={0x3156414e,3};
    assert(fwrite(header,sizeof(header),1,f)==1);
    for(int i=0;i<3;i++){
        Box b={{i*100.f,0,0},{i*100.f+100,8,100}};
        assert(fwrite(&b,sizeof(b),1,f)==1);
    }
    rewind(f);
    auto& door=map.doors.emplace_back().data;
    door.box={{144,0,0},{156,100,100}};
    door.locked=door.solid=1;door.angle=90;
    assert(load(f,map));fclose(f);
    Point a{50,45,50},b{250,45,50};
    assert(!route(a,b,path));
    door.locked=0;
    assert(route(a,b,path));check(path,b);
    bool opened=false;
    for(auto& step:path)opened|=step.type==Step::Open;
    assert(opened);
    // Door::Activate uses AITriggerable independently of ActivateTrigger.
    map.hasAIFlags=true;
    door.locked=1;
    door.interactive=1;
    navigation::bindDoors(map);
    assert(route(a,b,path));
    for(auto& step:path)assert(step.type!=Step::Open);
    door.interactive=0;
    map.doors.front().aiTriggerable=true;
    navigation::bindDoors(map);
    assert(!route(a,b,path));
    door.locked=0;
    assert(route(a,b,path));
    opened=false;
    for(auto& step:path)opened|=step.type==Step::Open;
    assert(opened);
    assert(!route({-100,45,0},b,path) && path.empty());
    for(int n=1;n<=4;n++){
        std::string base="build/data/NOLF10001/M01S0"+std::to_string(n);
        f=fopen((base+".col").c_str(),"rb");assert(f && map.load(f));fclose(f);
        f=fopen((base+".nav").c_str(),"rb");assert(f && load(f,map));
        rewind(f);assert(fread(header,sizeof(header),1,f)==1);
        std::vector<Point> centers;
        for(unsigned i=0;i<header[1];i++){
            Box box;assert(fread(&box,sizeof(box),1,f)==1);
            centers.push_back({(box.lo.x+box.hi.x)/2,box.hi.y+45,(box.lo.z+box.hi.z)/2});
        }
        fclose(f);
        int multi=0;
        for(unsigned i=0;i<centers.size();i++){
            Point goal=centers[(i+11)%centers.size()];
            if(route(centers[i],goal,path)){
                check(path,goal);
                if(path.size()>1)++multi;
            }
        }
        printf("M01S0%d AI volumes=%u multi-volume routes=%d\n",n,header[1],multi);
        assert(multi>0);
    }
}

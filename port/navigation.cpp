#include "navigation.hpp"
#include "ltcodes.h"
#include "ltvector.h"
#include <climits>
#include <cassert>
#include <cstdlib>

namespace navigation {
namespace {
using walk::Point;
using walk::Box;
static LTVector vectorOf(Point p){return {p.x,p.y,p.z};}
struct Door {
    const walk::Leaf* leaf=nullptr;
    int id=-1;
    bool IsLocked() const{return leaf->data.locked;}
};
using HOBJECT=Door*;
struct CAIVolume;
struct CAIVolumeNeighbor {
    int m_iVolume;
    LTVector m_vConnectionPos,m_avConnectionEndpoints[2],m_vConnectionPerpDir,m_vConnectionDir;
    float m_fConnectionLength;
    void Init(CAIVolume*,CAIVolume*);
    int GetIndex()const{return m_iVolume;}
    LTVector GetConnectionPos()const{return m_vConnectionPos;}
    LTVector GetConnectionPerpDir()const{return m_vConnectionPerpDir;}
    LTVector GetConnectionEndpoint1()const{return m_avConnectionEndpoints[0];}
    LTVector GetConnectionEndpoint2()const{return m_avConnectionEndpoints[1];}
};
struct CAIVolume {
    Box box;
    int index;
    int GetIndex()const{return index;}
    LTVector GetFrontTopLeft()const{return m_vFrontTopLeft;}
    LTVector GetFrontTopRight()const{return m_vFrontTopRight;}
    LTVector GetBackTopLeft()const{return m_vBackTopLeft;}
    LTVector GetBackTopRight()const{return {box.hi.x,box.hi.y,box.lo.z};}
    LTVector GetFrontBottomLeft()const{return m_vFrontBottomLeft;}
    LTVector GetFrontBottomRight()const{return {box.hi.x,box.lo.y,box.hi.z};}
    LTVector GetBackBottomRight()const{return {box.hi.x,box.lo.y,box.lo.z};}
    LTVector GetWalkthroughPosition()const{return walkthrough;}
    CAIVolume* GetNextVolume()const{return next;}
    bool HadDoors()const{return false;}
    bool IsVertical()const{return false;} // M01 has no Vertical AI volumes.
    LTVector m_vFrontTopRight,m_vFrontTopLeft,m_vBackTopLeft,m_vFrontBottomLeft;
    LTVector entry,walkthrough;
    std::vector<CAIVolumeNeighbor> neighbors;
    Door doors[2];
    CAIVolume *previous=nullptr,*next=nullptr;
    float estimate=0;
    const char* GetName(){return "AIVolume";}
    LTBOOL Inside(const LTVector&,LTFLOAT=0)const;
    void SetShortestEstimate(float n){estimate=n;}
    float GetShortestEstimate()const{return estimate;}
    void SetEntryPosition(LTVector v){entry=v;}
    LTVector GetEntryPosition()const{return entry;}
    void SetWalkthroughPosition(LTVector v){walkthrough=v;}
    void SetPreviousVolume(CAIVolume* v){previous=v;}
    CAIVolume* GetPreviousVolume(){return previous;}
    void SetNextVolume(CAIVolume* v){next=v;}
    int GetNumNeighbors()const{return int(neighbors.size());}
    CAIVolumeNeighbor* GetNeighborByIndex(int i){return &neighbors[i];}
    bool HasDoors()const{return doors[0].leaf;}
    Door* GetDoor(int i){return doors[i].leaf?&doors[i]:nullptr;}
};
struct CAI {
    // A search starts at the actual actor position. Reject origins outside the graph.
    float GetRadius(){return 12;}
    bool HasLastVolume(){return false;}
    CAIVolume* GetLastVolume(){return nullptr;}
    LTVector GetLastVolumePos(){return {};}
    int GetDebugLevel(){return 0;}
    const char* GetName(){return "guard";}
};
struct CAIPathWaypoint {
    enum Instruction {eInstructionMoveTo,eInstructionFaceDoor,eInstructionOpenDoors,eInstructionWaitForDoors};
    Step step{};
    void SetAI(CAI*){}
    void SetInstruction(Instruction op){step.type=static_cast<Step::Type>(op);}
    void SetArgumentVector1(LTVector p){step.point={p.x,p.y,p.z};}
    void SetArgumentObject1(Door* d){step.doors[0]=d?d->id:-1;}
    void SetArgumentObject2(Door* d){step.doors[1]=d?d->id:-1;}
};
struct CAIPath {
    std::vector<Step>& points;
    void AddWaypoint(const CAIPathWaypoint& p){points.push_back(p.step);}
    bool HasAI()const{return true;}
};
// Keep a single entry per volume when its key decreases, including the last slot.
template<class T,int N,class Compare> struct CFastHeap {
    std::vector<T*> heap;
    static bool lower(T* a,T* b){return Compare{}(b,a);}
    bool IsEmpty()const{return heap.empty();}
    void Push(T* p){assert(heap.size()<N);heap.push_back(p);std::push_heap(heap.begin(),heap.end(),lower);}
    T* Pop(){
        std::pop_heap(heap.begin(),heap.end(),lower);
        auto p=heap.back();heap.pop_back();return p;
    }
    void Update(T* p){
        auto at=std::find(heap.begin(),heap.end(),p);
        if(at!=heap.end())std::push_heap(heap.begin(),at+1,lower);
    }
};
struct CAIPathMgr {
    std::vector<CAIVolume> volumes;
    int GetNumVolumes(){return int(volumes.size());}
    CAIVolume* GetVolumeByIndex(int i){return &volumes[i];}
    Door* HandleToObject(Door* p){return p;}
    void CPrint(const char* fmt,const char* name,const char* a,const char* b){fprintf(stderr,fmt,name,a,b);}
    CAIVolume* containing(LTVector p){
        CAIVolume* best=nullptr;
        float delta=1e9f;
        for(auto& v:volumes)if(v.Inside(p,90)){
            float d=fabsf(p.y-45-v.box.hi.y);
            if(d<delta){delta=d;best=&v;}
        }
        return best;
    }
    LTBOOL FindPath(CAI*,const LTVector&,CAIVolume*,const LTVector&,CAIVolume*,CAIPath*);
    void ReversePath(CAIVolume*,CAIVolume* = nullptr);
    CAIVolumeNeighbor* FindNeighbor(CAIVolume* from,CAIVolume* to){
        for(auto& n:from->neighbors)if(n.GetIndex()==to->index)return &n;
        return nullptr;
    }
    void BuildPath(CAI*,CAIPath*,CAIVolume*,const LTVector&);
};
static CAIPathMgr manager;
static auto* g_pAIVolumeMgr=&manager;
static auto* g_pLTServer=&manager;
#define LTNULL nullptr
#include "path.inc"
template<class T>T Min(T a,T b){return std::min(a,b);}
template<class T>T Max(T a,T b){return std::max(a,b);}
bool IsKindOf(Door* d,const char*){return d->leaf->data.angle!=0;}
#define DANGER(server,reason) return
#define _ASSERT(expr) assert(expr)
#include "portals.inc"

bool adjacent(Box a,Box b,LTVector& center){
    float x=std::max(a.lo.x,b.lo.x),y=std::max(a.lo.y,b.lo.y),z=std::max(a.lo.z,b.lo.z);
    float dx=std::min(a.hi.x,b.hi.x)-x,dy=std::min(a.hi.y,b.hi.y)-y,dz=std::min(a.hi.z,b.hi.z)-z;
    if(dx<0 || dy<0 || dz<0 || dx*dx+dz*dz<.5f)return false;
    center.Init(x+dx*.5f,y+dy*.5f,z+dz*.5f);
    return true;
}
}
void bindDoors(const walk::Collision& world){
    for(auto& v:manager.volumes){
        v.doors[0]=v.doors[1]=Door{};
        for(auto& d:world.doors){
            auto box=d.data.box;
            LTVector center;
            // CAIVolume::Init selects AI-triggerable doors by their centre.
            LTVector pos((box.lo.x+box.hi.x)*.5f,(box.lo.y+box.hi.y)*.5f,(box.lo.z+box.hi.z)*.5f);
            if(world.hasAIFlags ? d.aiTriggerable && v.Inside(pos,box.hi.y-box.lo.y)
                                : d.data.solid && adjacent(v.box,box,center)){
                if(v.doors[1].leaf)break;
                v.doors[v.HasDoors()?1:0]={&d,int(&d-world.doors.data())};
            }
        }
    }
}
bool load(FILE* f,const walk::Collision& world){
    auto& volumes=manager.volumes;
    volumes.clear();
    unsigned head[2];
    if(!f || !fread(head,sizeof(head),1,f) || head[0]!=0x3156414e || !head[1] || head[1]>=1024)return false;
    std::vector<CAIVolume> temp(head[1]);
    for(auto& v:temp){
        if(!fread(&v.box,sizeof(Box),1,f))return false;
        v.index=int(&v-temp.data());
        auto a=v.box.lo,b=v.box.hi;
        if(!(a.x<b.x && a.y<=b.y && a.z<b.z && a.x>=-131072 && a.y>=-131072 && a.z>=-131072 &&
            b.x<=131072 && b.y<=131072 && b.z<=131072))return false;
        v.m_vFrontTopRight=vectorOf(b);v.m_vFrontTopLeft.Init(a.x,b.y,b.z);
        v.m_vBackTopLeft.Init(a.x,b.y,a.z);v.m_vFrontBottomLeft.Init(a.x,a.y,b.z);
    }
    if(fgetc(f)!=EOF || ferror(f))return false;
    for(auto& v:temp)for(int j=0;j<int(temp.size());++j){
        LTVector center;
        if(&v!=&temp[j] && adjacent(v.box,temp[j].box,center)){
            if(v.neighbors.size()>=64)return false;
            v.neighbors.emplace_back().Init(&v,&temp[j]);
        }
    }
    volumes.swap(temp);
    bindDoors(world);
    return true;
}
bool route(Point from,Point dest,std::vector<Step>& points){
    points.clear();
    CAI guard;
    CAIPath path{points};
    auto a=vectorOf(from),b=vectorOf(dest);
    return manager.FindPath(&guard,a,manager.containing(a),b,manager.containing(b),&path);
}
}

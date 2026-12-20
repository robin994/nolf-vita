#include "random.hpp"
#include "weapon.hpp"
#include "ltcodes.h"
#include "ltvector.h"
#include <cstdlib>
namespace mission {
namespace {
constexpr int WMGR_INVALID_ID=255;
using WEAPON=Gun;
static Gun* selected;
static WEAPON* GetWeapon(int){return selected;}
static Random shots;
static int GetRandom(int low,int high){return shots.range(low,high);}
struct WeaponPath;
struct CWeaponMgr { static void CalculateWeaponPath(WeaponPath&); };
#include "weapon.inc"
}
void resetShots(){shots={};}
walk::Point trajectory(Gun& gun,float yaw,float pitch,float spread){
    WeaponPath wp;
    wp.nWeaponId=0;
    wp.fPerturbU=wp.fPerturbR=spread;
    float x=sinf(yaw),z=cosf(yaw),h=sinf(pitch),c=cosf(pitch);
    wp.vPath.Init(x*c,h,z*c);
    wp.vR.Init(z,0,-x);
    wp.vU.Init(-x*h,c,-z*h);
    selected=&gun;
    CWeaponMgr::CalculateWeaponPath(wp);
    return {wp.vPath.x,wp.vPath.y,wp.vPath.z};
}
}

namespace mission {
namespace {
enum {aniWalk,aniRun,aniSwim};
struct CAIMovementHuman {
    enum {eStateUnset,eStateSet,eStateDone};
    LTVector position,m_vDest;
    float dt;
    int motion;
    bool m_bUnderwater;
    int m_eState=eStateSet;
    float speed=0;
    CAIMovementHuman *g_pLTServer=this;
    CAIMovementHuman *GetAI(){return this;}
    CAIMovementHuman *GetAnimationContext(){return this;}
    bool IsPropSet(int prop){return prop==motion;}
    float GetFrameTime(){return dt;}
    float GetSpeed(){return speed;}
    void Walk(){speed=75;}
    void Run(){speed=175;}
    void Swim(){speed=100;}
    void Stop(){speed=0;}
    LTVector GetPosition(){return position;}
    void Move(LTVector p){position=p;}
    void FacePos(LTVector){} // the actor owns its facing angle
    LTBOOL Update();
};
struct CAITarget {
    unsigned& seed;
    bool m_bHack=false;
    LTVector m_vNextShootPosition,m_vShootPosition;
    float GetRandom(float lo,float hi){
        seed=1664525u*seed+1013904223u;
        return lo+(hi-lo)*(seed>>8)/16777216.f;
    }
    void UpdateShootPosition(const LTVector&,LTFLOAT,LTBOOL);
};
#include "human.inc"
}
walk::Point advanceHuman(walk::Point p,walk::Point goal,float dt,bool run,bool swim){
    if(p.x==goal.x && p.z==goal.z && (!swim || p.y==goal.y))return p;
    CAIMovementHuman move{{p.x,p.y,p.z},{goal.x,goal.y,goal.z},dt,swim?aniSwim:run?aniRun:aniWalk,swim};
    move.Update();
    return {move.position.x,move.position.y,move.position.z};
}
walk::Point aimHuman(walk::Point dest,float error,unsigned& seed){
    CAITarget target{seed};
    target.UpdateShootPosition({dest.x,dest.y,dest.z},error,LTTRUE);
    auto v=target.m_vShootPosition;
    return {v.x,v.y,v.z};
}
}

#pragma once
#include "game.hpp"

namespace mission::door_path {
using LTBOOL=bool;
using LTFLOAT=float;
using uint=unsigned;
constexpr bool LTTRUE=true,LTFALSE=false;
enum {DOORSTATE_OPEN,DOORSTATE_CLOSED,DOORSTATE_OPENING,DOORSTATE_CLOSING};
enum {eDoorStateNone,eDoorStateWaitingForAnimationToStart,
      eDoorStateWaitingForAnimationToFinish,eDoorStateWaitingForDoorToOpen};
template<class T>T Max(T a,T b){return std::max(a,b);}

struct Door {
    walk::Leaf* leaf=nullptr;
    int GetState()const{
        if(leaf->open)return leaf->notified?DOORSTATE_OPEN:DOORSTATE_OPENING;
        return leaf->closing?DOORSTATE_CLOSING:DOORSTATE_CLOSED;
    }
    bool IsLocked()const{return leaf->data.locked;}
    bool IsStuck()const{return false;} // The local path follower owns the stall timeout.
};
using RotatingDoor=Door;
using HOBJECT=Door*;
struct CAIPathWaypoint {
    Door doors[2];
    Point direction;
    HOBJECT GetArgumentObject1(){return doors[0].leaf?doors:nullptr;}
    HOBJECT GetArgumentObject2(){return doors[1].leaf?doors+1:nullptr;}
    Point GetArgumentVector1(){return direction;}
};

struct CAIHumanStrategyFollowPath {
    Actor& actor;
    walk::Collision& map;
    float dt;
    int& m_eDoorState;
    bool advanced=false,m_bDoorShootThroughable=false;
    float m_fStuckOnDoorTimer=0;
    CAIHumanStrategyFollowPath *g_pLTServer=this,*m_pPath=this;
    CAIHumanStrategyFollowPath* GetAI(){return this;}
    Door* HandleToObject(HOBJECT door){return door;}
    float GetFrameTime()const{return dt;}
    bool FaceDir(Point direction){actor.yaw=atan2f(direction.x,direction.z);return true;}
    void OpenDoor(HOBJECT door){
        auto& leaf=*door->leaf;
        if(leaf.aiTriggerable && !leaf.data.locked)map.request(leaf,true,actor.pos);
    }
    void IncrementWaypointIndex(){advanced=true;}
    LTBOOL UpdateFaceDoor(CAIPathWaypoint*);
    LTBOOL UpdateOpenDoors(CAIPathWaypoint*);
    LTBOOL UpdateWaitForDoors(CAIPathWaypoint*);
};
#include "follow_doors.inc"

enum class Result { Passed, Waiting, Blocked };
inline Result follow(Actor& a,walk::Collision& map,const navigation::Step& cmd,float dt){
    CAIPathWaypoint wp{};
    wp.direction=cmd.point;
    for(int i=0;i<2;++i){
        int id=cmd.doors[i];
        if(id<0)continue;
        if(unsigned(id)>=map.doors.size())return Result::Blocked;
        auto& d=map.doors[id];
        if(!d.open && (d.data.locked || !d.aiTriggerable))return Result::Blocked;
        wp.doors[i].leaf=&d;
    }
    CAIHumanStrategyFollowPath strategy{a,map,dt,a.doorState};
    if(cmd.type==navigation::Step::Face){
        a.doorState=eDoorStateNone;
        strategy.UpdateFaceDoor(&wp);
    }else if(cmd.type==navigation::Step::Open){
        // No DOOR model key in the current guard clips. Deliver the action
        // on the next update after ObjectDLL requests the animation.
        if(a.doorState==eDoorStateWaitingForAnimationToStart)
            a.doorState=eDoorStateWaitingForAnimationToFinish;
        strategy.UpdateOpenDoors(&wp);
    }else strategy.UpdateWaitForDoors(&wp);
    return strategy.advanced?Result::Passed:Result::Waiting;
}
}

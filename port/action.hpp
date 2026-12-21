#pragma once
#include "game.hpp"
namespace mission {
// Simulation input after converting the player's view and sticks to world axes.
// No position, teleport, inventory, objective or scene state is stored.
struct Action {
    float x,z,yaw,pitch;
    unsigned jump,dive,fire,reload,use;
};
static_assert(sizeof(Action)==36);
inline int simulate(walk::Collision& world,float* camera,float dt,const Action& input,bool swap=false){
    if(inCinema() || s.exit || s.failed){
        s.zip.active=-1;
        return frame(dt,input.pitch,false,false,false,input.use);
    }
    camera[3]=input.yaw;
    float oldX=camera[0],oldZ=camera[2];
    bool zip=s.zip.owned && s.gadget==Gadget::Zipcord && !swap && !s.cameraActive;
    if(!zip)s.zip.active=-1;
    int sound=s.zip.trigger(world,eye(),input.yaw,input.pitch,zip && input.fire,dt);
    if(sound==9)s.equip(Gadget::Zipcord,1);
    if(s.zip.active>=0)s.zip.pull(world,camera,dt);
    else world.advance(camera,input.x*240*dt,input.z*240*dt,dt,input.jump,input.dive);
    s.movement=dt>0?hypotf(camera[0]-oldX,camera[2]-oldZ)/dt:0;
    int result=frame(dt,input.pitch,!zip && input.fire,input.reload,swap,input.use);
    if(s.exit || s.failed || inCinema())s.zip.active=-1;
    else if(zip && s.gadget==Gadget::Zipcord && !*s.hint)
        s.hint=s.zip.active>=0?"R  Release":s.zip.target(world,eye(),input.yaw,input.pitch)>=0?"R  Zipcord":"Aim at a hook";
    return sound>=0?sound:result;
}
}

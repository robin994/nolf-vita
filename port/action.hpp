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
    if(inCinema() || s.exit || s.failed)return frame(dt,input.pitch,false,false,false,input.use);
    camera[3]=input.yaw;
    float oldX=camera[0],oldZ=camera[2];
    world.advance(camera,input.x*240*dt,input.z*240*dt,dt,input.jump,input.dive);
    s.movement=dt>0?hypotf(camera[0]-oldX,camera[2]-oldZ)/dt:0;
    return frame(dt,input.pitch,input.fire,input.reload,swap,input.use);
}
}

#pragma once
#include "game.hpp"
#include <cstdint>
namespace mission::client {
struct Entity {
    uint16_t m_nServerID;
    Point pos,goal;
    int model,hp;
    float timer,yaw;
    bool assassin,walking,body;
    float deathTime;
    bool duck=false;
    int motion=-1; // cover clip, see COVER_CLIPS
    float motionTime=0;
    bool hostile()const{return model==0 || model==3 || model==21;}
};
void reset();
void publish(const std::vector<Actor>&);
const std::vector<Entity>& entities();
const Entity* lookup(uint16_t);
Actor* resolve(std::vector<Actor>&,const Entity*);
}

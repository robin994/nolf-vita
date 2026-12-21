#pragma once
#include "navigation.hpp"
#include "commands.hpp"
#include <string>
#include "combat.hpp"
namespace mission {
using walk::Point;
struct Actor {
    std::string name;
    Point pos,goal;
    int model,hp;
    float timer,yaw;
    bool assassin=false;
    std::vector<Point> path;
    std::string target;
    Burst burst;
    float stimulation=0, visionCheck=0;
    bool seesPlayer=false;
    Point lastSeen{};
    float search=0;
    unsigned aimSeed=1;
    bool searchPlanned=false;
    std::vector<navigation::Step> pursuit;
    bool hostile() const {return model==0 || model==3;}
};
struct Session {
    std::vector<Actor> actors;
    Point mark;
    int scene,phase,kills,health,gun,ammo[2],capacity[2],reserve[2],goal,disarmed,rescues,searches,routes;
    float time,sinceShot,cooldown,reload,hurt,spread,recoil,decay;
    bool failed,exit,marked,grounded;
    const char* hint;
};
extern Session s;
bool attack(Actor&,Point,float,Point&);
bool begin(FILE*,int,walk::Collision&,float*,script::Entry entry=script::Entry::Fresh);
int frame(float dt,float pitch,bool fire,bool reload,bool swap,bool use);
float distance(Point,Point);
Point eye();
bool inCinema();
}

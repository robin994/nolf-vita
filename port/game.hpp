#pragma once
#include "navigation.hpp"
#include "commands.hpp"
#include <string>
#include <bitset>
#include "combat.hpp"
#include "security.hpp"
#include "patrol.hpp"
namespace mission {
using walk::Point;
struct Vision {
    float distance=1500,nearDistance=256;
    unsigned char enabled=1,active=1;
    bool covers(Point eye,Point target,float yaw,bool alert) const;
};
struct FireSound {
    float nAIFireSoundRadius=0;
    unsigned char integrated=0;
};
struct FireEvent {
    float fTime=0;
    int nWeaponId=-1;
    bool bSilenced=false;
    Point vFiredPos{};
    unsigned serial=0;
    Point vImpactPos{};
};
struct Hearing {
    float radius=0,delay=0,remaining=0;
    unsigned char enabled=0;
    std::string first,normal,groupFirst,groupNormal;
    unsigned recorded=0;
    FireEvent pending;
};
struct BodySense {
    float radius=0,delay=0,remaining=0;
    std::string first,normal,alarm,groupFirst,groupNormal;
    std::bitset<128> seen;
    unsigned subject=0;
    bool pending=false,stayOnArrival=false,staying=false;
};
// Persistent part of CAIHumanStrategyCover and its corner subclasses.
struct CoverState {
    enum State {eCovered,eWillUncover,eUncovering,eUncovered,eWillCover,eCovering} m_eState=eCovered;
    enum Kind {Duck=1,Blind=2,OneWay=4,TwoWay=8};
    float m_fCoverTime=1,m_fUncoverTime=1,m_fCoverTimer=0,m_fUncoverTimer=0,m_fCoverDelay=0,m_fUncoverDelay=0;
    bool m_bWantCover=false,m_bWantUncover=false;
    int kind=0;
    bool right=true;
    Point dir{};
    float elapsed=0,m_fAnimTimePrev=0;
    bool corner()const{return kind&(OneWay|TwoWay);}
    bool exposed()const{return m_eState==eUncovering || m_eState==eUncovered || m_eState==eWillCover;}
};
struct Actor {
    std::string name;
    Point pos,goal;
    int model,hp;
    float timer,yaw;
    bool assassin=false;
    std::vector<Point> path;
    std::string target;
    unsigned reactions=0;
    float investigate=0;
    Point home{};
    bool senses=true,hearsCoin=false;
    Burst burst;
    float stimulation=0, visionCheck=0;
    bool seesPlayer=false;
    Point lastSeen{};
    float search=0;
    unsigned aimSeed=1;
    bool searchPlanned=false;
    std::vector<navigation::Step> pursuit;
    Vision vision;
    Patrol patrol;
    int doorState=0;
    bool body=false;
    float deathTime=0;
    BodySense bodySense;
    Hearing hearing;
    int senseGroup=-1;
    unsigned sightTactic=0;
    bool sightReacted=false,reacted=false;
    struct Tactic {
        int node=-1,health=0;
        bool vantage=false,duck=false,open=false,starting=true;
        float timer=0,elapsed=0;
        CoverState cover;
        Patrol path;
    } tactic;
    struct Turn {float start=0,delta=0,elapsed=0,duration=0;} turn;
    Point bodyPosition()const{return {pos.x,pos.y-36,pos.z};}
    bool hostile() const {return model==0 || model==3 || model==21;}
};
enum class Gadget { None, Barrette, Coin, Powder, Lighter, Decoder, SpaceDecoder, Disabler, Zipcord };
struct Zipcord {
    struct Hook {Point pos,dims;float speed;};
    std::vector<Hook> hooks;
    bool owned=false,held=false;
    int active=-1;
    float cooldown=0;
    int target(const walk::Collision&,Point,float,float)const;
    int trigger(const walk::Collision&,Point,float,float,bool,float);
    void pull(walk::Collision&,float*,float);
};
struct Spear {
    Point pos,dir;
    float life=20;
    bool hostile=false;
};
struct Session {
    bool scuba=false;
    float air=100,damageTime=0,choke=0;
    std::vector<Spear> spears;
    std::vector<SecurityCamera> cameras;
    std::vector<Point> visibleBodies;
    FireSound fireSounds[5];
    FireEvent lastFire;
    Zipcord zip;
    Gadget gadget=Gadget::None;
    int gadgetMotion=0;
    float gadgetStart=0;
    void equip(Gadget item,int motion=0){
        if(item!=Gadget::Zipcord)zip.active=-1;
        gadget=item;gadgetMotion=motion;gadgetStart=time;
    }
    std::vector<Actor> actors;
    Point mark;
    int scene,phase,kills,health,gun,ammo[5],capacity[5],reserve[5],goal,disarmed,rescues,searches,routes;
    float time,sinceShot,cooldown,reload,hurt,spread,recoil,decay;
    bool failed,exit,marked,grounded;
    const char* hint;
    unsigned voice=0, voiceSerial=0, weapons=3;
    std::string subtitle,intelText;
    float intelUntil=0;
    bool sunglasses=false,cameraActive=false;
    unsigned cameraZoom=0,intelCount=0;
    float shutter=0;
    unsigned collected=0; // T01S03 intelligence 0..13 and armor prop 14
    std::vector<std::string> choices;
    unsigned selection=0;
    unsigned hiddenProps=0;
    bool lockpick=false,coin=false,powder=false,poison=false;
    unsigned disablers=0;
    bool lighter=false,welder=false,decoder=false,spaceDecoder=false;
    unsigned deciphering=0;
    int deviceSound=-1,decoderVolume=0;
    bool corpse=false;
    unsigned rangeHits=0;
    float poisonTime=0,dummyDamage=0;
    unsigned charges=0;
    float pickCooldown=0;
    float movement=0;
    bool flashlight=false;
};
struct Checkpoint;
extern Session s;
struct Gun;
// Accuracy below one adds the weapon perturbation used for blind fire.
bool attack(Actor&,Point,float,Point&,Gun* gun=nullptr,float accuracy=1);
bool begin(FILE*,int,walk::Collision&,float*,script::Entry entry=script::Entry::Fresh,const Checkpoint* saved=nullptr);
int frame(float dt,float pitch,bool fire,bool reload,bool swap,bool use);
float distance(Point,Point);
Point eye();
bool inCinema();
void throwCoin(float pitch);
bool cameraRange(float distance,unsigned zoom);
}

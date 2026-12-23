#include "game.hpp"
#include "weapon.hpp"
#include "ltcodes.h"
#include "ltvector.h"
#include <climits>
namespace mission {
namespace {
constexpr auto LTNULL=nullptr;
using HOBJECT=LTVector*;
struct WFireInfo {
    HOBJECT hFiredFrom,hTestObj;
    LTVector vPath,vFirePos,vFlashPos;
    float fPerturbR,fPerturbU;
};
// GOTY WEAPONS.TXT, P38 and Dragunov respectively.
struct Stats {
    float fAIMinBurstInterval,fAIMaxBurstInterval;
    int nAIMinBurstShots,nAIMaxBurstShots;
    float delay;
};
constexpr Stats stats[]={{.5f,1.5f,1,4,.150f},{.5f,1.5f,1,1,.350f}};
struct CWeapon {
    Burst& b;
    const Stats& data;
    Point& impact;
    Gun* gun;
    bool fired=false;
    CWeapon* GetParent(){return this;}
    int GetAmmoId(){return 0;}
    int GetAmmoCount(int){return b.reserve;}
    int GetAmmoInClip(){return b.rounds;}
    const Stats* GetWeaponData(){return &data;}
    void AddAmmo(int,int n){b.reserve=std::min(b.reserve+n,1000000);}
    void ReloadClip(bool){int n=std::min(10-b.rounds,b.reserve);b.reserve-=n;b.rounds+=n;}
    void UpdateWeapon(const WFireInfo& f,bool){
        if(!b.rounds || b.cooldown>0)return;
        --b.rounds;
        b.cooldown=data.delay;
        b.animation=.30f;
        auto p=f.vFirePos+f.vPath;
        if(gun && f.fPerturbR>0){
            auto v=f.vPath;
            float flat=hypotf(v.x,v.z),range=hypotf(flat,v.y);
            auto dir=trajectory(*gun,atan2f(v.x,v.z),atan2f(v.y,flat),f.fPerturbR);
            p=f.vFirePos+LTVector(dir.x,dir.y,dir.z)*range;
        }
        impact={p.x,p.y,p.z};
        fired=true;
    }
};
struct Services {
    Actor& actor;
    CWeapon& gun;
    LTVector target;
    float dt,accuracy;
    LTVector GetPosition(){auto p=actor.pos;return {p.x,p.y,p.z};}
    LTVector GetWeaponPosition(CWeapon*){auto p=GetPosition();p.y+=23;return p;}
    LTVector GetForwardVector(){return {sinf(actor.yaw),0,cosf(actor.yaw)};}
    bool HasTarget(){return true;}
    Services* GetTarget(){return this;}
    HOBJECT GetObject(){return &target;}
    LTVector GetShootPosition(){
        auto t=target;
        Point body{t.x,t.y,t.z};
        auto q=aimHuman(body,std::min(.35f,distance(body,actor.pos)*.0004f),actor.aimSeed);
        return {q.x,q.y,q.z};
    }
    void GetObjectDims(HOBJECT,LTVector* v){v->Init(18,36,18);}
    void GetObjectPos(HOBJECT h,LTVector* v){*v=*h;}
    float GetFrameTime(){return dt;}
    float GetAccuracy(){return accuracy;} // CAITarget already applied the normal aim error.
    CWeapon* GetCurrentWeapon(){return &gun;}
    bool IsLocked(){return actor.burst.reload>0;}
};
struct CAIHumanStrategy {
    Services* g_pLTServer;
    Services* GetAI(){return g_pLTServer;}
    Services* GetAnimationContext(){return g_pLTServer;}
    void Update(){}
};
struct CAIHumanStrategyShoot:CAIHumanStrategy {
    static constexpr auto eStateAiming=Burst::aim,eStateFiring=Burst::fire,eStateReloading=Burst::reloading;
    Burst::State& m_eState;
    bool m_bFired=false,m_bNeedsReload=false,m_bFirstUpdate=true;
    CAIHumanStrategyShoot(Services& s):CAIHumanStrategy{&s},m_eState(s.actor.burst.state){}
    bool IsReloading(){return m_eState==eStateReloading;}
    void Reload(LTBOOL);
    void HandleFired();
    void Update(HOBJECT);
    void UpdateReloading(CWeapon*);
    void UpdateNeedsReload(CWeapon*);
    void Aim();
    void Fire();
    virtual void UpdateFiring(HOBJECT,const LTVector&,CWeapon*)=0;
    virtual void UpdateAiming(HOBJECT)=0;
};
struct CAIHumanStrategyShootBurst final:CAIHumanStrategyShoot {
    int& m_nBurstShots;
    float& m_fBurstInterval;
    bool m_bIgnoreFOV=false;
    static constexpr float s_fPerturbScale=1;
    CAIHumanStrategyShootBurst(Services& s):CAIHumanStrategyShoot(s),
        m_nBurstShots(s.actor.burst.shots),m_fBurstInterval(s.actor.burst.interval){}
    bool IsBlind(){return false;}
    template<class T>T GetRandom(T a,T b){return GetAI()->actor.burst.random.range(a,b);}
    void HandleFired();
    void UpdateFiring(HOBJECT,const LTVector&,CWeapon*) override;
    void CalculateBurst();
    void UpdateAiming(HOBJECT) override;
};
#define LOWER_BY_DIFFICULTY(x) (x)
#include "shoot.inc"
#undef LOWER_BY_DIFFICULTY
}
bool attack(Actor& a,Point eye,float dt,Point& impact,Gun* gun,float accuracy){
    auto& b=a.burst;
    CWeapon weapon{b,stats[a.model==0],impact,gun};
    Services services{a,weapon,{eye.x,eye.y-25,eye.z},dt,accuracy};
    CAIHumanStrategyShootBurst strategy(services);
    if(b.state==Burst::fire && b.cooldown<=0 && b.rounds)strategy.HandleFired();
    strategy.Update(nullptr);
    if(strategy.m_bNeedsReload){
        strategy.Reload(LTFALSE);
        b.reload=1.5f;
    }
    return weapon.fired;
}
}

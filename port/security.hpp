#pragma once
#include <cmath>
#include <string>

namespace mission {
struct SecurityCamera {
    enum State {eStateTurningTo1,eStateTurningTo2,eStatePausingAt1,eStatePausingAt2,
                eStateDetected,eStateDestroyed,eStateFocusing,eStateOff};
    enum Detection {DS_CLEAR,DS_FOCUSING,DS_DETECTED};
    State m_eState=eStateTurningTo2,previous=eStateTurningTo2;
    std::string name,command,damageCommand,deathCommand;
    bool destructible=false;
    bool broken()const{return m_eState==eStateDestroyed;}
    bool destroy(){
        if(!destructible || broken())return false;
        m_eState=eStateDestroyed;
        return true;
    }
    walk::Point pos{};
    float baseYaw,pitch,range,threshold;
    float m_fYaw,m_fYawSpeed,m_fYaw1,m_fYaw2,m_fYaw1PauseTime,m_fYaw2PauseTime,m_fYawPauseTimer=0;
    bool tripped=false,disabled=false,m_bCanProcessDetection=true,alarm=false;
    struct Timer {
        float duration=0,left=0;
        float GetDuration()const{return duration;}
        void Start(float t){duration=left=t;}
        bool Stopped()const{return left<=0;}
        void Stop(){duration=left=0;}
    } m_FocusTimer;
    using LTFLOAT=float;
    using LTBOOL=bool;
    static constexpr bool LTFALSE=false;
    float delta=0;
    float GetFrameTime()const{return delta;}
    float GetFocusTime()const{return 1.5f;} // GOTY ServerButes NormalFocusTime
    void SetState(State state){m_eState=state;}
    void reset(){
        tripped=false;
        m_eState=m_fYaw>m_fYaw1?eStateTurningTo2:eStatePausingAt1;
        m_bCanProcessDetection=true;
        m_FocusTimer.Stop();
    }
    bool configure(float yaw,const float* v){
        constexpr float rad=.01745329252f;
        for(int i=0;i<8;i++)if(!std::isfinite(v[i]) || fabsf(v[i])>100000)return false;
        if(!std::isfinite(yaw) || v[1]<0 || v[1]>360 || v[2]<0 || v[5]<0)return false;
        baseYaw=m_fYaw=yaw;pitch=v[0];threshold=cosf(v[1]*rad/2);range=v[2];
        m_fYaw1=yaw+v[3]*rad;m_fYaw2=yaw+v[4]*rad;
        m_fYawSpeed=v[5]>0?(v[4]-v[3])*rad/v[5]:0;
        m_fYaw1PauseTime=v[6];m_fYaw2PauseTime=v[7];
        reset();return true;
    }
    void message(const std::string& msg){
        if(broken())return;
        if(msg=="off")m_eState=eStateOff;
        if(msg=="reset")reset();
        if(msg=="tripped")tripped=true;
        if(msg=="gadget 14")disabled=true;
    }
    void UpdateRotation(SecurityCamera* g_pLTServer);
    Detection scan(bool visible);
    bool covers(walk::Point p)const{
        float x=p.x-pos.x,y=p.y-pos.y,z=p.z-pos.z,d=x*x+y*y+z*z;
        return d>0 && d<range*range &&
            (x*sinf(m_fYaw)+z*cosf(m_fYaw))*cosf(pitch)-y*sinf(pitch)>=threshold*sqrtf(d);
    }
    template<class World> bool update(float dt,walk::Point target,World& world,const std::vector<walk::Point>* bodies=nullptr){
        if(tripped || m_eState==eStateOff || m_eState==eStateDestroyed)return false;
        delta=dt;
        UpdateRotation(this);
        if(disabled || m_eState==eStateDetected)return false;
        m_FocusTimer.left-=dt;
        alarm=false;
        bool visible=covers(target) && world.visible(pos,target);
        if(!visible && bodies)for(auto p:*bodies){
            if(covers(p) && world.visible(pos,p)){visible=true;break;}
        }
        switch(scan(visible)){
        case DS_DETECTED:m_eState=eStateDetected;break;
        case DS_FOCUSING:
            if(m_eState!=eStateFocusing)previous=m_eState;
            m_eState=eStateFocusing;break;
        case DS_CLEAR:if(m_eState==eStateFocusing)m_eState=previous;break;
        }
        return alarm;
    }
};
}

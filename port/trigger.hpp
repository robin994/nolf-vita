#pragma once
#include "random.hpp"
namespace mission {
struct TriggerClock {
    float m_fSendDelay=0,m_fTriggerDelay=0,m_fMinTriggerTime=0,m_fMaxTriggerTime=0;
    float m_fNextTriggerTime=0,m_fLastTouchTime=0,m_fStartDelayTime=0,poll=.1f;
    bool m_bTimedTrigger=false,m_bDelayingActivate=false,m_bActive=true;
    bool touch(float fTime){
        bool accepted=false;
#include "trigger_touch.inc"
        return accepted;
    }
    void request(float fTime,bool locked){
        if(!m_bActive || locked)return;
        m_fStartDelayTime=fTime;
        m_bDelayingActivate=true;
        m_bActive=false;
    }
    void update(float fTime,bool locked,Random& random,bool& due){
        due=false;
        if(m_bTimedTrigger && fTime>=poll){
            poll=fTime+.1f;
#include "trigger_timed.inc"
        }
#include "trigger_delay.inc"
    }
};
struct TriggerCounter {
    unsigned m_nCurrentActivation=0,m_nNumTimesActivated=0;
    int m_nNumActivations=0;
    bool activate(unsigned m_nActivationCount){
        constexpr bool LTFALSE=false;
#include "activation.inc"
        return true;
    }
};
}

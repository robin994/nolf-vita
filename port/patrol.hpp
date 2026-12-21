#pragma once
#include "navigation.hpp"
#include "random.hpp"

namespace mission {
struct Actor;
struct Patrol {
    struct Node {
        walk::Point pos;
        float yaw;
        float GetForward() const {return yaw;}
    };
    std::vector<Node> nodes;
    std::vector<navigation::Step> steps;
    Random random;
    int m_iNextNode=0,m_iDirNode=-1;
    bool m_bFace=true,m_bLoop=true,m_bCircle=false,m_bForward=true;
    float m_fWaitTimer=0,stalled=0;
    bool arrived=false,moving=false,interrupted=false,waitingForRoute=false;
    unsigned arrivals=0;
    void update(Actor&,float,bool single=false);
    void retryRoute(){
        if(waitingForRoute){
            waitingForRoute=false;
            interrupted=true;
        }
    }
    void interrupt(){
        if(m_iDirNode>=0)interrupted=true;
        moving=false;
    }
};
}

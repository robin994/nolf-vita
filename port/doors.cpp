#include "doors.hpp"
#include "ltcodes.h"
#include "ltvector.h"
namespace walk {
namespace {
constexpr float MATH_PI_LOCAL=3.14159265f;
#ifndef MATH_PI
#define MATH_PI MATH_PI_LOCAL
#endif
#ifndef MATH_HALFPI
#define MATH_HALFPI (MATH_PI_LOCAL*.5f)
#endif
#ifndef LTCLAMP
#define LTCLAMP(x,a,b) std::clamp(x,a,b)
#endif
enum {DOORWAVE_LINEAR,DOORWAVE_SINE,DOORWAVE_SLOWOFF,DOORWAVE_SLOWON};
struct Service {
    float dt;
    float GetFrameTime(){return dt;}
    void GetObjectPos(LTVector pos,LTVector* p){*p=pos;}
};
struct Door {
    Service* g_pLTServer;
    unsigned m_dwWaveform;
    float m_fMoveDist;
    LTVector m_hObject;
    void CalculateNewPos(LTVector&,LTVector,float,float*);
};
struct RotatingDoor {
    Service* g_pLTServer;
    unsigned m_dwWaveform;
    LTBOOL CalcAngle(float&,float,float,float,float);
};
#include "doors.inc"
}
void Leaf::update(float dt,Point player){
    Service service{dt};
    float prior=yaw;
    Point old=offset;
    if(data.angle){
        float full=data.angle*sign*.0174532925f;
        float goal=open?full:0;
        if(yaw==goal)return;
        RotatingDoor door{&service,data.wave};
        door.CalcAngle(yaw,open?0:full,goal,goal-yaw,data.speed*.0174532925f);
        yaw=std::clamp(yaw,std::min(0.f,full),std::max(0.f,full));
    }else{
        LTVector end(data.slide.x,data.slide.y,data.slide.z);
        if(!end.Mag())return;
        Door door{&service,data.wave,end.Mag(),LTVector(old.x,old.y,old.z)};
        LTVector next;
        door.CalculateNewPos(next,open?end:LTVector(0,0,0),data.speed,nullptr);
        offset={next.x,next.y,next.z};
    }
    if(blocks(player)){yaw=prior;offset=old;}
}
}

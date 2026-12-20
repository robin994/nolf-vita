#include "walk.hpp"
#include "ltcodes.h"
#include "ltvector.h"
namespace walk {
namespace {
constexpr unsigned FLAG_GRAVITY=1u<<17,CHANGEFLAG_MOTION=1;
struct Plane {
    LTVector m_Normal;
    Plane* GetPlane(){return this;}
};
struct LTObject {
    LTVector m_Velocity,m_Acceleration;
    bool m_pStandingOn=false;
    Plane* m_pStandingOnPoly=nullptr;
    unsigned m_ChangeFlags=CHANGEFLAG_MOTION;
    float m_FrictionCoefficient=0;
};
struct GlobalForceControl {
    LTObject* m_pObj;
    LTVector* m_pVelocity;
    LTVector* m_pAcceleration;
    LTVector m_vFrameMove,m_Dir,m_Force;
    float m_fFrameTime,m_Unknown30;
    unsigned m_nObjFlags;
};
#include "physics.inc"
}
// Collision::advance resolves contact. Integrate the unsupported part of a step
// with the engine's gravity and zero-gravity (water) paths.
float verticalMove(float& vy,float dt,bool swimming){
    LTObject body;
    body.m_Velocity.Init(0,vy,0);
    body.m_Acceleration.Init();
    GlobalForceControl step{&body,&body.m_Velocity,&body.m_Acceleration,
        {},{0,-1,0},{0,-1320,0},dt,-.7f,swimming?0u:FLAG_GRAVITY};
    phys_ComputeFrameMove(&step);
    vy=std::max(-900.f,body.m_Velocity.y);
    return std::max(-900.f*dt,step.m_vFrameMove.y);
}
}

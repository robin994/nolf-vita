#pragma once
#include "walk.hpp"
namespace mission {
struct Gun {
    int nMinPerturb,nMaxPerturb,range,clip,delay;
    float recoil,decay;
};
static_assert(sizeof(Gun)==28);
void resetShots();
walk::Point trajectory(Gun&,float yaw,float pitch,float spread);
}
namespace mission {
walk::Point advanceHuman(walk::Point,walk::Point,float,bool,bool);
walk::Point aimHuman(walk::Point,float,unsigned&);
}

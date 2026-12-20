#pragma once
#include "walk.hpp"
namespace mission {
struct Gun {
    int nMinPerturb,nMaxPerturb,range,clip,delay;
    float recoil,decay;
};
static_assert(sizeof(Gun)==28);
walk::Point trajectory(Gun&,float yaw,float pitch,float spread);
}

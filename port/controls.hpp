#pragma once
#include "action.hpp"
namespace mission::client {
struct Controls {
    unsigned previous=0;
    Action sample(float x,float y,float yaw,float pitch,bool swim,bool jump,bool dive,
                  bool fire,bool reload,bool use);
};
}

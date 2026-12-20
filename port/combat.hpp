#pragma once
#include "random.hpp"
namespace mission {
struct Burst {
    enum State {aim,fire,reloading} state=aim;
    int shots=0,rounds=10,reserve=40;
    float interval=0,cooldown=0,reload=0,animation=0;
    Random random;
};
}

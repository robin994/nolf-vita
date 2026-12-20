#pragma once
#include <cstdint>
namespace mission {
// Use the Win32 CRT sequence for reproducible DAT choices across libc variants.
struct Random {
    uint32_t seed=1;
    int next(){
        seed=214013u*seed+2531011u;
        return int((seed>>16)&32767);
    }
    int range(int a,int b){return b<=a?a:a+next()%(b-a+1);}
    float range(float a,float b){return a+(b-a)*float(next())/32767.f;}
};
}

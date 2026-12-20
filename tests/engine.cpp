#include "weapon.hpp"
#include "random.hpp"
#include <cassert>
#include <cmath>

static void closeEnough(float actual,float expected){
    assert(std::fabs(actual-expected)<.001f);
}
int main(){
    using namespace mission;
    walk::Point a{0,30,0},b{30,60,40};
    auto p=advanceHuman(a,b,.2f,false,false);
    closeEnough(p.x,9);closeEnough(p.y,30);closeEnough(p.z,12);
    p=advanceHuman(a,b,1,true,false);
    closeEnough(p.x,30);closeEnough(p.z,40);
    p=advanceHuman(a,{0,40,0},.05f,false,true);
    closeEnough(p.y,35);
    p=advanceHuman(a,a,.1f,false,false);
    closeEnough(p.x,0);closeEnough(p.y,30);
    unsigned seed=17;
    auto aim=aimHuman(b,0,seed);
    closeEnough(aim.x,b.x);closeEnough(aim.y,b.y);closeEnough(aim.z,b.z);
    aim=aimHuman(b,.15f,seed);
    closeEnough(std::hypot(aim.x-b.x,aim.y-b.y,aim.z-b.z),15);
    Random rng;
    assert(rng.next()==41 && rng.next()==18467 && rng.next()==6334);
    float vy=0;
    float dy=walk::verticalMove(vy,1.f/120,false);
    closeEnough(vy,-11);
    closeEnough(dy,-1320.f/(4*120*120));
    vy=-175;
    closeEnough(walk::verticalMove(vy,1.f/120,true),-175.f/120);
    closeEnough(vy,-175);
    vy=-900;
    closeEnough(walk::verticalMove(vy,1.f/120,false),-7.5f);
    closeEnough(vy,-900);
    puts("AI movement, target error, DAT random sequence and vertical integration verified");
}

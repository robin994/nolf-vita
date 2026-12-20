#include "weapon.hpp"
#include "ltcodes.h"
#include "ltvector.h"
#include <cstdlib>
namespace mission {
namespace {
constexpr int WMGR_INVALID_ID=255;
using WEAPON=Gun;
static Gun* selected;
static WEAPON* GetWeapon(int){return selected;}
static int GetRandom(int low,int high){return low==high?low:low+rand()%(high-low+1);}
struct WeaponPath;
struct CWeaponMgr { static void CalculateWeaponPath(WeaponPath&); };
#include "weapon.inc"
}
walk::Point trajectory(Gun& gun,float yaw,float pitch,float spread){
    WeaponPath wp;
    wp.nWeaponId=0;
    wp.fPerturbU=wp.fPerturbR=spread;
    float x=sinf(yaw),z=cosf(yaw),h=sinf(pitch),c=cosf(pitch);
    wp.vPath.Init(x*c,h,z*c);
    wp.vR.Init(z,0,-x);
    wp.vU.Init(-x*h,c,-z*h);
    selected=&gun;
    CWeaponMgr::CalculateWeaponPath(wp);
    return {wp.vPath.x,wp.vPath.y,wp.vPath.z};
}
}

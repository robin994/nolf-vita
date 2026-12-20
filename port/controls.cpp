#include "controls.hpp"
namespace mission::client {
namespace {
using uint32=unsigned;
using LTBOOL=bool;
using HLOCALOBJ=bool;
constexpr bool LTTRUE=true;
constexpr int PS_GHOST=1;
struct CMoveMgr {
    unsigned m_dwLastControlFlags=0,m_dwControlFlags=0;
    bool g_bJumpRequested=false,m_hObject=true,m_bBodyOnLadder=false;
    bool swim,jump,dive,fire;
    float x,y;
    CMoveMgr *g_pInterfaceMgr=this,*m_pVehicleMgr=this,*g_pLTClient=this,*g_pGameClientShell=this;
    bool IsCommandOn(int)const;
    bool AllowCameraMovement(){return true;}
    bool IsVehiclePhysics(){return false;}
    unsigned GetControlFlags(){return m_dwControlFlags;}
    int GetPlayerState(){return 0;}
    CMoveMgr* GetSettings(){return this;}
    bool RunLock(){return true;}
    bool IsFreeMovement(){return swim;}
    bool IsSpectatorMode(){return false;}
    bool IsMultiplayerGame(){return false;}
    HLOCALOBJ GetClientObject(){return true;}
    void GetObjectUserFlags(HLOCALOBJ,uint32* flags){*flags=0;}
    void UpdateControlFlags();
    void UpdateNormalControlFlags();
};
#include "controls.inc"
bool CMoveMgr::IsCommandOn(int id)const{
    switch(id){
    case COMMAND_ID_FORWARD:return y<0;
    case COMMAND_ID_REVERSE:return y>0;
    case COMMAND_ID_STRAFE_LEFT:return x<0;
    case COMMAND_ID_STRAFE_RIGHT:return x>0;
    case COMMAND_ID_DUCK:return dive;
    case COMMAND_ID_JUMP:return jump;
    case COMMAND_ID_FIRING:return fire;
    default:return false;
    }
}
}
Action Controls::sample(float x,float y,float yaw,float pitch,bool swim,bool jump,bool dive,
                         bool fire,bool reload,bool use){
    CMoveMgr move;
    move.m_dwControlFlags=previous;
    move.x=x;move.y=y;move.swim=swim;move.jump=jump;move.dive=dive;move.fire=fire;
    move.UpdateControlFlags();
    auto flags=previous=move.GetControlFlags();
    if(!(flags&(BC_CFLG_STRAFE_LEFT|BC_CFLG_STRAFE_RIGHT)))x=0;
    if(!(flags&(BC_CFLG_FORWARD|BC_CFLG_REVERSE)))y=0;
    float scale=1.f/std::max(1.f,hypotf(x,y));
    return {scale*(x*cosf(yaw)-y*sinf(yaw)),-scale*(x*sinf(yaw)+y*cosf(yaw)),
        yaw,pitch,swim?bool(flags&BC_CFLG_JUMP):move.g_bJumpRequested,
        bool(flags&BC_CFLG_DUCK),bool(flags&BC_CFLG_FIRING),reload,use};
}
}

// GOTY WEAPONS.TXT ammo indices used by the server GADGET message.
enum ToolAmmo : unsigned { DecoderAmmo=15, FlameAmmo=22, WelderAmmo=27, PickAmmo=28 };
bool ownsTool(unsigned ammo){
    switch(ammo){
        case DecoderAmmo:return s.decoder;
        case FlameAmmo:return s.lighter;
        case WelderAmmo:return s.welder;
        case PickAmmo:return s.lockpick;
        default:return false;
    }
}
enum DamageType { DT_GADGET_WELDER,DT_GADGET_LIGHTER,DT_GADGET_LOCK_PICK,DT_GADGET_CODE_DECIPHERER };
struct ToolData {DamageType eInstDamageType;};
bool acceptsLock(const Object& lock,const ToolData* pAmmo){
    using LTBOOL=bool;
    constexpr bool LTTRUE=true,LTFALSE=false;
    const bool m_bWeldable=lock.tool==WelderAmmo,m_bLightable=lock.tool==FlameAmmo;
#include "lock_filter.inc"
}
float toolDamage(float m_fMinUnlockHitPts,float m_fMaxUnlockHitPts){
    auto GetRandom=[](float lo,float hi){return lockRandom.range(lo,hi);};
#include "lock_damage.inc"
}
void applyTool(Object& o,unsigned ammo){
    if(!o.tool || o.removed || (o.flags&5) || !ownsTool(ammo))return;
    ToolData data{ammo==DecoderAmmo?DT_GADGET_CODE_DECIPHERER:ammo==FlameAmmo?DT_GADGET_LIGHTER:
                  ammo==WelderAmmo?DT_GADGET_WELDER:DT_GADGET_LOCK_PICK};
    auto pAmmo=&data;
    if(o.tool==DecoderAmmo){
        auto SetupDisabledState=[&]{
            if(o.decipher>0 || o.disabled)return;
            struct Timer {
                float& time;
                void Start(float duration){time=duration;}
            } m_DecipherTimer{o.decipher};
            auto GetRandom=[](float lo,float hi){return lockRandom.range(lo,hi);};
            float m_fMinPickTime=o.pickMin,m_fMaxPickTime=o.pickMax;
#include "decipher.inc"
            s.hiddenProps&=~o.deviceBit;
            ++s.deciphering;
            s.decoder=false;
        };
#include "keypad.inc"
        return;
    }
    if(!acceptsLock(o,pAmmo) || ammo!=o.tool)return;
    o.picked+=toolDamage(o.pickMin,o.pickMax);
    if(o.picked<o.h.required)return;
    o.removed=true;
    if(o.removeOnUnlock)s.hiddenProps|=o.deviceBit;
    for(auto& cmd:o.cmds)script::run(cmd.c_str());
}
void updateKeypads(float dt){
    s.decoderVolume=0;
    if(!s.deciphering)return;
    for(auto& o:objects)if(o.decipher>0){
        if((o.decipher-=dt)>0){
            float gain=std::max(0.f,1.f-distance(eye(),o.h.pos)/500.f);
            s.decoderVolume=std::max(s.decoderVolume,int(256*gain));
            continue;
        }
        o.disabled=true;
        --s.deciphering;
        // The attached model stays visible as the recoverable pickup.
        for(auto& cmd:o.cmds)script::run(cmd.c_str());
    }
}
void useDevice(Object& o,bool use){
    if(o.disabled){
        s.hint="X  Recover Code Breaker";
        if(use && !s.decoder){
            o.removed=true;
            s.hiddenProps|=o.deviceBit;
            s.decoder=true;s.spaceDecoder=o.space;
            s.equip(o.space?Gadget::SpaceDecoder:Gadget::Decoder,2);
        }
        return;
    }
    if(o.decipher>0){s.hint="Deciphering";return;}
    bool ready=ownsTool(o.tool);
    switch(o.tool){
        case DecoderAmmo:s.hint=ready?"X  Attach Code Breaker":"Code Breaker required";break;
        case FlameAmmo:s.hint=ready?"X  Ignite":"Lighter required";break;
        case WelderAmmo:s.hint=ready?"X  Weld lock":"Welder required";break;
        case PickAmmo:s.hint=ready?"X  Pick lock":"Lockpick required";break;
        default:return;
    }
    if(!use || !ready || s.pickCooldown>0 || (o.flags&1))return;
    if(o.tool==DecoderAmmo){
        s.equip(s.spaceDecoder?Gadget::SpaceDecoder:Gadget::Decoder,1);
        s.pickCooldown=s.spaceDecoder?.8f:.81f;
    }else if(o.tool==PickAmmo){
        s.equip(Gadget::Barrette,1);s.pickCooldown=.8f;
    }else{
        s.deviceSound=o.tool==WelderAmmo?6:5;
        s.equip(Gadget::Lighter,o.tool==WelderAmmo?2:1);s.pickCooldown=1;
    }
    applyTool(o,o.tool);
}

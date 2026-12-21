// Server bindings for CAI::HandleTeleport and CAIHuman::HandleTeleport.
// Only scripted NPCs enter here. Player and camera control stay separate.
struct ActorPlacement {
    using LTVector=Point;
    using LTRotation=float;
    static constexpr bool LTTRUE=true;
    struct TeleportPoint {
        const Object* m_hObject;
        bool IsMoveToFloor()const{return m_hObject->flags&8;}
    };
    Actor* m_hObject;
    ActorPlacement* g_pLTServer=this;
    bool m_bPosDirty=false;
    void GetObjectPos(const Object* o,Point* p){*p=o->h.pos;}
    void GetObjectRotation(const Object* o,float* yaw){*yaw=o->h.yaw;}
    void TeleportObject(Actor* a,const Point* p){a->pos=*p;}
    void SetObjectRotation(Actor* a,const float* yaw){a->yaw=*yaw;}
#include "ai_teleport.inc"
};
bool commandVector(const string& text,Point& p){
    char trailing;
    return sscanf(text.c_str(),"%f,%f,%f %c",&p.x,&p.y,&p.z,&trailing)==3 &&
        fabsf(p.x)<100000 && fabsf(p.y)<100000 && fabsf(p.z)<100000;
}
void relocate(Actor& a,const string& name){
    ActorPlacement server{&a};
    Point p;
    if(commandVector(name,p)){
        server.TeleportObject(&a,&p);
        server.m_bPosDirty=true;
    }else{
        auto o=findObj(name);
        if(!o || strcmp(o->h.type,"TeleportPoint"))return;
        ActorPlacement::TeleportPoint point{o};
        server.placeHuman(&point);
    }
    if(server.m_bPosDirty && a.model!=21)world->placeHuman(a.pos,45);
    a.tactic={};a.goal=a.home=a.pos;
    a.path.clear();a.pursuit.clear();a.patrol.steps.clear();a.patrol.interrupt();
    a.turn={};a.doorState=0;a.searchPlanned=false;
    a.investigate=a.search=a.visionCheck=a.stimulation=0;
    a.seesPlayer=false;
}
struct HumanRotation {
    using LTFLOAT=float;
    float m_fRotationSpeed=2,m_fRotationTime=0,m_fRotationTimer=0;
#include "ai_turn.inc"
};
bool faceCommand(Actor& a,const string& m){
    Point p;
    bool direction=starts(m,"facedir ");
    if(direction || starts(m,"facepos ")){
        if(!commandVector(m.substr(8),p))return true;
    }else if(m=="facetarget" || starts(m,"faceobject ")){
        auto name=m=="facetarget"?a.target:m.substr(11);
        if(name=="player")p=eye();
        else if(auto targetActor=actor(name))p=targetActor->pos;
        else if(auto obj=findObj(name)){
            if(starts(obj->h.type,"AI_") || obj->removed)return true;
            p=obj->h.pos;
        }else return true;
    }else return false;
    if(!direction){p.x-=a.pos.x;p.z-=a.pos.z;}
    if(p.x*p.x+p.z*p.z<1e-6f)return true;
    HumanRotation human;
    float angle=atan2f(p.x,p.z)-a.yaw;
    auto& t=a.turn;
    if(t.duration && fabsf(cosf(a.yaw+angle-t.start-t.delta))>human.c_fFacingThreshhold)return true;
    human.begin(cosf(angle));
    t={a.yaw,atan2f(sinf(angle),cosf(angle)),human.m_fRotationTimer,human.m_fRotationTime};
    return true;
}
void updateFacing(Actor& a,float dt){
    auto& t=a.turn;
    if(!t.duration)return;
    t.elapsed=std::min(t.duration,t.elapsed+dt);
    a.yaw=t.start+t.delta*HumanRotation{}.GetRotationInterpolation(t.elapsed/t.duration);
    if(t.elapsed>=t.duration)t={};
}

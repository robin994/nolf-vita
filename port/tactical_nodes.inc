namespace tactics {
using LTFLOAT=float;
using uint32=unsigned;
struct LTVector {
    float x,y,z;
    LTVector(Point p):x(p.x),y(p.y),z(p.z){}
    LTVector():x(0),y(0),z(0){}
    operator Point()const{return {x,y,z};}
    LTVector operator-(LTVector b)const{return Point{x-b.x,y-b.y,z-b.z};}
    LTVector operator+(LTVector b)const{return Point{x+b.x,y+b.y,z+b.z};}
    LTVector operator*(float s)const{return Point{x*s,y*s,z*s};}
    float Dot(LTVector b)const{return x*b.x+y*b.y+z*b.z;}
    void Norm(){float d=sqrtf(Dot(*this));if(d>0){x/=d;y/=d;z/=d;}}
};
using HOBJECT=Point;
struct Server {void GetObjectPos(Point p,LTVector* v){*v=p;}} server;
auto g_pLTServer=&server;
enum CoverStatus {eCoverStatusOk,eCoverStatusThreatInsideRadius,eCoverStatusThreatOutsideFOV};
enum VantageStatus {eVantageStatusOk,eVantageStatusThreatInsideRadius,eVantageStatusThreatOutsideFOV};
struct Rule {
    float radius=0,threat=0,dot=0;
    unsigned char ignore=0;
    string close,damage;
    bool read(FILE* f){
        if(!fread(&radius,4,1,f)||!fread(&threat,4,1,f)||!fread(&dot,4,1,f)||
           !fread(&ignore,1,1,f)||ignore>1||!(radius>=0 && radius<=100000 && threat>=0 &&
           threat<=100000 && dot>=0 && dot<=360))return false;
        dot=cosf(dot*.00872664626f);
        return readText(f,close) && readText(f,damage);
    }
};
struct CAINode {
    LTVector m_vPos,m_vForward,m_vRight;
    unsigned id=0,object=0;
    unsigned char modes=0;
    Rule cover,vantage;
    float timeout=0,intervals[7]{0,0,0,0,0,0,.25f};
    string expire;
    bool IsLocked()const{
        auto& o=objects[object];
        if(o.removed || (o.flags&1))return true;
        for(auto& a:s.actors)if(a.hp && a.tactic.node==int(id))return true;
        return false;
    }
    bool IsCover()const{return modes&15;}
    bool IsVantage()const{return modes&16;}
    bool IsIgnoreCoverDir()const{return cover.ignore;}
    bool IsIgnoreVantageDir()const{return vantage.ignore;}
    float GetCoverRadiusSqr()const{return cover.radius*cover.radius;}
    float GetVantageRadiusSqr()const{return vantage.radius*vantage.radius;}
    LTVector GetPos()const{return m_vPos;}
    CoverStatus GetCoverStatus(const LTVector&,HOBJECT)const;
    VantageStatus GetVantageStatus(const LTVector&,HOBJECT)const;
};
struct CAINodeMgr {
    std::vector<CAINode*> m_apNode;
    unsigned m_cNodes=0;
    CAINode* FindNearestCoverFromThreat(const LTVector&,HOBJECT);
    CAINode* FindNearestVantageToThreat(const LTVector&,HOBJECT);
};
#define LTNULL nullptr
#define _ASSERT(x) ((void)0)
#define VEC_DISTSQR(a,b) ((a-b).Dot(a-b))
#define m_fCoverThreatRadiusSqr (cover.threat*cover.threat)
#define m_fVantageThreatRadiusSqr (vantage.threat*vantage.threat)
#define m_fCoverFovDp cover.dot
#define m_fVantageFovDp vantage.dot
#include "tactical_nodes.inc.generated"
// Did the player's last shot pass close to this guard?
bool underFire(LTVector m_vPos,float now){
    constexpr int WMGR_INVALID_ID=-1;
    struct {float fTime;int nWeaponId;LTVector vFiredPos,vImpactPos;} info{
        s.lastFire.fTime,s.lastFire.nWeaponId,s.lastFire.vFiredPos,s.lastFire.vImpactPos};
#include "under_fire.inc"
    return false;
}
#undef m_fVantageFovDp
#undef m_fCoverFovDp
#undef m_fVantageThreatRadiusSqr
#undef m_fCoverThreatRadiusSqr
#undef VEC_DISTSQR
#undef _ASSERT
#undef LTNULL
std::vector<CAINode> nodes;
Random random;
// Same axis order as the lighting converter: roll, pitch, then yaw.
void orient(CAINode& n,float pitch,float yaw,float roll){
    float cp=cosf(pitch),sp=sinf(pitch),cy=cosf(yaw),sy=sinf(yaw),cr=cosf(roll),sr=sinf(roll);
    n.m_vForward=Point{cp*sy,-sp,cp*cy};
    n.m_vRight=Point{cr*cy+sr*sp*sy,sr*cp,sr*sp*cy-cr*sy};
}
bool read(FILE* f,const Header& h,bool oriented){
    CAINode n;
    if(!fread(&n.modes,1,1,f) || n.modes>31)return false;
    if(!n.modes)return true;
    n.id=nodes.size();n.object=objects.size();
    n.m_vPos=h.pos;
    float angles[2]{};
    if(!n.cover.read(f)||!n.vantage.read(f)||(oriented && !fread(angles,4,2,f))||!fread(&n.timeout,4,1,f)||
       !(n.timeout>=0 && n.timeout<=86400)||fread(n.intervals,4,oriented?7:6,f)!=(oriented?7u:6u)||!readText(f,n.expire))return false;
    if(!(fabsf(angles[0])<100 && fabsf(angles[1])<100))return false;
    orient(n,angles[0],h.yaw,angles[1]);
    // CAINode::Setup flattens two-way nodes. acos also discards the sign.
    if(n.modes&CoverState::TwoWay)orient(n,0,acosf(std::clamp(n.m_vForward.z,-1.f,1.f)),0);
    for(float t:n.intervals)if(!(t>=0 && t<=3600))return false;
    nodes.push_back(std::move(n));return true;
}
bool choose(Actor& a,bool vantage,Point threat,const string& named={}){
    CAINodeMgr mgr;
    for(auto& n:nodes)mgr.m_apNode.push_back(&n);
    mgr.m_cNodes=nodes.size();
    CAINode* n=nullptr;
    if(!named.empty())for(auto& node:nodes){
        if(named==objects[node.object].h.name && node.IsCover() && !node.IsLocked()){n=&node;break;}
    }
    if(!n)n=vantage?mgr.FindNearestVantageToThreat(a.pos,threat):mgr.FindNearestCoverFromThreat(a.pos,threat);
    a.tactic={};
    if(!n)return false;
    auto& t=a.tactic;
    if(!navigation::route(a.pos,n->m_vPos,t.path.steps))return false;
    std::reverse(t.path.steps.begin(),t.path.steps.end());
    t.node=n->id;t.vantage=vantage;
    t.path.nodes.push_back({n->m_vPos,0});t.path.m_iDirNode=0;
    if(vantage)t.timer=n->intervals[4]+random.range(0.f,n->intervals[5]);
    else{
        t.cover.m_fCoverTime=n->intervals[0]+random.range(0.f,n->intervals[1]);
        t.cover.m_fUncoverTime=n->intervals[2]+random.range(0.f,n->intervals[3]);
        int kinds[4],count=0;
        for(int bit=1;bit<16;bit*=2)if(n->modes&bit)kinds[count++]=bit;
        t.cover.kind=kinds[random.range(0,count-1)];
    }
    t.health=a.hp;
    a.patrol.interrupt();a.goal=a.pos;a.path.clear();a.investigate=0;
    a.turn={};a.doorState=0;
    return true;
}
}
namespace tactics {
#include "corner.inc"
// Adapt the timer of the original cover strategy to a stored CoverState.
struct CoverClock:CoverState {
    struct {float dt;float GetFrameTime(){return dt;}} clock,*g_pLTServer=&clock;
    bool attacked;
    float reaction;
    using CAITarget=CoverClock;
    CoverClock(const CoverState& c,float dt,bool hit,float delay):CoverState(c),clock{dt},attacked(hit),reaction(delay){}
    CoverClock* GetAI(){return this;}
    CoverClock* GetTarget(){return this;}
    CoverClock* GetBrain(){return this;}
    bool HasTarget(){return true;}
    bool IsAttacking(){return attacked;}
    float GetAttackFromCoverReactionTime(){return reaction;}
    #include "cover_clock.inc"
};
void switchTo(CoverState& c,CoverState::State state){
    c.m_eState=state;
    c.m_bWantCover=c.m_bWantUncover=false;
    c.m_fCoverTimer=c.m_fUncoverTimer=c.m_fCoverDelay=c.m_fUncoverDelay=0;
    c.elapsed=c.m_fAnimTimePrev=0;
}
// Clip lengths in BASEMODEL.ABC, checked by the asset converter.
float transition(const CoverState& c){
    return c.kind==CoverState::Blind?.45f:c.kind==CoverState::Duck?0:c.right?.7f:.65f;
}
void updateCover(Actor& a,const CAINode& n,float dt){
    auto& c=a.tactic.cover;
    LTVector player=Point{cam[0],cam[1],cam[2]};
    CoverClock clock(c,dt,underFire(a.pos,s.time),n.intervals[6]);
    clock.Update();
    c=clock;
    if(c.m_eState==CoverState::eWillUncover){
        switchTo(c,CoverState::eUncovering);
        if(c.kind==CoverState::OneWay){
            c.dir=n.m_vRight;
            c.right=c.dir.x*cosf(a.yaw)-c.dir.z*sinf(a.yaw)>0;
        }else if(c.kind==CoverState::TwoWay){
            c.right=(player-n.m_vPos).Dot(n.m_vRight)>0;
            c.dir=LTVector(n.m_vRight)*(c.right?1.f:-1.f);
        }
    }else if(c.m_eState==CoverState::eWillCover)switchTo(c,CoverState::eCovering);
    bool leaving=c.m_eState==CoverState::eUncovering;
    c.elapsed+=dt;
    if(!leaving && c.m_eState!=CoverState::eCovering)return;
    float length=transition(c);
    float t=length>0?std::min(1.f,c.elapsed/length):1;
    if(c.corner()){
        float step=c.right?P5_GetMovementData(s_afPistolCornerRight,s_cPistolCornerRight,c.m_fAnimTimePrev,t):
                           P5_GetMovementData(s_afPistolCornerLeft,s_cPistolCornerLeft,c.m_fAnimTimePrev,t);
        float x=c.dir.x*step,z=c.dir.z*step;
        if(!leaving){
            // Head for the node itself. An obstructed step out must not
            // carry the guard past the node on the way back.
            x=n.m_vPos.x-a.pos.x;z=n.m_vPos.z-a.pos.z;
            float d=hypotf(x,z),scale=d>step?step/d:1;
            x*=scale;z*=scale;
        }
        float body[]={a.pos.x,a.pos.y,a.pos.z};
        world->move(body,x,z);
        a.pos=a.goal={body[0],body[1],body[2]};
    }
    c.m_fAnimTimePrev=t;
    if(t>=1){
        switchTo(c,leaving?CoverState::eUncovered:CoverState::eCovered);
        a.visionCheck=0;
    }
}
// Return true while moving or protected. Exposed guards fire through the
// existing weapon strategy, including its world trace and reload checks.
bool update(Actor& a,float dt){
    auto& t=a.tactic;
    auto& n=nodes[t.node];
    Point player{cam[0],cam[1],cam[2]};
    auto leave=[&](const string& action){
        if(action=="reevaluate")choose(a,t.vantage,player);
        else t={};
        return t.node>=0;
    };
    if(objects[n.object].removed || (objects[n.object].flags&1))return leave("attack");
    if(t.starting){t.starting=false;return true;}
    if(!t.path.arrived){
        t.path.update(a,dt,true);
        a.patrol.moving=t.path.moving;
        if(t.path.nodes.empty() || t.path.waitingForRoute)return leave("attack");
        if(!t.path.arrived)return true;
        a.visionCheck=0;
    }
    bool wounded=t.health!=a.hp;
    t.health=a.hp;
    t.elapsed+=dt;
    if(t.vantage){
        if(wounded && !n.vantage.damage.empty())return leave(n.vantage.damage);
        if(n.GetVantageStatus(a.pos,player)==eVantageStatusThreatInsideRadius && !n.vantage.close.empty())
            return leave(n.vantage.close);
        if((t.timer-=dt)<0)return leave("reevaluate");
    }else{
        auto& c=t.cover;
        if(c.m_eState==CoverState::eCovered){
            // The PC state only reacts here, never halfway through a step.
            if(wounded && !n.cover.damage.empty())return leave(n.cover.damage);
            if(t.elapsed>n.timeout && !n.expire.empty())return leave(n.expire);
            auto status=n.GetCoverStatus(a.pos,player);
            if(status==eCoverStatusThreatInsideRadius && !n.cover.close.empty())return leave(n.cover.close);
            if(status!=eCoverStatusOk)return leave("reevaluate");
        }else if(c.m_eState==CoverState::eUncovered && a.burst.reload>0 && !c.m_bWantCover){
            c.m_bWantCover=true;c.m_fUncoverDelay=c.m_fUncoverTimer;
        }
        a.yaw=atan2f(player.x-a.pos.x,player.z-a.pos.z);
        updateCover(a,n,dt);
        t.open=c.m_eState==CoverState::eUncovered;
        t.duck=c.kind==CoverState::Blind || (c.kind==CoverState::Duck && !c.exposed());
        if(!t.open)return true;
        if(c.kind==CoverState::Blind){
            // Fire over the cover without waiting for a line of sight.
            if(a.burst.reload<=0)engage(a,eye(),dt,.25f);
            return true;
        }
    }
    if(!a.seesPlayer){
        if(t.vantage)a.yaw=atan2f(a.lastSeen.x-a.pos.x,a.lastSeen.z-a.pos.z);
        return true;
    }
    a.stimulation=1;
    return false;
}
}

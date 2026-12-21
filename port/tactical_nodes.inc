namespace tactics {
using LTFLOAT=float;
using uint32=unsigned;
struct LTVector {
    float x,y,z;
    LTVector(Point p):x(p.x),y(p.y),z(p.z){}
    LTVector():x(0),y(0),z(0){}
    operator Point()const{return {x,y,z};}
    LTVector operator-(LTVector b)const{return Point{x-b.x,y-b.y,z-b.z};}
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
    LTVector m_vPos,m_vForward;
    unsigned id=0,object=0;
    unsigned char modes=0;
    Rule cover,vantage;
    float timeout=0,intervals[6]{};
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
#undef m_fVantageFovDp
#undef m_fCoverFovDp
#undef m_fVantageThreatRadiusSqr
#undef m_fCoverThreatRadiusSqr
#undef VEC_DISTSQR
#undef _ASSERT
#undef LTNULL
std::vector<CAINode> nodes;
Random random;
bool read(FILE* f,const Header& h){
    CAINode n;
    if(!fread(&n.modes,1,1,f) || n.modes>31)return false;
    if(!n.modes)return true;
    n.id=nodes.size();n.object=objects.size();
    n.m_vPos=h.pos;n.m_vForward=Point{sinf(h.yaw),0,cosf(h.yaw)};
    if(!n.cover.read(f)||!n.vantage.read(f)||!fread(&n.timeout,4,1,f)||
       !(n.timeout>=0 && n.timeout<=86400)||!fread(n.intervals,4,6,f)||!readText(f,n.expire))return false;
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
    t.coverTime=n->intervals[0]+random.range(0.f,n->intervals[1]);
    t.openTime=n->intervals[2]+random.range(0.f,n->intervals[3]);
    t.timer=vantage?n->intervals[4]+random.range(0.f,n->intervals[5]):t.coverTime;
    t.health=a.hp;
    a.patrol.interrupt();a.goal=a.pos;a.path.clear();a.investigate=0;
    a.turn={};a.doorState=0;
    return true;
}
}
namespace tactics {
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
    const auto& rule=t.vantage?n.vantage:n.cover;
    if(t.health!=a.hp){
        t.health=a.hp;
        if(!rule.damage.empty())return leave(rule.damage);
    }
    int status=t.vantage?int(n.GetVantageStatus(a.pos,player)):int(n.GetCoverStatus(a.pos,player));
    if(status==eCoverStatusThreatInsideRadius && !rule.close.empty())return leave(rule.close);
    if(!t.vantage && status!=eCoverStatusOk)return leave("reevaluate");
    t.elapsed+=dt;t.timer-=dt;
    if(t.vantage){
        if(t.timer<0)return leave("reevaluate");
    }else{
        if(t.elapsed>n.timeout && !n.expire.empty())return leave(n.expire);
        if(t.timer<0){
            t.open=!t.open;t.timer=t.open?t.openTime:t.coverTime;
            a.visionCheck=0;
        }
        t.duck=!t.open && (n.modes&3);
        if(!(n.modes&3)){
            // Corner nodes use their right vector for a one-way step.
            // Two-way cover permits a step toward either side.
            float dx=n.m_vForward.z,dz=-n.m_vForward.x;
            float side=(n.modes&8) && (player.x-n.m_vPos.x)*dx+(player.z-n.m_vPos.z)*dz<0?-1:1;
            float offset=t.open?side*48.f:0;
            float x=n.m_vPos.x+dx*offset-a.pos.x,z=n.m_vPos.z+dz*offset-a.pos.z;
            float d=hypotf(x,z);
            if(d>1){
                float scale=std::min(1.f,160*dt/d);
                float body[]={a.pos.x,a.pos.y,a.pos.z};
                world->move(body,x*scale,z*scale);
                a.pos=a.goal={body[0],body[1],body[2]};
                a.visionCheck=0;
                return true;
            }
        }
        if(!t.open)return true;
    }
    if(!a.seesPlayer){
        a.yaw=atan2f(a.lastSeen.x-a.pos.x,a.lastSeen.z-a.pos.z);
        return true;
    }
    a.stimulation=1;
    return false;
}
}

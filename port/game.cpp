#include "game.hpp"
#include "trigger.hpp"
#include "replication.hpp"
#include "navigation.hpp"
#include "weapon.hpp"
#include <deque>
#include <cstring>
#include <cctype>
#include <utility>
namespace {
using namespace mission;
using std::string;
struct Header {
    char name[48],type[40];
    Point pos;
    float yaw;
    unsigned required,count;
};
static_assert(sizeof(Header)==112);
struct Object {
    Header h;
    std::vector<string> cmds;
    unsigned hits=0;
    TriggerCounter trigger;
    Point dims{};
    unsigned flags=0;
    bool inside=false,playing=false,removed=false;
};
std::vector<Object> objects;
std::deque<std::pair<string,string>> queue;
float *cam;
walk::Collision *world;
string target;
Gun guns[2];
string lower(string v){
    for(char& c:v)c=char(tolower((unsigned char)c));
    return v;
}
bool starts(const string& a,const char* b){return a.compare(0,strlen(b),b)==0;}
Object* findObj(const string& name){
    for(auto& o:objects)if(name==o.h.name)return &o;
    return nullptr;
}
void fireObject(Object& o){
    if(o.flags&1)return;
    ++o.hits;
    if(!strcmp(o.h.type,"Trigger") || !strcmp(o.h.type,"ExitTrigger")){
        if(!o.trigger.activate(o.h.required))return;
    }else if(o.hits<std::max(1u,o.h.required))return;
    if(s.scene>4 && !strcmp(o.h.type,"ExitTrigger"))s.exit=true;
    if(s.scene<=4 && starts(o.h.name,"rescue"))++s.rescues;
    for(auto& cmd:o.cmds)script::run(cmd.c_str());
}
void activate(const string& name){
    for(auto& o:objects)if(name==o.h.name && strcmp(o.h.type,"DoorClosed"))fireObject(o);
}
void place(Point p,float yaw){
    cam[0]=p.x;cam[1]=p.y;cam[2]=p.z;cam[3]=yaw;
    world->body={};s.grounded=world->spawn(cam);
}
Actor* actor(const string& n){
    for(auto it=s.actors.rbegin();it!=s.actors.rend();++it)if(it->name==n && it->hp)return &*it;
    return nullptr;
}
void add(const string& name,Point p,int model,bool sniper=false){
    if(s.actors.size()>=128)return;
    s.actors.push_back({name,p,p,model,model==3?2:1,sniper?8.f:1.f,0,sniper,{}});
    s.actors.back().burst.random.seed=unsigned(s.actors.size())*7919u;
    s.actors.back().aimSeed=unsigned(s.actors.size())*2654435761u;
}
void populate(const string& name,int model){
    if(auto o=findObj(name))add(name,o->h.pos,model);
}
void route(Actor& a,string list){
    a.path.clear();
    list=list.substr(0,list.find(' '));
    while(!list.empty()){
        auto end=list.find(',');
        if(auto node=findObj(list.substr(0,end))){
            auto dest=node->h.pos;
            // AINodes along Munroe's route mark the sidewalk, not the
            // model centre. stand() returns ground +45, the walking pose of
            // UNITYCOUNCIL_ACTION extends 53 units below its origin.
            if(a.model==1){
                float y=dest.y+45;
                if(world->stand(dest.x,dest.z,y))dest.y=y+8;
            }
            a.path.push_back(dest);
        }
        if(end==string::npos)break;
        list.erase(0,end+1);
    }
    std::reverse(a.path.begin(),a.path.end());
    a.goal=a.pos;
}
enum CinemaFlags : unsigned { StartOn=8, CanSkip=16, OneTimeOnly=32, CreateCamera=64 };
void cinemaMessage(Object& o,const string& msg){
    if(o.removed)return;
    if(msg=="on"){o.playing=true;return;}
    if(!o.playing || (msg!="off" && !(msg=="skip" && (o.flags&CanSkip))))return;
    o.playing=false;
    o.removed=o.flags&OneTimeOnly;
    for(auto& cmd:o.cmds)script::run(cmd.c_str());
}
Object* currentCinema(){
    for(auto& o:objects)if(o.playing && (o.flags&CanSkip) && !o.cmds.empty())return &o;
    return nullptr;
}
void dispatch(const string& n,const string& m){
    bool close=false;
    if(s.scene>4 && m=="trigger"){
        for(auto& o:objects)if((o.flags&2) && n==o.h.name && !strcmp(o.h.type,"DoorClosed")){
            for(auto& d:world->doors)if(n==d.data.name && d.open)close=true;
        }
    }
    world->message(n.c_str(),close?"triggerclose":m.c_str(),{cam[0],cam[1],cam[2]});
    if(s.scene>4 && (m=="on" || m=="off" || m=="skip")){
        for(auto& o:objects)if(n==o.h.name && !strcmp(o.h.type,"CinematicTrigger"))cinemaMessage(o,m);
    }
    if(n=="player"){
        if(m=="objective removeall")script::objective("removeall",0);
        char action[24]; int id;
        if(sscanf(m.c_str(),"objective %23s %d",action,&id)==2)script::objective(action,id);
        if(starts(m,"missionfailed"))s.failed=true;
        // A PC camera can start in a disconnected staging room. Its own
        // script names the TeleportPoint where player control resumes.
        if(s.scene>4 && starts(m,"teleport ")){
            auto point=findObj(m.substr(9));
            if(point && !strcmp(point->h.type,"TeleportPoint")){
                auto p=point->h.pos;
                float position[]={p.x,p.y,p.z};
                bool floor=world->spawn(position);
                if(floor || world->clearColumn(p.x,p.z,p.y)){
                    std::copy(position,position+3,cam);
                    cam[3]=point->h.yaw;
                    world->body={};
                    world->body.airborne=!floor;
                    s.grounded=floor;
                }
            }
        }
        // Skip cutscene staging moves after control has been handed to Cate.
        if(starts(m,"teleport ") && !s.phase && !s.time && (s.scene==1 || s.scene==2 || s.scene==3))
            if(auto o=findObj(m.substr(9)))place(o->h.pos,o->h.yaw);
    }else if(s.scene>4 && (m=="trigger" || m=="lock" || m=="unlock")){
        for(auto& o:objects)if(n==o.h.name){
            if(m=="lock")o.flags|=1;
            else if(m=="unlock")o.flags&=~1u;
            else if(!strcmp(o.h.type,"Trigger") || !strcmp(o.h.type,"ExitTrigger") || !strcmp(o.h.type,"Switch"))fireObject(o);
        }
    }else if(n=="exit" && m=="trigger")s.exit=true;
    else if(m=="trigger" || (s.scene<=4 && m=="on" && n=="cinema8")){
        auto o=findObj(n);
        if(o && (!strcmp(o->h.type,"Trigger") || n=="cinema8"))activate(n);
    }else if(s.scene<=4 && starts(n,"spawn") && m=="default"){
        auto o=findObj(n);
        if(o && !o->cmds.empty()){
            char name[48];
            if(n=="spawn24")activate("shutter3");
            if(n=="spawn25")activate("shutter4");
            if(n=="spawn26")activate("shutter5");
            if(sscanf(o->cmds.front().c_str(),"%*s Name %47[^; ]",name)==1)add(lower(name),o->h.pos,0,true);
        }
    }else if(s.scene<=4 && starts(m,"teleport ")){
        auto o=findObj(m.substr(9));
        if(o && (starts(n,"cleaner") || starts(n,"senemy") || starts(n,"hostage") || starts(n,"charge")))
            add(n,o->h.pos,starts(n,"hostage")?6:3);
    }else if(auto a=actor(n)){
        auto dest=m.find("dest=");
        if(dest!=string::npos)route(*a,m.substr(dest+5));
        if(starts(m,"goto pts="))route(*a,m.substr(9));
        if(starts(m,"target "))a->target=m.substr(7);
        if(m=="remove")a->hp=0;
    }
}
void drain(){
    unsigned budget=512;
    while(!queue.empty() && budget--){
        auto msg=std::move(queue.front());queue.pop_front();
        dispatch(msg.first,msg.second);
    }
    if(!queue.empty()){queue.clear();s.failed=true;}
}
void phase(int next){
    s.time=0;s.phase=next;target.clear();
    if(s.scene==1){
        switch(next){
        case 0:
            populate("diplomat1",1);
            for(char i='1';i<='5';i++)populate(string("bystander")+i,i=='2'?6:i=='4'?7:2);
            activate("cinema2");script::run("msg vwindow1 trigger");
            break;
        case 1:activate("first");break;
        case 2:
            if(auto a=actor("diplomat1"))a->hp=0;
            populate("diplomat2",1);

            script::run("msg diplomat2 (goto pts=path17,path9,path7,path8 move=walk)");
            activate("third");activate("third1");break;
        case 3:activate("trigger8");target="trigger3";break;
        case 4:
            activate("trigger3");populate("diplomat3",1);

            activate("fourth0");
            script::run("delay 6 (msg fourth trigger);delay 12 (msg fourth trigger)");
            break;
        case 5:activate("cinema3");target="end";break;
        }
    }else if(s.scene==2){
        if(!next){activate("clean1");target="c2trigger";}
        else {activate("c2trigger");activate("camera2");}
    }else if(s.scene==3){
        if(!next){
            for(auto& o:objects)if(strstr(o.h.name,"thug") && starts(o.h.type,"AI_BAD"))add(o.h.name,o.h.pos,3);
            activate("cinema1");target="toolate";
        }else {activate("toolate");target="leave";}
    }else if(!next){
        for(auto& o:objects)if(starts(o.h.type,"AI_BAD"))add(o.h.name,o.h.pos,3);
        activate("cinema1");target="foundruinstrigger";
    }else {activate("foundruinstrigger");target="trigger0";}
    drain();
}
void interact(bool use){
    s.marked=false;s.hint="";
    if(s.scene>4){
        Object* closest=nullptr;
        float best=96;
        for(auto& o:objects){
            Point p=o.h.pos;
            if(!strcmp(o.h.type,"Switch")){
                float d=distance(eye(),p);
                if(d<best && world->visible(eye(),p)){best=d;closest=&o;}
            }
            if(!(o.flags&2) || (strcmp(o.h.type,"Trigger") && strcmp(o.h.type,"ExitTrigger")))continue;
            bool touch=fabsf(cam[0]-p.x)<=o.dims.x+12 && fabsf(cam[1]-p.y)<=o.dims.y+41 &&
                       fabsf(cam[2]-p.z)<=o.dims.z+12;
            if(touch && !o.inside)fireObject(o);
            o.inside=touch;
        }
        if(closest){
            s.hint=closest->flags&1?"Locked":"X  Use";
            if(use)fireObject(*closest);
        }
        drain();
        return;
    }
    if(s.scene==2 && s.phase==1){
        float best=1e9;
        for(auto& o:objects)if(!strcmp(o.h.type,"Switch") && starts(o.h.name,"charge") && !o.hits){
            float d=distance(eye(),o.h.pos);
            if(d<best){best=d;target=o.h.name;}
        }
        if(best==1e9){
            target.clear();
            for(auto& a:s.actors)if(a.hp && starts(a.name,"senemy") && distance(eye(),a.pos)<best){
                best=distance(eye(),a.pos);s.mark=a.pos;s.marked=true;
            }
        }
    }
    if(s.scene==3 && s.phase==1){
        // conv6 reply 9016 targets leave, a dialogue branch outside the playable BSP.
        s.hint="X  Head directly to the coast";
        if(use){activate("leave");drain();}
        return;
    }
    auto o=target.empty()?nullptr:findObj(target);
    if(!o || (s.scene==1 && s.phase==3 && !script::has(5010)))return;
    s.mark=o->h.pos;s.marked=true;
    bool charge=starts(target,"charge");
    if(distance(eye(),s.mark)>(charge?130:210))return;
    if(charge && !world->visible(eye(),s.mark))return;
    s.hint=charge?"X  DISARM":"X  CONTINUE";
    if(!use)return;
    if(charge){activate(target);++s.disarmed;}
    else if(target=="end" || target=="leave" || target=="trigger0"){
        activate(target);target.clear();
    }else phase(s.phase+1);
    drain();
    if(script::done(5014))s.exit=true;
}
void shoot(float pitch){
    auto& gun=guns[s.gun];
    Point p=eye(),dir=trajectory(gun,cam[3],pitch,s.spread);
    if(s.scene==2 && !s.phase){
        for(auto& door:world->doors)if(!strcmp(door.data.name,"hinge")){
            auto b=door.data.box;
            Point lock={(b.lo.x+b.hi.x)/2,(b.lo.y+b.hi.y)/2,(b.lo.z+b.hi.z)/2};
            float x=lock.x-p.x,y=lock.y-p.y,z=lock.z-p.z;
            float t=x*dir.x+y*dir.y+z*dir.z;
            if(t>0 && t<1000 && x*x+y*y+z*z-t*t<24*24){
                activate("lock1");
                return;
            }
        }
    }
    float best=gun.range;
    client::publish(s.actors);
    const client::Entity* candidate=nullptr;
    for(auto& a:client::entities())if(a.hp){
        for(int y:{-21,0,23}){
            Point q={a.pos.x,a.pos.y+y,a.pos.z};
            float x=q.x-p.x,h=q.y-p.y,z=q.z-p.z;
            float t=x*dir.x+h*dir.y+z*dir.z;
            if(t<=0 || t>=best || x*x+h*h+z*z-t*t>18*18)continue;
            if(world->visible(p,q)){candidate=&a;best=t;}
        }
    }
    auto hit=client::resolve(s.actors,candidate);
    if(!hit)return;
    hit->hp=std::max(0,hit->hp-(s.gun?2:1));
    if(hit->hp)return;
    if(hit->hostile())++s.kills;
    if(auto o=findObj(hit->name))for(auto& cmd:o->cmds)script::run(cmd.c_str());
    if(!hit->hostile())s.failed=true;
}
// Adapt the PC state to our local path and weapon services. The original
// constructor sets IgnoreVisibility for this scripted assassination.
struct Follow {
    Actor& a;
    float dt;
    bool IsSet()const{return !IsDone();}
    bool IsDone()const{return a.path.empty() && distance(a.pos,a.goal)<1;}
    void Update(){
        float d=distance(a.pos,a.goal);
        if(d<1 && !a.path.empty()){a.goal=a.path.back();a.path.pop_back();d=distance(a.pos,a.goal);}
        if(d<1)return;
        float horizontal=hypotf(a.goal.x-a.pos.x,a.goal.z-a.pos.z);
        if(horizontal<.01f){a.pos.y=a.goal.y;return;}
        a.yaw=atan2f(a.goal.x-a.pos.x,a.goal.z-a.pos.z);
        Point next=advanceHuman(a.pos,a.goal,dt,a.assassin,false);
        float fraction=std::min(1.f,hypotf(next.x-a.pos.x,next.z-a.pos.z)/horizontal);
        next.y=a.pos.y+(a.goal.y-a.pos.y)*fraction;
        if(!world->blocked(next))a.pos=next;
    }
};
struct Shot {
    Actor& a;
    Actor* victim;
    float dt;
    bool IsReloading()const{return a.burst.reload>0;}
    bool NeedsReload()const{return !a.burst.rounds;}
    void Reload(){a.burst.reload=1.5f;}
    void Update(){
        if(IsReloading()){
            if((a.burst.reload-=dt)<=0)a.burst.rounds=10;
            return;
        }
        if((a.timer-=dt)<=0 && victim){
            --a.burst.rounds;
            victim->hp=0;
            activate("failure");
        }
    }
};
struct LocalState {
    Follow* m_pStrategyFollowPath;
    Shot* m_pStrategyShoot;
    bool m_bIgnoreVisibility=true;
    Actor& owner(){return m_pStrategyFollowPath->a;}
    LocalState* GetAI(){return this;}
    LocalState* GetTarget(){return this;}
    bool HasTarget(){return m_pStrategyShoot->victim!=nullptr;}
    bool IsVisibleFromWeapon(){return world->visible(owner().pos,m_pStrategyShoot->victim->pos);}
    void ChangeState(const char*){owner().target.clear();}
    void Update(){
        m_pStrategyShoot->victim=actor(owner().target);
    }
    void FaceTarget(){
        auto t=m_pStrategyShoot->victim->pos;
        owner().yaw=atan2f(t.x-owner().pos.x,t.z-owner().pos.z);
    }
};
struct CAIHumanStateAssassinate:LocalState {
    using super=LocalState;
    void Update();
};
#include "assassinate.inc"

// Adapt the SeeEnemy parameters in ATTRIBUTES/AIBUTES.TXT to AISense.cpp.
using LTFLOAT=float;
using std::min;
template<class T>T Min(T a,T b){return std::min(a,b);}
template<class T>T Max(T a,T b){return std::max(a,b);}
struct CAISense {
    float& m_fStimulation;
    struct Range {float GetMin(){return .5f;}float GetMax(){return 1.f;}} m_rngStimulationThreshhold;
    static constexpr float m_fStimulationIncreaseRateAlert=2.5f,m_fStimulationIncreaseRateUnalert=.8f;
    static constexpr float m_fStimulationDecreaseRateAlert=.125f,m_fStimulationDecreaseRateUnalert=.5f;
    bool m_bStimulationFull=false,m_bStimulationPartial=false,m_bIncreasedStimulation=false;
    CAISense *m_pAI=this;
    explicit CAISense(float& value):m_fStimulation(value){}
    CAISense* GetAI(){return this;}
    CAISense* GetSenseMgr(){return this;}
    bool IsAlert(){return m_fStimulation>=.5f;}
    float GetAwareness(){return .5f;}
    void IncreaseStimulation(float,float);
    void DecreaseStimulation(float,float);
};
#define _ASSERT(x) ((void)0)
#define LTTRUE true
#include "sense.inc"
#undef LTTRUE
#undef _ASSERT

void think(Actor& a,float dt){
    Follow path{a,dt};
    if(a.assassin){
        Shot shot{a,nullptr,dt};
        CAIHumanStateAssassinate state{{&path,&shot}};
        state.Update();
        return;
    }
    if(path.IsSet()){path.Update();return;}
    if(!a.hostile())return;
    Point p=eye();
    Point muzzle=a.pos;muzzle.y+=23;
    bool sample=(a.visionCheck-=dt)<=0;
    if(sample){
        a.seesPlayer=distance(muzzle,p)<980 && world->visible(muzzle,p);
        a.visionCheck=.15f;
    }
    CAISense sense(a.stimulation);
    a.burst.cooldown=std::max(0.f,a.burst.cooldown-dt);
    a.burst.reload=std::max(0.f,a.burst.reload-dt);
    a.burst.animation=std::max(0.f,a.burst.animation-dt);
    if(!a.seesPlayer){
        sense.DecreaseStimulation(dt,1);
        if(a.search>0){
            a.search-=dt;
            // Pursue the last visible location, never the hidden player's current position.
            if(!a.searchPlanned){
                ++s.searches;
                if(navigation::route(a.pos,a.lastSeen,a.pursuit))++s.routes;
                std::reverse(a.pursuit.begin(),a.pursuit.end());
                a.searchPlanned=true;
            }
            while(!a.pursuit.empty()){
                auto& cmd=a.pursuit.back();
                if(cmd.type==navigation::Step::Move){
                    if(hypotf(cmd.point.x-a.pos.x,cmd.point.z-a.pos.z)>=6)break;
                }else if(cmd.type==navigation::Step::Face){
                    a.yaw=atan2f(cmd.point.x,cmd.point.z);
                }else{
                    bool waiting=false;
                    for(int id:cmd.doors)if(id>=0 && unsigned(id)<world->doors.size()){
                        auto& door=world->doors[id];
                        if(door.data.locked || door.range(a.pos)>100){a.search=0;return;}
                        if(cmd.type==navigation::Step::Open && !door.open && door.data.interactive)
                            world->request(door,true,a.pos);
                        waiting|=!door.open || !door.notified;
                    }
                    if(waiting)return;
                }
                a.pursuit.pop_back();
            }
            auto to=a.pursuit.empty()?a.lastSeen:a.pursuit.back().point;
            if(hypotf(to.x-a.pos.x,to.z-a.pos.z)>(a.pursuit.size()>1?5:48)){
                a.yaw=atan2f(to.x-a.pos.x,to.z-a.pos.z);
                auto next=advanceHuman(a.pos,to,dt,false,false);
                float y=a.pos.y;
                if(world->stand(next.x,next.z,y)){
                    a.pos=a.goal={next.x,y,next.z};
                }
            }
        }
        return;
    }
    sense.IncreaseStimulation(dt,1);
    if(!sense.IsAlert())return;
    if(sample || a.search<=0){a.lastSeen=p;a.search=3;a.searchPlanned=false;}
    a.yaw=atan2f(a.lastSeen.x-a.pos.x,a.lastSeen.z-a.pos.z);
    Point impact{};
    if((a.timer-=dt)<=0 && sense.m_bStimulationFull && world->visible(muzzle,p) && attack(a,p,dt,impact)){
        if(hypotf(impact.x-p.x,impact.z-p.z)<18 && impact.y<p.y+16 && world->visible(muzzle,impact)){
            s.health=std::max(0,s.health-7);s.hurt=.25f;
            if(!s.health)s.failed=true;
        }
    }
}
}
namespace script {
void receive(const char* n,const char* m){if(queue.size()<512)queue.emplace_back(lower(n),lower(m));}
}
namespace mission {
Session s;
bool inCinema(){return s.scene>4 && currentCinema();}
Point eye(){return {cam[0],cam[1]+25,cam[2]};}
float distance(Point a,Point b){
    float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
    return sqrtf(x*x+y*y+z*z);
}
bool begin(FILE* f,int scene,walk::Collision& map,float* camera,script::Entry entry){
    cam=camera;world=&map;objects.clear();queue.clear();script::reset(entry);resetShots();
    client::reset();
    s={};s.scene=scene;s.sinceShot=10;s.health=100;s.gun=1;s.hint="";
    char magic[4];
    if(!fread(magic,4,1,f)||(memcmp(magic,"EVT2",4) && memcmp(magic,"EVT3",4) && memcmp(magic,"EVT4",4) && memcmp(magic,"EVT5",4))||!fread(guns,sizeof(guns),1,f))return false;
    for(int i=0;i<2;++i){
        auto& g=guns[i];
        if(g.nMinPerturb<0 || g.nMinPerturb>g.nMaxPerturb || g.nMaxPerturb>1000 ||
           g.clip<1 || g.clip>100 || g.range<1 || g.delay<=0 || !(g.decay>0 && g.decay<5) ||
           !(g.recoil>=0 && g.recoil<90))return false;
        s.ammo[i]=s.capacity[i]=g.clip;
        s.reserve[i]=g.clip*4;
    }
    s.grounded=map.spawn(cam);
    Header h;
    while(size_t bytes=fread(&h,1,sizeof(h),f)){
        if(bytes!=sizeof(h) || h.name[47] || h.type[39] || h.count>64 || objects.size()>=4096)return false;
        Object o{h,{}};
        if(magic[3]>='3' && !fread(&o.trigger.m_nNumActivations,4,1,f))return false;
        if(magic[3]>='4'){
            if(!fread(&o.dims,12,1,f) || !fread(&o.flags,4,1,f) || o.flags>((magic[3]=='5' && !strcmp(h.type,"CinematicTrigger"))?127u:7u))return false;
            for(float d:{o.dims.x,o.dims.y,o.dims.z})if(!(d>=0 && d<100000))return false;
        }
        for(unsigned i=0;i<h.count;i++){
            unsigned short len;
            if(!fread(&len,2,1,f)||len>2048)return false;
            string cmd(len,' ');
            if(fread(cmd.data(),1,len,f)!=len)return false;
            o.cmds.push_back(cmd);
        }
        objects.push_back(std::move(o));
    }
    if(ferror(f))return false;
    if(scene>4){
        if(magic[3]<'4')return false;
        if(!s.grounded){
            if(!map.clearColumn(cam[0],cam[2],cam[1]))return false;
            map.body.airborne=true;
        }
        // MissionMgr::aObjectiveIds feeds FolderObjectives. In-game goals come from script messages.
        bool started=false;
        for(auto& o:objects){
            if(!strcmp(o.h.type,"GameStartPoint") && !started){
                started=true;
                for(auto& cmd:o.cmds)script::run(cmd.c_str());
            }
            string type=o.h.type;
            if(type=="CinematicTrigger" && (o.flags&StartOn))cinemaMessage(o,"on");
            if(!(o.flags&4) && starts(type,"AI_BAD_") &&
               (type.find("Guard")!=string::npos || type.find("Agent")!=string::npos ||
                type=="AI_BAD_Cosmonaut" || type=="AI_BAD_Paratrooper"))add(o.h.name,o.h.pos,3);
        }
        drain();
        s.goal=script::first();
        return true;
    }
    if(!findObj(scene==4?"clean":"clean1"))return false;
    phase(0);
    if(!s.grounded)s.failed=true;
    return true;
}
int frame(float dt,float pitch,bool fire,bool reload,bool swap,bool use){
    if(s.failed || s.exit)return -1;
    if(s.scene>4){
        if(auto movie=currentCinema()){
            s.hint="X  Skip sequence";
            if(use){
                cinemaMessage(*movie,"skip");
                drain();
                s.hint="";
                s.goal=script::first();
            }
            return -1;
        }
    }
    s.time+=dt;s.sinceShot+=dt;s.cooldown-=dt;s.hurt-=dt;
    script::update(dt);drain();
    if(s.failed || s.exit)return -1;
    s.recoil=std::max(0.f,s.recoil-s.decay*dt);
    int sound=-1;
    if(s.reload>0 && (s.reload-=dt)<=0){
        int count=std::min(s.reserve[s.gun],guns[s.gun].clip-s.ammo[s.gun]);
        s.ammo[s.gun]+=count;s.reserve[s.gun]-=count;
    }
    if(swap){s.sinceShot=10;s.gun^=1;s.reload=0;s.cooldown=.35f;}
    if(reload && s.reserve[s.gun] && s.reload<=0 && s.ammo[s.gun]<guns[s.gun].clip)s.reload=1.55f;
    if(fire && s.cooldown<=0 && s.reload<=0 && s.ammo[s.gun]){
        --s.ammo[s.gun];s.cooldown=guns[s.gun].delay*.001f;
        s.sinceShot=0;sound=s.gun;shoot(pitch);drain();
        s.recoil=guns[s.gun].recoil*.01745329f;
        s.decay=s.recoil/guns[s.gun].decay;
    }
    bool defending=false;
    for(auto& a:s.actors)if(a.hp){think(a,dt);defending|=a.assassin;}
    drain();
    if(s.scene==1 && !defending){
        if((s.phase==0 && s.time>5) || (s.phase==1 && s.time>13) ||
           (s.phase==2 && s.time>19) || (s.phase==4 && s.time>13))phase(s.phase+1);
    }
    Point player{cam[0],cam[1],cam[2]};
    if(s.scene==1){
        auto t=findObj("trigger11");
        if(t && !t->hits && distance(t->h.pos,player)<80){activate("trigger11");drain();}
    }
    for(auto& d:world->doors){
        float oldHeight=d.offset.y;
        bool riding=d.data.solid && d.data.slide.y && d.range(player)<1 &&
                    fabsf(player.y-45-d.data.box.hi.y-oldHeight)<1;
        if(riding){
            auto previous=d;
            Point above=player;above.y+=fabsf(d.data.slide.y)+100;
            d.update(dt,above);
            float next=player.y+d.offset.y-oldHeight;
            if(world->clearColumn(player.x,player.z,next))cam[1]=player.y=next;
            else d=previous;
        }else d.update(dt,player);
        if(d.openedEvent())activate(d.data.name);
        if(s.scene>4 && d.closedEvent()){
            for(auto& o:objects)if(!strcmp(o.h.type,"DoorClosed") && !strcmp(o.h.name,d.data.name))fireObject(o);
        }
    }
    drain();
    interact(use);
    if(!s.exit && !*s.hint){
        if(auto d=world->nearDoor(player)){
            s.hint=d->data.locked?"Locked":d->open?"X  Close":"X  Open";
            if(use)world->request(*d,!d->open,player);
        }
    }
    if(s.exit || s.failed){s.hint="";s.marked=false;}
    if(s.scene>4){s.goal=script::first();return sound;}
    s.goal=0;
    for(int id:{5010,5006,5001,5011,5005,5012,5013,5014})if(script::has(id)){s.goal=id;break;}
    return sound;
}
}

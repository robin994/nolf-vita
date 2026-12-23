#include "game.hpp"
#include "ai_doors.hpp"
#include "checkpoint.hpp"
#include "trigger.hpp"
#include "replication.hpp"
#include "navigation.hpp"
#include "weapon.hpp"
#include <deque>
#include <climits>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <utility>
#include <map>
namespace mission {
#include "rotation.inc"
SecurityCamera::Detection SecurityCamera::scan(bool visible){
    #include "scanner.inc"
}
}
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
struct ReplyVoice {
    unsigned id=0;
    float duration=0;
    string text;
};
struct Choice {
    string label,command;
    ReplyVoice voices[2];
};
struct Line {
    unsigned id;
    float delay,duration;
    string text,start;
    std::vector<Choice> choices;
};
bool readText(FILE* f,string& value){
    unsigned short len;
    if(!fread(&len,2,1,f)||len>2048)return false;
    value.resize(len);
    return fread(value.data(),1,len,f)==len;
}
#include "keyframer.inc"
struct TrackKey {Point delta;float duration;string command;};
struct Object {

    Header h;
    std::vector<string> cmds;
    std::vector<Line> lines;
    std::vector<TrackKey> keys;
    walk::Leaf* targetModel=nullptr;
    unsigned intelBit=0;
    bool photoOnly=false,visibleIntel=false;
    float photoRadius=12;
    unsigned segment=0;
    float elapsed=0;
    bool running=false,hit=false;
    string done;
    string activation[2];
    bool activated=false;
    Vision vision;
    BodySense bodySense;
    Hearing hearing;
    string useObject;
    bool playerUsable=false;
    string patrol,offCommand;
    int track=-1;
    unsigned char preserve=0;
    unsigned cursor=0;
    int selected=-1;
    unsigned replyIndex=0,voiceSerial=0;
    float remaining=0;
    bool speaking=false;
    unsigned hits=0;
    unsigned tool=0,deviceBit=0;
    bool disabled=false,space=false,removeOnUnlock=true;
    float decipher=0;
    float pickMin=1,pickMax=1,picked=0;
    TriggerCounter trigger;
    TriggerClock clock;
    Point dims{};
    unsigned flags=0;
    bool inside=false,playing=false,removed=false;
};
std::vector<Object> objects;
std::vector<keyframe::Track> tracks;
std::map<string,script::EventCounter> counters;
std::deque<std::pair<string,string>> queue;
float *cam;
walk::Collision *world;
string target;
Gun guns[5];
Random lockRandom,triggerRandom;
float triggerTime;
std::vector<size_t> scheduled;
string lower(string v){
    for(char& c:v)c=char(tolower((unsigned char)c));
    return v;
}
bool starts(const string& a,const char* b){return a.compare(0,strlen(b),b)==0;}
Object* findObj(const string& name){
    for(auto& o:objects)if(name==o.h.name)return &o;
    return nullptr;
}
void fireObject(Object& o,bool delivery=false){
    if(!delivery && o.clock.m_fSendDelay>0){
        if(!o.removed)o.clock.request(triggerTime,o.flags&1);
        return;
    }
    if((!delivery && (o.flags&1)) || o.removed || (o.hits && !strcmp(o.h.type,"Alarm")))return;
    if(s.scene==52 && !strcmp(o.h.type,"Switch") && starts(o.h.name,"charge")){
        // A disarmed charge cannot count as a second device.
        if(o.hits)return;
        ++s.charges;
    }
    ++o.hits;
    if(!o.offCommand.empty() && o.hits%2==0){
        script::run(o.offCommand.c_str());return;
    }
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
    s.actors.push_back({name,p,p,model,(model==3 || model==21)?2:1,sniper?8.f:1.f,0,sniper,{}});
    s.actors.back().burst.random.seed=unsigned(s.actors.size())*7919u;
    s.actors.back().aimSeed=unsigned(s.actors.size())*2654435761u;
}
void populate(const string& name,int model){
    if(auto o=findObj(name))add(name,o->h.pos,model);
}
void patrolCommand(Actor& a,const string& cmd){
    Patrol p;
    p.random.seed=a.aimSeed;
    size_t i=cmd.find(' ');
    while(i!=string::npos){
        i=cmd.find_first_not_of(" \t",i);
        if(i==string::npos)break;
        size_t eq=cmd.find('=',i);
        if(eq==string::npos)break;
        auto key=cmd.substr(i,eq-i);
        size_t start=cmd.find_first_not_of(" \t",eq+1);
        if(start==string::npos)break;
        i=cmd.find_first_of(" \t",start);
        auto value=cmd.substr(start,i-start);
        bool enabled=value=="true" || value=="1" || value=="yes";
        if(key=="face")p.m_bFace=enabled;
        if(key=="circle")p.m_bCircle=enabled;
        if(key=="loop")p.m_bLoop=enabled;
        if(key=="pts"){
            size_t pos=0;
            while(pos<value.size() && p.nodes.size()<12){
                auto end=value.find(',',pos);
                auto node=findObj(value.substr(pos,end-pos));
                if(node && !strcmp(node->h.type,"AINode"))p.nodes.push_back({node->h.pos,node->h.yaw});
                if(end==string::npos)break;
                pos=end+1;
            }
        }
    }
    // DAT actors can be suspended over their floor. Resolve the initial
    // vertical drop before requesting a route, without changing x or z.
    if(a.patrol.nodes.empty() && p.nodes.size()>=2){
        for(int drop=0;drop<=128;drop+=8){
            float height=a.pos.y-drop;
            if(world->stand(a.pos.x,a.pos.z,height)){a.pos.y=height;break;}
        }
    }
    a.path.clear();a.goal=a.pos;
    a.patrol=std::move(p);
}
void route(Actor& a,string list){
    a.patrol={};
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
    if(msg=="on"){
        if(!o.playing){
            o.playing=true;o.cursor=0;o.speaking=false;o.selected=-1;
            o.remaining=o.lines.empty()?0:o.lines[0].delay;
        }
        return;
    }
    if(!o.playing || (msg!="off" && !(msg=="skip" && (o.flags&CanSkip))))return;
    if(o.speaking && o.voiceSerial==s.voiceSerial){
        s.voice=0;s.subtitle.clear();++s.voiceSerial;
    }
    if(o.speaking && o.selected<0 && !o.lines[o.cursor].choices.empty())s.choices.clear();
    o.playing=false;
    o.removed=o.flags&OneTimeOnly;
    for(auto& cmd:o.cmds)script::run(cmd.c_str());
}
void advanceReply(Object& o){
    auto& choice=o.lines[o.cursor].choices[o.selected];
    // CinematicTrigger plays the decision, then any spoken answer, before
    // delivering RepliesTriggerMsg. Silent menus dispatch immediately.
    while(o.replyIndex<2){
        auto& voice=choice.voices[o.replyIndex++];
        if(!voice.id)continue;
        o.remaining=voice.duration;
        s.voice=voice.id;s.subtitle=voice.text;o.voiceSerial=++s.voiceSerial;
        return;
    }
    script::run(choice.command.c_str());
    cinemaMessage(o,"off");
}
void dialogueTick(float dt){
    for(auto& o:objects){
        if(!o.playing || o.lines.empty())continue;
        if(o.speaking && o.selected<0 && !o.lines[o.cursor].choices.empty())continue;
        if((o.remaining-=dt)>0)continue;
        if(o.selected>=0){advanceReply(o);continue;}
        if(o.speaking){
            if(s.voiceSerial==o.voiceSerial){s.voice=0;s.subtitle.clear();++s.voiceSerial;}
            o.speaking=false;
            if(++o.cursor==o.lines.size()){
                if(!o.done.empty())script::run(o.done.c_str());
                cinemaMessage(o,"off");
                continue;
            }
            o.remaining+=o.lines[o.cursor].delay;
            if(o.remaining>0)continue;
        }
        auto& line=o.lines[o.cursor];
        if(!line.start.empty())script::run(line.start.c_str());
        o.speaking=true;o.remaining+=line.duration;
        s.voice=line.id;s.subtitle=line.text;o.voiceSerial=++s.voiceSerial;
        if(!line.choices.empty()){
            s.selection=0;s.choices.clear();
            for(auto& c:line.choices)s.choices.push_back(c.label);
            return;
        }
    }
}
Object* currentCinema(){
    for(auto& o:objects)if(o.playing && (o.flags&CanSkip) && (!o.cmds.empty() || !o.lines.empty()) && ((o.flags&CreateCamera) || o.lines.empty() || (o.flags&StartOn)))return &o;
    return nullptr;
}
void updateTargets(float dt){
    for(auto& o:objects)if(o.running && o.targetModel){
        auto& next=o.keys[o.segment+1];
        auto a=o.keys[o.segment].delta,b=next.delta;
        o.elapsed+=dt;
        float t=std::min(1.f,o.elapsed/next.duration);
        o.targetModel->offset={a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t};
        if(t>=1){
            o.elapsed-=next.duration;
            if(!next.command.empty())script::run(next.command.c_str());
            if(++o.segment+1==o.keys.size())o.segment=0;
        }
    }
}
void talk(Object& o){
    auto& command=o.activation[o.activated];
    if(command.empty())return;
    script::run(command.c_str());
    if(!o.preserve)command.clear();
    o.activated=!o.activated;
}
// Slots 14..24 match lighting.TRAINING_PROPS. Collected items cannot
// be restored by a subsequent "hidden false" command for a display prop.
unsigned propBit(const string& name){
    static constexpr const char* props[]={"armor0","lock1","lock2","dummy1",
        "petri1","walther1","delisle1","lockpick","barrette","coin","decay"};
    for(unsigned j=0;j<11;++j)if(name==props[j])return 1u<<(14+j);
    return 0;
}
void collectIntel(Object& o){
    if(!o.intelBit || o.removed || o.cmds.empty())return;
    o.removed=true;
    s.collected|=o.intelBit;
    ++s.intelCount;
    if(!o.cmds.front().empty()){
        s.intelText=o.cmds.front();
        s.intelUntil=s.time+4;
    }
    for(size_t j=1;j<o.cmds.size();++j)script::run(o.cmds[j].c_str());
}
Object* cameraTarget(float pitch){
    auto p=eye();
    Point dir={sinf(cam[3])*cosf(pitch),sinf(pitch),cosf(cam[3])*cosf(pitch)};
    Object* candidate=nullptr;
    float best=10000;
    for(auto& o:objects){
        if(!o.photoOnly || o.removed || (o.flags&4))continue;
        Point q=o.h.pos;
        float d=distance(p,q);
        float t=(q.x-p.x)*dir.x+(q.y-p.y)*dir.y+(q.z-p.z)*dir.z;
        if(t<=0 || d>=best || d*d-t*t>o.photoRadius*o.photoRadius)continue;
        if(!world->visible(p,q))continue;
        best=d;candidate=&o;
    }
    return candidate;
}
void acquire(int id){
    if(id==4){
        if(!s.capacity[id])return;
        if(!(s.weapons&16)){s.ammo[4]=1;s.reserve[4]=std::clamp(s.reserve[4]-1,9,19);}
        s.weapons|=16;
        return;
    }
    if(!(s.weapons&(1u<<id))){
        s.ammo[id]=s.capacity[id];
        s.reserve[id]=4*s.capacity[id];
        s.weapons|=1u<<id;
    }
}
#include "gadget_runtime.inc"
// Run the weapon strategy and apply a hit that reaches the player.
void engage(Actor& a,Point p,float dt,float accuracy=1){
    Point muzzle=a.pos,impact{};
    muzzle.y+=23;
    if(!attack(a,p,dt,impact,&guns[a.model==0],accuracy))return;
    if(hypotf(impact.x-p.x,impact.z-p.z)<18 && impact.y<p.y+16 && world->visible(muzzle,impact)){
        s.health=std::max(0,s.health-7);s.hurt=.25f;
        if(!s.health)s.failed=true;
    }
}
#include "tactical_nodes.inc"
#include "actor_commands.inc"
void dispatch(const string& n,const string& m){
    for(auto& camera:s.cameras)if(camera.name==n)camera.message(m);
    for(auto& o:objects)if(n==o.h.name && (!strcmp(o.h.type,"Group") || !strcmp(o.h.type,"AIGroup"))){
        for(auto& member:o.cmds)script::receive(member.c_str(),m.c_str());
    }
    if(starts(m,"gadget ")){
        char* end=nullptr;
        auto ammo=strtoul(m.c_str()+7,&end,10);
        if(!*end && ammo<=28)for(auto& o:objects)if(o.tool && n==o.h.name)applyTool(o,ammo);
    }
    for(auto& o:objects)if(o.track>=0 && n==o.h.name){
        size_t start=0;
        while(start<m.size()){
            auto end=m.find(';',start);
            auto cmd=m.substr(start,end-start);
            cmd.erase(0,cmd.find_first_not_of(" \t"));
            cmd.erase(cmd.find_last_not_of(" \t")+1);
            tracks[o.track].message(cmd);
            if(end==string::npos)break;
            start=end+1;
        }
    }
    if(s.scene==52){
        if(m=="hidden true")s.hiddenProps|=propBit(n);
        if(m=="hidden false")s.hiddenProps&=~propBit(n);
        if(n=="decayai" && m=="destroy"){
            if(auto a=actor(n)){a->hp=0;s.corpse=true;}
        }
    }
    if(m=="remove")for(auto& o:objects)if(n==o.h.name &&
        (!strcmp(o.h.type,"Trigger") || !strcmp(o.h.type,"ExitTrigger")))o.removed=true;
    if(m=="activate" || starts(m,"hidden ") || m=="remove" || starts(m,"gadget ")){
        for(auto& o:objects)if(o.intelBit && !o.removed && n==o.h.name){
            if(m=="hidden true" || m=="hidden 1"){o.flags|=4;s.hiddenProps|=o.intelBit;}
            else if(m=="hidden false" || m=="hidden 0"){o.flags&=~4u;s.hiddenProps&=~o.intelBit;}
            else if(m=="remove"){o.removed=true;s.hiddenProps|=o.intelBit;}
            else if((m=="activate" && !o.photoOnly) || (starts(m,"gadget ") && o.photoOnly))collectIntel(o);
        }
    }
    if(!counters.empty()){
        auto counter=counters.find(n);
        if(counter!=counters.end())counter->second.TriggerMsg(nullptr,m.c_str());
    }
    if(m=="activate")for(auto& o:objects)if(n==o.h.name && !strcmp(o.h.type,"Alarm"))fireObject(o);
    if(s.scene>4 && m=="activate" && actor(n)){
        if(auto obj=findObj(n))talk(*obj);
        return;
    }
    bool close=false;
    if(s.scene>4 && m=="trigger"){
        for(auto& o:objects)if((o.flags&2) && n==o.h.name && !strcmp(o.h.type,"DoorClosed")){
            for(auto& d:world->doors)if(n==d.data.name && d.open)close=true;
        }
    }
    world->message(n.c_str(),close?"triggerclose":m.c_str(),{cam[0],cam[1],cam[2]});
    if(m=="unlock" || m=="solid 0" || m=="solid false"){
        for(auto& d:world->doors)if(n==d.data.name){
            for(auto& guard:s.actors)guard.patrol.retryRoute();
            break;
        }
    }
    if(s.scene>4 && (m=="on" || m=="off" || m=="skip")){
        for(auto& o:objects)if(n==o.h.name){
            if(!strcmp(o.h.type,"CinematicTrigger"))cinemaMessage(o,m);
            if(o.targetModel && (m=="on" || m=="off")){
                if(n=="targakf" && m=="on")s.rangeHits=0;
                o.running=m=="on";o.segment=0;o.elapsed=0;o.hit=false;
                o.targetModel->offset={};
            }
        }
    }
    if(s.scene==52 && n=="armor0" && m=="destroy")s.collected|=1u<<14;
    if(n=="player"){
        if(m=="resetinventory"){
            s.weapons=0;s.reload=s.cooldown=s.recoil=0;
            for(int i=0;i<5;i++)s.ammo[i]=s.reserve[i]=0;
            s.lockpick=s.poison=s.coin=s.powder=s.sunglasses=s.cameraActive=false;
            s.scuba=false;s.zip.owned=false;
            s.disablers=0;
            s.lighter=s.welder=s.decoder=s.spaceDecoder=false;
            s.equip(Gadget::None);
        }
        if(s.scene>4 && (starts(m,"acquireweapon ") || starts(m,"changeweapon "))){
            auto name=m.substr(m.find(' ')+1);
            int id=name=="p38"?0:name=="dragunov"?1:name=="revolver"?2:name=="delisle"?3:name=="speargun"?4:-1;
            if(id>=0 && s.capacity[id]){
                if(starts(m,"acquireweapon "))acquire(id);
                if(s.weapons&(1u<<id)){s.gun=id;s.reload=0;s.equip(Gadget::None);}
            }
        }
        if(m=="acquiregear scuba gear")s.scuba=true;
        if(m=="acquireweapon zipcord")s.zip.owned=true;
        if(m=="acquireweapon camera disabler")s.disablers=5;
        if(m=="acquireweapon lighter")s.lighter=true;
        if(m=="acquireweapon code breaker" || m=="acquireweapon space code breaker"){
            s.decoder=true;s.spaceDecoder=m=="acquireweapon space code breaker";
        }
        if(m=="acquireweapon sunglasses")s.sunglasses=true;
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
        if(m=="idle" || m=="attack" || m=="chase" || starts(m,"search") || starts(m,"goto ") ||
           starts(m,"patrol ") || m=="remove" || m=="senses 0" || m=="senses false")a->tactic={};
        if(starts(m,"teleport ")){relocate(*a,m.substr(9));return;}
        if(starts(m,"face") && faceCommand(*a,m))return;
        if(starts(m,"patrol "))patrolCommand(*a,m);
        if(m=="idle")a->patrol={};
        auto dest=m.find("dest=");
        if(dest!=string::npos && !starts(m,"attackfrom"))route(*a,m.substr(dest+5));
        if(starts(m,"goto pts="))route(*a,m.substr(9));
        if(m=="targetplayer")a->target="player";
        bool cover=m=="attackfromcover" || starts(m,"attackfromcover ");
        bool vantage=m=="attackfromvantage" || starts(m,"attackfromvantage ");
        if(a->hostile() && a->target=="player" &&
           (cover || vantage || m=="attack" || m=="chase" || m=="search" || starts(m,"search "))){
            a->bodySense.alarm.clear();a->bodySense.stayOnArrival=a->bodySense.staying=false;
            a->lastSeen=eye();a->search=3;a->visionCheck=0;
            a->searchPlanned=false;a->pursuit.clear();
            if(cover || vantage){
                string named;
                if(cover && dest!=string::npos){
                    named=m.substr(dest+5);
                    named=named.substr(0,named.find_first_of(" \t"));
                }
                a->sightReacted=true;
                tactics::choose(*a,vantage,{cam[0],cam[1],cam[2]},named);
            }
        }
        if(starts(m,"target "))a->target=m.substr(7);
        if(starts(m,"senses ")){a->senses=m!="senses 0" && m!="senses false";a->stimulation=0;
            a->visionCheck=a->search=0;a->seesPlayer=false;a->pursuit.clear();}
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
SecurityCamera* cameraHit(Point p,Point dir,float& best){
    SecurityCamera* hit=nullptr;
    for(auto& c:s.cameras){
        // SecurityCam and SecurityCamBroke share the same ABC user dimensions.
        walk::Leaf box{};
        auto q=c.pos;
        box.data.solid=true;
        box.data.box={{q.x-16,q.y-6,q.z-16},{q.x+16,q.y+6,q.z+16}};
        Point end{p.x+best*dir.x,p.y+best*dir.y,p.z+best*dir.z};
        float fraction;
        if(!box.intersects(p,end,&fraction))continue;
        float stop=std::max(0.f,fraction*best-.5f);
        if(!world->visible(p,{p.x+dir.x*stop,p.y+dir.y*stop,p.z+dir.z*stop}))continue;
        best*=fraction;hit=&c;
    }
    return hit;
}
void interact(bool use,float pitch){
    s.marked=false;s.hint="";
    if(s.scene>4){
        Object* closest=nullptr;
        float best=96;
        for(auto& o:objects){
            Point p=o.h.pos;
            if(o.removed || (o.flags&4))continue;
            if(!strcmp(o.h.type,"WeaponItem") && !o.cmds.empty() &&
               hypotf(p.x-cam[0],p.z-cam[2])<40 && fabsf(p.y-cam[1])<62 && world->visible(eye(),p)){
                const auto& item=o.cmds[0];
                int id=starts(item,"p38,") || item=="p38"?0:starts(item,"dragunov")?1:starts(item,"revolver")?2:starts(item,"delisle")?3:-1;
                if(id>=0){acquire(id);s.gun=id;s.reload=0;s.equip(Gadget::None);}
                else if(item=="barrette,barrettelockpick")s.lockpick=true;
                else if(item=="barrette,barrettepoison")s.poison=true;
                else if(item=="sunglasses,camera" || item=="sunglasses")s.sunglasses=true;
                else if(item=="lighter,lighter" || item=="lighter")s.lighter=true;
                else if(item=="lighter,welder")s.welder=true;
                else if(item=="code breaker" || item=="space code breaker"){
                    if(s.decoder)continue;
                    s.decoder=true;s.spaceDecoder=item=="space code breaker";
                }
                else if(item=="scuba gear")s.scuba=true;
                else if(starts(item,"speargun ") || starts(item,"spears ")){
                    int count=atoi(item.c_str()+item.find(' ')+1);
                    if(count<1 || count>20)continue;
                    if(starts(item,"speargun ")){
                        s.weapons|=16;s.gun=4;s.reload=0;s.equip(Gadget::None);
                    }
                    int total=std::min(20,s.ammo[4]+s.reserve[4]+count);
                    if(s.weapons&16)s.ammo[4]=1;
                    s.reserve[4]=total-s.ammo[4];
                }
                else if(item=="zipcord")s.zip.owned=true;
                else if(item=="camera disabler"){
                    if(s.disablers>=5)continue;
                    ++s.disablers;
                }
                else if(item=="coin")s.coin=true;
                else if(item=="decay powder")s.powder=true;
                else continue;
                if(s.scene==52){
                    if(starts(item,"barrette,")){s.hiddenProps|=propBit("lockpick");s.equip(Gadget::Barrette);}
                    if(item=="coin"){s.hiddenProps|=propBit("coin");s.equip(Gadget::Coin,2);}
                    if(item=="decay powder"){s.hiddenProps|=propBit("decay");s.equip(Gadget::Powder,2);}
                }
                o.removed=true;s.hiddenProps|=o.deviceBit;
                for(size_t j=1;j<o.cmds.size();++j)script::run(o.cmds[j].c_str());
            }
            if(s.scene==52 && !strcmp(o.h.type,"Switch") && starts(o.h.name,"charge") && o.hits)continue;
            bool dummy=!strcmp(o.h.type,"PoisonDummy");
            bool corpse=s.corpse && !strcmp(o.h.name,"decayai");
            if(dummy || corpse || (o.intelBit && o.visibleIntel && !o.photoOnly)){
                if(corpse)p.y-=36;
                if(dummy && !closest)best=100;
                float d=distance(eye(),p);
                float forward=(p.x-cam[0])*sinf(cam[3])+(p.z-cam[2])*cosf(cam[3]);
                if(d<best && forward>0 && world->visible(eye(),p)){best=d;closest=&o;}
            }
            if(!o.activation[o.activated].empty()){
                if(auto a=actor(o.h.name)){
                    Point face=a->pos;face.y+=24;
                    float d=distance(eye(),face);
                    float forward=(face.x-cam[0])*sinf(cam[3])+(face.z-cam[2])*cosf(cam[3]);
                    if(d<best && forward>d*.55f && world->visible(eye(),face)){closest=&o;best=d;}
                }
            }
            if(!strcmp(o.h.type,"Switch") || o.tool || (o.playerUsable && !o.hits)){
                // Lock origins are inside the gate AABB. Aim for the
                // exposed keyhole on its approach side, keeping walls solid.
                if(o.tool){
                    float dx=cam[0]-p.x,dz=cam[2]-p.z;
                    float scale=4.f/std::max(4.f,hypotf(dx,dz));
                    p.x+=dx*scale;p.z+=dz*scale;
                }
                float d=distance(eye(),p);
                if(d<best && world->visible(eye(),p)){best=d;closest=&o;}
            }
            if(!(o.flags&2) || (strcmp(o.h.type,"Trigger") && strcmp(o.h.type,"ExitTrigger")))continue;
            bool touch=fabsf(cam[0]-p.x)<=o.dims.x+12 && fabsf(cam[1]-p.y)<=o.dims.y+41 &&
                       fabsf(cam[2]-p.z)<=o.dims.z+12;
            if(touch && (!o.inside || o.clock.m_fTriggerDelay>0) && o.clock.touch(triggerTime))fireObject(o);
            o.inside=touch;
        }
        Actor* remains=nullptr;
        if(s.powder)for(auto& a:s.actors)if(a.body){
            auto p=a.bodyPosition();
            float d=distance(eye(),p);
            if(d<best && (p.x-cam[0])*sinf(cam[3])+(p.z-cam[2])*cosf(cam[3])>0 &&
               world->visible(eye(),p)){best=d;remains=&a;}
        }
        Point aim{sinf(cam[3])*cosf(pitch),sinf(pitch),cosf(cam[3])*cosf(pitch)};
        float reach=(closest || remains)?best:100;
        auto camera=cameraHit(eye(),aim,reach);
        if(camera && !camera->disabled && !camera->broken() && s.disablers && !s.cameraActive){
            s.hint="X  Disable camera";
            if(use && s.pickCooldown<=0){
                camera->message("gadget 14");
                --s.disablers;
                s.equip(Gadget::Disabler,1);
                s.pickCooldown=2.475f;
                s.deviceSound=8;
            }
            return;
        }
        if(remains){
            s.hint="X  Use decay powder";
            if(use){s.equip(Gadget::Powder,1);s.powder=false;remains->body=false;}
            return;
        }
        if(closest){
            s.hint=closest->flags&1?"Locked":"X  Use";
            if(!strcmp(closest->h.type,"PoisonDummy")){
                s.hint=s.poisonTime>0?"Poisoned":s.poison?"X  Use poisoned barrette":"Barrette required";
                if(use && s.poison && s.pickCooldown<=0 && s.poisonTime<=0){
                    // GOTY WEAPONS.TXT BarrettePoison: 10 instant + 5/s for 3s.
                    s.equip(Gadget::Barrette,2);
                    s.dummyDamage+=10;s.poisonTime=3;s.pickCooldown=.8f;
                }
            }else if(s.corpse && !strcmp(closest->h.name,"decayai")){
                s.hint=s.powder?"X  Use decay powder":"Decay powder required";
                if(use && s.powder){s.equip(Gadget::Powder,1);s.corpse=false;s.powder=false;closest->removed=true;}
            }else if(!strcmp(closest->h.type,"Intelligence")){
                s.hint="X  Collect intelligence";
                if(use)collectIntel(*closest);
            }else if(!closest->activation[closest->activated].empty()){
                s.hint="X  Talk";
                if(use)talk(*closest);
            }else if(closest->tool){
                useDevice(*closest,use);
            }else{
                if(s.scene==52 && !(closest->flags&1) && starts(closest->h.name,"charge"))s.hint="X  Disarm";
                if(use)fireObject(*closest);
            }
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
#include "scuba_runtime.inc"
void shoot(float pitch){
    auto& gun=guns[s.gun];
    Point p=eye(),dir=trajectory(gun,cam[3],pitch,s.spread);
    s.lastFire.vImpactPos={p.x+gun.range*dir.x,p.y+gun.range*dir.y,p.z+gun.range*dir.z};
    if(s.gun==4){s.spears.push_back({p,dir});return;}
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
            if(a.duck && y>0)continue;
            Point q={a.pos.x,a.pos.y+y,a.pos.z};
            float x=q.x-p.x,h=q.y-p.y,z=q.z-p.z;
            float t=x*dir.x+h*dir.y+z*dir.z;
            if(t<=0 || t>=best || x*x+h*h+z*z-t*t>18*18)continue;
            if(world->visible(p,q)){candidate=&a;best=t;}
        }
    }
    auto camera=cameraHit(p,dir,best);
    Object* targetHit=nullptr;
    if(s.scene==52)for(auto& o:objects)if(o.running && !o.hit && o.targetModel){
        Point end{p.x+best*dir.x,p.y+best*dir.y,p.z+best*dir.z};
        float fraction;
        if(!o.targetModel->intersects(p,end,&fraction))continue;
        float stop=std::max(0.f,fraction*best-.5f);
        if(!world->visible(p,{p.x+stop*dir.x,p.y+stop*dir.y,p.z+stop*dir.z}))continue;
        best=fraction*best;targetHit=&o;
    }
    if(targetHit){
        targetHit->hit=true;++s.rangeHits;
        fireObject(*targetHit);
        return;
    }
    if(camera){
        if(camera->destroy()){
            if(!camera->damageCommand.empty())script::run(camera->damageCommand.c_str());
            if(!camera->deathCommand.empty())script::run(camera->deathCommand.c_str());
        }
        return;
    }
    wound(client::resolve(s.actors,candidate),s.gun?2:1);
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

enum Reaction : unsigned { Sight=8, Footstep=16, Flashlight=32, Impact=64, Investigate=128, Disabled=256 };
using LTVector=Point;
using LTFLOAT=float;
using uint32=unsigned;
struct CAINode {
    Object* obj;
    bool IsLocked()const{return obj->flags&1;}
    bool HasTrainingFailureCmd()const{return !obj->cmds.empty();}
    Point GetPos()const{return obj->h.pos;}
};
struct CAINodeMgr {
    std::vector<CAINode*> m_apNode;
    unsigned m_cNodes=0;
    CAINode* FindNearestTrainingFailure(const LTVector&);
};
#define LTNULL nullptr
#define VEC_DISTSQR(a,b) ((a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y)+(a.z-b.z)*(a.z-b.z))
#include "training.inc"
#undef VEC_DISTSQR
#undef LTNULL
void trainingFailure(Actor& a){
    std::vector<CAINode> nodes;
    for(auto& o:objects)if(!strcmp(o.h.type,"AINode") && !o.cmds.empty())nodes.push_back({&o});
    CAINodeMgr manager;
    for(auto& node:nodes)manager.m_apNode.push_back(&node);
    manager.m_cNodes=nodes.size();
    if(auto node=manager.FindNearestTrainingFailure(a.pos)){
        script::run(node->obj->cmds[0].c_str());
        a.senses=false;
    }
}
void tossCoin(float pitch){
    Point start=eye(),landing=start;
    for(float t=.025f;t<1.6f;t+=.025f){
        float reach=390*cosf(pitch)*t;
        Point q{start.x+reach*sinf(cam[3]),start.y+(110+390*sinf(pitch))*t-430*t*t,start.z+reach*cosf(cam[3])};
        if(!world->visible(landing,q))break;
        landing=q;
    }
    for(auto& a:s.actors)if(a.hp && a.senses && ((a.reactions&Investigate) ||
        (a.hearsCoin && !a.seesPlayer && a.search<=0 && a.path.empty())) && distance(a.pos,landing)<256){
        float y=a.pos.y;
        if(world->stand(landing.x,landing.z,y) && world->visible(a.pos,{landing.x,y,landing.z})){
            if(a.hearsCoin){
                if(!a.investigate)a.home=a.pos;
                a.patrol.interrupt();
            }
            a.goal={landing.x,y,landing.z};a.investigate=4;
        }
    }
}
#include "body_runtime.inc"
void think(Actor& a,float dt){
    updateFacing(a,dt);
    a.patrol.moving=false;
    if(a.investigate>0 && (a.investigate-=dt)<=0){
        a.investigate=0;a.goal=a.home;
    }
    Follow path{a,dt};
    if(a.assassin){
        Shot shot{a,nullptr,dt};
        CAIHumanStateAssassinate state{{&path,&shot}};
        state.Update();
        return;
    }
    if(a.hostile() && a.senses && a.hearing.enabled)hearFire(a,dt);
    if(path.IsSet() && !(a.hearsCoin && a.investigate>0)){path.Update();return;}
    if(a.reactions){
        if(!a.senses)return;
        auto p=eye();auto head=a.pos;head.y+=25;
        float range=distance(p,head);
        float forward=(p.x-head.x)*sinf(a.yaw)+(p.z-head.z)*cosf(a.yaw);
        CAISense sense(a.stimulation);
        bool heard=(a.reactions&Footstep) && s.movement>150 && range<240;
        bool lit=(a.reactions&Flashlight) && s.flashlight && range<512;
        bool seen=(a.reactions&Sight) && range<900 && forward>range*.5f;
        if(heard || ((lit || seen) && world->visible(head,p))){
            sense.IncreaseStimulation(dt,1);
            if(sense.IsAlert())trainingFailure(a);
        }else sense.DecreaseStimulation(dt,1);
        return;
    }
    if(!a.hostile() || !a.senses){a.patrol.update(a,dt);return;}
    Point p=eye();
    Point muzzle=a.pos;muzzle.y+=23;
    bool sample=(a.visionCheck-=dt)<=0;
    if(sample){
        bool inView=s.scene<=4 ? distance(muzzle,p)<980 :
            a.vision.covers(muzzle,p,a.yaw,CAISense(a.stimulation).IsAlert());
        a.seesPlayer=inView && world->visible(muzzle,p);
        a.visionCheck=.15f;
    }
    CAISense sense(a.stimulation);
    a.burst.cooldown=std::max(0.f,a.burst.cooldown-dt);
    a.burst.reload=std::max(0.f,a.burst.reload-dt);
    a.burst.animation=std::max(0.f,a.burst.animation-dt);
    if(a.tactic.node>=0 && tactics::update(a,dt))return;
    if(!a.seesPlayer || !a.bodySense.alarm.empty()){
        sense.DecreaseStimulation(dt,1);
        noticeBody(a,muzzle,dt,sample);
        if(a.bodySense.staying)return;
        if(a.hearsCoin && a.investigate>0){path.Update();return;}
        if(a.search<=0){a.patrol.update(a,dt);return;}
        if(a.search>0){
            a.search-=dt;
            auto& body=a.bodySense;
            if(distance(a.pos,a.lastSeen)<52 && world->visible(a.pos,a.lastSeen)){
                if(!body.alarm.empty()){
                    script::receive(body.alarm.c_str(),"activate");
                    body.alarm.clear();
                }
                if(body.stayOnArrival){body.staying=true;a.search=0;return;}
            }
            if(a.search<=0){body.alarm.clear();body.stayOnArrival=false;}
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
                }else{
                    auto result=door_path::follow(a,*world,cmd,dt);
                    if(result==door_path::Result::Blocked){a.search=0;body.alarm.clear();body.stayOnArrival=false;return;}
                    if(result==door_path::Result::Waiting)return;
                }
                a.pursuit.pop_back();
            }
            auto to=a.pursuit.empty()?a.lastSeen:a.pursuit.back().point;
            if(hypotf(to.x-a.pos.x,to.z-a.pos.z)>(a.pursuit.size()>1?5:48)){
                a.yaw=atan2f(to.x-a.pos.x,to.z-a.pos.z);
                auto next=advanceHuman(a.pos,to,dt,false,a.model==21);
                float y=a.pos.y;
                if(a.model==21 && world->clearColumn(next.x,next.z,next.y))a.pos=a.goal=next;
                else if(a.model!=21 && world->stand(next.x,next.z,y)){
                    a.pos=a.goal={next.x,y,next.z};
                }
            }
        }
        return;
    }
    sense.IncreaseStimulation(dt,1);
    if(!sense.IsAlert()){a.patrol.update(a,dt);return;}
    if(a.sightTactic && !a.sightReacted && a.tactic.node<0){
        a.sightReacted=true;a.target="player";
        if(tactics::choose(a,a.sightTactic==2,{cam[0],cam[1],cam[2]}))return;
    }
    if(a.hearsCoin && a.investigate>0){a.investigate=0;a.goal=a.pos;}
    a.bodySense.stayOnArrival=a.bodySense.staying=false;
    a.patrol.interrupt();
    if(sample || a.search<=0){a.lastSeen=p;a.search=3;a.searchPlanned=false;}
    a.yaw=atan2f(a.lastSeen.x-a.pos.x,a.lastSeen.z-a.pos.z);
    if(a.model==21){
        if((a.timer-=dt)<=0 && sense.m_bStimulationFull && world->visible(muzzle,p)){
            auto aim=aimHuman(p,.1f,a.aimSeed);
            float d=distance(muzzle,aim);
            if(d>0)s.spears.push_back({muzzle,{(aim.x-muzzle.x)/d,(aim.y-muzzle.y)/d,(aim.z-muzzle.z)/d},20,true});
            a.timer=2.2f;a.burst.animation=.3f;
        }
        return;
    }
    if((a.timer-=dt)<=0 && sense.m_bStimulationFull && world->visible(muzzle,p))engage(a,p,dt);
}
}
#include "patrol_runtime.inc"
namespace script {
void receive(const char* n,const char* m){if(queue.size()<512)queue.emplace_back(lower(n),lower(m));}
}
namespace mission {
Session s;
#include "zipcord_runtime.inc"
bool Vision::covers(Point eye,Point target,float yaw,bool alert) const {
    if(!enabled)return false;
    using LTFLOAT=float;
    struct LTVector {
        float x,y,z;
        float Dot(LTVector b) const {return x*b.x+y*b.y+z*b.z;}
        void Norm(){float length=sqrtf(Dot(*this));x/=length;y/=length;z/=length;}
    };
    LTVector vDir{target.x-eye.x,target.y-eye.y,target.z-eye.z},m_vUp{0,1,0};
    float fDistanceSqr=vDir.Dot(vDir),fVisibleDistanceSqr=distance*distance;
    if(fDistanceSqr<1e-8f)return true;
    auto GetEyeForward=[yaw](){return LTVector{sinf(yaw),0,cosf(yaw)};};
    constexpr bool bFOV=true;
    constexpr float m_fFOVBias=0;
#include "vision.inc"
    return true;
}
bool cameraRange(float fDist,unsigned m_nZoomView){
#include "camera.inc"
}
void throwCoin(float pitch){
    if(s.coin && s.pickCooldown<=0){s.equip(Gadget::Coin,1);tossCoin(pitch);s.pickCooldown=.8f;}
}
bool inCinema(){return s.scene>4 && (!s.choices.empty() || currentCinema());}
Point eye(){return {cam[0],cam[1]+25,cam[2]};}
float distance(Point a,Point b){
    float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
    return sqrtf(x*x+y*y+z*z);
}
static Checkpoint initial;
const Checkpoint& entrance(){return initial;}
static Checkpoint capture(){
    Checkpoint c;
    c.scene=s.scene;c.health=s.health;c.gun=s.gun;c.weapons=s.weapons;
    c.items=s.lockpick|(s.coin<<1)|(s.powder<<2)|(s.poison<<3)|(s.sunglasses<<4)|
            (s.lighter<<5)|(s.welder<<6)|(s.decoder<<7)|(s.spaceDecoder<<8)|512u|(s.disablers<<10)|8192u|(s.zip.owned<<14)|32768u;
    // Use spare inventory bits to keep the 00.21 save record size.
    c.items|=(unsigned(s.ammo[4])<<16)|(unsigned(s.reserve[4])<<17)|(unsigned(s.scuba)<<22);
    c.kills=s.kills;c.intel=s.intelCount;
    for(int i=0;i<4;i++){c.ammo[i]=s.ammo[i];c.reserve[i]=s.reserve[i];}
    c.goals=script::goals();
    return c;
}
bool begin(FILE* f,int scene,walk::Collision& map,float* camera,script::Entry entry,const Checkpoint* saved){
    Checkpoint incoming;
    if(saved)incoming=*saved;
    else if(entry==script::Entry::Retry)incoming=initial;
    else if(entry==script::Entry::Continue){incoming=capture();incoming.scene=scene;}
    bool restore=saved || entry!=script::Entry::Fresh;
    if(restore && (!incoming.valid() || incoming.scene!=unsigned(scene)))return false;
    cam=camera;world=&map;tracks.clear();objects.clear();counters.clear();queue.clear();script::reset(incoming.goals);resetShots();
    tactics::nodes.clear();tactics::random={};
    client::reset();
    s={};lockRandom={};triggerRandom={};triggerTime=0;scheduled.clear();
    if(scene==52){
        s.weapons=0;
        s.hiddenProps=propBit("petri1")|propBit("walther1")|propBit("delisle1");
    }
    s.scene=scene;s.sinceShot=10;s.health=100;s.gun=1;s.hint="";
    char magic[4];
    if(!fread(magic,4,1,f) || memcmp(magic,"EVT",3) || magic[3]<'2' || (magic[3]>'9' && (magic[3]<'A' || magic[3]>'M')))return false;
    unsigned gunCount=magic[3]>='I'?5:magic[3]>='6'?4:2;
    if(fread(guns,sizeof(Gun),gunCount,f)!=gunCount)return false;
    if(magic[3]>='H')for(unsigned j=0;j<gunCount;j++){
        auto& gun=s.fireSounds[j];
        if(!fread(&gun.nAIFireSoundRadius,4,1,f) || !fread(&gun.integrated,1,1,f) ||
           !(gun.nAIFireSoundRadius>=0 && gun.nAIFireSoundRadius<=100000) || gun.integrated>1)return false;
    }
    unsigned intelSlots=0;
    if(magic[3]>='C'){
        unsigned char arms,tools;
        if(!fread(&arms,1,1,f) || arms>(magic[3]>='I'?63:15) || !fread(&tools,1,1,f) || (magic[3]=='C' && tools>31))return false;
        if(magic[3]>='E'){
            unsigned char charges;
            if(!fread(&charges,1,1,f) || charges>5)return false;
            s.disablers=charges;
            if(magic[3]>='F'){
                unsigned char owned;
                if(!fread(&owned,1,1,f) || owned>1)return false;
                s.zip.owned=owned;
            }
        }
        s.scuba=arms&32;arms&=31;
        s.weapons=arms;s.gun=0;
        while(arms && !(arms&(1u<<s.gun)))++s.gun;
        s.lockpick=tools&1;s.coin=tools&2;s.powder=tools&4;
        s.poison=tools&8;s.sunglasses=tools&16;
        s.lighter=tools&32;s.welder=tools&64;s.decoder=tools&128;
    }else if(magic[3]>='8'){
        unsigned char camera;
        if(!fread(&camera,1,1,f) || camera>1)return false;
        s.sunglasses=camera;
    }
    for(auto& d:map.doors)d.aiTriggerable=magic[3]<'A' && d.data.interactive;
    map.hasAIFlags=magic[3]>='A';
    if(map.hasAIFlags){
        unsigned short count;
        if(!fread(&count,2,1,f) || count>4096)return false;
        while(count--){
            string name;
            if(!readText(f,name) || name.empty() || name.size()>=48)return false;
            for(auto& d:map.doors)if(name==d.data.name)d.aiTriggerable=true;
        }
    }
    navigation::bindDoors(map);
    for(unsigned i=0;i<gunCount;++i){
        auto& g=guns[i];
        if(g.nMinPerturb<0 || g.nMinPerturb>g.nMaxPerturb || g.nMaxPerturb>1000 ||
           g.clip<1 || g.clip>100 || g.range<1 || g.delay<=0 || !(g.decay>0 && g.decay<5) ||
           !(g.recoil>=0 && g.recoil<90))return false;
        s.ammo[i]=s.capacity[i]=g.clip;
        s.reserve[i]=i==4?19:g.clip*4;
        if(!(s.weapons&(1u<<i)))s.ammo[i]=s.reserve[i]=0;
    }
    if(restore){
        if(incoming.gun>=gunCount || incoming.weapons>=(1u<<gunCount))return false;
        s.ammo[4]=(incoming.items>>16)&1;s.reserve[4]=(incoming.items>>17)&31;
        s.scuba=incoming.items&(1u<<22);
        s.health=incoming.health;s.kills=incoming.kills;s.intelCount=incoming.intel;
        s.gun=incoming.gun;s.weapons=incoming.weapons;
        s.lockpick=incoming.items&1;s.coin=incoming.items&2;s.powder=incoming.items&4;
        s.poison=incoming.items&8;s.sunglasses=incoming.items&16;
        // Older checkpoints have no tool fields. Keep the chapter defaults.
        if(incoming.items&32768)s.zip.owned=incoming.items&16384;
        if(incoming.items&8192)s.disablers=(incoming.items>>10)&7;
        if(incoming.items&512){
            s.lighter=incoming.items&32;s.welder=incoming.items&64;
            s.decoder=incoming.items&128;s.spaceDecoder=incoming.items&256;
        }
        for(int i=0;i<4;i++){
            if(incoming.ammo[i]>unsigned(s.capacity[i]) || incoming.reserve[i]>4u*s.capacity[i])return false;
            s.ammo[i]=incoming.ammo[i];s.reserve[i]=incoming.reserve[i];
        }
        if(scene==52 && !saved && entry==script::Entry::Continue){
            s.weapons=0;
            for(int i=0;i<5;i++)s.ammo[i]=s.reserve[i]=0;
            s.lockpick=s.coin=s.powder=s.poison=false;
        }
    }
    // Snapshot before GameStartPoint runs, so retries replay its commands once.
    initial=capture();
    s.grounded=map.spawn(cam);
    Header h;
    while(size_t bytes=fread(&h,1,sizeof(h),f)){
        if(bytes!=sizeof(h) || h.name[47] || h.type[39] || h.count>64 || objects.size()>=4096)return false;
        if(scene==52 && !strcmp(h.type,"Intelligence")){
            bool valid=false;
            for(int j=0;j<14;j++)if("intelligence"+std::to_string(j)==h.name)valid=true;
            if(!valid)return false;
        }
        Object o{h,{}};
        if(magic[3]>='3' && !fread(&o.trigger.m_nNumActivations,4,1,f))return false;
        if(magic[3]>='4'){
            unsigned allowed=!strcmp(h.type,"CinematicTrigger")?127u:7u;
            if(magic[3]>='K' && !strcmp(h.type,"TeleportPoint"))allowed|=8;
            if(starts(h.type,"AI_BAD_")){
                if(scene==52 && magic[3]>='6')allowed=511;
                else if(magic[3]>='C')allowed|=Investigate;
                if(magic[3]>='L')allowed|=1536;
            }
            if(!fread(&o.dims,12,1,f) || !fread(&o.flags,4,1,f) || (o.flags&~allowed))return false;
            for(float d:{o.dims.x,o.dims.y,o.dims.z})if(!(d>=0 && d<100000))return false;
        }
        if(magic[3]>='J' && (!strcmp(h.type,"Trigger") || !strcmp(h.type,"ExitTrigger"))){
            auto& t=o.clock;
            unsigned char timed;
            for(float* v:{&t.m_fSendDelay,&t.m_fTriggerDelay,&t.m_fMinTriggerTime,&t.m_fMaxTriggerTime})
                if(!fread(v,4,1,f) || !(*v>=0 && *v<=86400))return false;
            if(!fread(&timed,1,1,f) || timed>1 || (timed && t.m_fMinTriggerTime>t.m_fMaxTriggerTime))return false;
            t.m_bTimedTrigger=timed;t.m_fNextTriggerTime=t.m_fMinTriggerTime;
            if(timed || t.m_fSendDelay>0)scheduled.push_back(objects.size());
        }
        if(magic[3]>='G' && !strcmp(h.type,"AINode") && !readText(f,o.useObject))return false;
        if(magic[3]>='L' && !strcmp(h.type,"AINode") && !tactics::read(f,h,magic[3]>='M'))return false;
        if(!strcmp(h.type,"Alarm")){
            unsigned char usable;
            if(magic[3]<'G' || h.count>1 || !fread(&usable,1,1,f) || usable>1)return false;
            o.playerUsable=usable;
        }
        if(!strcmp(h.type,"ZipHook")){
            Zipcord::Hook hook{h.pos};
            if(magic[3]<'F' || h.count || s.zip.hooks.size()>=64 ||
               !fread(&hook.dims,12,1,f) || !fread(&hook.speed,4,1,f))return false;
            for(float v:{hook.dims.x,hook.dims.y,hook.dims.z,hook.speed})if(!(v>0 && v<=2000))return false;
            s.zip.hooks.push_back(hook);
            continue;
        }
        if(!strcmp(h.type,"SecurityCamera")){
            float values[8];
            if(scene<=4 || h.count>1 || s.cameras.size()>=128 || fread(values,4,8,f)!=8)return false;
            auto& camera=s.cameras.emplace_back();
            if(!camera.configure(h.yaw,values))return false;
            camera.name=h.name;camera.pos=h.pos;
            if(magic[3]>='E'){
                unsigned char damage;
                if(!fread(&damage,1,1,f) || damage>1 || !readText(f,camera.damageCommand) ||
                   !readText(f,camera.deathCommand))return false;
                camera.destructible=damage;
            }
            if(h.count && !readText(f,camera.command))return false;
            continue;
        }
        bool lock=!strcmp(h.type,"Lock"),pad=!strcmp(h.type,"KeyPad");
        if(magic[3]>='D' && (lock || pad || !strcmp(h.type,"WeaponItem"))){
            unsigned char slot;
            if(!fread(&slot,1,1,f))return false;
            if(slot!=255){
                if(slot>=32 || (intelSlots&(1u<<slot)))return false;
                o.deviceBit=1u<<slot;
                intelSlots|=o.deviceBit;
                if(pad || (o.flags&4))s.hiddenProps|=o.deviceBit;
            }else if(lock || (pad && h.count))return false;
        }
        if(lock || (pad && magic[3]>='D')){
            if(scene==52 && lock){o.tool=PickAmmo;o.deviceBit=propBit(h.name);}
            if(magic[3]>='C'){
                unsigned char kind,remove=1;
                if(!fread(&kind,1,1,f))return false;
                if(lock && magic[3]>='D' && (!fread(&remove,1,1,f) || remove>1))return false;
                o.removeOnUnlock=remove;
                if(!fread(&o.pickMin,4,1,f) || !fread(&o.pickMax,4,1,f) ||
                   !(o.pickMin>=0 && o.pickMin<=o.pickMax && o.pickMax<=10000))return false;
                if(pad){
                    if(kind>1 || o.pickMin<=0)return false;
                    o.space=kind;o.tool=h.count?DecoderAmmo:0;
                }else if(magic[3]=='C'){
                    if(kind>1)return false;
                    o.tool=kind?PickAmmo:0;
                }else{
                    if(kind!=WelderAmmo && kind!=FlameAmmo && kind!=PickAmmo)return false;
                    o.tool=kind;
                }
                if(!o.pickMax)o.pickMin=o.pickMax=1;
            }
        }
        if(magic[3]>='B' && !strcmp(h.type,"KeyFramer")){
            if(tracks.size()>=256)return false;
            o.track=int(tracks.size());
            if(!tracks.emplace_back().load(f,map))return false;
        }
        if(magic[3]>='B' && !strcmp(h.type,"Switch") && !readText(f,o.offCommand))return false;
        if(!strcmp(h.type,"Intelligence")){
            if(magic[3]>='8'){
                unsigned char meta[4];float scale[3];
                if(!h.count || !fread(meta,4,1,f) || !fread(scale,12,1,f) ||
                   meta[0]>=(scene==52?14:32) || meta[1]>1 || meta[2]>1 || meta[3]>1)return false;
                for(float v:scale)if(!(v>0 && v<10000))return false;
                o.intelBit=1u<<meta[0];o.photoOnly=meta[1];o.visibleIntel=meta[3];
                o.photoRadius=std::max(12.f,std::max(scale[0],std::max(scale[1],scale[2])));
                if(meta[2]){o.flags|=4;s.hiddenProps|=o.intelBit;}
            }else if(scene==52){
                o.intelBit=1u<<std::atoi(h.name+12);o.visibleIntel=true;
            }
            if(o.intelBit&intelSlots)return false;
            intelSlots|=o.intelBit;
        }
        if(magic[3]>='7' && !strcmp(h.type,"EventCounter")){
            if(h.count || counters.size()>=128 || counters.count(h.name))return false;
            auto& counter=counters[h.name];
            counter.m_bLocked=o.flags&1;
            if(!fread(&counter.m_nCurVal,4,1,f) || counter.m_nCurVal<0)return false;
            for(auto& e:counter.m_EventData)
                if(!fread(&e.nValue,4,1,f) || !readText(f,e.hstrIncToValCmd) ||
                   !readText(f,e.hstrDecToValCmd))return false;
            continue;
        }
        if(magic[3]>='6' && starts(h.type,"AI_")){
            if(magic[3]>='9'){
                auto& v=o.vision;
                if(!fread(&v.distance,4,1,f) || !fread(&v.nearDistance,4,1,f) ||
                   !fread(&v.enabled,1,1,f) || !fread(&v.active,1,1,f) ||
                   !(v.distance>=0 && v.distance<100000 && v.nearDistance>=0 && v.nearDistance<100000) ||
                   v.enabled>1 || v.active>1)return false;
            }
            if(magic[3]>='G' && starts(h.type,"AI_BAD_")){
                auto& b=o.bodySense;
                if(!fread(&b.radius,4,1,f) || !fread(&b.delay,4,1,f) ||
                   !(b.radius>=0 && b.radius<=100000 && b.delay>=0 && b.delay<=60) ||
                   !readText(f,b.first) || !readText(f,b.normal))return false;
                if(magic[3]>='H'){
                    auto& sound=o.hearing;
                    if(!readText(f,b.groupFirst) || !readText(f,b.groupNormal) ||
                       !fread(&sound.radius,4,1,f) || !fread(&sound.delay,4,1,f) || !fread(&sound.enabled,1,1,f) ||
                       !(sound.radius>=0 && sound.radius<=100000 && sound.delay>=0 && sound.delay<=60) ||
                       sound.enabled>1 || !readText(f,sound.first) || !readText(f,sound.normal) ||
                       !readText(f,sound.groupFirst) || !readText(f,sound.groupNormal))return false;
                }
            }
            if(magic[3]>='A' && !readText(f,o.patrol))return false;
            if(!fread(&o.preserve,1,1,f) || o.preserve>1 || !readText(f,o.activation[0]) ||
               !readText(f,o.activation[1]))return false;
        }
        if(magic[3]>='6' && !strcmp(h.type,"CinematicTrigger")){
            unsigned count;
            if(!fread(&count,4,1,f) || count>20 || !readText(f,o.done))return false;
            o.lines.resize(count);
            for(auto& line:o.lines){
                if(!fread(&line.id,4,1,f) || !fread(&line.delay,4,1,f) || !fread(&line.duration,4,1,f) ||
                    !(line.delay>=0 && line.delay<=3600 && line.duration>0 && line.duration<=3600) ||
                    !readText(f,line.text) || !readText(f,line.start))return false;
                unsigned options;
                if(!fread(&options,4,1,f) || options>8)return false;
                line.choices.resize(options);
                for(auto& item:line.choices){
                    if(!readText(f,item.label)||!readText(f,item.command))return false;
                    if(magic[3]>='7')for(auto& voice:item.voices){
                        if(!fread(&voice.id,4,1,f))return false;
                        if(voice.id && (!fread(&voice.duration,4,1,f) ||
                           !(voice.duration>0 && voice.duration<=3600) || !readText(f,voice.text)))return false;
                    }
                }
            }
        }
        if(magic[3]>='6' && !strcmp(h.type,"RangeTrack")){
            char model[48];unsigned count;
            if(!fread(model,48,1,f)||model[47]||!fread(&count,4,1,f)||count<2||count>128)return false;
            for(auto& d:map.doors)if(!strcmp(d.data.name,model))o.targetModel=&d;
            if(!o.targetModel)return false;
            o.keys.resize(count);
            for(unsigned k=0;k<count;k++){
                auto& key=o.keys[k];
                if(!fread(&key.delta,12,1,f) || !fread(&key.duration,4,1,f) ||
                    (k && !(key.duration>0 && key.duration<3600)) || !readText(f,key.command))return false;
            }
        }
        o.cmds.resize(h.count);
        for(auto& cmd:o.cmds)if(!readText(f,cmd))return false;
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
            if(scene==52 && type=="AI_NEUTRAL_MaleBystander" && !(o.flags&4)){
                if(s.actors.size()>=128)return false;
                add(o.h.name,o.h.pos,10);
                s.actors.back().yaw=o.h.yaw;
                continue;
            }
            if(scene==52 && starts(type,"AI_BAD_") && (o.flags&248) && !(o.flags&4)){
                if(s.actors.size()>=128)return false;
                add(o.h.name,o.h.pos,type=="AI_BAD_UNITYAgent"?11:10);
                auto& guard=s.actors.back();
                guard.yaw=o.h.yaw;guard.reactions=o.flags;
                guard.senses=!(o.flags&Disabled);guard.home=guard.pos;
                continue;
            }
            if(type=="CinematicTrigger" && (o.flags&StartOn))cinemaMessage(o,"on");
            if(!(o.flags&4) && starts(type,"AI_BAD_") &&
               (type.find("Guard")!=string::npos || type.find("Agent")!=string::npos ||
                type=="AI_BAD_Frogman" || type=="AI_BAD_Cosmonaut" || type=="AI_BAD_Paratrooper")){
                if(s.actors.size()>=128)return false;
                add(o.h.name,o.h.pos,type=="AI_BAD_Frogman"?21:3);
                auto& guard=s.actors.back();
                guard.yaw=o.h.yaw;
                guard.bodySense=o.bodySense;guard.hearing=o.hearing;
                guard.vision=o.vision;guard.hearsCoin=o.flags&Investigate;
                guard.senses=o.vision.active;guard.sightTactic=(o.flags>>9)&3;
                if(!o.patrol.empty())patrolCommand(guard,o.patrol);
            }else if(!o.patrol.empty() && !(o.flags&4) && starts(type,"AI_")){
                if(s.actors.size()>=128)return false;
                add(o.h.name,o.h.pos,10);
                auto& civilian=s.actors.back();
                civilian.yaw=o.h.yaw;
                patrolCommand(civilian,o.patrol);
            }
        }
        int groupId=0;
        for(auto& o:objects)if(!strcmp(o.h.type,"AIGroup")){
            for(auto& name:o.cmds)if(auto member=actor(name))member->senseGroup=groupId;
            ++groupId;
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
        triggerTime+=dt;
        for(auto index:scheduled){
            auto& o=objects[index];
            if(o.removed)continue;
            bool due;
            o.clock.update(triggerTime,o.flags&1,triggerRandom,due);
            if(due)fireObject(o,true);
        }
        // Preserve the local contact point only while physically standing
        // on a PushObjects model. Keep the collision and renderer poses paired.
        walk::Leaf* support=nullptr;
        Point body{cam[0],cam[1],cam[2]},contact{};
        for(auto& track:tracks){
            if(!track.active || track.paused)continue;
            if(!support && (track.flags&8) && !world->body.airborne && world->supportedBy(*track.model,body)){
                support=track.model;
                contact=support->local(body);
            }
            track.tick(dt);
        }
        world->syncModels();
        if(support){
            Point moved=support->toWorld(contact);
            if(world->clearColumn(moved.x,moved.z,moved.y)){
                cam[0]=moved.x;cam[1]=moved.y;cam[2]=moved.z;
            }
        }
        drain();
        s.pickCooldown-=dt;
        updateKeypads(dt);drain();
        if(s.gadget==Gadget::Disabler && s.pickCooldown<=0)s.equip(Gadget::None);
        if((s.gadget==Gadget::Decoder || s.gadget==Gadget::SpaceDecoder) &&
           !s.decoder && s.pickCooldown<=0)s.equip(Gadget::None);
        if(!s.choices.empty()){
            if(use)for(auto& o:objects)if(o.playing && o.speaking && o.selected<0 && s.selection<o.lines[o.cursor].choices.size()){
                o.selected=int(s.selection);o.replyIndex=0;
                s.choices.clear();
                advanceReply(o);
                drain();
                break;
            }
            return -1;
        }
        dialogueTick(dt);
        if(!s.choices.empty())return -1;
        drain();
        if(s.exit || s.failed)return -1;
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
    updateAir(dt);
    s.time+=dt;s.sinceShot+=dt;s.cooldown-=dt;s.hurt-=dt;
    script::update(dt);drain();
    auto& bodies=s.visibleBodies;
    bodies.clear();
    if(!s.cameras.empty())for(auto& a:s.actors)if(a.body)bodies.push_back(a.bodyPosition());
    for(auto& camera:s.cameras){
        if(camera.update(dt,eye(),*world,&bodies) && !camera.command.empty()){
            script::run(camera.command.c_str());
            drain();
        }
    }
    if(s.scene==52){
        updateTargets(dt);
        if(s.poisonTime>0){
            s.poisonTime=std::max(0.f,s.poisonTime-dt);
            s.dummyDamage=10+5*(3-s.poisonTime);
            auto dummy=findObj("dummy1");
            if(dummy && !dummy->removed && s.dummyDamage>=dummy->h.required){
                for(auto& cmd:dummy->cmds)script::run(cmd.c_str());
                dummy->removed=true;
                s.hiddenProps|=propBit("dummy1");
            }
        }
        drain();
    }
    if(s.failed || s.exit)return -1;
    s.recoil=std::max(0.f,s.recoil-s.decay*dt);
    int sound=-1;
    s.shutter=std::max(0.f,s.shutter-dt);
    bool camera=s.cameraActive && s.sunglasses;
    if(camera){
        if(fire && s.shutter<=0){
            s.shutter=.475f;sound=4;
            if(auto obj=cameraTarget(pitch))
                if(cameraRange(distance(eye(),obj->h.pos),s.cameraZoom))collectIntel(*obj);
            drain();
        }
        fire=reload=swap=use=false;
    }
    if(s.reload>0 && (s.reload-=dt)<=0){
        int count=std::min(s.reserve[s.gun],guns[s.gun].clip-s.ammo[s.gun]);
        s.ammo[s.gun]+=count;s.reserve[s.gun]-=count;
    }
    if(s.gadget==Gadget::Powder && !s.powder && s.time-s.gadgetStart>=1.5f)s.equip(Gadget::None);
    if(swap && s.weapons){s.equip(Gadget::None);s.sinceShot=10;do{s.gun=(s.gun+1)%5;}while(!(s.weapons&(1u<<s.gun)));s.reload=0;s.cooldown=.35f;}
    if(s.gadget==Gadget::None && s.weapons && reload && s.reserve[s.gun] && s.reload<=0 && s.ammo[s.gun]<guns[s.gun].clip)s.reload=s.gun==4?2.2f:1.55f;
    if(s.gadget==Gadget::None && s.weapons && fire && s.cooldown<=0 && s.reload<=0 && s.ammo[s.gun]){
        --s.ammo[s.gun];s.cooldown=guns[s.gun].delay*.001f;
        s.lastFire={s.time,s.gun,bool(s.fireSounds[s.gun].integrated),eye(),s.lastFire.serial+1};
        s.sinceShot=0;sound=s.gun==4?12:s.gun;shoot(pitch);drain();
        s.recoil=guns[s.gun].recoil*.01745329f;
        s.decay=s.recoil/guns[s.gun].decay;
    }
    updateSpears(dt);drain();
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
    s.deviceSound=-1;
    interact(use,pitch);
    if(s.deviceSound>=0)sound=s.deviceSound;
    if(!s.exit && !*s.hint){
        if(auto d=world->nearDoor(player)){
            s.hint=d->data.locked?"Locked":d->open?"X  Close":"X  Open";
            if(use)world->request(*d,!d->open,player);
        }
    }
    if(camera){
        auto obj=cameraTarget(pitch);
        s.hint=!obj?"Camera":cameraRange(distance(eye(),obj->h.pos),s.cameraZoom)?"R  Photograph":"Zoom in";
    }
    if(s.exit || s.failed){s.hint="";s.marked=false;}
    if(s.scene>4){s.goal=script::first();return sound;}
    s.goal=0;
    for(int id:{5010,5006,5001,5011,5005,5012,5013,5014})if(script::has(id)){s.goal=id;break;}
    return sound;
}
}

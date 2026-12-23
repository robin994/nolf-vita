#include "campaign.hpp"
#include "checkpoint.hpp"
#include "replication.hpp"
#include <unistd.h>
#include "action.hpp"
#include "levels.inc"
#include <cassert>
#include <string>
static void check_catalog_errors(const campaign::Catalog& valid){
    auto check=[&](unsigned magic,unsigned count,const campaign::Catalog& source,size_t bytes,bool trailing){
        FILE* f=tmpfile();
        assert(f);
        unsigned header[]={magic,count};
        assert(fwrite(header,sizeof header,1,f)==1);
        assert(fwrite(source.scenes,1,bytes,f)==bytes);
        if(trailing)assert(fputc(0,f)!=EOF);
        rewind(f);
        auto catalog=valid;
        assert(!catalog.load(f) && !catalog.ready && catalog.rank(0)==-1);
        fclose(f);
    };
    constexpr unsigned magic=0x31504d43;
    constexpr size_t bytes=sizeof valid.scenes;
    check(0,valid.size,valid,bytes,false);
    check(magic,valid.size-1,valid,bytes,false);
    check(magic,valid.size,valid,bytes-1,false);
    check(magic,valid.size,valid,bytes,true);
    auto bad=valid;
    bad.scenes[1].level=bad.scenes[0].level;
    check(magic,valid.size,bad,bytes,false);
    bad=valid;
    bad.scenes[0].level=valid.size;
    check(magic,valid.size,bad,bytes,false);
    bad=valid;
    bad.scenes[0].title[63]='x';
    check(magic,valid.size,bad,bytes,false);
    bad=valid;
    bad.scenes[0].goals[0]=6000;
    check(magic,valid.size,bad,bytes,false);
}
static void checkpoint_tests(const std::string& dir,walk::Collision& map){
    using script::Entry;
    auto& s=mission::s;
    float camera[4];
    auto enter=[&](unsigned level,Entry entry,const mission::Checkpoint* saved=nullptr){
        std::string path=dir+levels[level];
        FILE* f=fopen((path+".bin").c_str(),"rb");
        assert(f && !fseek(f,4,0) && fread(camera,4,4,f)==4);
        fclose(f);
        f=fopen((path+".col").c_str(),"rb");
        assert(f && map.load(f));
        fclose(f);
        f=fopen((path+".evt").c_str(),"rb");
        assert(f);
        bool ok=mission::begin(f,level+1,map,camera,entry,saved);
        fclose(f);
        return ok;
    };
    assert(enter(0,Entry::Fresh));
    s.health=66;s.ammo[1]=1;
    assert(enter(1,Entry::Continue) && s.health==66 && s.ammo[1]==1);
    assert(enter(5,Entry::Fresh));
    assert(s.health==100 && s.weapons==1 && !s.gun && !s.ammo[1]);
    assert(s.sunglasses && s.lockpick && s.coin);
    assert(std::any_of(s.actors.begin(),s.actors.end(),[](auto& a){return a.hearsCoin;}));
    s.scuba=true;s.ammo[4]=1;s.reserve[4]=17;
    s.health=37;s.weapons=27;s.gun=3;s.ammo[3]=2;s.reserve[3]=7;
    s.zip.owned=true;s.disablers=3;s.lighter=false;s.welder=s.decoder=s.spaceDecoder=true;
    s.kills=4;s.intelCount=2;s.lockpick=s.coin=s.sunglasses=true;
    s.flashlight=s.cameraActive=true;s.reload=1;s.collected=7;
    script::objective("completed",5030);
    script::objective("add",5999);
    auto verify=[&]{
        assert(s.scene==7 && s.health==37 && s.weapons==27 && s.gun==3);
        assert(s.scuba && s.ammo[4]==1 && s.reserve[4]==17);
        assert(s.ammo[3]==2 && s.reserve[3]==7 && s.kills==4 && s.intelCount==2);
        assert(s.zip.owned && s.zip.active<0 && s.disablers==3 && !s.lighter && s.welder && s.decoder && s.spaceDecoder);
        assert(s.lockpick && s.coin && s.sunglasses && !s.flashlight && !s.cameraActive);
        assert(!s.reload && !s.collected && !s.failed && !s.exit);
        assert(script::done(5030) && script::has(5999));
    };
    assert(enter(6,Entry::Continue));
    verify();
    s.health=0;s.failed=true;s.ammo[3]=0;s.coin=false;
    script::objective("completed",5999);
    assert(enter(6,Entry::Retry));
    verify();
    char tmp[]="build/tests/slot-XXXXXX";
    assert(mkdtemp(tmp));
    std::string folder=std::string(tmp)+"/";
    mission::Saves saves;
    assert(saves.write(folder,mission::entrance()));
    auto other=mission::entrance();
    other.health=21;
    assert(saves.write(folder,other));
    mission::Saves restored;
    restored.read(folder);
    assert(restored.latest.serial==2 && restored.latest.player.health==21);
    auto second=saves.path(folder,2);
    FILE* f=fopen(second.c_str(),"r+b");
    assert(f && !fseek(f,12,0) && fputc(20,f)!=EOF && !fclose(f));
    restored.read(folder);
    assert(restored.latest.serial==1 && restored.latest.player.health==37);
    f=fopen(second.c_str(),"wb");
    assert(f && fputc(1,f)!=EOF && !fclose(f));
    restored.read(folder);
    assert(restored.latest.serial==1);
    other.gun=4;assert(other.valid());
    other.gun=5;
    assert(!restored.write(folder,other) && restored.failed);
    assert(enter(6,Entry::Fresh) && s.health==100 && !script::has(5999));
    assert(!enter(5,Entry::Fresh,&restored.latest.player));
    assert(enter(6,Entry::Fresh,&restored.latest.player));
    verify();
    script::receive("player","resetinventory");
    mission::frame(.01f,0,false,false,false,false);
    assert(!s.scuba && !s.ammo[4] && !s.reserve[4]);
    assert(!s.weapons && !s.sunglasses && !s.coin && !s.ammo[3] && !s.reserve[3]);
    assert(enter(6,Entry::Retry));
    verify();
    assert(!remove(second.c_str()) && !remove(saves.path(folder,1).c_str()) && !rmdir(tmp));
    fprintf(stderr,"M02S02 -> M02S03 inventory, retry and disk recovery passed\n");
}
// Fixed collision fixture with no movement input. Exercise the same Use
// action as the client, including placement, sound and recovery.
static void scanner_contract(){
    struct World {bool clear=false;bool visible(walk::Point,walk::Point){return clear;}} world;
    mission::SecurityCamera c{};
    float settings[]={0,60,500,-45,45,2,1,1};
    assert(c.configure(0,settings));
    walk::Point front{0,0,100};
    assert(c.covers(front) && !c.covers({0,0,-10}) && !c.covers({0,0,500}));
    assert(!c.update(.125f,front,world) && c.m_fYaw>0 && c.m_eState==c.eStateTurningTo2);
    world.clear=true;
    assert(!c.update(.125f,front,world) && c.m_eState==c.eStateFocusing);
    float yaw=c.m_fYaw;
    world.clear=false;
    for(int i=0;i<12;i++)assert(!c.update(.125f,front,world));
    assert(c.m_eState==c.eStateTurningTo2 && c.m_fYaw==yaw);
    world.clear=true;
    for(int i=0;i<12;i++)assert(!c.update(.125f,front,world));
    assert(c.update(.125f,front,world) && c.m_eState==c.eStateDetected);
    assert(!c.update(.125f,front,world));
    c.message("reset");
    std::vector<walk::Point> bodies{front};
    for(int i=0;i<12;i++)assert(!c.update(.125f,{0,0,-200},world,&bodies));
    assert(c.update(.125f,{0,0,-200},world,&bodies));
    c.message("reset");c.message("gadget 14");
    for(int i=0;i<48;i++)assert(!c.update(.125f,front,world));
    assert(c.disabled && c.m_eState!=c.eStateDetected);
}

// Authored cover nodes of M05S03. The guard starts on the node and the
// player stands in front of it, so only the cover strategy moves the guard.
static void cover_steps(walk::Collision& map,float* camera,float dt){
    using State=mission::CoverState;
    auto& s=mission::s;
    const float saved[]={camera[0],camera[1],camera[2],camera[3]};
    int health=s.health,serial=0;
    // Yaw points along the cover. side is the PC right vector: a rolled
    // node steps to the opposite side of its yaw.
    struct {const char* node;walk::Point pos;float yaw;int side,model;} cases[]={
        {"1cover3",{7520,160,2496},.158825f,1,3},
        {"1cover1",{7520,160,2976},2.949606f,-1,3},
        {"4cover18",{8192,160,3840},0,0,3},
        {"1cover1",{7520,160,2976},2.949606f,-1,0},
    };
    for(auto& test:cases)for(int offset:test.side?std::vector<int>{0}:std::vector<int>{-60,60}){
        float fx=sinf(test.yaw),fz=cosf(test.yaw);
        camera[0]=test.pos.x+fx*350+fz*offset;camera[1]=test.pos.y;camera[2]=test.pos.z+fz*350-fx*offset;
        auto here=test.pos;map.placeHuman(here,45);
        std::string name="step"+std::to_string(++serial);
        s.actors.push_back({name,here,here,test.model,2});
        auto index=s.actors.size()-1;
        script::receive(name.c_str(),"targetplayer");
        script::receive(name.c_str(),("attackfromcover dest="+std::string(test.node)).c_str());
        float side=test.side?test.side:offset<0?-1.f:1.f;
        int cycles=0,last=State::eCovered;
        float peak=0;
        for(int i=0;i<int(40/dt) && cycles<3;i++){
            s.health=100000;s.failed=false;
            mission::frame(dt,0,false,false,false,false);
            auto& a=s.actors[index];
            assert(a.tactic.node>=0);
            if(!a.tactic.path.arrived)continue;
            a.tactic.elapsed=0; // keep the node past its 15 second limit
            auto& c=a.tactic.cover;
            assert(c.corner() && !a.tactic.duck);
            float x=a.pos.x-test.pos.x,z=a.pos.z-test.pos.z;
            float out=(x*fz-z*fx)*side;
            peak=std::max(peak,out);
            mission::client::publish(s.actors);
            auto& e=mission::client::entities()[index];
            if(test.model!=3)assert(e.motion==-1);
            if(c.m_eState!=last){
                if(c.m_eState==State::eUncovered){
                    // The movement tables end 45.3 and 51.4 units away.
                    assert(fabsf(out-(c.right?45.3f:51.4f))<2.5f);
                    if(test.model==3)assert(e.motion==10+c.right || e.motion==12+c.right);
                }
                if(c.m_eState==State::eUncovering && test.model==3)assert(e.motion==6+c.right);
                if(c.m_eState==State::eCovering && test.model==3)assert(e.motion==8+c.right);
                if(c.m_eState==State::eCovered){
                    ++cycles;
                    assert(hypotf(x,z)<2.5f);
                    if(test.model==3)assert(e.motion==5);
                }
                last=c.m_eState;
            }
        }
        fprintf(stderr,"%s side %+.0f model %d dt %.3f: %d cycles, step %.1f\n",test.node,side,test.model,dt,cycles,peak);
        assert(cycles==3);
        script::receive(name.c_str(),"remove");mission::frame(dt,0,false,false,false,false);
    }
    // Blind fire stays crouched, covers itself to reload and never moves.
    walk::Point here{8608,32,2272};map.placeHuman(here,45);
    camera[0]=here.x+350*sinf(5.187119f);camera[1]=32;camera[2]=here.z+350*cosf(5.187119f);
    s.actors.push_back({"blind",here,here,3,2});
    auto index=s.actors.size()-1;
    script::receive("blind","targetplayer");
    script::receive("blind","attackfromcover dest=2cover2");
    mission::frame(dt,0,false,false,false,false);
    s.actors[index].tactic.cover.kind=State::Blind;
    unsigned seen=0;
    for(int i=0;i<int(12/dt);i++){
        s.health=100000;s.failed=false;
        mission::frame(dt,0,false,false,false,false);
        auto& a=s.actors[index];
        if(a.tactic.node<0 || a.tactic.cover.kind!=State::Blind)break;
        if(!a.tactic.path.arrived)continue;
        assert(a.tactic.duck && hypotf(a.pos.x-8608,a.pos.z-2272)<2.5f);
        mission::client::publish(s.actors);
        seen|=1u<<mission::client::entities()[index].motion;
    }
    assert((seen&(1u<<4)) && (seen&(1u<<14)) && (seen&(1u<<15)) && (seen&(1u<<16)) && (seen&(1u<<17)));
    assert(s.actors[index].burst.rounds<10 || s.actors[index].burst.reserve!=40);
    // A shot passing nearby keeps the guard covered. A distant one does not.
    for(float miss:{40.f,400.f}){
        // A guard cannot request the node it already holds.
        script::receive("blind","idle");
        script::receive("blind","attackfromcover dest=2cover2");
        mission::frame(dt,0,false,false,false,false);
        for(int i=0;i<int(4/dt);i++){
            auto p=s.actors[index].pos;
            s.lastFire.fTime=s.time;s.lastFire.nWeaponId=0;
            s.lastFire.vFiredPos={p.x-500,p.y,p.z+miss};
            s.lastFire.vImpactPos={p.x+500,p.y,p.z+miss};
            s.health=100000;s.failed=false;
            mission::frame(dt,0,false,false,false,false);
            auto& t=s.actors[index].tactic;
            if(miss<100 && t.path.arrived)assert(t.cover.m_eState==State::eCovered);
            if(t.open)break;
        }
        fprintf(stderr,"Shot at %.0f units: open %d\n",miss,s.actors[index].tactic.open);
        assert(s.actors[index].tactic.open==(miss>100));
    }
    script::receive("blind","remove");mission::frame(dt,0,false,false,false,false);
    s.lastFire.nWeaponId=-1;
    s.health=health;s.failed=false;
    std::copy(saved,saved+4,camera);
    fprintf(stderr,"Corner steps, blind fire and suppression verified at dt %.3f\n",dt);
}

static void device_actions(const std::string& dir,walk::Collision& map){
    auto f=tmpfile();
    assert(f);
    unsigned count=2;
    walk::Triangle floor[]={
        {{-160,0,-160},{160,0,-160},{160,0,160}},
        {{-160,0,-160},{160,0,160},{-160,0,160}}
    };
    assert(fwrite(&count,4,1,f) && fwrite(floor,sizeof floor,1,f));
    rewind(f);
    assert(map.load(f));fclose(f);
    navigation::load(nullptr,map);
    unsigned char header[173];
    f=fopen((dir+"M10S01.evt").c_str(),"rb");
    assert(f && fread(header,sizeof header,1,f));fclose(f);
    assert(!memcmp(header,"EVTM",4));
    header[169]&=15; // Device fixture excludes the mandatory underwater loadout.
    {
        f=tmpfile();
        assert(f && fwrite(header,sizeof header,1,f));
        auto put=[&](auto v){assert(fwrite(&v,sizeof v,1,f));};
        auto text=[&](std::string value){
            put((unsigned short)value.size());
            assert(fwrite(value.data(),value.size(),1,f));
        };
        put((unsigned short)0);
        for(unsigned j=0;j<3;j++){
            char name[48]="timer0",type[40]="Trigger";
            if(!j)strcpy(name,"timer0 with spaces");
            name[5]+=j;
            assert(fwrite(name,sizeof name,1,f) && fwrite(type,sizeof type,1,f));
            put(walk::Point{});put(0.f);put(1u);put(1u);
            put(0);put(walk::Point{});put(0u);
            put(j==2?0.f:.25f);put(0.f);put(.5f);put(.5f);put((unsigned char)(j==2));
            text("msg player (objective add "+std::to_string(5980+j)+")");
        }
        rewind(f);
        float view[]={0,45,0,0};
        assert(mission::begin(f,32,map,view));fclose(f);
        auto tick=[](){mission::frame(.125f,0,false,false,false,false);};
        script::run("msg ((timer0 with spaces)) trigger");script::receive("timer1","trigger");tick();
        script::run("msg ((timer0 with spaces)) trigger");script::receive("timer1","remove");tick();
        assert(!script::has(5980) && !script::has(5981));
        tick();assert(script::has(5980) && !script::has(5981));
        tick();assert(!script::has(5982));
        tick();assert(script::has(5982) && !script::has(5981));
        fprintf(stderr,"Delayed, repeated, removed and periodic trigger dispatch verified\n");
    }
    {
        f=tmpfile();
        assert(f && fwrite(header,sizeof header,1,f));
        auto put=[&](auto v){assert(fwrite(&v,sizeof v,1,f));};
        auto text=[&](std::string value){
            put((unsigned short)value.size());
            assert(fwrite(value.data(),value.size(),1,f));
        };
        put((unsigned short)0);
        for(bool alarm:{false,true}){
            char name[48]="node",type[40]="AINode";
            if(alarm){strcpy(name,"bell");strcpy(type,"Alarm");}
            assert(fwrite(name,sizeof name,1,f) && fwrite(type,sizeof type,1,f));
            put(walk::Point{110,45,40});put(0.f);put(1u);put(unsigned(alarm));
            put(0);put(walk::Point{});put(0u);
            if(alarm){put((unsigned char)0);text("msg player (objective add 5996)");}
            else {text("bell");put((unsigned char)0);}
        }
        rewind(f);
        float view[]={0,45,0,0};
        assert(mission::begin(f,32,map,view));fclose(f);
        auto& s=mission::s;
        s.gun=0;s.weapons=1;s.ammo[0]=4;
        s.actors.push_back({"victim",{0,45,55},{0,45,55},3,1});
        s.actors.push_back({"witness",{-90,45,55},{-90,45,55},3,2});
        s.actors.push_back({"removed",{120,45,120},{120,45,120},3,2});
        s.actors.push_back({"partner",{-110,45,95},{-110,45,95},3,2});
        auto& partner=s.actors.back();
        partner.senseGroup=7;partner.vision.enabled=false;
        partner.bodySense.groupFirst="msg player (objective add 5993)";
        auto& witness=s.actors[1];
        witness.senseGroup=7;
        witness.yaw=1.5707963f;
        witness.vision.enabled=false;
        witness.bodySense.radius=500;witness.bodySense.delay=.3f;
        witness.bodySense.first="sound alarm";
        auto tick=[](){mission::frame(.05f,0,false,false,false,false);};
        walk::Leaf wall{};
        wall.data.solid=true;wall.data.box={{-44,0,20},{-42,150,90}};
        map.doors.push_back(wall);
        script::receive("removed","remove");
        assert(mission::frame(.05f,0,true,false,false,false)==0);
        assert(s.actors[0].body && !s.actors[2].body && !s.actors[2].hp);
        mission::client::publish(s.actors);
        assert(mission::client::entities()[0].body && !mission::client::entities()[2].body);
        for(int i=0;i<12;i++)tick();
        assert(!witness.bodySense.pending && witness.bodySense.seen.none());
        map.doors.pop_back();
        for(int i=0;i<4;i++)tick();
        assert(witness.bodySense.pending && !script::has(5996) && !script::has(5993));
        for(int i=0;i<6;i++)tick();
        assert(witness.bodySense.seen.test(0) && witness.bodySense.alarm=="bell");
        assert(partner.bodySense.seen.test(0) && partner.reacted && script::has(5993));
        assert(!script::has(5996));
        for(int i=0;i<120 && !script::has(5996);i++)tick();
        assert(script::has(5996) && witness.pos.x>58);
        script::objective("remove",5996);
        script::receive("bell","activate");tick();
        assert(!script::has(5996));
        // A second witness must investigate the body, not the unseen player.
        s.actors.push_back({"second",{-100,45,55},{-100,45,55},3,2});
        auto& second=s.actors.back();
        second.vision.enabled=false;second.yaw=1.5707963f;
        second.bodySense.radius=500;second.bodySense.delay=.3f;
        second.bodySense.first="nothing";second.bodySense.normal="investigate and search";
        for(int i=0;i<10;i++)tick();
        assert(second.bodySense.seen.count()==1 && second.search>0);
        assert(second.lastSeen.z==55 && second.pos.x>-100 && !second.seesPlayer);
        for(int i=0;i<100;i++)tick();
        assert(!second.bodySense.pending && second.search<=0);
        s.powder=true;
        mission::frame(.05f,0,false,false,false,true);
        assert(!s.actors[0].body && !s.powder);
        fprintf(stderr,"Body sight delay, obstruction, alarm arrival, removal and decay verified\n");
    }
    {
        f=tmpfile();
        assert(f && fwrite(header,sizeof header,1,f));
        unsigned short zero=0;
        assert(fwrite(&zero,2,1,f));
        rewind(f);
        float view[]={0,45,0,0};
        assert(mission::begin(f,32,map,view));fclose(f);
        auto& s=mission::s;
        assert(s.fireSounds[0].nAIFireSoundRadius==2000 && !s.fireSounds[0].integrated);
        assert(s.fireSounds[1].nAIFireSoundRadius==1500 && !s.fireSounds[1].integrated);
        assert(s.fireSounds[2].nAIFireSoundRadius==2000 && !s.fireSounds[2].integrated);
        assert(s.fireSounds[3].nAIFireSoundRadius==64 && s.fireSounds[3].integrated);
        auto guard=[&](float x,int group){
            s.actors.push_back({"listener",{x,45,0},{x,45,0},3,2});
            auto& a=s.actors.back();
            a.senseGroup=group;a.vision.enabled=false;
            a.hearing.enabled=1;a.hearing.radius=20;a.hearing.delay=.3f;
            a.hearing.first="attack";a.hearing.normal="msg player (objective add 5994)";
            a.hearing.groupFirst="msg player (objective add 5995)";
        };
        guard(24,0);guard(-110,0);guard(100,1);guard(-120,0);
        auto& near=s.actors[0];
        auto& peer=s.actors[1];
        auto& other=s.actors[2];
        auto& busy=s.actors[3];
        busy.stimulation=1;
        s.gun=3;s.weapons=9;s.ammo[0]=s.ammo[3]=3;
        auto tick=[](bool fire=false){return mission::frame(.05f,0,fire,false,false,false);};
        assert(tick(true)==3 && s.lastFire.bSilenced);
        assert(near.hearing.pending.serial==1 && !peer.hearing.pending.serial);
        assert(!script::has(5995) && !near.reacted);
        for(int i=0;i<6;i++)tick();
        assert(near.target=="player" && near.lastSeen.z==0 && !near.seesPlayer);
        assert(script::has(5995) && peer.reacted && !busy.reacted && !other.reacted);
        script::objective("remove",5995);
        for(int i=0;i<24;i++)tick();
        assert(!script::has(5995) && !script::has(5994));
        other.hearing.radius=500;
        tick();
        assert(!other.hearing.pending.serial && !other.reacted);
        s.gun=0;s.cooldown=0;
        assert(tick(true)==0 && !s.lastFire.bSilenced);
        for(int i=0;i<6;i++)tick();
        assert(script::has(5994) && other.reacted && other.hearing.recorded==2);
        fprintf(stderr,"Silenced range, delayed hearing, expiration and AIGroup reactions verified\n");
    }
    {
        f=tmpfile();
        assert(f && fwrite(header,sizeof header,1,f));
        unsigned short zero=0;
        assert(fwrite(&zero,2,1,f));
        rewind(f);
        float view[]={0,45,0,0};
        assert(mission::begin(f,32,map,view));fclose(f);
        auto& s=mission::s;
        auto tick=[](float dt,bool fire=false,bool reload=false){
            return mission::frame(dt,0,fire,reload,false,false);
        };
        map.liquids.push_back({{-160,0,-160},{160,100,160}});
        for(int i=0;i<160;i++)tick(.1f);
        assert(s.air==0 && s.health>=94 && s.health<=96);
        script::receive("player","acquiregear SCUBA Gear");
        script::receive("player","acquireweapon SpearGun");
        int health=s.health;
        for(int i=0;i<26;i++)tick(.1f);
        assert(s.scuba && s.air==100 && s.health==health && s.gun==4);
        s.actors.push_back({"diver",{0,45,140},{0,45,140},21,2});
        s.actors.back().senses=false;
        walk::Leaf wall{};
        wall.data.solid=true;wall.data.box={{-30,0,90},{30,120,91}};
        map.doors.push_back(wall);
        assert(tick(.01f,true)==12 && s.spears.size()==1 && s.ammo[4]==0);
        assert(fabsf(s.spears[0].pos.z-30)<.01f);
        tick(.05f);
        assert(s.spears.empty() && s.actors[0].hp==2);
        map.doors.pop_back();
        tick(.01f,false,true);
        for(int i=0;i<23;i++)tick(.1f);
        assert(s.ammo[4]==1 && s.reserve[4]==8);
        assert(tick(.01f,true)==12 && s.actors[0].hp==2);
        tick(.05f);
        assert(s.spears.empty() && s.actors[0].body);
        s.actors.push_back({"enemy",{0,45,145},{0,45,145},21,2});
        auto& enemy=s.actors.back();
        enemy.yaw=3.14159265f;enemy.timer=0;enemy.stimulation=1;
        tick(.01f);
        assert(s.spears.size()==1 && s.spears.front().hostile);
        tick(.06f);
        assert(s.spears.empty() && s.health==health-80);
        map.liquids.clear();
        fprintf(stderr,"Oxygen, recovery, spear travel, wall blocking, reload and impact verified\n");
    }
    float camera[]={0,45,0,0};
    for(unsigned tool:{15,22,27}){
        f=tmpfile();
        assert(f);
        auto put=[&](auto v){assert(fwrite(&v,sizeof v,1,f));};
        assert(fwrite(header,sizeof header,1,f));put((unsigned short)0);
        char name[48]="device",type[40]="Lock";
        if(tool==15)strcpy(type,"KeyPad");
        assert(fwrite(name,sizeof name,1,f) && fwrite(type,sizeof type,1,f));
        put(walk::Point{0,70,60});put(0.f);put(1u);put(1u);
        put(0);put(walk::Point{});put(0u);put((unsigned char)3);
        if(tool==15)put((unsigned char)0);
        else{put((unsigned char)tool);put((unsigned char)1);}
        put(1.f);put(1.f);
        std::string command="msg player (objective add 5999)";
        put((unsigned short)command.size());
        assert(fwrite(command.data(),command.size(),1,f));
        rewind(f);
        assert(mission::begin(f,32,map,camera));
        fclose(f);
        auto& s=mission::s;
        auto tick=[&](bool use){
            mission::Action input{};
            input.use=use;
            return mission::simulate(map,camera,.05f,input);
        };
        tick(false);
        assert(!script::has(5999));
        if(tool==15){
            assert(!strcmp(s.hint,"X  Attach Code Breaker") && (s.hiddenProps&8));
            tick(true);
            assert(!s.decoder && s.deciphering==1 && !(s.hiddenProps&8));
            for(int j=0;j<15;j++)tick(false);
            assert(s.decoderVolume>0 && !script::has(5999));
            for(int j=0;j<8;j++)tick(false);
            assert(!s.decoderVolume && !s.deciphering && script::has(5999));
            tick(true);
            assert(s.decoder && (s.hiddenProps&8));
        }else{
            int sound=tick(true);
            assert(sound==(tool==22?5:6) && s.gadget==mission::Gadget::Lighter);
            assert(s.gadgetMotion==(tool==22?1:2) && (s.hiddenProps&8));
            tick(false);assert(script::has(5999));
        }
    }
    // A stationary client faces a single camera in the flat test world.
    auto& s=mission::s;
    auto& c=s.cameras.emplace_back();
    float settings[]={0,0,0,0,0,0,0,0};
    assert(c.configure(0,settings));
    auto p=mission::eye();
    c.pos={p.x,p.y,p.z+130};
    s.pickCooldown=0;s.disablers=2;
    auto use=[](float pitch){return mission::frame(.05f,pitch,false,false,false,true);};
    assert(use(0)!=8 && !c.disabled);
    c.pos.z=p.z+60;
    assert(use(.5f)!=8 && !c.disabled);
    walk::Leaf wall{};
    wall.data.solid=true;wall.data.box={{-30,0,25},{30,120,28}};
    map.doors.push_back(wall);
    assert(use(0)!=8 && !c.disabled);
    map.doors.pop_back();
    assert(use(0)==8 && c.disabled && s.disablers==1 && s.gadget==mission::Gadget::Disabler);
    assert(use(0)!=8 && s.disablers==1);
    c.damageCommand="msg player (objective add 5997)";
    c.deathCommand="msg player (objective add 5998)";
    s.equip(mission::Gadget::None);
    s.weapons=1;s.gun=0;s.ammo[0]=3;
    auto fire=[](){mission::s.cooldown=0;return mission::frame(.05f,0,true,false,false,false);};
    assert(fire()==0 && !c.broken() && !script::has(5998));
    c.destructible=true;
    assert(fire()==0 && c.broken() && script::has(5997) && script::has(5998));
    c.message("reset");
    script::objective("remove",5998);
    assert(fire()==0 && c.broken() && !script::has(5998));
    // Only the client fire input varies in this stationary flat-world fixture.
    s.zip.hooks.push_back({{0,45,210},{17,16,17},400});
    s.zip.hooks.push_back({{0,45,195},{17,16,17},400});
    s.zip.owned=true;s.equip(mission::Gadget::Zipcord);
    mission::Action input{};
    auto tick=[&](bool down){
        input.fire=down;input.pitch=-.15f;
        return mission::simulate(map,camera,.05f,input);
    };
    map.doors.push_back(wall);
    assert(tick(true)==10 && s.zip.active<0);
    map.doors.pop_back();
    assert(tick(true)<0 && s.zip.active<0);
    tick(false);
    assert(tick(true)==9 && s.zip.active==1 && fabsf(camera[2]-20)<.01f);
    assert(tick(true)<0 && s.zip.active==1 && fabsf(camera[2]-40)<.01f);
    tick(false);
    assert(s.zip.active==1 && fabsf(camera[2]-60)<.01f);
    tick(true);
    assert(s.zip.active<0 && fabsf(camera[2]-60)<.01f);
    for(int j=0;j<20;j++)tick(false);
    assert(tick(true)==9);
    wall.data.box={{-30,0,100},{30,120,101}};
    map.doors.push_back(wall);
    for(int j=0;j<4;j++)tick(false);
    assert(camera[2]<=88 && s.zip.active==1);
    map.doors.pop_back();
    for(int j=0;j<8;j++)tick(false);
    assert(s.zip.active<0 && camera[2]>=117 && camera[2]<=122);
    // A vertical lift must stop below a low ceiling even at a large frame step.
    mission::Zipcord lift;
    lift.owned=true;
    lift.hooks.push_back({{0,285,0},{34,32,34},400});
    float body[]={0,45,0,0};
    assert(lift.trigger(map,{0,70,0},0,1.55f,true,.05f)==9);
    wall.data.box={{-30,130,-30},{30,132,30}};
    map.doors.push_back(wall);
    lift.pull(map,body,.3f);
    assert(body[1]>85 && body[1]<=90 && map.body.airborne);
    map.doors.pop_back();
    lift.pull(map,body,.3f);
    assert(body[1]>=179 && body[1]<=184 && lift.active<0);
    map.advance(body,0,0,.1f,false);
    assert(body[1]<179);
    fprintf(stderr,"Zipcord aim, button edges, speed, obstruction and release verified\n");
    fprintf(stderr,"Camera disabler, occlusion and damage commands verified\n");
    fprintf(stderr,"Use actions for decoder, lighter and welder verified\n");
}
int main(){
    scanner_contract();
    unsigned hooks=0,zipScenes=0;
    mission::Vision vision;
    walk::Point origin{};
    assert(vision.covers(origin,{0,0,500},0,false));
    assert(!vision.covers(origin,{0,0,-10},0,true));
    assert(!vision.covers(origin,{500,0,10},0,false));
    assert(vision.covers(origin,{200,0,10},0,false));
    assert(vision.covers(origin,{500,0,10},0,true));
    assert(!vision.covers(origin,{0,0,1500},0,false));
    assert(!vision.covers(origin,{0,400,400},0,false));
    assert(vision.covers(origin,{1600,0,0},1.57f,true));
    vision.enabled=0;
    assert(!vision.covers(origin,{0,0,200},0,true));
    campaign::Catalog catalog;
    std::string dir="build/data/NOLF10001/";
    FILE* f=fopen((dir+"campaign.bin").c_str(),"rb");
    assert(catalog.load(f));
    fclose(f);
    check_catalog_errors(catalog);
    assert(catalog.next(0)==1 && catalog.next(3)==52 && catalog.next(48)==-1);
    static walk::Collision map;
    int errors=0,volumes=0,patrols=0,traversed=0;
    bool berlinVerified=false;
    for(auto& row:catalog.scenes){
        std::string path=dir+levels[row.level];
        float camera[4];
        f=fopen((path+".bin").c_str(),"rb");
        assert(f && !fseek(f,4,0) && fread(camera,4,4,f)==4);
        fclose(f);
        f=fopen((path+".col").c_str(),"rb");
        assert(f && map.load(f));
        fclose(f);
        f=fopen((path+".nav").c_str(),"rb");
        bool nav=navigation::load(f,map);
        if(f)fclose(f);
        volumes+=nav;
        f=fopen((path+".evt").c_str(),"rb");
        assert(f);
        bool training=path.find("T01S03")!=std::string::npos;
        if(training){
            script::objective("completed",5261);
            script::objective("add",5264);
        }
        bool active=mission::begin(f,row.level+1,map,camera,training?script::Entry::Continue:script::Entry::Fresh);
        assert(active && mission::entrance().valid());
        if(training){
            assert(script::done(5261) && script::has(5264));
            script::objective("completed",5264);
            rewind(f);
            assert(mission::begin(f,row.level+1,map,camera,script::Entry::Retry));
            assert(script::done(5261) && script::has(5264) && !script::done(5264));
        }
        fclose(f);
        auto& s=mission::s;
        hooks+=s.zip.hooks.size();zipScenes+=bool(mission::entrance().items&16384);
        for(auto& hook:s.zip.hooks){
            float scale=path.find("M10S02")!=std::string::npos?2:1;
            assert(hook.speed==400 && hook.dims.x==17*scale && hook.dims.y==16*scale && hook.dims.z==17*scale);
        }
        if(path.find("M02S01")!=std::string::npos){
            int group=-1,count=0;
            for(auto& a:s.actors)if(a.name=="enemy2" || a.name=="enemy3"){
                if(!count)group=a.senseGroup;
                assert(group>=0 && group==a.senseGroup);
                ++count;
            }
            assert(count==2);
        }
        if(path.find("M02S03")!=std::string::npos){
            auto guard=std::find_if(s.actors.begin(),s.actors.end(),[](auto& a){return a.name=="enemy1";});
            assert(guard!=s.actors.end() && guard->bodySense.radius>0);
            assert(guard->hearing.enabled && guard->hearing.first=="sound alarm");
            assert(guard->hearing.groupFirst=="attack from vantage");
            assert(guard->bodySense.first=="sound alarm" && guard->bodySense.normal=="investigate and search");
            assert(fabsf(guard->bodySense.delay-.3f)<.001f);
        }
        if(path.find("M13S02")!=std::string::npos){
            // The chapter issues a Zipcord but GameStartPoint strips it on entry.
            assert((mission::entrance().items&16384) && !s.zip.owned);
        }
        if(path.find("M09S0")!=std::string::npos)assert(s.disablers==5);
        for(auto& c:s.cameras){
            bool protectedCamera=path.find("T08S01")!=std::string::npos || path.find("T02S01")!=std::string::npos;
            assert(c.destructible!=protectedCamera);
        }
        // Copies exercise server AI independently. No player or campaign
        // progress is simulated by these isolated route tests.
        for(auto a:s.actors)if(a.patrol.nodes.size()>=2){
            ++patrols;
            const auto original=a.patrol.nodes;
            const auto doors=map.doors;
            bool berlin=path.find("M02S02")!=std::string::npos && a.name=="stasi1";
            if(berlin){
                assert(fabsf(a.yaw-4.88692f)<.001f && original.size()==3);
                assert(a.vision.distance==768 && a.vision.nearDistance==256);
            }
            unsigned visits=0;
            for(int j=0;j<4800 && !a.patrol.nodes.empty() && visits<original.size()+1;j++){
                auto previous=a.pos;
                a.patrol.update(a,.05f);
                assert(hypotf(a.pos.x-previous.x,a.pos.z-previous.z)<6);
                for(auto& d:map.doors)if(d.open && !d.notified){
                    d.update(.05f,a.pos);d.openedEvent();
                }
                if(a.patrol.arrivals==visits)continue;
                int index=a.patrol.m_iDirNode;
                int expected=visits<original.size()?int(visits):a.patrol.m_bCircle?0:int(original.size())-2;
                assert(index==expected && a.patrol.m_fWaitTimer>=3 && a.patrol.m_fWaitTimer<=6);
                auto dest=original[index].pos;
                assert(hypotf(a.pos.x-dest.x,a.pos.z-dest.z)<=2);
                ++visits;
                if(berlin){
                    a.patrol.update(a,.05f);
                    assert(a.patrol.arrived && fabsf(a.yaw-original[index].yaw)<.001f);
                }
            }
            std::copy(doors.begin(),doors.end(),map.doors.begin());
            if(berlin){assert(visits==4);berlinVerified=true;}
            if((row.level==4 && a.name=="enemy4") || (row.level==6 && a.name=="guard11") ||
               (row.level==17 && a.name=="guard6") || (row.level==30 && a.name=="guard10") ||
               (row.level==41 && a.name=="guard4"))assert(visits>=original.size());
            if(visits>=original.size())++traversed;
            else fprintf(stderr,"Unfinished patrol %s %s %u/%zu\n",levels[row.level],a.name.c_str(),visits,original.size());
        }
        if(mission::inCinema()){
            float x=camera[0],z=camera[2];
            mission::simulate(map,camera,1.f/60,{1,1,camera[3]});
            assert(!s.exit && !s.failed && x==camera[0] && z==camera[2]);
            mission::Action skip{};
            skip.use=1;
            mission::simulate(map,camera,1.f/60,skip);
        }
        if(path.find("T01S01")!=std::string::npos){
            assert(s.exit && !s.failed && !mission::inCinema());
        }
        if(path.find("T01S02")!=std::string::npos){
            assert(!s.exit && s.goal==5261 && !script::has(5263));
            assert(fabsf(camera[0]-800)<33 && fabsf(camera[2]+1664)<33);
        }
        if(active)for(int i=0;i<60;i++)mission::simulate(map,camera,1.f/60,{0,0,camera[3]});
        if(path.find("M05S03")!=std::string::npos){
            auto guard=std::find_if(s.actors.begin(),s.actors.end(),[](auto& a){return a.name=="stairboy";});
            assert(guard!=s.actors.end() && guard->pos.x==4800 && !guard->senses);
            auto tick=[](){mission::frame(.125f,0,false,false,false,false);};
            float x=camera[0],y=camera[1],z=camera[2];
            script::receive("stairboy","teleport missing_point");tick();
            assert(guard->pos.x==4800 && guard->pos.z==3200);
            script::receive("alert2","trigger");tick();tick();
            assert(guard->pos.x==4800 && !guard->senses);
            tick();
            fprintf(stderr,"M05S03 stairboy at %.2f %.2f %.2f yaw %.4f\n",guard->pos.x,guard->pos.y,guard->pos.z,guard->yaw);
            assert(guard->pos.x==8320 && fabsf(guard->pos.y+83)<.001f && guard->pos.z==4352 && guard->senses && guard->target=="player");
            assert(fabsf(guard->yaw-1.579523f)<.001f);
            assert(camera[0]==x && camera[1]==y && camera[2]==z);
            fprintf(stderr,"M05S03 vantage node %d, steps %zu\n",guard->tactic.node,guard->tactic.path.steps.size());
            assert(guard->tactic.node>=0 && guard->tactic.vantage);
            auto first=guard->tactic.node;
            for(int j=0;j<180 && guard->tactic.node==first && !guard->tactic.path.arrived;j++)
                mission::frame(.05f,0,false,false,false,false);
            fprintf(stderr,"M05S03 vantage arrival %d at %.1f %.1f %.1f\n",guard->tactic.node,guard->pos.x,guard->pos.y,guard->pos.z);
            assert(guard->tactic.path.arrived && guard->tactic.node==first);
            assert(fabsf(guard->pos.x-8512)<2 && fabsf(guard->pos.z-4544)<2);
            float startYaw=guard->yaw;
            script::receive("stairboy","senses 0");
            script::receive("stairboy","facedir 0,1,1");tick();
            assert(guard->tactic.node<0);
            float turnTime=(1-cosf(startYaw))*.25f+.00001f;
            float delta=atan2f(-sinf(startYaw),cosf(startYaw));
            assert(fabsf(guard->yaw-startYaw-delta*sqrtf(std::min(1.f,.125f/turnTime)))<.001f);
            for(int j=0;j<4;j++)tick();
            assert(cosf(guard->yaw)>.999999f);
            script::receive("stairboy","facetarget");
            for(int j=0;j<5;j++)tick();
            float expected=atan2f(x-guard->pos.x,z-guard->pos.z);
            assert(cosf(expected-guard->yaw)>.99999f);
            // Isolated guard fixtures at the authored 2cover2 node. The
            // player remains at the original scene entrance throughout.
            for(auto name:{"cover_a","cover_b"}){
                walk::Point here{8608,32,2272};
                map.placeHuman(here,45);
                s.actors.push_back({name,here,here,3,2});
                script::receive(name,"targetplayer");
                script::receive(name,"attackfromcover dest=2cover2");
            }
            tick();tick();
            auto& firstGuard=s.actors[s.actors.size()-2];
            auto& second=s.actors.back();
            fprintf(stderr,"Cover reservation %d %d duck %d\n",firstGuard.tactic.node,second.tactic.node,firstGuard.tactic.duck);
            assert(firstGuard.tactic.node>=0 && firstGuard.tactic.duck && second.tactic.node!=firstGuard.tactic.node);
            int reserved=firstGuard.tactic.node;
            for(int j=0;j<20 && firstGuard.tactic.duck;j++)tick();
            assert(firstGuard.tactic.open && !firstGuard.tactic.duck);
            script::receive("cover_a","remove");
            script::receive("cover_b","attackfromcover dest=2cover2");
            tick();
            assert(!firstGuard.hp && second.tactic.node==reserved);
            assert(camera[0]==x && camera[1]==y && camera[2]==z);
            script::receive("cover_b","remove");tick();
            for(float dt:{1.f/60,.125f})cover_steps(map,camera,dt);
            assert(camera[0]==x && camera[1]==y && camera[2]==z);
        }
        if(path.find("M06S03")!=std::string::npos){
            assert(map.body.swimming && s.scuba && s.air==100 && s.actors.size()==10);
            for(auto& a:s.actors)assert(a.model==21 && !a.senses);
            for(int j=0;j<4;j++)mission::simulate(map,camera,1.f/60,{0,0,camera[3]});
            assert(s.gun==4 && s.ammo[4]==1 && s.reserve[4]==9);
            script::receive("allhell","trigger");
            mission::frame(.01f,0,false,false,false,false);
            for(auto& a:s.actors)assert(a.senses);
            auto& first=s.actors.front();
            assert(first.name=="froga" && first.pos.x==1792 && first.pos.y==640 && first.pos.z==-1536);
            fprintf(stderr,"M06S03 SCUBA, delayed SpearGun and AllHell activation verified\n");
        }
        if(path.find("M10S01")!=std::string::npos)assert(s.gun==4 && (s.weapons&16) && s.scuba && s.reserve[4]==19);
        if(path.find("M14S02")!=std::string::npos){
            float initial=camera[1];
            script::receive("lift1","trigger");
            for(int i=0;i<35;i++)mission::simulate(map,camera,1.f/60,{0,0,camera[3]});
            assert(fabsf(camera[1]-initial-100)<.1f);
        }
        if(row.level>=4 && s.goal)assert(*script::label(s.goal));
        printf("%s active=%d ground=%d nav=%d actors=%zu goal=%d exit=%d fail=%d\n",levels[row.level],active,s.grounded,nav,s.actors.size(),s.goal,s.exit,s.failed);
        fflush(stdout);
        errors+=!active || s.failed || (s.exit && path.find("T01S01")==std::string::npos);
        if(training){
            unsigned observers=0;
            for(auto& actor:s.actors)observers+=(actor.reactions&120)!=0;
            assert(observers==4);
            bool loyd=false;
            for(auto& actor:s.actors)if(actor.name=="loyd" && actor.model==10)loyd=true;
            assert(loyd);
            // Exercise the real DAT hooks independently of the pad playthrough.
            script::receive("stealth1completeconv","on");
            auto tick=[](){mission::frame(1.f/60,0,false,false,false,false);};
            tick();tick();
            assert(s.voice==13436 && !s.subtitle.empty() && !script::has(5269));
            for(int i=0;i<1800 && s.voice==13436;i++)tick();
            assert(s.voice==13699 && script::has(5269));
            script::receive("stealth2completeconv","on");
            tick();tick();
            assert(!script::has(5270));
            for(int i=0;i<1800 && !script::has(5270);i++)tick();
            assert(script::has(5270) && !s.failed && !s.exit);
            script::receive("weaponchoice","on");tick();tick();
            assert(s.choices.size()==4 && s.subtitle.find("weapon")!=std::string::npos);
            s.selection=2;
            mission::frame(.01f,0,false,false,false,true);
            tick();
            assert(s.choices.empty() && s.voice==10117);
            for(int j=0;j<135;j++)tick();
            script::receive("delislegunequip","trigger");tick();
            assert(s.gun==3 && s.capacity[3]==10);
            assert(mission::frame(.01f,0,true,false,false,false)==3 && s.ammo[3]==9);
            script::receive("player","acquireweapon revolver");tick();
            assert(s.gun==2 && s.capacity[2]==5);
            script::receive("targakf","on");
            for(int j=0;j<60;j++)tick();
            auto findTarget=[&]()->walk::Leaf*{
                for(auto& d:map.doors)if(!strcmp(d.data.name,"targeta"))return &d;
                return nullptr;
            };
            auto target=findTarget();
            assert(target && fabsf(target->offset.x-70)<.1f && fabsf(target->offset.z+24)<.1f);
            float contact=0;
            assert(target->intersects({2910,-120,-1300},{2910,-120,-1200},&contact));
            assert(contact>.5f && contact<.55f);
            script::receive("targakf","off");tick();
            assert(!target->offset.x && !target->offset.z);
            auto doorLocked=[&](const char* name){
                for(auto& d:map.doors)if(!strcmp(d.data.name,name))return bool(d.data.locked);
                assert(false);return false;
            };
            assert(!s.collected && doorLocked("trainingdoor5"));
            script::receive("armorremove0","trigger");tick();tick();
            assert(s.collected==(1u<<14));
            for(int j=0;j<180 && doorLocked("trainingdoor5");j++)tick();
            assert(!doorLocked("trainingdoor5"));
            // Separate stationary host fixture for the letter, without a route test.
            float desk[]={1352,-64,416,-1.57079633f};
            f=fopen((path+".evt").c_str(),"rb");
            assert(f && mission::begin(f,row.level+1,map,desk,script::Entry::Fresh));
            fclose(f);
            assert(!s.collected);
            for(int i=0;i<2;i++){
                tick();
                if(mission::inCinema())mission::frame(.01f,0,false,false,false,true);
            }
            tick();
            for(int j=0;j<7;j++){script::receive("pickup2trig","trigger");tick();}
            assert(doorLocked("trainingdoor6"));
            assert(!strcmp(s.hint,"X  Collect intelligence"));
            mission::frame(.01f,0,false,false,false,true);
            assert(s.collected==1 && s.intelText.find("letter")!=std::string::npos);
            tick();tick();
            assert(s.voice==13699 && !doorLocked("trainingdoor6"));
            assert(s.collected==1);
            // Exercise the map's event graph, separately from any playthrough.
            auto send=[&](const char* name,const char* msg="trigger"){
                script::receive(name,msg);tick();tick();
            };
            auto waitFor=[&](auto condition){
                for(int j=0;j<1800 && !condition();++j)tick();
                assert(condition() && !s.failed && !s.exit);
            };
            assert(doorLocked("weapdoor11"));
            for(int j=0;j<4;j++)send("charge1");
            assert(s.charges==1 && doorLocked("weapdoor11"));
            send("charge2");send("charge3");send("charge4");
            assert(s.charges==4 && !doorLocked("weapdoor11"));
            send("stealthconv","on");
            waitFor([&]{return script::has(5268) && !doorLocked("walkdoor1");});
            send("stealthgoal1trig");
            waitFor([&]{return script::has(5269) && !doorLocked("walkdoor2");});
            send("stealthgoal2trig");
            waitFor([&]{return script::has(5270) && !doorLocked("walkdoor3");});
            send("stealthgoal3trig");
            waitFor([&]{return !doorLocked("walkdoor4");});
            send("stealthgoal4trig");
            assert(script::has(5262));
            send("labsetup");
            assert(s.corpse);
            // Independent, stationary DAT fixtures. No pad replay or route.
            auto setup=[&](float* origin){
                f=fopen((path+".col").c_str(),"rb");
                assert(f && map.load(f));fclose(f);
                f=fopen((path+".evt").c_str(),"rb");
                assert(f && mission::begin(f,row.level+1,map,origin,script::Entry::Fresh));
                fclose(f);
                tick();
                if(mission::inCinema())mission::frame(.01f,0,false,false,false,true);
                tick();
            };
            auto use=[](){mission::frame(1.f/60,0,false,false,false,true);};
            float booth[]={2688,-64,-1780,0};
            setup(booth);
            assert(!s.weapons);
            send("player","acquireweapon delisle");
            send("targetswitch","unlock");
            send("targetswitch");
            script::objective("add",5262);
            for(unsigned k=0;k<4;k++){
                walk::Leaf* plate=nullptr;
                for(auto& d:map.doors)if(!strncmp(d.data.name,"target",6) && d.data.name[6]=='a'+k)plate=&d;
                assert(plate);
                waitFor([&]{return mission::distance(plate->offset,{})>.1f;});
                for(int j=0;j<68;++j)tick();
                auto b=plate->data.box;
                auto p=mission::eye();
                float x=(b.lo.x+b.hi.x)*.5f+plate->offset.x-p.x;
                float y=(b.lo.y+b.hi.y)*.5f+plate->offset.y-p.y+40.f;
                float z=(b.lo.z+b.hi.z)*.5f+plate->offset.z-p.z;
                booth[3]=atan2f(x,z);
                assert(mission::frame(.01f,atan2f(y,hypotf(x,z)),true,false,false,false)==3);
                assert(s.rangeHits==k+1);
            }
            waitFor([&]{return script::done(5262);});
            send("player","resetinventory");
            assert(!s.weapons && mission::frame(.01f,0,true,true,true,false)==-1);
            float barrette[]={1256,-83,-2132,0};
            setup(barrette);
            assert(s.poison && s.lockpick);
            float gate[]={1293,-83,-2174,3.14159265f};
            setup(gate);
            s.lockpick=true;
            for(int j=0;j<5;++j){
                assert(!strcmp(s.hint,"X  Pick lock") || !j);
                use();
                for(int n=0;n<50;++n)tick();
            }
            assert((s.hiddenProps&(3u<<15))==(3u<<15));
            for(int n=0;n<90;++n)tick();
            bool gateOpen=false;
            for(auto& d:map.doors)if(!strcmp(d.data.name,"lockedgate"))gateOpen=d.open;
            assert(gateOpen);
            float dummy[]={1392,-83,-2980,1.57079633f};
            setup(dummy);
            s.poison=true;
            use();
            assert(s.poisonTime>0 && s.dummyDamage==10);
            waitFor([&]{return s.hiddenProps&(1u<<17);});
            assert(s.dummyDamage==25 && doorLocked("labdoor3"));
            send("barrettedrop");
            assert(!doorLocked("labdoor3") && !s.poison);
            float powder[]={660,-83,-2128,0};
            setup(powder);
            assert(s.powder);
            float body[]={512,-83,-2112,-1.57079633f};
            setup(body);
            send("labsetup");
            assert(s.corpse);
            s.powder=true;
            use();
            assert(!s.corpse && !s.powder && s.gadget==mission::Gadget::Powder);
            float coin[]={464,-83,-2900,0};
            setup(coin);
            assert(s.coin && s.gadget==mission::Gadget::Coin);
            auto guard=[&](const char* name)->mission::Actor&{
                for(auto& a:s.actors)if(a.name==name)return a;
                std::abort();
            };
            auto& observer=guard("coinguard");
            mission::throwCoin(-.2f);
            assert(s.gadgetMotion==1 && observer.investigate>0);
            waitFor([&]{return mission::distance(observer.pos,observer.home)>10;});
            waitFor([&]{return observer.investigate<=0 && mission::distance(observer.pos,observer.home)<1;});
            float stealth[]={512,-83,2432,0};
            setup(stealth);
            send("detected1","unlock");
            send("sweens","senses 1");
            s.movement=96;
            for(int j=0;j<90;j++)tick();
            assert(guard("sweens").senses);
            s.movement=240;
            waitFor([&]{return !guard("sweens").senses;});
            s.movement=0;
            send("stealthgoal1trig");
            assert(!script::done(5268));
            send("stealthgoal1setup");
            assert(guard("sweens").senses);
            send("stealthgoal1trig");
            assert(script::done(5268));
            float light[]={2464,-83,320,0};
            setup(light);
            send("detected4","unlock");
            send("bubba","senses 1");
            for(int j=0;j<90;j++)tick();
            assert(guard("bubba").senses);
            s.flashlight=true;
            waitFor([&]{return !guard("bubba").senses;});
            send("stealthgoal4trig");
            assert(!script::has(5262));
        }
        // Follow dialogue branches using the same selection and Use events
        // as the HUD. Only the initial conversation is activated directly.
        auto dialogueFrame=[](bool use=false){mission::frame(.1f,0,false,false,false,use);};
        auto awaitVoice=[&](unsigned voice){
            for(int j=0;j<3000 && s.voice!=voice && s.choices.empty() && !s.failed;j++)dialogueFrame();
            if(s.voice!=voice)fprintf(stderr,"expected %u, saw %u in %s\n",voice,s.voice,path.c_str());
            assert(!s.failed && s.voice==voice);
        };
        auto choose=[&](unsigned index){
            for(int j=0;j<1200 && s.choices.empty() && !s.failed;j++)dialogueFrame();
            assert(s.choices.size()==2 && index<2 && !s.failed);
            s.selection=index;dialogueFrame(true);
            assert(s.choices.empty());
        };
        if(path.find("M02S02")!=std::string::npos){
            bool foundStasi=false;
            for(auto& actor:s.actors)if(actor.name=="stasi1"){
                foundStasi=true;
                assert(actor.vision.distance==768 && actor.vision.nearDistance==256);
                assert(actor.patrol.nodes.size()==3 && actor.patrol.moving && actor.pos.x<848);
            }
            assert(foundStasi);
            // Dispatch the original switch, not the ten tracks or the door.
            auto leaf=[&](const std::string& name)->walk::Leaf&{
                for(auto& d:map.doors)if(name==d.data.name)return d;
                assert(false);return map.doors.front();
            };
            auto& panel=leaf("garagedoor1");
            auto& gate=leaf("door0");
            auto& blocker=leaf("gdoorblock");
            assert(gate.data.locked && !gate.open && blocker.data.solid);
            walk::Point entrance{-400,-467,2032};
            assert(map.blocked(entrance));
            auto guardRoute=[&](){
                for(auto& actor:s.actors)if(actor.name=="stasi10"){
                    std::vector<navigation::Step> steps;
                    return navigation::route(actor.pos,{-480,-480,-160},steps);
                }
                assert(false);return false;
            };
            auto stasi=std::find_if(s.actors.begin(),s.actors.end(),[](auto& a){return a.name=="stasi10";});
            assert(stasi!=s.actors.end() && stasi->patrol.waitingForRoute);
            assert(!guardRoute());
            script::receive("garagedoorswitch","trigger");
            for(int j=0;j<20;j++)dialogueFrame();
            fprintf(stderr,"Garage frame 20 y=%g pitch=%g locked=%d open=%d solid=%u failed=%d\n",panel.offset.y,panel.pitch,gate.data.locked,gate.open,blocker.data.solid,s.failed);
            assert(panel.offset.y>0 && panel.offset.y<140 && gate.data.locked && !gate.open);
            for(int j=0;j<70;j++)dialogueFrame();
            assert(!s.failed && !gate.data.locked && gate.open && gate.notified);
            assert(!map.blocked(entrance));
            assert(guardRoute());
            assert(!stasi->patrol.waitingForRoute && stasi->patrol.m_iDirNode==0);
            assert(stasi->pos.z>1344 && !stasi->patrol.steps.empty());
            auto resumed=*stasi;
            const auto openGarage=map.doors;
            for(int j=0;j<4800 && resumed.patrol.arrivals<2 && !resumed.patrol.nodes.empty();j++){
                resumed.patrol.update(resumed,.05f);
                for(auto& d:map.doors)if(d.open && !d.notified){
                    d.update(.05f,resumed.pos);d.openedEvent();
                }
            }
            std::copy(openGarage.begin(),openGarage.end(),map.doors.begin());
            assert(resumed.patrol.arrivals==2);
            fprintf(stderr,"stasi10 resumed %u x=%g z=%g\n",resumed.patrol.arrivals,resumed.pos.x,resumed.pos.z);
            assert(!blocker.data.solid && fabsf(panel.offset.y-156)<.01f);
            for(int j=1;j<=10;j++){
                auto& d=leaf("garagedoor"+std::to_string(j));
                assert(fabsf(d.pitch+1.5707963f)<.001f);
            }
            assert(s.sunglasses);
            assert(mission::cameraRange(99,0) && !mission::cameraRange(100,0));
            assert(mission::cameraRange(699,1) && !mission::cameraRange(700,1));
            assert(mission::cameraRange(700,2));
            assert(s.cameras.size()==12 && !s.cameras[0].tripped);
            script::run(s.cameras.front().command.c_str());
            dialogueFrame();
            for(auto& c:s.cameras)assert(c.tripped);
            auto alerted=std::count_if(s.actors.begin(),s.actors.end(),[](auto& a){
                return a.target=="player" && a.search>0;
            });
            fprintf(stderr,"M02S02 alarm relay tripped 12 cameras, %d guards searching\n",int(alerted));
            assert(alerted==25);
            // Separate static views of the ledgers in two different rooms.
            // There is no navigation or camera repositioning in the game.
            for(int ledger=0;ledger<2;++ledger){
                float desk[]={2064,-83,ledger?5432.f:5208.f,0};
                f=fopen((path+".evt").c_str(),"rb");
                assert(f && mission::begin(f,row.level+1,map,desk,script::Entry::Fresh));
                fclose(f);
                if(mission::inCinema())dialogueFrame(true);
                if(ledger){
                    script::receive("intelligence0","gadget 0");
                    dialogueFrame();
                    assert(s.intelCount==1 && !script::done(5034));
                }
                const char* name=ledger?"intelligence1":"intelligence0";
                script::receive(name,"activate");
                dialogueFrame();
                assert(s.intelCount==unsigned(ledger));
                auto p=mission::eye();
                float dx=(ledger?2072.f:2080.f)-p.x,dz=(ledger?5560.f:5064.f)-p.z;
                desk[3]=atan2f(dx,dz);
                float pitch=atan2f(-77.9f-p.y,hypotf(dx,dz));
                int before=s.ammo[s.gun];
                s.cameraActive=true;
                auto snap=[&](){return mission::frame(.01f,pitch,true,false,false,false);};
                assert(snap()==4 && s.intelCount==unsigned(ledger));
                assert(!strcmp(s.hint,"Zoom in"));
                s.cameraZoom=1;
                assert(snap()==-1);
                for(int j=0;j<5;j++)dialogueFrame();
                assert(snap()==4 && s.intelCount==unsigned(ledger+1));
                for(int j=0;j<5;j++)dialogueFrame();
                assert(snap()==4 && s.intelCount==unsigned(ledger+1));
                assert(s.ammo[s.gun]==before && script::done(5034)==bool(ledger));
            }
        }
        if(path.find("M09S02")!=std::string::npos){
            auto it=std::find_if(map.doors.begin(),map.doors.end(),[](auto& d){return !strcmp(d.data.name,"caboose");});
            assert(it!=map.doors.end() && it->mesh && s.grounded);
            assert(map.supportedBy(*it,{camera[0],camera[1],camera[2]}));
            float initialX=camera[0]-it->offset.x;
            script::receive("cabkframer","on");
            for(int j=0;j<20;j++)mission::simulate(map,camera,.02f,{0,0,camera[3]});
            assert(it->offset.x>0 && fabsf(camera[0]-it->offset.x-initialX)<.1f);
            script::receive("cabkframer","pause");dialogueFrame();
            float paused=it->offset.x;
            for(int j=0;j<3;j++)dialogueFrame();
            assert(it->offset.x==paused);
            script::receive("cabkframer","resume");dialogueFrame();dialogueFrame();
            assert(it->offset.x>paused && !s.failed);
        }
        if(path.find("M04S01")!=std::string::npos){
            unsigned count=s.intelCount;
            script::receive("intelligence0","activate");
            dialogueFrame();dialogueFrame();
            assert(s.intelCount==count+1 && script::done(5057) && script::has(5058));
            script::receive("intelligence0","activate");
            dialogueFrame();
            assert(s.intelCount==count+1);
        }
        if(path.find("M07S03")!=std::string::npos){
            script::receive("question1","on");
            choose(0);awaitVoice(11653);awaitVoice(11654);
            for(unsigned index:{1,1,0,1,1,0,1})choose(index);
            awaitVoice(11817);
            // Restart with the same initial conditions and take the other
            // eight replies. Neither the score nor one-shot flags carry over.
            f=fopen((path+".evt").c_str(),"rb");
            assert(f && mission::begin(f,row.level+1,map,camera,script::Entry::Fresh));
            fclose(f);
            if(mission::inCinema())dialogueFrame(true);
            script::receive("question1","on");
            for(unsigned index:{1,0,0,1,0,0,1,0})choose(index);
            awaitVoice(11826);
        }
        if(path.find("M10S03")!=std::string::npos){
            script::receive("cinema4","on");
            choose(0);awaitVoice(12564);awaitVoice(12565);
            awaitVoice(12570);
        }
        if(path.find("M02S01")!=std::string::npos){
            int group=-1,count=0;
            for(auto& a:s.actors)if(a.name=="enemy2" || a.name=="enemy3"){
                if(!count)group=a.senseGroup;
                assert(group>=0 && group==a.senseGroup);
                ++count;
            }
            assert(count==2);
        }
        if(path.find("M02S03")!=std::string::npos){
            auto guard=std::find_if(s.actors.begin(),s.actors.end(),[](auto& a){return a.name=="enemy1";});
            assert(guard!=s.actors.end() && guard->bodySense.radius>0);
            assert(guard->hearing.enabled && guard->hearing.first=="sound alarm");
            assert(guard->hearing.groupFirst=="attack from vantage");
            assert(guard->bodySense.first=="sound alarm" && guard->bodySense.normal=="investigate and search");
            assert(fabsf(guard->bodySense.delay-.3f)<.001f);
        }
        if(path.find("M13S02")!=std::string::npos){
            script::receive("insult1","on");
            for(unsigned index:{0,1,0,0,1,1})choose(index);
            awaitVoice(13092);
        }
        if(path.find("M02S01")!=std::string::npos){
            assert(!s.exit && !mission::inCinema());
            assert(script::has(5030) && script::has(5028));
            script::receive("exit","trigger");
            mission::frame(.01f,0,false,false,false,false);
            assert(s.exit);
        }
        if(path.find("M10S01")!=std::string::npos){
            auto locked=[&](const char* name){
                for(auto& d:map.doors)if(!strcmp(d.data.name,name))return bool(d.data.locked);
                assert(false);return false;
            };
            assert(s.decoder && s.welder && locked("metaldoor13") && locked("metaldoor14"));
            unsigned hidden=s.hiddenProps;
            script::receive("keypad0","gadget 27");dialogueFrame();
            assert(s.decoder && !s.deciphering && s.hiddenProps==hidden);
            script::receive("keypad0","gadget 15");dialogueFrame();
            assert(!s.decoder && s.deciphering==1 && s.hiddenProps!=hidden);
            int ticks=0;
            while(s.deciphering && ticks<205){
                if(ticks<148)assert(locked("metaldoor13") && locked("metaldoor14"));
                dialogueFrame();++ticks;
            }
            fprintf(stderr,"M10S01 keypad ticks %d failure=%d\n",ticks,s.failed);
            assert(ticks>=149 && ticks<=201 && !s.failed && !s.deciphering);
            assert(!locked("metaldoor13") && !locked("metaldoor14"));
            script::receive("player","acquireweapon code breaker");
            script::receive("keypad0","gadget 15");dialogueFrame();
            assert(s.decoder && !s.deciphering);
        }
        if(path.find("M12S02")!=std::string::npos){
            assert(!s.decoder);
            script::receive("keypad1","gadget 15");dialogueFrame();
            assert(!s.deciphering);
            script::receive("player","acquireweapon code breaker");
            script::receive("keypad1","gadget 15");dialogueFrame();
            assert(s.deciphering && !script::done(5183));
            for(int j=0;j<255 && s.deciphering;++j)dialogueFrame();
            assert(!s.deciphering && script::done(5183) && script::has(5188));
            script::receive("missionfailed","trigger");
            for(int j=0;j<50;j++)dialogueFrame();
            assert(!s.failed);
            dialogueFrame();dialogueFrame();
            assert(s.failed && s.health>0);
            fprintf(stderr,"M12S02 mission failure dispatched after five seconds\n");
        }
        if(path.find("M12S04")!=std::string::npos){
            auto gate=std::find_if(map.doors.begin(),map.doors.end(),[](auto& d){return !strcmp(d.data.name,"fencegate2");});
            assert(gate!=map.doors.end() && gate->data.locked && s.lighter && s.welder);
            for(int j=0;j<6;j++)script::receive("lock2","gadget 22");
            dialogueFrame();
            assert(gate->data.locked);
            for(int j=0;j<5;j++)script::receive("lock2","gadget 27");
            dialogueFrame();
            assert(!gate->data.locked);
        }
        if(path.find("M07S01")!=std::string::npos){
            assert(s.lighter && s.lockpick);
            unsigned hidden=s.hiddenProps;
            script::receive("paper1","gadget 28");dialogueFrame();
            assert(s.hiddenProps==hidden);
            script::receive("paper1","gadget 22");dialogueFrame();
            assert(s.hiddenProps!=hidden);
        }
        if(path.find("T05S01")!=std::string::npos){
            float bench[]={568,-40,1616,0};
            f=fopen((path+".evt").c_str(),"rb");
            assert(f && mission::begin(f,row.level+1,map,bench));
            fclose(f);
            assert(!s.zip.owned && s.zip.hooks.size()==1);
            if(mission::inCinema())dialogueFrame(true);
            dialogueFrame();dialogueFrame();
            assert(s.zip.owned && s.zip.active<0);
        }
        if(path.find("T08S01")!=std::string::npos){
            // Isolated stationary view at the pickup, separate from the campaign run.
            float bench[]={1600,-40,120,0};
            f=fopen((path+".evt").c_str(),"rb");
            assert(f && mission::begin(f,row.level+1,map,bench));
            fclose(f);
            auto door=std::find_if(map.doors.begin(),map.doors.end(),[](auto& d){return !strcmp(d.data.name,"trainingdoor6");});
            assert(door!=map.doors.end() && door->data.locked && !s.disablers);
            if(mission::inCinema())dialogueFrame(true);
            dialogueFrame();dialogueFrame();
            fprintf(stderr,"T08S01 pickup charges=%u locked=%d\n",s.disablers,door->data.locked);
            assert(s.disablers==1 && !door->data.locked);
        }
        if(path.find("M05S02")!=std::string::npos){
            // Server messages only. The level camera remains under script control.
            auto door=std::find_if(map.doors.begin(),map.doors.end(),[](auto& d){return !strcmp(d.data.name,"metaldoor0");});
            assert(door!=map.doors.end() && door->data.locked && s.lockpick);
            for(int j=0;j<7;j++)script::receive("lock1","gadget 0");
            dialogueFrame();
            assert(door->data.locked);
            int picks=0;
            while(picks<6 && door->data.locked){
                script::receive("lock1","gadget 28");dialogueFrame();++picks;
            }
            fprintf(stderr,"M05S02 Lock1 picks %d\n",picks);
            assert(picks>=3);
            assert(!door->data.locked);
        }
    }
    fprintf(stderr,"Initial patrols reaching every node %d/%d\n",traversed,patrols);
    assert(berlinVerified && patrols>=150 && traversed>=141);
    assert(volumes==52);
    assert(hooks==11 && zipScenes==23);
    checkpoint_tests(dir,map);
    device_actions(dir,map);
    return errors!=0;
}

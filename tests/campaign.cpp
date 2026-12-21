#include "campaign.hpp"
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
int main(){
    campaign::Catalog catalog;
    std::string dir="build/data/NOLF10001/";
    FILE* f=fopen((dir+"campaign.bin").c_str(),"rb");
    assert(catalog.load(f));
    fclose(f);
    check_catalog_errors(catalog);
    assert(catalog.next(0)==1 && catalog.next(3)==52 && catalog.next(48)==-1);
    static walk::Collision map;
    int errors=0,volumes=0;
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
        if(training){
            assert(script::done(5261) && script::has(5264));
            script::objective("completed",5264);
            rewind(f);
            assert(mission::begin(f,row.level+1,map,camera,script::Entry::Retry));
            assert(script::done(5261) && script::has(5264) && !script::done(5264));
        }
        fclose(f);
        auto& s=mission::s;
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
        if(path.find("M06S03")!=std::string::npos)assert(map.body.swimming);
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
        }
        if(path.find("M02S01")!=std::string::npos){
            assert(!s.exit && !mission::inCinema());
            assert(script::has(5030) && script::has(5028));
            script::receive("exit","trigger");
            mission::frame(.01f,0,false,false,false,false);
            assert(s.exit);
        }
    }
    assert(volumes==52);
    return errors!=0;
}

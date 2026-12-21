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

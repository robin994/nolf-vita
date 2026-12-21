#pragma once
#include "campaign.hpp"
#include "commands.hpp"
#include <cstdint>
#include <string>

namespace mission {
// Scene entry only. No engine handles, actor references or world coordinates.
struct Checkpoint {
    unsigned scene=0,health=0,gun=0,weapons=0,items=0,kills=0,intel=0;
    unsigned ammo[4]{},reserve[4]{};
    script::Goals goals{};
    bool valid()const{
        if(!scene || scene>campaign::Catalog::size || !health || health>100 ||
           gun>=5 || weapons>31 || (weapons && !(weapons&(1u<<gun))) ||
           items>0x7fffff || ((items>>16)&1)+((items>>17)&31)>20 || ((items>>10)&7)>5 || kills>65535 || intel>65535)return false;
        for(int i=0;i<4;i++)if(ammo[i]>100 || reserve[i]>400)return false;
        for(auto& list:goals.ids){
            bool ended=false;
            for(unsigned id:list){
                if(!id)ended=true;
                else if(ended || id<5000 || id>=6000)return false;
            }
        }
        return true;
    }
};
const Checkpoint& entrance();

struct Saves {
    struct Record {
        unsigned magic=0x31464c4e,serial=0;
        Checkpoint player{};
        unsigned checksum=0;
        unsigned crc()const{
            auto p=reinterpret_cast<const unsigned char*>(this);
            unsigned value=~0u;
            for(size_t i=0;i<sizeof(*this)-4;i++){
                value^=p[i];
                for(int bit=0;bit<8;bit++)value=(value>>1)^((0u-(value&1u))&0xedb88320u);
            }
            return ~value;
        }
    };
    static_assert(sizeof(Record)==58*4);
    Record latest{};
    bool failed=false;
    static std::string path(const std::string& dir,unsigned serial){
        return dir+(serial&1?"campaign-a.sav":"campaign-b.sav");
    }
    void read(const std::string& dir){
        latest={};
        for(unsigned slot=0;slot<2;slot++){
            FILE* f=fopen(path(dir,slot).c_str(),"rb");
            if(!f)continue;
            Record r;
            bool ok=fread(&r,sizeof r,1,f) && fgetc(f)==EOF && !ferror(f);
            fclose(f);
            if(ok && r.magic==latest.magic && (r.serial&1)==slot && r.serial>latest.serial &&
               r.checksum==r.crc() && r.player.valid())latest=r;
        }
    }
    bool write(const std::string& dir,const Checkpoint& player){
        failed=true;
        if(!player.valid() || latest.serial==~0u)return false;
        Record r;
        r.serial=latest.serial+1;
        r.player=player;
        r.checksum=r.crc();
        FILE* f=fopen(path(dir,r.serial).c_str(),"wb");
        if(!f)return false;
        bool ok=fwrite(&r,sizeof r,1,f)==1;
        if(fclose(f) || !ok)return false;
        latest=r;
        failed=false;
        return true;
    }
};
}

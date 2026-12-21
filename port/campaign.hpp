#pragma once
#include <cstdio>
namespace campaign {
struct Scene {unsigned level;char title[64];unsigned goals[10];};
static_assert(sizeof(Scene)==108);
struct Catalog {
    static constexpr int size=61;
    Scene scenes[size]{};
    bool ready=false;
    bool load(FILE* f){
        ready=false;
        unsigned header[2];
        if(!f || !fread(header,sizeof header,1,f) || header[0]!=0x31504d43 || header[1]!=size ||
           !fread(scenes,sizeof scenes,1,f) || fgetc(f)!=EOF || ferror(f))return false;
        bool seen[size]{};
        for(auto& row:scenes){
            if(row.level>=size || seen[row.level] || !row.title[0] || row.title[63])return false;
            seen[row.level]=true;
            for(unsigned id:row.goals)if(id && (id<5000 || id>=6000))return false;
        }
        return ready=true;
    }
    int rank(unsigned level)const{
        if(ready)for(int i=0;i<size;i++)if(scenes[i].level==level)return i;
        return -1;
    }
    int next(unsigned level)const{
        int i=rank(level);
        if(i<0)return level<3?int(level+1):-1;
        return i+1<size?int(scenes[i+1].level):-1;
    }
};
}

#include "walk.hpp"
#include <cassert>
#include <string>
int main(int argc,char** argv){
    static walk::Collision map;
    for(int i=1;i<argc;i++){
        std::string path=argv[i];
        FILE* f=fopen(path.c_str(),"rb");
        assert(f && map.load(f));
        fclose(f);
        path.replace(path.size()-3,3,"bin");
        f=fopen(path.c_str(),"rb");
        float pos[3];
        assert(f && !fseek(f,4,0) && fread(pos,4,3,f)==3);
        fclose(f);
        bool ok=map.spawn(pos);
        printf("%s %d\n",argv[i],ok);
        if(ok) {
            assert(map.stand(pos[0],pos[2],pos[1]));
            for(int j=0;j<60;j++) map.move(pos,-3,1);
        }
    }
}

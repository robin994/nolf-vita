#include "walk.hpp"
#include <cassert>
int main(int argc,char** argv){
    assert(argc==2);
    FILE* f=fopen(argv[1],"rb");
    static walk::Collision map;
    assert(f && map.load(f));
    fclose(f);
    float pos[]={1248,320,0};
    assert(map.stand(pos[0],pos[2],pos[1]));
    assert(fabsf(pos[1]-303)<.01f);
    map.move(pos,-300,0);
    assert(pos[0]>1165 && pos[0]<1180);
    printf("wall %.1f %.1f %.1f\n",pos[0],pos[1],pos[2]);
    map.move(pos,0,72);
    map.move(pos,-300,0);
    assert(pos[0]<900 && pos[2]>70);
    printf("corridor %.1f %.1f %.1f\n",pos[0],pos[1],pos[2]);
}

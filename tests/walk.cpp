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
    walk::Point player{pos[0],pos[1],pos[2]};
    auto door=map.nearDoor(player);
    assert(pos[0]>1100 && door && !strcmp(door->data.name,"hingeddoor0"));
    map.request(*door,true,player);
    assert(!door->open && door->data.locked);
    map.message("hingeddoor0","unlock",player);
    map.request(*door,true,player);
    for(int i=0;i<120;i++)door->update(1.f/60,player);
    assert(door->open && fabsf(door->yaw)>1.5f);
    map.move(pos,-300,0);
    assert(pos[0]<900 && pos[2]>70);
    printf("corridor %.1f %.1f %.1f\n",pos[0],pos[1],pos[2]);

    // Sloping lintel on x=0. The left opening has headroom, the lower
    // end and the section within one radius of it must remain solid.
    walk::Triangle tris[]={
        {{-160,0,-160},{160,0,-160},{160,0,160}},
        {{-160,0,-160},{160,0,160},{-160,0,160}},
        {{0,180,-90},{0,0,90},{0,180,90}}
    };
    unsigned count=3;
    f=tmpfile();
    assert(f && fwrite(&count,4,1,f)==1 && fwrite(tris,sizeof tris,1,f)==1);
    rewind(f);
    assert(map.load(f));fclose(f);
    float y=45;
    assert(map.stand(0,-40,y) && map.clearColumn(0,-40,45));
    assert(!map.stand(0,40,y) && !map.clearColumn(0,40,45));
    assert(!map.stand(0,0,y) && !map.clearColumn(0,0,45));
    assert(!map.clearColumn(0,-40,112));
    assert(map.stand(13,40,y));
    float under[]={-30,45,-40},blocked[]={-30,45,40};
    map.move(under,60,0);map.move(blocked,60,0);
    assert(under[0]>29 && blocked[0]<=-12);
}

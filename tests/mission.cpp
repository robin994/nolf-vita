#include "game.hpp"
#include <cassert>
using namespace mission;
static walk::Collision map;
static float camera[4];
static void start(int n){
    for(auto ext:{"bin","col","evt"}){
        char path[128];snprintf(path,sizeof(path),"build/data/NOLF10001/M01S0%d.%s",n,ext);
        FILE* f=fopen(path,"rb");assert(f);
        if(*ext=='b'){fseek(f,4,0);assert(fread(camera,4,4,f)==4);}
        if(*ext=='c')assert(map.load(f));
        if(*ext=='e')assert(begin(f,n,map,camera));
        fclose(f);
    }
}
static void step(bool use=false){frame(1.f/60,0,false,false,false,use);}
static void atMark(){
    assert(s.marked);
    printf("approach %.0f %.0f %.0f\n",s.mark.x,s.mark.y,s.mark.z);
    assert(approach());
    step(true);
}
int main(){
    start(1);
    // Firing into the sky exercises clip and timing independently of NPCs.
    assert(frame(.016f,1.5f,true,false,false,false)==1);
    assert(s.ammo[1]==9 && s.recoil>0);
    assert(frame(.016f,1.5f,true,false,false,false)==-1);
    frame(.016f,0,false,true,false,false);
    for(int i=0;i<100;i++)step();
    assert(s.ammo[1]==10 && s.reserve[1]==39);
    frame(.016f,0,false,false,true,false);
    for(int i=0;i<25;i++)step();
    assert(frame(.016f,1.5f,true,false,false,false)==0);
    assert(s.ammo[0]==9 && s.ammo[1]==10);
    for(int n=1;n<=4;n++){
        start(n);step();
        printf("scene %d actors=%zu goal=%d ground=%d pos=%.0f %.0f %.0f\n",n,s.actors.size(),s.goal,s.grounded,camera[0],camera[1],camera[2]);
        if(n==1){
            assert(script::has(5004) && s.goal==5001);
            for(int i=0;i<2000 && !s.failed;i++)step();
            assert(s.failed);
            start(1);
            for(int i=0;i<6000 && s.phase<5 && !s.failed;i++){
                step();
                if(s.phase==3 && s.marked){atMark();continue;}
                for(auto& a:s.actors)if(a.hp && a.assassin && a.timer<7.7f && s.cooldown<=0){
                    Point p=eye();
                    float x=a.pos.x-p.x,y=a.pos.y+26-p.y,z=a.pos.z-p.z;
                    camera[3]=atan2f(x,z);
                    printf("%d %s %.0f %.0f %.0f\n",s.phase,a.name.c_str(),a.pos.x,a.pos.y,a.pos.z);
                    frame(1.f/60,atan2f(y,hypotf(x,z)),true,false,false,false);
                    assert(!a.hp);
                    break;
                }
            }
            printf("phase=%d kills=%d goal=%d\n",s.phase,s.kills,s.goal);
            assert(s.kills==9 && s.goal==5006 && script::done(5001));
            atMark();for(int i=0;i<15;i++)step();
        }else if(n==2){
            assert(s.goal==5011);atMark();step();
            printf("actors=%zu goal=%d\n",s.actors.size(),s.goal);
            assert(s.goal==5005);
            for(int i=0;i<8;i++){atMark();step();}
            assert(s.disarmed==8 && !s.exit);
            for(int i=0;i<6 && !s.exit;i++){
                assert(approach());
                Point p=eye();
                float x=s.mark.x-p.x,y=s.mark.y+23-p.y,z=s.mark.z-p.z;
                camera[3]=atan2f(x,z);
                int hits=s.kills;
                frame(1.f/60,atan2f(y,hypotf(x,z)),true,false,false,false);
                assert(s.kills==hits+1);
                for(int j=0;j<48;j++)step();
            }
            assert(s.rescues && script::done(5005));
        }else{
            assert(s.goal==(n==3?5012:5013));atMark();step();atMark();
        }
        assert(s.exit);
    }
}

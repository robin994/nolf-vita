#include "action.hpp"
#include "navigation.hpp"
#include <cassert>
using namespace mission;
static walk::Collision map;
static float camera[4];
static void start(int n){
    for(auto ext:{"bin","col","evt","nav"}){
        char path[128];
        if(n==51)snprintf(path,sizeof(path),"build/data/NOLF10001/T01S02.%s",ext);
        else snprintf(path,sizeof(path),"build/data/NOLF10001/M01S0%d.%s",n,ext);
        FILE* f=fopen(path,"rb");assert(f);
        if(*ext=='b'){fseek(f,4,0);assert(fread(camera,4,4,f)==4);}
        if(*ext=='c')assert(map.load(f));
        if(*ext=='n')assert(navigation::load(f,map));
        if(*ext=='e')assert(begin(f,n,map,camera));
        fclose(f);
    }
}
static FILE* tape;
static void input(float x,float z,float pitch,bool jump,bool dive,bool fire,bool reload,bool use){
    Action action{x/4,z/4,camera[3],pitch,jump,dive,fire,reload,use};
    if(tape)assert(fwrite(&action,sizeof(action),1,tape)==1);
    simulate(map,camera,1.f/60,action);
}
static void step(bool use=false){input(0,0,0,false,false,false,false,use);}
#include <queue>
#include <unordered_set>
#include <memory>
static Point pos(){return {camera[0],camera[1],camera[2]};}
static void tick(float x=0,float z=0,bool jump=false,bool dive=false,bool use=false){

    auto p=eye();
    float best=1100;bool fire=false;
    float pitch=0;
    for(auto& a:s.actors)if(a.hp && a.hostile() && !a.assassin && s.cooldown<=0 && s.reload<=0){
        auto t=a.pos;t.y+=22;
        float d=distance(p,t);
        if(d>best || !map.visible(p,t))continue;
        bool safe=true;
        for(auto& b:s.actors)if(b.hp && !b.hostile()){
            for(float y:{-21.f,0.f,23.f}){
                Point u=b.pos;u.y+=y;
                float r=distance(p,u),l=distance(t,u);
                float along=(r*r+d*d-l*l)/(2*d);
                if(along>=0 && along<d && r*r-along*along<20*20)safe=false;
            }
        }
        if(!safe)continue;
        best=d;camera[3]=atan2f(t.x-p.x,t.z-p.z);
        pitch=atan2f(t.y-p.y,hypotf(t.x-p.x,t.z-p.z));fire=true;
    }
    input(x,z,pitch,jump,dive,fire,s.ammo[s.gun]==0,use);
    if(s.failed){printf("failed at %.0f %.0f %.0f hp=%d kills=%d\n",camera[0],camera[1],camera[2],s.health,s.kills);abort();}
}
struct Node {Point p;int parent,cost;};
static std::vector<Point> plan(Point dest,float radius){
    using Item=std::pair<float,int>;
    std::priority_queue<Item,std::vector<Item>,std::greater<Item>> q;
    std::vector<Node> nodes;
    std::unordered_set<long long> seen;
    auto add=[&](Point p,int parent,int cost){
        long long key=(llround(p.x)+65536)*17179869184LL+(llround(p.z)+65536)*131072+llround(p.y/8);
        if(!seen.insert(key).second)return;
        q.emplace(distance(p,dest)*1.5f+cost,int(nodes.size()));
        nodes.push_back({p,parent,cost});
    };
    add(pos(),-1,0);
    int near=0;
    // Plan on a copy. Closed doors are candidates for interaction along
    // the path. Only tick() moves the player, against all real leaves.
    auto planner=std::make_unique<walk::Collision>(map);
    auto& doors=planner->doors;
    doors.erase(std::remove_if(doors.begin(),doors.end(),[](auto& d){
        return !(s.scene==51 && d.data.slide.y) && !d.open && strncmp(d.data.name,"table",5);
    }),doors.end());
    while(!q.empty() && nodes.size()<300000){
        int id=q.top().second;q.pop();
        auto [p,parent,cost]=nodes[id];
        if(distance(p,dest)<distance(nodes[near].p,dest))near=id;
        if(distance(p,dest)<=radius){
            std::vector<Point> path;
            for(;id>0;id=nodes[id].parent)path.push_back(nodes[id].p);
            std::reverse(path.begin(),path.end());
            return path;
        }
        for(auto delta:{Point{16,0,0},Point{-16,0,0},Point{0,0,16},Point{0,0,-16}}){
            float a[]={p.x,p.y,p.z};
            if(map.body.swimming){
                for(int j=0;j<8;j++){
                    if(!planner->clearColumn(a[0]+delta.x/8,a[2]+delta.z/8,a[1]))break;
                    a[0]+=delta.x/8;a[2]+=delta.z/8;
                }
            }else for(int j=0;j<8;j++)planner->move(a,delta.x/8,delta.z/8);
            if(fabsf(a[0]-p.x-delta.x)<.1f && fabsf(a[2]-p.z-delta.z)<.1f)
                add({a[0],a[1],a[2]},id,cost+16);
        }
    }
    auto p=nodes[near].p;
    printf("no path after %zu closest %.0f %.0f %.0f\n",nodes.size(),p.x,p.y,p.z);abort();
}
static void travel(Point dest,float radius,int attempts=0){
    assert(attempts<32);
    printf("route %.0f %.0f %.0f -> %.0f %.0f %.0f\n",camera[0],camera[1],camera[2],dest.x,dest.y,dest.z);
    auto path=plan(dest,radius);
    for(auto t:path){
        for(int i=0;i<30 && distance(pos(),t)>.1;++i){
            auto p=pos();
            tick(std::clamp(t.x-p.x,-4.f,4.f),std::clamp(t.z-p.z,-4.f,4.f));
            if(inCinema() || s.exit)return;
            if(distance(p,pos())<.01f){
                auto d=map.nearDoor(pos());
                printf("blocked %.0f %.0f %.0f %s %s\n",camera[0],camera[1],camera[2],d?d->data.name:"wall",s.hint);
                if(!d || d->open || d->data.locked)abort();
                tick(0,0,false,false,true);
                for(int j=0;j<110;j++)tick();
                printf("open %d yaw %f offset %f %f %f\n",d->open,d->yaw,d->offset.x,d->offset.y,d->offset.z);
                if(!d->open)abort();
                return travel(dest,radius,attempts+1);
            }
        }
        if(distance(pos(),t)>.1){printf("miss %.1f %.1f %.1f vs %.1f %.1f %.1f air %d\n",camera[0],camera[1],camera[2],t.x,t.y,t.z,map.body.airborne);abort();}
    }
}
static void atMark(){
    assert(s.marked);
    Point goal=s.mark;goal.y-=25;
    travel(goal,s.scene==4?180:95);
    tick(0,0,false,false,true);
}
int main(int argc,char** argv){
    setbuf(stdout,nullptr);
    if(argc==1 || atoi(argv[1])==51){
        tape=fopen("build/t01-1.inputs","wb");assert(tape);
        Action skip{};skip.use=1;
        assert(fwrite(&skip,sizeof(skip),1,tape)==1);
        fclose(tape);
        tape=fopen("build/t01-2.inputs","wb");assert(tape);
        start(51);
        assert(inCinema());
        step(true);
        assert(script::has(5261));
        travel({608,64,-820},45);
        for(int i=0;i<120;i++)step();
        travel({-1536,64,-672},32);
        assert(inCinema());
        step(true);
        assert(script::done(5261) && s.goal==5264 && !script::has(5263));
        for(int i=0;i<120;i++)step();
        travel({1236,-128,96},35);
        for(int i=0;i<500 && !s.exit;i++)step();
        assert(s.exit && !s.failed && camera[1]<-700);
        fclose(tape);tape=nullptr;
        printf("T01S02 briefing and elevator exit verified\n");
        if(argc>1)return 0;
    }
    for(int model:{0,3}){
        Actor guard{};
        guard.model=model;
        guard.pos={0,0,0};
        Point hit{};
        constexpr float dt=1.f/60;
        for(int i=0;i<180;i++)assert(!attack(guard,{0,25,-300},dt,hit));
        int shots=0,last=-100,reloads=0;
        auto& b=guard.burst;
        for(int i=0;i<1600 && shots<12;i++){
            b.cooldown=std::max(0.f,b.cooldown-dt);
            b.reload=std::max(0.f,b.reload-dt);
            if(!attack(guard,{0,25,300},dt,hit))continue;
            assert(std::isfinite(hit.x+hit.y+hit.z));
            assert(i-last>=(model==3?9:30));
            if(b.state==Burst::reloading){assert(shots==9 && b.rounds==10);++reloads;}
            ++shots;last=i;
        }
        assert(shots==12 && reloads==1);
    }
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
        if(argc>1 && atoi(argv[1])!=n)continue;
        auto record=[&](){
            char file[80];
            snprintf(file,sizeof(file),"build/m01-%d.inputs",n);
            tape=fopen(file,"wb");assert(tape);
        };
        start(n);if(n!=1)record();step();
        printf("scene %d actors=%zu goal=%d ground=%d pos=%.0f %.0f %.0f\n",n,s.actors.size(),s.goal,s.grounded,camera[0],camera[1],camera[2]);
        if(n==1){
            assert(script::has(5004) && s.goal==5001);
            for(int i=0;i<2000 && !s.failed;i++)step();
            assert(s.failed);
            start(1);record();travel({672,301,-240},1);
            for(int i=0;i<6000 && s.phase<5 && !s.failed;i++){
                step();
                if(s.phase==2)for(const auto& npc:s.actors)if(npc.name=="diplomat2"){
                    assert(npc.goal.y>=-76);
                    for(auto node:npc.path)assert(node.y>=-76);
                }
                if(s.phase==3 && s.marked){atMark();travel({3422,13,-528},10);continue;}
                for(auto& a:s.actors)if(a.hp && a.assassin && a.timer<7.7f && s.cooldown<=0){
                    Point p=eye();
                    Point head=a.pos;head.y+=23;
                    if(!map.visible(p,head)){
                        bool found=false;
                        for(int r=16;r<=240 && !found;r+=16)
                            for(int dx=-r;dx<=r && !found;dx+=16)
                                for(int dz=-r;dz<=r;dz+=16){
                                    if(std::max(abs(dx),abs(dz))!=r)continue;
                                    float y=camera[1];
                                    if(!map.stand(p.x+dx,p.z+dz,y))continue;
                                    if(!map.visible({p.x+dx,y+25,p.z+dz},head))continue;
                                    travel({p.x+dx,y,p.z+dz},1);found=true;break;
                                }
                        assert(found);
                        break;
                    }
                    float x=a.pos.x-p.x,y=a.pos.y+26-p.y,z=a.pos.z-p.z;
                    camera[3]=atan2f(x,z);
                    printf("%d %s %.0f %.0f %.0f\n",s.phase,a.name.c_str(),a.pos.x,a.pos.y,a.pos.z);
                    input(0,0,atan2f(y,hypotf(x,z)),false,false,true,false,false);
                    assert(!a.hp);

                    break;
                }
            }
            printf("phase=%d kills=%d goal=%d\n",s.phase,s.kills,s.goal);
            assert(s.kills==9 && s.goal==5006 && script::done(5001));
            atMark();for(int i=0;i<15;i++)step();
        }else if(n==2){
            assert(s.goal==5011);
            travel({4544,-1747,4704},30);
            for(auto& d:map.doors)if(!strcmp(d.data.name,"hinge")){
                auto b=d.data.box;
                auto p=eye();float x=(b.lo.x+b.hi.x)/2-p.x,y=(b.lo.y+b.hi.y)/2-p.y,z=(b.lo.z+b.hi.z)/2-p.z;
                camera[3]=atan2f(x,z);
                input(0,0,atan2f(y,hypotf(x,z)),false,false,true,false,false);
            }
            for(int j=0;j<180;j++)tick();
            for(auto& d:map.doors)if(!strncmp(d.data.name,"gate",4))assert(d.open && !d.data.locked);
            atMark();step();assert(s.goal==5005);
            for(int i=0;i<12 && !s.exit;i++){atMark();step();}
            assert(s.rescues && script::done(5005));
        }else if(n==3){
            assert(s.goal==5012);atMark();for(int i=0;i<110;++i)tick();step(true);
        }else{
            assert(s.goal==5013);atMark();step();
            travel({-4864,-323,-6176},12);
            for(int j=0;j<16;++j)tick(0,-4);
            for(int j=0;j<130;++j)tick();
            for(int j=0;j<40 && camera[1]>-1264;++j)tick(0,0,false,true);
            printf("water %.0f %.0f %.0f %d\n",camera[0],camera[1],camera[2],map.body.swimming);
            travel({-2768,camera[1],-6256},18);
            for(int j=0;j<30;++j)tick(4,0,j<14);
            for(int j=0;j<80;++j)tick();
            atMark();step();
        }
        printf("scene %d done hp=%d kills=%d disarmed=%d rescued=%d\n",n,s.health,s.kills,s.disarmed,s.rescues);
        assert(s.exit);fclose(tape);tape=nullptr;
    }
}

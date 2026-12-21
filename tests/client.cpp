#include "resources.hpp"
#include "trigger.hpp"
#include "controls.hpp"
#include "local.hpp"
#include "replication.hpp"
#include <cassert>
using namespace mission;
int main(){
    char powerline[128]="AlphaRef 96;",other[128]="detail; alpharef 127",bad[128]="AlphaRef 999";
    assert(nolf::alphaRef(powerline)==96 && nolf::alphaRef(other)==127);
    assert(nolf::alphaRef(bad)==-1);
    memset(bad,' ',sizeof(bad));memcpy(bad+117,"AlphaRef 42",11);
    assert(nolf::alphaRef(bad)==42);
    TriggerClock clock;
    clock.m_fTriggerDelay=2.5f;
    assert(!clock.touch(2.49f) && clock.touch(2.5f) && !clock.touch(4.99f) && clock.touch(5));
    Random rng;
    bool due;
    clock.m_bTimedTrigger=true;
    clock.m_fNextTriggerTime=clock.m_fMinTriggerTime=clock.m_fMaxTriggerTime=1;
    clock.m_fSendDelay=.25f;
    clock.update(1,false,rng,due);assert(!due && clock.m_bActive);
    clock.update(1.125f,true,rng,due);assert(!due && clock.m_bActive);
    clock.update(2.25f,false,rng,due);assert(!due && !clock.m_bActive);
    clock.request(2.375f,false);
    clock.update(2.49f,false,rng,due);assert(!due);
    clock.update(2.5f,true,rng,due);assert(due && clock.m_bActive);
    clock.update(2.625f,false,rng,due);assert(!due);
    TriggerCounter once;once.m_nNumActivations=1;
    assert(!once.activate(2) && once.activate(2));
    assert(!once.activate(2) && !once.activate(2));
    TriggerCounter repeat;
    for(int i=1;i<=9;i++)assert(repeat.activate(3)==(i%3==0));
    unsigned n=123;
    assert(!local::send(true,&n,sizeof(n)));
    local::connect();
    for(unsigned i=0;i<4;i++)assert(local::send(true,&i,sizeof(i)));
    assert(!local::send(true,&n,sizeof(n)));
    assert(!local::receive(false,&n,1) && n==123);
    for(unsigned i=0;i<4;i++)assert(local::receive(false,&n,sizeof(n)) && n==i);
    assert(!local::receive(false,&n,sizeof(n)));
    assert(local::send(false,&n,sizeof(n)));
    local::disconnect();
    local::connect();
    assert(!local::receive(true,&n,sizeof(n)));
    assert(!local::send(false,&n,8193));
    client::Controls pad;
    auto press=[&](bool water,bool dive){
        return pad.sample(1,-1,0,0,water,true,dive,true,true,true);
    };
    auto a=press(false,false);
    assert(a.fire && a.reload && a.use && a.jump && !a.dive);
    assert(fabsf(hypotf(a.x,a.z)-1)<1e-5f && a.x>0 && a.z>0);
    assert(!press(false,false).jump);
    assert(press(true,false).jump && press(true,false).jump);
    a=press(true,true);
    assert(!a.jump && a.dive);
    std::vector<Actor> actors(128);
    for(int i=0;i<128;i++){actors[i].hp=1;actors[i].pos.x=float(i);}
    client::reset();client::publish(actors);
    assert(!client::lookup(128) && !client::lookup(0xffff));
    assert(!client::resolve(actors,nullptr));
    for(unsigned i=0;i<actors.size();i++){
        auto ptr=client::lookup(i);
        assert(ptr && ptr->pos.x==float(i) && client::resolve(actors,ptr)==&actors[i]);
    }
    actors.back().hp=0;
    assert(!client::resolve(actors,client::lookup(127)));
    client::reset();
    assert(!client::lookup(0) && client::entities().empty());
    puts("Client controls and live object IDs verified");
}

// Adapt ObjectDLL's vision request to the same BSP query used for enemies.
struct CAISenseSeeAllyDeath {
    using LTBOOL=bool;
    using HOBJECT=const Actor*;
    static constexpr bool LTTRUE=true,LTFALSE=false;
    struct CAI {enum { BodyFilterFn };};
    Actor& observer;
    Point head;
    float m_fDistanceSqr;
    CAISenseSeeAllyDeath* m_pAI=this;
    bool IsBody(HOBJECT obj)const{return obj && obj->body && obj->hostile();}
    bool IsObjectVisibleFromEye(int,void*,HOBJECT obj,float range2,bool fov)const{
        auto p=obj->bodyPosition();
        Vision sight{sqrtf(range2),observer.vision.nearDistance,1,1};
        return (!fov || sight.covers(head,p,observer.yaw,false)) && world->visible(head,p);
    }
    void React(){observer.bodySense.pending=true;}
    #include "see_body.inc"
};

Object* nearestAlarm(Point from,Point& destination){
    Object* best=nullptr;
    float range=1e9f;
    for(auto& node:objects){
        if(node.useObject.empty() || (node.flags&1))continue;
        float d=distance(from,node.h.pos);
        if(d>=range)continue;
        auto alarm=findObj(node.useObject);
        if(!alarm || strcmp(alarm->h.type,"Alarm") || alarm->hits || (alarm->flags&1))continue;
        range=d;best=alarm;destination=node.h.pos;
    }
    return best;
}
#include "group_runtime.inc"
void noticeBody(Actor& a,Point head,float dt,bool sample){
    auto& sense=a.bodySense;
    if(!sense.radius || a.seesPlayer || a.search>0 || sense.staying)return;
    if(!sense.pending && sample){
        CAISenseSeeAllyDeath check{a,head,sense.radius*sense.radius};
        for(unsigned id=0;id<s.actors.size();id++){
            if(sense.seen.test(id) || !check.Update(&s.actors[id],dt))continue;
            sense.subject=id;sense.remaining=sense.delay;
            break;
        }
    }
    if(!sense.pending)return;
    auto& body=s.actors[sense.subject];
    if(!body.body){sense.pending=false;return;}
    if((sense.remaining-=dt)>0)return;
    sense.pending=false;
    shareSense(a,{body.pos,sense.subject,0});
}

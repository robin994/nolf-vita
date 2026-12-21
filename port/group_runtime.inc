// The position is a snapshot. A listener must never track a player through
// a wall after a single shot. Body IDs are stable until the scene unloads.
struct Stimulus {
    Point pos;
    unsigned body,shot;
};
struct SenseMember {
    Actor& a;
    bool IsAlert()const{return a.stimulation>=.5f || a.search>0 || !a.bodySense.alarm.empty();}
    string select(const string& first,const string& normal)const{
        return !a.reacted && !first.empty() && first!="nothing"?first:normal;
    }
    string GetGroupSenseReaction(const Stimulus* event)const{
        const auto& b=a.bodySense;
        const auto& h=a.hearing;
        return event->shot?select(h.groupFirst,h.groupNormal):select(b.groupFirst,b.groupNormal);
    }
    string GetIndividualSenseReaction(const Stimulus* event)const{
        const auto& b=a.bodySense;
        const auto& h=a.hearing;
        auto result=event->shot?select(h.first,h.normal):select(b.first,b.normal);
        return result.empty() || result=="nothing"?GetGroupSenseReaction(event):result;
    }
    void DoReaction(const string& action,const Stimulus* event,bool individual){
        if(action.empty() || action=="nothing")return;
        a.reacted=true;
        if(starts(action,"msg ") || starts(action,"delay ")){script::run(action.c_str());return;}
        auto goal=event->pos;
        a.yaw=atan2f(goal.x-a.pos.x,goal.z-a.pos.z);
        if(action=="look at" || action=="call out" || action=="bark")return;
        a.stimulation=std::max(.5f,a.stimulation);
        bool attack=starts(action,"attack") || starts(action,"draw weapon and attack");
        if(attack)a.target="player";
        bool vantage=starts(action,"attack from vantage");
        if(vantage || starts(action,"attack from cover")){
            a.lastSeen=goal;
            if(tactics::choose(a,vantage,goal))return;
        }
        if(!attack && action!="sound alarm" && !starts(action,"investigate") && action!="check body and stay")return;
        auto& sense=a.bodySense;
        if(!sense.alarm.empty())return;
        if(action=="sound alarm"){
            if(auto alarm=nearestAlarm(a.pos,goal))sense.alarm=alarm->h.name;
        }else if(a.seesPlayer && attack)return;
        a.patrol.interrupt();
        a.path.clear();a.goal=a.pos;a.investigate=0;
        a.lastSeen=goal;
        a.search=std::max(3.f,distance(a.pos,goal)/60.f+3.f);
        a.searchPlanned=false;a.pursuit.clear();
        sense.staying=false;
        sense.stayOnArrival=action=="check body and stay" || action=="investigate and stay";
    }
};
void shareSense(Actor& source,const Stimulus& event){
    using HSTRING=string;
    constexpr bool LTTRUE=true,LTFALSE=false;
    auto pAISense=&event;
    SenseMember origin{source};
    auto pAI=&origin;
    for(auto& member:s.actors){
        if(!member.hp || !member.hostile())continue;
        if(&member!=&source && (source.senseGroup<0 || member.senseGroup!=source.senseGroup))continue;
        if(event.shot){
            if(member.hearing.recorded>=event.shot)continue;
            member.hearing.recorded=event.shot;
            if(member.hearing.pending.serial<=event.shot)member.hearing.pending={};
        }else{
            if(member.bodySense.seen.test(event.body))continue;
            member.bodySense.seen.set(event.body);
            if(member.bodySense.subject==event.body)member.bodySense.pending=false;
        }
        if(!member.senses)continue;
        SenseMember peer{member};
        auto pAIMember=&member==&source?pAI:&peer;
        #include "group_reaction.inc"
    }
}

struct FireListener {
    using WEAPON=FireSound;
    static constexpr int WMGR_INVALID_ID=-1;
    static constexpr bool LTTRUE=true,LTFALSE=false;
    Actor& observer;
    float m_fDistance,m_fTimestamp=0;
    void React(){
        observer.hearing.pending=s.lastFire;
        observer.hearing.remaining=observer.hearing.delay;
    }
    bool update(const FireEvent& info){
        #include "hear_fire.inc"
    }
};
void hearFire(Actor& a,float dt){
    auto& h=a.hearing;
    if(!h.pending.serial && s.lastFire.serial>h.recorded){
        FireListener listener{a,h.radius};
        listener.update(s.lastFire);
    }
    if(!h.pending.serial)return;
    // CAISense::PostUpdate uses the AI awareness to scale reaction time.
    float awareness=CAISense(a.stimulation).GetAwareness();
    h.remaining-=dt*(.5f+1.5f*awareness);
    if(h.remaining<=0)shareSense(a,{h.pending.vFiredPos,0,h.pending.serial});
}

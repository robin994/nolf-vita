void updateAir(float fDeltaTime){
    auto p=eye();
    bool submerged=false;
    for(const auto& b:world->liquids){
        if(p.x>=b.lo.x && p.x<=b.hi.x && p.y>=b.lo.y && p.y<b.hi.y && p.z>=b.lo.z && p.z<=b.hi.z){
            submerged=true;break;
        }
    }
    using LTFLOAT=float;
    float& m_fAirLevel=s.air;
    float& m_fDamageTime=s.damageTime;
    float& choke=s.choke;
    #include "air.inc"
    s.air=std::min(s.air,MAX_AIR_LEVEL);
    if(choke>=1){
        int damage=int(choke);choke-=damage;
        s.health=std::max(0,s.health-damage);s.hurt=.25f;
        if(!s.health)s.failed=true;
    }
}
void wound(Actor* hit,int damage){
    if(!hit)return;
    hit->hp=std::max(0,hit->hp-damage);
    if(hit->hp)return;
    if(hit->hostile()){
        ++s.kills;hit->body=true;hit->deathTime=s.time;
    }
    if(auto o=findObj(hit->name))for(auto& cmd:o->cmds)script::run(cmd.c_str());
    if(!hit->hostile())s.failed=true;
}
// ProjectileFX2: straight flight at 3000 units/s with a 20 second lifetime.
// Sweep the complete segment so a dart cannot cross an actor between frames.
void updateSpears(float dt){
    for(auto& dart:s.spears){
        float travel=3000*std::min(dart.life,dt);
        if(travel<=0)continue;
        dart.life-=dt;
        auto at=[&](float t){return Point{dart.pos.x+t*dart.dir.x,dart.pos.y+t*dart.dir.y,dart.pos.z+t*dart.dir.z};};
        float nearest=travel;
        Actor* victim=nullptr;
        auto intersects=[&](Point center,bool duck=false){
            walk::Leaf box{};
            box.data.solid=true;
            box.data.box={{center.x-12,center.y-45,center.z-12},{center.x+12,center.y+(duck?14:41),center.z+12}};
            float part;
            if(!box.intersects(dart.pos,at(nearest),&part))return false;
            nearest*=part;return true;
        };
        bool player=dart.hostile && intersects({cam[0],cam[1],cam[2]});
        if(!dart.hostile)for(auto& a:s.actors)if(a.hp && intersects(a.pos,a.tactic.duck))victim=&a;
        auto end=at(nearest);
        if(!world->visible(dart.pos,end)){dart.life=0;continue;}
        if(player){
            s.health=std::max(0,s.health-80);s.hurt=.25f;
            if(!s.health)s.failed=true;
            dart.life=0;
        }else if(victim){
            wound(victim,2);dart.life=0;
        }else dart.pos=end;
    }
    s.spears.erase(std::remove_if(s.spears.begin(),s.spears.end(),[](auto& d){return d.life<=0;}),s.spears.end());
}

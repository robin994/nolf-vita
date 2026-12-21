// Included in namespace mission. Motion is driven by CMoveMgr's velocity,
// with the local world supplying the ray test and collision response.
int Zipcord::target(const walk::Collision& map,Point origin,float yaw,float pitch)const{
    Point dir{sinf(yaw)*cosf(pitch),sinf(pitch),cosf(yaw)*cosf(pitch)};
    float best=10000;
    int index=-1;
    for(unsigned i=0;i<hooks.size();i++){
        const auto& h=hooks[i];
        auto p=h.pos,d=h.dims;
        walk::Leaf box{};
        box.data.solid=true;
        box.data.box={{p.x-d.x,p.y-d.y,p.z-d.z},{p.x+d.x,p.y+d.y,p.z+d.z}};
        float fraction;
        auto at=[&](float t){return Point{origin.x+dir.x*t,origin.y+dir.y*t,origin.z+dir.z*t};};
        if(box.intersects(origin,at(best),&fraction) && map.visible(origin,at(best*fraction))){
            best*=fraction;index=i;
        }
    }
    return index;
}
int Zipcord::trigger(const walk::Collision& map,Point origin,float yaw,float pitch,bool fire,float dt){
    cooldown=std::max(0.f,cooldown-dt);
    bool pressed=fire && !held;
    held=fire;
    if(!pressed)return -1;
    if(active>=0){active=-1;return -1;}
    if(!owned || cooldown>0)return -1;
    active=target(map,origin,yaw,pitch);
    if(active<0)return 10;
    cooldown=.95f;
    return 9;
}
void Zipcord::pull(walk::Collision& map,float* p,float dt){
    if(active<0 || dt<=0)return;
    const auto& hook=hooks[active];
    struct Vector {
        float x,y,z;
        float Mag()const{return sqrtf(x*x+y*y+z*z);}
        void Init(){x=y=z=0;}
        void operator*=(float scale){x*=scale;y*=scale;z*=scale;}
        void Norm(){*this*=1.f/Mag();}
    };
    Vector myDims{12,45,12},m_vZipHookDims{hook.dims.x,hook.dims.y,hook.dims.z};
    float m_fZipCordVel=hook.speed;
    auto TurnOffZipCord=[&](){active=-1;};
    int steps=std::max(1,int(ceilf(dt*m_fZipCordVel/4)));
    float step=dt/steps;
    for(int i=0;i<steps;i++){
        Vector vel{hook.pos.x-p[0],hook.pos.y-p[1],hook.pos.z-p[2]};
        #include "zipcord.inc"
        if(active<0)break;
        vel*=step;
        // Allow sliding up a ledge without skipping the wall or ceiling.
        bool moved=false;
        auto advance=[&](int axis,float delta){
            if(!delta)return;
            float q[]={p[0],p[1],p[2]};
            q[axis]+=delta;
            if(map.clearColumn(q[0],q[2],q[1])){
                p[axis]=q[axis];moved=true;
            }
        };
        advance(1,vel.y);advance(0,vel.x);advance(2,vel.z);
        if(!moved)break;
        map.body.airborne=true;map.body.vy=0;
    }
}

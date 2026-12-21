// Adapt CAIHumanStatePatrol to the local path, frame and door services.
namespace mission {
void Patrol::update(Actor& a,float dt,bool single){
    moving=false;
    const int m_cNodes=int(nodes.size());
    if(m_cNodes<(single?1:2) || waitingForRoute)return;
    using CAINode=Node;
    using LTBOOL=bool;
    constexpr bool LTTRUE=true,LTFALSE=false;
    struct Clock {float dt;float GetFrameTime(){return dt;}} clock{dt};
    auto g_pLTServer=&clock;
    auto UpdateTaskWait=[&]()->bool{
#include "patrol_wait.inc"
    };
    auto UpdateTaskAnimate=UpdateTaskWait;
    enum {eTaskWait,eTaskAnimate};
    const int m_eTask=eTaskWait;
    auto GetRandom=[&](float lo,float hi){return random.range(lo,hi);};
    auto SafeGetPatrolNode=[&](int i){return i>=0 && i<m_cNodes?&nodes[i]:nullptr;};
    struct Service {
        Actor& a;
        Patrol& p;
        float dt;
        bool IsDone(){return p.arrived;}
        bool IsUnset(){return p.m_iDirNode<0;}
        bool IsSet(){return !IsUnset() && !IsDone() && !p.nodes.empty();}
        void FaceDir(float yaw){a.yaw=yaw;}
        void ChangeState(const char*){
            if(!p.waitingForRoute)p.nodes.clear();
            p.steps.clear();p.moving=false;
        }
        bool Set(Node* node){
            p.arrived=p.interrupted=false;
            p.stalled=0;
            if(!node)return false;
            if(!navigation::route(a.pos,node->pos,p.steps)){
                // Keep the intended node when a script can reopen the graph.
                p.waitingForRoute=true;
                return false;
            }
            std::reverse(p.steps.begin(),p.steps.end());
            return true;
        }
        // Find a short walkable bypass around a corner inside the current
        // portal path. Probe both directions with the same BSP tests as walking.
        bool bypass(Point to){
            float dx=to.x-a.pos.x,dz=to.z-a.pos.z;
            float length=hypotf(dx,dz);
            dx/=length;dz/=length;
            auto trace=[](Point from,Point end){
                float body[]={from.x,from.y,from.z};
                world->move(body,end.x-from.x,end.z-from.z);
                return hypotf(body[0]-end.x,body[2]-end.z)<.5f;
            };
            // The navigation mesh may graze a BSP corner. Find an
            // approach to the far side of the portal without skipping
            // a door action or the final destination.
            if(length<96 && p.steps.size()>1){
                auto& cmd=p.steps[p.steps.size()-2];
                if(cmd.type==navigation::Step::Move){
                    float sx=cmd.point.x-to.x,sz=cmd.point.z-to.z;
                    float dist=hypotf(sx,sz);
                    for(float travel:{24.f,48.f,96.f}){
                        if(dist<1)break;
                        float t=std::min(travel/dist,1.f);
                        Point q{to.x+t*sx,a.pos.y,to.z+t*sz};
                        for(float offset:{0.f,16.f,-16.f,32.f,-32.f,64.f,-64.f}){
                            Point side{a.pos.x-dz*offset,a.pos.y,a.pos.z+dx*offset};
                            if(!trace(a.pos,side) || !world->stand(side.x,side.z,side.y) || !trace(side,q))continue;
                            p.steps.pop_back();
                            if(t<1)p.steps.push_back({navigation::Step::Move,q,{-1,-1}});
                            if(offset)p.steps.push_back({navigation::Step::Move,side,{-1,-1}});
                            return true;
                        }
                        if(t==1)break;
                    }
                }
            }
            for(float offset:{8.f,16.f,24.f,32.f,48.f,64.f})for(float sign:{-1.f,1.f}){
                Point side{a.pos.x-sign*dz*offset,a.pos.y,a.pos.z+sign*dx*offset};
                if(!trace(a.pos,side) || !world->stand(side.x,side.z,side.y))continue;
                float reach=std::min(length,64.f);
                Point around{side.x+dx*reach,side.y,side.z+dz*reach};
                if(!trace(side,around) || !world->stand(around.x,around.z,around.y))continue;
                Point exit{a.pos.x+dx*reach,around.y,a.pos.z+dz*reach};
                if(!trace(around,exit)){
                    // Follow a long wall while the centreline is obstructed.
                    if(length<128 || offset>32)continue;
                    Point ahead{around.x+dx*48,around.y,around.z+dz*48};
                    if(!trace(around,ahead))continue;
                }
                p.steps.push_back({navigation::Step::Move,around,{-1,-1}});
                p.steps.push_back({navigation::Step::Move,side,{-1,-1}});
                return true;
            }
            return false;
        }
        void Update(){
            while(!p.steps.empty()){
                const auto& cmd=p.steps.back();
                if(cmd.type==navigation::Step::Move){
                    auto to=cmd.point;
                    if(hypotf(to.x-a.pos.x,to.z-a.pos.z)>2){
                        a.yaw=atan2f(to.x-a.pos.x,to.z-a.pos.z);
                        auto next=advanceHuman(a.pos,to,dt,false,false);
                        float body[]={a.pos.x,a.pos.y,a.pos.z};
                        world->move(body,next.x-a.pos.x,next.z-a.pos.z);
                        float before=hypotf(to.x-a.pos.x,to.z-a.pos.z);
                        float after=hypotf(to.x-body[0],to.z-body[2]);
                        if(after<before-.001f){
                            a.pos=a.goal={body[0],body[1],body[2]};
                            p.moving=true;
                            p.stalled=0;
                        }else{
                            float previous=p.stalled;
                            p.stalled+=dt;
                            if(previous<.25f && p.stalled>=.25f && p.steps.size()<128 && bypass(to))
                                p.stalled=0;
                            if(p.stalled>3)ChangeState("IDLE");
                        }
                        return;
                    }
                }else{
                    auto result=door_path::follow(a,*world,cmd,dt);
                    if(result==door_path::Result::Blocked){
                        p.waitingForRoute=true;
                        ChangeState("IDLE");return;
                    }
                    if(result==door_path::Result::Waiting){
                        if((p.stalled+=dt)>10)ChangeState("IDLE");
                        return;
                    }
                }
                p.stalled=0;
                p.steps.pop_back();
            }
            auto dest=p.nodes[p.m_iDirNode].pos;
            if(hypotf(dest.x-a.pos.x,dest.z-a.pos.z)>2 || fabsf(dest.y-a.pos.y)>90){
                ChangeState("IDLE");return;
            }
            p.arrived=true;
            ++p.arrivals;
        }
    } service{a,*this,dt};
    if(single){service.Update();return;}
    auto m_pStrategyFollowPath=&service;
    auto GetAI=[&](){return &service;};
    auto NextOr=[&](const char* state){service.ChangeState(state);};
    if(interrupted && !service.Set(SafeGetPatrolNode(m_iDirNode))){
        service.ChangeState("IDLE");return;
    }
#define ASSERT(x) do { if(!(x)){service.ChangeState("IDLE");return;} } while(false)
#define _ASSERT(x) ASSERT(x)
#include "patrol.inc"
#undef _ASSERT
#undef ASSERT
}
}

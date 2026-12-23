#include "replication.hpp"
#include "local.hpp"
#include <type_traits>
namespace mission::client {
namespace {
using uint16=uint16_t;
using LTRESULT=int;
constexpr auto LTNULL=nullptr;
constexpr int LT_OK=0;
using CClientObjIDView=Entity;
struct LTObject {uint16 m_ObjectID,m_ObjectID2;};
struct CObjectMapEntry {int m_nFlags; LTObject* m_pRecord;};
struct Server {
    struct {unsigned m_nElements; CObjectMapEntry m_pArray[128];} m_Unknown8fc;
} server;
struct CClientSlot {int m_nType; Entity* m_pData;};
struct CClientMgrTexBankView {unsigned m_nSlots; CClientSlot m_pSlots[128];} table;
struct IMessageWrite {
    uint16 id=0xffff;
    int Verify()const{return 0;} // Live object IDs only
    void WriteWord(uint16 word){id=word;}
    void ReadWord(uint16* word){*word=id;}
};
using CClientMsgWriteView=IMessageWrite;
struct CClientMsgObjectHelper {
    CClientMgrTexBankView* m_pClientMgr;
    LTRESULT ReadObjectID(IMessageWrite*,Entity**);
    LTRESULT WriteObjectID(IMessageWrite*,Entity*);
} receiver{&table};
struct CMessageObjectHelper {
    Server* m_pServerMgr;
    LTRESULT ReadObjectID(IMessageWrite*,LTObject**);
    LTRESULT WriteObjectID(IMessageWrite*,LTObject*);
} sender{&server};
#include "objects.inc"
LTObject ids[128];
std::vector<Entity> visible;
}
void reset(){
    local::connect();
    visible.clear();
    visible.reserve(128);
    table.m_nSlots=server.m_Unknown8fc.m_nElements=0;
}
const Entity* lookup(uint16_t id){
    IMessageWrite msg{id};
    Entity* object;
    receiver.ReadObjectID(&msg,&object);
    return object;
}
const std::vector<Entity>& entities(){return visible;}
// Clips 5 to 17 of the pistol guard follow COVER_CLIPS in mission_data.py.
static void coverPose(const Actor& a,Entity& e){
    const auto& t=a.tactic;
    const auto& c=t.cover;
    if(a.model!=3 || t.node<0 || t.vantage || !t.path.arrived || c.kind==CoverState::Duck)return;
    bool blind=c.kind==CoverState::Blind;
    bool firing=a.burst.animation>0;
    e.motionTime=c.elapsed;
    switch(c.m_eState){
    case CoverState::eCovered:
    case CoverState::eWillUncover:e.motion=blind?4:5;break;
    case CoverState::eUncovering:e.motion=blind?14:c.right?7:6;break;
    case CoverState::eCovering:e.motion=blind?15:c.right?9:8;break;
    default:
        e.motion=blind?(firing?17:16):(firing?12:10)+c.right;
        if(firing)e.motionTime=.3f-a.burst.animation;
    }
}
void publish(const std::vector<Actor>& actors){
    if(actors.size()>128){reset();return;}
    if(actors.size()<visible.size() || visible.capacity()<128)reset();
    // Actors are append-only until a world unload. Reserve storage before
    // registering pointers, and copy only fields used by the client.
    while(visible.size()<actors.size()){
        uint16 id=uint16(visible.size());
        ids[id]={id,0xffff};
        visible.push_back({id});
        table.m_pSlots[id]={1,&visible.back()};
        server.m_Unknown8fc.m_pArray[id]={1,&ids[id]};
        ++table.m_nSlots;
        ++server.m_Unknown8fc.m_nElements;
    }
    for(unsigned i=0;i<actors.size();++i){
        const auto& a=actors[i];
        IMessageWrite msg;
        sender.WriteObjectID(&msg,&ids[i]);
        static_assert(std::is_trivially_copyable_v<Entity>);
        Entity update{msg.id,a.pos,a.goal,a.model,a.hp,a.burst.animation,a.yaw,a.assassin,a.patrol.moving,a.body,a.deathTime,a.tactic.duck};
        coverPose(a,update);
        Entity copy{};
        if(!local::send(true,&update,sizeof(update)) ||
           !local::receive(false,&copy,sizeof(copy))){reset();return;}
        IMessageWrite incoming{copy.m_nServerID};
        Entity* e;
        receiver.ReadObjectID(&incoming,&e);
        if(e)*e=copy;
    }
}
Actor* resolve(std::vector<Actor>& actors,const Entity* e){
    IMessageWrite msg;
    receiver.WriteObjectID(&msg,const_cast<Entity*>(e));
    IMessageWrite incoming;
    if(!local::send(false,&msg.id,sizeof(msg.id)) ||
       !local::receive(true,&incoming.id,sizeof(incoming.id)))return nullptr;
    LTObject* object;
    sender.ReadObjectID(&incoming,&object);
    if(!object || object->m_ObjectID>=actors.size())return nullptr;
    auto& a=actors[object->m_ObjectID];
    return a.hp?&a:nullptr;
}
}

#include "local.hpp"
#include <cstdint>
#include <cstring>
namespace mission::local {
namespace {
using uint8=uint8_t;
using uint16=uint16_t;
using uint32=uint32_t;
using LTBOOL=bool;
constexpr bool LTTRUE=true,LTFALSE=false,g_LocalNoFlag=false;
constexpr auto LTNULL=nullptr;
#include "localqueue.inc"
struct CLocalDriver;
using CBaseDriver=CLocalDriver;
struct NetConnection {
    CLocalDriver* m_pDriver=nullptr;
    unsigned m_Flags=0;
};
using NetConnectionD=NetConnection;
using CLocalNetConnection=NetConnection;
struct ServerMessage {
    uint8* m_pData;
    uint16 m_Unknown34=0;
    NetConnection* m_pConnection=nullptr;
};
struct Manager {
    bool AddConnection(NetConnection* c){return c && c->m_pDriver;}
} manager;
struct CLocalDriver {
    char m_Name[16]{};
    Manager* m_pNetMgr=&manager;
    NetConnection* m_pConn=nullptr;
    CLocalDriver* m_pPeer=nullptr;
    CLocalQueue m_Queue5C,m_Queue78;
    unsigned m_Unknown50=0,m_Unknown94=0,m_Unknown98=0,m_Unknown9C=0;
    CLocalDriver(){
        m_Queue5C.m_pNext=&m_Queue5C;
        m_Queue78.m_pRecvNext=m_Queue78.m_pRecvPrev=&m_Queue78;
    }
    void Disconnect(NetConnection*,uint32,uint32){m_pPeer=nullptr;Term();}
    bool Init();
    void Term();
    void Connect(CBaseDriver*);
    void Update();
    bool SendPacket(void*,uint32,uint32,NetConnection*);
    bool ReceivePacket(ServerMessage*);
    void _p6c(CLocalDriver*);
    void _p70();
    void _p74(CLocalDriver*);
    void _p78(void*,int);
};
#include "localdriver.inc"
struct Pair {
    CLocalDriver server,client;
    ~Pair(){server.Term();client.Term();}
} endpoints;
}
void disconnect(){
    endpoints.server.Term();
    endpoints.client.Term();
}
void connect(){
    disconnect();
    auto& a=endpoints.server;
    auto& b=endpoints.client;
    a.Init();b.Init();a.Connect(&b);a.Update();b.Update();
}
bool send(bool fromServer,void* data,size_t size){
    auto& tx=fromServer?endpoints.server:endpoints.client;
    if(!data || !size || size>8192 || !tx.m_pPeer || tx.m_pPeer->m_Unknown98>=4)return false;
    return tx.SendPacket(data,uint32(size),0,tx.m_pConn);
}
bool receive(bool onServer,void* data,size_t size){
    auto& rx=onServer?endpoints.server:endpoints.client;
    auto head=rx.m_Queue78.m_pRecvNext;
    if(!data || head==&rx.m_Queue78 || head->m_Unknown08!=size)return false;
    ServerMessage msg{static_cast<uint8*>(data)};
    return rx.ReceivePacket(&msg) && msg.m_Unknown34==size;
}
}

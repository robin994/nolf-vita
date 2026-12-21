#include "random.hpp"
#include <cstdio>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <cctype>
#include <cstdarg>
#include <cstdint>
#include "commands.hpp"

#define LTNULL nullptr
#define TRUE 1
#define LTTRUE 1
#define LTFALSE 0
#define LT_OK 0
#define NOLFSRC_MODERN
#define _stricmp strcasecmp
using LTBOOL=int;
using LTFLOAT=float;
using uint32=uint32_t;
using HMESSAGEREAD=void*;
using HMESSAGEWRITE=void*;

struct ConParse {
    char *m_Args[30];
    int m_nArgs;
    char* m_pPos;
    char m_ArgBuffer[30*257+1];
    void Init(char* text){m_pPos=text;}
    int Next();
};
struct Service {
    float delta;
    float GetFrameTime(){return delta;}
    Service* Common(){return this;}
    int Parse(ConParse* p){return p->Next()?0:1;}
    void CPrint(const char* fmt,...){
        va_list args;
        va_start(args,fmt);
        vfprintf(stderr,fmt,args);
        va_end(args);
    }
};
static Service server;
static Service* g_pLTServer=&server;
static void SendTriggerMsgToObjects(void*,const char* name,const char* msg){script::receive(name,msg);}
static mission::Random choices;
static int GetRandom(int a,int b){return choices.range(a,b);}
static float GetRandom(float a,float b){return choices.range(a,b);}
#include "CommandMgr.h"
#include "commands.inc"
#include "objectives.inc"
namespace script {
using HOBJECT=void*;
using ILTCommon=Service;
static int boundedSteps(const char* text){
    long n=strtol(text,nullptr,10);
    return n<1?1:n>4096?4096:int(n);
}
#include "counter.inc"
static CCommandMgr mgr;
static ObjectivesList active,completed;
Goals goals(){
    static_assert(MAX_OBJECTIVES==20);
    Goals g;
    memcpy(g.ids[0],active.dwObjectives,sizeof g.ids[0]);
    memcpy(g.ids[1],completed.dwObjectives,sizeof g.ids[1]);
    return g;
}
void reset(const Goals& saved){
    choices={};
    mgr.Clear();
    active.Clear();
    completed.Clear();
    for(unsigned id:saved.ids[0])if(id)active.Add(id);
    for(unsigned id:saved.ids[1])if(id)completed.Add(id);
}
void run(const char* cmd){if (strlen(cmd)<7680) mgr.Process(cmd);}
void update(float dt){server.delta=dt;mgr.Update();}
void objective(const char* action,int id){
    if (!strcasecmp(action,"removeall")){active.Clear();completed.Clear();return;}
    if (!strcasecmp(action,"add")) active.Add(id);
    if (!strcasecmp(action,"completed")) completed.Add(id);
    if (strcasecmp(action,"add")) active.Remove(id);
}
int first(){return active.nNumObjectives?active.dwObjectives[0]:0;}
bool has(int id){int i;return active.Have(id,i);}
bool done(int id){int i;return completed.Have(id,i);}
const char* label(int id){
    switch(id){
#include "labels.inc"
    default:return "";
    }
}
}

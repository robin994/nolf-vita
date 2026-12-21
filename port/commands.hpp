#pragma once
#include <string>
namespace script {
struct EventCounter {
    struct Event {
        int nValue=-1;
        std::string hstrIncToValCmd,hstrDecToValCmd;
    };
    static constexpr int EC_MAX_NUMBER_OF_EVENTS=5;
    Event m_EventData[EC_MAX_NUMBER_OF_EVENTS];
    int m_nCurVal=0;
    bool m_bLocked=false;
    void TriggerMsg(void*,const char*);
    void Increment();
    void Decrement();
};
enum class Entry { Fresh, Continue, Retry };
struct Goals {unsigned ids[2][20]{};};
Goals goals();
void reset(const Goals& saved={});
void run(const char*);
void update(float);
void receive(const char*,const char*);
void objective(const char*,int);
int first();
bool has(int);
bool done(int);
const char* label(int);
}

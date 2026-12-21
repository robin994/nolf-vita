// PC KeyFramer mathematics with local BSP model, clock and trigger services.
namespace keyframe {
using LTFLOAT=float;
using KFWaveType=int;
enum {KFWAVE_LINEAR,KFWAVE_SINE,KFWAVE_SLOWOFF,KFWAVE_SLOWON};
constexpr float MATH_PI=3.14159265359f,MATH_HALFPI=MATH_PI*.5f;
struct LTVector {
    float x,y,z;
    LTVector operator*(float f)const{return {x*f,y*f,z*f};}
    LTVector operator+(LTVector b)const{return {x+b.x,y+b.y,z+b.z};}
    Point point()const{return {x,y,z};}
    bool valid()const{return fabsf(x)<262144 && fabsf(y)<262144 && fabsf(z)<262144;}
    bool nonzero()const{return x || y || z;}
};
static_assert(sizeof(LTVector)==12);
#include "keymath.inc"

struct Key {
    LTVector pos,angles,prev,next;
    float time=0;
    string name,command;
};
LTVector position(Key& a,Key& b,float t){
    if(!a.next.nonzero() || !b.prev.nonzero())return a.pos*(1-t)+b.pos*t;
    LTVector p,c=a.pos+a.next,d=b.pos+b.prev;
    Bezier_Evaluate(p,a.pos,c,d,b.pos,t);
    return p;
}
struct Track {
    std::vector<Key> keys;
    walk::Leaf* model=nullptr;
    unsigned char flags=0,wave=0,rotation=0;
    float duration=0,time=0;
    int direction=1,index=0;
    bool active=false,paused=false,first=false;
    void start(){
        if(active)return;
        active=first=true;paused=false;
        index=direction>0?0:int(keys.size())-1;
        time=keys[index].time;
    }
    bool load(FILE* f,walk::Collision& map){
        char name[48];unsigned count;
        if(!fread(name,48,1,f) || name[47] || !fread(&count,4,1,f) || count<2 || count>128 ||
           !fread(&flags,1,1,f) || flags>15 || !fread(&wave,1,1,f) || wave>3 ||
           !fread(&rotation,1,1,f) || rotation>3 || !fread(&duration,4,1,f) ||
           !(duration>=0 && duration<=3600))return false;
        for(auto& d:map.doors)if(!strcmp(d.data.name,name)){model=&d;break;}
        if(!model)return false;
        keys.resize(count);
        float total=0;
        for(unsigned j=0;j<count;++j){
            auto& k=keys[j];
            for(auto v:{&k.pos,&k.angles,&k.prev,&k.next})if(!fread(v,12,1,f) || !v->valid())return false;
            if(!fread(&k.time,4,1,f) || !(k.time>=0 && k.time<=3600) ||
               !readText(f,k.name) || !readText(f,k.command))return false;
            if(duration && j){
                auto& a=keys[j-1];
                auto last=a.pos;
                for(int n=1;n<=20;++n){
                    auto current=position(a,k,n/20.f);
                    total+=distance(last.point(),current.point());
                    last=current;
                }
            }else if(!duration)total+=k.time;
            k.time=total;
        }
        if(!(total>0))return false;
        if(duration)for(auto& k:keys)k.time*=duration/total;
        else duration=total;
        if(flags&1)start();
        paused=flags&4;
        return true;
    }
    void apply(){
        auto& a=keys[index];
        int next=index+direction;
        if(next<0 || next>=int(keys.size()))next=index;
        auto& b=keys[next];
        float t=b.time==a.time?0:std::clamp((time-a.time)/(b.time-a.time),0.f,1.f);
        model->offset=direction>0?position(a,b,t).point():position(b,a,1-t).point();
        float u=rotation==1?WaveFn_Sine(t):rotation==2?WaveFn_SlowOff(t):rotation==3?WaveFn_SlowOn(t):t;
        auto angle=[u](float x,float y){return x+std::remainder(y-x,2*MATH_PI)*u;};
        model->pitch=angle(a.angles.x,b.angles.x);
        model->yaw=angle(a.angles.y,b.angles.y);
        model->roll=angle(a.angles.z,b.angles.z);
    }
    void message(const string& msg){
        if(msg=="on")start();
        else if(msg=="off")active=false;
        else if(msg=="pause")paused=true;
        else if(msg=="resume" && paused){paused=false;active=true;}
        else if(msg=="forward" || msg=="backward" || msg=="reverse" || msg=="toggledir"){
            int sign=(msg=="reverse" || msg=="toggledir")?-direction:msg=="forward"?1:-1;
            if(sign!=direction && active && !first){
                int next=index+direction;
                if(next>=0 && next<int(keys.size()) && time!=keys[index].time)index=next;
            }
            direction=sign;
        }
    }
    void emit(){if(!keys[index].command.empty())script::run(keys[index].command.c_str());}
    void tick(float dt){
        if(!active || paused)return;
        if(first){first=false;emit();}
        float speed=GetKFWaveValue(1,time/duration,KFWaveType(wave));
        time=std::clamp(time+direction*dt*speed,0.f,duration);
        for(;;){
            int next=index+direction;
            if(next<0 || next>=int(keys.size())){
                apply();active=false;
                if(flags&2)start();
                return;
            }
            if((keys[next].time-time)*direction>0)break;
            index=next;emit();
        }
        apply();
    }
};
}

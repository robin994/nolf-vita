// Compiled only in the verification target. Consume abstract gameplay inputs.
// Only request the regular Cross transition after the script has exited.
namespace verify {
static FILE* tape;
static unsigned count;
static bool complete,stopped;
static void report(const char* event){
    FILE* log=fopen("ux0:data/NOLF10001/verify.log",(!level || level==49) && !count?"w":"a");
    if(!log)return;
    const auto& s=mission::s;
    fprintf(log,"%s %s actions=%u pos=%.1f,%.1f,%.1f phase=%d goal=%d health=%d kills=%d disarmed=%d rescued=%d searches=%d routes=%d exit=%d failed=%d gl=%x\n",
        levels[level],event,count,camera[0],camera[1],camera[2],s.phase,s.goal,s.health,s.kills,s.disarmed,s.rescues,s.searches,s.routes,s.exit,s.failed,unsigned(glGetError()));
    fclose(log);
}
static void run(){
    if(stopped)return;
    if(!tape){
        char file[80];
        if(level>=49)snprintf(file,sizeof(file),"ux0:data/NOLF10001/t01-%u.inputs",level-48);
        else snprintf(file,sizeof(file),"ux0:data/NOLF10001/m01-%u.inputs",level+1);
        tape=fopen(file,"rb");count=0;complete=false;
        report("begin");
        if(!tape || !play::active){stopped=true;report("load-error");return;}
    }
    mission::Action a{};
    if(fread(&a,sizeof(a),1,tape)!=1){
        fclose(tape);tape=nullptr;
        complete=mission::s.exit && !mission::s.failed;
        stopped=!complete || level==3 || level==50;
        report(complete?"passed":"unexpected-end");return;
    }
    ++count;
    if(!std::isfinite(a.x+a.z+a.pitch) || fabsf(a.x)>1 || fabsf(a.z)>1 || fabsf(a.pitch)>1.5f || !std::isfinite(a.yaw)){
        stopped=true;report("invalid-action");return;
    }
    tilt=a.pitch;
    int shot=mission::simulate(map,camera,1.f/60,a);
    if(shot>=0)play::sound=shot;
    if(mission::s.failed){stopped=true;report("failure");return;}
    if(!(count%512))report("checkpoint");
}
}

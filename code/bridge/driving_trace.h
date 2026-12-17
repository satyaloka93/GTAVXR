#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <mutex>
#include <sstream>
#include <string>
#include <windows.h>

namespace gx_drive_trace {
inline uint64_t clockUs(){
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}
struct Input {
    uint64_t stamp=0,sequence=0;
    unsigned controller=0,held=0,tracked=0,mode=0;
    int vehicle=0,sensitivity=0,markerAge=-1;
    double x=0,y=0,grip[2]{},trigger[2]{},distance[2]{-1,-1},angle[2]{},clock[2]{};
    double difference=0,target=0,command=0,pad=0,travel=0,spanX=0,spanZ=0;
    unsigned width=0,height=0;
    double heightFromHead[2]{};
    int compensation=0;
    unsigned retainMask=0; bool bikeAim=false;
    bool enabled=false,toggle=false,settled=false,paired=false,direct=false,fit=false,phone=false,menu=false;
};
struct Frame {
    Input input{};
    uint64_t time=0,id=0;
    double ms=0,hz=0,fps=0;
    unsigned mark=0;
};
inline std::string field(std::string text){
    for(auto& c:text)if(c==',' || c=='\n' || c=='\r' || c=='"')c=' ';
    return text;
}
// No file access, allocation or formatting on frame submission. A script poll
// swaps buffers, then writes the previous batch without holding the XR lock.
class Recorder {
    struct Batch {std::array<Frame,256> rows{}; unsigned size=0;};
    Batch buffer[2]{};
    unsigned writeIndex=0,dropped=0,marks=0;
    std::mutex lock,writer;
    std::atomic<int> state{0};
    uint64_t start=0,end=0,last=0,second=0,lastPoll=0;
    uint64_t lastGame=0;
    unsigned pairs=0,total=0,driving=0,hitches=0;
    double fps=0,worst=0;
    std::string hardware="unknown,unknown,left=none right=none";
    std::string game;
    std::wstring path;
    bool wrote=false,created=false;
    std::ostringstream out;
    uint64_t flushed=0;
    static constexpr int recording=1;
    static constexpr uint64_t duration=30000000;
public:
    int status()const{return state.load();}
    bool active()const{return state.load(std::memory_order_relaxed)==recording;}
    void device(const std::string& system,const std::string& runtime,const std::string& profiles){
        std::lock_guard<std::mutex> guard(lock);
        hardware=field(system)+","+field(runtime)+","+field(profiles);
    }
    int control(int action,uint64_t now){
        std::lock_guard<std::mutex> guard(lock);
        if(active() && now>end+3000000 && now>lastPoll+3000000 && writer.try_lock()){
            state=-2;writer.unlock();
        }
        if(!active()){
            if(action!=1)return state.load();
            start=lastPoll=now;end=start+duration;last=second=lastGame=0;
            marks=dropped=pairs=total=driving=hitches=0;fps=worst=0;
            buffer[0].size=buffer[1].size=writeIndex=0;
            path.clear();game.clear();wrote=created=false;gameDriver=false;flushed=now;
            state=recording;
        }else if(action==2 && now<end)++marks;
        return now>=end ? 1 : int((end-now+999999)/1000000);
    }
    void frame(const Input& in,uint64_t now,uint64_t id,double periodMs){
        std::lock_guard<std::mutex> guard(lock);
        if(!active() || now<start || now>=end || (last && now<=last))return;
        const double dt=last ? double(now-last)*.001 : 0;
        last=now;
        if(!second)second=now;
        else ++pairs;
        if(now-second>=1000000){
            fps=pairs*1000000./double(now-second);pairs=0;second=now;
        }
        auto& b=buffer[writeIndex];
        if(b.size>=b.rows.size()){++dropped;return;}
        b.rows[b.size++]={in,now,id,dt,periodMs>0 ? 1000./periodMs : 0,fps,marks};
    }
    // Only the game script supplies vehicle observations. Label each frame with
    // the last observation before it, including its age and its own vehicle ID.
    int poll(uint64_t now,const wchar_t* folder,const char* observation,bool driver,bool stop=false){
        std::lock_guard<std::mutex> single(writer);
        unsigned read,missed;std::string hardwareRow;
        bool done;
        {
            std::lock_guard<std::mutex> guard(lock);
            if(!active() || now<start)return state.load();
            lastPoll=now;done=stop || now>=end;
            read=writeIndex;writeIndex^=1;buffer[writeIndex].size=0;
            missed=dropped;hardwareRow=hardware;
        }
        try{
            if(!folder || !*folder)return state=-2;
            if(path.empty())path=std::wstring(folder)+L"\\driving-"+std::to_wstring(start)+L".csv";
            auto& b=buffer[read];
            if(b.size || done){
                if(!wrote){out.str("");out.clear();out.imbue(std::locale::classic());}
                if(!wrote)out<<"ms,pair,frame_ms,xr_period_hz,pairs_per_s,mark,menu,headset,runtime,profiles,controller,input_seq,input_age_ms,control_vehicle,route,held,tracked,grip_L,grip_R,range_L_m,range_R_m,angle_L_rad,angle_R_rad,clock_L_rad,clock_R_rad,paired,direct,travel_deg,bar_delta_m,bar_target,bar_settled,bike_pct,marker_age_ms,bars_enabled,grip_toggle,rider_fit,phone,stick_x,stick_y,LT,RT,command,pad_x,pair_dx_m,pair_dz_m,eye_width,eye_height,game_age_ms,vehicle,model,type,role,speed_mps,steering_scale,steering_deg,lock_deg,rpm,gear,steer_input,throttle,brake,flag,bike_aim,retain_zone_mask,hand_minus_head_y_L_m,hand_minus_head_y_R_m,bike_deadzone_comp_pct\n";
                out<<std::fixed<<std::setprecision(4);
                for(unsigned i=0;i<b.size;++i){
                    const auto& f=b.rows[i];const auto& a=f.input;
                    const bool fresh=a.stamp>=start && f.time>=a.stamp;
                    const double age=fresh ? double(f.time-a.stamp)*.001 : -1;
                    const bool slow=f.hz>0 && f.ms>1500./f.hz;
                    const bool sample=lastGame && f.time>=lastGame;
                    ++total;if(sample && gameDriver)++driving;
                    if(!a.menu && slow)++hitches;
                    if(!a.menu)worst=std::max(worst,f.ms);
                    out<<double(f.time-start)*.001<<','<<f.id<<','<<f.ms<<','<<f.hz<<','<<f.fps<<','<<f.mark<<','<<a.menu<<','<<hardwareRow<<','
                       <<(a.controller==1?"psvr2":a.controller==2?"quest":"other")<<','<<a.sequence<<','<<age<<','<<a.vehicle<<','
                       <<(a.mode==1?"wheel":a.mode==2?"bars":"native")<<','<<a.held<<','<<a.tracked<<','<<a.grip[0]<<','<<a.grip[1]<<','
                       <<a.distance[0]<<','<<a.distance[1]<<','<<a.angle[0]<<','<<a.angle[1]<<','<<a.clock[0]<<','<<a.clock[1]<<','
                       <<a.paired<<','<<a.direct<<','<<a.travel<<','<<a.difference<<','<<a.target<<','<<a.settled<<','<<a.sensitivity<<','
                       <<a.markerAge<<','<<a.enabled<<','<<a.toggle<<','<<a.fit<<','<<a.phone<<','<<a.x<<','<<a.y<<','<<a.trigger[0]<<','
                       <<a.trigger[1]<<','<<a.command<<','<<a.pad<<','<<a.spanX<<','<<a.spanZ<<','<<a.width<<','<<a.height<<','
                       <<(sample ? double(f.time-lastGame)*.001 : -1)<<','
                       <<(sample ? game : "0,unknown,unknown,unknown,,,,,,,,,")<<',';
                    if(a.menu)out<<"menu ";
                    if(slow)out<<"slow_pair ";
                    if(age<0 || age>60)out<<"stale_input ";
                    if(!sample || f.time-lastGame>150000)out<<"stale_game ";
                    if((a.held&a.tracked)!=a.held)out<<"lost_tracking ";
                    if(a.mode==2 && (a.markerAge<0 || a.markerAge>150))out<<"stale_bars ";
                    if(a.mode==2 && a.held==3 && !a.settled)out<<"settling ";
                    if(a.mode==2 && a.settled && std::abs(a.target-a.command)>.20)out<<"bar_filter ";
                    if(a.mode==1 && a.held && !a.direct)out<<"pad_path ";
                    out<<','<<a.bikeAim<<','<<a.retainMask<<','<<a.heightFromHead[0]<<','<<a.heightFromHead[1]<<','<<a.compensation<<'\n';
                }
                if(done)out<<"# "<<(stop?"partial":"complete")<<" pairs="<<total<<" driving_pairs="<<driving
                    <<" over_1.5_periods="<<hitches<<" worst_ms="<<worst<<" queue_drops="<<missed<<" marks="<<marks<<'\n';
                if(done || now-flushed>=500000){
                    std::ofstream file(path.c_str(),std::ios::binary|(created?std::ios::app:std::ios::trunc));
                    file<<out.str();file.close();
                    if(!file || !out)return state=-2;
                    created=true;out.str("");flushed=now;
                }
                wrote=true;
            }
            if(done)return state=driving?-1:-3;
            lastGame=now;game=observation?observation:"";gameDriver=driver;
            return recording;
        }catch(...){return state=-2;}
    }
private:
    bool gameDriver=false;
};
inline Recorder recorder;
}

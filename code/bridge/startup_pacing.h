#pragma once
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <atomic>
#include <algorithm>
#include <cstdint>
#include <iomanip>
#include <sstream>

// Full-session pacing. Bridge lock and immediate-context ownership as for Perf147.
// GPU timestamps measure queue spans (including bubbles and interop waits),
// not shader occupancy. No extra Flush, fence wait or per-frame log output.
namespace native_xr {
struct StartupPacing {
    using Tick = long long;
    static Tick now() noexcept { LARGE_INTEGER t{}; QueryPerformanceCounter(&t); return t.QuadPart; }
    enum Phase { Wait, Setup, BeforeLeft, Left, Between, Right, Tail, End, Done };
    Tick t[Done+1]{}, frequency{}, start{}, window{}, previous{};
    enum Mode : unsigned { Play, Wheel, Menu, Cheeky, Held, Mixed, Modes };
    static constexpr const char* names[Modes]={"play","wheel","menu","cheeky","held","mixed"};
    // Script and render callbacks can run on different threads. Publish flags
    // and timestamp together. Expire stale samples across pause or script unload.
    inline static std::atomic<uint64_t> hudReport{};
    static void reportHud(unsigned flags,uint64_t ms) noexcept {
        hudReport.store((ms<<3)|4u|(flags&3u),std::memory_order_relaxed);
    }
    static unsigned latestHud(uint64_t ms) noexcept {
        const auto sample=hudReport.load(std::memory_order_relaxed);
        return ms-(sample>>3)<120 ? unsigned(sample&7u) : 0u;
    }
    static Mode classify(unsigned version,bool cheeky,unsigned hud) noexcept {
        const bool wheel=version==2 || (hud&1u);
        const bool menu=version==1 || version==3;
        if(unsigned(wheel)+unsigned(menu)+unsigned(cheeky)>1)return Mixed;
        if(menu)return Menu;
        if(cheeky)return Cheeky;
        if(wheel)return Wheel;
        return (hud&2u)?Held:Play;
    }
    unsigned hudFlags{},overlayVersion{};
    Tick beginEntry{};
    struct Display {
        double fps{},interval{},p95{},gpu{},pair{},hud{};
        unsigned revision{};
    } display;
    struct Group {
        unsigned frames{}, intervals{}, slow{}, samples{};
        double dt{}, maxMs{}, gpuMs{}, overlayMs{}, overlayMax{}, betweenCalls{}, preWait{}, wait{};
    };
    bool enabled{}, paired{}, drawn{};
    double overlayMs{};
    struct Counts {
        unsigned frames{}, skipped{}, pairs{}, bikes{}, vehicles{}, intervals{}, over{}, gpu{}, invalid{};
        unsigned pause{}, drawn{}, pairSamples{}, reports{}, nativeWheel{}, held{}, versions[4]{};
        double sum[Done]{}, gap{}, period{}, maxInterval{}, queue[4]{}, intervalsMs{}, pairMs{};
        Group group[Modes]{};
        std::array<float,256> cadence{};
    } n;
    struct Usage {
        DWORD thread{};
        uint64_t threadCpu{}, processCpu{}, read{};
        static uint64_t total(FILETIME k,FILETIME u) noexcept {
            return (uint64_t(k.dwHighDateTime+uint64_t(u.dwHighDateTime))<<32)+k.dwLowDateTime+uint64_t(u.dwLowDateTime);
        }
        static Usage sample() noexcept {
            Usage s{};
            FILETIME a{},b{},k{},u{};
            if(GetThreadTimes(GetCurrentThread(),&a,&b,&k,&u)){
                s.thread=GetCurrentThreadId(); s.threadCpu=total(k,u);
            }
            if(GetProcessTimes(GetCurrentProcess(),&a,&b,&k,&u))s.processCpu=total(k,u);
            IO_COUNTERS io{};
            if(GetProcessIoCounters(GetCurrentProcess(),&io))s.read=io.ReadTransferCount;
            return s;
        }
    } usage;
    struct Slot {
        Microsoft::WRL::ComPtr<ID3D11Query> disjoint,stamp[5];
        uint64_t frame{};
        unsigned marks{};
        bool pending{}, valid{}, pair{};
        Mode mode{};
    } slots[3];
    Slot* active{};
    bool gpuEnabled{};
    void init(Tick hz, ID3D11Device* dev) noexcept {
        frequency=hz; enabled=hz>0;
        if(!enabled || !dev)return;
        for(auto& s: slots){
            D3D11_QUERY_DESC d{D3D11_QUERY_TIMESTAMP_DISJOINT,0};
            if(FAILED(dev->CreateQuery(&d,&s.disjoint)))return;
            d.Query=D3D11_QUERY_TIMESTAMP;
            for(auto& q:s.stamp)if(FAILED(dev->CreateQuery(&d,&q)))return;
        }
        gpuEnabled=true;
    }
    void collect(ID3D11DeviceContext* ctx,uint64_t frame) noexcept {
        for(auto& s:slots){
            if(!s.pending || frame<s.frame+3)continue;
            constexpr UINT flags=D3D11_ASYNC_GETDATA_DONOTFLUSH;
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT d{};
            HRESULT h=ctx->GetData(s.disjoint.Get(),&d,sizeof(d),flags);
            if(h==S_FALSE)continue;
            UINT64 v[5]{};
            if(h==S_OK && !d.Disjoint && d.Frequency && s.valid){
                for(unsigned i=0;i<5 && h==S_OK;++i)
                    h=ctx->GetData(s.stamp[i].Get(),&v[i],sizeof(v[i]),flags);
                if(h==S_FALSE)continue;
                if(h==S_OK && std::is_sorted(v,v+5)){
                    const double ms=1000./double(d.Frequency);
                    for(unsigned i=0;i<4;++i)n.queue[i]+=double(v[i+1]-v[i])*ms;
                    if(s.pair){++n.pairSamples;n.pairMs+=double(v[3]-v[2])*ms;}
                    ++n.group[s.mode].samples;
                    n.group[s.mode].gpuMs+=double(v[4]-v[0])*ms;
                    ++n.gpu;
                }else ++n.invalid;
            }else if(s.valid)++n.invalid;
            s.pending=false;
        }
    }
    void stamp(ID3D11DeviceContext* ctx,unsigned index) noexcept {
        if(active && active->marks==index){ctx->End(active->stamp[index].Get());++active->marks;}
    }
    void open(ID3D11DeviceContext* ctx,uint64_t frame,bool visible) noexcept {
        if(!enabled)return;
        if(gpuEnabled){
            collect(ctx,frame);
            if(visible && frame%13==3){
                for(auto& s:slots)if(!s.pending){
                    active=&s;s.frame=frame;s.marks=0;s.valid=false;
                    ctx->Begin(s.disjoint.Get());stamp(ctx,0);break;
                }
            }
        }
        t[BeforeLeft]=now();
    }
    void seal(ID3D11DeviceContext* ctx,bool world,Mode mode=Play) noexcept {
        if(!active)return;
        stamp(ctx,4);
        ctx->End(active->disjoint.Get());
        active->pending=true;
        active->valid=world && active->marks==5;
        active->pair=paired;active->mode=mode;
        active=nullptr;
    }
    void close(ID3D11DeviceContext* ctx) noexcept {
        seal(ctx,false);
        for(auto& s:slots)s=Slot{};
        enabled=gpuEnabled=false;
        hudReport.store(0,std::memory_order_relaxed);
    }
    void beginWait(Tick at,Tick entry=0) noexcept {
        if(!enabled)return;
        if(!start){window=start=at;usage=Usage::sample();}
        beginEntry=(entry && entry<=at)?entry:at;hudFlags=overlayVersion=0;
        std::fill(t,t+Done+1,0);paired=drawn=false;overlayMs=0;t[Wait]=at;
    }
    void mark(Phase phase) noexcept {if(enabled)t[phase]=now();}
    template<class Log>
    void finish(Tick at,uint64_t frame,double periodMs,bool world,int vehicle,const Log& log,Mode mode=Play,bool pause=false) noexcept {
        if(!enabled || !start)return;
        t[Done]=at;
        const double scale=1000./double(frequency);
        if(world && periodMs>0 && t[Wait]>0 && std::is_sorted(t,t+Done+1)){
            auto& group=n.group[mode];
            ++group.frames;
            n.reports+=(hudFlags&4u)!=0;n.nativeWheel+=(hudFlags&1u)!=0;n.held+=(hudFlags&2u)!=0;
            if(overlayVersion<4)++n.versions[overlayVersion];
            group.preWait+=double(t[Wait]-beginEntry)*scale;
            group.wait+=double(t[Setup]-t[Wait])*scale;
            group.overlayMs+=overlayMs;
            group.overlayMax=std::max(group.overlayMax,overlayMs);
            n.drawn+=drawn;
            ++n.frames;n.pairs+=paired;n.bikes+=vehicle==3;n.vehicles+=vehicle!=0;
            n.period+=periodMs;
            for(unsigned i=0;i<Done;++i)n.sum[i]+=double(t[i+1]-t[i])*scale;
            if(previous && previous<=t[Wait]){
                const double dt=double(at-previous)*scale;
                group.betweenCalls+=double(std::max<Tick>(0,beginEntry-previous))*scale;
                ++group.intervals;group.dt+=dt;group.maxMs=std::max(group.maxMs,dt);
                group.slow+=dt>periodMs*1.1;
                n.intervalsMs+=dt;
                n.gap+=double(t[Wait]-previous)*scale;
                n.maxInterval=std::max(n.maxInterval,dt);
                n.over+=dt>periodMs*1.1;
                if(n.intervals<n.cadence.size())n.cadence[n.intervals]=float(dt);
                ++n.intervals;
            }
            previous=at;
        }else{++n.skipped;n.pause+=pause;previous=0;}
        if(at-window<frequency)return;
        const auto u=Usage::sample();
        try {
            const unsigned f=std::max(1u,n.frames),g=std::max(1u,n.gpu);
            const auto count=std::min(size_t(n.intervals),n.cadence.size());
            std::sort(n.cadence.begin(),n.cadence.begin()+count);
            const double p95=count?n.cadence[(count*95-1)/100]:0;
            const double gpu=(n.queue[0]+n.queue[1]+n.queue[2]+n.queue[3])/g;
            display={n.intervalsMs>0?1000.*n.intervals/n.intervalsMs:0.,
                     n.intervalsMs/std::max(1u,n.intervals),p95,gpu,
                     n.pairMs/std::max(1u,n.pairSamples),n.queue[3]/g,display.revision+1};
            std::ostringstream s;
            s<<std::fixed<<std::setprecision(3)<<"FRAME_PACING frame="<<frame<<" qpc="<<at
             <<" elapsed_s="<<double(at-start)/double(frequency)<<" window_ms="<<double(at-window)*scale
             <<" world="<<n.frames<<" skipped="<<n.skipped<<" pairs="<<n.pairs
             <<" vehicle="<<n.vehicles<<" bike="<<n.bikes<<" period_ms="<<n.period/f
             <<" intervals="<<n.intervals<<" over110="<<n.over
             <<" interval_ms="<<display.interval<<" p95_ms="<<p95<<" max_ms="<<n.maxInterval
             <<" outside_ms="<<n.gap/std::max(1u,n.intervals);
            constexpr const char* labels[]={"wait","setup","before_left","left","between","right","tail","end"};
            for(unsigned i=0;i<Done;++i)s<<' '<<labels[i]<<"_ms="<<n.sum[i]/f;
            s<<" gpu_samples="<<n.gpu<<" gpu_invalid="<<n.invalid
             <<" queue_left_ms="<<n.queue[0]/g<<" queue_to_right_ms="<<n.queue[1]/g<<" queue_pair_ms="<<display.pair
             <<" pair_samples="<<n.pairSamples<<" gpu_ms="<<gpu<<" hud_ms="<<display.hud
             <<" overlay_frames="<<n.drawn<<" pause="<<n.pause
             <<" hud_reports="<<n.reports<<" hud_wheel="<<n.nativeWheel<<" selector_held="<<n.held
             <<" list_ui="<<n.versions[1]<<" radial_ui="<<n.versions[2]<<" trainer_ui="<<n.versions[3];
            for(unsigned i=0;i<Modes;++i){
                const auto& c=n.group[i];
                if(!c.frames && !c.samples)continue;
                const auto tag=names[i];
                s<<' '<<tag<<"_frames="<<c.frames<<' '<<tag<<"_intervals="<<c.intervals
                 <<' '<<tag<<"_over110="<<c.slow<<' '<<tag<<"_max_ms="<<c.maxMs
                 <<' '<<tag<<"_interval_ms="<<c.dt/std::max(1u,c.intervals)
                 <<' '<<tag<<"_gpu_n="<<c.samples<<' '<<tag<<"_gpu_ms="<<c.gpuMs/std::max(1u,c.samples)
                 <<' '<<tag<<"_draw_ms="<<c.overlayMs/std::max(1u,c.frames)<<' '<<tag<<"_draw_max_ms="<<c.overlayMax
                 <<' '<<tag<<"_gap_ms="<<c.betweenCalls/std::max(1u,c.intervals)
                 <<' '<<tag<<"_prewait_ms="<<c.preWait/std::max(1u,c.frames)
                 <<' '<<tag<<"_wait_ms="<<c.wait/std::max(1u,c.frames);
            }
            if(u.thread && u.thread==usage.thread && u.threadCpu>=usage.threadCpu)
                s<<" thread_cpu_ms="<<double(u.threadCpu-usage.threadCpu)/10000.;
            if(u.processCpu>=usage.processCpu)s<<" process_cpu_ms="<<double(u.processCpu-usage.processCpu)/10000.;
            if(u.read>=usage.read)s<<" read_mib="<<double(u.read-usage.read)/1048576.;
            log(s.str());
        }catch(...){} // Diagnostics must never fail a frame.
        window=at;usage=u;n={};
    }
};
}

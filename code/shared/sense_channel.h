#pragma once
#include <windows.h>
#include <array>
#include <cstring>
#include <cstdint>

namespace gx_sense {
constexpr wchar_t mappingName[]=L"Local\\GTAVXR.SenseHaptics.v2";
constexpr wchar_t ownerName[]=L"Local\\GTAVXR.SenseHaptics.Owner.v1";
constexpr uint32_t version=0x47530102;
constexpr uint32_t leaseMs=160;
enum ShotKind { Single=1, Automatic=2, Heavy=3, Shotgun=4 };
// All timestamps use the same Windows monotonic clock across both processes.
struct Frame {
    uint32_t server, game, tick, vehicle, gripMask, gear, strength;
    uint32_t level[2], hz[2]; // quantized road amplitude (0..1000), frequency
    uint32_t gunMask,gunPull,brakePull; // persistent trigger profiles, independent of shot edges
    uint32_t shotId, shotTick, kind, hand, support, shotLevel;
};
struct Channel {
    LONG signature, epoch, ready, heartbeat, sequence;
    LONG words[sizeof(Frame)/sizeof(LONG)];
};
inline uint32_t load(LONG& word){return uint32_t(InterlockedCompareExchange(&word,0,0));}
inline void put(LONG& word,uint32_t value){InterlockedExchange(&word,LONG(value));}
inline bool live(Channel& c,uint32_t now){
    return load(c.signature)==version && load(c.ready)==1 && now-load(c.heartbeat)<=leaseMs;
}
inline void publish(Channel& c,const Frame& f){
    std::array<LONG,sizeof(Frame)/4> words;
    static_assert(sizeof(words)==sizeof(f));
    std::memcpy(words.data(),&f,sizeof(f));
    put(c.sequence,(load(c.sequence)&~1u)+1u);
    for(size_t i=0;i<words.size();++i)InterlockedExchange(&c.words[i],words[i]);
    InterlockedIncrement(&c.sequence);
}
inline bool snapshot(Channel& c,Frame& f){
    const auto seq=load(c.sequence);
    if(seq&1)return false;
    std::array<LONG,sizeof(Frame)/4> words;
    for(size_t i=0;i<words.size();++i)words[i]=LONG(load(c.words[i]));
    if(load(c.sequence)!=seq)return false;
    std::memcpy(&f,words.data(),sizeof(f));
    return true;
}
class Client {
    const wchar_t* name;
    HANDLE mapping=nullptr;
    Channel* shared=nullptr;
    uint64_t nextOpen=0;
    uint32_t server=0;
public:
    Frame frame{};
    bool active=false;
    explicit Client(const wchar_t* mapping=mappingName) : name(mapping) {}
    Client(const Client&)=delete;
    ~Client(){close();}
    void close(){
        if(shared){
            if(active && server==load(shared->epoch))publish(*shared,{});
            UnmapViewOfFile(shared);shared=nullptr;
        }
        if(mapping){CloseHandle(mapping);mapping=nullptr;}
        active=false;frame={};nextOpen=0;
    }
    void begin(uint64_t now,bool eligible){
        if(!eligible){
            if(active)close();
            return;
        }
        if(!shared && now>=nextOpen){
            nextOpen=now+500;
            mapping=OpenFileMappingW(FILE_MAP_READ|FILE_MAP_WRITE,FALSE,name);
            if(mapping){
                shared=static_cast<Channel*>(MapViewOfFile(mapping,FILE_MAP_READ|FILE_MAP_WRITE,0,0,sizeof(Channel)));
                if(!shared){CloseHandle(mapping);mapping=nullptr;}
            }
        }
        active=shared && live(*shared,uint32_t(now));
        if(!active){frame={};return;}
        auto epoch=load(shared->epoch);
        if(epoch!=server){server=epoch;frame={};}
        frame.server=server;frame.game=GetCurrentProcessId();frame.tick=uint32_t(now);
        frame.gunMask=frame.gunPull=frame.brakePull=0;
        frame.vehicle=frame.gripMask=frame.gear=frame.strength=0;
        for(int i=0;i<2;++i)frame.level[i]=frame.hz[i]=0;
    }
    void finish(){if(active)publish(*shared,frame);}
};
}

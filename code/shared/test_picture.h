#pragma once
#include <atomic>
#include <cstdint>

namespace gx_picture {
enum Status { Idle=0, WaitingForWorld=-1, Writing=-2, Saved=-3, Failed=-4 };

// A positive value stores the deadline. A second press while pending keeps
// the original deadline. Only the render thread that claims it may finish it.
class Timer {
    std::atomic<int64_t> state_{Idle};
public:
    int status(uint64_t now,bool request=false) {
        auto value=state_.load();
        if(request){
            const auto deadline=static_cast<int64_t>(now+10000);
            while(value==Idle || value==Saved || value==Failed){
                if(state_.compare_exchange_weak(value,deadline)){value=deadline;break;}
            }
        }
        if(value<=0)return static_cast<int>(value);
        return uint64_t(value)>now ? int((uint64_t(value)-now+999)/1000) : WaitingForWorld;
    }
    bool pending()const {return state_.load(std::memory_order_relaxed)>0;}
    bool claim(uint64_t now){
        auto deadline=state_.load();
        return deadline>0 && uint64_t(deadline)<=now && state_.compare_exchange_strong(deadline,Writing);
    }
    void finish(bool saved){state_=saved ? Saved : Failed;}
};
}

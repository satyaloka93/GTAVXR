// Shared by the script tick (NPC animation) and the stereo hand target producer.
// Only the displayed translation is corrected. Aim, input and raw tracking stay independent.
struct PedContactHands {
    std::mutex mutex;
    std::atomic<uint64_t> requested{0};
    uint64_t sample=0, input=0, updated=0;
    unsigned tracked=0, inputMask=0, corrected=0;
    float raw[6]{}, applied[6]{}, delta[6]{}, grip[2]{},curl[2]{};

    bool wanted(uint64_t now) const {return now-requested.load(std::memory_order_relaxed)<400;}
    void buttons(const GxInput& in,bool available,uint64_t now){
        if(!wanted(now))return;
        std::lock_guard<std::mutex> lock(mutex);
        input=now;inputMask=available ? in.active_hands : 0;
        std::copy_n(in.grip,2,grip);
        for(unsigned h=0;h<2;h++)curl[h]=in.trigger[h]>.40f ? 0.f : in.grip[h];
    }
    void positions(GxHandTargets& out,bool available,uint64_t now){
        if(!wanted(now))return;
        std::lock_guard<std::mutex> lock(mutex);
        sample=now;tracked=available ? out.valid_mask&3 : 0;
        corrected &= tracked;
        for(unsigned h=0;h<2;++h){
            double travel2=0;
            for(unsigned k=0;k<3;++k){
                double travel=out.world[h][12+k]-raw[3*h+k];travel2+=travel*travel;
            }
            // Keep a stationary display contact across one screenshot hitch.
            // A moving, missing or substantially delayed hand gets a new solve.
            bool fresh=now-updated<75 || (now-updated<400 && travel2<.0004);
            for(unsigned k=0;k<3;++k){
            unsigned i=3*h+k;
            raw[i]=float(out.world[h][12+k]);
            applied[i]=(corrected&(1u<<h)) && fresh ? delta[i] : 0.f;
            out.world[h][12+k]+=applied[i];
            }
        }
    }
    int squeeze(float* out,uint64_t now){
        requested.store(now,std::memory_order_relaxed);
        std::lock_guard<std::mutex> lock(mutex);
        if(now-input>=100)return 0;
        std::copy_n(curl,2,out);return inputMask;
    }
    int read(float* out,uint64_t now){
        requested.store(now,std::memory_order_relaxed);
        std::lock_guard<std::mutex> lock(mutex);
        if(now-sample>=75 || now-input>=100)return -1;
        std::copy_n(raw,6,out);std::copy_n(applied,6,out+6);std::copy_n(grip,2,out+12);
        return tracked & inputMask;
    }
    void write(int mask,const float* d,uint64_t now){
        std::lock_guard<std::mutex> lock(mutex);
        updated=now;corrected=mask & tracked & inputMask & 3;
        for(unsigned h=0;h<2;++h)if(corrected&(1u<<h)){
            for(unsigned k=0;k<3;++k){
                float n=d[3*h+k];
                if(!std::isfinite(n) || std::abs(n)>.5f){corrected &= ~(1u<<h);break;}
                delta[3*h+k]=n;
            }
        }
    }
};
inline PedContactHands pedContact;

// On demand for the on-foot Stun Rod draw pose. Capture before contact offsets.
struct FootWristTargets {
    std::atomic<uint64_t> requested{0};
    std::mutex mutex;
    uint64_t sampled=0;
    unsigned mask=0;
    float world[32]{};

    void capture(const GxHandTargets& hands,bool available,uint64_t now){
        if(now-requested.load(std::memory_order_relaxed)>=100)return;
        std::lock_guard<std::mutex> lock(mutex);
        sampled=now;mask=available ? hands.valid_mask&3u : 0u;
        for(unsigned h=0;h<2;++h)if(mask&(1u<<h))
            for(unsigned k=0;k<16;++k)world[16*h+k]=float(hands.world[h][k]);
    }
    int read(float* out,uint64_t now){
        const auto previous=requested.exchange(now,std::memory_order_relaxed);
        std::lock_guard<std::mutex> lock(mutex);
        if(now-previous>=100 || now-sampled>=75)return 0;
        std::copy_n(world,32,out);return int(mask);
    }
};
inline FootWristTargets footWristTargets;

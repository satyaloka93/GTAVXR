#pragma once
#include "bike_audio_band.h"
#include <windows.h>
#include <atomic>
#include <mutex>
#include <thread>
namespace gx_bike {
float hapticGain(bool driving=true);
struct AudioReading { BassFrame frame{}; BassFrame lowBand{}; uint64_t tick=0; HRESULT status=S_FALSE; };
class BikeAudio {
public:
    void enable(bool active,bool foot=false);
    AudioReading read();
    void close();
    ~BikeAudio(){close();}
private:
    void run();
    HRESULT capture();
    void publish(BassFrame frame,HRESULT status,BassFrame lowBand={});
    std::thread worker;
    HANDLE changed=nullptr,stop=nullptr;
    std::atomic<bool> enabled{false},onFoot{false};
    std::mutex mutex;
    AudioReading reading;
};
}

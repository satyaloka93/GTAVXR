#include "bike_audio.h"
#include <audioclient.h>
#include <audioclientactivationparams.h>
#include <mmdeviceapi.h>
#include <wrl.h>

namespace gx_bike {
using namespace Microsoft::WRL;
float hapticGain(bool driving){
    wchar_t path[MAX_PATH];
    auto n=GetEnvironmentVariableW(L"GTAVXR_VR_SETTINGS",path,MAX_PATH);
    if(!n || n>=MAX_PATH)return 1.f;
    if(driving && !GetPrivateProfileIntW(L"VR",L"driving_rumble",1,path))return 0.f;
    return std::min(200u,GetPrivateProfileIntW(L"VR",L"haptic_percent",150,path))/150.f;
}
namespace {
struct Event {
    HANDLE value=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    ~Event(){if(value)CloseHandle(value);}
};
class Completion final : public RuntimeClass<RuntimeClassFlags<ClassicCom>,IActivateAudioInterfaceCompletionHandler,FtmBase> {
public:
    Event ready;
    STDMETHOD(ActivateCompleted)(IActivateAudioInterfaceAsyncOperation*) override {
        SetEvent(ready.value);
        return S_OK;
    }
};
}

void BikeAudio::enable(bool active,bool foot){
    onFoot.store(foot,std::memory_order_relaxed);
    if(active==enabled.load())return;
    if(!worker.joinable()){
        if(!changed)changed=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!stop)stop=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(!changed || !stop)return;
        worker=std::thread(&BikeAudio::run,this);
    }
    enabled.store(active);
    if(!active)publish({},S_FALSE);
    SetEvent(changed);
}
void BikeAudio::close(){
    enabled.store(false);
    if(worker.joinable()){SetEvent(stop);worker.join();}
    if(changed){CloseHandle(changed);changed=nullptr;}
    if(stop){CloseHandle(stop);stop=nullptr;}
    publish({},S_FALSE);
}
void BikeAudio::publish(BassFrame frame,HRESULT status,BassFrame lowBand){
    std::lock_guard<std::mutex> lock(mutex);
    reading={frame,lowBand,GetTickCount64(),status};
}
AudioReading BikeAudio::read(){
    std::lock_guard<std::mutex> lock(mutex);
    auto value=reading;
    if(!enabled.load() || GetTickCount64()-value.tick>125)value.frame=value.lowBand={};
    return value;
}
void BikeAudio::run(){
    HRESULT init=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if(FAILED(init)){publish({},init);return;}
    HANDLE events[]={stop,changed};
    while(WaitForSingleObject(stop,0)==WAIT_TIMEOUT){
        DWORD delay=INFINITE;
        if(enabled.load()){
            HRESULT hr=capture();
            publish({},hr);
            delay=enabled.load()?2000:INFINITE;
        }
        if(WaitForMultipleObjects(2,events,FALSE,delay)==WAIT_OBJECT_0)break;
    }
    CoUninitialize();
}
HRESULT BikeAudio::capture(){
    float gain=hapticGain();
    if(gain<=0 && !onFoot.load())return S_FALSE;
    auto refresh=GetTickCount64()+1000;
    AUDIOCLIENT_ACTIVATION_PARAMS params{};
    params.ActivationType=AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
    params.ProcessLoopbackParams.TargetProcessId=GetCurrentProcessId();
    params.ProcessLoopbackParams.ProcessLoopbackMode=PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
    PROPVARIANT variant{};
    variant.vt=VT_BLOB;
    variant.blob={sizeof(params),reinterpret_cast<BYTE*>(&params)};
    auto done=Make<Completion>();
    if(!done || !done->ready.value)return E_OUTOFMEMORY;
    ComPtr<IActivateAudioInterfaceAsyncOperation> operation;
    HRESULT hr=ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK,__uuidof(IAudioClient),
                                           &variant,done.Get(),&operation);
    if(FAILED(hr))return hr;
    // Keep the completion handler and its DLL alive until the activation callback returns.
    if(WaitForSingleObject(done->ready.value,INFINITE)!=WAIT_OBJECT_0)return E_FAIL;
    ComPtr<IUnknown> result;
    HRESULT activation;
    hr=operation->GetActivateResult(&activation,&result);
    if(FAILED(hr) || FAILED(activation))return FAILED(hr) ? hr : activation;
    if(!enabled.load())return S_FALSE;
    ComPtr<IAudioClient> client;
    if(FAILED(hr=result.As(&client)))return hr;
    WAVEFORMATEX wave{WAVE_FORMAT_PCM,2,44100,176400,4,16,0};
    DWORD flags=AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM;
    if(FAILED(hr=client->Initialize(AUDCLNT_SHAREMODE_SHARED,flags,0,0,&wave,nullptr)))return hr;
    Event packet;
    if(!packet.value)return E_OUTOFMEMORY;
    if(FAILED(hr=client->SetEventHandle(packet.value)))return hr;
    ComPtr<IAudioCaptureClient> stream;
    if(FAILED(hr=client->GetService(IID_PPV_ARGS(&stream))))return hr;
    if(FAILED(hr=client->Start()))return hr;
    publish({},S_OK);
    StereoBass bass;
    HANDLE events[]={stop,changed,packet.value};
    while(enabled.load()){
        if(GetTickCount64()>=refresh){
            gain=hapticGain();
            if(gain<=0 && !onFoot.load())break;
            refresh=GetTickCount64()+1000;
        }
        DWORD event=WaitForMultipleObjects(3,events,FALSE,1000);
        if(event==WAIT_TIMEOUT)continue;
        if(event==WAIT_OBJECT_0)break;
        if(event==WAIT_OBJECT_0+1)continue;
        if(event!=WAIT_OBJECT_0+2)return E_FAIL;
        UINT32 count=0;
        while(SUCCEEDED(hr=stream->GetNextPacketSize(&count)) && count && enabled.load()){
            BYTE* bytes=nullptr;DWORD state=0;
            if(FAILED(hr=stream->GetBuffer(&bytes,&count,&state,nullptr,nullptr)))return hr;
            if(state&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)bass=StereoBass{};
            auto* pcm=reinterpret_cast<const int16_t*>(bytes);
            bool silent=(state&AUDCLNT_BUFFERFLAGS_SILENT) || !pcm;
            BassFrame frame{};
            bool updated=false;
            for(UINT32 i=0;i<count;++i)
                updated |= bass.push(silent?0:pcm[2*i],silent?0:pcm[2*i+1],frame);
            if(FAILED(hr=stream->ReleaseBuffer(count)))return hr;
            if(updated && enabled.load()){
                for(auto& side:frame.side)side.amplitude=std::min(.9f,side.amplitude*gain);
                publish(frame,S_OK,bass.lowBand);
            }
        }
        if(FAILED(hr))return hr;
    }
    client->Stop();
    return S_FALSE;
}
}

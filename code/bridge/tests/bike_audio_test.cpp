#include "../bike_audio.h"
#include "../storm_haptics.h"
#include <cstdio>
#include <cstdlib>

#include <audioclient.h>
#include <string>
#include <mmdeviceapi.h>
#include <initguid.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;

// Optional integration test. Only render into the explicitly selected
// non-default virtual endpoint, with a private audio session.
bool stereoProof(gx_bike::BikeAudio& audio,const wchar_t* requested){
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDeviceCollection> endpoints;
    ComPtr<IMMDevice> endpoint,defaultDevice;
    ComPtr<IAudioClient> client;
    ComPtr<IAudioRenderClient> render;
    GUID session{};
    WAVEFORMATEX fmt{WAVE_FORMAT_PCM,2,44100,176400,4,16,0};
    if(FAILED(CoCreateGuid(&session)) ||
       FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&devices))) ||
       FAILED(devices->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,&endpoints)) ||
       FAILED(devices->GetDefaultAudioEndpoint(eRender,eConsole,&defaultDevice)))return false;
    UINT n=0;endpoints->GetCount(&n);
    for(UINT i=0;i<n;++i){
        ComPtr<IMMDevice> item;ComPtr<IPropertyStore> props;
        if(FAILED(endpoints->Item(i,&item)) || FAILED(item->OpenPropertyStore(STGM_READ,&props)))continue;
        PROPVARIANT name{};
        bool match=SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName,&name)) &&
                   name.vt==VT_LPWSTR && std::wstring(name.pwszVal)==requested;
        PropVariantClear(&name);
        if(match){endpoint=item;break;}
    }
    if(!endpoint)return false;
    LPWSTR id=nullptr,defaultId=nullptr;
    if(FAILED(endpoint->GetId(&id)) || FAILED(defaultDevice->GetId(&defaultId)))return false;
    bool separate=wcscmp(id,defaultId)!=0;
    CoTaskMemFree(id);CoTaskMemFree(defaultId);
    if(!separate || FAILED(endpoint->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,&client)) ||
       FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM,200000,0,&fmt,&session)) ||
       FAILED(client->GetService(IID_PPV_ARGS(&render))))return false;
    UINT32 capacity=0;
    if(FAILED(client->GetBufferSize(&capacity)) || FAILED(client->Start()))return false;
    unsigned sample=0;bool seen=false;
    auto deadline=GetTickCount64()+1200;
    while(GetTickCount64()<deadline && !seen){
        UINT32 padding=0;
        if(FAILED(client->GetCurrentPadding(&padding)) || padding>capacity)break;
        BYTE* bytes=nullptr;
        auto count=capacity-padding;
        if(count){
            if(FAILED(render->GetBuffer(count,&bytes)))break;
            auto* pcm=reinterpret_cast<int16_t*>(bytes);
            for(UINT32 i=0;i<count;++i,++sample){
                double phase=6.283185307179586*sample/44100;
                pcm[2*i]=int16_t(1300*std::sin(phase*62));
                pcm[2*i+1]=int16_t(600*std::sin(phase*134));
            }
            if(FAILED(render->ReleaseBuffer(count,0)))break;
        }
        auto frame=audio.read().frame;
        seen=std::abs(frame.side[0].hz-62)<4 && std::abs(frame.side[1].hz-134)<4 &&
             frame.side[0].amplitude>2*frame.side[1].amplitude && frame.side[1].amplitude>.015f;
        Sleep(3);
    }
    client->Stop();
    return seen;
}

void check(bool ok,const char* message){
    if(!ok){std::fprintf(stderr,"%s\n",message);std::exit(1);}
}
int wmain(int argc,wchar_t** argv){
    check(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)),"test COM apartment");
    gx_bike::StereoBass bass;
    gx_bike::BassFrame frame;
    auto feed=[&](float hzL,float gainL,float hzR,float gainR){
        for(int i=0;i<22050;++i){
            double phase=6.283185307179586*i/44100;
            bass.push(int16_t(32767*gainL*std::sin(phase*hzL)),int16_t(32767*gainR*std::sin(phase*hzR)),frame);
        }
    };
    feed(54,.08f,112,.025f);
    check(std::abs(frame.side[0].hz-54)<4 && std::abs(frame.side[1].hz-112)<4,"wrong stereo frequency");
    check(frame.side[0].amplitude>2*frame.side[1].amplitude && frame.side[1].amplitude>.03f,"wrong stereo amplitude");
    for(unsigned held:{0u,1u,3u,2u,0u}){
        auto output=frame.forGrips(held);
        for(unsigned h=0;h<2;++h){
            auto expected=(held&(1u<<h)) ? frame.side[h] : gx_bike::BassChannel{};
            check(output.side[h].amplitude==expected.amplitude && output.side[h].hz==expected.hz,
                  "engine vibration reached a released hand or lost its gripped stereo channel");
        }
    }
    using namespace gx_bike;
    const auto radio=drivingSource(true,true,true);
    const auto noStation=drivingSource(true,false,true);
    auto rev=drivingFrame(radio,frame,.35f,.6f,1,2);
    feed(70,.85f,140,.65f);
    auto bassHeavy=drivingFrame(radio,frame,.35f,.6f,1,2);
    check(rev.side[1].amplitude>0 && rev.side[1].amplitude==bassHeavy.side[1].amplitude &&
          rev.side[1].hz==bassHeavy.side[1].hz && !rev.side[0].amplitude,"radio bass reached hands");
    check(drivingFrame(radio,frame,.8f,.6f,1,2).side[1].hz>rev.side[1].hz,"RPM did not drive pitch");
    check(!drivingFrame(radio,frame,.8f,.6f,1,0).side[1].amplitude,"unheld wheel vibrated with radio");
    check(noStation==DrivingSource::Stereo && drivingFrame(noStation,frame,.8f,.6f,1,1).side[0].hz==frame.side[0].hz,
          "radio off lost stereo");
    check(drivingSource(true,false,false)==DrivingSource::Silent && drivingSource(false,true,true)==DrivingSource::Silent,
          "radio tail or inactive engine leaked bass");
    feed(132,.12f,1500,.3f);
    check(std::abs(frame.side[0].hz-132)<4 && frame.side[1].amplitude==0,"rev or out-of-band rejection failed");
    feed(0,0,0,0);
    check(!frame.side[0].amplitude && !frame.side[1].amplitude,"silent audio produced a vibration");
    gx_storm::Rumble thunder;
    uint64_t t=1000;
    auto roll=[&](float l,float r){
        for(int i=0;i<13230;++i){
            double phase=6.283185307179586*i/44100;
            double upper=.38*std::sin(phase*154);
            if(bass.push(int16_t(32767*(l*std::sin(phase*60)+upper)),int16_t(32767*r*std::sin(phase*74)),frame)){
                t+=30;
                thunder.sample(t,false,bass.lowBand,3,100.f/150);
            }
        }
        return thunder.output;
    };
    auto quiet=roll(.025f,.025f);
    auto loud=roll(.22f,.025f);
    check(frame.side[0].hz>140 && std::abs(loud.side[0].hz-60)<6,"dominant upper tone hid roll");
    auto pan=roll(.025f,.22f);
    auto end=roll(0,0);
    check(quiet.side[0].amplitude>0 && loud.side[0].amplitude>quiet.side[0].amplitude*3 &&
        loud.side[0].amplitude>loud.side[1].amplitude*3 && pan.side[1].amplitude>pan.side[0].amplitude*3 &&
        !end.side[0].amplitude && !end.side[1].amplitude,"stereo storm dynamic range, pan or silence");
    std::printf("Roll at 100%%, quiet %.4f loud %.4f pan %.4f/%.4f end %.4f/%.4f\n",
        quiet.side[0].amplitude,loud.side[0].amplitude,pan.side[0].amplitude,pan.side[1].amplitude,
        end.side[0].amplitude,end.side[1].amplitude);
    gx_bike::BikeAudio audio;
    for(int mount=0;mount<2;++mount){
        audio.enable(true);
        auto deadline=GetTickCount64()+5000;
        auto read=audio.read();
        while(read.status==S_FALSE && GetTickCount64()<deadline){Sleep(10);read=audio.read();}
        if(read.status!=S_OK)std::fprintf(stderr,"Process loopback HRESULT 0x%08lx\n",static_cast<unsigned long>(read.status));
        check(read.status==S_OK,"Windows never started the process audio stream");
        if(mount==1 && argc==2)check(stereoProof(audio,argv[1]),"virtual endpoint process-loopback tone mismatch");
        audio.enable(false);
        check(audio.read().frame.side[0].amplitude==0,"stale vibration after dismount");
        Sleep(100);
    }
    if(argc==2)std::puts("Captured separate 62 and 134 Hz render tones through the real process-loopback stream.");
    audio.close();CoUninitialize();
    std::puts("Stereo panning, rev change, high-frequency rejection, silence and two process-loopback activations passed.");
}

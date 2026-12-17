#pragma once
#include "../../shared/bike_settings.h"
#include "../../shared/test_picture.h"
#include "menu_transport.h"
#include "bike_rider_fit.h"

namespace menyoo_vr {
class Psvr2Settings {
    // These three existing controls use the bridge's original individual files.
    static std::wstring path(const wchar_t* file) {
        const auto dir=gx_bike_settings::directory();
        return dir.empty() ? dir : dir+L"\\"+file;
    }
    static int readMode(const wchar_t* file,bool seat) {
        const auto name=path(file);
        FILE* f=nullptr;
        if (name.empty() || _wfopen_s(&f,name.c_str(),L"r") || !f) return 1;
        double value=1;
        const int got=fscanf_s(f,"%lf",&value);
        fclose(f);
        if (got!=1) return seat ? 0 : 1;
        if (seat) return value<=0 ? 0 : value<.9 ? 2 : 1;
        return value!=0;
    }
    static bool saveMode(const wchar_t* file,int value) {
        const auto name=path(file);
        if (name.empty()) return false;
        if (value==1) return DeleteFileW(name.c_str()) || GetLastError()==ERROR_FILE_NOT_FOUND;
        const auto dir=gx_bike_settings::directory();
        if (!CreateDirectoryW(dir.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS) return false;
        FILE* f=nullptr;
        if (_wfopen_s(&f,name.c_str(),L"w") || !f) return false;
        const bool wrote=fputs(value==0 ? "0\n" : "0.6 0.06 0.08\n",f)>=0;
        return fclose(f)==0 && wrote;
    }
    static bool choice(Transport& m,const char* label,const char* value,const char* help) {
        const bool selected=m.add(label,ChoiceRow,value,-1,0,Psvr2Setting);
        m.description(help);
        return selected && (m.event()==Accept || m.event()==Left || m.event()==Right);
    }
    static bool mode(Transport& m,const char* label,const wchar_t* file,const char* help,int& value,bool seat=false) {
        if (value<0) value=readMode(file,seat);
        const char* levels[]={"Off","Normal","Strong"};
        if (!choice(m,label,seat ? levels[value] : value ? "On" : "Off",help)) return true;
        const int count=seat ? 3 : 2;
        const int next=(value+(m.event()==Left ? count-1 : 1))%count;
        if (!saveMode(file,next)) return false;
        value=next;
        return true;
    }
    static bool weaponMode(Transport& m,const char* label,const gx_bike_settings::Setting& setting,int& value){
        if(!choice(m,label,value ? "Toggle R1 + R2" : "Hold R1","Away from the control, hold R1 to aim or use R1 + R2 to equip and holster."))return true;
        if(!gx_bike_settings::write(setting,!value))return false;
        value=!value;
        m.rows.back().value=value ? "Toggle R1 + R2" : "Hold R1";
        return true;
    }
    static bool slider(Transport& m,const char* label,const char* unit,const char* help,
                       const gx_bike_settings::Setting& setting,int& value,unsigned model=0,int displayOrigin=0) {
        char display[24];
        sprintf_s(display,"%d%s",value-displayOrigin,unit);
        const bool selected=m.add(label,NumberRow,display,-1,0,Psvr2Setting);
        m.description(help);
        if (selected && (m.event()==Left || m.event()==Right)) {
            const int next=std::clamp(value+(m.event()==Right ? setting.step : -setting.step),setting.minimum,setting.maximum);
            if (next!=value && !gx_bike_settings::write(setting,next,model)) return false;
            value=next;
            sprintf_s(display,"%d%s",value-displayOrigin,unit);
            m.rows.back().value=display;
        }
        m.rows.back().slider=float(value-setting.minimum)/float(setting.maximum-setting.minimum);
        return true;
    }
public:
    static bool scopeSlider(Transport& m) {
        static int value=gx_bike_settings::read(gx_bike_settings::scopeStabilization);
        return slider(m,"High-Zoom Scope Stabilization","%","Adds smoothing to fine hand movements near maximum zoom. 0% keeps the original feel.",
                      gx_bike_settings::scopeStabilization,value);
    }
    static void testPicture(Transport& m) {
        const auto bridge=GetModuleHandleW(L"gtavxr_native_openxr.dll");
        using Request=int (__cdecl*)(int);
        const auto picture=bridge ? reinterpret_cast<Request>(GetProcAddress(bridge,"GtavxrTestPicture1")) : nullptr;
        const int status=picture ? picture(0) : gx_picture::Idle;
        char value[32]="";
        if(!picture)strcpy_s(value,"Unavailable");
        else if(status>0)sprintf_s(value,"%d s",status);
        else if(status==gx_picture::WaitingForWorld)strcpy_s(value,"Waiting for view");
        else if(status==gx_picture::Writing)strcpy_s(value,"Saving");
        else if(status==gx_picture::Saved)strcpy_s(value,"Saved");
        else if(status==gx_picture::Failed)strcpy_s(value,"Failed");
        if(m.add("Take Test Picture (10s)",ActionRow,value,-1,0,Psvr2Setting) && m.event()==Accept){
            if(!picture)tw::notify("Test pictures require the matching OpenXR bridge.");
            else if(status==gx_picture::Idle || status==gx_picture::Saved || status==gx_picture::Failed){
                picture(1);
                tw::notify("Picture in 10 seconds. Close Trainer and look at the problem.");
            }
        }
        m.description("Save both headset views to the current Suite session after 10 seconds.");
        const auto trace=bridge ? reinterpret_cast<Request>(GetProcAddress(bridge,"GtavxrDrivingTrace1")) : nullptr;
        const int seconds=trace ? trace(0) : 0;
        char timer[32]="";
        if(!trace)strcpy_s(timer,"Unavailable");
        else if(seconds>0)sprintf_s(timer,"%d s - Mark",seconds);
        else if(seconds==-1)strcpy_s(timer,"Saved");
        else if(seconds==-2)strcpy_s(timer,"Failed");
        else if(seconds==-3)strcpy_s(timer,"No vehicle");
        if(m.add("Driving Diagnostics (30s)",ActionRow,timer,-1,0,Psvr2Setting) && m.event()==Accept){
            if(!trace)tw::notify("Driving diagnostics require the matching OpenXR bridge.");
            else if(seconds>0){trace(2);tw::notify("Marked this moment in the driving log.");}
            else if(trace(1)>0)tw::notify("Recording for 30 seconds. Close Trainer and reproduce the problem.");
            else tw::notify("Could not start driving diagnostics.");
        }
        m.description("Record steering, grip, tracking and vehicle response in the session's driving CSV. Select again to mark a problem.");
    }
private:
    int seat_=-1, grip_=-1, bars_=-1;
    int bikeWeapon_=gx_bike_settings::read(gx_bike_settings::bikeWeaponChord);
    int carWeapon_=gx_bike_settings::read(gx_bike_settings::carWeaponChord);
    int compensation_=gx_bike_settings::read(gx_bike_settings::deadzoneCompensation);
    int sensitivity_=gx_bike_settings::read(gx_bike_settings::sensitivity);
    int viewHeight_=gx_bike_settings::read(gx_bike_settings::viewHeight);
    int viewForward_=gx_bike_settings::read(gx_bike_settings::viewForward);
    unsigned model_=0;
    int riderEye_=gx_bike_settings::read(gx_bike_settings::riderEye);
    bool hasBodyFit_=false,hasGripCenter_=false;
    ULONGLONG lastFitCheck_=0;
    int pose_=gx_bike_settings::riderPoseMode();
public:
    bool draw(Transport& m) {
        m.setTitle("Bike & Vehicle Settings");
        using CurrentModel=unsigned (__cdecl*)();
        const auto bridge=GetModuleHandleW(L"gtavxr_native_openxr.dll");
        const auto currentModel=bridge ? reinterpret_cast<CurrentModel>(GetProcAddress(bridge,"GtavxrPsvr2BikeModel1")) : nullptr;
        const unsigned model=currentModel ? currentModel() : 0;
        const auto now=GetTickCount64();
        if (model && now-lastFitCheck_>=1000) {
            lastFitCheck_=now;
            hasBodyFit_=gx_bike_settings::hasBodyPose(model);
            gx_bike_settings::GripCenter center;
            hasGripCenter_=gx_bike_settings::readGripCenter(model,center);
        }
        if (model!=model_) {
            model_=model;
            hasBodyFit_=gx_bike_settings::hasBodyPose(model);
            gx_bike_settings::GripCenter center;
            hasGripCenter_=gx_bike_settings::readGripCenter(model,center);
            viewHeight_=gx_bike_settings::read(gx_bike_settings::viewHeight,model);
            viewForward_=gx_bike_settings::read(gx_bike_settings::viewForward,model);
        }
        bool ok=mode(m,"PSVR2 Bike Stabiliser",L"gtavxr_seat_stabilizer.txt","Smooths bounce and sideways wobble on bikes.",seat_,true);
        ok=mode(m,"PSVR2 Vehicle Grip Toggle",L"gtavxr_grip_latch.txt","Tap grip to hold a vehicle control. Tap again to release.",grip_) && ok;
        ok=weaponMode(m,"Car Weapon Grip",gx_bike_settings::carWeaponChord,carWeapon_) && ok;
        ok=weaponMode(m,"Bike Weapon Grip",gx_bike_settings::bikeWeaponChord,bikeWeapon_) && ok;
        ok=mode(m,"PSVR2 Handlebar Steering",L"gtavxr_bike_steer.txt","Grip both handlebars to steer. Requires the PSVR2 crouch script.",bars_) && ok;
        ok=slider(m,"Bike Steering Sensitivity","%","Higher values need less arm travel. At 100%, move each hand 5 cm in opposite directions for maximum steering.",
                  gx_bike_settings::sensitivity,sensitivity_) && ok;
        ok=slider(m,"Bike Steering Deadzone Compensation","%","Raise this if small handlebar turns feel unresponsive. 0% keeps the original response. Try 50% first.",
                  gx_bike_settings::deadzoneCompensation,compensation_) && ok;
        if (choice(m,"Rider Pose",pose_ ? "Auto Fit" : "GTA Animation","Auto Fit uses your seated headset position, the saddle and both handlebars to pose the rider.")) {
            if (gx_bike_settings::write(gx_bike_settings::riderPose,!pose_)) pose_=!pose_;
            else ok=false;
        }
        ok=slider(m,"Bike View Height"," cm","Raise or lower the cockpit view for this model. Zero uses the native seat.",
                  gx_bike_settings::viewHeight,viewHeight_,model_,gx_bike_settings::viewHeight.initial) && ok;
        ok=slider(m,"Bike View Forward"," cm","Move forward or back from the native cockpit view. Zero uses the native seat.",
                  gx_bike_settings::viewForward,viewForward_,model_,gx_bike_settings::viewForward.initial) && ok;
        // A zero override delegates to GTAVXR's standing floor measurement.
        char height[32];
        if (riderEye_) sprintf_s(height,"%d cm",riderEye_);
        else strcpy_s(height,"Use VR height");
        if (choice(m,"Bike Rider Eye Height",height,"Standing floor-to-eye height. Left/right set cm. Accept uses VR Calibration > Height.")) {
            int next=0;
            if (m.event()!=Accept) {
                const int native=riderEye_ ? riderEye_ : nativeStandingEyeCm();
                next=std::clamp((native ? native : 165)+(m.event()==Right ? 1 : -1),gx_height::MIN_CM(),gx_height::MAX_CM());
            }
            if (gx_bike_settings::write(gx_bike_settings::riderEye,next)) riderEye_=next;
            else ok=false;
        }
        if (model_ && pose_) {
            if (m.add("Refit This Bike",ActionRow,"",-1,0,Psvr2Setting) && m.event()==Accept)
                tw::notify(requestBikeRiderFit(model_) ? "Close Trainer and sit normally on the parked bike." :
                           "Rider fitting is unavailable on this bike.");
            m.description("Repeat the parked measurement for this bike and rider.");
        }
        if (model_ && hasBodyFit_ && !pose_) {
            if (m.add("Clear Saved Body Fit",ActionRow,"",-1,0,Psvr2Setting) && m.event()==Accept) {
                if (gx_bike_settings::clearBodyPose(model_)) { hasBodyFit_=false; tw::notify("Saved body fit cleared."); }
                else ok=false;
            }
            m.description("Forget the riding pose saved for this bike.");
        }
        if (model_ && hasGripCenter_) {
            if (m.add("Clear Saved Grip Offset",ActionRow,"",-1,0,Psvr2Setting) && m.event()==Accept) {
                if (gx_bike_settings::saveGripCenter(model_,nullptr)) { hasGripCenter_=false; tw::notify("Using the bike's handlebar markers."); }
                else ok=false;
            }
            m.description("Remove the grab-zone offset saved by an earlier Trainer.");
        }
        return ok;
    }
};
}

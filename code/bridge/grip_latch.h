#pragma once
// PSVR2 build: vehicle grip toggle (as the Cyberpunk VR port's driving grip latch). While seated, pressing grip with the
// hand in front of the body (where a wheel, handlebar or yoke is) grabs and keeps that hand's grip on after the button is
// let go; the next press of that grip lets go. Presses over the shoulders (weapon / radio wheels) never latch. Leaving the
// seat or turning the option off releases both hands, and so does moving a latched hand away from the wheel (up to the
// shoulder to draw a weapon or open the radio), so that reach starts with a fresh grip press as the game expects.
// Pure logic: the caller supplies grip values, the zones and time.
#include <cstdint>

namespace gx_grip
{
struct Zone
{
    // hand minus head, in the head's yaw frame (metres): forward, up, lateral
    static bool contains(double forward, double up, double lateral)
    {
        return forward > .10 && forward < .95 && up < -.10 && up > -1.0 && lateral > -.75 && lateral < .75;
    }
    // A latched hand stays latched while it is clearly below the head; the shoulder reach (about head height) releases it.
    // Height only, so turning the head while driving never releases a grip.
    static bool keeps(double up) { return up < -.12; }
};

// R1 has two meanings in the driver's seat. Decide on the physical press and
// keep that decision until release, even if the hand moves across the bar.
class BikeRightGrip {
public:
    enum Route { None, Handlebar, VehicleAim };
    Route update(int vehicle,bool tracked,bool approaching,double metres,float raw) {
        const bool down=raw>=(down_ ? .45f : .65f);
        if (!vehicle || !tracked || !down || vehicle!=vehicle_) route_=None;
        if (vehicle && tracked && down && !down_)
            route_=!approaching && metres>=.25 ? VehicleAim : Handlebar;
        vehicle_=vehicle;
        down_=down;
        return route_;
    }
private:
    int vehicle_=0;
    bool down_=false;
    Route route_=None;
};

// Route a physical right-hand squeeze exactly once. A prior throttle pull must
// return to neutral before it can become a shot, including in hold-to-aim mode.
struct WeaponAim {
    bool equipped=false,candidate=false,draining=false,waitForGrip=false;
    bool pressed=false,triggerDown=false,waitForTrigger=false;
    bool guarding()const{return candidate || draining || waitForTrigger;}
    void update(bool valid,bool away,bool chord,float grip,float& trigger){
        const bool down=grip>=(pressed ? .45f : .65f);
        const bool pull=trigger>=(triggerDown ? .20f : .55f);
        if(!valid){
            draining=draining || equipped || candidate;
            equipped=candidate=false;waitForGrip=true;
        }else{
            if(!down)waitForGrip=false;
            if(trigger<.20f)waitForTrigger=false;
            if(draining && !down && trigger<.20f)draining=false;
            if(!down || (!equipped && !away))candidate=false;
            if(down && !pressed && !waitForGrip && !draining && (away || equipped)){
                if(chord)candidate=true;
                else{equipped=true;waitForTrigger=trigger>=.20f;}
            }
            if(chord && candidate && pull && !triggerDown){
                equipped=!equipped;candidate=false;draining=true;
            }
            if(!chord && equipped && !down){
                equipped=false;draining=trigger>=.20f;
            }
        }
        pressed=down;triggerDown=pull;
        if(guarding() || (equipped && !pull))trigger=0;
    }
};
class Latch
{
  public:
    enum { AWAY_MS = 150 };
    struct Event { int hand = -1; bool on = false; };

    // grip[h] is replaced in place. Returns a latch change (hand -1 = none) for logging.
    Event apply(float* grip, bool seated, bool enabled, const bool inZone[2], uint64_t nowMs, const bool* keep = nullptr,
                bool toggle = true, const bool* approaching = nullptr)
    {
        Event ev;
        for (unsigned h = 0; h < 2; ++h)
        {
            const float raw = grip[h] >= 0 && grip[h] <= 1 ? grip[h] : 0;
            const bool pressed = raw >= (down_[h] ? .45f : .65f);
            if (!seated || !enabled)
            {
                if (latched_[h]) { latched_[h] = false; ev.hand = int(h); ev.on = false; }
                down_[h] = pressed;pending_[h]=false;
                awayAt_[h] = 0;
                continue;
            }
            if (pressed && !down_[h])
            {
                down_[h] = true;
                wasLatched_[h] = latched_[h];
                pending_[h]=!latched_[h] && !inZone[h] && approaching && approaching[h];
                // grab at once: the game sees an ordinary held grip, which simply continues after the button is let go
                if (!latched_[h] && inZone[h]) { latched_[h] = true; ev.hand = int(h); ev.on = true; }
            }
            else if (!pressed && down_[h])
            {
                down_[h] = false;pending_[h]=false;
                // the press that began while latched lets go when the button comes back up
                if (wasLatched_[h] || (!toggle && latched_[h])) { latched_[h] = false; ev.hand = int(h); ev.on = false; }
            }
            if(pending_[h]){
                if(!approaching || !approaching[h])pending_[h]=false;
                else if(inZone[h]){pending_[h]=false;latched_[h]=true;ev.hand=int(h);ev.on=true;}
            }
            if (latched_[h] && keep && !keep[h])
            {
                if (!awayAt_[h]) awayAt_[h] = nowMs ? nowMs : 1;
                else if (nowMs - awayAt_[h] >= AWAY_MS) { latched_[h] = false; awayAt_[h] = 0; ev.hand = int(h); ev.on = false; }
            }
            else awayAt_[h] = 0;
            if (latched_[h]) grip[h] = 1;
        }
        return ev;
    }
    void releaseHand(unsigned h) {
        latched_[h]=wasLatched_[h]=pending_[h]=false;
        awayAt_[h]=0;
    }
    void release()
    {
        for (unsigned h=0;h<2;++h) releaseHand(h);
    }
    bool latched(unsigned h) const { return h < 2 && latched_[h]; }

  private:
    bool latched_[2] = {}, down_[2] = {}, wasLatched_[2] = {}, pending_[2] = {};
    uint64_t awayAt_[2] = {};
};
} // namespace gx_grip

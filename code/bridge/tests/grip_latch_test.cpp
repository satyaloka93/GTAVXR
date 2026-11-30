// g++ -std=c++17 -I .. grip_latch_test.cpp && ./a.out
#include "grip_latch.h"
#include <cstdio>
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)
int main()
{
    const bool zone[2] = {true, true}, noZone[2] = {false, false}, keep[2] = {true, true}, away[2] = {false, true};
    {   // any press in the zone grabs at once and stays after the button is let go (short or long)
        gx_grip::Latch l; float g[2] = {0, 1};
        auto e = l.apply(g, true, true, zone, 0, keep); CHECK(l.latched(1)); CHECK(e.hand == 1 && e.on); CHECK(g[1] == 1);
        g[1] = 0; l.apply(g, true, true, zone, 2000, keep); CHECK(g[1] == 1); CHECK(g[0] == 0);
        // next press lets go when the button comes back up
        g[1] = 1; l.apply(g, true, true, zone, 3000, keep); CHECK(g[1] == 1) ; CHECK(l.latched(1));
        g[1] = 0; e = l.apply(g, true, true, zone, 3100, keep); CHECK(!l.latched(1)); CHECK(g[1] == 0); CHECK(e.hand == 1 && !e.on);
        // and the next press grabs again
        g[1] = 1; l.apply(g, true, true, zone, 4000, keep); g[1] = 0; l.apply(g, true, true, zone, 4500, keep); CHECK(l.latched(1));
    }
    {   // outside the zone (shoulder) never latches; the press passes through untouched
        gx_grip::Latch l; float g[2] = {1, 0};
        l.apply(g, true, true, noZone, 0, keep); CHECK(!l.latched(0)); g[0] = 0; l.apply(g, true, true, noZone, 100, keep); CHECK(g[0] == 0);
    }
    {   // lifting a latched hand to the shoulder releases it after 150 ms, so the shoulder press is a fresh grip
        gx_grip::Latch l; float g[2] = {1, 0};
        l.apply(g, true, true, zone, 0, keep); g[0] = 0; l.apply(g, true, true, zone, 100, keep); CHECK(l.latched(0));
        g[0] = 0; l.apply(g, true, true, zone, 200, away); CHECK(l.latched(0));
        g[0] = 0; auto e = l.apply(g, true, true, zone, 400, away); CHECK(!l.latched(0)); CHECK(g[0] == 0); CHECK(e.hand == 0 && !e.on);
        g[0] = 1; l.apply(g, true, true, noZone, 500, away); CHECK(g[0] == 1); CHECK(!l.latched(0));
    }
    {   // leaving the seat or disabling releases both hands
        gx_grip::Latch l; float g[2] = {1, 1};
        l.apply(g, true, true, zone, 0, keep); g[0] = g[1] = 0; l.apply(g, true, true, zone, 100, keep); CHECK(l.latched(0) && l.latched(1));
        g[0] = g[1] = 0; l.apply(g, false, true, zone, 200, keep); CHECK(g[0] == 0 && g[1] == 0); CHECK(!l.latched(0) && !l.latched(1));
        g[0] = 1; l.apply(g, true, true, zone, 300, keep); g[0] = 0; l.apply(g, true, true, zone, 400, keep); CHECK(l.latched(0));
        g[0] = 0; l.apply(g, true, false, zone, 500, keep); CHECK(g[0] == 0 && !l.latched(0));
    }
    {   // Hold mode and switching vehicles: a button held through transition needs a fresh press.
        gx_grip::Latch l; float g[2] = {1, 0};
        l.apply(g, true, true, zone, 10, keep, false); CHECK(l.latched(0));
        l.release(); l.apply(g, true, true, zone, 20, keep, false); CHECK(!l.latched(0));
        g[0] = 0; l.apply(g, true, true, zone, 30, keep, false);
        g[0] = 1; l.apply(g, true, true, zone, 40, keep, false); CHECK(l.latched(0));
        g[0] = 0; l.apply(g, true, true, zone, 50, keep, false); CHECK(!l.latched(0));
    }
    {   // Squeezing early only takes effect when that same hand reaches contact.
        gx_grip::Latch l;float g[2]={1,0};
        l.apply(g,true,true,noZone,0,keep,true,zone);CHECK(!l.latched(0));
        l.apply(g,true,true,zone,20,keep,true,zone);CHECK(l.latched(0));
        l.release();l.apply(g,true,true,zone,30,keep,true,zone);CHECK(!l.latched(0));
        g[0]=0;l.apply(g,true,true,noZone,40,keep,true,noZone);
        g[0]=1;l.apply(g,true,true,noZone,50,keep,true,zone);
        l.apply(g,true,true,noZone,60,keep,true,noZone);
        l.apply(g,true,true,zone,70,keep,true,zone);CHECK(!l.latched(0));
    }
    CHECK(gx_grip::Zone::contains(.4, -.4, .2));
    CHECK(!gx_grip::Zone::contains(-.05, -.15, .2));
    CHECK(!gx_grip::Zone::contains(.4, .1, 0));
    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}

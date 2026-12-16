// g++ -std=c++17 -I .. throw_aim_test.cpp && ./a.out
#include "throw_aim.h"
#include <cmath>
#include <cstdio>
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)
int main()
{
    {   // an owned hand's trigger is hidden from the runtime and still readable by the Trainer
        gx_throw_aim::Gate g; float t[2] = {0, 0};
        g.apply(t, 2, 100, 110); CHECK(g.owned() == 2);
        t[0] = .7f; t[1] = .9f; g.apply(t, 2, 120, 130); CHECK(t[1] == 0); CHECK(t[0] == .7f); CHECK(g.raw(1) == .9f);
    }
    {   // a press that began before the request stays with the runtime until it is let go
        gx_throw_aim::Gate g; float t[2] = {0, .9f};
        g.apply(t, 2, 100, 100); CHECK(g.owned() == 0); CHECK(t[1] == .9f);
        t[1] = .5f; g.apply(t, 2, 110, 110); CHECK(g.owned() == 0); CHECK(t[1] == .5f);
        t[1] = .1f; g.apply(t, 2, 120, 120); CHECK(g.owned() == 2); CHECK(t[1] == 0);
    }
    {   // dropping the request mid-press keeps hiding the trigger, so the runtime never sees a held trigger fall
        gx_throw_aim::Gate g; float t[2] = {0, 0};
        g.apply(t, 2, 100, 100);
        t[1] = .9f; g.apply(t, 0, 0, 110); CHECK(g.owned() == 2); CHECK(t[1] == 0);
        t[1] = .1f; g.apply(t, 0, 0, 120); CHECK(g.owned() == 0); CHECK(t[1] == .1f);
    }
    {   // a stale request gives the hand back at the next release
        gx_throw_aim::Gate g; float t[2] = {0, 0};
        g.apply(t, 1, 100, 100); CHECK(g.owned() == 1);
        g.apply(t, 1, 100, 100 + gx_throw_aim::STALE_MS + 1); CHECK(g.owned() == 0);
    }
    {   // invalid input counts as released
        gx_throw_aim::Gate g; float t[2] = {NAN, 2.f};
        g.apply(t, 3, 100, 100); CHECK(g.owned() == 3); CHECK(g.raw(0) == 0 && g.raw(1) == 0);
    }
    {   // rays: translation and -Z direction, normalised; degenerate rows are skipped
        double w[2][16] = {};
        w[1][8] = 0; w[1][9] = 0; w[1][10] = -1.5; w[1][12] = 1; w[1][13] = 2; w[1][14] = 3;
        gx_throw_aim::Rays r; r.store(w, 3, 500);
        CHECK(r.mask == 2); CHECK(r.ray[1][0] == 1 && r.ray[1][2] == 3);
        CHECK(std::fabs(r.ray[1][5] - 1) < 1e-6f);
        CHECK(r.fresh(600) == 2); CHECK(r.fresh(700) == 0);
    }
    if (!failures) std::printf("throw_aim_test passed\n");
    return failures != 0;
}

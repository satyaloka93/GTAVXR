// g++ -std=c++17 -I ../../shared throw_arc_test.cpp && ./a.out
#include "throw_arc.h"
#include <cstdio>
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)
static bool near(float a, float b, float e = 1e-3f) { return std::fabs(a - b) <= e; }
int main()
{
    using namespace gx_throw_arc;
    {   // lift raises a level aim, keeps its heading and length
        const V d = lifted({0, 1, 0}, 45);
        CHECK(near(d.x, 0)); CHECK(near(d.y, .7071f)); CHECK(near(d.z, .7071f));
    }
    {   // pitch is capped, so aiming at the sky still throws forward
        const V d = lifted({.6f, 0, .8f}, 40);
        CHECK(d.x > 0); CHECK(near(d.z, std::sin(MAX_PITCH_DEG * 3.14159265f / 180.f)));
    }
    {   // straight up has no heading to lift
        const V d = lifted({0, 0, 1}, 20); CHECK(d.z == 1);
    }
    {   // the sampled arc lands where the closed-form range says
        const float speed = 18, pitch = 30;
        const V dir = lifted({1, 0, 0}, pitch), v = velocity(dir, speed, {0, 0, 0});
        const float t = 2 * v.z / GRAVITY;
        const V p = at({0, 0, 0}, v, t);
        CHECK(near(p.z, 0)); CHECK(near(p.x, level_range(speed, pitch), 1e-2f));
    }
    {   // running forward carries into the throw
        const V v = velocity({1, 0, 0}, 10, {3, 0, 0}); CHECK(near(v.x, 13));
    }
    if (!failures) std::printf("throw_arc_test passed\n");
    return failures != 0;
}

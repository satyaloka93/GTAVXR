// g++ -std=c++17 -I .. bike_bars_test.cpp && ./a.out
#include "bike_bars.h"
#include <cmath>
#include <cstdio>
#include <limits>
#include <initializer_list>
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)
static const double DT = 1 / 90.;
// bars 0.35 m between the hands, 0.35 m ahead, turned by `deg` (positive = right: right hand comes back)
static void bars(double deg, double* l, double* r)
{
    const double a = deg * 3.14159265358979 / 180, h = .175;
    l[0] = -h * std::cos(a); l[1] = -.35; l[2] = -.35 - h * std::sin(a);
    r[0] = h * std::cos(a);  r[1] = -.35; r[2] = -.35 + h * std::sin(a);
}
static float run(gx_bars::Bars& b, double deg, double seconds)
{
    const bool both[2] = {true, true}; double l[3], r[3]; float x = 0; bars(deg, l, r);
    for (int i = 0; i < int(seconds * 90); ++i) b.update(true, true, both, both, l, r, x, DT);
    return x;
}
int main()
{
    const bool both[2] = {true, true}, one[2] = {true, false};
    double l[3], r[3]; float x = 0;
    {   // neutral is taken after the hands settle: bars held at 10 deg while settling give 0
        gx_bars::Bars b; CHECK(run(b, 10, .5) == 0);
        CHECK(run(b, 30, 1) > .3);                      // +20 from the settled neutral: right
        gx_bars::Bars c; run(c, 0, .5); CHECK(run(c, -40, 1) < -.84); // full (capped) lock left
    }
    {   // correct sign: right hand back = right
        gx_bars::Bars b; run(b, 0, .5); CHECK(run(b, 20, 1) > 0); gx_bars::Bars c; run(c, 0, .5); CHECK(run(c, -20, 1) < 0);
    }
    {   // Hands settling off square establish a fixed neutral. Small sustained deflections
        // must give the same turn before and after a long ride and zero at the original pose.
        gx_bars::Bars b; CHECK(run(b, 12, .5) == 0);
        CHECK(run(b, 12.75, .3) == 0); CHECK(run(b, 11.25, .3) == 0);
        const float right = run(b, 16, 2);
        CHECK(right > .005); CHECK(std::fabs(run(b, 16, 30) - right) < .0001);
        CHECK(run(b, 12, 2) == 0);
        CHECK(std::fabs(run(b, 8, 2) + right) < .0001);
        CHECK(run(b, 12, 2) == 0);
    }
    {   // A sudden full turn is slew-limited to three stick units per second.
        gx_bars::Bars b; run(b, 0, .5);
        float x1 = run(b, 40, .2); CHECK(x1 <= .601);
        float x2 = run(b, 40, 1); CHECK(x2 > .84);
    }
    {   // Both hands move 1 cm in opposite directions: register within 100 ms, remain symmetrical.
        for (double sign : {-1.,1.}) {
            gx_bars::Bars b; run(b,0,.5); bars(0,l,r);
            l[2]-=sign*.01; r[2]+=sign*.01;
            for (int i=0;i<9;++i) b.update(true,true,both,both,l,r,x,DT);
            CHECK(sign*x>.09 && sign*x<.10);
            for (int i=0;i<90;++i) b.update(true,true,both,both,l,r,x,DT);
            CHECK(sign*x>.125 && sign*x<.13);
            l[2]-=sign*.04; r[2]+=sign*.04;
            for (int i=0;i<90;++i) b.update(true,true,both,both,l,r,x,DT);
            CHECK(sign*x>.849);
            CHECK(run(b,0,1)==0);
        }
    }
    {   // The slider scales full travel; the neutral band stays fixed.
        float previous=0;
        for (int percent : {50,100,200}) {
            gx_bars::Bars b; run(b,0,.5); bars(0,l,r);
            r[2]+=.005;
            for(int i=0;i<90;++i) b.update(true,true,both,both,l,r,x,DT,percent);
            CHECK(x==0);
            r[2]+=.025;
            for(int i=0;i<90;++i) b.update(true,true,both,both,l,r,x,DT,percent);
            CHECK(x>previous);
            CHECK(std::abs(x - .85*.024/(10./percent-.006)) < .001);
            previous=x;
        }
    }
    {   // a tracking jump (span doubling) is not counted as a turn
        gx_bars::Bars b; run(b, 0, .5); bars(0, l, r); r[0] = 1.0; r[2] = -1.0;
        b.update(true, true, both, both, l, r, x, DT); CHECK(x == 0); CHECK(!b.settled());
    }
    {   // the span does not amplify: the same 6 cm fore/aft difference steers the same at 0.5 m and 0.12 m apart
        double w[2] = {.25, .06}; float res[2];
        for (int k = 0; k < 2; ++k) {
            gx_bars::Bars b; double L[3] = {-w[k], -.35, -.35}, R[3] = {w[k], -.35, -.35};
            for (int i = 0; i < 45; ++i) b.update(true, true, both, both, L, R, x, DT);
            L[2] -= .03; R[2] += .03; for (int i = 0; i < 90; ++i) b.update(true, true, both, both, L, R, x, DT);
            res[k] = x;
        }
        CHECK(res[0] > .1); CHECK(std::fabs(res[0] - res[1]) < .02);
    }
    {   // Translate both hands and change their separation along an asymmetric neutral.
        gx_bars::Bars b; run(b, 28, .5); bars(28, l, r);
        for (int axis = 0; axis < 3; ++axis) {
            r[axis] = l[axis] + .45 * (r[axis] - l[axis]);
            l[axis] += .17; r[axis] += .17;
        }
        for (int i = 0; i < 90; ++i) b.update(true, true, both, both, l, r, x, DT);
        CHECK(b.settled()); CHECK(x == 0);
    }
    {   // A missing hand, invalid position, clock gap or tracking jump cancels a turn
        // immediately. The resting pose after reacquisition becomes the new neutral.
        for (int fault = 0; fault < 5; ++fault) {
            gx_bars::Bars b; run(b, 0, .5); CHECK(run(b, -25, 1) < -.3);
            bars(-25, l, r);
            if (fault == 1) r[1] = std::numeric_limits<double>::quiet_NaN();
            if (fault == 2) r[0] += .45;
            if (fault == 3) { r[0] = l[0]; r[2] = l[2]; }
            CHECK(b.update(true, true, both, fault == 0 ? one : both, l, r, x, fault == 4 ? .2 : DT));
            CHECK(x == 0); CHECK(!b.settled());
            CHECK(run(b, 24, .6) == 0); CHECK(b.settled());
            CHECK(run(b, 4, 1) < -.3);
        }
    }
    {   // Repeated input reads in the same millisecond cannot advance the filter.
        gx_bars::Bars b; run(b, 0, .5); bars(30, l, r);
        for (int i = 0; i < 32; ++i) b.update(true, true, both, both, l, r, x, 0);
        CHECK(x == 0); CHECK(run(b, 30, 1) > .3);
    }
    for(int side=0;side<2;++side) {
        gx_bars::Bars b;
        const bool held[]={side==0,side==1};
        bars(0,l,r);
        for(int i=0;i<36;++i) CHECK(b.update(true,true,held,held,l,r,x,DT));
        CHECK(x==0 && b.settled());
        (side?r:l)[2]+=side?.06:-.06;
        (side?l:r)[0]=std::numeric_limits<double>::quiet_NaN();
        for(int i=0;i<90;++i) CHECK(b.update(true,true,held,held,l,r,x,DT));
        CHECK(x>.84);
        bars(0,l,r);
        for(int i=0;i<90;++i)b.update(true,true,held,held,l,r,x,DT);
        CHECK(x==0);
    }
    {   // No grip, not a bike, disabled: stick is available
        gx_bars::Bars b; bars(20, l, r);
        const bool none[]={false,false};
        CHECK(!b.update(true, true, none, both, l, r, x));
        CHECK(!b.update(false, true, both, both, l, r, x));
        CHECK(!b.update(true, false, both, both, l, r, x));
    }
    for (int mask : {1,2,3}) {
        for (double sign : {-1.,1.}) {
            const bool held[]={bool(mask&1),bool(mask&2)};
            auto steer=[&](double travel,int compensation) {
                gx_bars::Bars b;
                bars(0,l,r);
                for(int i=0;i<40;++i)b.update(true,true,held,both,l,r,x,DT,100,1,0,compensation);
                l[2]-=sign*travel/2; r[2]+=sign*travel/2;
                for(int i=0;i<120;++i)b.update(true,true,held,both,l,r,x,DT,100,1,0,compensation);
                return sign*x;
            };
            const auto original=steer(.024,0);
            CHECK(original>.16 && original<.17);
            CHECK(steer(.024,50)>.24);
            CHECK(steer(.024,100)>steer(.024,50));
            CHECK(steer(.005,100)==0 && steer(.006001,100)<.001);
            CHECK(std::abs(steer(.101,100)-steer(.101,0))<1e-6);
        }
    }
    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}

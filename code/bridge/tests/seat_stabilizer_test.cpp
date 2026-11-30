// g++ -std=c++17 -I .. seat_stabilizer_test.cpp && ./a.out
#include "seat_stabilizer.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)
static const double PI = 3.14159265358979, DT = 1 / 90.;
// Rides for `seconds`; returns the largest stabilised distance from the ideal path after 5 s and the rms acceleration ratio.
struct Ride { double radius = 0, swayA = 0, swayHz = 0, bumpA = 0, bumpHz = 0, climb = 0; };
static void ride(const Ride& r, double& maxErr, double& accRatio, double& maxOffset)
{
    gx_seat::Stabilizer s; gx_seat::Settings st; double cam[16] = {};
    double pv[3] = {}, po[3] = {}, vv[3] = {}, vo[3] = {}, rawAcc = 0, outAcc = 0; maxErr = maxOffset = 0;
    for (int i = 0; i < 90 * 20; ++i)
    {
        const double t = i * DT, a = r.radius ? 20 * t / r.radius : 0;
        const double hx = r.radius ? std::cos(a) : 1, hy = r.radius ? std::sin(a) : 0;
        const double ideal[3] = {r.radius ? r.radius * std::sin(a) : 20 * t, r.radius ? r.radius * (1 - std::cos(a)) : 0, 1.2 + r.climb * t};
        const double sway = r.swayA * std::sin(2 * PI * r.swayHz * t), bump = r.bumpA * std::sin(2 * PI * r.bumpHz * t);
        const double p[3] = {ideal[0] + sway * hy, ideal[1] - sway * hx, ideal[2] + bump};
        cam[8] = -hx; cam[9] = -hy; cam[12] = p[0]; cam[13] = p[1]; cam[14] = p[2];
        s.update(cam, true, (int64_t)(t * 1e9) + 1, st);
        double o[16]; for (int k = 0; k < 16; ++k) o[k] = cam[k]; s.apply(o);
        if (s.magnitude() > maxOffset) maxOffset = s.magnitude();
        if (t > 5)
        {
            const double e = std::sqrt(std::pow(o[12] - ideal[0], 2) + std::pow(o[13] - ideal[1], 2) + std::pow(o[14] - ideal[2], 2));
            if (e > maxErr) maxErr = e;
            for (int k = 0; k < 3; ++k) { const double v1 = (p[k] - pv[k]) / DT, v2 = (o[12 + k] - po[k]) / DT;
                rawAcc += std::pow((v1 - vv[k]) / DT, 2); outAcc += std::pow((v2 - vo[k]) / DT, 2); }
        }
        for (int k = 0; k < 3; ++k) { vv[k] = (p[k] - pv[k]) / DT; vo[k] = (o[12 + k] - po[k]) / DT; pv[k] = p[k]; po[k] = o[12 + k]; }
    }
    accRatio = rawAcc > 0 ? std::sqrt(outAcc / rawAcc) : 0;
}
int main()
{
    double err, ratio, off;
    ride({}, err, ratio, off); CHECK(err < 1e-6);                                  // straight: exact
    Ride turn; turn.radius = 40; ride(turn, err, ratio, off); CHECK(err < 1e-3);    // steady turn: no lag
    Ride hill; hill.climb = 2; ride(hill, err, ratio, off); CHECK(err < 1e-3);      // steady climb: no lag
    Ride bumps; bumps.bumpA = .03; bumps.bumpHz = 6; ride(bumps, err, ratio, off); CHECK(ratio < .5); CHECK(err < .02);
    Ride swing; swing.swayA = .03; swing.swayHz = 3; ride(swing, err, ratio, off); CHECK(ratio < .8);
    Ride big; big.swayA = 2; big.swayHz = .2; ride(big, err, ratio, off); CHECK(off <= std::hypot(.04, .06) + 1e-9); // capped
    Ride car; car.swayA = .5; car.swayHz = .5; car.radius = 30; ride(car, err, ratio, off); CHECK(off <= .04 + 1e-9); // hard car swings: never more than 4 cm sideways
    {   // Flat road, variable turn rate and alternating frame times. The bike follows
        // its heading through each chord; there is no suspension motion to remove.
        gx_seat::Stabilizer s; gx_seat::Settings st;
        double cam[16]{}, heading=0; int64_t ns=1;
        for (int i=0;i<400;++i) {
            const double dt=(i%2 ? 1./45 : 1./90);
            const double turn=(i%80 < 40 ? 1.8 : -1.8)*dt;
            cam[12]+=30*dt*std::cos(heading+turn/2);
            cam[13]+=30*dt*std::sin(heading+turn/2);
            heading+=turn; ns+=int64_t(dt*1e9);
            cam[8]=-std::cos(heading); cam[9]=-std::sin(heading);
            s.update(cam,true,ns,st);
            CHECK(s.magnitude()<1e-8);
        }
        // A camera cut starts at the new seat, including when there was a recent bump.
        cam[14]+=.06; s.update(cam,true,ns+=11000000,st); CHECK(s.magnitude()>.015);
        cam[12]+=10; cam[14]+=2; s.update(cam,true,ns+=11000000,st);
        CHECK(s.magnitude()==0);
    }
    {   // Crest, sustained 32% downhill, then level out. Physics delivers some
        // positions in batches while the headset alternates 90 and 45 Hz.
        gx_seat::Stabilizer s;
        gx_seat::Settings strong{.6,.06,.08,true};
        double camera[16]{}, simulatedX=0, simulatedZ=0, previousOffset=0;
        camera[8]=-1;
        int64_t ns=1;
        for (int i=0; i<1200; ++i) {
            const double dt=i%3==0 ? 1./45 : 1./90;
            ns+=int64_t(dt*1e9);
            const double grade=i<150 || i>=850 ? 0 : -.32*std::min(1.,(i-150)/15.);
            simulatedX+=25*dt;
            simulatedZ+=25*dt*grade;
            if (i%3!=1) { camera[12]=simulatedX; camera[14]=simulatedZ; }
            s.update(camera,true,ns,strong);
            double out[16]{};
            s.apply(out);
            CHECK(std::abs(out[14])<=strong.verticalMetres);
            if ((i>=500 && i<850) || i>=1150) {
                CHECK(std::abs(out[14])<.001);
                CHECK(std::abs(out[14]-previousOffset)<.0003);
            }
            previousOffset=out[14];
        }
    }
    {   // leaving the seat fades the correction out; asking for the same frame again changes nothing
        gx_seat::Stabilizer s; gx_seat::Settings st; double cam[16] = {}; cam[8] = -1;
        for (int i = 0; i < 90; ++i) { cam[12] = 20 * i * DT; cam[14] = 1.2 + .05 * std::sin(i * .7); s.update(cam, true, (int64_t)(i * DT * 1e9) + 1, st); }
        const double held = s.magnitude(); s.update(cam, true, (int64_t)(89 * DT * 1e9) + 1, st); CHECK(s.magnitude() == held);
        for (int i = 90; i < 180; ++i) { cam[12] = 20 * i * DT; s.update(cam, false, (int64_t)(i * DT * 1e9) + 1, st); }
        CHECK(s.magnitude() < 1e-4);
        gx_seat::Settings off; off.enabled = false; s.update(cam, true, (int64_t)(181 * DT * 1e9) + 1, off); CHECK(s.magnitude() < 1e-4);
    }
    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}

#pragma once
// PSVR2 build: gamepad throw mode. While the Trainer's throw mode owns a hand that holds a throwable, the VR runtime
// sees that hand's trigger as released, so its hand-velocity throw never arms; the Trainer reads the real trigger and
// throws along the controller's aim ray instead. The runtime throws when a held trigger falls below 0.2, so ownership
// only changes while the trigger is released: the runtime never sees a held trigger drop (an accidental throw) and the
// Trainer never sees a press that started before it owned the hand.
// Pure logic: the caller supplies trigger values, the requested hands and time.
#include <cmath>
#include <cstdint>

namespace gx_throw_aim
{
enum { STALE_MS = 200 }; // a Trainer that stops asking (closed, crashed, menu) gives the trigger back
inline bool released(float trigger) { return !(trigger >= .2f); }

class Gate
{
    unsigned owned_ = 0;
    float raw_[2] = {0, 0};

  public:
    // trigger[h] is replaced in place. want: bit 0 left, bit 1 right, from a request made at wantMs.
    void apply(float* trigger, unsigned want, uint64_t wantMs, uint64_t nowMs)
    {
        if (!wantMs || nowMs - wantMs > STALE_MS) want = 0;
        for (unsigned h = 0; h < 2; ++h)
        {
            const unsigned bit = 1u << h;
            raw_[h] = trigger[h] >= 0 && trigger[h] <= 1 ? trigger[h] : 0;
            if (released(raw_[h])) owned_ = (owned_ & ~bit) | (want & bit);
            if (owned_ & bit) trigger[h] = 0;
        }
    }
    unsigned owned() const { return owned_; }
    float raw(unsigned h) const { return h < 2 ? raw_[h] : 0; }
    void reset() { *this = Gate(); }
};

// World-space rays published to the Trainer: origin xyz then unit direction xyz per hand.
struct Rays
{
    float ray[2][6] = {};
    unsigned mask = 0;
    uint64_t tick = 0;
    // m: GxHandTargets::world rows (translation in 12..14); OpenXR poses point along -Z (row 2).
    void store(const double (*world)[16], unsigned valid, uint64_t now)
    {
        mask = 0;
        for (unsigned h = 0; h < 2; ++h)
        {
            if (!(valid & (1u << h))) continue;
            const double* m = world[h];
            const double x = -m[8], y = -m[9], z = -m[10], n = x * x + y * y + z * z;
            if (!(n > .25 && n < 4)) continue;
            const double s = 1 / std::sqrt(n);
            const float r[6] = {float(m[12]), float(m[13]), float(m[14]), float(x * s), float(y * s), float(z * s)};
            for (unsigned k = 0; k < 6; ++k) ray[h][k] = r[k];
            mask |= 1u << h;
        }
        tick = now;
    }
    unsigned fresh(uint64_t now, uint64_t limit = 150) const { return tick && now - tick <= limit ? mask : 0; }
};
}

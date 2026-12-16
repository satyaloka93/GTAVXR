#pragma once
// PSVR2 build: gamepad throw arc. The Trainer previews and launches with the same numbers, so the reticle is where the
// throwable first lands (GTA world: metres, Z up). Pure math, no game types.
#include <cmath>

namespace gx_throw_arc
{
struct V { float x, y, z; };
inline constexpr float GRAVITY = 9.81f;
inline constexpr float MAX_PITCH_DEG = 85.f;

// Unit aim direction raised toward world up by liftDeg, pitch capped so a straight-up aim still throws forward.
inline V lifted(V d, float liftDeg)
{
    const float h = std::sqrt(d.x * d.x + d.y * d.y);
    if (!(h > 1e-4f)) return d;
    const float limit = MAX_PITCH_DEG * 3.14159265f / 180.f;
    float pitch = std::atan2(d.z, h) + liftDeg * 3.14159265f / 180.f;
    pitch = pitch > limit ? limit : pitch < -limit ? -limit : pitch;
    const float c = std::cos(pitch);
    return {d.x / h * c, d.y / h * c, std::sin(pitch)};
}
inline V velocity(V direction, float speed, V carried) // carried: the thrower's own velocity
{
    return {direction.x * speed + carried.x, direction.y * speed + carried.y, direction.z * speed + carried.z};
}
inline V at(V origin, V velocity, float t)
{
    return {origin.x + velocity.x * t, origin.y + velocity.y * t, origin.z + velocity.z * t - .5f * GRAVITY * t * t};
}
// Flat distance a throw covers before falling back to its launch height.
inline float level_range(float speed, float pitchDeg)
{
    return speed * speed * std::sin(2 * pitchDeg * 3.14159265f / 180.f) / GRAVITY;
}
}

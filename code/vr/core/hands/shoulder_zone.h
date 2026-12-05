#pragma once
// Shared by the host wheel and bridge after their respective XR ABI and locomotion headers.
namespace gx_holster
{
inline bool nearShoulder(const GxPose& head, const GxPose& hand, unsigned side)
{
    const double dx = hand.x - head.x, dy = hand.y - head.y, dz = hand.z - head.z;
    if (side > 1 || !gx_loco::finite(dx) || !gx_loco::finite(dy) || !gx_loco::finite(dz))
        return false;
    const double yaw = gx_loco::yaw(head), c = cos(yaw), s = sin(yaw);
    const double x = c * dx - s * dz, z = s * dx + c * dz, sideX = side ? x : -x;
    // Head/ear volume only. Below-head torso/back gestures are NOT a holster.
    return sideX > .055 && sideX < .36 && dy > -.17 && dy < .19 && z > -.035 && z < .30 &&
           dx * dx + dy * dy + dz * dz < .39 * .39;
}
}

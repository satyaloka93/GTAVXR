#pragma once

#include "../shared/bike_settings.h"
#include <algorithm>
#include <cmath>

namespace gx_bars
{
// Hand positions are physical controller grips in OpenXR LOCAL metres (+X right, +Z back).
class Bars
{
  public:
    // Both held grips own stick X until release. A tracking break clears the turn and requires a fresh neutral.
    bool update(bool driverOnBike, bool enabled, const bool held[2], const bool tracked[2], const double* left,
                const double* right, float& stickX, double dt = 0, int sensitivityPercent = gx_bike_settings::sensitivity.initial)
    {
        const bool driving = driverOnBike && enabled && held[0] && held[1];
        stickX = 0;
        if (!driving || !tracked[0] || !tracked[1] || !validHand(left) || !validHand(right) ||
            !std::isfinite(dt) || dt < 0 || dt >= .1)
        {
            *this = Bars{};
            return driving;
        }

        const double x = right[0] - left[0], z = right[2] - left[2];
        const double span = std::hypot(x, z);
        // Reject a coincident pair or a discontinuous tracking sample. A real grip may be narrower than 15 cm.
        if (span < .07 || span > 1.2 || (haveSample_ && std::hypot(x - previousX_, z - previousZ_) > .30))
        {
            *this = Bars{};
            return true;
        }
        if (!haveSample_)
        {
            haveSample_ = true;
            dt = 0;
        }
        previousX_ = x;
        previousZ_ = z;
        if (!settled())
        {
            settleTime_ += dt;
            neutralX_ = x / span;
            neutralZ_ = z / span;
            return true;
        }

        // Signed separation perpendicular to the original grip line. Leaning with both hands, or bringing
        // them closer together along that line, contributes zero. Moving the right hand back steers right.
        difference_ = neutralX_ * z - neutralZ_ * x;
        // Differential travel: with both arms moving, 5 cm per hand reaches maximum steer.
        constexpr double deadZone = .006;
        const double fullLock = .10 * 100 / std::clamp(sensitivityPercent, gx_bike_settings::sensitivity.minimum,
                                                       gx_bike_settings::sensitivity.maximum);
        const double travel = std::clamp((std::abs(difference_) - deadZone) / (fullLock - deadZone), 0., 1.);
        target_ = std::copysign(.85 * travel, difference_);
        const double step = (target_ - output_) * -std::expm1(-dt / .075);
        output_ += std::clamp(step, -3 * dt, 3 * dt);
        if (target_ == 0 && std::abs(output_) < .001)
            output_ = 0;
        stickX = static_cast<float>(output_);
        return true;
    }

    bool settled() const { return settleTime_ >= .25; }
    double differenceMetres() const { return difference_; }
    double target() const { return target_; }
    double output() const { return output_; }

  private:
    static bool validHand(const double* p)
    {
        return p && std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]);
    }
    bool haveSample_ = false;
    double previousX_ = 0, previousZ_ = 0, neutralX_ = 0, neutralZ_ = 0, settleTime_ = 0;
    double difference_ = 0, target_ = 0, output_ = 0;
};
} // namespace gx_bars

#pragma once
// Vehicle seat stabiliser (PSVR2 build). While the player is seated (panel placements vehicleValid), the gameplay camera
// anchor follows the seat point, so suspension bounce and the sideways swing of a leaning motorcycle reach the eyes 1:1.
// This filters only the anchor POSITION, in its heading frame:
//   forward  exact (speed and braking are never delayed),
//   lateral / vertical  critically damped alpha-beta tracker: constant velocity is followed without lag (hills, lane
//            drift, the turn itself because forward follows the rotating heading), while short swings and bumps are damped.
// The correction is capped, so a real seat or camera change is never smoothed over, and it fades out when leaving the seat.
// Rotation is untouched. compose() and the hand mapping get the same offset, so hands stay where they are drawn.
// Row-vector camera like the bridge: rows 0..2 = right, up, back; row 3 = position (GTA world, metres, +Z up).
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace gx_seat
{
struct Settings
{
    double hz = 1.0;        // tracker bandwidth: lower = smoother, more delay on changes of lateral/vertical speed
    // Correction caps (soft: the offset eases into them). Small on purpose: a car seat is ~30 cm from the door, and
    // real driving swings the seat far more than bumps do, so a large sideways correction takes the eyes out of the car.
    double lateralMetres = .04, verticalMetres = .06;
    bool enabled = true;
};

class Stabilizer
{
  public:
    // Returns the offset to add to the camera position for this frame (and stores it for the hand mapping).
    void update(const double* camera, bool seated, int64_t displayTimeNs, const Settings& s)
    {
        if (displayTimeNs && displayTimeNs == last_)
            return; // same frame asked again: keep its offset
        const double p[3] = {camera[12], camera[13], camera[14]};
        const double dt = last_ && displayTimeNs > last_ ? (displayTimeNs - last_) * 1e-9 : 0;
        last_ = displayTimeNs;
        double forward[2] = {-camera[8], -camera[9]};
        const double headingLength = std::hypot(forward[0], forward[1]);
        if (!s.enabled || !seated || !std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2]) ||
            !std::isfinite(headingLength) || headingLength < .2 || !(dt > 0 && dt < .1))
        {
            const double fade = dt > 0 && dt < .1 ? std::exp(-dt / .15) : 0;
            for (double& o : offset_) o *= fade;
            valid_ = false;
            return;
        }
        forward[0] /= headingLength;
        forward[1] /= headingLength;
        const double right[] = {forward[1], -forward[0]};
        const double dx = p[0]-prev_[0], dy = p[1]-prev_[1], dz = p[2]-prev_[2];
        // A point following an arc moves along the chord between samples. Using the
        // END heading projects some forward travel onto the lateral suspension filter.
        const double midX = prevForward_[0]+forward[0], midY = prevForward_[1]+forward[1];
        const double midLength = std::hypot(midX,midY);
        const bool cut = valid_ && (midLength < 1.8 || std::hypot(dx,dy,dz) > .4+100*dt);
        if (!valid_ || cut)
        {
            if (cut) for (double& o : offset_) o=0;
            error_[0] = offset_[0]*right[0] + offset_[1]*right[1];
            error_[1] = offset_[2];
            velocity_[0] = velocity_[1] = 0;
            roadRun_ = roadRise_ = 0;
            valid_ = true;
        }
        else
        {
            // Terrain travel follows game motion. A repeated XR pose has no road travel,
            // and the next simulation sample can contain several frames of descent.
            const double run = std::abs((dx*midX+dy*midY)/midLength);
            const double decay = std::exp(-dt/.25);
            roadRun_ = decay*roadRun_ + run;
            roadRise_ = decay*roadRise_ + dz;
            const double grade = std::clamp(roadRise_/std::max(1.,roadRun_), -1.5, 1.5);
            const double travel[] = {(dx*midY-dy*midX)/midLength, dz-grade*run};
            const double caps[] = {s.lateralMetres, s.verticalMetres};
            const double lambda = std::exp(-2*3.141592653589793*s.hz*dt);
            const double beta = (1-lambda)*(1-lambda);
            double correction[2]{};
            for (unsigned i=0; i<2; ++i)
            {
                const double residual = travel[i] - (error_[i] + velocity_[i]*dt);
                error_[i] = -lambda*lambda*residual;
                velocity_[i] += beta*residual/dt;
                // Bound the visible displacement while the tracker continues to learn
                // velocity through a crest or a long descent.
                if (caps[i]>0) correction[i]=caps[i]*std::tanh(error_[i]/caps[i]);
            }
            offset_[0]=correction[0]*right[0];
            offset_[1]=correction[0]*right[1];
            offset_[2]=correction[1];
        }
        for (unsigned i=0; i<3; ++i) prev_[i]=p[i];
        for (unsigned i=0; i<2; ++i) prevForward_[i]=forward[i];
    }
    void apply(double* camera) const
    {
        for (int i = 0; i < 3; ++i) camera[12 + i] += offset_[i];
    }
    double magnitude() const
    {
        return std::sqrt(offset_[0] * offset_[0] + offset_[1] * offset_[1] + offset_[2] * offset_[2]);
    }
    void reset() { *this = Stabilizer(); }

  private:
    double prev_[3]{}, prevForward_[2]{}, offset_[3]{};
    double error_[2]{}, velocity_[2]{}; // lateral and vertical only
    double roadRun_ = 0, roadRise_ = 0;
    int64_t last_ = 0;
    bool valid_ = false;
};
} // namespace gx_seat

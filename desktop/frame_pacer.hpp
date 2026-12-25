#pragma once

#include <algorithm>
#include <cmath>

namespace th04_desktop {

// Phase-locked VSync interval filter for desktop smooth motion.
// Removes OS/DWM SwapBuffers wakeup jitter on high-refresh displays (e.g. 144/240/300 Hz)
// while keeping long-term simulation time locked to the monotonic wall clock (zero drift)
// and automatically passing through raw deltas on VRR, unpaced, or driver-forced VSync-off runs.
class FramePacer {
public:
    void Reset() noexcept {
        nominal_period_s_ = 0.0;
        period_s_ = 0.0;
        drift_s_ = 0.0;
        lock_streak_ = 0;
        unblocked_streak_ = 0;
        vsync_locked_ = false;
    }

    double Advance(double raw_dt_s, bool vsync_swapped, double nominal_refresh_hz) noexcept {
        raw_dt_s = std::clamp(raw_dt_s, 0.0, 0.07);

        if (nominal_refresh_hz >= 24.0 && nominal_refresh_hz <= 1000.0) {
            const double next_nominal = 1.0 / nominal_refresh_hz;
            if (nominal_period_s_ <= 0.0 ||
                std::abs(next_nominal - nominal_period_s_) > 0.02 * nominal_period_s_) {
                nominal_period_s_ = next_nominal;
                period_s_ = next_nominal;
                drift_s_ = 0.0;
                lock_streak_ = 0;
            }
        } else {
            nominal_period_s_ = 0.0;
            period_s_ = 0.0;
        }

        if (!vsync_swapped || period_s_ <= 0.0) {
            drift_s_ = 0.0;
            lock_streak_ = 0;
            if (!vsync_swapped) unblocked_streak_ = 0;
            vsync_locked_ = false;
            return raw_dt_s;
        }

        // Detect drivers that force VSync OFF despite SwapInterval(1).
        if (raw_dt_s < 0.5 * period_s_) {
            ++unblocked_streak_;
            const double recovered = std::clamp(raw_dt_s + drift_s_, 0.0, 0.07);
            drift_s_ = 0.0;
            lock_streak_ = 0;
            vsync_locked_ = false;
            return recovered;
        }
        unblocked_streak_ = 0;

        const int k = std::clamp(static_cast<int>(std::lround(raw_dt_s / period_s_)), 1, 4);
        const double base = k * period_s_;
        const double residual = raw_dt_s - base;
        if (std::abs(residual) > 0.35 * period_s_) {
            // Non-grid interval (e.g. VRR or stall): resync immediately to wall clock.
            const double recovered = std::clamp(raw_dt_s + drift_s_, 0.0, 0.07);
            drift_s_ = 0.0;
            lock_streak_ = 0;
            vsync_locked_ = false;
            return recovered;
        }

        // Gently track the true hardware refresh period (e.g. 299.76 Hz vs 300.00 Hz).
        if (k == 1 && lock_streak_ >= 2) {
            period_s_ += 0.02 * (raw_dt_s - period_s_);
            period_s_ = std::clamp(period_s_, nominal_period_s_ * 0.985, nominal_period_s_ * 1.015);
        }

        const double new_drift = drift_s_ + (raw_dt_s - base);
        if (std::abs(new_drift) > 0.75 * period_s_) {
            const double recovered = std::clamp(raw_dt_s + drift_s_, 0.0, 0.07);
            drift_s_ = 0.0;
            lock_streak_ = 0;
            vsync_locked_ = false;
            return recovered;
        }

        const double correction = std::clamp(0.05 * new_drift, -0.02 * period_s_, 0.02 * period_s_);
        const double paced = std::clamp(base + correction, 0.0, 0.07);
        drift_s_ = new_drift - (paced - base);
        ++lock_streak_;
        vsync_locked_ = true;
        return paced;
    }

    bool IsVsyncLocked() const noexcept { return vsync_locked_; }
    bool DriverForcedVsyncOff() const noexcept { return unblocked_streak_ >= 2; }
    double EstimatedPeriodSeconds() const noexcept { return period_s_; }
    double DriftSeconds() const noexcept { return drift_s_; }

private:
    double nominal_period_s_ = 0.0;
    double period_s_ = 0.0;
    double drift_s_ = 0.0;
    int lock_streak_ = 0;
    int unblocked_streak_ = 0;
    bool vsync_locked_ = false;
};

} // namespace th04_desktop

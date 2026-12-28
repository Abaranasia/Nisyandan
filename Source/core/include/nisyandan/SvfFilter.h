#pragma once
#include <nisyandan/SvfDesign.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

namespace nisyandan {

// Real-time state-variable filter processor (constant coefficients; per-sample ramps are the follow-up
// `svf-filter-ramp`). Trapezoidal (TPT) integration with double state per channel, float I/O in place, up to
// two channels. Header-only, JUCE-free, noexcept, allocation-free, trivially copyable. Maths from Zavalishin,
// "The Art of VA Filter Design", and Simper, "SvfLinearTrapOptimised2"; coefficients come from SvfDesign.h.
// Requires IEEE semantics: never build with /fp:fast or -ffast-math. Call setCoeffs after prepare().
class SvfFilter {
public:
    static constexpr int kMaxChannels = 2;
    // State guard bounds: a state value is kept only if kStateFloor < |x| < kStateCeiling.
    static constexpr double kStateFloor = 1.0e-20;
    static constexpr double kStateCeiling = 1.0e6;

    // Zero state, coefficients back to SvfCoeffs{} (H = 1).
    void prepare() noexcept
    {
        reset();
        run_ = derive(SvfCoeffs{});
    }
    // Zero state, keep the coefficients.
    void reset() noexcept { state_ = {}; }
    // Snaps at the next sample and keeps the state. Invalid coefficients act as SvfCoeffs{}.
    void setCoeffs(const SvfCoeffs& c) noexcept { run_ = derive(isValid(c) ? c : SvfCoeffs{}); }
    // In place. Non-finite input is processed as 0, output is always finite. Null channels are skipped (state
    // kept); channels at index 2 and above are untouched. numSamples/numChannels <= 0 or null channels: no-op.
    void process(float* const* channels, int numChannels, int numSamples) noexcept
    {
        if (channels == nullptr || numChannels <= 0 || numSamples <= 0)
            return;
        // Collect the usable channels first: null ones are skipped and keep their state.
        float* buf[kMaxChannels];
        ChannelState* st[kMaxChannels];
        int active = 0;
        const int limit = numChannels < kMaxChannels ? numChannels : kMaxChannels;
        for (int c = 0; c < limit; ++c) {
            if (channels[c] != nullptr) {
                buf[active] = channels[c];
                st[active] = &state_[static_cast<std::size_t>(c)];
                ++active;
            }
        }
        for (int i = 0; i < numSamples; ++i) {
            for (int a = 0; a < active; ++a) {
                buf[a][i] = tick(*st[a], run_, buf[a][i]);
            }
        }
    }

private:
    struct Run {
        double a1, a2, a3, m0, m1, m2;
    };
    struct ChannelState {
        double ic1eq = 0.0, ic2eq = 0.0;
    };

    static bool isValid(const SvfCoeffs& c) noexcept
    {
        return std::isfinite(c.g) && std::isfinite(c.k) && std::isfinite(c.m0) && std::isfinite(c.m1) &&
               std::isfinite(c.m2) && c.g > 0.0 && c.k > 0.0;
    }
    // Keep a state value only if kStateFloor < |x| < kStateCeiling (NaN fails both tests), else 0: flushes
    // denormals and clears overload. Applied to state only, after the output has been computed from the
    // unguarded values.
    static double guardState(double x) noexcept
    {
        const double a = std::fabs(x);
        return (a > kStateFloor && a < kStateCeiling) ? x : 0.0;
    }
    // NaN -> 0, clamp to +/-FLT_MAX first: casting an out-of-range double to float is undefined behaviour.
    static float toOutput(double y) noexcept
    {
        constexpr double kMax = static_cast<double>(std::numeric_limits<float>::max());
        if (std::isnan(y))
            return 0.0f;
        return static_cast<float>(y > kMax ? kMax : (y < -kMax ? -kMax : y));
    }
    static Run derive(const SvfCoeffs& c) noexcept
    {
        const double a1 = 1.0 / (1.0 + c.g * (c.g + c.k));
        const double a2 = c.g * a1;
        return {a1, a2, c.g * a2, c.m0, c.m1, c.m2};
    }

    // One frame of one channel: sanitised input in, guarded state out. Returns the output sample.
    static float tick(ChannelState& s, const Run& r, float in) noexcept
    {
        const double v0 = std::isfinite(in) ? static_cast<double>(in) : 0.0;
        const double v3 = v0 - s.ic2eq;
        const double v1 = r.a1 * s.ic1eq + r.a2 * v3;
        const double v2 = s.ic2eq + r.a2 * s.ic1eq + r.a3 * v3;
        const float out = toOutput(r.m0 * v0 + r.m1 * v1 + r.m2 * v2);
        s.ic1eq = guardState(2.0 * v1 - s.ic1eq);
        s.ic2eq = guardState(2.0 * v2 - s.ic2eq);
        return out;
    }

    Run run_ = derive(SvfCoeffs{});
    std::array<ChannelState, kMaxChannels> state_{};
};

} // namespace nisyandan

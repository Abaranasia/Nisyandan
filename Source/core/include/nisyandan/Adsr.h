#pragma once
#include <nisyandan/FpGuard.h>

#include <cmath>
#include <type_traits>

namespace nisyandan {

// For inspection only; not persisted.
enum class AdsrStage : int { Idle, Attack, Decay, Sustain, Release };

// Control-rate ADSR: one level in [0, 1] per tick() or process() slot. The caller owns the control grid;
// prepare(controlRate) is that grid's rate. Header-only, JUCE-free, noexcept, allocation-free, trivially copyable.
//
// Segments: each tick is the exact step of dy/dt = (T - y) / tau, with the target T lying e beyond the goal
// (e = 0.5 for attack, 0.001 for decay and release), so the goal is reached in finite time and assigned exactly.
// A segment time is the travel time over the full scale; shorter moves finish sooner. A zero time steps to the end
// level in one tick.
//
// Gates: take effect on the next advance and never move the level by themselves. There is no queue: a gate on and
// off with no tick in between is not guaranteed to be heard, so a gate source must hold each state for one tick.
//
// Timing: tick() returns, then advances; after gateOn() the next tick still returns the old level and the peak
// appears ceil(N) ticks later (N = seconds * controlRate). With attack = decay = 0 the outputs are 0, 1, sustain:
// the peak lasts at least one tick. With sustain = 1 the peak is reported as Decay for one tick. Time left over in
// an arrival tick is dropped, so each segment can end up to one tick late. value() may round to the end level
// before level() reaches it.
//
// Numerics: requires IEEE semantics, so never build with /fp:fast or -ffast-math (NaN handling and the bit-exact
// tests depend on it). The level is a double because float steps stall on long segments. No denormal tail: release
// crosses zero at a finite slope. The arrival tick was checked up to N = 6e7 (60 s at 1 MHz); beyond that,
// accumulated rounding may shift it.
class Adsr {
public:
    Adsr() noexcept { update(); }
    // Control rate outside [1, 1e9] (or NaN) falls back to 1500 Hz. Goes idle at 0, keeps every setting.
    void prepare(double controlRate) noexcept
    {
        controlRate_ = (controlRate >= 1.0 && controlRate <= 1.0e9) ? controlRate : kFallbackRate;
        update();
        reset();
    }
    void reset() noexcept
    {
        level_ = 0.0;
        stage_ = AdsrStage::Idle;
    }
    // Times are clamped to [0, 60] s and sustain to [0, 1]; NaN and negative become 0.
    void setAttackSeconds(double s) noexcept
    {
        attack_ = clamped(s, kMaxSeconds);
        update();
    }
    void setDecaySeconds(double s) noexcept
    {
        decay_ = clamped(s, kMaxSeconds);
        update();
    }
    void setSustain(double s) noexcept { sustain_ = clamped(s, 1.0); }
    void setReleaseSeconds(double s) noexcept
    {
        release_ = clamped(s, kMaxSeconds);
        update();
    }
    void gateOn() noexcept { stage_ = AdsrStage::Attack; }
    void gateOff() noexcept
    {
        if (stage_ != AdsrStage::Idle)
            stage_ = AdsrStage::Release;
    }
    // What the next tick() returns, without changing any state.
    float value() const noexcept { return static_cast<float>(level_); }
    float tick() noexcept
    {
        const float v = value();
        advance();
        return v;
    }
    // Same as n calls to tick(); null or n <= 0 does nothing.
    void process(float* out, int n) noexcept
    {
        if (out == nullptr || n <= 0)
            return;
        for (int i = 0; i < n; ++i)
            out[i] = tick();
    }
    double level() const noexcept { return level_; }
    AdsrStage stage() const noexcept { return stage_; }

private:
    static constexpr double kFallbackRate = 1500.0;
    static constexpr double kMaxSeconds = 60.0;
    static constexpr double kAttackOvershoot = 0.5, kOvershoot = 0.001; // e of attack; of decay, release, glide
    static constexpr double kAttackL = 1.0986122886681098;               // ln((1 + e) / e) = ln 3
    static constexpr double kL = 6.908754779315221;                      // ln 1001

    // k = 1 - exp(-L / N), N = travel time in ticks; one tick or less arrives at once.
    static double coefficient(double l, double ticks) noexcept { return ticks <= 1.0 ? 1.0 : -std::expm1(-l / ticks); }
    // [0, max]; NaN, negative and -inf become 0.
    static double clamped(double x, double max) noexcept { return x > 0.0 ? (x < max ? x : max) : 0.0; }
    void update() noexcept
    {
        kAttack_ = coefficient(kAttackL, attack_ * controlRate_);
        kDecay_ = coefficient(kL, decay_ * controlRate_);
        kRelease_ = coefficient(kL, release_ * controlRate_);
    }
    // The target lies past the goal, so the comparison always fires; the level is then assigned the goal exactly.
    void advance() noexcept
    {
        switch (stage_) {
        case AdsrStage::Attack:
            level_ += (1.0 + kAttackOvershoot - level_) * kAttack_;
            if (level_ >= 1.0) {
                level_ = 1.0;
                stage_ = AdsrStage::Decay;
            }
            break;
        case AdsrStage::Decay:
        case AdsrStage::Sustain: // also glides to an edited sustain level, and never returns to Decay
            if (level_ > sustain_) {
                level_ += (sustain_ - kOvershoot - level_) * kDecay_;
                if (level_ <= sustain_)
                    level_ = sustain_;
            } else if (level_ < sustain_) {
                level_ += (sustain_ + kOvershoot - level_) * kDecay_;
                if (level_ >= sustain_)
                    level_ = sustain_;
            }
            if (level_ == sustain_)
                stage_ = AdsrStage::Sustain;
            break;
        case AdsrStage::Release:
            level_ += (-kOvershoot - level_) * kRelease_;
            if (level_ <= 0.0) {
                level_ = 0.0;
                stage_ = AdsrStage::Idle;
            }
            break;
        default: break; // Idle
        }
    }

    double controlRate_ = kFallbackRate, level_ = 0.0;
    double attack_ = 0.01, decay_ = 0.2, sustain_ = 0.5, release_ = 0.3;
    double kAttack_ = 1.0, kDecay_ = 1.0, kRelease_ = 1.0;
    AdsrStage stage_ = AdsrStage::Idle;
};

static_assert(std::is_trivially_copyable_v<Adsr>);

} // namespace nisyandan

#pragma once
#include <nisyandan/FpGuard.h>

#include <cmath>
#include <cstdint>
#include <type_traits>

namespace nisyandan {

// Values are permanent (the plugin will store them): append only. Unknown values evaluate as Sine.
enum class LfoShape : int { Sine = 0, Triangle = 1, SawUp = 2, SawDown = 3, Square = 4, SampleAndHold = 5 };

// Control-rate LFO: one bipolar value in [-1, 1] per tick() or process() slot. The caller owns the control grid;
// prepare(controlRate) is that grid's rate. Header-only, JUCE-free, noexcept, allocation-free, trivially copyable.
//
// Order: tick() returns the value at the current state and then advances (return, then advance). value() is what
// the next tick() returns, without changing state.
//
// State: a double phase in [0, 1) plus a uint64 cycle counter. A double phase (not float) keeps the position
// n * rate / controlRate exact to about 1e-9 cycle over 1e7 ticks; a float phase would drift at low rates.
//
// Rate clamp: requests are limited to min(50 Hz, 0.25 * controlRate). 50 Hz is the LFO range; 0.25 * controlRate
// keeps at most one wrap per tick (increment <= 0.25) and at least four ticks per cycle, so shapes stay recognisable.
//
// Aliasing: saw, square and edges alias at control rate and are quantised to one tick (an edge can land one tick
// late or early at inexact rates). The offset is applied at evaluation only.
//
// Sample-and-hold: one value per effective cycle, a pure function of (seed, cycle index). The effective cycle is
// cycle() + 1 when phase + offset >= 1, else cycle(), so the offset shifts the steps and, after reset() or
// retrigger(), the first hold lasts 1 - offset cycle. retrigger() moves to cycle() + 1: with an offset it repeats the
// value once if the output had already moved there, and right after a tick that completed a cycle it skips an index
// that was never heard.
//
// Numerics: requires IEEE semantics, so never build with /fp:fast or -ffast-math (NaN handling and the bit-exact
// tests depend on it). std::sin is bit-exact only within one build; the other shapes are bit-exact on any IEEE
// platform.
class Lfo {
public:
    // Control rate outside [1, 1e9] (or NaN) falls back to 1500 Hz. Re-applies the rate clamp, resets the position,
    // keeps every setting.
    void prepare(double controlRate) noexcept
    {
        controlRate_ = (controlRate >= 1.0 && controlRate <= 1.0e9) ? controlRate : kFallbackRate;
        updateIncrement();
        reset();
    }
    void reset() noexcept
    {
        phase_ = 0.0;
        cycle_ = 0;
    }
    // Phase 0 of the next cycle (the unsigned cycle counter wraps modulo 2^64).
    void retrigger() noexcept
    {
        phase_ = 0.0;
        ++cycle_;
    }
    // Wrapped into [0, 1) (non-finite becomes 0); keeps the cycle.
    void setPhase(double p) noexcept { phase_ = wrap01(p); }
    // The request is stored (NaN and negative become 0) and clamped to [0, min(50, 0.25 * controlRate)] Hz.
    void setRateHz(double hz) noexcept
    {
        requestedHz_ = hz > 0.0 ? hz : 0.0;
        updateIncrement();
    }
    void setShape(LfoShape s) noexcept { shape_ = s; }
    // Clamped to [0.05, 0.95]; NaN becomes 0.5.
    void setPulseWidth(double w) noexcept
    {
        width_ = std::isnan(w) ? 0.5 : (w < kMinWidth ? kMinWidth : (w > kMaxWidth ? kMaxWidth : w));
    }
    // Wrapped into [0, 1) (non-finite becomes 0); never touches phase or cycle.
    void setPhaseOffset(double o) noexcept { offset_ = wrap01(o); }
    // Sample-and-hold seed; any value is valid, including 0. Applies to the next value, even mid-hold; keeps phase and
    // cycle; kept by reset and prepare. Equal seeds give equal sequences and the default is 0, so give each LFO its own.
    // Seeds that differ by m * 0x9E3779B97F4A7C15 (modulo 2^64) give the same sequence shifted by m cycles: never derive
    // seeds by adding that constant. Distinct seeds less than 2^32 apart (such as 1 and 2) share no hash within 2^30
    // cycles.
    void setSeed(std::uint64_t s) noexcept { seed_ = s; }

    // What the next tick() returns, without changing any state.
    float value() const noexcept
    {
        double p = phase_ + offset_;
        std::uint64_t k = cycle_; // effective cycle: wrapped together with p so the two cannot disagree
        if (p >= 1.0) {
            p -= 1.0;
            ++k;
        }
        switch (shape_) {
        case LfoShape::Triangle:
            return static_cast<float>(p < 0.25 ? 4.0 * p : (p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0));
        case LfoShape::SawUp: return static_cast<float>(2.0 * p - 1.0);
        case LfoShape::SawDown: return static_cast<float>(1.0 - 2.0 * p);
        case LfoShape::Square: return p < width_ ? 1.0f : -1.0f;
        case LfoShape::SampleAndHold: return randomAt(seed_, k);
        default: break;
        }
        return static_cast<float>(std::sin(kTwoPi * p)); // Sine and any unknown shape
    }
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
    // Stored phase in [0, 1) and cycle count, before any offset.
    double phase() const noexcept { return phase_; }
    std::uint64_t cycle() const noexcept { return cycle_; }

private:
    static constexpr double kTwoPi = 6.283185307179586476925286766559;
    static constexpr double kFallbackRate = 1500.0;
    static constexpr double kMaxHz = 50.0;
    static constexpr double kMinWidth = 0.05, kMaxWidth = 0.95;

    // f - floor(f) rounds to 1.0 for a tiny negative input and is NaN for NaN/inf: both map to 0.
    static double wrap01(double x) noexcept
    {
        const double f = x - std::floor(x);
        return f < 1.0 ? f : 0.0;
    }
    // Output k of SplitMix64 (Steele, Lea, Flood 2014) started at seed, computed directly from the index (modulo
    // 2^64). The top 24 bits map to [-1, 1 - 2^-23], exact in float.
    static float randomAt(std::uint64_t seed, std::uint64_t k) noexcept
    {
        std::uint64_t z = seed + (k + 1) * 0x9E3779B97F4A7C15ull;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        z ^= z >> 31;
        return static_cast<float>(static_cast<double>(z >> 40) / 8388608.0 - 1.0);
    }
    void updateIncrement() noexcept
    {
        const double fromRate = 0.25 * controlRate_;
        const double maxHz = fromRate < kMaxHz ? fromRate : kMaxHz;
        inc_ = (requestedHz_ < maxHz ? requestedHz_ : maxHz) / controlRate_;
    }
    void advance() noexcept
    {
        phase_ += inc_; // inc_ <= 0.25, so at most one wrap per tick
        if (phase_ >= 1.0) {
            phase_ -= 1.0;
            ++cycle_;
        }
    }

    double requestedHz_ = 1.0, controlRate_ = kFallbackRate, inc_ = 1.0 / kFallbackRate;
    double phase_ = 0.0, offset_ = 0.0, width_ = 0.5; // phase_ and offset_ in [0, 1)
    std::uint64_t cycle_ = 0, seed_ = 0;
    LfoShape shape_ = LfoShape::Sine;
};

static_assert(std::is_trivially_copyable_v<Lfo>);

} // namespace nisyandan

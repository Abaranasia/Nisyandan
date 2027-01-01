#pragma once
#include <nisyandan/FpGuard.h>
#include <nisyandan/Lfo.h>
#include <nisyandan/ParamSmoother.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace nisyandan {

struct LfoParams {
    float rateHz = 1.0f, cutoffDepth = 0.0f, resonanceDepth = 0.0f; // octaves; resonance units
    LfoShape shape = LfoShape::Sine;
};

struct ModulationParams {
    LfoParams lfo[2];
};

// What to add to the base settings in one tick. A destination is active while any of its depths is non-zero or still
// gliding to zero; an inactive destination has a zero offset and must be left exactly at its base value.
struct ModulationOffsets {
    double octaves = 0.0, resonance = 0.0;
    bool cutoffActive = false, resonanceActive = false;
};

// Two free-running LFOs, each with a cutoff depth (octaves) and a resonance depth, ticked once per control step by
// the owner. Depths glide; LFO outputs are not smoothed. Both LFOs run even at zero depth, so a depth raised later
// finds the phase given by the time since reset(). The first tick after reset() applies the depths at once.
// Header-only, JUCE-free, noexcept, allocation-free; all calls belong to one thread.
class FilterModulation {
public:
    static constexpr int kNumLfos = 2;
    static constexpr float kMaxCutoffDepth = 8.0f;    // octaves, either way
    static constexpr float kMaxResonanceDepth = 1.0f; // either way

    // Fixed, distinct sample-and-hold seeds (1 and 2), so the two sequences differ but repeat after reset().
    FilterModulation() noexcept
    {
        for (int i = 0; i < kNumLfos; ++i)
            sources_[i].lfo.setSeed(static_cast<std::uint64_t>(i + 1));
    }
    // controlRate is the tick rate (see Lfo::prepare for invalid values). Then reset().
    void prepare(double controlRate, double smoothingSeconds) noexcept
    {
        for (Source& s : sources_) {
            s.lfo.prepare(controlRate);
            s.cutoffDepth.prepare(controlRate, smoothingSeconds);
            s.resonanceDepth.prepare(controlRate, smoothingSeconds);
        }
        reset();
    }
    // LFO phase and cycle back to 0 and the next tick snaps the depths; keeps the parameters.
    void reset() noexcept
    {
        for (Source& s : sources_)
            s.lfo.reset();
        snap_ = true;
    }
    // A non-finite rate or depth keeps its last valid value. Depths are clamped here, the rate by Lfo.
    void setParams(const ModulationParams& p) noexcept
    {
        for (int i = 0; i < kNumLfos; ++i) {
            const LfoParams& in = p.lfo[i];
            Source& s = sources_[i];
            if (std::isfinite(in.rateHz))
                s.lfo.setRateHz(in.rateHz);
            if (std::isfinite(in.cutoffDepth))
                s.cutoffTarget = std::clamp(in.cutoffDepth, -kMaxCutoffDepth, kMaxCutoffDepth);
            if (std::isfinite(in.resonanceDepth))
                s.resonanceTarget = std::clamp(in.resonanceDepth, -kMaxResonanceDepth, kMaxResonanceDepth);
            s.lfo.setShape(in.shape);
        }
    }
    ModulationOffsets tick() noexcept
    {
        ModulationOffsets out;
        for (Source& s : sources_) {
            if (snap_) {
                s.cutoffDepth.snapTo(s.cutoffTarget);
                s.resonanceDepth.snapTo(s.resonanceTarget);
            } else {
                s.cutoffDepth.setTarget(s.cutoffTarget);
                s.resonanceDepth.setTarget(s.resonanceTarget);
            }
            const float cutoff = s.cutoffDepth.next();
            const float resonance = s.resonanceDepth.next();
            const double value = static_cast<double>(s.lfo.tick());
            out.octaves += static_cast<double>(cutoff) * value;
            out.resonance += static_cast<double>(resonance) * value;
            out.cutoffActive = out.cutoffActive || !s.cutoffDepth.isSettled() || cutoff != 0.0f;
            out.resonanceActive = out.resonanceActive || !s.resonanceDepth.isSettled() || resonance != 0.0f;
        }
        snap_ = false;
        return out;
    }

private:
    struct Source {
        Lfo lfo;
        ParamSmoother cutoffDepth, resonanceDepth; // one step per tick
        float cutoffTarget = 0.0f, resonanceTarget = 0.0f;
    };

    Source sources_[kNumLfos];
    bool snap_ = true; // the next tick applies the depths immediately
};

} // namespace nisyandan

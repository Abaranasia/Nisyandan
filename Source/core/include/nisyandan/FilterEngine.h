#pragma once
#include <nisyandan/ParamSmoother.h>
#include <nisyandan/SvfFilter.h>

namespace nisyandan {

struct FilterParams {
    float cutoffHz = 1000.0f, resonance = 0.0886f;
    SvfMode mode = SvfMode::LowPass;
};

// Block-size independent control of an SvfFilter. Time is cut into fixed cells of kCellSamples frames, carried across
// process() calls; parameters are latched by setParams() and read only at the start of a cell, so a change takes
// effect on the next cell. Each cell glides the cutoff in octaves and the resonance linearly (10 ms time constant),
// designs once and ramps the filter across the cell. A mode change crossfades the output mix over about 5 ms while
// cutoff and resonance keep moving; a change requested during a fade starts when it ends, and the last one wins. The
// first cell after reset() applies the parameters at once.
// JUCE-free, noexcept, allocation-free; process() and setParams() belong to one thread.
class FilterEngine {
public:
    static constexpr int kCellSamples = 32;

    FilterEngine() noexcept { prepare(kSvfFallbackSampleRate); }
    // An invalid rate falls back to kSvfFallbackSampleRate. Then reset().
    void prepare(double sampleRate) noexcept;
    // Zero filter state and control timing; keeps the parameters, which the next block applies immediately.
    void reset() noexcept;
    // A non-finite field keeps its last valid value.
    void setParams(const FilterParams& p) noexcept;
    // In place, any block length. Empty or null arguments are a no-op; channels and non-finite samples follow
    // SvfFilter::process.
    void process(float* const* channels, int numChannels, int numSamples) noexcept;
    // Clamped cutoff used by the last cell (before the first cell: the latched, clamped cutoff). Audio thread only.
    float effectiveCutoffHz() const noexcept;

private:
    void updateCell() noexcept;

    SvfFilter filter_;
    FilterParams params_;
    ParamSmoother octave_, resonance_; // one step per cell
    double sampleRate_ = kSvfFallbackSampleRate;
    float cutoffHz_ = 0.0f; // used by the last cell
    int phase_ = 0;         // frames already run in the current cell
    SvfMode mode_ = SvfMode::LowPass, fadeFrom_ = SvfMode::LowPass;
    int fadeCells_ = 1, fadeLeft_ = 0; // fade active while fadeLeft_ > 0
    bool snap_ = true;      // the next cell applies the parameters immediately
};

} // namespace nisyandan

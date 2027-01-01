#include <nisyandan/FilterEngine.h>

#include <algorithm>
#include <cmath>

namespace nisyandan {

namespace {
constexpr double kSmoothingSeconds = 0.010;
constexpr double kModeFadeSeconds = 0.005;
// Range of a modulated cutoff (the plugin's cutoff range).
constexpr double kMinModulatedCutoffHz = 20.0, kMaxModulatedCutoffHz = 20000.0;
} // namespace

void FilterEngine::prepare(double sampleRate) noexcept
{
    const bool valid = sampleRate >= 1.0 && sampleRate <= kSvfMaxSampleRate; // false for NaN
    sampleRate_ = valid ? sampleRate : kSvfFallbackSampleRate;
    octave_.prepare(sampleRate_ / kCellSamples, kSmoothingSeconds);
    resonance_.prepare(sampleRate_ / kCellSamples, kSmoothingSeconds);
    modulation_.prepare(sampleRate_ / kCellSamples, kSmoothingSeconds);
    fadeCells_ = std::max(1, static_cast<int>(std::lround(kModeFadeSeconds * sampleRate_ / kCellSamples)));
    reset();
}

void FilterEngine::reset() noexcept
{
    filter_.prepare();
    modulation_.reset();
    phase_ = 0;
    snap_ = true;
}

void FilterEngine::setParams(const FilterParams& p) noexcept
{
    if (std::isfinite(p.cutoffHz)) params_.cutoffHz = p.cutoffHz;
    if (std::isfinite(p.resonance)) params_.resonance = p.resonance;
    params_.mode = p.mode; // an unknown mode acts as LowPass in the design
}

void FilterEngine::process(float* const* channels, int numChannels, int numSamples) noexcept
{
    if (channels == nullptr || numChannels <= 0 || numSamples <= 0)
        return;
    const int count = std::min(numChannels, SvfFilter::kMaxChannels);
    for (int done = 0; done < numSamples;) {
        if (phase_ == 0)
            updateCell();
        const int length = std::min(numSamples - done, kCellSamples - phase_);
        float* cell[SvfFilter::kMaxChannels] = {};
        for (int c = 0; c < count; ++c)
            cell[c] = channels[c] != nullptr ? channels[c] + done : nullptr;
        filter_.process(cell, count, length);
        done += length;
        phase_ = (phase_ + length) % kCellSamples;
    }
}

float FilterEngine::effectiveCutoffHz() const noexcept
{
    return snap_ ? static_cast<float>(clampCutoffHz(params_.cutoffHz, sampleRate_)) : cutoffHz_;
}

void FilterEngine::updateCell() noexcept
{
    const double target = clampCutoffHz(params_.cutoffHz, sampleRate_);
    const float octaveTarget = static_cast<float>(std::log2(target));
    const float resonanceTarget = std::min(std::max(params_.resonance, 0.0f), 1.0f);
    if (snap_) {
        octave_.snapTo(octaveTarget);
        resonance_.snapTo(resonanceTarget);
        mode_ = params_.mode;
        fadeLeft_ = 0;
    } else {
        octave_.setTarget(octaveTarget);
        resonance_.setTarget(resonanceTarget);
        if (fadeLeft_ == 0 && params_.mode != mode_) {
            fadeFrom_ = mode_;
            mode_ = params_.mode;
            fadeLeft_ = fadeCells_;
        }
    }
    const float octave = octave_.next();
    const float baseResonance = resonance_.next();
    // Once settled, use the latched cutoff itself: exp2(log2(x)) in float is not x, and a settled engine must match
    // a filter designed directly from the parameters bit for bit.
    double cutoff = octave_.isSettled() ? target : clampCutoffHz(std::exp2(static_cast<double>(octave)), sampleRate_);
    double resonance = baseResonance;

    // Offsets apply only to a modulating destination, so an unmodulated one stays bit-exact and keeps its own limits.
    const ModulationOffsets m = modulation_.tick();
    if (m.cutoffActive) {
        const double modulated = std::clamp(cutoffHzFromOctaves(cutoff, m.octaves), kMinModulatedCutoffHz,
                                            kMaxModulatedCutoffHz);
        cutoff = clampCutoffHz(modulated, sampleRate_); // applied last, so the sample-rate limit wins
    }
    if (m.resonanceActive)
        resonance = std::clamp(resonance + m.resonance, 0.0, 1.0);
    cutoffHz_ = static_cast<float>(cutoff);

    SvfCoeffs c = makeSvfCoeffs(cutoff, resonance, mode_, sampleRate_);
    if (fadeLeft_ > 0) {
        // Only the mix is blended (g and k stay on the glide, and filter state never depends on the mix). The last
        // cell has weight 0, so the ramp lands exactly on the design of the new mode.
        const double w = static_cast<double>(--fadeLeft_) / fadeCells_;
        const SvfMix from = svfMix(fadeFrom_, c.k);
        c.m0 += w * (from.m0 - c.m0);
        c.m1 += w * (from.m1 - c.m1);
        c.m2 += w * (from.m2 - c.m2);
    }
    if (snap_)
        filter_.setCoeffs(c);
    else
        filter_.setTarget(c, kCellSamples); // the previous ramp has landed exactly; a repeated target is a no-op
    snap_ = false;
}

} // namespace nisyandan

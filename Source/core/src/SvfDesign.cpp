#include <nisyandan/SvfDesign.h>

#include <algorithm>
#include <cmath>

namespace nisyandan {

namespace {

// A valid sample rate is finite and in [1, kSvfMaxSampleRate] Hz. Anything else (NaN, inf, <= 0, subnormal,
// (0, 1), > 1e9) falls back, so 0.49 * fs can never round to zero and pi * fc / fs can never underflow or
// overflow.
double effectiveSampleRate(double sampleRate) noexcept
{
    return (std::isfinite(sampleRate) && sampleRate >= 1.0 && sampleRate <= kSvfMaxSampleRate) ? sampleRate
                                                                                                : kSvfFallbackSampleRate;
}

// k clamped to [kSvfMinK, kSvfMaxK]; NaN maps to the maximum (the most damped, always safe).
double clampK(double k) noexcept
{
    if (std::isnan(k)) return kSvfMaxK;
    return std::min(std::max(k, kSvfMinK), kSvfMaxK);
}

// tan(pi * f / fs), shared by the design (g) and the response (Omega) so both are rounded alike and
// Omega is exactly 1 at f == fc. Callers keep f < fs/2, so the tangent stays finite.
double prewarp(double freqHz, double sampleRate) noexcept
{
    constexpr double pi = 3.14159265358979323846;
    return std::tan(pi * freqHz / sampleRate);
}

} // namespace

// Derived from the maths of the trapezoidal-integration SVF: Zavalishin, "The Art of VA Filter Design"
// (prewarped g, zero-delay feedback) and Simper, "SvfLinearTrapOptimised2" (m0..m2 mixing of the
// high-pass, band-pass and low-pass outputs). Implemented independently from those equations.

double clampCutoffHz(double cutoffHz, double sampleRate) noexcept
{
    const double hi = kSvfMaxCutoffRatio * effectiveSampleRate(sampleRate);
    // Explicit NaN test and min/max rather than std::clamp, which is undefined when the bounds cross.
    const double fc = std::isnan(cutoffHz) ? kSvfMinCutoffHz : cutoffHz;
    return std::min(std::max(fc, kSvfMinCutoffHz), hi);
}

double cutoffHzFromOctaves(double baseHz, double octOffset) noexcept
{
    const double base = std::isnan(baseHz) ? kSvfMinCutoffHz : std::min(std::max(baseHz, 1.0e-3), 1.0e6);
    const double oct = std::isfinite(octOffset) ? std::min(std::max(octOffset, -32.0), 32.0) : 0.0;
    return base * std::exp2(oct);
}

double resonanceToQ(double resonance) noexcept
{
    const double r = std::isnan(resonance) ? 0.0 : std::min(std::max(resonance, 0.0), 1.0);
    return 0.5 * std::pow(50.0, r);
}

SvfMix svfMix(SvfMode mode, double kIn) noexcept
{
    const double k = clampK(kIn);
    switch (mode) {
        case SvfMode::LowPass: return {0.0, 0.0, 1.0};
        case SvfMode::HighPass: return {1.0, -k, -1.0};
        case SvfMode::BandPass: return {0.0, k, 0.0};
        case SvfMode::Notch: return {1.0, -k, 0.0};
        case SvfMode::Peak: return {-1.0, k, 2.0}; // LP - HP: +1 at DC, -1 at Nyquist
        case SvfMode::Allpass: return {1.0, -2.0 * k, 0.0};
    }
    return {0.0, 0.0, 1.0}; // out-of-range mode behaves as LowPass
}

SvfCoeffs makeSvfCoeffs(double cutoffHz, double resonance, SvfMode mode, double sampleRate) noexcept
{
    const double fs = effectiveSampleRate(sampleRate);
    const double fc = clampCutoffHz(cutoffHz, fs);
    const double k = clampK(1.0 / resonanceToQ(resonance));
    const SvfMix m = svfMix(mode, k);
    return SvfCoeffs{prewarp(fc, fs), k, m.m0, m.m1, m.m2};
}


std::complex<double> svfResponse(const SvfCoeffs& c, double freqHz, double sampleRate) noexcept
{
    const std::complex<double> flat(1.0, 0.0);
    // Invalid hand-built coefficients give a flat unity response so a chart never receives NaN.
    if (!(std::isfinite(c.g) && c.g > 0.0 && std::isfinite(c.k) && c.k > 0.0)) return flat;

    const double fs = effectiveSampleRate(sampleRate);
    std::complex<double> h;
    if (std::isnan(freqHz) || freqHz <= 0.0) {
        h = {c.m0 + c.m2, 0.0}; // DC
    } else if (freqHz >= 0.5 * fs) {
        h = {c.m0, 0.0}; // Nyquist limit; never evaluates tan(pi/2)
    } else {
        // Trapezoidal integration is the bilinear transform: the digital response is the analog prototype
        // at the warped frequency Omega = tan(pi f / fs) / g, s = j Omega.
        const double omega = prewarp(freqHz, fs) / c.g;
        if (!(omega <= 1.0e100)) {
            h = {c.m0, 0.0}; // the limit, taken before omega^2 can overflow
        } else {
            // H = [m0 (s^2 + k s + 1) + m1 s + m2] / (s^2 + k s + 1), with the m0 terms expanded so the mix
            // cancels exactly and the high-pass keeps its precision near DC.
            const std::complex<double> num((c.m0 + c.m2) - c.m0 * omega * omega, (c.m0 * c.k + c.m1) * omega);
            const std::complex<double> den((1.0 - omega) * (1.0 + omega), c.k * omega);
            const std::complex<double> q = num / den;
            h = {q.real(), q.imag() + 0.0}; // +0.0 turns -0.0 into +0.0 so arg() never yields -pi
        }
    }
    // Final guard on every path (e.g. NaN or inf in m0..m2).
    return (std::isfinite(h.real()) && std::isfinite(h.imag())) ? h : flat;
}

double svfMagnitude(const SvfCoeffs& c, double freqHz, double sampleRate) noexcept
{
    return std::abs(svfResponse(c, freqHz, sampleRate));
}

double svfMagnitudeDb(const SvfCoeffs& c, double freqHz, double sampleRate) noexcept
{
    const double mag = svfMagnitude(c, freqHz, sampleRate);
    // !(mag > floor) also catches NaN; a notch null lands exactly on the floor instead of -inf.
    if (!(mag > kSvfMagnitudeFloor)) return kSvfMagnitudeFloorDb;
    return 20.0 * std::log10(mag);
}

double svfPhase(const SvfCoeffs& c, double freqHz, double sampleRate) noexcept
{
    return std::arg(svfResponse(c, freqHz, sampleRate));
}

} // namespace nisyandan

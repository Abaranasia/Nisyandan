#pragma once
#include <nisyandan/FpGuard.h>

#include <complex>

namespace nisyandan {

// Design maths and analytic response of a trapezoidal (TPT) state-variable filter. Stateless, noexcept,
// allocation-free and JUCE-free. Derived from the maths in Zavalishin, "The Art of VA Filter Design",
// and Simper, "SvfLinearTrapOptimised2". Every function takes a defined fallback for invalid input
// (NaN, inf, out of range) so the audio thread and the chart never see a non-finite value.

enum class SvfMode { LowPass, HighPass, BandPass, Notch, Peak, Allpass };

struct SvfMix {
    double m0, m1, m2;
};

// g = tan(pi*fc/fs), k = 1/Q; output is m0*HP + m1*BP + m2*LP. The default is H = 1.
struct SvfCoeffs {
    double g = 1.0, k = 2.0, m0 = 1.0, m1 = 0.0, m2 = 0.0;
};

inline constexpr double kSvfMinCutoffHz = 5.0;
inline constexpr double kSvfMaxCutoffRatio = 0.49; // of the sample rate
// A valid sample rate is finite and in [1, kSvfMaxSampleRate] Hz; anything else is replaced by the fallback.
inline constexpr double kSvfFallbackSampleRate = 48000.0;
inline constexpr double kSvfMaxSampleRate = 1.0e9;
inline constexpr double kSvfMinK = 0.02;
inline constexpr double kSvfMaxK = 2.0;
inline constexpr double kSvfMagnitudeFloor = 1.0e-10;
inline constexpr double kSvfMagnitudeFloorDb = -200.0;

// min(max(fc, 5), 0.49 * fs); NaN fc maps to 5 Hz. Result is finite and > 0.
double clampCutoffHz(double cutoffHz, double sampleRate) noexcept;
// baseHz * 2^octOffset, no cutoff clamp. base clamped to [1e-3, 1e6], offset to [-32, 32] (non-finite -> 0).
double cutoffHzFromOctaves(double baseHz, double octOffset) noexcept;
// 0.5 * 50^clamp(res, 0, 1); NaN maps to 0.5.
double resonanceToQ(double resonance) noexcept;
// Mode mix (m0, m1, m2) with k clamped to [kSvfMinK, kSvfMaxK] (NaN -> max). Unknown mode acts as LowPass.
SvfMix svfMix(SvfMode mode, double k) noexcept;
SvfCoeffs makeSvfCoeffs(double cutoffHz, double resonance, SvfMode mode, double sampleRate) noexcept;

// Complex response at freqHz. Always finite; invalid arguments follow the spec fallbacks.
std::complex<double> svfResponse(const SvfCoeffs& c, double freqHz, double sampleRate) noexcept;
double svfMagnitude(const SvfCoeffs& c, double freqHz, double sampleRate) noexcept;
// 20*log10(max(|H|, 1e-10)); exactly -200 at and below the floor.
double svfMagnitudeDb(const SvfCoeffs& c, double freqHz, double sampleRate) noexcept;
double svfPhase(const SvfCoeffs& c, double freqHz, double sampleRate) noexcept; // radians, (-pi, pi]

} // namespace nisyandan

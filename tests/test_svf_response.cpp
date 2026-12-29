#include <nisyandan/SvfDesign.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>

using namespace nisyandan;
using Cx = std::complex<double>;

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();

constexpr SvfMode kModes[] = {SvfMode::LowPass, SvfMode::HighPass, SvfMode::BandPass,
                              SvfMode::Notch,   SvfMode::Peak,     SvfMode::Allpass};
constexpr double kRates[] = {44100.0, 48000.0, 96000.0};
constexpr double kCutoffs[] = {100.0, 1000.0, 8000.0, 15000.0};
constexpr double kQs[] = {0.5, 0.707, 2.0, 10.0};

// Independent reference: own g, own k, a literal mix table and the z-domain transfer function. It shares
// no code with the production design or response (no a1..a3, no Omega, no svfMix, no prewarp helper).
struct RefMix {
    double m0, m1, m2;
};
RefMix refMix(SvfMode mode, double k)
{
    switch (mode) {
        case SvfMode::LowPass: return {0.0, 0.0, 1.0};
        case SvfMode::HighPass: return {1.0, -k, -1.0};
        case SvfMode::BandPass: return {0.0, k, 0.0};
        case SvfMode::Notch: return {1.0, -k, 0.0};
        case SvfMode::Peak: return {-1.0, k, 2.0};
        case SvfMode::Allpass: return {1.0, -2.0 * k, 0.0};
    }
    return {0.0, 0.0, 1.0};
}

Cx referenceResponse(SvfMode mode, double fc, double q, double fs, double f)
{
    const double g = std::tan(kPi * fc / fs);
    const double k = 1.0 / q;
    const RefMix m = refMix(mode, k);
    const Cx z = std::polar(1.0, 2.0 * kPi * f / fs);
    const Cx d = (1.0 + k * g + g * g) * z * z + (2.0 * g * g - 2.0) * z + (1.0 - k * g + g * g);
    const Cx n = m.m0 * d + m.m1 * g * (z * z - 1.0) + m.m2 * g * g * (z + 1.0) * (z + 1.0);
    return n / d;
}

// Coefficients exactly as the spec builds them for the reference scenario.
SvfCoeffs gridCoeffs(SvfMode mode, double fc, double q, double fs)
{
    const SvfMix m = svfMix(mode, 1.0 / q);
    return SvfCoeffs{std::tan(kPi * fc / fs), 1.0 / q, m.m0, m.m1, m.m2};
}

// 100 * 2^(n/2) while <= 0.45 fs, then 0.45 fs itself.
template <class Fn>
void forEachGridFrequency(double fs, Fn fn)
{
    for (int n = 0;; ++n) {
        const double f = 100.0 * std::pow(2.0, static_cast<double>(n) / 2.0);
        if (f > 0.45 * fs) break;
        fn(f);
    }
    fn(0.45 * fs);
}

template <class Fn>
void forEachGridCase(Fn fn)
{
    for (const double fs : kRates)
        for (const double fc : kCutoffs)
            for (const double q : kQs)
                for (const SvfMode mode : kModes) fn(mode, fc, q, fs);
}

double toleranceRatio(Cx got, Cx want)
{
    return std::abs(got - want) / (1e-9 * std::max(1.0, std::abs(want)));
}
} // namespace

TEST_CASE("svfResponse matches z-domain reference", "[svf]")
{
    double worst = 0.0;
    forEachGridCase([&](SvfMode mode, double fc, double q, double fs) {
        const SvfCoeffs c = gridCoeffs(mode, fc, q, fs);
        forEachGridFrequency(fs, [&](double f) {
            worst = std::max(worst, toleranceRatio(svfResponse(c, f, fs), referenceResponse(mode, fc, q, fs, f)));
        });
    });
    INFO("worst error as a fraction of the 1e-9 tolerance: " << worst);
    CHECK(worst <= 1.0);
}

namespace {
bool tolNear(double a, double b)
{
    return std::abs(a - b) <= 1e-9 * std::max(1.0, std::abs(b));
}

bool finite(Cx v)
{
    return std::isfinite(v.real()) && std::isfinite(v.imag());
}

bool sameCx(Cx a, Cx b)
{
    return a.real() == b.real() && a.imag() == b.imag();
}

// Spec closed forms at Omega = 1 (f equals the clamped cutoff), k = 1/Q.
void checkAtCutoff(const SvfCoeffs& c, SvfMode mode, double q, double fcClamped, double fs)
{
    const Cx h = svfResponse(c, fcClamped, fs);
    const double mag = std::abs(h);
    const double ph = std::arg(h);
    switch (mode) {
        case SvfMode::LowPass:
            CHECK(tolNear(mag, q));
            CHECK(std::abs(ph + kPi / 2.0) <= 1e-9);
            break;
        case SvfMode::HighPass:
            CHECK(tolNear(mag, q));
            CHECK(std::abs(ph - kPi / 2.0) <= 1e-9);
            break;
        case SvfMode::BandPass: CHECK(tolNear(mag, 1.0)); break;
        case SvfMode::Notch: CHECK(tolNear(mag, 0.0)); break; // phase is not checked
        case SvfMode::Peak:
            CHECK(tolNear(mag, 2.0 * q));
            CHECK(std::abs(ph + kPi / 2.0) <= 1e-9);
            break;
        case SvfMode::Allpass:
            CHECK(tolNear(mag, 1.0));
            CHECK(std::abs(std::abs(ph) - kPi) <= 1e-9);
            break;
    }
}

struct DcNyq {
    SvfMode mode;
    double dc, nyquist;
};
constexpr DcNyq kDcNyq[] = {{SvfMode::LowPass, 1.0, 0.0},  {SvfMode::HighPass, 0.0, 1.0},
                            {SvfMode::BandPass, 0.0, 0.0}, {SvfMode::Notch, 1.0, 1.0},
                            {SvfMode::Peak, 1.0, -1.0},    {SvfMode::Allpass, 1.0, 1.0}};
} // namespace

TEST_CASE("closed forms at fc", "[svf]")
{
    forEachGridCase([&](SvfMode mode, double fc, double q, double fs) {
        checkAtCutoff(gridCoeffs(mode, fc, q, fs), mode, q, fc, fs);
    });
}

TEST_CASE("closed forms at DC and Nyquist", "[svf]")
{
    for (const double fs : kRates) {
        for (const double k : {0.02, 0.5, 2.0}) {
            for (const DcNyq& row : kDcNyq) {
                const SvfMix m = svfMix(row.mode, k);
                const SvfCoeffs c{std::tan(kPi * 1000.0 / fs), k, m.m0, m.m1, m.m2};
                const Cx dc = svfResponse(c, 0.0, fs);
                const Cx ny = svfResponse(c, fs / 2.0, fs);
                CHECK(sameCx(dc, Cx(m.m0 + m.m2, 0.0)));
                CHECK(sameCx(ny, Cx(m.m0, 0.0)));
                CHECK(dc.real() == row.dc);
                CHECK(ny.real() == row.nyquist);
            }
        }
    }
}

TEST_CASE("closed forms at cutoff clamps", "[svf]")
{
    for (const double fs : kRates) {
        for (const double requested : {1.0, fs}) {
            const double fcClamped = clampCutoffHz(requested, fs);
            for (const double q : kQs) {
                for (const SvfMode mode : kModes) {
                    SvfCoeffs c = makeSvfCoeffs(requested, 0.0, mode, fs);
                    const SvfMix m = svfMix(mode, 1.0 / q);
                    c.k = 1.0 / q;
                    c.m0 = m.m0;
                    c.m1 = m.m1;
                    c.m2 = m.m2;
                    checkAtCutoff(c, mode, q, fcClamped, fs);
                    for (const DcNyq& row : kDcNyq) {
                        if (row.mode != mode) continue;
                        CHECK(tolNear(svfResponse(c, 0.0, fs).real(), row.dc));
                        CHECK(tolNear(svfResponse(c, fs / 2.0, fs).real(), row.nyquist));
                    }
                }
            }
        }
    }
}

TEST_CASE("approach to Nyquist", "[svf]")
{
    forEachGridCase([&](SvfMode mode, double fc, double q, double fs) {
        const SvfCoeffs c = gridCoeffs(mode, fc, q, fs);
        CHECK(std::abs(svfResponse(c, 0.499 * fs, fs) - Cx(c.m0, 0.0)) <= 0.05);
    });
}

TEST_CASE("allpass is flat", "[svf]")
{
    for (const double fs : kRates)
        for (const double fc : kCutoffs)
            for (const double q : kQs) {
                const SvfCoeffs c = gridCoeffs(SvfMode::Allpass, fc, q, fs);
                forEachGridFrequency(fs, [&](double f) { CHECK(tolNear(std::abs(svfResponse(c, f, fs)), 1.0)); });
            }
}

TEST_CASE("lowpass phase sign", "[svf]")
{
    for (const double fs : kRates)
        for (const double fc : kCutoffs)
            for (const double q : kQs) {
                const SvfCoeffs c = gridCoeffs(SvfMode::LowPass, fc, q, fs);
                forEachGridFrequency(fs, [&](double f) {
                    const double ph = std::arg(svfResponse(c, f, fs));
                    CHECK(ph > -kPi);
                    CHECK(ph < 0.0);
                });
            }
}

TEST_CASE("svfResponse invalid arguments", "[svf]")
{
    const double denorm = std::numeric_limits<double>::denorm_min();
    for (const SvfMode mode : kModes) {
        const SvfCoeffs c = gridCoeffs(mode, 1000.0, 2.0, 48000.0);
        // Invalid sample rate behaves as 48 kHz.
        for (const double fs : {0.0, -1.0, kNaN, kInf, 0.5, 0.999, denorm}) {
            const Cx got = svfResponse(c, 1234.5, fs);
            CHECK(finite(got));
            CHECK(sameCx(got, svfResponse(c, 1234.5, 48000.0)));
        }
        // A rate above 1e9 is invalid too (F1) and behaves as 48 kHz.
        for (const double fs : {std::nextafter(1.0e9, kInf), 2.0e9, 1.0e308, std::numeric_limits<double>::max()}) {
            for (const double f : {1234.5, 24000.0, 30000.0}) {
                CHECK(sameCx(svfResponse(c, f, fs), svfResponse(c, f, 48000.0)));
            }
        }
        // Invalid or out-of-range frequency: DC below, Nyquist limit above.
        for (const double f : {kNaN, -5.0, -kInf}) {
            const Cx got = svfResponse(c, f, 48000.0);
            CHECK(sameCx(got, Cx(c.m0 + c.m2, 0.0)));
        }
        for (const double f : {kInf, 24000.0, 30000.0}) {
            const Cx got = svfResponse(c, f, 48000.0);
            CHECK(sameCx(got, Cx(c.m0, 0.0)));
        }
        // Invalid hand-built g or k gives a flat unity response.
        for (const double bad : {kNaN, 0.0, -1.0, kInf, -kInf}) {
            SvfCoeffs badG = c;
            badG.g = bad;
            SvfCoeffs badK = c;
            badK.k = bad;
            for (const double f : {0.0, 1000.0, 24000.0}) {
                CHECK(sameCx(svfResponse(badG, f, 48000.0), Cx(1.0, 0.0)));
                CHECK(sameCx(svfResponse(badK, f, 48000.0), Cx(1.0, 0.0)));
            }
        }
    }
}

TEST_CASE("Omega overflow and NaN mix stay finite", "[svf]")
{
    // A tiny hand-built g makes Omega astronomically large; the limit is m0.
    const SvfCoeffs tiny{1e-300, 1.0, 0.25, 0.5, 0.75};
    CHECK(sameCx(svfResponse(tiny, 1000.0, 48000.0), Cx(0.25, 0.0)));
    CHECK(sameCx(svfResponse(SvfCoeffs{std::numeric_limits<double>::denorm_min(), 1.0, 1.0, 0.0, 0.0}, 1000.0, 48000.0),
                 Cx(1.0, 0.0)));
    // Non-finite mix fields cannot leak out. A field only reaches the result on the paths that use it
    // (DC = m0 + m2, Nyquist = m0, interior all three), so the flat fallback is asserted only there.
    for (const double bad : {kNaN, kInf, -kInf}) {
        for (const double f : {0.0, 1000.0, 24000.0}) {
            const Cx a = svfResponse(SvfCoeffs{1.0, 1.0, bad, 0.0, 0.0}, f, 48000.0);
            const Cx b = svfResponse(SvfCoeffs{1.0, 1.0, 0.0, bad, 0.0}, f, 48000.0);
            const Cx c = svfResponse(SvfCoeffs{1.0, 1.0, 0.0, 0.0, bad}, f, 48000.0);
            CHECK(finite(a));
            CHECK(finite(b));
            CHECK(finite(c));
            CHECK(sameCx(a, Cx(1.0, 0.0)));
            if (f == 1000.0) CHECK(sameCx(b, Cx(1.0, 0.0)));
            if (f != 24000.0) CHECK(sameCx(c, Cx(1.0, 0.0)));
        }
    }
}

TEST_CASE("finite extreme coefficients can reach the catch-all guard", "[svf]")
{
    // g and k are valid and every field is finite, yet the sums overflow: the final guard returns (1, 0).
    constexpr double big = 1.0e308;
    CHECK(sameCx(svfResponse(SvfCoeffs{1.0, 1.0, big, 0.0, big}, 0.0, 48000.0), Cx(1.0, 0.0)));
    CHECK(sameCx(svfResponse(SvfCoeffs{1.0e-3, 1.0, big, 0.0, 0.0}, 1000.0, 48000.0), Cx(1.0, 0.0)));
}

TEST_CASE("LP + HP + BP sum to unity", "[svf]")
{
    // With the unity-peak band-pass (m1 = k): s^2/D + k s/D + 1/D == 1.
    for (const double fs : kRates)
        for (const double fc : kCutoffs)
            for (const double q : kQs) {
                const SvfCoeffs lp = gridCoeffs(SvfMode::LowPass, fc, q, fs);
                const SvfCoeffs hp = gridCoeffs(SvfMode::HighPass, fc, q, fs);
                const SvfCoeffs bp = gridCoeffs(SvfMode::BandPass, fc, q, fs);
                forEachGridFrequency(fs, [&](double f) {
                    const Cx sum = svfResponse(lp, f, fs) + svfResponse(hp, f, fs) + svfResponse(bp, f, fs);
                    CHECK(std::abs(sum - Cx(1.0, 0.0)) <= 1e-9);
                });
            }
}

TEST_CASE("LP at fs/4 with Q=0.5 is cos^2", "[svf]")
{
    // fc = fs/4 gives g = 1 and a double pole: |H| = 1/(1 + Omega^2) = cos^2(pi f / fs).
    for (const double fs : kRates) {
        const SvfCoeffs c = gridCoeffs(SvfMode::LowPass, fs / 4.0, 0.5, fs);
        forEachGridFrequency(fs, [&](double f) {
            const double ref = std::cos(kPi * f / fs) * std::cos(kPi * f / fs);
            CHECK(std::abs(std::abs(svfResponse(c, f, fs)) - ref) <= 1e-9);
        });
    }
}

// REQ-9
TEST_CASE("notch null is finite at -200 dB", "[svf]")
{
    for (const double fs : kRates)
        for (const double fc : kCutoffs)
            for (const double q : kQs) {
                const SvfCoeffs c = gridCoeffs(SvfMode::Notch, fc, q, fs);
                const double db = svfMagnitudeDb(c, fc, fs);
                CHECK(std::isfinite(db));
                CHECK(db == -200.0);
                CHECK(svfMagnitude(c, fc, fs) < 1e-9);
            }
}

TEST_CASE("svfMagnitudeDb dB conversion", "[svf]")
{
    const double fs = 48000.0;
    CHECK(std::abs(svfMagnitudeDb(gridCoeffs(SvfMode::LowPass, 1000.0, 2.0, fs), 0.0, fs)) <= 1e-12);
    CHECK(std::abs(svfMagnitudeDb(gridCoeffs(SvfMode::Peak, 1000.0, 2.0, fs), 0.0, fs)) <= 1e-12);
    // Peak at cutoff with k = 1 (Q = 1): magnitude 2/k = 2.
    CHECK(std::abs(svfMagnitudeDb(gridCoeffs(SvfMode::Peak, 1000.0, 1.0, fs), 1000.0, fs) - 20.0 * std::log10(2.0)) <= 1e-9);
}

TEST_CASE("magnitude, dB and phase wrappers are consistent", "[svf]")
{
    double worstDb = 0.0;
    bool exact = true;
    forEachGridCase([&](SvfMode mode, double fc, double q, double fs) {
        const SvfCoeffs c = gridCoeffs(mode, fc, q, fs);
        forEachGridFrequency(fs, [&](double f) {
            const Cx h = svfResponse(c, f, fs);
            exact = exact && svfMagnitude(c, f, fs) == std::abs(h) && svfPhase(c, f, fs) == std::arg(h);
            const double want = std::max(-200.0, 20.0 * std::log10(std::max(std::abs(h), 1e-10)));
            worstDb = std::max(worstDb, std::abs(svfMagnitudeDb(c, f, fs) - want));
        });
    });
    CHECK(exact);
    CHECK(worstDb <= 1e-12);
    // A NaN magnitude cannot be produced through the public API (svfResponse never returns NaN), so the
    // NaN arm of !(mag > floor) is defensive-only and unreachable; this checks the flat fallback (0 dB).
    CHECK(svfMagnitudeDb(SvfCoeffs{kNaN, 1.0, 0.0, 0.0, 1.0}, 1000.0, 48000.0) == 0.0);
}

// REQ-9 (magnitude floor value 1e-10)
TEST_CASE("svfMagnitudeDb floor value is 1e-10", "[svf]")
{
    // Valid g and k; the mix fields alone set |H| (DC = m0 + m2, interior with m0 only = m0).
    const double fs = 48000.0;
    const SvfCoeffs belowDc{1.0, 1.0, 0.0, 0.0, 1e-11};
    const SvfCoeffs belowMid{1.0, 1.0, 1e-11, 0.0, 0.0};
    CHECK(svfMagnitudeDb(belowDc, 0.0, fs) == -200.0);
    CHECK(svfMagnitudeDb(belowMid, 1000.0, fs) == -200.0);
    const SvfCoeffs aboveDc{1.0, 1.0, 0.0, 0.0, 1e-9};
    const SvfCoeffs aboveMid{1.0, 1.0, 1e-9, 0.0, 0.0};
    CHECK(std::abs(svfMagnitudeDb(aboveDc, 0.0, fs) + 180.0) <= 1e-6);
    CHECK(std::abs(svfMagnitudeDb(aboveMid, 1000.0, fs) + 180.0) <= 1e-6);
}

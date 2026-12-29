#include <nisyandan/SvfDesign.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace nisyandan;

namespace {
[[maybe_unused]] constexpr double kPi = 3.14159265358979323846;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();

[[maybe_unused]] bool relNear(double a, double b, double rel)
{
    return std::abs(a - b) <= rel * std::max(1.0, std::abs(b));
}
} // namespace

// REQ-1, REQ-2. Characterization tests: the layout and the noexcept contract are fixed by the header, so
// these cannot fail at runtime against the stubs (compile-time guarantees).
TEST_CASE("SvfCoeffs aggregate layout", "[svf]")
{
    const SvfCoeffs c{1.5, 2.5, 3.5, 4.5, 5.5};
    CHECK(c.g == 1.5);
    CHECK(c.k == 2.5);
    CHECK(c.m0 == 3.5);
    CHECK(c.m1 == 4.5);
    CHECK(c.m2 == 5.5);
}

TEST_CASE("svf functions are noexcept", "[svf]")
{
    const SvfCoeffs c{};
    static_assert(noexcept(clampCutoffHz(1.0, 1.0)), "");
    static_assert(noexcept(cutoffHzFromOctaves(1.0, 1.0)), "");
    static_assert(noexcept(resonanceToQ(1.0)), "");
    static_assert(noexcept(svfMix(SvfMode::LowPass, 1.0)), "");
    static_assert(noexcept(makeSvfCoeffs(1.0, 1.0, SvfMode::LowPass, 1.0)), "");
    static_assert(noexcept(svfResponse(c, 1.0, 1.0)), "");
    static_assert(noexcept(svfMagnitude(c, 1.0, 1.0)), "");
    static_assert(noexcept(svfMagnitudeDb(c, 1.0, 1.0)), "");
    static_assert(noexcept(svfPhase(c, 1.0, 1.0)), "");
    SUCCEED();
}

// REQ-3
TEST_CASE("clampCutoffHz bounds at common rates", "[svf]")
{
    for (const double fs : {44100.0, 48000.0, 96000.0}) {
        const double hi = 0.49 * fs;
        CHECK(clampCutoffHz(1.0, fs) == 5.0);
        CHECK(clampCutoffHz(5.0, fs) == 5.0);
        CHECK(clampCutoffHz(1000.0, fs) == 1000.0);
        CHECK(clampCutoffHz(hi, fs) == hi);
        CHECK(clampCutoffHz(fs, fs) == hi);
    }
}

TEST_CASE("clampCutoffHz non-finite input", "[svf]")
{
    CHECK(clampCutoffHz(kNaN, 48000.0) == 5.0);
    CHECK(clampCutoffHz(kInf, 48000.0) == 0.49 * 48000.0);
    CHECK(clampCutoffHz(-kInf, 48000.0) == 5.0);
    for (const double fs : {0.0, -1.0, kNaN, kInf}) {
        CHECK(clampCutoffHz(1000.0, fs) == clampCutoffHz(1000.0, 48000.0));
        CHECK(clampCutoffHz(1000.0, fs) == 1000.0);
        CHECK(clampCutoffHz(30000.0, fs) == 0.49 * 48000.0);
    }
}

TEST_CASE("clampCutoffHz sub-1Hz and invalid fs", "[svf]")
{
    for (const double fs : {0.5, 0.999, std::numeric_limits<double>::denorm_min(), std::numeric_limits<double>::min()}) {
        CHECK(clampCutoffHz(1000.0, fs) == 1000.0);
        CHECK(clampCutoffHz(30000.0, fs) == 0.49 * 48000.0);
    }
    // fs = 1 is valid; the upper bound wins over the 5 Hz lower bound.
    CHECK(clampCutoffHz(1000.0, 1.0) == 0.49);
}

// REQ-3 (F1): rates above 1e9 are invalid and fall back to 48 kHz.
TEST_CASE("Sample rate above 1e9 is invalid", "[svf]")
{
    const double justAbove = std::nextafter(1.0e9, kInf);
    const SvfCoeffs ref = makeSvfCoeffs(1000.0, 0.5, SvfMode::Notch, 48000.0);
    for (const double fs : {justAbove, 2.0e9, 1.0e300, 1.0e308, std::numeric_limits<double>::max()}) {
        CHECK(clampCutoffHz(1000.0, fs) == clampCutoffHz(1000.0, 48000.0));
        CHECK(clampCutoffHz(30000.0, fs) == clampCutoffHz(30000.0, 48000.0));
        // Anchor to literals so the equalities cannot hold vacuously.
        CHECK(clampCutoffHz(1000.0, fs) == 1000.0);
        CHECK(clampCutoffHz(30000.0, fs) == 0.49 * 48000.0);
        const SvfCoeffs c = makeSvfCoeffs(1000.0, 0.5, SvfMode::Notch, fs);
        CHECK(c.g == ref.g);
        CHECK(c.k == ref.k);
        CHECK(c.m0 == ref.m0);
        CHECK(c.m1 == ref.m1);
        CHECK(c.m2 == ref.m2);
    }
    // fs = 1e9 is the largest valid rate.
    CHECK(clampCutoffHz(1.0e9, 1.0e9) == 0.49 * 1.0e9);
}

// REQ-4
TEST_CASE("cutoffHzFromOctaves doubling", "[svf]")
{
    CHECK(relNear(cutoffHzFromOctaves(1000.0, 0.0), 1000.0, 1e-12));
    CHECK(relNear(cutoffHzFromOctaves(1000.0, 1.0), 2000.0, 1e-12));
    CHECK(relNear(cutoffHzFromOctaves(1000.0, -1.0), 500.0, 1e-12));
    CHECK(relNear(cutoffHzFromOctaves(1000.0, 2.0), 4000.0, 1e-12));
}

TEST_CASE("cutoffHzFromOctaves degenerate input", "[svf]")
{
    for (const double base : {kNaN, kInf, -kInf, -5.0, 0.0, 1e12}) {
        for (const double oct : {kNaN, kInf, -kInf, 1e9, -1e9, 0.0}) {
            const double r = cutoffHzFromOctaves(base, oct);
            CHECK(std::isfinite(r));
            CHECK(r > 0.0);
        }
    }
    // Clamps: base to [1e-3, 1e6], offset to [-32, 32], NaN offset acts as 0, NaN base as 5 Hz.
    CHECK(relNear(cutoffHzFromOctaves(1000.0, 1e9), 1000.0 * std::pow(2.0, 32.0), 1e-12));
    CHECK(relNear(cutoffHzFromOctaves(1000.0, kNaN), 1000.0, 1e-12));
    CHECK(relNear(cutoffHzFromOctaves(kNaN, 1.0), 10.0, 1e-12));
    CHECK(relNear(cutoffHzFromOctaves(1e12, 0.0), 1e6, 1e-12));
}

// REQ-5
TEST_CASE("resonanceToQ endpoints and midpoint", "[svf]")
{
    CHECK(relNear(resonanceToQ(0.0), 0.5, 1e-12));
    CHECK(relNear(resonanceToQ(1.0), 25.0, 1e-12));
    CHECK(relNear(resonanceToQ(0.5), 0.5 * std::sqrt(50.0), 1e-12));
}

TEST_CASE("resonanceToQ clamps and monotonic", "[svf]")
{
    CHECK(relNear(resonanceToQ(-3.0), 0.5, 1e-12));
    CHECK(relNear(resonanceToQ(7.0), 25.0, 1e-12));
    CHECK(relNear(resonanceToQ(kNaN), 0.5, 1e-12));
    double prev = resonanceToQ(0.0);
    for (int i = 1; i <= 100; ++i) {
        const double q = resonanceToQ(static_cast<double>(i) / 100.0);
        CHECK(q > prev);
        prev = q;
    }
}

// REQ-6
namespace {
struct MixRow {
    SvfMode mode;
    SvfMix (*expected)(double);
};
SvfMix mixLp(double) { return {0.0, 0.0, 1.0}; }
SvfMix mixBp(double k) { return {0.0, k, 0.0}; }
SvfMix mixHp(double k) { return {1.0, -k, -1.0}; }
SvfMix mixNotch(double k) { return {1.0, -k, 0.0}; }
SvfMix mixPeak(double k) { return {-1.0, k, 2.0}; }
SvfMix mixAp(double k) { return {1.0, -2.0 * k, 0.0}; }
const MixRow kMixTable[] = {{SvfMode::LowPass, mixLp}, {SvfMode::BandPass, mixBp}, {SvfMode::HighPass, mixHp},
                            {SvfMode::Notch, mixNotch}, {SvfMode::Peak, mixPeak},  {SvfMode::Allpass, mixAp}};

constexpr SvfMode kAllModes[] = {SvfMode::LowPass, SvfMode::HighPass, SvfMode::BandPass,
                                 SvfMode::Notch,   SvfMode::Peak,     SvfMode::Allpass};

bool sameMix(const SvfMix& a, const SvfMix& b)
{
    return a.m0 == b.m0 && a.m1 == b.m1 && a.m2 == b.m2;
}
} // namespace

TEST_CASE("svfMix exact table", "[svf]")
{
    for (const double k : {0.02, 0.5, 1.0 / std::sqrt(2.0), 2.0}) {
        for (const MixRow& row : kMixTable) {
            const SvfMix got = svfMix(row.mode, k);
            const SvfMix want = row.expected(k);
            CHECK(got.m0 == want.m0);
            CHECK(got.m1 == want.m1);
            CHECK(got.m2 == want.m2);
        }
    }
}

TEST_CASE("svfMix safe defaults", "[svf]")
{
    struct Pair { double in, as; };
    for (const Pair p : {Pair{kNaN, 2.0}, Pair{0.0, 0.02}, Pair{-1.0, 0.02}, Pair{1e9, 2.0}}) {
        for (const SvfMode m : kAllModes) CHECK(sameMix(svfMix(m, p.in), svfMix(m, p.as)));
    }
    for (const double k : {0.02, 0.5, 2.0})
        CHECK(sameMix(svfMix(static_cast<SvfMode>(99), k), svfMix(SvfMode::LowPass, k)));
    // Anchor to literal values so the equalities above cannot hold vacuously.
    CHECK(sameMix(svfMix(SvfMode::BandPass, kNaN), SvfMix{0.0, 2.0, 0.0}));
    CHECK(sameMix(svfMix(SvfMode::BandPass, 0.0), SvfMix{0.0, 0.02, 0.0}));
    CHECK(sameMix(svfMix(SvfMode::Allpass, 1e9), SvfMix{1.0, -4.0, 0.0}));
    CHECK(sameMix(svfMix(static_cast<SvfMode>(99), 1.0), SvfMix{0.0, 0.0, 1.0}));
}

// REQ-7
TEST_CASE("makeSvfCoeffs reference values", "[svf]")
{
    const SvfCoeffs c = makeSvfCoeffs(1000.0, 0.0, SvfMode::LowPass, 48000.0);
    CHECK(relNear(c.g, std::tan(kPi * 1000.0 / 48000.0), 1e-12));
    CHECK(relNear(c.k, 2.0, 1e-12));
    CHECK(c.m0 == 0.0);
    CHECK(c.m1 == 0.0);
    CHECK(c.m2 == 1.0);
}

TEST_CASE("makeSvfCoeffs cutoff clamp reflected in g", "[svf]")
{
    CHECK(relNear(makeSvfCoeffs(1.0, 0.0, SvfMode::LowPass, 44100.0).g, std::tan(kPi * 5.0 / 44100.0), 1e-12));
    CHECK(relNear(makeSvfCoeffs(30000.0, 0.0, SvfMode::LowPass, 44100.0).g, std::tan(kPi * 0.49), 1e-12));
}

TEST_CASE("makeSvfCoeffs octave step", "[svf]")
{
    const double fs = 48000.0;
    const double fc2 = cutoffHzFromOctaves(500.0, 1.0);
    const SvfCoeffs c1 = makeSvfCoeffs(500.0, 0.3, SvfMode::BandPass, fs);
    const SvfCoeffs c2 = makeSvfCoeffs(fc2, 0.3, SvfMode::BandPass, fs);
    CHECK(relNear(c1.g, std::tan(kPi * 500.0 / fs), 1e-12));
    CHECK(relNear(c2.g, std::tan(kPi * 1000.0 / fs), 1e-12));
}

TEST_CASE("makeSvfCoeffs sub-1Hz rate falls back to 48 kHz", "[svf]")
{
    const SvfCoeffs ref = makeSvfCoeffs(1000.0, 0.5, SvfMode::Notch, 48000.0);
    for (const double fs : {0.5, 0.999, std::numeric_limits<double>::denorm_min(), std::numeric_limits<double>::min()}) {
        const SvfCoeffs c = makeSvfCoeffs(1000.0, 0.5, SvfMode::Notch, fs);
        CHECK(c.g == ref.g);
        CHECK(std::isfinite(c.g));
        CHECK(c.g > 0.0);
        CHECK(c.g < 40.0);
    }
}

TEST_CASE("makeSvfCoeffs always finite", "[svf]")
{
    for (const double fc : {kNaN, kInf, -kInf, -1.0, 0.0, 5.0, 1e9}) {
        for (const double res : {kNaN, -1.0, 0.0, 0.5, 1.0, 9.0}) {
            for (const double fs : {kNaN, -1.0, 0.0, 1.0, 44100.0, 96000.0, 1.0e9, std::nextafter(1.0e9, kInf), 1.0e308,
                                    std::numeric_limits<double>::max(), kInf}) {
                for (const SvfMode mode : kAllModes) {
                    const SvfCoeffs c = makeSvfCoeffs(fc, res, mode, fs);
                    const bool finite = std::isfinite(c.g) && std::isfinite(c.k) && std::isfinite(c.m0) &&
                                        std::isfinite(c.m1) && std::isfinite(c.m2);
                    CHECK(finite);
                    CHECK(c.g > 0.0);
                    CHECK(c.g < 40.0);
                    CHECK(c.k >= kSvfMinK);
                    CHECK(c.k <= kSvfMaxK);
                }
            }
        }
    }
}

TEST_CASE("makeSvfCoeffs extreme valid rate", "[svf]")
{
    const double fs = 1.0e9;
    for (const double fc : {5.0, 1.0e9}) {
        const SvfCoeffs c = makeSvfCoeffs(fc, 0.0, SvfMode::LowPass, fs);
        const double want = std::tan(kPi * std::min(fc, 0.49 * fs) / fs);
        CHECK(relNear(c.g, want, 1e-12));
        CHECK(std::isfinite(c.g));
        CHECK(c.g > 0.0);
        CHECK(c.g < 40.0);
    }
    CHECK(relNear(makeSvfCoeffs(5.0, 0.0, SvfMode::LowPass, fs).g, std::tan(kPi * 5.0 / 1.0e9), 1e-12));
    CHECK(relNear(makeSvfCoeffs(1.0e9, 0.0, SvfMode::LowPass, fs).g, std::tan(kPi * 0.49), 1e-12));
}

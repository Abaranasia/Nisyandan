#include <nisyandan/SvfFilter.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

using namespace nisyandan;

namespace {
// ---- Constants ----
constexpr double kPi = 3.14159265358979323846;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr float kFltMax = std::numeric_limits<float>::max();
constexpr SvfMode kModes[] = {SvfMode::LowPass, SvfMode::HighPass, SvfMode::BandPass,
                              SvfMode::Notch,   SvfMode::Peak,     SvfMode::Allpass};
constexpr double kRates[] = {44100.0, 48000.0, 96000.0};
constexpr double kCutoffs[] = {100.0, 1000.0, 8000.0, 15000.0};
constexpr double kQs[] = {0.5, 0.707, 2.0, 10.0};

constexpr double kRefTol = 1e-5; // spec bound against the double reference biquad

// Default grid pick used by most tests.
constexpr double kFs = 48000.0, kFc = 1000.0, kQ = 0.707;

// Pin setting: fc = fs/4 gives g = tan(pi/4) = 1 and Q = 50 gives k = 0.02, so an impulse x leaves both states
// at 2*a2*x = 0.990099*x and x sets the state directly.
constexpr double kPinFc = 12000.0, kPinQ = 50.0, kPinFs = 48000.0;
const SvfCoeffs kPin{1.0, 0.02, 0.0, 0.0, 1.0};
// g = 1, k = 2 gives a1 = a2 = a3 = 0.25 exactly, so an impulse x leaves both states at exactly x/2.
const SvfCoeffs kExact{1.0, 2.0, 0.0, 0.0, 1.0};

// Index margins (see the SF-6 scenarios). The guarded LP at fc 1000, res 0 is exactly zero from 655 at the
// latest; the unguarded tail only underflows near 800 (flush) and takes thousands of samples (overload).
constexpr std::size_t kFlushIndex = 700, kFlushLen = 4097;
constexpr std::size_t kBurstLen = 64, kBurstTail = 4096;
constexpr std::size_t kBurstAlternatingMargin = 900, kBurstConstantMargin = 2048;

// ---- Signals and comparisons ----
// Integer LCG mapped to [-0.5, 0.5], scaled. Fixed seed, no wall-clock.
std::vector<float> noise(std::size_t n, std::uint32_t seed, float scale = 1.0f)
{
    std::vector<float> v(n);
    std::uint32_t s = seed;
    for (float& x : v) {
        s = s * 1664525u + 1013904223u;
        x = (static_cast<float>(s >> 8) / 16777216.0f - 0.5f) * scale;
    }
    return v;
}

std::vector<float> impulseOf(float x, std::size_t n = 64)
{
    std::vector<float> v(n, 0.0f);
    v[0] = x;
    return v;
}

bool bitEqual(const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}

bool allZero(const std::vector<float>& v, std::size_t from = 0)
{
    return std::all_of(v.begin() + static_cast<std::ptrdiff_t>(from), v.end(), [](float s) { return s == 0.0f; });
}

bool allFinite(const std::vector<float>& v)
{
    return std::all_of(v.begin(), v.end(), [](float s) { return std::isfinite(s); });
}

// ---- Independent reference: own g, own k, literal mix table, direct form I in double, no guards ----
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

// Denominator D(z) = d0 z^2 + d1 z + d2 of the equivalent biquad.
struct Den {
    double d0, d1, d2;
};
Den denominator(double g, double k) { return {1.0 + k * g + g * g, 2.0 * g * g - 2.0, 1.0 - k * g + g * g}; }

std::vector<double> refBiquad(SvfMode mode, double fc, double q, double fs, const std::vector<float>& x)
{
    const double g = std::tan(kPi * fc / fs), k = 1.0 / q;
    const RefMix m = refMix(mode, k);
    const Den d = denominator(g, k);
    const double b0 = m.m0 * d.d0 + m.m1 * g + m.m2 * g * g;
    const double b1 = m.m0 * d.d1 + 2.0 * m.m2 * g * g;
    const double b2 = m.m0 * d.d2 - m.m1 * g + m.m2 * g * g;
    std::vector<double> y(x.size());
    double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
    for (std::size_t n = 0; n < x.size(); ++n) {
        const double xn = static_cast<double>(x[n]);
        y[n] = (b0 * xn + b1 * x1 + b2 * x2 - d.d1 * y1 - d.d2 * y2) / d.d0;
        x2 = x1; x1 = xn; y2 = y1; y1 = y[n];
    }
    return y;
}

std::vector<double> refLowPass(const std::vector<float>& x) { return refBiquad(SvfMode::LowPass, kFc, kQ, kFs, x); }
std::vector<double> refPin(const std::vector<float>& x) { return refBiquad(SvfMode::LowPass, kPinFc, kPinQ, kPinFs, x); }

// Worst |y - ref| relative to max(1, peak |ref|).
double worstError(const std::vector<float>& y, const std::vector<double>& ref)
{
    double peak = 1.0, worst = 0.0;
    for (double r : ref) peak = std::max(peak, std::fabs(r));
    for (std::size_t i = 0; i < y.size(); ++i) worst = std::max(worst, std::fabs(static_cast<double>(y[i]) - ref[i]));
    return worst / peak;
}

// Unguarded double model of the TPT state (test-only): state after every sample, used to prove that an
// input really puts the state on a given side of a guard bound before asserting what the filter did.
std::vector<std::array<double, 2>> unguardedStates(const SvfCoeffs& c, const std::vector<float>& x)
{
    const double a1 = 1.0 / (1.0 + c.g * (c.g + c.k)), a2 = c.g * a1, a3 = c.g * a2;
    double ic1 = 0.0, ic2 = 0.0;
    std::vector<std::array<double, 2>> out;
    for (float in : x) {
        const double v3 = static_cast<double>(in) - ic2;
        const double v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        out.push_back({ic1, ic2});
    }
    return out;
}

// Largest pole radius of D(z).
double poleRadius(double g, double k)
{
    const Den d = denominator(g, k);
    const double disc = d.d1 * d.d1 - 4.0 * d.d0 * d.d2;
    if (disc < 0.0) return std::sqrt(d.d2 / d.d0);
    const double s = std::sqrt(disc);
    return std::max(std::fabs(-d.d1 + s), std::fabs(-d.d1 - s)) / (2.0 * d.d0);
}

// ---- Filter helpers ----
// Spec coefficients: g = tan(pi fc / fs), k = 1/Q, mix from svfMix.
SvfCoeffs gridCoeffs(SvfMode mode, double fc, double q, double fs)
{
    const SvfMix m = svfMix(mode, 1.0 / q);
    return SvfCoeffs{std::tan(kPi * fc / fs), 1.0 / q, m.m0, m.m1, m.m2};
}
SvfCoeffs lowPass() { return gridCoeffs(SvfMode::LowPass, kFc, kQ, kFs); }

std::vector<float> runMono(SvfFilter& f, std::vector<float> x)
{
    float* ch[1] = {x.data()};
    f.process(ch, 1, static_cast<int>(x.size()));
    return x;
}

std::vector<float> filtered(const SvfCoeffs& c, const std::vector<float>& x)
{
    SvfFilter f;
    f.setCoeffs(c);
    return runMono(f, x);
}

void processStereo(SvfFilter& f, std::vector<float>& l, std::vector<float>& r)
{
    float* ch[2] = {l.data(), r.data()};
    f.process(ch, 2, static_cast<int>(l.size()));
}

// Steady-state amplitude gain of a 0.5-amplitude sine at a bin-centred frequency (quadrature projection).
double measuredGain(const SvfCoeffs& c, double f, double fs)
{
    constexpr int kN = 4800;
    const int discard = static_cast<int>(std::ceil(std::log(1e-9) / std::log(poleRadius(c.g, c.k))));
    const double w = 2.0 * kPi * f / fs;
    std::vector<float> x(static_cast<std::size_t>(discard + kN));
    for (std::size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float>(0.5 * std::sin(w * static_cast<double>(i)));
    const std::vector<float> y = filtered(c, x);
    double sc = 0.0, cs = 0.0;
    for (int n = 0; n < kN; ++n) {
        const std::size_t i = static_cast<std::size_t>(discard + n);
        sc += static_cast<double>(y[i]) * std::sin(w * static_cast<double>(i));
        cs += static_cast<double>(y[i]) * std::cos(w * static_cast<double>(i));
    }
    return 2.0 / kN * std::hypot(sc, cs) / 0.5;
}

// ---- Slice-1 oracle: the guarded recursion exactly as the constant-coefficient filter ran it ----
double oracleGuard(double x)
{
    const double a = std::fabs(x);
    return (a > 1.0e-20 && a < 1.0e6) ? x : 0.0;
}
float oracleOut(double y)
{
    constexpr double kMax = static_cast<double>(std::numeric_limits<float>::max());
    if (std::isnan(y)) return 0.0f;
    return static_cast<float>(y > kMax ? kMax : (y < -kMax ? -kMax : y));
}
// One channel, one call, constant coefficients, state carried in/out so chunked calls can be compared.
void oracleRun(const SvfCoeffs& c, double (&ic)[2], float* x, std::size_t n)
{
    const double a1 = 1.0 / (1.0 + c.g * (c.g + c.k)), a2 = c.g * a1, a3 = c.g * a2;
    for (std::size_t i = 0; i < n; ++i) {
        const double v0 = std::isfinite(x[i]) ? static_cast<double>(x[i]) : 0.0;
        const double v3 = v0 - ic[1];
        const double v1 = a1 * ic[0] + a2 * v3;
        const double v2 = ic[1] + a2 * ic[0] + a3 * v3;
        x[i] = oracleOut(c.m0 * v0 + c.m1 * v1 + c.m2 * v2);
        ic[0] = oracleGuard(2.0 * v1 - ic[0]);
        ic[1] = oracleGuard(2.0 * v2 - ic[1]);
    }
}
} // namespace

// ================= SF-1 API, purity and build constraints =================

TEST_CASE("SvfFilter is noexcept and trivially copyable", "[svf][SF-1]")
{
    SvfFilter f;
    SvfCoeffs c;
    float* ch[1] = {nullptr};
    STATIC_REQUIRE(noexcept(f.prepare()));
    STATIC_REQUIRE(noexcept(f.reset()));
    STATIC_REQUIRE(noexcept(f.setCoeffs(c)));
    STATIC_REQUIRE(noexcept(f.process(ch, 1, 0)));
    STATIC_REQUIRE(std::is_trivially_copyable_v<SvfFilter>);
    STATIC_REQUIRE(SvfFilter::kMaxChannels == 2);
}

// ================= SF-2 Lifecycle and coefficient snap =================

TEST_CASE("Empty and null arguments leave the samples untouched", "[svf][SF-2]")
{
    SvfFilter f;
    f.prepare();
    const std::vector<float> in = noise(64, 7u);
    std::vector<float> a = in;
    float* ch[1] = {a.data()};
    f.process(ch, 1, 0);
    f.process(ch, 1, -1);
    f.process(ch, 0, 64);
    f.process(ch, -3, 64);
    f.process(nullptr, 2, 64);
    REQUIRE(bitEqual(a, in));
}

TEST_CASE("A fresh or prepared filter passes samples through bit-exactly", "[svf][SF-2]")
{
    const std::vector<float> in = noise(256, 11u);
    SvfFilter fresh;
    REQUIRE(bitEqual(runMono(fresh, in), in));

    SvfFilter used;
    used.setCoeffs(lowPass());
    runMono(used, noise(512, 3u));
    used.prepare(); // zero state, coefficients back to H = 1
    REQUIRE(bitEqual(runMono(used, in), in));
}

TEST_CASE("reset keeps the coefficients and zeroes the state", "[svf][SF-2]")
{
    const SvfCoeffs c = lowPass();
    const std::vector<float> impulse = impulseOf(1.0f, 256);
    SvfFilter used;
    used.setCoeffs(c);
    runMono(used, noise(512, 4u));
    used.reset();
    const std::vector<float> after = runMono(used, impulse);
    REQUIRE(bitEqual(after, filtered(c, impulse)));
    REQUIRE(worstError(after, refLowPass(impulse)) <= 1e-6);
}

TEST_CASE("setCoeffs snaps at the next sample and keeps the state", "[svf][SF-2]")
{
    constexpr std::size_t kSwitch = 1000;
    const SvfCoeffs x = lowPass();
    const SvfCoeffs y = gridCoeffs(SvfMode::HighPass, 3000.0, 2.0, kFs);
    const std::vector<float> in = noise(2000, 5u);
    auto run = [&](std::size_t chunk, bool resend) {
        SvfFilter f;
        f.setCoeffs(x);
        std::vector<float> out = in;
        for (std::size_t pos = 0; pos < out.size();) {
            if (pos == kSwitch) f.setCoeffs(y);
            else if (resend) f.setCoeffs(pos < kSwitch ? x : y);
            const std::size_t stop = pos < kSwitch ? kSwitch : out.size();
            const std::size_t n = std::min(chunk, stop - pos);
            float* ch[1] = {out.data() + pos};
            f.process(ch, 1, static_cast<int>(n));
            pos += n;
        }
        return out;
    };
    const std::vector<float> whole = run(2000, false);
    REQUIRE(bitEqual(run(77, false), whole));
    REQUIRE(bitEqual(run(1, true), whole)); // re-sending unchanged coefficients is a no-op
    const std::vector<float> head(whole.begin(), whole.begin() + kSwitch);
    REQUIRE(worstError(head, refLowPass(std::vector<float>(in.begin(), in.begin() + kSwitch))) <= kRefTol);
    // The state survives the switch: a cold start with y would sound different.
    const std::vector<float> cold = filtered(y, std::vector<float>(in.begin() + kSwitch, in.end()));
    REQUIRE_FALSE(bitEqual(cold, std::vector<float>(whole.begin() + kSwitch, whole.end())));
}

TEST_CASE("Empty calls do not change the state", "[svf][SF-2]")
{
    const SvfCoeffs c = gridCoeffs(SvfMode::BandPass, 2000.0, 2.0, kFs);
    const std::vector<float> in = noise(200, 6u);
    SvfFilter a, b;
    a.setCoeffs(c);
    b.setCoeffs(c);
    std::vector<float> first(in.begin(), in.begin() + 100), second(in.begin() + 100, in.end());
    std::vector<float> out = runMono(a, first);
    float* junk[1] = {second.data()};
    a.process(junk, 1, 0);
    a.process(junk, 0, 100);
    a.process(nullptr, 1, 100);
    const std::vector<float> tail = runMono(a, second);
    out.insert(out.end(), tail.begin(), tail.end());
    REQUIRE(bitEqual(out, runMono(b, in)));
    REQUIRE(worstError(out, refBiquad(SvfMode::BandPass, 2000.0, 2.0, kFs, in)) <= kRefTol);
}

// Characterisation test: green on the slice-1 header, it pins the frame body bit for bit across the `tick` extraction.
TEST_CASE("Settled output equals the slice-1 oracle in every mode", "[svf][SF-2][SF-3]")
{
    const std::vector<float> n0 = noise(4096, 81u), n1 = noise(4096, 82u, 3.0f);
    for (SvfMode mode : kModes)
        for (std::size_t chunk : {std::size_t{4096}, std::size_t{7}}) {
            const SvfCoeffs c = gridCoeffs(mode, kCutoffs[2], kQs[3], kFs);
            std::vector<float> o0 = n0, o1 = n1;
            double s0[2] = {0.0, 0.0}, s1[2] = {0.0, 0.0};
            SvfFilter f;
            f.setCoeffs(c);
            std::vector<float> l = n0, r = n1;
            for (std::size_t pos = 0; pos < l.size(); pos += chunk) {
                const std::size_t n = std::min(chunk, l.size() - pos);
                oracleRun(c, s0, o0.data() + pos, n);
                oracleRun(c, s1, o1.data() + pos, n);
                float* ch[2] = {l.data() + pos, r.data() + pos};
                f.process(ch, 2, static_cast<int>(n));
            }
            CAPTURE(static_cast<int>(mode), chunk);
            CHECK(bitEqual(l, o0));
            CHECK(bitEqual(r, o1));
        }
    // Cancelling mix: with g = 1, k = 2 an impulse gives v0 = 1, v1 = v2 = 0.25, so the three terms are 1e9, -5e8 and
    // -5e8 + 0.075 and sum to ~0.075. The float output then exposes the rounding of every partial sum, i.e. the order
    // of the three additions (the noise inputs above cannot see that).
    const SvfCoeffs cancel{1.0, 2.0, 1.0e9, -2.0e9, -2.0e9 + 0.3};
    const std::vector<float> impulse = impulseOf(1.0f, 8);
    std::vector<float> ref = impulse;
    double s0[2] = {0.0, 0.0};
    oracleRun(cancel, s0, ref.data(), ref.size());
    CHECK(bitEqual(filtered(cancel, impulse), ref));
}

// ================= SF-3 Frequency response at constant coefficients =================

TEST_CASE("Output matches the double reference biquad on grid G", "[svf][SF-3]")
{
    const std::vector<float> in = noise(4096, 21u);
    for (SvfMode mode : kModes)
        for (double fs : kRates)
            for (double fc : kCutoffs)
                for (double q : kQs) {
                    CAPTURE(static_cast<int>(mode), fs, fc, q);
                    CHECK(worstError(filtered(gridCoeffs(mode, fc, q, fs), in), refBiquad(mode, fc, q, fs, in)) <= kRefTol);
                }
}

TEST_CASE("Measured sine gain matches svfMagnitude", "[svf][SF-3]")
{
    for (SvfMode mode : kModes)
        for (double fc : {100.0, 1000.0, 8000.0})
            for (double q : {0.5, 2.0, 10.0})
                for (double target : {fc / 4.0, fc, 4.0 * fc}) {
                    const double f = std::round(target / 10.0) * 10.0; // bin-centred: fs*m/4800 = 10 Hz steps
                    if (f > 0.45 * kFs) continue;
                    CAPTURE(static_cast<int>(mode), fc, q, f);
                    const SvfCoeffs c = gridCoeffs(mode, fc, q, kFs);
                    const double h = svfMagnitude(c, f, kFs);
                    CHECK(std::fabs(measuredGain(c, f, kFs) - h) <= 1e-4 * std::max(1.0, h));
                }
}

// ================= SF-4 Impulse, step and silence =================

TEST_CASE("Impulse start, step settling and exact silence", "[svf][SF-4]")
{
    const std::vector<float> impulse = impulseOf(1.0f, 8), step(200000, 1.0f), zeros(8192, 0.0f);
    for (SvfMode mode : kModes)
        for (double fc : kCutoffs)
            for (double q : kQs) {
                CAPTURE(static_cast<int>(mode), fc, q);
                const SvfCoeffs c = gridCoeffs(mode, fc, q, kFs);
                const double d = denominator(c.g, c.k).d0;
                CHECK(std::fabs(static_cast<double>(filtered(c, impulse)[0]) -
                                (c.m0 + (c.m1 * c.g + c.m2 * c.g * c.g) / d)) <= 1e-6);
                CHECK(std::fabs(static_cast<double>(filtered(c, step).back()) - (c.m0 + c.m2)) <= kRefTol);
                CHECK(allZero(filtered(c, zeros)));
            }
}

// ================= SF-5 Input sanitising and finite output =================

TEST_CASE("Non-finite input is processed as zero", "[svf][SF-5]")
{
    std::vector<float> dirty = noise(1024, 31u);
    std::vector<float> clean = dirty;
    const float bad[3] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                          -std::numeric_limits<float>::infinity()};
    for (std::size_t i = 200; i < 264; ++i) {
        dirty[i] = bad[i % 3];
        clean[i] = 0.0f;
    }
    for (SvfMode mode : kModes) {
        CAPTURE(static_cast<int>(mode));
        const SvfCoeffs c = gridCoeffs(mode, kFc, kQ, kFs);
        const std::vector<float> out = filtered(c, dirty);
        CHECK(bitEqual(out, filtered(c, clean)));
        CHECK(allFinite(out));
    }
}

// The state guard keeps |y| <= |x| * gain here, so the output clamp is not observable in this test; the clamp
// is pinned by the next two tests.
TEST_CASE("Huge finite input gives finite output", "[svf][SF-5]")
{
    std::vector<float> constant(4096, kFltMax), alternating(4096, kFltMax);
    for (std::size_t i = 1; i < alternating.size(); i += 2) alternating[i] = -kFltMax;
    for (SvfMode mode : kModes) {
        const SvfMix m = svfMix(mode, 0.02);
        const SvfCoeffs c{1.0, 0.02, m.m0, m.m1, m.m2};
        for (const std::vector<float>* in : {&constant, &alternating}) CHECK(allFinite(filtered(c, *in)));
    }
}

TEST_CASE("The output is clamped to the finite float range", "[svf][SF-5]")
{
    const SvfCoeffs loud{1.0, 2.0, 4.0, 0.0, 0.0}; // y = 4 x: the double result exceeds FLT_MAX
    REQUIRE(filtered(loud, {kFltMax})[0] == kFltMax);
    REQUIRE(filtered(loud, {-kFltMax})[0] == -kFltMax);
}

TEST_CASE("A NaN mix result (inf - inf) gives 0", "[svf][SF-5]")
{
    // Finite but huge mix: m0*v0 = +inf and m1*v1 = -inf in double, so the sum is NaN.
    const SvfCoeffs huge{1.0, 0.02, 1.0e300, -1.0e300, 0.0};
    const std::vector<float> out = filtered(huge, impulseOf(kFltMax));
    CHECK(out[0] == 0.0f);
    CHECK(allFinite(out));
}

// ================= SF-6 State guard and denormal flush =================

TEST_CASE("Denormals flush: exact zero from index 700 and never subnormal", "[svf][SF-6]")
{
    const SvfCoeffs c = makeSvfCoeffs(kFc, 0.0, SvfMode::LowPass, kFs);
    const std::vector<float> out = filtered(c, impulseOf(1.0f, kFlushLen));
    CHECK(allZero(out, kFlushIndex));
    CHECK(std::none_of(out.begin(), out.end(), [](float s) { return std::fpclassify(s) == FP_SUBNORMAL; }));
}

TEST_CASE("Overload bursts are cleared by the ceiling and the filter recovers", "[svf][SF-6]")
{
    const SvfCoeffs c = makeSvfCoeffs(kFc, 0.0, SvfMode::LowPass, kFs);
    std::vector<float> alternating(kBurstLen + kBurstTail, 0.0f), constant(kBurstLen + kBurstTail, 0.0f);
    for (std::size_t i = 0; i < kBurstLen; ++i) {
        alternating[i] = (i % 2 == 0) ? kFltMax : -kFltMax;
        constant[i] = kFltMax;
    }
    const std::vector<float> a = filtered(c, alternating), b = filtered(c, constant);
    REQUIRE(allFinite(a));
    REQUIRE(allFinite(b));
    CHECK(allZero(a, kBurstLen + kBurstAlternatingMargin)); // the ceiling clears it well before the unguarded tail
    CHECK(allZero(b, kBurstLen + kBurstConstantMargin));
}

TEST_CASE("The ceiling is 1e6: above it the state is cleared, just below it is kept", "[svf][SF-6]")
{
    constexpr double kSaneState = 1.0e9; // the inputs below keep the unguarded state in (ceiling, 1e9)
    for (float x : {1.5e6f, 1.0e8f}) {
        const auto st = unguardedStates(kPin, impulseOf(x))[0];
        for (double s : st) REQUIRE((std::fabs(s) > SvfFilter::kStateCeiling && std::fabs(s) < kSaneState));
        const std::vector<float> out = filtered(kPin, impulseOf(x));
        CHECK(out[0] != 0.0f); // the output of the overloaded sample comes from the unguarded values
        CHECK(allZero(out, 1));
    }
    for (float x : {5.0e5f, 1.0e6f}) { // state 0.99 x < ceiling for the whole run, so the guard never acts
        const std::vector<float> in = impulseOf(x);
        for (const auto& st : unguardedStates(kPin, in))
            for (double s : st) REQUIRE(std::fabs(s) < SvfFilter::kStateCeiling);
        const std::vector<float> out = filtered(kPin, in);
        CHECK(out[1] != 0.0f);
        CHECK(worstError(out, refPin(in)) <= kRefTol);
    }
}

TEST_CASE("The ceiling is strict: a state of exactly 1e6 is cleared, the float just below is kept", "[svf][SF-6]")
{
    // kExact leaves both states at exactly x/2; with a zero input the next output equals that state when kept.
    const float exact = static_cast<float>(2.0 * SvfFilter::kStateCeiling); // exactly representable
    const float below = std::nextafter(exact, 0.0f);
    const auto stExact = unguardedStates(kExact, impulseOf(exact))[0];
    const auto stBelow = unguardedStates(kExact, impulseOf(below))[0];
    for (double s : stExact) REQUIRE(s == SvfFilter::kStateCeiling);
    for (double s : stBelow) REQUIRE((s < SvfFilter::kStateCeiling && s == 0.5 * static_cast<double>(below)));
    CHECK(filtered(kExact, impulseOf(exact))[1] == 0.0f);
    CHECK(filtered(kExact, impulseOf(below))[1] == static_cast<float>(stBelow[0]));
}

TEST_CASE("The floor is 1e-20: 1e-19 is kept, 1e-21 is flushed", "[svf][SF-6]")
{
    const std::vector<float> kept = impulseOf(1.0e-19f), flushed = impulseOf(1.0e-21f);
    const auto stKept = unguardedStates(kPin, kept)[0], stFlushed = unguardedStates(kPin, flushed)[0];
    for (double s : stKept) REQUIRE(std::fabs(s) > SvfFilter::kStateFloor);
    for (double s : stFlushed) REQUIRE(std::fabs(s) < SvfFilter::kStateFloor);
    REQUIRE(refPin(flushed)[1] != 0.0); // without the guard the next output is a small, normal, non-zero float
    const std::vector<float> a = filtered(kPin, kept);
    CHECK(a[1] != 0.0f);
    CHECK(std::fabs(static_cast<double>(a[1]) - refPin(kept)[1]) <= 1e-4 * std::fabs(static_cast<double>(a[1])));
    CHECK(allZero(filtered(kPin, flushed), 1));
}

// ================= SF-7 Channels =================

TEST_CASE("Channels are independent and skipped channels keep their state", "[svf][SF-7][SF-2]")
{
    const SvfCoeffs c = lowPass();
    const std::vector<float> n0 = noise(512, 41u), n1 = noise(512, 42u);
    std::vector<float> wild = n1;
    for (std::size_t i = 100; i < 200; ++i) wild[i] = (i % 3 == 0) ? std::numeric_limits<float>::quiet_NaN() : 3.0e38f;
    for (const std::vector<float>& other : {n1, wild}) {
        SvfFilter f;
        f.setCoeffs(c);
        std::vector<float> l = n0, r = other;
        processStereo(f, l, r);
        CHECK(bitEqual(l, filtered(c, n0)));
        CHECK(bitEqual(r, filtered(c, other)));
    }
    SvfFilter f; // a null channel is skipped without touching its state
    f.setCoeffs(c);
    std::vector<float> y = n1, x = n0;
    float* onlyRight[2] = {nullptr, y.data()};
    f.process(onlyRight, 2, static_cast<int>(y.size()));
    float* onlyLeft[2] = {x.data(), nullptr};
    f.process(onlyLeft, 2, static_cast<int>(x.size()));
    CHECK(bitEqual(y, filtered(c, n1)));
    CHECK(bitEqual(x, filtered(c, n0)));
}

TEST_CASE("Channels beyond the second are left untouched", "[svf][SF-7]")
{
    const SvfCoeffs c = gridCoeffs(SvfMode::HighPass, 2000.0, 2.0, kFs);
    std::vector<float> a = noise(256, 51u), b = noise(256, 52u), third = noise(256, 53u);
    const std::vector<float> thirdIn = third;
    std::vector<float> a2 = a, b2 = b;
    SvfFilter f3, f2;
    f3.setCoeffs(c);
    f2.setCoeffs(c);
    float* three[3] = {a.data(), b.data(), third.data()};
    f3.process(three, 3, 256);
    processStereo(f2, a2, b2);
    CHECK(bitEqual(third, thirdIn));
    CHECK(bitEqual(a, a2));
    CHECK(bitEqual(b, b2));
}

// ================= SF-8 Block-size independence =================

TEST_CASE("Output does not depend on the block size", "[svf][SF-8]")
{
    const std::vector<float> n0 = noise(8192, 61u), n1 = noise(8192, 62u);
    for (double fs : kRates)
        for (SvfMode mode : kModes) {
            const SvfCoeffs c = makeSvfCoeffs(1000.0, 0.7, mode, fs);
            SvfFilter whole;
            whole.setCoeffs(c);
            std::vector<float> l0 = n0, r0 = n1;
            processStereo(whole, l0, r0);
            for (std::size_t chunk : {std::size_t{1}, std::size_t{7}, std::size_t{512}, std::size_t{4096}}) {
                SvfFilter f;
                f.setCoeffs(c);
                std::vector<float> l = n0, r = n1;
                for (std::size_t pos = 0; pos < l.size(); pos += chunk) {
                    float* ch[2] = {l.data() + pos, r.data() + pos};
                    f.process(ch, 2, static_cast<int>(std::min(chunk, l.size() - pos)));
                }
                CAPTURE(fs, static_cast<int>(mode), chunk);
                CHECK(bitEqual(l, l0));
                CHECK(bitEqual(r, r0));
            }
        }
}

// ================= SF-9 Stability at extreme constant coefficients =================

TEST_CASE("Extreme constant coefficients stay finite and bounded", "[svf][SF-9]")
{
    const std::vector<float> impulse = impulseOf(1.0f, 65536), step(65536, 1.0f);
    const std::vector<float> loud = noise(65536, 71u, 2.0f); // amplitude 1
    const std::vector<float>* inputs[] = {&loud, &impulse, &step};
    for (double fs : kRates)
        for (double fc : {5.0, 0.49 * fs})
            for (SvfMode mode : kModes) {
                const SvfCoeffs c = makeSvfCoeffs(fc, 1.0, mode, fs);
                for (const std::vector<float>* in : inputs) {
                    const std::vector<float> out = filtered(c, *in);
                    CAPTURE(fs, fc, static_cast<int>(mode));
                    CHECK(std::all_of(out.begin(), out.end(), [](float s) { return std::isfinite(s) && std::fabs(s) <= 1.0e3f; }));
                }
            }
}

// ================= SF-10 Invalid coefficients =================

TEST_CASE("Invalid coefficients behave as the default", "[svf][SF-10]")
{
    const SvfCoeffs good = lowPass();
    std::vector<SvfCoeffs> bad;
    for (double v : {kNaN, 0.0, -1.0, kInf}) {
        SvfCoeffs c = good; c.g = v; bad.push_back(c);
        c = good; c.k = v; bad.push_back(c);
    }
    for (double v : {kNaN, kInf, -kInf}) { // the mix coefficients only have to be finite
        SvfCoeffs c = good; c.m0 = v; bad.push_back(c);
        c = good; c.m1 = v; bad.push_back(c);
        c = good; c.m2 = v; bad.push_back(c);
    }
    const std::vector<float> in = noise(256, 12u);
    for (const SvfCoeffs& b : bad) {
        SvfFilter f;
        f.setCoeffs(good); // a valid filter first: invalid input must reset to H = 1, not keep these
        f.setCoeffs(b);
        REQUIRE(bitEqual(runMono(f, in), in));
    }
}

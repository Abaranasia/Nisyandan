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
#include <utility>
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

// ---- Ramp helpers ----
// g = 1, k = 2, m1 = m2 = 0: a constant input of 1.0 gives output == m0, so ramp values are exact literals.
SvfCoeffs gainProbe(double m0) { return SvfCoeffs{1.0, 2.0, m0, 0.0, 0.0}; }
std::vector<float> ones(std::size_t n) { return std::vector<float>(n, 1.0f); }

// A scheduled call: setTarget(c, n) at absolute sample `at`, or setCoeffs(c) when snap is set.
struct RampEvent {
    std::size_t at;
    SvfCoeffs c;
    int n;
    bool snap = false;
};

// Independent double model (no guards, own recursion form): a*(1-t) + b*t with t = (i+1)/N, a retarget starts
// from the value used by the last processed sample. Reports the peak |state|.
std::vector<double> modelRun(const SvfCoeffs& start, const std::vector<RampEvent>& ev, const std::vector<float>& x,
                             double* peak = nullptr)
{
    SvfCoeffs cur = start, from = start, to = start;
    int len = 0, done = 0;
    double ic1 = 0.0, ic2 = 0.0, pk = 0.0;
    std::vector<double> y(x.size());
    std::size_t e = 0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        for (; e < ev.size() && ev[e].at == i; ++e) {
            if (ev[e].snap || ev[e].n <= 0) { cur = to = ev[e].c; len = done = 0; }
            else { from = cur; to = ev[e].c; len = ev[e].n; done = 0; }
        }
        if (done < len) {
            ++done;
            const double t = static_cast<double>(done) / static_cast<double>(len);
            const auto mix = [t](double a, double b) { return a * (1.0 - t) + b * t; };
            cur = SvfCoeffs{mix(from.g, to.g), mix(from.k, to.k), mix(from.m0, to.m0), mix(from.m1, to.m1),
                            mix(from.m2, to.m2)};
        }
        const double v0 = static_cast<double>(x[i]);
        const double v1 = (ic1 + cur.g * (v0 - ic2)) / (1.0 + cur.g * (cur.g + cur.k)), v2 = ic2 + cur.g * v1;
        const double out = cur.m0 * v0 + cur.m1 * v1 + cur.m2 * v2;
        y[i] = std::isnan(out) ? 0.0 : std::clamp(out, -static_cast<double>(kFltMax), static_cast<double>(kFltMax));
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        pk = std::max({pk, std::fabs(ic1), std::fabs(ic2)});
    }
    if (peak != nullptr) *peak = pk;
    return y;
}

// Runs l (and r when given) in chunks, applying each event before the sample it is scheduled at, so any chunk
// size makes the calls land on the same absolute samples.
void splitRun(SvfFilter& f, std::vector<float>& l, std::vector<float>* r, const std::vector<RampEvent>& ev,
              std::size_t chunk)
{
    std::size_t pos = 0, e = 0;
    while (pos < l.size()) {
        for (; e < ev.size() && ev[e].at <= pos; ++e) {
            if (ev[e].snap) f.setCoeffs(ev[e].c);
            else f.setTarget(ev[e].c, ev[e].n);
        }
        const std::size_t stop = e < ev.size() ? std::min(ev[e].at, l.size()) : l.size();
        const int n = static_cast<int>(std::min(chunk, stop - pos));
        float* ch[2] = {l.data() + pos, r != nullptr ? r->data() + pos : nullptr};
        f.process(ch, r != nullptr ? 2 : 1, n);
        pos += static_cast<std::size_t>(n);
    }
}

std::vector<float> rampRun(const SvfCoeffs& start, const std::vector<RampEvent>& ev, std::vector<float> x,
                           std::size_t chunk = 0)
{
    SvfFilter f;
    f.setCoeffs(start);
    splitRun(f, x, nullptr, ev, chunk == 0 ? x.size() : chunk);
    return x;
}

// Reference for a ramp with N > 1 from A to B started at sample 0: one setCoeffs per sample with the closed form
// a + t * (b - a), t = (i + 1) * (1 / N), and B itself from frame N on.
std::vector<float> perSampleRamp(const SvfCoeffs& A, const SvfCoeffs& B, int n, const std::vector<float>& x)
{
    const double inv = 1.0 / n;
    SvfFilter ref;
    ref.setCoeffs(A);
    std::vector<float> y = x;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const double t = static_cast<double>(i + 1) * inv;
        const auto at = [t](double a, double b) { return a + t * (b - a); };
        ref.setCoeffs(i + 1 >= static_cast<std::size_t>(n) ? B : SvfCoeffs{at(A.g, B.g), at(A.k, B.k), at(A.m0, B.m0), at(A.m1, B.m1), at(A.m2, B.m2)});
        float* ch[1] = {&y[i]};
        ref.process(ch, 1, 1);
    }
    return y;
}

bool tailEqual(const std::vector<float>& a, const std::vector<float>& b, std::size_t from)
{
    return a.size() == b.size() && std::memcmp(a.data() + from, b.data() + from, (a.size() - from) * sizeof(float)) == 0;
}

std::vector<SvfCoeffs> invalidTargets()
{
    const SvfCoeffs good = lowPass();
    std::vector<SvfCoeffs> bad;
    for (double v : {kNaN, 0.0, -1.0, kInf}) {
        SvfCoeffs c = good; c.g = v; bad.push_back(c);
        c = good; c.k = v; bad.push_back(c);
    }
    for (double v : {kNaN, kInf, -kInf}) {
        SvfCoeffs c = good; c.m0 = v; bad.push_back(c);
        c = good; c.m1 = v; bad.push_back(c);
        c = good; c.m2 = v; bad.push_back(c);
    }
    return bad;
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

TEST_CASE("setTarget is noexcept and the class stays trivially copyable", "[svf][SF-1]")
{
    SvfFilter f;
    SvfCoeffs c;
    STATIC_REQUIRE(noexcept(f.setTarget(c, 1)));
    STATIC_REQUIRE(std::is_trivially_copyable_v<SvfFilter>);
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
    // A second cancelling mix (terms 1e9, -7.5e8, -2.5e8 + 0.025) rounds differently under (m0v0 + m2v2) + m1v1.
    const std::vector<float> impulse = impulseOf(1.0f, 8);
    for (const SvfCoeffs& cancel : {SvfCoeffs{1.0, 2.0, 1.0e9, -2.0e9, -2.0e9 + 0.3}, SvfCoeffs{1.0, 2.0, 1.0e9, -3.0e9, -1.0e9 + 0.1}}) {
        std::vector<float> ref = impulse;
        double s0[2] = {0.0, 0.0};
        oracleRun(cancel, s0, ref.data(), ref.size());
        CHECK(bitEqual(filtered(cancel, impulse), ref));
    }
}

// ================= SF-11 / SF-12 Ramps (setTarget) =================

TEST_CASE("Gain probe ramps linearly and lands exactly", "[svf][SF-11]")
{
    for (std::size_t n : {std::size_t{2}, std::size_t{4}, std::size_t{16}}) {
        SvfFilter f;
        f.setCoeffs(gainProbe(0.0));
        f.setTarget(gainProbe(1.0), static_cast<int>(n));
        const std::vector<float> y = runMono(f, ones(n + 2));
        CAPTURE(n);
        for (std::size_t i = 0; i < n; ++i) CHECK(y[i] == static_cast<float>(i + 1) / static_cast<float>(n));
        CHECK(y[n] == 1.0f);
        CHECK(y[n + 1] == 1.0f);
    }
    SvfFilter f;
    f.setCoeffs(gainProbe(0.0));
    f.setTarget(gainProbe(1.0), 4);
    REQUIRE(runMono(f, ones(5)) == (std::vector<float>{0.25f, 0.5f, 0.75f, 1.0f, 1.0f}));
}

TEST_CASE("Retarget starts from the current value", "[svf][SF-12]")
{
    auto twoFrames = [](SvfFilter& f) {
        f.setCoeffs(gainProbe(0.0));
        f.setTarget(gainProbe(1.0), 4);
        runMono(f, ones(2)); // the last value used is 0.5
    };
    SvfFilter a, b;
    twoFrames(a);
    twoFrames(b);
    a.setTarget(gainProbe(1.5), 4);
    REQUIRE(runMono(a, ones(5)) == (std::vector<float>{0.75f, 1.0f, 1.25f, 1.5f, 1.5f}));
    b.setTarget(gainProbe(1.5), 4); // two calls with no sample in between: the second keeps the same start
    b.setTarget(gainProbe(2.0), 4);
    REQUIRE(runMono(b, ones(5)) == (std::vector<float>{0.875f, 1.25f, 1.625f, 2.0f, 2.0f}));

    const SvfCoeffs A = gridCoeffs(SvfMode::LowPass, 500.0, 2.0, kFs), B = gridCoeffs(SvfMode::HighPass, 3000.0, kQ, kFs);
    const std::vector<RampEvent> ev = {{0, A, 1000}, {300, B, 500}};
    const std::vector<float> in = noise(2300, 91u), y = rampRun(SvfCoeffs{}, ev, in);
    CHECK(worstError(y, modelRun(SvfCoeffs{}, ev, in)) <= kRefTol);
    CHECK(bitEqual(y, rampRun(SvfCoeffs{}, ev, in, 1)));
    CHECK(bitEqual(y, rampRun(SvfCoeffs{}, ev, in, 77)));
}

TEST_CASE("Repeated identical target is a no-op", "[svf][SF-12]")
{
    const SvfCoeffs A = gridCoeffs(SvfMode::HighPass, 2000.0, 2.0, kFs);
    const std::vector<float> in = noise(2000, 92u);
    const std::vector<float> single = rampRun(SvfCoeffs{}, {{0, A, 1000}}, in);
    std::vector<RampEvent> repeated;
    for (std::size_t i = 0; i < 20; ++i) repeated.push_back({i * 100, A, 1000});
    CHECK(worstError(single, modelRun(SvfCoeffs{}, {{0, A, 1000}}, in)) <= kRefTol); // a real ramp, not a snap
    CHECK(bitEqual(rampRun(SvfCoeffs{}, repeated, in), single));
    CHECK(bitEqual(rampRun(SvfCoeffs{}, {{0, A, 1000}, {999, A, 0, true}}, in), single)); // lands at sample 999
    repeated.clear(); // settled: repeating the current target changes nothing
    for (std::size_t i = 0; i < 20; ++i) repeated.push_back({i * 100, A, 1000});
    CHECK(bitEqual(rampRun(A, repeated, in), rampRun(A, {}, in)));
}

TEST_CASE("Non-positive and unit lengths equal setCoeffs; setCoeffs cancels a ramp", "[svf][SF-11][SF-2]")
{
    const SvfCoeffs S = lowPass(), T = gridCoeffs(SvfMode::HighPass, 3000.0, 2.0, kFs);
    const std::vector<float> in = noise(512, 93u);
    const std::vector<float> snapped = rampRun(S, {{100, T, 0, true}}, in);
    for (int n : {0, -1, std::numeric_limits<int>::min(), 1}) {
        CAPTURE(n);
        CHECK(bitEqual(rampRun(S, {{100, T, n}}, in), snapped));
    }
    // Mode ramp with equal g and k: only m0..m2 move, so a per-sample setCoeffs with interpolated mix matches.
    const SvfCoeffs A = gridCoeffs(SvfMode::LowPass, kFc, 2.0, kFs), B = gridCoeffs(SvfMode::HighPass, kFc, 2.0, kFs);
    REQUIRE((A.g == B.g && A.k == B.k));
    constexpr int kN = 100;
    const std::vector<float> x = noise(300, 94u);
    SvfFilter ref;
    ref.setCoeffs(A);
    std::vector<float> expected = x;
    const double inv = 1.0 / kN;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const double t = static_cast<double>(i + 1) * inv;
        const auto at = [t](double a, double b) { return a + t * (b - a); };
        ref.setCoeffs(i + 1 >= static_cast<std::size_t>(kN) ? B : SvfCoeffs{A.g, A.k, at(A.m0, B.m0), at(A.m1, B.m1), at(A.m2, B.m2)});
        float* ch[1] = {&expected[i]};
        ref.process(ch, 1, 1);
    }
    CHECK(bitEqual(rampRun(A, {{0, B, kN}}, x), expected));
    // A ramp is cancelled by setCoeffs (even with the target's own value) and by N <= 0: the probe sits at the snapped value.
    for (int how = 0; how < 3; ++how) {
        SvfFilter f;
        f.setCoeffs(gainProbe(0.0));
        f.setTarget(gainProbe(1.0), 1000);
        runMono(f, ones(300));
        if (how == 0) f.setCoeffs(gainProbe(1.0));
        else if (how == 1) f.setTarget(gainProbe(1.0), 0);
        else f.setCoeffs(gainProbe(0.25));
        const std::vector<float> y = runMono(f, ones(700));
        CAPTURE(how);
        CHECK(std::all_of(y.begin(), y.end(), [how](float s) { return s == (how == 2 ? 0.25f : 1.0f); }));
    }
}

// With g = 1, k = 2 an impulse at sample p gives v1 = v2 = 0.25 there, and the mix {1e9, -2e9, -2e9 + 0.3} cancels
// to ~0.075 * t, so the float output exposes a last-bit difference in t. A per-sample setCoeffs with the closed form
// (value from start, target, N and position only) must match bit for bit: an accumulated t would not.
TEST_CASE("Ramp values depend only on the position", "[svf][SF-11]")
{
    const SvfCoeffs S{1.0, 2.0, 0.0, 0.0, 0.0}, C{1.0, 2.0, 1.0e9, -2.0e9, -2.0e9 + 0.3};
    for (int n : {10, 49}) {
        const double inv = 1.0 / n;
        for (std::size_t p = 0; p + 1 < static_cast<std::size_t>(n); ++p) {
            std::vector<float> x(p + 2, 0.0f), expected;
            x[p] = 1.0f;
            expected = x;
            SvfFilter ref;
            ref.setCoeffs(S);
            for (std::size_t i = 0; i < x.size(); ++i) {
                const double t = static_cast<double>(i + 1) * inv;
                const auto at = [t](double a, double b) { return a + t * (b - a); };
                ref.setCoeffs(SvfCoeffs{1.0, 2.0, at(S.m0, C.m0), at(S.m1, C.m1), at(S.m2, C.m2)});
                float* ch[1] = {&expected[i]};
                ref.process(ch, 1, 1);
            }
            CAPTURE(n, p);
            CHECK(bitEqual(rampRun(S, {{0, C, n}}, x), expected));
        }
    }
}

TEST_CASE("Landing is bit-exact", "[svf][SF-11]")
{
    const SvfCoeffs S = lowPass(), T = gridCoeffs(SvfMode::Notch, 4000.0, 5.0, kFs);
    for (int n : {1, 2, 16, 1000}) {
        SvfFilter a;
        a.setCoeffs(S);
        runMono(a, noise(64, 95u));
        a.setTarget(T, n);
        runMono(a, noise(static_cast<std::size_t>(n - 1), 96u));
        SvfFilter b = a;
        b.setCoeffs(T);
        const std::vector<float> in = noise(4096, 97u);
        CAPTURE(n);
        CHECK(bitEqual(runMono(a, in), runMono(b, in)));
    }
    // N = 49: N * (1.0 / N) != 1, so a closed form evaluated at t = 1 would miss 0.1 by about 1e-4 here.
    SvfFilter f;
    f.setCoeffs(gainProbe(1.0e12));
    f.setTarget(gainProbe(0.1), 49);
    const std::vector<float> y = runMono(f, ones(50));
    CHECK(y[48] == 0.1f);
    CHECK(y[49] == 0.1f);
}

TEST_CASE("reset and prepare cancel a ramp", "[svf][SF-2]")
{
    const SvfCoeffs T = gridCoeffs(SvfMode::HighPass, 3000.0, 2.0, kFs);
    SvfFilter f;
    f.setCoeffs(lowPass());
    f.setTarget(T, 1000);
    runMono(f, noise(300, 98u));
    f.reset(); // jumps to the target
    CHECK(bitEqual(runMono(f, impulseOf(1.0f, 256)), filtered(T, impulseOf(1.0f, 256))));

    SvfFilter g;
    g.setCoeffs(lowPass());
    g.setTarget(T, 1000);
    runMono(g, noise(300, 98u));
    g.prepare();
    const std::vector<float> in = noise(256, 99u);
    CHECK(bitEqual(runMono(g, in), in));
}

TEST_CASE("Null channels advance the ramp, early-return calls do not", "[svf][SF-2]")
{
    auto probe = [] {
        SvfFilter f;
        f.setCoeffs(gainProbe(0.0));
        f.setTarget(gainProbe(1.0), 8);
        return f;
    };
    SvfFilter all = probe();
    float* none[2] = {nullptr, nullptr};
    all.process(none, 2, 4); // advances by 4 frames
    CHECK(runMono(all, ones(5)) == (std::vector<float>{0.625f, 0.75f, 0.875f, 1.0f, 1.0f}));

    SvfFilter early = probe();
    std::vector<float> x = ones(4);
    float* ch[1] = {x.data()};
    early.process(ch, 1, 0);
    early.process(ch, 1, -1);
    early.process(ch, 0, 4);
    early.process(nullptr, 2, 4);
    CHECK(runMono(early, ones(9)) == (std::vector<float>{0.125f, 0.25f, 0.375f, 0.5f, 0.625f, 0.75f, 0.875f, 1.0f, 1.0f}));

    // One null channel: the ramp advances, the null channel's state stays zero (zero input keeps it zero in the reference).
    const SvfCoeffs S = lowPass(), T = gridCoeffs(SvfMode::HighPass, 3000.0, 2.0, kFs);
    SvfFilter f, r;
    f.setCoeffs(S);
    f.setTarget(T, 400);
    r.setCoeffs(S);
    r.setTarget(T, 400);
    std::vector<float> y1 = noise(150, 100u), y2 = y1, zeros(150, 0.0f);
    float* oneNull[2] = {nullptr, y1.data()};
    float* viaZeros[2] = {zeros.data(), y2.data()};
    f.process(oneNull, 2, 150);
    r.process(viaZeros, 2, 150);
    CHECK(bitEqual(y1, y2));
    std::vector<float> l1 = noise(300, 101u), r1 = noise(300, 102u), l2 = l1, r2 = r1;
    processStereo(f, l1, r1);
    processStereo(r, l2, r2);
    CHECK(bitEqual(l1, l2));
    CHECK(bitEqual(r1, r2));
}

TEST_CASE("Ramp output matches the double model on grid G", "[svf][SF-11][SF-3]")
{
    const std::vector<float> in = noise(4096, 103u);
    for (std::size_t mi = 0; mi < 6; ++mi)
        for (int n : {16, 1000})
            for (double fc0 : {100.0, 8000.0}) for (double q0 : {0.707, 10.0})
                for (double fc1 : {100.0, 8000.0}) for (double q1 : {0.707, 10.0}) {
                    if (fc0 == fc1 && q0 == q1) continue;
                    const SvfCoeffs a = gridCoeffs(kModes[mi], fc0, q0, kFs), b = gridCoeffs(kModes[(mi + 1) % 6], fc1, q1, kFs);
                    const std::vector<RampEvent> ev = {{0, b, n}};
                    CAPTURE(mi, n, fc0, q0, fc1, q1);
                    CHECK(worstError(rampRun(a, ev, in), modelRun(a, ev, in)) <= kRefTol);
                }
}

TEST_CASE("Huge ramp length stays finite and near the start", "[svf][SF-11]")
{
    const SvfCoeffs a = lowPass(), b = gridCoeffs(SvfMode::LowPass, 2000.0, kQ, kFs);
    const std::vector<float> in = noise(65536, 104u);
    const std::vector<float> y = rampRun(a, {{0, b, std::numeric_limits<int>::max()}}, in), yStart = filtered(a, in);
    REQUIRE(allFinite(y));
    double peak = 1.0, worst = 0.0;
    for (float s : yStart) peak = std::max(peak, static_cast<double>(std::fabs(s)));
    for (std::size_t i = 0; i < y.size(); ++i) worst = std::max(worst, static_cast<double>(std::fabs(y[i] - yStart[i])));
    CHECK(worst <= 1e-3 * peak);
}

TEST_CASE("An invalid target ramps to pass-through", "[svf][SF-10][SF-11]")
{
    const SvfCoeffs S = gridCoeffs(SvfMode::LowPass, 1000.0, 10.0, kFs);
    const SvfCoeffs V = gridCoeffs(SvfMode::HighPass, 3000.0, 2.0, kFs);
    const std::vector<float> in = noise(4096, 105u, 2.0f); // full scale
    for (const SvfCoeffs& x : invalidTargets())
        for (bool midRamp : {false, true}) {
            std::vector<RampEvent> ev;
            if (midRamp) ev.push_back({0, V, 1000});
            const std::size_t call = midRamp ? 200 : 0;
            ev.push_back({call, x, 512});
            std::vector<RampEvent> modelEv = ev;
            modelEv.back().c = SvfCoeffs{};
            const std::vector<float> y = rampRun(S, ev, in);
            CAPTURE(midRamp, x.g, x.k, x.m0, x.m1, x.m2);
            REQUIRE(allFinite(y));
            CHECK(worstError(y, modelRun(S, modelEv, in)) <= kRefTol);
            CHECK(tailEqual(y, in, call + 511));
        }
}

// A target that differs from the one in force in a single field is a real ramp, not a no-op.
TEST_CASE("A target differing in one field only still ramps", "[svf][SF-12]")
{
    const SvfCoeffs A{0.5, 0.8, 0.3, -0.4, 0.6};
    const std::vector<float> in = noise(200, 109u);
    const std::vector<float> settled = rampRun(A, {}, in);
    for (int field = 0; field < 5; ++field) {
        SvfCoeffs T = A;
        double* const slot[5] = {&T.g, &T.k, &T.m0, &T.m1, &T.m2};
        *slot[field] += 0.25;
        const std::vector<float> y = rampRun(A, {{0, T, 64}}, in);
        CAPTURE(field);
        CHECK(bitEqual(y, perSampleRamp(A, T, 64, in)));
        CHECK_FALSE(bitEqual(y, settled));
    }
}

TEST_CASE("Invalid targets: N <= 0 equals setCoeffs, a repeat mid-ramp is a no-op", "[svf][SF-10][SF-12]")
{
    const SvfCoeffs S = gridCoeffs(SvfMode::LowPass, 1000.0, 10.0, kFs), V = gridCoeffs(SvfMode::HighPass, 3000.0, 2.0, kFs);
    const std::vector<float> in = noise(1024, 110u, 2.0f);
    for (const SvfCoeffs& x : invalidTargets()) {
        CAPTURE(x.g, x.k, x.m0, x.m1, x.m2);
        const std::vector<float> snapped = rampRun(S, {{100, x, 0, true}}, in);
        CHECK(tailEqual(snapped, in, 101));
        for (int n : {0, -1}) CHECK(bitEqual(rampRun(S, {{100, x, n}}, in), snapped));
        // The sanitised target is the one in force, so repeating it must not restart the ramp.
        const std::vector<float> once = rampRun(S, {{0, V, 300}, {50, x, 512}}, in);
        CHECK(bitEqual(rampRun(S, {{0, V, 300}, {50, x, 512}, {120, x, 512}, {121, x, 512}, {400, x, 512}}, in), once));
    }
}

// Unchanged fields stay bit-exactly constant: with g, k and m0, m1 equal at both ends and a mix that cancels at an
// impulse, the output exposes a last-bit change in any of them (e.g. a*(1-t) + b*t is not a + t*(b - a)).
TEST_CASE("Unchanged ramp fields stay bit-exactly constant", "[svf][SF-11]")
{
    const double g = 0.0655434628, k = 1.0;
    const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1;
    const SvfCoeffs S{g, k, 1.0e12, -1.0e12 / a2, 0.0}, T{g, k, 1.0e12, -1.0e12 / a2, 0.5};
    for (int n : {10, 49})
        for (std::size_t p = 0; p + 1 < static_cast<std::size_t>(n); ++p) {
            std::vector<float> x(p + 2, 0.0f);
            x[p] = 1.0f;
            CAPTURE(n, p);
            CHECK(bitEqual(rampRun(S, {{0, T, n}}, x), perSampleRamp(S, T, n, x)));
        }
}

// setTarget(T, 1) leaves the ramp pending until a frame runs, so "the current value" is still the old start.
TEST_CASE("Retargeting before any frame ran starts from the old value", "[svf][SF-11][SF-12]")
{
    SvfFilter f;
    f.setCoeffs(gainProbe(0.0));
    f.setTarget(gainProbe(1.0), 1);
    f.setTarget(gainProbe(2.0), 4);
    CHECK(runMono(f, ones(5)) == (std::vector<float>{0.5f, 1.0f, 1.5f, 2.0f, 2.0f}));
}

// Cancelling mix at sparse impulses (g = 1, k = 2 has a finite impulse response, so each impulse starts from zero
// state): the output exposes a 1e-16 difference in the coefficients, i.e. any block-dependent ramp arithmetic.
TEST_CASE("Ramps are independent of chunk size with a cancelling mix", "[svf][SF-8]")
{
    const SvfCoeffs S{1.0, 2.0, 0.0, 0.0, 0.0}, C{1.0, 2.0, 1.0e9, -2.0e9, -2.0e9 + 0.3}, D{1.0, 2.0, 1.0e9, -3.0e9, -1.0e9 + 0.1};
    std::vector<float> in(2400, 0.0f);
    for (std::size_t i = 5; i < in.size(); i += 13) in[i] = 1.0f;
    const std::vector<RampEvent> ev = {{0, C, 1500}, {600, D, 900}};
    const std::vector<float> whole = rampRun(S, ev, in);
    for (std::size_t chunk : {std::size_t{1}, std::size_t{7}, std::size_t{64}, std::size_t{512}}) {
        CAPTURE(chunk);
        CHECK(bitEqual(rampRun(S, ev, in, chunk), whole));
    }
}

TEST_CASE("Ramps are independent of chunk size", "[svf][SF-8]")
{
    const std::vector<float> n0 = noise(8192, 106u), n1 = noise(8192, 107u);
    for (double fs : kRates)
        for (std::size_t mi = 0; mi < 6; ++mi) {
            const auto c = [&](std::size_t off, double fc, double res) { return makeSvfCoeffs(fc, res, kModes[(mi + off) % 6], fs); };
            const std::vector<RampEvent> ev = {{0, c(0, 800.0, 0.5), 3000},
                                               {1000, c(1, 3000.0, 0.8), 1500},
                                               {2000, c(2, 200.0, 0.2), 0, true},
                                               {5000, c(3, 5000.0, 0.9), 600}};
            auto run = [&](std::size_t chunk) {
                SvfFilter f;
                std::vector<float> l = n0, r = n1;
                splitRun(f, l, &r, ev, chunk);
                return std::make_pair(l, r);
            };
            const auto whole = run(8192);
            for (std::size_t chunk : {std::size_t{1}, std::size_t{7}, std::size_t{512}, std::size_t{4096}}) {
                const auto got = run(chunk);
                CAPTURE(fs, mi, chunk);
                CHECK(bitEqual(got.first, whole.first));
                CHECK(bitEqual(got.second, whole.second));
            }
        }
}

TEST_CASE("Extreme alternating retargets stay finite and bounded", "[svf][SF-13]")
{
    constexpr std::size_t kLen = 65536;
    const std::vector<float> signals[2] = {noise(kLen, 108u, 2.0f), ones(kLen)};
    for (double fs : kRates)
        for (SvfMode mode : kModes) {
            const SvfCoeffs a = makeSvfCoeffs(5.0, 1.0, mode, fs), b = makeSvfCoeffs(0.49 * fs, 1.0, mode, fs);
            for (std::size_t period : {std::size_t{1}, std::size_t{3}, std::size_t{16}, std::size_t{1000}})
                for (int n : {1, 2, 16, 1000}) {
                    std::vector<RampEvent> ev;
                    for (std::size_t at = 0, i = 0; at < kLen; at += period, ++i) ev.push_back({at, i % 2 == 0 ? b : a, n});
                    for (const std::vector<float>& in : signals) {
                        const std::vector<float> y = rampRun(a, ev, in);
                        double peak = 0.0;
                        const std::vector<double> model = modelRun(a, ev, in, &peak);
                        CAPTURE(fs, mode, period, n, in[0]);
                        REQUIRE(allFinite(y));
                        CHECK(*std::max_element(y.begin(), y.end(), [](float p, float q) { return std::fabs(p) < std::fabs(q); }) <= 1e3f);
                        CHECK(peak < 1e6);                      // the state guard is not involved
                        CHECK(worstError(y, model) <= kRefTol); // so the unguarded model must match
                    }
                }
        }
}

// ================= SF-14 Zipper reduction =================

TEST_CASE("Ramps reduce the zipper metric against a snap", "[svf][SF-14]")
{
    constexpr std::size_t kT0 = 4809, kN = 512, kLen = kT0 + kN + 512;
    std::vector<float> in(kLen);
    for (std::size_t i = 0; i < kLen; ++i) in[i] = static_cast<float>(0.5 * std::sin(2.0 * kPi * 1000.0 / kFs * static_cast<double>(i)));
    const auto zipper = [](const std::vector<float>& y) {
        double d = 0.0;
        for (std::size_t i = kT0; i < kLen; ++i) d = std::max(d, static_cast<double>(std::fabs(y[i] - y[i - 1])));
        return d;
    };
    struct Case { SvfCoeffs from, to; };
    const Case cases[] = {
        {gridCoeffs(SvfMode::HighPass, 500.0, kQ, kFs), gridCoeffs(SvfMode::HighPass, 8000.0, kQ, kFs)},
        {makeSvfCoeffs(1000.0, 0.0, SvfMode::BandPass, kFs), makeSvfCoeffs(1000.0, 1.0, SvfMode::BandPass, kFs)},
        {gridCoeffs(SvfMode::LowPass, 1000.0, kQ, kFs), gridCoeffs(SvfMode::HighPass, 1000.0, kQ, kFs)}};
    for (const Case& c : cases) {
        const double ramp = zipper(rampRun(c.from, {{kT0, c.to, static_cast<int>(kN)}}, in));
        const double snap = zipper(rampRun(c.from, {{kT0, c.to, 0, true}}, in));
        CAPTURE(c.from.g, c.to.g, ramp, snap);
        CHECK(ramp <= 0.5 * snap);
        CHECK(ramp <= 0.15);
    }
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

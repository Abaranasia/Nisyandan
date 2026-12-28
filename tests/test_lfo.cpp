// Tests for nisyandan::Lfo (spec: openspec/changes/mod-lfo-core/specs/mod-lfo/spec.md). Spec id -> cases:
//   LFO-1 API, value() const, copies   LFO-2 defaults, lifecycle   LFO-3 rate clamp, control-rate sanitising
//   LFO-4 drift and grid D             LFO-5 return-then-advance, rate change   LFO-6 shapes
//   LFO-7 square                       LFO-8 offset   LFO-9 setPhase   LFO-12 block splitting   LFO-13 robustness
// LFO-10 (hash vectors) and LFO-11 (sample-and-hold, seed) are deferred to the follow-up change mod-lfo-sample-hold,
// together with the sample-and-hold scenarios of LFO-2, LFO-8, LFO-9, LFO-12 and LFO-13.
// Exact grids (every phase is a dyadic fraction, so == comparisons are legal):
//   D: control rate 1024 Hz, 4 Hz  -> 256 ticks per cycle, increment 1/256.
//   C: control rate 100 Hz, requests above 25 Hz (0.25 * rate clamp) -> 4 ticks per cycle, increment 1/4.
// Expected values come from test-side models (IntPhase, modelShape) that never call Lfo.

#include <nisyandan/Lfo.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

using namespace nisyandan;

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr double kEps53 = 1.0 / 9007199254740992.0; // 2^-53
constexpr double kTol = 1e-6;
constexpr LfoShape kShapes[] = {LfoShape::Sine, LfoShape::Triangle, LfoShape::SawUp, LfoShape::SawDown,
                                LfoShape::Square};
constexpr LfoShape kContinuous[] = {LfoShape::Sine, LfoShape::Triangle, LfoShape::SawUp, LfoShape::SawDown};

// ---- Test-side models (never call Lfo) ----
// Integer phase model: tick n sits at (n*r + o) / d cycles, so there is no accumulated error.
struct IntPhase {
    std::uint64_t r, d, o = 0;
    std::uint64_t num(std::size_t n) const { return static_cast<std::uint64_t>(n) * r + o; }
    double phase(std::size_t n) const { return static_cast<double>(num(n) % d) / static_cast<double>(d); }
};
double frac(double x) { return x - std::floor(x); }
// Offset as a numerator over d; exact on the dyadic grid, rounded on the others.
std::uint64_t offNum(double off, std::uint64_t d)
{
    return static_cast<std::uint64_t>(std::llround(frac(off) * static_cast<double>(d))) % d;
}
// Shapes written in a different form from the header: triangle via a shifted fold, saws via frac, sine via sinl.
double modelShape(LfoShape s, double p, double w = 0.5)
{
    switch (s) {
    case LfoShape::Triangle: return 1.0 - 4.0 * std::fabs(frac(p + 0.25) - 0.5);
    case LfoShape::SawUp: return 2.0 * frac(p) - 1.0;
    case LfoShape::SawDown: return 1.0 - 2.0 * frac(p);
    case LfoShape::Square: return p < w ? 1.0 : -1.0;
    default: return static_cast<double>(std::sin(2.0L * static_cast<long double>(kPi) * p));
    }
}
bool nearEdge(LfoShape s, double p, double w)
{
    const bool wrap = p < 1e-9 || p > 1.0 - 1e-9;
    if (s == LfoShape::SawUp || s == LfoShape::SawDown)
        return wrap;
    return s == LfoShape::Square && (wrap || std::fabs(p - w) < 1e-9);
}
float phase0(LfoShape s) { return s == LfoShape::SawUp ? -1.0f : (s == LfoShape::Sine || s == LfoShape::Triangle ? 0.0f : 1.0f); }

// ---- Helpers ----
Lfo makeLfo(double cr, double rate, LfoShape s, double offset = 0.0, double width = 0.5)
{
    Lfo l;
    l.prepare(cr);
    l.setRateHz(rate);
    l.setShape(s);
    l.setPulseWidth(width);
    l.setPhaseOffset(offset);
    return l;
}
template <class T> bool sameBits(T a, T b) { return std::memcmp(&a, &b, sizeof(T)) == 0; }
bool sameBits(const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}
bool legal(float v) { return std::isfinite(v) && v >= -1.0f && v <= 1.0f; }
bool sane(const Lfo& l) { return l.phase() >= 0.0 && l.phase() < 1.0; }
double pos(const Lfo& l) { return static_cast<double>(l.cycle()) + l.phase(); }

struct Ev {
    std::size_t at;
    void (*fn)(Lfo&);
};
// n ticks; chunk 0 uses tick(), else process() in chunks split so that every event lands on its absolute tick.
std::vector<float> run(Lfo& l, std::size_t n, std::size_t chunk, const std::vector<Ev>& evs = {})
{
    std::vector<float> out(n);
    for (std::size_t t = 0; t < n;) {
        for (const Ev& e : evs)
            if (e.at == t)
                e.fn(l);
        std::size_t len = chunk == 0 ? 1 : std::min(chunk, n - t);
        for (const Ev& e : evs)
            if (e.at > t && e.at < t + len)
                len = e.at - t;
        if (chunk == 0)
            out[t] = l.tick();
        else
            l.process(out.data() + t, static_cast<int>(len));
        t += len;
    }
    return out;
}
// Ticks of a copy of `l` that miss the model (continuous 1e-6, Square +-1); NaN and the 2.0f sentinel miss.
std::size_t mismatches(Lfo l, const IntPhase& ip, LfoShape s, std::size_t n, double w = 0.5, bool skipEdges = false)
{
    std::size_t bad = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const double p = ip.phase(i);
        const float v = l.tick();
        if (skipEdges && nearEdge(s, p, w))
            continue;
        if (!(std::fabs(static_cast<double>(v) - modelShape(s, p, w)) <= kTol))
            ++bad;
    }
    return bad;
}
// Largest |cycle + phase - model(i)| observed after tick i = 1..n; a NaN error is never overwritten by a later
// finite one (the NaN is returned).
template <class F> double maxDrift(Lfo& l, std::size_t n, F model)
{
    double worst = 0.0;
    bool bad = false;
    for (std::size_t i = 1; i <= n; ++i) {
        l.tick();
        const double e = std::fabs(pos(l) - model(i));
        if (std::isnan(e))
            bad = true;
        else if (e > worst)
            worst = e;
    }
    return bad ? kNaN : worst;
}
} // namespace

TEST_CASE("LFO-1 API is noexcept, trivially copyable and has the permanent enum values", "[lfo][LFO-1]")
{
    STATIC_REQUIRE(noexcept(std::declval<Lfo&>().prepare(1.0)));
    STATIC_REQUIRE(noexcept(std::declval<Lfo&>().reset()));
    STATIC_REQUIRE(noexcept(std::declval<Lfo&>().retrigger()));
    STATIC_REQUIRE(noexcept(std::declval<Lfo&>().setPhase(0.0)));
    STATIC_REQUIRE(noexcept(std::declval<Lfo&>().setRateHz(1.0)));
    STATIC_REQUIRE(noexcept(std::declval<Lfo&>().setShape(LfoShape::Sine)));
    STATIC_REQUIRE(noexcept(std::declval<Lfo&>().setPulseWidth(0.5)));
    STATIC_REQUIRE(noexcept(std::declval<Lfo&>().setPhaseOffset(0.0)));
    STATIC_REQUIRE(noexcept(std::declval<Lfo&>().setSeed(std::uint64_t{0})));
    STATIC_REQUIRE(noexcept(std::declval<Lfo&>().tick()));
    STATIC_REQUIRE(noexcept(std::declval<Lfo&>().process(nullptr, 0)));
    STATIC_REQUIRE(noexcept(std::declval<const Lfo&>().value()));
    STATIC_REQUIRE(noexcept(std::declval<const Lfo&>().phase()));
    STATIC_REQUIRE(noexcept(std::declval<const Lfo&>().cycle()));
    STATIC_REQUIRE(std::is_same_v<decltype(std::declval<const Lfo&>().value()), float>);
    STATIC_REQUIRE(std::is_same_v<decltype(std::declval<const Lfo&>().phase()), double>);
    STATIC_REQUIRE(std::is_same_v<decltype(std::declval<const Lfo&>().cycle()), std::uint64_t>);
    STATIC_REQUIRE(std::is_trivially_copyable_v<Lfo>);
    STATIC_REQUIRE(std::is_same_v<std::underlying_type_t<LfoShape>, int>);
    STATIC_REQUIRE(static_cast<int>(LfoShape::Sine) == 0);
    STATIC_REQUIRE(static_cast<int>(LfoShape::Triangle) == 1);
    STATIC_REQUIRE(static_cast<int>(LfoShape::SawUp) == 2);
    STATIC_REQUIRE(static_cast<int>(LfoShape::SawDown) == 3);
    STATIC_REQUIRE(static_cast<int>(LfoShape::Square) == 4);
    STATIC_REQUIRE(static_cast<int>(LfoShape::SampleAndHold) == 5);
}

TEST_CASE("LFO-1 value() is const and equals the next tick; copies continue identically", "[lfo][LFO-1]")
{
    for (const LfoShape s : kShapes) {
        Lfo l = makeLfo(1500.0, 7.3, s, 0.2);
        l.setSeed(5);
        REQUIRE(mismatches(l, IntPhase{73, 15000, 3000}, s, 137, 0.5, true) == 0); // model first
        run(l, 137, 0);
        REQUIRE(std::fabs(l.phase() - IntPhase{73, 15000}.phase(137)) < 1e-9);
        const double ph = l.phase();
        const std::uint64_t cy = l.cycle();
        const float a = l.value(), b = l.value(), c = l.value();
        REQUIRE(sameBits(a, b));
        REQUIRE(sameBits(b, c));
        REQUIRE(sameBits(l.phase(), ph));
        REQUIRE(l.cycle() == cy);
        REQUIRE(sameBits(a, l.tick()));
        Lfo copy = l;
        REQUIRE(sameBits(run(l, 1000, 0), run(copy, 1000, 0)));
    }
}

TEST_CASE("LFO-4 Dyadic grid D is exact", "[lfo][LFO-4]")
{
    Lfo l = makeLfo(1024.0, 4.0, LfoShape::Sine);
    l.reset();
    std::size_t wrong = 0;
    for (std::uint64_t n = 1; n <= 4096; ++n) {
        l.tick();
        if (!(l.phase() == static_cast<double>(n % 256) / 256.0 && l.cycle() == n / 256))
            ++wrong;
    }
    REQUIRE(wrong == 0);
    REQUIRE(l.cycle() == 16);
}

TEST_CASE("LFO-5 Return then advance", "[lfo][LFO-5]")
{
    Lfo l = makeLfo(1024.0, 4.0, LfoShape::SawUp);
    for (int i = 0; i < 4; ++i)
        REQUIRE(l.tick() == static_cast<float>(-1.0 + 2.0 * i / 256.0));
    REQUIRE(l.phase() == 4.0 / 256.0);
}

TEST_CASE("LFO-5 Rate change keeps phase and first affects the next tick's value", "[lfo][LFO-5]")
{
    SECTION("rate change before tick 10")
    {
        Lfo l = makeLfo(1024.0, 4.0, LfoShape::SawUp);
        run(l, 10, 0);
        REQUIRE(l.phase() == 10.0 / 256.0);
        l.setRateHz(8.0);
        REQUIRE(l.phase() == 10.0 / 256.0);
        REQUIRE(l.tick() == static_cast<float>(2.0 * (10.0 / 256.0) - 1.0));
        REQUIRE(l.phase() == 12.0 / 256.0);
        REQUIRE(l.tick() == static_cast<float>(2.0 * (12.0 / 256.0) - 1.0));
    }
    SECTION("no jump on rate automation")
    {
        Lfo l = makeLfo(1500.0, 3.0, LfoShape::Sine);
        const double bound = 2.0 * kPi * (50.0 / 1500.0) + 1e-6;
        double rate = 3.0, prevPhase = 0.0;
        float prev = 0.0f;
        bool ok = true;
        for (int n = 0; n < 1000; ++n) {
            const double next = n == 100 ? 17.0 : (n == 211 ? 50.0 : (n == 523 ? 0.5 : rate));
            if (next != rate)
                l.setRateHz(rate = next);
            const float v = l.tick();
            const double d = l.phase() - prevPhase + (l.phase() < prevPhase ? 1.0 : 0.0);
            ok = ok && std::fabs(d - rate / 1500.0) < 1e-12 && (n == 0 || std::fabs(v - prev) <= bound);
            prevPhase = l.phase();
            prev = v;
        }
        REQUIRE(ok);
        REQUIRE(l.phase() != 0.0);
    }
    SECTION("zero rate resumes from the held phase")
    {
        Lfo l = makeLfo(1500.0, 3.0, LfoShape::Sine);
        run(l, 123, 0);
        const float held = l.value();
        const double heldPhase = l.phase();
        REQUIRE(std::fabs(heldPhase - 0.246) < 1e-9);
        l.setRateHz(0.0);
        bool holds = true;
        for (int i = 0; i < 500; ++i)
            holds = holds && sameBits(l.tick(), held) && sameBits(l.phase(), heldPhase);
        REQUIRE(holds);
        l.setRateHz(3.0);
        REQUIRE(maxDrift(l, 600, [](std::size_t i) { return 0.246 + 0.002 * static_cast<double>(i); }) < 1e-9);
    }
}

TEST_CASE("LFO-2 Defaults", "[lfo][LFO-2]")
{
    Lfo l;
    REQUIRE(l.phase() == 0.0);
    REQUIRE(l.cycle() == 0);
    REQUIRE(l.tick() == 0.0f);
    // Default shape is Sine: the second tick is sin(2*pi/1500) (a triangle would give 4/1500).
    REQUIRE(std::fabs(l.tick() - std::sin(2.0 * kPi / 1500.0)) < 1e-6);
    run(l, 1498, 0);
    REQUIRE(std::fabs(pos(l) - 1.0) < 1e-9);
    // Default pulse width is 0.5: a fresh Lfo set to Square is high for half of a 500-tick period (3 Hz at 1500 Hz).
    Lfo sq;
    sq.setShape(LfoShape::Square);
    sq.setRateHz(3.0);
    const auto v = run(sq, 500, 0);
    REQUIRE(std::count(v.begin(), v.end(), 1.0f) == 250);
}

TEST_CASE("LFO-2 Default rate is 1 Hz after prepare without setRateHz", "[lfo][LFO-2]")
{
    // requestedHz_ only shows after prepare() re-derives the increment; Defaults above only sees the initial one.
    Lfo l;
    l.prepare(1500.0);
    run(l, 750, 0);
    REQUIRE(std::fabs(pos(l) - 0.5) < 1e-9); // 1 Hz: half a cycle in 750 ticks (2 Hz would be 1.0)
    run(l, 750, 0);
    REQUIRE(std::fabs(pos(l) - 1.0) < 1e-9);
    Lfo m;
    m.prepare(100.0);
    run(m, 100, 0);
    REQUIRE(std::fabs(pos(m) - 1.0) < 1e-9); // 1 Hz at 100 Hz: 0.01 per tick
}

// Pins the Reserved section only. mod-lfo-sample-hold replaces or removes this test when S&H lands.
TEST_CASE("LFO-2 Reserved SampleAndHold evaluates as Sine", "[lfo][LFO-2]")
{
    for (const double cr : {1500.0, 1024.0}) {
        for (const double rate : {0.5, 3.0, 7.3, 50.0}) {
            for (const double off : {0.0, 0.25, -0.3}) {
                Lfo sh = makeLfo(cr, rate, LfoShape::SampleAndHold, off);
                sh.setSeed(5);
                Lfo sine = makeLfo(cr, rate, LfoShape::Sine, off);
                const auto a = run(sh, 3000, 0);
                const auto b = run(sine, 3000, 0);
                REQUIRE(sameBits(a, b));
                REQUIRE(std::count(b.begin(), b.end(), 0.0f) < 3000); // non-vacuity: not an all-zero output
                REQUIRE(*std::max_element(b.begin(), b.end()) > 0.5f);
            }
        }
    }
}

TEST_CASE("LFO-6 Phase-0 values per shape", "[lfo][LFO-6]")
{
    for (const LfoShape s : kContinuous) {
        Lfo l = makeLfo(1500.0, 3.0, s);
        run(l, 50, 0);
        l.reset();
        REQUIRE(l.value() == phase0(s));
        run(l, 50, 0);
        l.retrigger();
        REQUIRE(l.value() == phase0(s));
        run(l, 50, 0);
        l.setPhase(0.0);
        REQUIRE(l.value() == phase0(s));
    }
    REQUIRE(phase0(LfoShape::SawUp) == -1.0f);
    REQUIRE(phase0(LfoShape::SawDown) == 1.0f);
}

TEST_CASE("LFO-6 Shapes match the model over cycles", "[lfo][LFO-6]")
{
    for (const LfoShape s : kContinuous) {
        REQUIRE(mismatches(makeLfo(1024.0, 4.0, s), IntPhase{4, 1024}, s, 2560) == 0);
        REQUIRE(mismatches(makeLfo(1500.0, 7.3, s), IntPhase{73, 15000}, s, 2100, 0.5, true) == 0);
    }
}

TEST_CASE("LFO-6 Triangle and saw are piecewise linear; sine symmetry points", "[lfo][LFO-6]")
{
    Lfo t = makeLfo(1024.0, 4.0, LfoShape::Triangle), su = makeLfo(1024.0, 4.0, LfoShape::SawUp),
        sd = makeLfo(1024.0, 4.0, LfoShape::SawDown), si = makeLfo(1024.0, 4.0, LfoShape::Sine);
    const auto tv = run(t, 256, 0), up = run(su, 256, 0), down = run(sd, 256, 0), sv = run(si, 256, 0);
    REQUIRE(std::fabs(tv[64] - 1.0f) < kTol);
    REQUIRE(std::fabs(tv[128]) < kTol);
    REQUIRE(std::fabs(tv[192] + 1.0f) < kTol);
    std::size_t bad = 0;
    for (std::size_t i = 1; i < 255; ++i) {
        const bool kink = (i >= 63 && i <= 65) || (i >= 127 && i <= 129) || (i >= 191 && i <= 193);
        const double d2 = static_cast<double>(tv[i + 1]) - 2.0 * tv[i] + tv[i - 1];
        if (!kink && !(std::fabs(d2) < kTol))
            ++bad;
        if (i % 128 == 64 && !(std::fabs(d2) > 0.01)) // the peak and the trough are real corners
            ++bad;
    }
    for (std::size_t i = 0; i < 255; ++i) {
        if (!(std::fabs(static_cast<double>(up[i + 1]) - up[i] - 2.0 / 256.0) < kTol))
            ++bad;
        if (!(std::fabs(static_cast<double>(down[i + 1]) - down[i] + 2.0 / 256.0) < kTol))
            ++bad;
    }
    REQUIRE(bad == 0);
    const float expectSine[] = {0.0f, 1.0f, 0.0f, -1.0f};
    for (std::size_t q = 0; q < 4; ++q)
        REQUIRE(std::fabs(sv[q * 64] - expectSine[q]) < kTol);
}

TEST_CASE("LFO-7 Square: phase 0, edge, duty and width clamp", "[lfo][LFO-7]")
{
    SECTION("phase 0 and edge")
    {
        Lfo l = makeLfo(1024.0, 4.0, LfoShape::Square);
        const auto v = run(l, 256, 0);
        std::size_t wrong = 0;
        for (std::size_t i = 0; i < 256; ++i)
            wrong += v[i] == (i < 128 ? 1.0f : -1.0f) ? 0 : 1;
        REQUIRE(wrong == 0);
    }
    SECTION("duty equals pulse width")
    {
        for (const double w : {0.05, 0.1, 0.3125, 0.5, 0.75, 0.95}) {
            Lfo l = makeLfo(1024.0, 4.0, LfoShape::Square, 0.0, w);
            const auto v = run(l, 5120, 0);
            bool ok = true;
            for (std::size_t c = 0; c < 20; ++c)
                ok = ok && std::count(v.begin() + static_cast<std::ptrdiff_t>(c * 256),
                                      v.begin() + static_cast<std::ptrdiff_t>(c * 256 + 256), 1.0f) ==
                               static_cast<std::ptrdiff_t>(std::ceil(256.0 * w));
            REQUIRE(ok);
        }
        Lfo l = makeLfo(1500.0, 7.3, LfoShape::Square, 0.0, 0.3);
        const std::size_t total = 205479; // about 1000 cycles
        const auto v = run(l, total, 0);
        REQUIRE(std::fabs(static_cast<double>(std::count(v.begin(), v.end(), 1.0f)) - 0.3 * total) <= 1000.0);
        REQUIRE(mismatches(makeLfo(1500.0, 7.3, LfoShape::Square, 0.0, 0.3), IntPhase{73, 15000}, LfoShape::Square,
                           total, 0.3, true) == 0);
    }
    SECTION("width clamp")
    {
        const double widths[] = {-1, 0, 0.01, 0.05, 0.95, 0.99, 1, 7, -kInf, kInf, kNaN};
        const long counts[] = {13, 13, 13, 13, 244, 244, 244, 244, 13, 244, 128};
        for (std::size_t i = 0; i < 11; ++i) {
            Lfo l = makeLfo(1024.0, 4.0, LfoShape::Square, 0.0, widths[i]);
            const auto v = run(l, 256, 0);
            REQUIRE(std::count(v.begin(), v.end(), 1.0f) == counts[i]);
        }
    }
    SECTION("both halves are visible at maximum rate")
    {
        for (const double cr : {1378.0, 1500.0, 44100.0 / 32.0}) {
            for (const double w : {0.05, 0.95}) {
                Lfo l = makeLfo(cr, 50.0, LfoShape::Square, 0.0, w);
                bool seenPos[12] = {}, seenNeg[12] = {};
                for (std::size_t i = 0; i < static_cast<std::size_t>(11.0 * cr / 50.0); ++i) {
                    const std::uint64_t c = l.cycle();
                    (l.tick() > 0.0f ? seenPos : seenNeg)[c] = true;
                }
                bool both = true;
                for (int c = 0; c < 10; ++c)
                    both = both && seenPos[c] && seenNeg[c];
                REQUIRE(both);
            }
        }
    }
}

TEST_CASE("LFO-8 Phase offset at evaluation", "[lfo][LFO-8]")
{
    SECTION("offset shifts the waveform")
    {
        for (const double off : {0.0, 0.25, 0.5, 0.75, 0.125, -0.25, 1.25, 5.5})
            for (const LfoShape s : kShapes)
                REQUIRE(mismatches(makeLfo(1024.0, 4.0, s, off), IntPhase{4, 1024, offNum(off, 1024)}, s, 256) == 0);
    }
    SECTION("offset does not touch state")
    {
        Lfo l = makeLfo(1024.0, 4.0, LfoShape::Sine);
        run(l, 300, 0);
        const double ph = l.phase();
        const std::uint64_t cy = l.cycle();
        REQUIRE(ph == 44.0 / 256.0);
        REQUIRE(cy == 1);
        for (const double o : {0.3, 7.9, -2.2, kNaN, kInf}) {
            l.setPhaseOffset(o);
            REQUIRE(sameBits(l.phase(), ph));
            REQUIRE(l.cycle() == cy);
        }
    }
    SECTION("wrap at the top")
    {
        Lfo l = makeLfo(1024.0, 4.0, LfoShape::SawUp, 0.75);
        const auto v = run(l, 256, 0);
        std::size_t wrong = 0;
        for (std::size_t n = 0; n < 256; ++n)
            wrong += v[n] == static_cast<float>(2.0 * (static_cast<double>((n + 192) % 256) / 256.0) - 1.0) ? 0 : 1;
        REQUIRE(wrong == 0);
        REQUIRE(v[63] == static_cast<float>(2.0 * (255.0 / 256.0) - 1.0));
        REQUIRE(v[64] == -1.0f);
    }
    SECTION("offset sum rounding to 1")
    {
        for (const double k : {0.5, 0.75, 1.0, 1.5}) {
            Lfo l = makeLfo(1024.0, 4.0, LfoShape::SawUp);
            l.setPhase(1.0 - kEps53);
            l.setPhaseOffset(k * kEps53);
            REQUIRE(l.value() == -1.0f); // effective phase 0, never +1
            REQUIRE(sameBits(l.phase(), 1.0 - kEps53));
        }
    }
}

TEST_CASE("LFO-9 setPhase wrapping, extremes, value at new phase", "[lfo][LFO-9]")
{
    SECTION("wrapping")
    {
        const double in[] = {0, 0.5, 1, -0.25, 2.5, -1e-20, -0.0, 1e300, -1e300, kNaN, kInf, -kInf};
        const double want[] = {0, 0.5, 0, 0.75, 0.5, 0, 0, -1, -1, 0, 0, 0}; // -1: any value in [0, 1)
        Lfo l;
        for (std::size_t i = 0; i < 12; ++i) {
            l.setPhase(in[i]);
            REQUIRE(l.phase() >= 0.0);
            REQUIRE(l.phase() < 1.0);
            if (want[i] >= 0.0)
                REQUIRE(l.phase() == want[i]);
        }
    }
    SECTION("largest phase below 1 is kept")
    {
        Lfo l = makeLfo(1500.0, 0.0, LfoShape::Sine);
        l.setPhase(1.0 - kEps53);
        REQUIRE(sameBits(l.phase(), 1.0 - kEps53));
        REQUIRE(legal(l.tick()));
        REQUIRE(sameBits(l.phase(), 1.0 - kEps53));
    }
    SECTION("value at the new phase and cycle kept")
    {
        for (const LfoShape s : kShapes) {
            Lfo l = makeLfo(1024.0, 4.0, s);
            run(l, 300, 0);
            l.setPhase(0.9);
            l.setPhase(0.3125);
            REQUIRE(l.cycle() == 1);
            REQUIRE(std::fabs(l.tick() - modelShape(s, 0.3125)) < kTol);
            REQUIRE(std::fabs(l.tick() - modelShape(s, 0.3125 + 1.0 / 256.0)) < kTol);
        }
    }
}

TEST_CASE("LFO-2 Lifecycle: reset, prepare, retrigger, setters", "[lfo][LFO-2]")
{
    const auto configure = [](Lfo& l) {
        l.setShape(LfoShape::Square);
        l.setPulseWidth(0.25);
        l.setPhaseOffset(0.3);
        l.setRateHz(5.0);
        l.setSeed(9);
    };
    Lfo ref; // never prepared: defaults must equal prepare(1500)
    configure(ref);
    const auto expect = run(ref, 700, 0);
    REQUIRE(expect.front() == -1.0f);
    REQUIRE(std::count(expect.begin(), expect.end(), 1.0f) > 100);
    SECTION("reset keeps settings")
    {
        Lfo l;
        configure(l);
        run(l, 700, 0);
        l.reset();
        REQUIRE(sameBits(run(l, 700, 0), expect));
    }
    SECTION("prepare keeps settings and resets")
    {
        Lfo l;
        configure(l);
        run(l, 700, 0);
        l.prepare(1500.0);
        REQUIRE(l.phase() == 0.0);
        REQUIRE(l.cycle() == 0);
        REQUIRE(sameBits(run(l, 700, 0), expect));
    }
    SECTION("retrigger")
    {
        for (const LfoShape s : kShapes) {
            Lfo l = makeLfo(1024.0, 4.0, s);
            run(l, 358, 0); // cycle 1, phase 102/256
            l.retrigger();
            REQUIRE(l.phase() == 0.0);
            REQUIRE(l.cycle() == 2);
            REQUIRE(l.tick() == phase0(s));
        }
    }
    SECTION("setters keep phase and cycle")
    {
        Lfo l = makeLfo(1024.0, 4.0, LfoShape::Sine);
        run(l, 300, 0);
        l.setRateHz(9.0);
        l.setShape(LfoShape::Triangle);
        l.setPulseWidth(0.7);
        l.setPhaseOffset(0.2);
        l.setSeed(3);
        REQUIRE(l.phase() == 44.0 / 256.0);
        REQUIRE(l.cycle() == 1);
    }
    SECTION("process no-op")
    {
        Lfo a = makeLfo(1024.0, 4.0, LfoShape::SawUp);
        run(a, 50, 0);
        Lfo b = a;
        std::vector<float> buf(64, 7.0f);
        a.process(nullptr, 64);
        a.process(buf.data(), 0);
        a.process(buf.data(), -1);
        REQUIRE(sameBits(buf, std::vector<float>(64, 7.0f)));
        REQUIRE(sameBits(a.phase(), 50.0 / 256.0));
        REQUIRE(a.cycle() == 0);
        REQUIRE(sameBits(run(a, 100, 0), run(b, 100, 0)));
    }
}

TEST_CASE("LFO-3 Rate clamp and control-rate sanitising", "[lfo][LFO-3]")
{
    SECTION("clamp to the maximum on grid C")
    {
        for (const double req : {25.5, 26.0, 1e9, 1e308, kInf}) {
            Lfo l = makeLfo(100.0, req, LfoShape::Sine);
            std::size_t wrong = 0;
            for (std::uint64_t n = 1; n <= 40; ++n) {
                const float v = l.tick();
                wrong += (l.phase() == static_cast<double>(n % 4) / 4.0 && l.cycle() == n / 4 && legal(v)) ? 0 : 1;
            }
            REQUIRE(wrong == 0);
        }
    }
    SECTION("zero, negative and NaN hold")
    {
        for (const double req : {kNaN, -1.0, -1e308, -kInf, 0.0}) {
            Lfo l = makeLfo(1500.0, req, LfoShape::Sine);
            l.reset();
            l.setPhase(0.3);
            const float first = l.value();
            REQUIRE(legal(first));
            REQUIRE(first != 0.0f);
            bool holds = true;
            for (int i = 0; i < 1000; ++i)
                holds = holds && sameBits(l.tick(), first) && sameBits(l.phase(), 0.3) && l.cycle() == 0;
            REQUIRE(holds);
        }
    }
    SECTION("maximum scales with control rate")
    {
        for (const double cr : {1.0, 4.0, 100.0, 1000.0, 1500.0, 1e9}) {
            Lfo l = makeLfo(cr, 1000.0, LfoShape::Sine);
            const double perTick = std::min(50.0, 0.25 * cr) / cr;
            REQUIRE(maxDrift(l, 4000, [perTick](std::size_t n) { return static_cast<double>(n) * perTick; }) < 1e-9);
        }
    }
    SECTION("prepare re-applies the clamp")
    {
        Lfo l;
        l.setRateHz(50.0);
        l.prepare(100.0);
        REQUIRE(maxDrift(l, 8, [](std::size_t n) { return 0.25 * static_cast<double>(n); }) < 1e-9);
        l.prepare(1500.0);
        REQUIRE(maxDrift(l, 300, [](std::size_t n) { return static_cast<double>(n) * 50.0 / 1500.0; }) < 1e-9);
    }
    SECTION("invalid control rate")
    {
        for (const double cr : {kNaN, kInf, -kInf, 0.0, 0.5, -3.0, 1e9 * 1.0001, 1e308}) {
            Lfo l;
            l.prepare(cr);
            l.setRateHz(3.0);
            REQUIRE(maxDrift(l, 3000, [](std::size_t n) { return static_cast<double>(n) * 3.0 / 1500.0; }) < 1e-9);
        }
        Lfo lo;
        lo.prepare(1.0);
        lo.setRateHz(3.0);
        REQUIRE(maxDrift(lo, 100, [](std::size_t n) { return 0.25 * static_cast<double>(n); }) < 1e-9);
        Lfo hi;
        hi.prepare(1e9);
        hi.setRateHz(3.0);
        REQUIRE(maxDrift(hi, 100, [](std::size_t n) { return static_cast<double>(n) * 3.0 / 1e9; }) < 1e-9);
    }
}

namespace {
const std::vector<Ev> kEvents = {{777, [](Lfo& l) { l.retrigger(); }},
                                 {1234, [](Lfo& l) { l.setRateHz(11.0); }},
                                 {2500, [](Lfo& l) { l.setRateHz(2.5); }},
                                 {3000, [](Lfo& l) { l.setPhase(0.6); }}};
}

TEST_CASE("LFO-12 Block-size independence", "[lfo][LFO-12]")
{
    for (const double cr : {1500.0, 44100.0 / 32.0, 1024.0}) {
        for (const LfoShape s : kShapes) {
            if (cr == 1500.0) { // one run against the model so equally wrong outputs cannot pass
                REQUIRE(mismatches(makeLfo(cr, 7.3, s, 0.37, 0.2), IntPhase{73, 15000, 5550}, s, 5000, 0.2, true) == 0);
            }
            for (const bool withEvents : {false, true}) {
                const std::vector<Ev> none;
                const std::vector<Ev>& evs = withEvents ? kEvents : none;
                Lfo ref = makeLfo(cr, 7.3, s, 0.37, 0.2);
                const auto expect = run(ref, 5000, 0, evs);
                for (const std::size_t chunk : {1, 7, 64, 512}) {
                    Lfo l = makeLfo(cr, 7.3, s, 0.37, 0.2);
                    REQUIRE(sameBits(run(l, 5000, chunk, evs), expect));
                    REQUIRE(sameBits(l.phase(), ref.phase()));
                    REQUIRE(l.cycle() == ref.cycle());
                }
            }
        }
    }
    SECTION("process equals repeated tick")
    {
        Lfo a = makeLfo(1500.0, 7.3, LfoShape::Triangle, 0.37);
        run(a, 321, 0);
        Lfo b = a;
        std::vector<float> buf(1000);
        a.process(buf.data(), 1000);
        REQUIRE(sameBits(buf, run(b, 1000, 0)));
        REQUIRE(sameBits(a.phase(), b.phase()));
        REQUIRE(a.cycle() == b.cycle());
    }
}

namespace {
enum class K { Rate, Prepare, Offset, Width, Phase, Shape, Seed };
struct Bad {
    K k;
    double v;
    std::uint64_t u;
};
std::vector<Bad> badInputs()
{
    std::vector<Bad> b;
    const auto add = [&b](K k, std::initializer_list<double> vs) {
        for (const double v : vs)
            b.push_back({k, v, 0});
    };
    add(K::Rate, {kNaN, kInf, -kInf, -1, 0, 1e308, std::numeric_limits<double>::denorm_min(), 1e9});
    add(K::Prepare, {kNaN, kInf, -kInf, 0, 0.5, 1, 1e9, 1e9 * 1.001, 1e308, -1});
    add(K::Offset, {kNaN, kInf, -kInf, -1e308, 1e308, -3.7, 2.2});
    add(K::Width, {kNaN, kInf, -kInf, -1, 0, 1, 1e308});
    add(K::Phase, {kNaN, kInf, -kInf, -1e308, 1e308, -1e-20});
    add(K::Shape, {99, -1});
    for (const std::uint64_t s : {std::uint64_t{0}, std::uint64_t{1}, ~std::uint64_t{0}, std::uint64_t{1} << 63})
        b.push_back({K::Seed, 0, s});
    return b;
}
void apply(Lfo& l, const Bad& b)
{
    switch (b.k) {
    case K::Rate: l.setRateHz(b.v); break;
    case K::Prepare: l.prepare(b.v); break;
    case K::Offset: l.setPhaseOffset(b.v); break;
    case K::Width: l.setPulseWidth(b.v); break;
    case K::Phase: l.setPhase(b.v); break;
    case K::Shape: l.setShape(static_cast<LfoShape>(static_cast<int>(b.v))); break;
    case K::Seed: l.setSeed(b.u); break;
    }
}
// Apply the inputs, then value(), 2000 ticks and a 2000-sample process(): all legal, phase in [0, 1) throughout.
bool survives(Lfo l, const std::vector<Bad>& bads)
{
    bool good = true;
    for (const Bad& b : bads) {
        apply(l, b);
        good = good && sane(l);
    }
    good = good && legal(l.value());
    for (int i = 0; i < 2000; ++i)
        good = good && legal(l.tick()) && sane(l);
    std::vector<float> buf(2000);
    l.process(buf.data(), 2000);
    for (const float f : buf)
        good = good && legal(f);
    return good && sane(l);
}
} // namespace

TEST_CASE("LFO-13 Robustness input matrix", "[lfo][LFO-13]")
{
    const std::vector<Bad> all = badInputs();
    // 8 rate + 10 prepare + 7 offset + 7 width + 6 phase + 2 shape + 4 seed, as listed in badInputs().
    REQUIRE(all.size() == 8 + 10 + 7 + 7 + 6 + 2 + 4);
    // Shapes 0..4 are the implemented ones; SampleAndHold (5) is left out because it evaluates as Sine in this change
    // (reserved; its robustness is added with mod-lfo-sample-hold). 99 and -1 are unknown shapes.
    for (const int shape : {0, 1, 2, 3, 4, 99, -1}) {
        Lfo base;
        base.setShape(static_cast<LfoShape>(shape));
        REQUIRE(survives(base, {})); // non-vacuity: the sweep checks real outputs
        std::size_t failed = 0;
        for (const Bad& b : all)
            failed += survives(base, {b}) ? 0 : 1;
        REQUIRE(failed == 0);
        REQUIRE(survives(base, all));
    }
}

TEST_CASE("LFO-13 Unknown shape acts as sine; sanitised values equal neutral ones", "[lfo][LFO-13]")
{
    SECTION("unknown shape")
    {
        for (const int shape : {99, -1}) {
            Lfo sine = makeLfo(1500.0, 7.0, LfoShape::Sine, 0.3);
            REQUIRE(mismatches(sine, IntPhase{7, 1500, 450}, LfoShape::Sine, 5000) == 0); // model first
            Lfo odd = sine;
            odd.setShape(static_cast<LfoShape>(shape));
            REQUIRE(sameBits(run(odd, 5000, 0), run(sine, 5000, 0)));
        }
    }
    SECTION("non-finite inputs act as the neutral value")
    {
        Lfo a = makeLfo(1500.0, 7.3, LfoShape::Square), b = a;
        a.setPhaseOffset(kNaN);
        b.setPhaseOffset(0.0);
        const auto va = run(a, 1000, 0);
        REQUIRE(va.front() == 1.0f);
        REQUIRE(sameBits(va, run(b, 1000, 0)));
        a.setPhase(kInf);
        b.setPhase(0.0);
        REQUIRE(sameBits(run(a, 1000, 0), run(b, 1000, 0)));
        Lfo w = makeLfo(1500.0, 7.3, LfoShape::Square, 0.0, kNaN), n = makeLfo(1500.0, 7.3, LfoShape::Square, 0.0, 0.5);
        const auto vw = run(w, 1000, 0);
        REQUIRE(std::count(vw.begin(), vw.end(), -1.0f) > 100);
        REQUIRE(sameBits(vw, run(n, 1000, 0)));
    }
}

TEST_CASE("LFO-4 Drift: 3 Hz at 1500 Hz over 1e7 ticks", "[lfo][LFO-4]")
{
    // 3 Hz at 1500 Hz is exactly 500 ticks per cycle, but inc = 1/500 is not representable in double.
    Lfo l = makeLfo(1500.0, 3.0, LfoShape::SawUp);
    l.reset();
    constexpr std::uint64_t kTicks = 10000000, kStep = 1000;
    std::vector<float> buf(kStep);
    double worst = 0.0;
    bool inRange = true;
    for (std::uint64_t n = kStep; n <= kTicks; n += kStep) {
        l.process(buf.data(), static_cast<int>(kStep));
        const std::uint64_t num = n * 3; // integer model of n * 3 / 1500
        const double model = static_cast<double>(num / 1500) + static_cast<double>(num % 1500) / 1500.0;
        const double e = std::fabs(pos(l) - model);
        worst = std::isnan(e) || e > worst ? e : worst;
        inRange = inRange && sane(l);
    }
    REQUIRE(worst <= 1e-9);
    REQUIRE(inRange);
    // The exact wrap tick is not asserted: rounding may move it by one tick.
    if (l.cycle() == 20000)
        REQUIRE(l.phase() < 1e-9);
    else {
        REQUIRE(l.cycle() == 19999);
        REQUIRE(l.phase() > 1.0 - 1e-9);
    }
}

TEST_CASE("LFO-4 Other rates and control rates", "[lfo][LFO-4]")
{
    for (const double cr : {1500.0, 1378.125, 3000.0}) {
        for (const double r : {0.1, 1.0, 7.3, 20.0, 50.0}) {
            Lfo l = makeLfo(cr, r, LfoShape::SawUp);
            l.reset();
            // Each cycle takes floor(cr/r) or ceil(cr/r) ticks. When cr/r is an integer (floor == ceil) the inexact
            // increment may move a wrap by one tick (the spec's own rounding note for LFO-4), so one tick of slack.
            const double lo = std::floor(cr / r) - (std::floor(cr / r) == std::ceil(cr / r) ? 1.0 : 0.0);
            const double hi = std::ceil(cr / r) + (std::floor(cr / r) == std::ceil(cr / r) ? 1.0 : 0.0);
            double worst = 0.0, worstGap = 0.0;
            std::size_t badGaps = 0, wraps = 0, lastWrap = 0;
            std::uint64_t seen = 0;
            for (std::size_t n = 1; n <= 1000000; ++n) {
                l.tick();
                if (l.cycle() != seen) {
                    seen = l.cycle();
                    const double gap = static_cast<double>(n - lastWrap);
                    badGaps += gap >= lo && gap <= hi ? 0 : 1;
                    worstGap = std::max(worstGap, gap);
                    lastWrap = n;
                    ++wraps;
                }
                if (n % 1000 == 0) {
                    const double e = std::fabs(pos(l) - static_cast<double>(n) * r / cr);
                    worst = std::isnan(e) || e > worst ? e : worst;
                }
            }
            INFO("cr " << cr << " rate " << r << " worst drift " << worst << " longest cycle " << worstGap);
            REQUIRE(worst <= 1e-9);
            REQUIRE(badGaps == 0);
            REQUIRE(wraps >= static_cast<std::size_t>(0.99 * 1e6 * r / cr)); // non-vacuity: the cycles were counted
        }
    }
}

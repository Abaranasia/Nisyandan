#include <nisyandan/FilterEngine.h>
#include <nisyandan/Lfo.h>
#include <nisyandan/ParamSmoother.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

using namespace nisyandan;

namespace {
constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr float kInf = std::numeric_limits<float>::infinity();
constexpr double kRates[] = {44100.0, 48000.0, 96000.0};
constexpr SvfMode kModes[] = {SvfMode::LowPass, SvfMode::HighPass, SvfMode::BandPass,
                              SvfMode::Notch,   SvfMode::Peak,     SvfMode::Allpass};
constexpr double kFs = 48000.0;

const FilterParams kA{2500.0f, 0.7f, SvfMode::Notch};
const FilterParams kB{300.0f, 0.4f, SvfMode::HighPass};

// Integer LCG mapped to [-0.5, 0.5]. Fixed seed, no wall-clock.
std::vector<float> noise(std::size_t n, std::uint32_t seed)
{
    std::vector<float> v(n);
    std::uint32_t s = seed;
    for (float& x : v) {
        s = s * 1664525u + 1013904223u;
        x = static_cast<float>(s >> 8) / 16777216.0f - 0.5f;
    }
    return v;
}

bool bitEqual(const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}

bool allFinite(const std::vector<float>& v)
{
    return std::all_of(v.begin(), v.end(), [](float s) { return std::isfinite(s); });
}

std::vector<float> slice(const std::vector<float>& v, std::size_t from, std::size_t to)
{
    return std::vector<float>(v.begin() + static_cast<std::ptrdiff_t>(from), v.begin() + static_cast<std::ptrdiff_t>(to));
}

// The reference of the spec: an SvfFilter with constant coefficients for the same parameters.
std::vector<float> reference(const FilterParams& p, std::vector<float> x, double fs = kFs)
{
    SvfFilter f;
    f.setCoeffs(makeSvfCoeffs(p.cutoffHz, p.resonance, p.mode, fs));
    float* ch[1] = {x.data()};
    f.process(ch, 1, static_cast<int>(x.size()));
    return x;
}

std::vector<float> run(FilterEngine& e, std::vector<float> x)
{
    float* ch[1] = {x.data()};
    e.process(ch, 1, static_cast<int>(x.size()));
    return x;
}

FilterEngine engineWith(const FilterParams& p, double fs = kFs)
{
    FilterEngine e;
    e.prepare(fs);
    e.setParams(p);
    return e;
}

// Parameters set before the sample `at` is processed.
struct Event {
    std::size_t at;
    FilterParams p;
};

// Runs l (and r when given) in blocks of `block` samples, splitting at events so every block size sees each change
// before the same absolute sample. Events must be sorted.
void play(FilterEngine& e, std::vector<float>& l, std::vector<float>* r, const std::vector<Event>& ev, std::size_t block)
{
    std::size_t pos = 0, i = 0;
    while (pos < l.size()) {
        for (; i < ev.size() && ev[i].at <= pos; ++i) e.setParams(ev[i].p);
        const std::size_t stop = i < ev.size() ? std::min(ev[i].at, l.size()) : l.size();
        const std::size_t n = std::min(block, stop - pos);
        float* ch[2] = {l.data() + pos, r != nullptr ? r->data() + pos : nullptr};
        e.process(ch, r != nullptr ? 2 : 1, static_cast<int>(n));
        pos += n;
    }
}

std::vector<float> played(double fs, const std::vector<Event>& ev, std::vector<float> x, std::size_t block = 512)
{
    FilterEngine e;
    e.prepare(fs);
    play(e, x, nullptr, ev, block);
    return x;
}
} // namespace

// ================= FE-2 Snap on first block =================

TEST_CASE("The first block uses the current parameters immediately", "[engine][FE-2]")
{
    const std::vector<float> in = noise(2048, 1u);
    for (double fs : kRates)
        for (SvfMode mode : kModes) {
            const FilterParams p{2500.0f, 0.7f, mode};
            FilterEngine e = engineWith(p, fs);
            CAPTURE(fs, static_cast<int>(mode));
            CHECK(bitEqual(run(e, in), reference(p, in, fs)));
        }
}

TEST_CASE("A new engine runs the default parameters at the fallback rate", "[engine][FE-2]")
{
    const std::vector<float> in = noise(512, 2u);
    FilterEngine fresh;
    CHECK(bitEqual(run(fresh, in), reference(FilterParams{}, in, kSvfFallbackSampleRate)));
    for (double bad : {0.0, -44100.0, static_cast<double>(kNaN), static_cast<double>(kInf)}) {
        FilterEngine e = engineWith(kA, bad);
        CAPTURE(bad);
        CHECK(bitEqual(run(e, in), reference(kA, in, kSvfFallbackSampleRate)));
    }
}

TEST_CASE("reset and prepare clear the history, the control timing and any glide", "[engine][FE-2]")
{
    const std::vector<float> in = noise(1024, 3u);
    for (bool viaPrepare : {false, true}) {
        FilterEngine used = engineWith(kA);
        run(used, noise(1000, 4u)); // ends mid-cell
        used.setParams(kB);
        run(used, noise(40, 5u)); // ends mid-glide
        if (viaPrepare) used.prepare(kFs);
        else used.reset();
        CAPTURE(viaPrepare);
        CHECK(bitEqual(run(used, in), reference(kB, in)));

        // Control timing: after a reset, a change lands on the same samples as on a fresh engine.
        used.reset();
        used.setParams(kA);
        std::vector<float> got = in, want = in;
        FilterEngine fresh = engineWith(kA);
        play(used, got, nullptr, {{48, kB}}, 512);
        play(fresh, want, nullptr, {{48, kB}}, 512);
        CHECK(bitEqual(got, want));
    }
}

// ================= FE-3 Fixed 32-sample grid =================

TEST_CASE("A parameter change takes effect at the next 32-sample cell", "[engine][FE-3]")
{
    const std::vector<float> in = noise(256, 6u);
    const std::vector<float> y = played(kFs, {{0, kA}, {40, kB}}, in);
    const std::vector<float> unchanged = reference(kA, in);
    CHECK(bitEqual(slice(y, 0, 64), slice(unchanged, 0, 64)));
    CHECK_FALSE(bitEqual(slice(y, 64, 96), slice(unchanged, 64, 96)));
}

TEST_CASE("Output does not depend on the block size or channel count", "[engine][FE-3]")
{
    const std::vector<float> n0 = noise(8192, 7u), n1 = noise(8192, 8u);
    const std::vector<Event> changing = {{0, kA}, {1024, kB}, {1056, {8000.0f, 0.9f, SvfMode::Peak}},
                                         {4096, {60.0f, 0.1f, SvfMode::BandPass}}};
    for (double fs : kRates)
        for (const std::vector<Event>& ev : {std::vector<Event>{{0, kA}}, changing}) {
            FilterEngine whole;
            whole.prepare(fs);
            std::vector<float> l0 = n0, r0 = n1;
            play(whole, l0, &r0, ev, n0.size());
            REQUIRE_FALSE(bitEqual(l0, n0));
            CHECK(bitEqual(l0, played(fs, ev, n0))); // mono equals the left channel of stereo
            for (std::size_t block : {std::size_t{1}, std::size_t{7}, std::size_t{512}, std::size_t{4096}}) {
                FilterEngine e;
                e.prepare(fs);
                std::vector<float> l = n0, r = n1;
                play(e, l, &r, ev, block);
                CAPTURE(fs, ev.size(), block);
                CHECK(bitEqual(l, l0));
                CHECK(bitEqual(r, r0));
            }
        }
}

// ================= FE-1 Channels and hostile arguments =================

TEST_CASE("Empty and null arguments are a no-op that does not start the engine", "[engine][FE-1]")
{
    const std::vector<float> in = noise(256, 9u);
    std::vector<float> junk = in;
    float* ch[1] = {junk.data()};
    FilterEngine e = engineWith(kA);
    e.process(ch, 1, 0);
    e.process(ch, 1, -1);
    e.process(ch, 0, 256);
    e.process(ch, -2, 256);
    e.process(nullptr, 2, 256);
    CHECK(bitEqual(junk, in));
    e.setParams(kB); // still before the first cell, so this snaps
    CHECK(bitEqual(run(e, in), reference(kB, in)));
}

TEST_CASE("Null channels are skipped and channels above the second are untouched", "[engine][FE-1]")
{
    const std::vector<float> in = noise(256, 10u);
    std::vector<float> a = in, b = in, third = in, only = in;
    float* three[3] = {a.data(), b.data(), third.data()};
    FilterEngine e = engineWith(kA);
    e.process(three, 3, 256);
    CHECK(bitEqual(a, reference(kA, in)));
    CHECK(bitEqual(b, a));
    CHECK(bitEqual(third, in));
    FilterEngine g = engineWith(kA);
    float* rightOnly[2] = {nullptr, only.data()};
    g.process(rightOnly, 2, 256);
    CHECK(bitEqual(only, a));
}

TEST_CASE("Hostile samples and parameters give finite output", "[engine][FE-1]")
{
    const float bad[] = {kNaN, kInf, -kInf, 1.0e30f, -1.0e30f, 0.0f, -5.0f};
    std::vector<float> dirty = noise(8192, 11u);
    for (std::size_t i = 0; i < dirty.size(); i += 97) dirty[i] = bad[i % 5];
    for (double fs : kRates) {
        for (int channels : {1, 2}) {
            FilterEngine e = engineWith(kA, fs);
            for (std::size_t i = 0; i < 49; ++i) {
                e.setParams({bad[i % 7], bad[(i / 7) % 7], static_cast<SvfMode>(static_cast<int>(i % 9) - 1)});
                std::vector<float> l = dirty, r = dirty;
                float* ch[2] = {l.data(), r.data()};
                const std::size_t done = i % 8 == 0 ? 8192 : 100;
                e.process(ch, channels, 0);
                e.process(ch, channels, 1);
                e.process(ch, channels, static_cast<int>(done));
                CAPTURE(fs, channels, i);
                REQUIRE(allFinite(slice(l, 0, done)));
                if (channels == 2) REQUIRE(allFinite(slice(r, 0, done)));
            }
        }
    }
}

TEST_CASE("A non-finite parameter field keeps its last valid value", "[engine][FE-1]")
{
    const std::vector<float> in = noise(512, 12u);
    FilterEngine e = engineWith(kA);
    e.setParams({kNaN, kInf, kA.mode});
    CHECK(bitEqual(run(e, in), reference(kA, in)));
    FilterEngine g = engineWith(kA);
    g.setParams({-kInf, 0.2f, SvfMode::LowPass}); // the valid fields still apply
    CHECK(bitEqual(run(g, in), reference({kA.cutoffHz, 0.2f, SvfMode::LowPass}, in)));
}

// ================= FE-3 Smoothed control =================

TEST_CASE("Cutoff glides in octaves, monotonically, and lands exactly", "[engine][FE-3]")
{
    for (double fs : kRates) {
        FilterEngine up = engineWith({100.0f, 0.2f, SvfMode::LowPass}, fs);
        FilterEngine down = engineWith({6400.0f, 0.2f, SvfMode::LowPass}, fs);
        const std::vector<float> cell = noise(FilterEngine::kCellSamples, 13u);
        run(up, cell);
        run(down, cell);
        up.setParams({6400.0f, 0.2f, SvfMode::LowPass});
        down.setParams({100.0f, 0.2f, SvfMode::LowPass});
        const int cells = static_cast<int>(0.5 * fs) / FilterEngine::kCellSamples;
        const int early = static_cast<int>(0.020 * fs) / FilterEngine::kCellSamples; // two time constants
        double lastUp = 100.0, lastDown = 6400.0;
        for (int i = 0; i < cells; ++i) {
            run(up, cell);
            run(down, cell);
            const double u = static_cast<double>(up.effectiveCutoffHz());
            const double d = static_cast<double>(down.effectiveCutoffHz());
            CAPTURE(fs, i, u, d);
            REQUIRE(std::fabs(std::log2(u) + std::log2(d) - (std::log2(100.0) + std::log2(6400.0))) <= 1.0e-5);
            REQUIRE(u >= lastUp * (1.0 - 1.0e-6));
            REQUIRE(d <= lastDown * (1.0 + 1.0e-6));
            if (i <= early) REQUIRE((u > 100.0 && u < 6400.0));
            lastUp = u;
            lastDown = d;
        }
        CHECK(up.effectiveCutoffHz() == 6400.0f);
        CHECK(down.effectiveCutoffHz() == 100.0f);
    }
}

TEST_CASE("The effective cutoff is the clamped value in use", "[engine][FE-3]")
{
    FilterEngine e = engineWith({30000.0f, 0.2f, SvfMode::LowPass});
    CHECK(e.effectiveCutoffHz() == static_cast<float>(kSvfMaxCutoffRatio * kFs)); // before the first cell
    run(e, noise(64, 14u));
    CHECK(e.effectiveCutoffHz() == static_cast<float>(kSvfMaxCutoffRatio * kFs));
    e.setParams({1.0f, 0.2f, SvfMode::LowPass});
    e.reset();
    CHECK(e.effectiveCutoffHz() == static_cast<float>(kSvfMinCutoffHz));
}

// Oracle for the smoothing law: a one-pole at the cell rate with a 10 ms time constant, linear in clamped resonance.
TEST_CASE("Resonance glides linearly over its clamped range", "[engine][FE-3]")
{
    const std::vector<float> in = noise(32 * 600, 15u);
    for (float target : {0.9f, 5.0f}) {
        ParamSmoother res;
        res.prepare(kFs / 32.0, 0.010);
        res.snapTo(0.1f);
        SvfFilter f;
        f.setCoeffs(makeSvfCoeffs(1000.0, 0.1f, SvfMode::BandPass, kFs));
        std::vector<float> want = in;
        for (std::size_t pos = 0; pos < want.size(); pos += 32) {
            if (pos >= 64) {
                res.setTarget(std::min(target, 1.0f));
                f.setTarget(makeSvfCoeffs(1000.0, res.next(), SvfMode::BandPass, kFs), 32);
            }
            float* ch[1] = {want.data() + pos};
            f.process(ch, 1, 32);
        }
        CAPTURE(target);
        CHECK(bitEqual(played(kFs, {{0, {1000.0f, 0.1f, SvfMode::BandPass}}, {64, {1000.0f, target, SvfMode::BandPass}}}, in),
                       want));
    }
}

TEST_CASE("The response settles on the reference within 500 ms", "[engine][FE-3]")
{
    const FilterParams from{1000.0f, 0.2f, SvfMode::LowPass}, to{3000.0f, 0.8f, SvfMode::LowPass};
    for (double fs : kRates) {
        const std::size_t change = 4096, settled = change + static_cast<std::size_t>(0.5 * fs);
        const std::vector<float> in = noise(settled + 8192, 16u);
        const std::vector<float> y = played(fs, {{0, from}, {change, to}}, in);
        const std::vector<float> ref = reference(to, in, fs);
        float peak = 1.0f, worst = 0.0f;
        for (std::size_t i = settled; i < in.size(); ++i) {
            peak = std::max(peak, std::fabs(ref[i]));
            worst = std::max(worst, std::fabs(y[i] - ref[i]));
        }
        CAPTURE(fs, worst, peak);
        CHECK(worst <= 1.0e-5f * peak);
    }
}

TEST_CASE("Random automation stays finite and bounded", "[engine][FE-1][FE-3]")
{
    const std::vector<float> knobs = noise(3 * 2000, 17u), in = noise(64 * 2000, 18u);
    for (double fs : kRates) {
        FilterEngine e;
        e.prepare(fs);
        std::vector<float> y = in;
        for (std::size_t i = 0; i < 2000; ++i) {
            const float u = knobs[3 * i] + 0.5f, r = knobs[3 * i + 1] + 0.5f, m = knobs[3 * i + 2] + 0.5f;
            e.setParams({20.0f * std::pow(1000.0f, u), r, kModes[static_cast<int>(m * 5.99f)]});
            float* ch[1] = {y.data() + 64 * i};
            e.process(ch, 1, 64);
        }
        CAPTURE(fs);
        CHECK(std::all_of(y.begin(), y.end(), [](float v) { return std::isfinite(v) && std::fabs(v) < 100.0f; }));
    }
}

// ================= FE-4 Mode change ramp =================

namespace {
FilterParams mode(SvfMode m, float cutoffHz = 1000.0f) { return {cutoffHz, 0.4f, m}; }

struct Fade {
    double fs;
    std::size_t cells; // about 5 ms: 5.1, 5.3 and 5.0 ms
};
constexpr Fade kFades[] = {{44100.0, 7}, {48000.0, 8}, {96000.0, 15}};

// Worst |y - blend| over [from, to), where the blend moves linearly from a to b over `length` samples from `from`.
float blendError(const std::vector<float>& y, const std::vector<float>& a, const std::vector<float>& b, std::size_t from,
                 std::size_t to, std::size_t length)
{
    float worst = 0.0f;
    for (std::size_t i = from; i < to; ++i) {
        const float t = std::min(1.0f, static_cast<float>(i - from + 1) / static_cast<float>(length));
        worst = std::max(worst, std::fabs(y[i] - ((1.0f - t) * a[i] + t * b[i])));
    }
    return worst;
}

float maxStep(const std::vector<float>& y, std::size_t from, std::size_t to)
{
    float worst = 0.0f;
    for (std::size_t i = from; i < to; ++i) worst = std::max(worst, std::fabs(y[i] - y[i - 1]));
    return worst;
}

std::vector<float> sine1k(std::size_t n)
{
    std::vector<float> v(n);
    for (std::size_t i = 0; i < n; ++i)
        v[i] = static_cast<float>(0.5 * std::sin(2.0 * 3.14159265358979323846 * 1000.0 / kFs * static_cast<double>(i)));
    return v;
}
} // namespace

TEST_CASE("A mode change blends linearly from the old mode to the new one", "[engine][FE-4]")
{
    const std::vector<float> in = noise(4096, 19u);
    for (const Fade& fade : kFades)
        for (SvfMode to : kModes) {
            const std::size_t change = 32 * 40, length = 32 * fade.cells;
            const std::vector<float> y = played(fade.fs, {{0, mode(SvfMode::HighPass)}, {change, mode(to)}}, in);
            const std::vector<float> a = reference(mode(SvfMode::HighPass), in, fade.fs);
            const std::vector<float> b = reference(mode(to), in, fade.fs);
            CAPTURE(fade.fs, static_cast<int>(to));
            CHECK(bitEqual(slice(y, 0, change), slice(a, 0, change)));
            CHECK(blendError(y, a, b, change, in.size(), length) <= 1.0e-5f);
            CHECK(bitEqual(slice(y, change + length, in.size()), slice(b, change + length, in.size())));
        }
}

TEST_CASE("A change requested during a fade waits for it, and the last one wins", "[engine][FE-4]")
{
    const std::vector<float> in = noise(2048, 20u);
    const std::size_t change = 320, length = 32 * 8;
    const std::vector<float> y = played(kFs, {{0, mode(SvfMode::LowPass)}, {change, mode(SvfMode::HighPass)},
                                              {change + 32, mode(SvfMode::Peak)}, {change + 64, mode(SvfMode::Notch)}}, in);
    const std::vector<float> lp = reference(mode(SvfMode::LowPass), in), hp = reference(mode(SvfMode::HighPass), in),
                             notch = reference(mode(SvfMode::Notch), in);
    CHECK(blendError(y, lp, hp, change, change + length, length) <= 1.0e-5f);
    CHECK(blendError(y, hp, notch, change + length, in.size(), length) <= 1.0e-5f);
}

TEST_CASE("A mode change is click-free next to an instant switch", "[engine][FE-4]")
{
    const std::size_t change = 9600; // grid aligned, where LP and HP outputs are in opposition
    const std::vector<float> in = sine1k(change + 2048);
    const FilterParams lp{1000.0f, 0.0886f, SvfMode::LowPass}, hp{1000.0f, 0.0886f, SvfMode::HighPass};
    const std::vector<float> y = played(kFs, {{0, lp}, {change, hp}}, in);
    SvfFilter instant;
    instant.setCoeffs(makeSvfCoeffs(1000.0, lp.resonance, SvfMode::LowPass, kFs));
    std::vector<float> snapped = in;
    float* head[1] = {snapped.data()};
    instant.process(head, 1, static_cast<int>(change));
    instant.setCoeffs(makeSvfCoeffs(1000.0, hp.resonance, SvfMode::HighPass, kFs));
    float* tail[1] = {snapped.data() + change};
    instant.process(tail, 1, static_cast<int>(in.size() - change));
    const float ramped = maxStep(y, change, in.size()), hard = maxStep(snapped, change, in.size());
    CAPTURE(ramped, hard);
    CHECK(ramped <= 0.15f);
    CHECK(ramped <= 0.5f * hard);
}

TEST_CASE("Cutoff keeps moving during a mode change", "[engine][FE-4]")
{
    const std::size_t change = 9600, length = 32 * 8;
    const std::vector<float> in = sine1k(change + 4096);
    const Event start{0, mode(SvfMode::LowPass)}, toHigh{change, mode(SvfMode::HighPass)},
        move{change + 32, mode(SvfMode::HighPass, 4000.0f)};
    const std::vector<float> still = played(kFs, {start, toHigh}, in);
    const std::vector<float> moving = played(kFs, {start, toHigh, move}, in);
    CHECK_FALSE(bitEqual(slice(still, change + 32, change + 128), slice(moving, change + 32, change + 128)));
    CHECK(maxStep(moving, change, in.size()) <= 0.15f); // no jump at the end of the fade
    // Once the fade ends, the engine equals one that was in the target mode throughout: nothing was frozen.
    const std::vector<float> throughout = played(kFs, {{0, mode(SvfMode::HighPass)}, move}, in);
    CHECK(bitEqual(slice(moving, change + length, in.size()), slice(throughout, change + length, in.size())));
}

TEST_CASE("Rapid mode switching stays finite and settles on the last mode", "[engine][FE-4]")
{
    const std::vector<float> in = noise(32 * 400, 21u);
    std::vector<Event> ev;
    for (std::size_t i = 0; i < 300; ++i) ev.push_back({32 * i, mode(kModes[(i * 5 + i / 7) % 6])});
    ev.push_back({32 * 300, mode(SvfMode::Peak)});
    const std::vector<float> y = played(kFs, ev, in);
    CHECK(allFinite(y));
    const std::size_t settled = 32 * (300 + 2 * 8);
    CHECK(bitEqual(slice(y, settled, in.size()), slice(reference(mode(SvfMode::Peak), in), settled, in.size())));
}

TEST_CASE("reset during a fade applies the new mode at once", "[engine][FE-2][FE-4]")
{
    const std::vector<float> in = noise(512, 22u);
    FilterEngine e = engineWith(mode(SvfMode::LowPass));
    run(e, noise(64, 23u));
    e.setParams(mode(SvfMode::HighPass));
    run(e, noise(64, 24u));
    e.setParams(mode(SvfMode::Notch));
    e.reset();
    CHECK(bitEqual(run(e, in), reference(mode(SvfMode::Notch), in)));
}

// ================= Modulation: FE-2, FE-3, FM-1 to FM-5 =================

namespace {
constexpr LfoShape kShapes[] = {LfoShape::Sine,    LfoShape::Triangle, LfoShape::SawUp,
                                LfoShape::SawDown, LfoShape::Square,   LfoShape::SampleAndHold};

ModulationParams modulation(const LfoParams& a, const LfoParams& b = {})
{
    ModulationParams m;
    m.lfo[0] = a;
    m.lfo[1] = b;
    return m;
}

// A square wave slow enough to stay at +1 for the whole test: the offsets are the depths.
LfoParams held(float cutoffDepth, float resonanceDepth)
{
    return {0.01f, cutoffDepth, resonanceDepth, LfoShape::Square};
}

// Base and modulation set before the sample `at` is processed.
struct ModEvent {
    std::size_t at;
    FilterParams p;
    ModulationParams m;
};

std::vector<float> playModulated(FilterEngine& e, const std::vector<ModEvent>& ev, std::vector<float> x,
                                 std::size_t block = 512)
{
    std::size_t pos = 0, i = 0;
    while (pos < x.size()) {
        for (; i < ev.size() && ev[i].at <= pos; ++i) {
            e.setParams(ev[i].p);
            e.setModulation(ev[i].m);
        }
        const std::size_t stop = i < ev.size() ? std::min(ev[i].at, x.size()) : x.size();
        const std::size_t n = std::min(block, stop - pos);
        float* ch[1] = {x.data() + pos};
        e.process(ch, 1, static_cast<int>(n));
        pos += n;
    }
    return x;
}

std::vector<float> playedModulated(double fs, const std::vector<ModEvent>& ev, std::vector<float> x,
                                   std::size_t block = 512)
{
    FilterEngine e;
    e.prepare(fs);
    return playModulated(e, ev, std::move(x), block);
}

// The reference of the spec for constant settings: an SvfFilter driven once per cell by two independent LFOs.
// `instant` switches the coefficients at each cell instead of ramping them.
std::vector<float> oracle(const FilterParams& base, const ModulationParams& m, std::vector<float> x, double fs,
                          bool instant = false)
{
    Lfo lfo[2];
    for (int i = 0; i < 2; ++i) {
        lfo[i].prepare(fs / 32.0);
        lfo[i].setSeed(static_cast<std::uint64_t>(i + 1));
        lfo[i].setRateHz(m.lfo[i].rateHz);
        lfo[i].setShape(m.lfo[i].shape);
    }
    const bool cutoffOn = m.lfo[0].cutoffDepth != 0.0f || m.lfo[1].cutoffDepth != 0.0f;
    const bool resonanceOn = m.lfo[0].resonanceDepth != 0.0f || m.lfo[1].resonanceDepth != 0.0f;
    SvfFilter f;
    for (std::size_t pos = 0; pos < x.size(); pos += 32) {
        double octaves = 0.0, offset = 0.0;
        for (int i = 0; i < 2; ++i) {
            const double v = static_cast<double>(lfo[i].tick());
            octaves += static_cast<double>(m.lfo[i].cutoffDepth) * v;
            offset += static_cast<double>(m.lfo[i].resonanceDepth) * v;
        }
        double cutoff = clampCutoffHz(base.cutoffHz, fs);
        double resonance = static_cast<double>(base.resonance);
        if (cutoffOn)
            cutoff = clampCutoffHz(std::min(std::max(cutoffHzFromOctaves(cutoff, octaves), 20.0), 20000.0), fs);
        if (resonanceOn) resonance = std::min(std::max(resonance + offset, 0.0), 1.0);
        const SvfCoeffs c = makeSvfCoeffs(cutoff, resonance, base.mode, fs);
        if (pos == 0 || instant) f.setCoeffs(c);
        else f.setTarget(c, 32);
        float* ch[1] = {x.data() + pos};
        f.process(ch, 1, static_cast<int>(std::min<std::size_t>(32, x.size() - pos)));
    }
    return x;
}
} // namespace

TEST_CASE("Zero depths leave the output bit-exact, whatever the rates and shapes", "[engine][FE-2][FE-3]")
{
    const std::vector<float> in = noise(8192, 30u);
    const ModulationParams idle = modulation({17.0f, 0.0f, 0.0f, LfoShape::SampleAndHold},
                                             {0.3f, 0.0f, 0.0f, LfoShape::Square});
    const std::vector<Event> base = {{0, kA}, {1024, kB}, {1056, {8000.0f, 0.9f, SvfMode::Peak}},
                                     {4096, {60.0f, 0.1f, SvfMode::BandPass}}};
    std::vector<ModEvent> withModulation;
    for (const Event& e : base) withModulation.push_back({e.at, e.p, idle});
    for (double fs : kRates) {
        CAPTURE(fs);
        CHECK(bitEqual(playedModulated(fs, withModulation, in), played(fs, base, in)));
        CHECK(bitEqual(playedModulated(fs, {{0, kA, idle}}, in), reference(kA, in, fs)));
    }
}

TEST_CASE("Modulated output follows the independent LFO reference at any block size", "[engine][FM-1][FM-4]")
{
    const std::vector<float> in = noise(8192, 31u);
    for (double fs : kRates)
        for (LfoShape shape : kShapes) {
            const ModulationParams m = modulation({23.0f, 2.5f, 0.4f, shape}, {5.0f, -1.0f, -0.1f, shape});
            const std::vector<float> want = oracle(kA, m, in, fs);
            REQUIRE_FALSE(bitEqual(want, reference(kA, in, fs)));
            for (std::size_t block : {std::size_t{1}, std::size_t{7}, std::size_t{512}, std::size_t{4096}}) {
                CAPTURE(fs, static_cast<int>(shape), block);
                CHECK(bitEqual(playedModulated(fs, {{0, kA, m}}, in, block), want));
            }
        }
}

TEST_CASE("Modulated output with changes on the grid does not depend on the block size", "[engine][FM-4]")
{
    const std::vector<float> in = noise(8192, 32u);
    for (double fs : kRates)
        for (LfoShape shape : kShapes) {
            const std::vector<ModEvent> ev = {
                {0, kA, modulation({9.0f, 0.0f, 0.0f, shape})},
                {1024, kA, modulation({9.0f, 3.0f, 0.5f, shape})},
                {2048, kB, modulation({31.0f, -6.0f, 0.5f, shape}, {2.0f, 1.0f, -1.0f, shape})},
                {4096, kB, modulation({31.0f, 0.0f, 0.0f, shape})}};
            const std::vector<float> want = playedModulated(fs, ev, in, in.size());
            for (std::size_t block : {std::size_t{1}, std::size_t{7}, std::size_t{512}, std::size_t{4096}}) {
                CAPTURE(fs, static_cast<int>(shape), block);
                CHECK(bitEqual(playedModulated(fs, ev, in, block), want));
            }
        }
}

TEST_CASE("reset and prepare restart the modulation without a depth glide", "[engine][FM-4]")
{
    const std::vector<float> in = noise(4096, 33u);
    const ModulationParams m = modulation({13.0f, 2.0f, 0.3f, LfoShape::SampleAndHold},
                                          {7.0f, 1.0f, 0.0f, LfoShape::Triangle});
    for (bool viaPrepare : {false, true}) {
        FilterEngine used = engineWith(kB);
        used.setModulation(modulation({3.0f, -4.0f, -0.5f, LfoShape::SawUp}));
        run(used, noise(1000, 34u));
        used.setParams(kA);
        used.setModulation(m); // left mid-glide
        run(used, noise(40, 35u));
        if (viaPrepare) used.prepare(kFs);
        else used.reset();
        CAPTURE(viaPrepare);
        CHECK(bitEqual(run(used, in), oracle(kA, m, in, kFs)));
    }
}

TEST_CASE("Modulation is limited per destination", "[engine][FM-2]")
{
    const std::vector<float> in = noise(1024, 36u);
    const auto expectReference = [&in](const FilterParams& base, const LfoParams& lfo, const FilterParams& want,
                                       double fs = kFs) {
        CAPTURE(base.cutoffHz, base.resonance, lfo.cutoffDepth, lfo.resonanceDepth, fs);
        CHECK(bitEqual(playedModulated(fs, {{0, base, modulation(lfo)}}, in), reference(want, in, fs)));
    };
    const SvfMode lp = SvfMode::LowPass;
    // Cutoff stays within 20..20000 Hz, and below the sample-rate limit.
    expectReference({10000.0f, 0.4f, lp}, held(8.0f, 0.0f), {20000.0f, 0.4f, lp});
    expectReference({1000.0f, 0.4f, lp}, held(-8.0f, 0.0f), {20.0f, 0.4f, lp});
    expectReference({1000.0f, 0.4f, lp}, held(8.0f, 0.0f), {3920.0f, 0.4f, lp}, 8000.0);
    // Resonance stays within 0..1, applied to the sum.
    expectReference({1000.0f, 0.9f, lp}, held(0.0f, 1.0f), {1000.0f, 1.0f, lp});
    expectReference({1000.0f, 0.5f, lp}, held(0.0f, -1.0f), {1000.0f, 0.0f, lp});
    // A cutoff that is not modulating keeps its own limits: 5 Hz stays 5 Hz, and 30 kHz stays at 0.49 * fs.
    expectReference({5.0f, 0.25f, lp}, held(0.0f, 0.25f), {5.0f, 0.5f, lp});
    expectReference({30000.0f, 0.25f, lp}, held(0.0f, 0.25f), {30000.0f, 0.5f, lp});

    FilterEngine low = engineWith({5.0f, 0.4f, lp});
    low.setModulation(modulation(held(0.0f, 0.5f)));
    run(low, in);
    CHECK(low.effectiveCutoffHz() == 5.0f);
    low.setModulation(modulation(held(0.001f, 0.0f))); // now the cutoff is modulating
    run(low, in);
    CHECK(low.effectiveCutoffHz() == 20.0f);
}

TEST_CASE("The effective cutoff reports the modulated value once a cell has run", "[engine][FM-1]")
{
    FilterEngine e = engineWith({1000.0f, 0.4f, SvfMode::LowPass});
    e.setModulation(modulation(held(1.0f, 0.0f)));
    CHECK(e.effectiveCutoffHz() == 1000.0f);
    run(e, noise(64, 37u));
    CHECK(e.effectiveCutoffHz() == 2000.0f);
}

TEST_CASE("Extreme and hostile modulation stays finite and within limits", "[engine][FM-2]")
{
    const float bad[] = {kNaN, kInf, -kInf, 1.0e30f, -1.0e30f, 0.0f, 50.0f, -8.0f, 8.0f};
    const float bases[] = {0.0f, 20.0f, 20000.0f, 1.0e30f};
    const std::vector<float> in = noise(512, 38u);
    for (double fs : {8000.0, 48000.0, 96000.0})
        for (float base : bases) {
            FilterEngine e = engineWith({base, 1.0f, SvfMode::Peak}, fs);
            e.setModulation(modulation({50.0f, 8.0f, 1.0f, LfoShape::Square}, {50.0f, -8.0f, -1.0f, LfoShape::Sine}));
            for (std::size_t i = 0; i < 300; ++i) {
                if (i % 3 == 0) {
                    const std::size_t j = i / 3;
                    e.setModulation(modulation(
                        {bad[j % 9], bad[(j / 2) % 9], bad[(j / 3) % 9], kShapes[j % 6]},
                        {bad[(j + 4) % 9], bad[(j + 7) % 9], bad[(j + 5) % 9], static_cast<LfoShape>(99)}));
                }
                const std::vector<float> y = run(e, in);
                const float cutoff = e.effectiveCutoffHz();
                CAPTURE(fs, base, i, cutoff);
                REQUIRE(allFinite(y));
                REQUIRE((cutoff >= 5.0f && cutoff <= std::max(20000.0f, static_cast<float>(0.49 * fs))));
            }
        }
}

TEST_CASE("Random modulation stays finite and bounded", "[engine][FM-2]")
{
    const std::vector<float> knobs = noise(8 * 1000, 39u), in = noise(64 * 1000, 40u);
    for (double fs : kRates) {
        FilterEngine e;
        e.prepare(fs);
        std::vector<float> y = in;
        for (std::size_t i = 0; i < 1000; ++i) {
            const auto u = [&](std::size_t n) { return knobs[8 * i + n] + 0.5f; };
            e.setParams({20.0f * std::pow(1000.0f, u(0)), u(1), SvfMode::LowPass});
            e.setModulation(modulation({50.0f * u(2), 16.0f * u(3) - 8.0f, 2.0f * u(4) - 1.0f,
                                        kShapes[static_cast<int>(u(5) * 5.99f)]},
                                       {50.0f * u(6), 16.0f * u(7) - 8.0f, 0.0f, LfoShape::SampleAndHold}));
            float* ch[1] = {y.data() + 64 * i};
            e.process(ch, 1, 64);
            REQUIRE((e.effectiveCutoffHz() >= 20.0f && e.effectiveCutoffHz() <= 20000.0f));
        }
        CAPTURE(fs);
        CHECK(std::all_of(y.begin(), y.end(), [](float v) { return std::isfinite(v) && std::fabs(v) < 100.0f; }));
    }
}

TEST_CASE("Depths returning to zero give back exactly the base values", "[engine][FM-3]")
{
    const FilterParams base{1000.0f, 0.4f, SvfMode::LowPass};
    for (double fs : kRates) {
        const std::size_t cell = FilterEngine::kCellSamples;
        const std::size_t change = cell * 128, half = static_cast<std::size_t>(0.5 * fs);
        const std::vector<float> in = noise(change + half + 8192, 41u);
        FilterEngine e = engineWith(base, fs);
        e.setModulation(modulation({3.0f, 8.0f, 0.0f, LfoShape::Square}, {2.0f, 0.0f, 0.5f, LfoShape::Square}));
        std::vector<float> y = in;
        float* head[1] = {y.data()};
        e.process(head, 1, static_cast<int>(change));
        CHECK(e.effectiveCutoffHz() != 1000.0f);
        e.setModulation(ModulationParams{});
        float* tail[1] = {y.data() + change};
        e.process(tail, 1, static_cast<int>(half));
        CHECK(e.effectiveCutoffHz() == 1000.0f);
        float* rest[1] = {y.data() + change + half};
        e.process(rest, 1, 8192);
        CHECK(e.effectiveCutoffHz() == 1000.0f);

        const std::vector<float> ref = reference(base, in, fs);
        float peak = 1.0f, worst = 0.0f;
        for (std::size_t i = change + half; i < in.size(); ++i) {
            peak = std::max(peak, std::fabs(ref[i]));
            worst = std::max(worst, std::fabs(y[i] - ref[i]));
        }
        CAPTURE(fs, worst, peak);
        CHECK(worst <= 1.0e-5f * peak);
    }
}

TEST_CASE("A square step is ramped across a cell, not switched instantly", "[engine][FM-5]")
{
    const std::vector<float> in = sine1k(48000);
    const FilterParams base{1000.0f, 0.4f, SvfMode::LowPass};
    for (LfoShape shape : {LfoShape::Square, LfoShape::SampleAndHold}) {
        const ModulationParams m = modulation({7.0f, 2.0f, 0.0f, shape});
        const std::vector<float> ramped = playedModulated(kFs, {{0, base, m}}, in);
        const std::vector<float> hard = oracle(base, m, in, kFs, true);
        const float smooth = maxStep(ramped, 1, in.size()), instant = maxStep(hard, 1, in.size());
        CAPTURE(static_cast<int>(shape), smooth, instant);
        CHECK_FALSE(bitEqual(ramped, hard));
        CHECK(smooth <= instant);
    }
}

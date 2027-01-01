#include <nisyandan/FilterModulation.h>
#include <nisyandan/Lfo.h>
#include <nisyandan/ParamSmoother.h>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <limits>
#include <vector>

using namespace nisyandan;

namespace {
constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr float kInf = std::numeric_limits<float>::infinity();
constexpr double kControlRate = 1500.0; // 48 kHz over 32-sample cells
constexpr double kSmoothing = 0.010;

ModulationParams params(const LfoParams& a, const LfoParams& b = {})
{
    ModulationParams p;
    p.lfo[0] = a;
    p.lfo[1] = b;
    return p;
}

FilterModulation prepared(const ModulationParams& p)
{
    FilterModulation m;
    m.prepare(kControlRate, kSmoothing);
    m.setParams(p);
    return m;
}

// The reference of the spec, built from independent core pieces: one LFO and two depth smoothers per source.
struct Oracle {
    struct Source {
        Lfo lfo;
        ParamSmoother cutoff, resonance;
        LfoParams p;
    };
    Source source[2];
    bool snap = true;

    explicit Oracle(const ModulationParams& p)
    {
        for (int i = 0; i < 2; ++i) {
            source[i].lfo.prepare(kControlRate);
            source[i].lfo.setSeed(static_cast<std::uint64_t>(i + 1));
            source[i].cutoff.prepare(kControlRate, kSmoothing);
            source[i].resonance.prepare(kControlRate, kSmoothing);
        }
        set(p);
    }
    void set(const ModulationParams& p)
    {
        for (int i = 0; i < 2; ++i) {
            source[i].p = p.lfo[i];
            source[i].lfo.setRateHz(p.lfo[i].rateHz);
            source[i].lfo.setShape(p.lfo[i].shape);
        }
    }
    ModulationOffsets tick()
    {
        ModulationOffsets o;
        for (Source& s : source) {
            if (snap) {
                s.cutoff.snapTo(s.p.cutoffDepth);
                s.resonance.snapTo(s.p.resonanceDepth);
            } else {
                s.cutoff.setTarget(s.p.cutoffDepth);
                s.resonance.setTarget(s.p.resonanceDepth);
            }
            const float c = s.cutoff.next(), r = s.resonance.next(), v = s.lfo.tick();
            o.octaves += static_cast<double>(c) * static_cast<double>(v);
            o.resonance += static_cast<double>(r) * static_cast<double>(v);
            o.cutoffActive = o.cutoffActive || !s.cutoff.isSettled() || c != 0.0f;
            o.resonanceActive = o.resonanceActive || !s.resonance.isSettled() || r != 0.0f;
        }
        snap = false;
        return o;
    }
};

bool same(const ModulationOffsets& a, const ModulationOffsets& b)
{
    return a.octaves == b.octaves && a.resonance == b.resonance && a.cutoffActive == b.cutoffActive
           && a.resonanceActive == b.resonanceActive;
}

// True when every one of `ticks` ticks of both is identical.
template <typename A, typename B>
bool tracks(A& a, B& b, int ticks)
{
    bool all = true;
    for (int i = 0; i < ticks; ++i) all = same(a.tick(), b.tick()) && all;
    return all;
}

const ModulationParams kBusy = params({3.3f, 2.0f, 0.3f, LfoShape::Triangle}, {7.0f, -1.5f, -0.2f, LfoShape::SampleAndHold});
const ModulationParams kOther = params({11.0f, -4.0f, 0.8f, LfoShape::SawUp}, {0.5f, 6.0f, 0.1f, LfoShape::Square});
} // namespace

// ================= FM-1 Sources and depths =================

TEST_CASE("Offsets equal independent LFOs scaled by smoothed depths", "[modulation][FM-1]")
{
    FilterModulation m = prepared(kBusy);
    Oracle oracle(kBusy);
    CHECK(tracks(m, oracle, 2000));
    m.setParams(kOther); // depths glide, rates and shapes apply at once
    oracle.set(kOther);
    CHECK(tracks(m, oracle, 2000));
}

TEST_CASE("The first tick applies the latched depths without a glide", "[modulation][FM-1][FM-4]")
{
    // A square wave starts at +1, so the first offsets are the depths themselves.
    FilterModulation m = prepared(params({1.0f, 5.0f, 0.5f, LfoShape::Square}, {1.0f, -2.0f, 0.25f, LfoShape::Square}));
    const ModulationOffsets o = m.tick();
    CHECK(o.octaves == 3.0);
    CHECK(o.resonance == 0.75);
    CHECK(o.cutoffActive);
    CHECK(o.resonanceActive);
}

TEST_CASE("A depth raised late finds the LFO where time since reset put it", "[modulation][FM-1]")
{
    const LfoParams silent{13.0f, 0.0f, 0.0f, LfoShape::SawUp};
    FilterModulation m = prepared(params(silent));
    for (int i = 0; i < 100; ++i) m.tick();

    m.setParams(params({13.0f, 2.0f, 0.0f, LfoShape::SawUp}));
    Lfo lfo;
    lfo.prepare(kControlRate);
    lfo.setRateHz(13.0);
    lfo.setShape(LfoShape::SawUp);
    for (int i = 0; i < 100; ++i) lfo.tick();
    ParamSmoother depth;
    depth.prepare(kControlRate, kSmoothing);
    depth.snapTo(0.0f);
    depth.setTarget(2.0f);
    for (int i = 0; i < 50; ++i) {
        const float d = depth.next(), v = lfo.tick();
        CHECK(m.tick().octaves == static_cast<double>(d) * static_cast<double>(v));
    }
}

TEST_CASE("Equal sample-and-hold settings give different sequences", "[modulation][FM-1]")
{
    const LfoParams cutoff{50.0f, 1.0f, 0.0f, LfoShape::SampleAndHold};
    const LfoParams resonance{50.0f, 0.0f, 1.0f, LfoShape::SampleAndHold};
    FilterModulation m = prepared(params(cutoff, resonance));
    int different = 0;
    for (int i = 0; i < 600; ++i) { // 20 held values each
        const ModulationOffsets o = m.tick();
        different += o.octaves != o.resonance ? 1 : 0;
    }
    CHECK(different >= 500);
}

// ================= FM-4 Reset =================

TEST_CASE("reset and prepare restart the LFOs and snap the depths", "[modulation][FM-4]")
{
    for (bool viaPrepare : {false, true}) {
        FilterModulation used = prepared(kOther);
        for (int i = 0; i < 777; ++i) used.tick();
        used.setParams(kBusy); // left mid-glide
        for (int i = 0; i < 3; ++i) used.tick();
        if (viaPrepare) used.prepare(kControlRate, kSmoothing);
        else used.reset();
        FilterModulation fresh = prepared(kBusy);
        CAPTURE(viaPrepare);
        CHECK(tracks(used, fresh, 2000));
    }
}

// ================= FM-2 Limits and hostile input =================

TEST_CASE("Each destination is active only while its own depths are", "[modulation][FM-2]")
{
    FilterModulation none = prepared(params({5.0f, 0.0f, 0.0f, LfoShape::Square}));
    const ModulationOffsets idle = none.tick();
    CHECK_FALSE(idle.cutoffActive);
    CHECK_FALSE(idle.resonanceActive);
    CHECK(idle.octaves == 0.0);
    CHECK(idle.resonance == 0.0);

    FilterModulation cutoffOnly = prepared(params({}, {1.0f, 1.0f, 0.0f, LfoShape::Sine}));
    const ModulationOffsets c = cutoffOnly.tick(); // sine starts at 0: active although the offset is zero
    CHECK(c.cutoffActive);
    CHECK_FALSE(c.resonanceActive);

    FilterModulation resonanceOnly = prepared(params({1.0f, 0.0f, -0.5f, LfoShape::Square}));
    const ModulationOffsets r = resonanceOnly.tick();
    CHECK_FALSE(r.cutoffActive);
    CHECK(r.resonanceActive);
}

// ================= FM-3 Depth changes =================

TEST_CASE("A destination clears in the tick where its last depth lands on zero", "[modulation][FM-3]")
{
    FilterModulation m = prepared(params({2.0f, 8.0f, 0.0f, LfoShape::Square}, {2.0f, 0.0f, 1.0f, LfoShape::Square}));
    m.tick();
    m.setParams(params({2.0f, 0.0f, 0.0f, LfoShape::Square}, {2.0f, 0.0f, 0.0f, LfoShape::Square}));
    int cutoffCleared = 0, resonanceCleared = 0;
    ModulationOffsets last;
    for (int i = 1; i <= 400; ++i) {
        last = m.tick();
        if (!last.cutoffActive && cutoffCleared == 0) {
            cutoffCleared = i;
            CHECK(last.octaves == 0.0);
        }
        if (!last.resonanceActive && resonanceCleared == 0) {
            resonanceCleared = i;
            CHECK(last.resonance == 0.0);
        }
    }
    CHECK(cutoffCleared == 274);    // 8 octaves: 15 * ln(8e7) = 273.1 ticks to the snap threshold, then the snap
    CHECK(resonanceCleared == 243); // depth 1: 15 * ln(1e7) = 241.8 ticks, then the snap
    CHECK_FALSE(last.cutoffActive);
    CHECK_FALSE(last.resonanceActive);
}

TEST_CASE("A depth gliding across zero stays active", "[modulation][FM-3]")
{
    FilterModulation m = prepared(params({1.0f, 1.0f, 1.0f, LfoShape::Square}));
    m.tick();
    m.setParams(params({1.0f, -1.0f, -1.0f, LfoShape::Square}));
    bool active = true;
    ModulationOffsets last;
    for (int i = 0; i < 400; ++i) {
        last = m.tick();
        active = active && last.cutoffActive && last.resonanceActive;
    }
    CHECK(active);
    CHECK(last.octaves == -1.0);
    CHECK(last.resonance == -1.0);
}

TEST_CASE("Finite out-of-range depths and rates are clamped", "[modulation][FM-2]")
{
    FilterModulation high = prepared(params({1.0f, 100.0f, 5.0f, LfoShape::Square}, {1.0f, 9.0f, 1.5f, LfoShape::Square}));
    const ModulationOffsets h = high.tick();
    CHECK(h.octaves == 16.0);
    CHECK(h.resonance == 2.0);

    FilterModulation low = prepared(params({1.0f, -100.0f, -5.0f, LfoShape::Square}));
    const ModulationOffsets l = low.tick();
    CHECK(l.octaves == -8.0);
    CHECK(l.resonance == -1.0);

    FilterModulation fast = prepared(params({1.0e6f, 1.0f, 0.0f, LfoShape::Sine}));
    FilterModulation fifty = prepared(params({50.0f, 1.0f, 0.0f, LfoShape::Sine}));
    CHECK(tracks(fast, fifty, 200));
}

TEST_CASE("Non-finite rates and depths keep the last valid value", "[modulation][FM-2]")
{
    for (float bad : {kNaN, kInf, -kInf}) {
        CAPTURE(bad);
        FilterModulation hit = prepared(kBusy), clean = prepared(kBusy);
        CHECK(tracks(hit, clean, 10));
        ModulationParams p = kBusy;
        for (LfoParams& l : p.lfo) l.rateHz = l.cutoffDepth = l.resonanceDepth = bad;
        hit.setParams(p);
        CHECK(tracks(hit, clean, 500));
        // Before any valid value, the defaults are the last valid ones.
        ModulationParams onlyBad;
        for (LfoParams& l : onlyBad.lfo) l.rateHz = l.cutoffDepth = l.resonanceDepth = bad;
        FilterModulation fromBad = prepared(onlyBad), defaults = prepared(ModulationParams{});
        CHECK(tracks(fromBad, defaults, 100));
    }
}

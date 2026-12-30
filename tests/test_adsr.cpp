// Tests for nisyandan::Adsr (spec: mod-envelope). Test names carry the requirement id (ENV-n).
// Expected values come from a test-side closed form (Seg) that never calls Adsr:
//   y(n) = T + (y0 - T) * (e / (1 + e))^(n / N),  T = goal + e rising, goal - e falling,  N = seconds * controlRate.

#include <nisyandan/Adsr.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

using namespace nisyandan;

namespace {
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr double kTol = 1e-9; // the spec allows 1e-6
constexpr double kEA = 0.5, kED = 0.001; // overshoot of attack; of decay, release and the sustain glide
using St = AdsrStage;

struct Cfg {
    double cr, a, d, s, r;
};
constexpr Cfg kDefaults{1500.0, 0.01, 0.2, 0.5, 0.3};

// ---- Test-side model (never calls Adsr) ----
struct Seg {
    double y0, goal, e, n; // n: full-scale travel time in ticks
    double at(int i) const
    {
        const double t = goal >= y0 ? goal + e : goal - e;
        return t + (y0 - t) * std::pow(e / (1.0 + e), static_cast<double>(i) / n);
    }
    // Real-valued tick at which the model reaches the goal.
    double ideal() const { return n * std::log((std::fabs(goal - y0) + e) / e) / std::log((1.0 + e) / e); }
    bool arrivesAt(int i) const
    {
        const double x = ideal(), m = std::round(x);
        if (std::fabs(x - m) <= 1e-3) // rounding decides
            return i == std::max(1.0, m) || i == m + 1.0;
        return i == std::ceil(x);
    }
};
Seg attack(double y0, const Cfg& c) { return {y0, 1.0, kEA, c.a * c.cr}; }
Seg decay(double y0, const Cfg& c) { return {y0, c.s, kED, c.d * c.cr}; }
Seg release(double y0, const Cfg& c) { return {y0, 0.0, kED, c.r * c.cr}; }

// ---- Helpers ----
template <class T> bool sameBits(T a, T b) { return std::memcmp(&a, &b, sizeof(T)) == 0; }
bool sameBits(const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}
void configure(Adsr& e, const Cfg& c)
{
    e.setAttackSeconds(c.a);
    e.setDecaySeconds(c.d);
    e.setSustain(c.s);
    e.setReleaseSeconds(c.r);
}
Adsr make(const Cfg& c)
{
    Adsr e;
    e.prepare(c.cr);
    configure(e, c);
    return e;
}
void ticks(Adsr& e, int n)
{
    for (int i = 0; i < n; ++i)
        e.tick();
}
std::vector<float> render(Adsr& e, int n)
{
    std::vector<float> out(static_cast<std::size_t>(n));
    for (float& v : out)
        v = e.tick();
    return out;
}
// Ticks `e` through one segment and compares every tick with the model. Returns the number of advances taken to
// reach the goal, or -1 if any level, output, stage or the arrival tick was wrong.
int follow(Adsr& e, const Seg& g, St during, St after)
{
    const int limit = static_cast<int>(std::ceil(g.ideal())) + 3;
    for (int i = 1; i <= limit; ++i) {
        const float want = static_cast<float>(e.level());
        if (!sameBits(e.tick(), want))
            return -1;
        if (e.level() == g.goal)
            return e.stage() == after && g.arrivesAt(i) ? i : -1;
        if (e.stage() != during || !(std::fabs(e.level() - g.at(i)) <= kTol))
            return -1;
    }
    return -1;
}
// Gate on, hold, gate off: attack, decay and release all against the model.
bool fullCycle(Adsr& e, const Cfg& c)
{
    e.gateOn();
    if (e.stage() != St::Attack || follow(e, attack(0.0, c), St::Attack, St::Decay) < 0)
        return false;
    if (follow(e, decay(1.0, c), St::Decay, St::Sustain) < 0)
        return false;
    ticks(e, 10);
    if (e.level() != c.s || e.stage() != St::Sustain)
        return false;
    e.gateOff();
    return e.stage() == St::Release && follow(e, release(c.s, c), St::Release, St::Idle) > 0;
}
} // namespace

TEST_CASE("ENV-1 API is noexcept, trivially copyable and typed", "[adsr][ENV-1]")
{
    STATIC_REQUIRE(noexcept(std::declval<Adsr&>().prepare(1.0)));
    STATIC_REQUIRE(noexcept(std::declval<Adsr&>().reset()));
    STATIC_REQUIRE(noexcept(std::declval<Adsr&>().setAttackSeconds(1.0)));
    STATIC_REQUIRE(noexcept(std::declval<Adsr&>().setDecaySeconds(1.0)));
    STATIC_REQUIRE(noexcept(std::declval<Adsr&>().setSustain(1.0)));
    STATIC_REQUIRE(noexcept(std::declval<Adsr&>().setReleaseSeconds(1.0)));
    STATIC_REQUIRE(noexcept(std::declval<Adsr&>().gateOn()));
    STATIC_REQUIRE(noexcept(std::declval<Adsr&>().gateOff()));
    STATIC_REQUIRE(noexcept(std::declval<Adsr&>().tick()));
    STATIC_REQUIRE(noexcept(std::declval<Adsr&>().process(nullptr, 0)));
    STATIC_REQUIRE(noexcept(std::declval<const Adsr&>().value()));
    STATIC_REQUIRE(noexcept(std::declval<const Adsr&>().level()));
    STATIC_REQUIRE(noexcept(std::declval<const Adsr&>().stage()));
    STATIC_REQUIRE(std::is_same_v<decltype(std::declval<const Adsr&>().value()), float>);
    STATIC_REQUIRE(std::is_same_v<decltype(std::declval<const Adsr&>().level()), double>);
    STATIC_REQUIRE(std::is_same_v<decltype(std::declval<const Adsr&>().stage()), AdsrStage>);
    STATIC_REQUIRE(std::is_trivially_copyable_v<Adsr>);
}

TEST_CASE("ENV-1 value() and level() are pure and agree with the next tick", "[adsr][ENV-1]")
{
    Adsr e = make(kDefaults);
    e.gateOn();
    int bad = 0;
    for (int i = 0; i < 1000; ++i) { // attack, decay, sustain, then release and idle
        if (i == 400)
            e.gateOff();
        const double l = e.level();
        const float v = e.value();
        const bool pure = sameBits(e.level(), l) && sameBits(e.value(), v) && sameBits(v, static_cast<float>(l));
        bad += pure && sameBits(e.tick(), v) && v >= 0.0f && v <= 1.0f ? 0 : 1;
    }
    REQUIRE(bad == 0);
}

TEST_CASE("ENV-2 a fresh instance is idle and runs the default settings", "[adsr][ENV-2]")
{
    Adsr fresh;
    REQUIRE(fresh.stage() == St::Idle);
    REQUIRE(fresh.level() == 0.0);
    REQUIRE(fresh.tick() == 0.0f);
    REQUIRE(fullCycle(fresh, kDefaults));
}

TEST_CASE("ENV-2 reset and prepare go idle at 0 and keep the settings", "[adsr][ENV-2]")
{
    constexpr Cfg c{1000.0, 0.05, 0.08, 0.7, 0.04};
    for (const bool usePrepare : {false, true}) {
        Adsr e = make(c);
        e.gateOn();
        ticks(e, 20); // mid-attack
        REQUIRE(e.level() > 0.0);
        REQUIRE(e.level() < 1.0);
        usePrepare ? e.prepare(c.cr) : e.reset();
        REQUIRE(e.stage() == St::Idle);
        REQUIRE(e.level() == 0.0);
        Adsr fresh = make(c);
        e.gateOn();
        fresh.gateOn();
        REQUIRE(sameBits(render(e, 300), render(fresh, 300)));
    }
}

TEST_CASE("ENV-2 an unusable control rate becomes 1500 and the limits are kept", "[adsr][ENV-2]")
{
    for (const double bad : {kNaN, kInf, -kInf, 0.0, -48000.0, 0.999, 1.000001e9, 1e308}) {
        Adsr e = make({bad, 0.01, 0.2, 0.5, 0.3});
        REQUIRE(fullCycle(e, kDefaults));
    }
    constexpr Cfg slowest{1.0, 8.0, 5.0, 0.5, 6.0};
    Adsr e = make(slowest);
    REQUIRE(fullCycle(e, slowest));
    constexpr Cfg fastest{1.0e9, 1.0e-6, 2.0e-6, 0.5, 1.5e-6};
    e = make(fastest);
    REQUIRE(fullCycle(e, fastest));
}

TEST_CASE("ENV-2 a copy continues identically", "[adsr][ENV-2]")
{
    Adsr a = make(kDefaults);
    a.gateOn();
    ticks(a, 50);
    Adsr b = a;
    a.gateOff();
    b.gateOff();
    REQUIRE(sameBits(render(a, 500), render(b, 500)));
    REQUIRE(a.level() == 0.0);
}

TEST_CASE("ENV-3 every tick of a full cycle follows the model and each level is reached exactly", "[adsr][ENV-3]")
{
    constexpr Cfg kRows[] = {{1500.0, 0.01, 0.2, 0.5, 0.3},     {1378.125, 0.05, 0.1, 0.7, 0.25},
                             {1500.0, 0.02, 0.05, 0.0, 0.1},    {1378.125, 0.03, 0.04, 1.0, 0.06},
                             {1378.125, 0.0101, 0.33, 0.2, 1.7}};
    for (const Cfg& c : kRows) {
        CAPTURE(c.cr, c.a, c.d, c.s, c.r);
        Adsr e = make(c);
        REQUIRE(fullCycle(e, c));
        REQUIRE(fullCycle(e, c)); // and again from idle
    }
}

TEST_CASE("ENV-3 full-scale segments take N ticks within one, also at 60 s", "[adsr][ENV-3]")
{
    for (const double seconds : {0.1, 60.0}) {
        const Cfg c{1500.0, seconds, seconds, 0.0, seconds};
        const double n = seconds * c.cr;
        CAPTURE(seconds);
        const auto near = [n](int ticksTaken) { return std::fabs(ticksTaken - n) <= 1.0; };
        Adsr e = make(c);
        e.gateOn();
        REQUIRE(near(follow(e, attack(0.0, c), St::Attack, St::Decay)));
        REQUIRE(near(follow(e, decay(1.0, c), St::Decay, St::Sustain)));
        e = make(c);
        e.gateOn();
        REQUIRE(follow(e, attack(0.0, c), St::Attack, St::Decay) > 0);
        e.gateOff(); // release from 1
        REQUIRE(near(follow(e, release(1.0, c), St::Release, St::Idle)));
    }
}

TEST_CASE("ENV-3 the longest decay does not stall at the highest control rate", "[adsr][ENV-3]")
{
    constexpr double s = 1.0 - 1.0e-12;
    Adsr e = make({1.0e9, 0.0, 60.0, s, 0.0});
    e.gateOn();
    REQUIRE(e.tick() == 0.0f);
    REQUIRE(e.level() == 1.0);
    int n = 0;
    while (e.level() != s && n < 100) {
        e.tick();
        ++n;
    }
    REQUIRE(n >= 8);
    REQUIRE(n <= 10);
    REQUIRE(e.stage() == St::Sustain);
}

TEST_CASE("ENV-4 a zero time reaches its end level in one advance", "[adsr][ENV-4]")
{
    for (const double s : {0.3, 0.0, 1.0}) {
        CAPTURE(s);
        Adsr e = make({1500.0, 0.0, 0.0, s, 0.0});
        const float fs = static_cast<float>(s);
        e.gateOn();
        REQUIRE(e.tick() == 0.0f);
        REQUIRE(e.tick() == 1.0f);
        REQUIRE(e.tick() == fs);
        REQUIRE(e.level() == s);
        REQUIRE(e.stage() == St::Sustain);
        e.gateOff();
        REQUIRE(e.tick() == fs);
        REQUIRE(e.tick() == 0.0f);
        REQUIRE(e.stage() == St::Idle);
    }
}

namespace {
// One envelope parked part-way through each active stage (settings: kStages).
constexpr Cfg kStages{1500.0, 0.1, 0.2, 0.5, 0.3};
constexpr St kActive[] = {St::Attack, St::Decay, St::Sustain, St::Release};
Adsr inStage(St s)
{
    Adsr e = make(kStages);
    e.gateOn();
    if (s == St::Attack) {
        ticks(e, 40);
        return e;
    }
    ticks(e, 150); // the peak is at tick 150
    if (s == St::Decay)
        ticks(e, 30);
    else
        ticks(e, 400);
    if (s == St::Release) {
        e.gateOff();
        ticks(e, 40);
    }
    return e;
}
} // namespace

TEST_CASE("ENV-5 gates switch stage at once and continue from the current level", "[adsr][ENV-5]")
{
    for (const St from : kActive) {
        CAPTURE(static_cast<int>(from));
        for (const bool on : {true, false}) {
            Adsr e = inStage(from);
            REQUIRE(e.stage() == from);
            const double y = e.level();
            REQUIRE(y > 0.0);
            REQUIRE(y < 1.0);
            const float v = e.value();
            on ? e.gateOn() : e.gateOff();
            REQUIRE(sameBits(e.level(), y));
            REQUIRE(sameBits(e.value(), v));
            REQUIRE(e.stage() == (on ? St::Attack : St::Release));
            if (on)
                REQUIRE(follow(e, attack(y, kStages), St::Attack, St::Decay) > 0);
            else
                REQUIRE(follow(e, release(y, kStages), St::Release, St::Idle) > 0);
        }
    }
}

TEST_CASE("ENV-5 idle ignores gate off and a pulse between two ticks is silent", "[adsr][ENV-5]")
{
    Adsr idle = make(kStages);
    idle.gateOff();
    REQUIRE(idle.stage() == St::Idle);
    REQUIRE(render(idle, 20) == std::vector<float>(20, 0.0f));

    Adsr pulse = make(kStages);
    pulse.gateOn();
    pulse.gateOff();
    REQUIRE(render(pulse, 20) == std::vector<float>(20, 0.0f));
    REQUIRE(pulse.stage() == St::Idle);

    Adsr held = inStage(St::Sustain); // off then on between two ticks: attack from the held level
    held.gateOff();
    held.gateOn();
    REQUIRE(held.stage() == St::Attack);
    REQUIRE(follow(held, attack(0.5, kStages), St::Attack, St::Decay) > 0);
}

TEST_CASE("ENV-6 an edit keeps the level and retargets the next advance", "[adsr][ENV-6]")
{
    struct Edit {
        const char* name;
        void (*apply)(Adsr&);
        Cfg after;
    };
    const Edit kEdits[] = {
        {"attack", [](Adsr& e) { e.setAttackSeconds(0.04); }, {1500.0, 0.04, 0.2, 0.5, 0.3}},
        {"decay", [](Adsr& e) { e.setDecaySeconds(0.07); }, {1500.0, 0.1, 0.07, 0.5, 0.3}},
        {"sustain up", [](Adsr& e) { e.setSustain(0.95); }, {1500.0, 0.1, 0.2, 0.95, 0.3}},
        {"sustain down", [](Adsr& e) { e.setSustain(0.1); }, {1500.0, 0.1, 0.2, 0.1, 0.3}},
        {"release", [](Adsr& e) { e.setReleaseSeconds(0.11); }, {1500.0, 0.1, 0.2, 0.5, 0.11}},
    };
    for (const St from : kActive) {
        for (const Edit& edit : kEdits) {
            CAPTURE(static_cast<int>(from), edit.name);
            Adsr e = inStage(from);
            const double y = e.level();
            const float v = e.value();
            edit.apply(e);
            REQUIRE(sameBits(e.level(), y));
            REQUIRE(sameBits(e.value(), v));
            REQUIRE(e.stage() == from);
            const Cfg& c = edit.after;
            if (from == St::Attack) {
                REQUIRE(follow(e, attack(y, c), St::Attack, St::Decay) > 0);
            } else if (from == St::Release) {
                REQUIRE(follow(e, release(y, c), St::Release, St::Idle) > 0);
            } else if (y != c.s) {
                REQUIRE(follow(e, decay(y, c), from, St::Sustain) > 0);
            } else { // sustaining and the edit does not move the goal
                e.tick();
                REQUIRE(sameBits(e.level(), y));
                REQUIRE(e.stage() == St::Sustain);
            }
        }
    }
}

TEST_CASE("ENV-6 a sustain change while sustaining glides at the decay rate and stays Sustain", "[adsr][ENV-6]")
{
    Adsr e = inStage(St::Sustain);
    Cfg c = kStages;
    for (const double target : {0.9, 0.2}) {
        CAPTURE(target);
        const double from = e.level();
        c.s = target;
        e.setSustain(target);
        REQUIRE(e.stage() == St::Sustain);
        const Seg g = decay(from, c);
        const int n = static_cast<int>(std::ceil(g.ideal()));
        int bad = 0;
        double previous = from;
        for (int i = 1; i <= n + 2; ++i) {
            e.tick();
            const double y = e.level();
            const double want = (target > from) == (g.at(i) < target) && i < n ? g.at(i) : target;
            const bool monotonic = target > from ? y >= previous : y <= previous;
            bad += monotonic && std::fabs(y - want) <= kTol && e.stage() == St::Sustain ? 0 : 1;
            previous = y;
        }
        REQUIRE(bad == 0);
        REQUIRE(e.level() == target);
    }
}

TEST_CASE("ENV-6 decay reaching or already at the sustain level", "[adsr][ENV-6]")
{
    Adsr e = inStage(St::Decay);
    const double y = e.level();
    e.setSustain(y);
    REQUIRE(e.stage() == St::Decay);
    e.tick();
    REQUIRE(sameBits(e.level(), y));
    REQUIRE(e.stage() == St::Sustain);

    e = inStage(St::Sustain); // with decay 0 a sustain change steps in one advance
    e.setDecaySeconds(0.0);
    for (const double target : {0.8, 0.25}) {
        e.setSustain(target);
        e.tick();
        REQUIRE(e.level() == target);
        REQUIRE(e.stage() == St::Sustain);
    }
}

namespace {
// Output of a fresh envelope built from `c`: 200 ticks gated on, then 200 ticks gated off.
std::vector<float> script(const Cfg& c)
{
    Adsr e = make(c);
    e.gateOn();
    std::vector<float> out = render(e, 200);
    e.gateOff();
    const std::vector<float> tail = render(e, 200);
    out.insert(out.end(), tail.begin(), tail.end());
    return out;
}
bool unit(const std::vector<float>& v)
{
    return std::all_of(v.begin(), v.end(), [](float x) { return std::isfinite(x) && x >= 0.0f && x <= 1.0f; });
}
} // namespace

TEST_CASE("ENV-7 bad times and sustain act as their clamped values", "[adsr][ENV-7]")
{
    constexpr double kTiny = std::numeric_limits<double>::denorm_min();
    struct Bad {
        double in, time, sustain; // the documented replacement of `in` for a time and for the sustain level
    };
    constexpr Bad kBad[] = {{kNaN, 0.0, 0.0},   {kInf, 60.0, 1.0},   {-kInf, 0.0, 0.0}, {-1.0, 0.0, 0.0},
                            {-1e308, 0.0, 0.0}, {1e308, 60.0, 1.0},  {60.001, 60.0, 1.0},
                            {1.001, 1.001, 1.0}, {kTiny, 0.0, kTiny}};
    // A short control rate keeps the 60 s cases short: 60 s is 120 ticks at 2 Hz.
    constexpr Cfg base{2.0, 3.0, 5.0, 0.5, 4.0};
    for (const Bad& b : kBad) {
        CAPTURE(b.in);
        for (double Cfg::*field : {&Cfg::a, &Cfg::d, &Cfg::r, &Cfg::s}) {
            Cfg raw = base, clean = base;
            raw.*field = b.in;
            clean.*field = field == &Cfg::s ? b.sustain : b.time;
            const std::vector<float> got = script(raw);
            REQUIRE(unit(got));
            REQUIRE(sameBits(got, script(clean)));
        }
    }
    Adsr e = make({1500.0, 0.0, 0.0, kTiny, 0.0});
    e.gateOn();
    ticks(e, 3);
    REQUIRE(sameBits(e.level(), kTiny));
}

TEST_CASE("ENV-7 bad control rates give valid output", "[adsr][ENV-7]")
{
    const std::vector<float> fallback = script(kDefaults);
    for (const double bad : {kNaN, kInf, -kInf, -1.0, 1e308, std::numeric_limits<double>::denorm_min()}) {
        Cfg c = kDefaults;
        c.cr = bad;
        const std::vector<float> got = script(c);
        REQUIRE(unit(got));
        REQUIRE(sameBits(got, fallback));
    }
}

namespace {
struct Ev {
    int at;
    void (*fn)(Adsr&);
};
const std::vector<Ev> kEvents = {
    {0, [](Adsr& e) { e.gateOn(); }},
    {97, [](Adsr& e) { e.setAttackSeconds(0.05); }},
    {300, [](Adsr& e) { e.setSustain(0.8); }},
    {641, [](Adsr& e) { e.gateOff(); }},
    {700, [](Adsr& e) { e.gateOn(); }},
    {1100, [](Adsr& e) { e.setDecaySeconds(0.03); }},
    {1101, [](Adsr& e) { e.setSustain(0.25); }},
    {1600, [](Adsr& e) { e.gateOff(); }},
    {1650, [](Adsr& e) { e.setReleaseSeconds(0.05); }},
};
constexpr int kTotal = 2000;
// chunk 0 uses tick(), else process() in chunks split so that every event lands on its absolute tick.
std::vector<float> run(Adsr& e, int chunk)
{
    std::vector<float> out(kTotal);
    for (int t = 0; t < kTotal;) {
        for (const Ev& ev : kEvents)
            if (ev.at == t)
                ev.fn(e);
        int len = chunk == 0 ? 1 : std::min(chunk, kTotal - t);
        for (const Ev& ev : kEvents)
            if (ev.at > t && ev.at < t + len)
                len = ev.at - t;
        if (chunk == 0)
            out[static_cast<std::size_t>(t)] = e.tick();
        else
            e.process(out.data() + t, len);
        t += len;
    }
    return out;
}
} // namespace

TEST_CASE("ENV-8 process is bit-exact with ticks for any split", "[adsr][ENV-8]")
{
    Adsr ref = make(kStages);
    const std::vector<float> want = run(ref, 0);
    for (const int chunk : {1, 7, 64, 512}) {
        CAPTURE(chunk);
        Adsr e = make(kStages);
        REQUIRE(sameBits(run(e, chunk), want));
        REQUIRE(sameBits(e.level(), ref.level()));
        REQUIRE(e.stage() == ref.stage());
    }
    // One stretch against the model, so equally wrong outputs cannot pass: attack, then decay.
    const Seg a = attack(0.0, kStages), d = decay(1.0, kStages);
    int bad = 0;
    for (int i = 0; i < 97; ++i)
        bad += std::fabs(want[static_cast<std::size_t>(i)] - a.at(i)) <= 1e-6 ? 0 : 1;
    const Cfg edited{1500.0, 0.05, 0.2, 0.5, 0.3};
    const Seg rest = attack(a.at(97), edited); // the attack edit lands at tick 97
    const int peak = 97 + static_cast<int>(std::ceil(rest.ideal()));
    for (int i = 97; i < peak; ++i)
        bad += std::fabs(want[static_cast<std::size_t>(i)] - rest.at(i - 97)) <= 1e-6 ? 0 : 1;
    for (int i = peak; i < 300; ++i)
        bad += std::fabs(want[static_cast<std::size_t>(i)] - d.at(i - peak)) <= 1e-6 ? 0 : 1;
    REQUIRE(bad == 0);
}

TEST_CASE("ENV-8 process ignores a null buffer and a count below one", "[adsr][ENV-8]")
{
    Adsr e = make(kStages);
    e.gateOn();
    float buffer[4] = {-7.0f, -7.0f, -7.0f, -7.0f};
    e.process(nullptr, 4);
    e.process(buffer, 0);
    e.process(buffer, -3);
    REQUIRE(e.level() == 0.0);
    REQUIRE(std::all_of(std::begin(buffer), std::end(buffer), [](float v) { return v == -7.0f; }));
    e.process(buffer, 3);
    REQUIRE(buffer[1] > 0.0f);
    REQUIRE(buffer[3] == -7.0f);
}

TEST_CASE("ENV-2 prepare applies the new control rate to the settings already made", "[adsr][ENV-2]")
{
    constexpr Cfg c{4000.0, 0.01, 0.02, 0.4, 0.03};
    Adsr e = make({500.0, c.a, c.d, c.s, c.r});
    e.prepare(c.cr);
    REQUIRE(fullCycle(e, c));
}

TEST_CASE("ENV-3 a full-scale move of exactly one tick is not delayed by rounding", "[adsr][ENV-3]")
{
    constexpr Cfg c{1000.0, 0.001, 0.001, 0.0, 0.001};
    Adsr e = make(c);
    e.gateOn();
    REQUIRE(follow(e, attack(0.0, c), St::Attack, St::Decay) == 1);
    REQUIRE(follow(e, decay(1.0, c), St::Decay, St::Sustain) == 1);
    e.gateOn();
    e.tick();
    e.gateOff();
    REQUIRE(follow(e, release(1.0, c), St::Release, St::Idle) == 1);
}

TEST_CASE("ENV-3 full-scale segments arrive on the exact tick at 6e7 ticks", "[adsr][ENV-3]")
{
    // Half a tick short of 6e7, so the ideal arrival is not near a whole number and only tick 6e7 is allowed.
    constexpr int kArrival = 60000000;
    constexpr double kSeconds = (kArrival - 0.5) / 1.0e6;
    constexpr Cfg c{1.0e6, kSeconds, kSeconds, 0.0, kSeconds};
    REQUIRE(attack(0.0, c).arrivesAt(kArrival));
    REQUIRE(decay(1.0, c).arrivesAt(kArrival));
    REQUIRE(release(1.0, c).arrivesAt(kArrival));

    // Not there one tick early, there on the tick. The level is monotonic, so it did not arrive before either.
    const auto arrives = [](Adsr& e, double goal, St during, St after) {
        ticks(e, kArrival - 1);
        if (e.level() == goal || e.stage() != during)
            return false;
        e.tick();
        return e.level() == goal && e.stage() == after;
    };
    Adsr e = make(c);
    e.gateOn();
    REQUIRE(arrives(e, 1.0, St::Attack, St::Decay));
    REQUIRE(arrives(e, 0.0, St::Decay, St::Sustain));

    e = make({c.cr, 0.0, c.d, c.s, c.r}); // zero attack: at the peak after one tick
    e.gateOn();
    e.tick();
    e.gateOff();
    REQUIRE(arrives(e, 0.0, St::Release, St::Idle));
}

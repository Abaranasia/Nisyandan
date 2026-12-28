#include <nisyandan/ParamSmoother.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using nisyandan::ParamSmoother;

TEST_CASE("ParamSmoother converges monotonically to its target", "[smoother]")
{
    ParamSmoother s;
    s.prepare(48000.0, 0.01);
    s.snapTo(0.0f);
    s.setTarget(1.0f);
    float prev = s.next();
    for (int i = 0; i < 48000; ++i) {
        const float v = s.next();
        REQUIRE(v >= prev);
        REQUIRE(v <= 1.0f);
        prev = v;
    }
    CHECK(prev == 1.0f); // snaps exactly once close enough
}

TEST_CASE("ParamSmoother reaches ~63% after one time constant", "[smoother]")
{
    ParamSmoother s;
    s.prepare(48000.0, 0.01);
    s.snapTo(0.0f);
    s.setTarget(1.0f);
    float v = 0.0f;
    for (int i = 0; i < 480; ++i) v = s.next();
    CHECK(v == Catch::Approx(1.0 - std::exp(-1.0)).margin(0.01));
}

TEST_CASE("ParamSmoother snapTo jumps immediately and holds", "[smoother]")
{
    ParamSmoother s;
    s.prepare(44100.0, 0.05);
    s.snapTo(0.5f);
    CHECK(s.next() == 0.5f);
    CHECK(s.next() == 0.5f);
    CHECK(s.isSettled());
    s.setTarget(0.25f);
    CHECK_FALSE(s.isSettled());
}

TEST_CASE("ParamSmoother with a time constant under one sample jumps straight to the target", "[smoother]")
{
    ParamSmoother s;
    s.prepare(48000.0, 0.0);
    s.snapTo(0.0f);
    s.setTarget(0.75f);
    CHECK(s.next() == 0.75f);
    CHECK(s.isSettled());
}

TEST_CASE("ParamSmoother retargeting mid-stream continues from the current value", "[smoother]")
{
    ParamSmoother s;
    s.prepare(44100.0, 0.02);
    s.snapTo(0.0f);
    s.setTarget(1.0f);
    float before = 0.0f;
    for (int i = 0; i < 300; ++i) before = s.next();
    REQUIRE(before > 0.0f);
    REQUIRE(before < 1.0f);

    s.setTarget(-1.0f); // reverse direction in the middle of the ramp
    const float after = s.next();
    CHECK(after < before);                 // heads toward the new target...
    CHECK(before - after < 0.01f);         // ...from where it was: no jump
    CHECK(s.target() == -1.0f);
}

TEST_CASE("ParamSmoother is deterministic for an identical call sequence", "[smoother]")
{
    auto run = [] {
        ParamSmoother s;
        s.prepare(44100.0, 0.02);
        s.snapTo(-1.0f);
        std::vector<float> out;
        for (int i = 0; i < 4096; ++i) {
            if (i % 1000 == 0) s.setTarget(i % 2000 == 0 ? 2.0f : -0.5f); // retarget every 1000 samples
            out.push_back(s.next());
        }
        return out;
    };
    CHECK(run() == run());
}

# Tasks: svf-filter-ramp

Spec: `specs/svf-filter/spec.md` (SF-1, SF-2, SF-8, SF-10 modified; SF-11..SF-14 added). Design: `design.md`. Strict TDD on. Delivery: one PR, four code commits (refactor, feature, tests, test-gap cleanup) plus one SDD-docs commit. Review budget 800 lines (code + tests + README).

Conventions
- Test case style: `TEST_CASE("<sentence>", "[svf][SF-n]")` in `tests/test_svf_filter.cpp`, reusing `noise`, `bitEqual`, `allFinite`, `worstError`, `gridCoeffs`, `runMono`, `processStereo`. Existing cases are NOT modified.
- Tag every new case with all spec IDs it covers, e.g. `"[svf][SF-11][SF-2]"`.
- Verification set (V) after every commit, all must be green:
  - Core Debug: `cmake --build build --config Debug` then `ctest --test-dir build -C Debug --output-on-failure`
  - Core Release: `cmake --build build --config Release` then `ctest --test-dir build -C Release --output-on-failure`
  - Plugin build (header is included by core only, but confirm no break): `cmake --build build-plugin --config Debug --target NisyandanPlugin_Standalone NisyandanPlugin_VST3 nisyandan_plugin_tests` then `ctest --test-dir build-plugin -C Debug --output-on-failure`
  - Must include `core_links_no_juce` and zero `/W4 /WX` warnings.
- Mutation protocol: apply the mutant to `SvfFilter.h` only, rebuild Debug, run `ctest -R svf` (or the Catch2 tag filter), confirm the named test fails, then revert. Never commit a mutant.
- Out of scope (carried forward): compile-time fast-math guard chore. Do not add it here; note it again in the PR description.

---

## Commit 1: `refactor(core): extract SvfFilter tick` (~55 lines)

Goal: lock slice-1 behaviour with an oracle, then move the frame body into `tick` with identical output.

- [x] 1.1 RED/guard: add test "Settled output equals the slice-1 oracle in every mode" `[svf][SF-2][SF-3]`. Copy the current guarded recursion into the test file as `oracleRun(...)` (same expressions, order, guards as the header's frame body) and compare with `memcmp` over all modes, `fs` 48000, noise 4096 samples, 2 channels, chunks whole and 7.
  - Covers: SF-2 (settled behaviour unchanged), SF-3 (unchanged output).
  - Files: `tests/test_svf_filter.cpp`.
  - TDD note: this is a characterisation test and passes on the current header (GREEN from the start, documented as such). Its value is proven by the mutant in 1.3, not by a RED.
- [x] 1.2 Extract `tick(ChannelState&, const Run&, float)` as a private static in `Source/core/include/nisyandan/SvfFilter.h`, moving the frame body verbatim; `process` calls it. No other change.
  - Files: `Source/core/include/nisyandan/SvfFilter.h`.
- [x] 1.3 Mutation check (proves 1.1 is not vacuous): in `tick`, reorder the mix sum (`m1*v1 + m0*v0 + m2*v2`) -> test 1.1 must fail; revert. Second mutant: drop one guard (denormal flush) -> an existing SF-6 test or 1.1 must fail.
- [x] 1.4 Run V. All pre-existing cases unmodified and green.
  - Commit 1 constraint: test 1.1 lands before the refactor in history order, but both are in the same commit; verify locally by running 1.1 on the pre-extraction header first.

---

## Commit 2: `feat(core): add SvfFilter::setTarget coefficient ramp` (~280 lines)

Goal: add ramp state and `setTarget`. Code and the tests that need the real implementation share this commit; RED is recorded against a stub first.

### 2A. Stub and RED scaffolding

- [x] 2.1 Add stub `void setTarget(const SvfCoeffs& c, int) noexcept { setCoeffs(c); }` to the header (public, before real state exists). Build must be green (no existing test uses it).
  - Why: so new tests fail on assertions (behaviour), not on a missing symbol. Do not commit the stub alone; it is replaced in 2.12 inside the same commit.
- [x] 2.2 Add test helpers (no `TEST_CASE`) in `tests/test_svf_filter.cpp`:
  - `gainProbe(...)`: `g=1, k=2, m1=m2=0`, constant input 1.0, so output equals `m0` (exact literals).
  - `RampModel` (double, unguarded): events `{sample, coeffs, N}`, `a*(1-t) + b*t`, `t=(i+1)/N`, `v1 = (ic1 + g*(v0 - ic2))/(1 + g*(g+k))`, `v2 = ic2 + g*v1`, SF-5 clamp, reports peak state. Independent of `SvfFilter`.
  - `splitRun(...)`: runs a scheduled event list over chunk sizes so calls land on the same absolute samples.

### 2B. RED tests against the stub (each must fail on an assertion before the real code)

- [x] 2.3 "setTarget is noexcept and the class stays trivially copyable" `[svf][SF-1]` (new case; existing SF-1 case untouched). static_assert on `noexcept(f.setTarget(c, 1))`, `is_trivially_copyable_v`. RED before 2.1 exists (compile-level), GREEN on stub; this is the one allowed "symbol missing" RED, record it by running before 2.1.
  - Covers: SF-1 scenario "noexcept and trivial copy".
- [x] 2.4 "Gain probe ramps linearly and lands exactly" `[svf][SF-11]`: probe `m0` 0 to 1, N=4 -> `.25 .5 .75 1 1`. Also N=2, N=16 first/last values. RED (stub snaps: `1 1 1 1 1`).
  - Covers: SF-11 trajectory and landing.
- [x] 2.5 "Retarget starts from the current value" `[svf][SF-12]`: after 2 frames of 0->1 N=4, `setTarget(1.5, 4)` -> `.75 1 1.25 1.5`; two `setTarget` calls with no frame between keep the original start; model match on retarget (spec scenario: restart at value of sample 299, SF-3 tolerance, bit-exact vs one-call run). RED.
  - Covers: SF-12 "Retarget from current value".
- [x] 2.6 "Repeated identical target is a no-op" `[svf][SF-12]`: `setTarget(A,1000)` before each of 20 100-sample blocks equals one call bit-exactly, lands at sample 999; settled repeat bit-identical to no call. RED on mid-ramp trajectory (settled part is G).
  - Covers: SF-12 "Repeated identical target".
- [x] 2.7 "Non-positive and unit lengths equal setCoeffs; setCoeffs cancels a ramp" `[svf][SF-11][SF-2]`: N in {0, -1, INT_MIN, 1} bit-identical to `setCoeffs(T)`; mode ramp with equal g,k interpolates only m0..m2; `setCoeffs(T)` (same value as ramp target) and `N=0` mid-ramp cancel (Snap-cancels-ramp scenario: compare with copy at sample 300). Partly G on the stub.
  - Covers: SF-11 "Immediate and unchanged fields", SF-2 "Snap cancels a ramp".
- [x] 2.8 "Landing is bit-exact" `[svf][SF-11]`: A after `setTarget(T,N)` + N-1 noise samples, B = copy + `setCoeffs(T)`, then 4096 samples bit-equal, N in {1,2,16,1000}. Extra probe: `m0` 1e12 -> 0.1, N=49 to expose `N*(1.0/N) != 1`. G on stub; proven by mutant.
  - Covers: SF-11 "Landing is bit-exact".
- [x] 2.9 "reset and prepare cancel a ramp" `[svf][SF-2]`: LowPass->HighPass `setTarget(T,1000)`, 300 samples, `reset()` then impulse equals fresh filter with `setCoeffs(T)`; `setTarget` mid-ramp then `prepare()` gives bit-exact pass-through. G on stub (stub has no ramp); proven by mutant.
  - Covers: SF-2 "Reset mid-ramp jumps to target", "Prepare cancels ramp".
- [x] 2.10 "Null channels advance the ramp, early-return calls do not" `[svf][SF-2]`: all-null and one-null calls advance by `numSamples` (one-null keeps that channel's state untouched); `numSamples` 0/-1, `numChannels` 0, null `channels` do not advance. RED.
  - Covers: SF-2 "Empty and null arguments" (ramp part).
- [x] 2.11 Model-match, SF-8 and SF-10 tests:
  - "Ramp output matches the double model on grid G" `[svf][SF-11][SF-3]`: fs 48000, fc 100/8000, Q 0.707/10, all modes, N in {16,1000}, 4096 noise, one call. RED.
  - "Huge ramp length stays finite and near the start" `[svf][SF-11]`: `INT_MAX`, 65536 noise, `|y - yStart| <= 1e-3*max(1,max|yStart|)`, start/target `g` similar (1 kHz vs 2 kHz). Passes on stub only if not tuned; bounds are G.
  - "Ramps are independent of chunk size" `[svf][SF-8]`: fs {44100,48000,96000}, all modes, 2 ch, 8192 samples, `setTarget(A,3000)`@0, `setTarget(B,1500)`@1000, `setCoeffs(C)`@2000, `setTarget(D,600)`@5000, chunks 1/7/512/4096 split at event samples, bit-equal vs whole. G on stub.
  - "An invalid target ramps to pass-through" `[svf][SF-10][SF-11]`: every invalid X from the Flat-response list; settled and mid-ramp (retarget at sample 200 of a valid ramp), LowPass fc 1000 Q 10, `setTarget(X,512)`, 4096 full-scale noise: finite, matches model with target `SvfCoeffs{}`, bit-exact pass-through from sample 511 after the call. RED.
  - Covers: SF-11 "Matches the ramp model", "Huge length"; SF-8 "Chunk sizes during ramps"; SF-10 "Invalid target ramps to pass-through".
- [x] 2.12 Record RED: run Debug `ctest -R svf` on the stub, capture the list of failing cases (expected: 2.4, 2.5, 2.6, 2.10, 2.11 model + invalid; 2.3 pre-stub). Record in the apply progress notes. Do not commit the stub.

### 2C. GREEN implementation

- [x] 2.13 Replace the stub in `SvfFilter.h` with the design implementation:
  - Members: `start_`, `target_`, `invLength_`, `length_`, `pos_`; invariant `pos_ == length_ => run_ == derive(target_)`.
  - `sanitised`, `same` (5-field `==`), `snap`, `rampValue` (closed form `a + t*(b - a)`, `t = pos_*invLength_`, landing branch returns `target_`).
  - `prepare` -> `state_ = {}; snap(SvfCoeffs{})`; `reset` -> `state_ = {}; snap(target_)`; `setCoeffs` -> `snap(sanitised(c))`.
  - `setTarget` order: sanitise, `N <= 0` snap, `same` no-op, snapshot `start_ = rampValue()`, set target/length/invLength/pos.
  - `process`: ramp loop with `++pos_` then `run_ = derive(rampValue())`, then settled loop; early returns unchanged; ramp advances for null channels.
  - Header comment: ramp semantics, octave-smoothing caveat near `0.49*fs`.
  - Files: `Source/core/include/nisyandan/SvfFilter.h`.
- [x] 2.14 Run V; all of 2.3-2.11 and every existing case green in Debug and Release.
- [x] 2.15 Mutation checks (each must turn a named test red, then revert):
  - M1 accumulator: replace closed form with `current_ += step_` -> 2.8 (N=49 probe) and/or 2.11 model/chunk tests fail.
  - M2 last-frame landing: remove the `pos_ >= length_` landing branch (evaluate `t = 1`) -> 2.8 with `m0` 1e12 -> 0.1, N=49 fails.
  - M3 `N <= 0` priority: check `same` before `rampSamples <= 0` -> 2.7 (same target + N=0 mid-ramp) fails.
  - M4 same-target no-op: remove the `same` check -> 2.6 fails.
  - M5 snapshot-on-retarget: overwrite `target_` before `start_ = rampValue()` -> 2.5 fails.
  - M6 reset mid-ramp: omit the cancel in `reset()` (keep `pos_`/`length_`) -> 2.9 fails; same for `prepare()`.
  - M7 null-channel advance: skip ramp advance when all channels null (or advance only per active channel) -> 2.10 and the SF-8 chunk test fail.
  - M8 restart `pos_` per `process` call -> 2.11 chunk-size test fails.
- [x] 2.16 README: update status lines 11-13 to state ramping is in (`setTarget`), ~5 lines. Files: `README.md`.
- [x] 2.17 Commit as `feat(core): add SvfFilter::setTarget coefficient ramp` (delivered as 01303f2).

---

## Commit 3: `test(core): ramp stability and zipper reduction` (~100 lines)

Goal: stability and zipper tests. Code is unchanged here (tests only), so RED must be proven by reverting to the stub or by mutation, not by a failing build.

- [x] 3.1 Model-first checks (scratch, not committed): with the `RampModel`, confirm peak state < 1e6 and `|y| <= 1e3` for the SF-13 grid with noise; if 1e3 is too tight derive a bound from the energy limit (design Stability), do not tune to the output. Confirm zipper ratios 0.21 / 0.15 / 0.15 at `T0` = 4809.
- [x] 3.2 Add "Extreme alternating retargets stay finite and bounded" `[svf][SF-13]`: fs on grid, all modes, `res` 1, fc alternating 5 and `0.49*fs`, full-scale noise and unit step, 65536 samples, `setTarget` alternating A/B every 1, 3, 16, 1000 samples with N in {1, 2, 16, 1000}; assert finite and `|y| <= 1e3`. Beyond spec: `worstError <= 1e-5` against the unguarded model and model peak state < 1e6 (guard not involved).
  - Covers: SF-13 "Extreme alternating retargets".
  - RED/mutant: flip sign of `v3` in `tick` -> test fails; also the model comparison fails on the stub (stub snaps). Revert.
- [x] 3.3 Add "Ramps reduce the zipper metric against a snap" `[svf][SF-14]`: fs 48000, 1 kHz sine, amplitude 0.5, `Q` 0.707, 4809 settled samples then change at `T0` = 4809 (common to all cases), N = 512, window `[T0, T0 + N + 512)`, `D = max |y[n]-y[n-1]|`; require `D(ramp) <= 0.5*D(snap)` and `D(ramp) <= 0.15` for: HighPass fc 500->8000; BandPass fc 1000 res 0->1; LowPass->HighPass at fc 1000.
  - Covers: SF-14 "Cutoff, resonance and mode changes".
  - RED: run it against the stub during commit 2 work (ratio is 1, fails `<= 0.5`); record the result. In the committed history it lands green with the real implementation; document the recorded RED in apply notes. Mutant: replace ramp with snap in `setTarget` (stub) -> fails.
- [x] 3.4 Run V (Debug and Release). Commit as `test(core): ramp stability and zipper reduction` (delivered as 86bd21a).
- [x] 3.5 Batch 4 (test-only, committed as `3ea9064`): close verify W-1..W-4 and S-1, S-2 with five new cases plus an extended oracle case and a `perSampleRamp` helper; survivors M04, M07, M09a/b/e, M11a/b, M35, M38 now killed. S-3, S-4 skipped (optional).

---

## Commit 4 (separate): `docs: archive svf-filter-ramp and promote main specs`

- [x] 4.1 Commit the SDD artifacts (proposal, spec, design, tasks, verify and archive reports) together with the archive move and the promoted main specs, as `docs: archive svf-filter-ramp`. Not counted against the 800-line review budget.

---

## Spec coverage map

| Spec | Tasks |
|---|---|
| SF-1 | 2.3 |
| SF-2 | 1.1, 2.7, 2.9, 2.10 |
| SF-8 | 2.11 (chunk ramps) |
| SF-10 | 2.11 (invalid target) |
| SF-11 | 2.4, 2.7, 2.8, 2.11 |
| SF-12 | 2.5, 2.6 |
| SF-13 | 3.2 |
| SF-14 | 3.3 |
| SF-3..SF-7, SF-9 | existing cases, unmodified, run in every V |

Parallelism: all tasks are sequential in commit order (single writer, one header). Inside commit 2, tests 2.4-2.11 are independent of each other and can be written in any order, but all follow 2.1-2.2 and precede 2.13.

## Review Workload Forecast

| Part | Expected lines |
|---|---|
| Code (`SvfFilter.h`) | ~60-70 |
| Tests (`test_svf_filter.cpp`, helpers included) | ~330-370 (design: ~215-355; slice-1 overshoot 65% risk) |
| README | ~5 |
| Review total (code + tests + README) | ~400-450 (design estimate ~435) |
| SDD docs (separate commit, not budgeted) | proposal, spec, design, tasks |

- Chained PRs recommended: No
- 800-line budget risk: Low (even with the +65% test overshoot the total is about 450-500)
- 400-line guideline risk: Medium (slightly above; mitigated by three reviewable commits)
- Decision needed before apply: No
- Out of scope, carried forward: fast-math guard chore (separate change, preferably landed first; mention in PR description).

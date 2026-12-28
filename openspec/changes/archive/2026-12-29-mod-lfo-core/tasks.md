# Tasks: mod-lfo-core

> **Scope change (maintainer decision):** S&H and the seed are deferred to the follow-up change `mod-lfo-sample-hold`. LFO-10 and LFO-11 are reserved for it; spec ids LFO-1..LFO-9, LFO-12, LFO-13 stay. "Commit 2" (tasks 2.1-2.14) is the deferred S&H commit and is DEFERRED in full, and the S&H parts of 1.12-1.17, 3.1 and the coverage map (LFO-2 2.6, LFO-8 and LFO-9 2.7, LFO-10, LFO-11, LFO-12 and LFO-13 2.8) are DEFERRED too. Shipped: `SampleAndHold = 5` reserved (evaluates as Sine), `setSeed` stores a seed with no effect.
>
> **Size exception (accepted by the maintainer):** measured sizes: commit 95736d7 = 869 lines, the test commit 352b854 = 132 lines (+116/-16), the cleanup commit 1bc97e2 = 45 lines (+41/-4); branch total +1007/-1 (~1000), over the 800 budget. In these historical documents "commit 2" (tasks 2.x) refers to the deferred S&H commit, not to 352b854. Why: `Lfo.h` is ~140 lines; the tests are data-heavy and back a 43-mutant suite. Task 1.22's ~590-line checkpoint was exceeded and resolved by this exception rather than by a chained PR.

Spec: `specs/mod-lfo/spec.md` (LFO-1..LFO-13, authoritative). Design: `design.md` including its "Spec alignment addendum". Strict TDD on. Delivery: single PR (default), three code commits plus one SDD-docs commit. Review budget 800 changed lines (code + tests + README; SDD docs excluded).

Where design and spec differ, the spec wins: setter is `setRateHz` (not `setRate`), enumerator is `SampleAndHold` (not `SampleHold`), `phase()` and `cycle()` accessors exist, defaults are rate 1 Hz / Sine / width 0.5 / offset 0 / seed 0 / cr 1500, the long-run test is 3 Hz at 1500 Hz over 1e7 ticks (not the design's 7 Hz / 9,999,750 ticks), and exact edge ticks are tested only on dyadic grids D (cr 1024, 4 Hz) and C (cr 100, 25 Hz clamp).

## Conventions

- File: `tests/test_lfo.cpp`, registered in `tests/CMakeLists.txt` (before `test_param_smoother.cpp`). Header: `Source/core/include/nisyandan/Lfo.h` (namespace `nisyandan`, header-only).
- Case style: `TEST_CASE("LFO-n <sentence>", "[lfo][LFO-n]")`. Tag every case with all requirement ids it covers, e.g. `"[lfo][LFO-2][LFO-10]"`. Existing test files are not modified.
- Running only these cases: `build/tests/Debug/nisyandan_tests.exe "[lfo]"` (and `build/tests/Release/nisyandan_tests.exe "[lfo]"`). ctest names are Catch2 test names, so `ctest -R lfo` may not match the `LFO-n ...` names (case-sensitive and the names start with `LFO-`); apply must discover the working filter (for example `ctest -R "LFO-"` or `ctest -N`) and record it in the apply notes.
- Verification set V (all green after every commit):
  - Core Debug: `cmake --build build --config Debug` then `ctest --test-dir build -C Debug --output-on-failure`
  - Core Release: `cmake --build build --config Release` then `ctest --test-dir build -C Release --output-on-failure`
  - Plugin: `cmake --build build-plugin --config Debug --target NisyandanPlugin_Standalone NisyandanPlugin_VST3 nisyandan_plugin_tests` then `ctest --test-dir build-plugin -C Debug --output-on-failure`
  - Includes `core_links_no_juce`; zero `/W4 /WX` warnings; no JUCE include in `Lfo.h`.
- Mutation protocol: apply the mutant to `Lfo.h` only, rebuild Debug, run the `[lfo]` filter, confirm the named test fails, revert. Never commit a mutant. Record each mutant id and the failing case in the apply notes.
- Test-side independent models (live in `test_lfo.cpp`, MUST NOT call `Lfo`):
  - `IntPhase`: integer phase model. Tick `n` has numerator `n*R + O` over denominator `D`; quotient gives cycle, remainder gives phase, no accumulated error. No `long double` reliance for position (MSVC `long double` equals `double`); `long double`/`double` only for `sin`.
  - `Sm64`: sequential SplitMix64 generator (`state += 0x9E3779B97F4A7C15`, then mix), plus counter form `hash(seed, k)`; both checked against the published vectors (LFO-10 tables) before any `Lfo` comparison. Mapping `(float)((double)(h >> 40) * 2^-23 - 1)`.
  - `modelShape(shape, p, width)`: shape formulas written in a different form from production (triangle as `1 - 4*|q - 0.5|` with `q = frac(p + 0.25)`; saw via `frac`; sine via `sinl`).
  - Helpers: `bitEqual` (`memcmp`), `allFinite`, `inRange`, `runTicks`, `runChunks` (chunk sizes, with events landing on absolute ticks), `makeLfo(cr, rate, shape, ...)`.
- RED mechanics: a local, uncommitted stub of `Lfo.h` with the full API: setters do nothing, `value()`/`tick()` return `2.0f` (no valid output equals it), `process` fills `2.0f`, `phase()` returns `2.0`, `cycle()` returns `UINT64_MAX`. Each shape not yet implemented keeps returning `2.0f`. The stub is never committed; tests and the real header share a commit. The first case (API `static_assert`) is a compile-level RED before the header exists: record it as compile-level, not as an assertion failure. Cases that pass on the stub or without the feature are marked G (guard) and must be proven by the named mutant.
- Out of scope, carried forward: compile-time fast-math / fp-contract guard chore (separate change; the header only documents the IEEE requirement). Mention again in the PR description.

---

## Commit 1: `feat(core): add Lfo phase accumulator and continuous shapes` (~370 lines; design tests 1-10)

Goal: class with phase, cycle counter and accessors, five non-S&H shapes (Sine, Triangle, SawUp, SawDown, Square), sanitising, lifecycle, `value()`/`tick()`/`process()`, CMake registration. Enum value 5 (`SampleAndHold`) is declared (it is part of the permanent enum and LFO-1) but evaluates as the unknown-shape fall-through (Sine) until commit 2.

Note on design deviation: the design places the cycle counter in commit 2. Here the `cycle_` member, `cycle()`, `++cycle_` in `advance` and `retrigger()` incrementing it are part of commit 1 because LFO-2/3/4/9 tests on the exact grids read `cycle()`; only the S&H index use of the cycle is deferred.

### 1A. Scaffolding and API

- [x] 1.1 Create `tests/test_lfo.cpp` with the models and helpers above, register it in `tests/CMakeLists.txt`. Add case "LFO-1 API is noexcept, trivially copyable and has the permanent enum values" `[lfo][LFO-1]` (`static_assert` on `noexcept` of every public member including `phase()`/`cycle()`, `is_trivially_copyable_v<Lfo>`, enum underlying type `int`, values 0..5 in order).
  - RED (compile-level): fails to build before `Lfo.h` exists. Record honestly as compile-level. Then add the local stub; the case compiles and passes (static_assert), so it is G afterwards; proven by mutant L1 below (drop one `noexcept`).
  - Covers: LFO-1 "noexcept and trivial copy". Files: `tests/test_lfo.cpp`, `tests/CMakeLists.txt`, `Source/core/include/nisyandan/Lfo.h`.
- [x] 1.2 Add case "LFO-1 value() is const and equals the next tick; copies continue identically" `[lfo][LFO-1]` (137 ticks at cr 1500, 7.3 Hz, offset 0.2, seed 5, each of the five commit-1 shapes, 3 `value()` then `tick()`, `phase()`/`cycle()` unchanged; copy runs 1000 ticks bit-exact). Compare one run to the model first so two equally wrong outputs cannot pass.
  - RED on stub: `phase()` sentinel / model comparison fails (stub returns 2.0 and wrong phase). The value/tick equality part is G; mutant L2 (value mutates state) proves it.
  - Covers: LFO-1 "value() is const...", "Copy continues identically".
- [x] 1.3 Add case "LFO-1 core stays JUCE-free" is covered by existing `core_links_no_juce`; no new case. Run it in V (LFO-1 "No JUCE").

### 1B. Phase, tick order, drift on exact grids (RED)

- [x] 1.4 Case "LFO-4 Dyadic grid D is exact" `[lfo][LFO-4]`: cr 1024, 4 Hz, `reset()`, 4096 ticks, after tick `n`: `phase() == (n mod 256)/256` and `cycle() == n/256` with `==`, every `n`. RED on stub (sentinel phase).
  - Covers: LFO-4 "Dyadic grid is exact".
- [x] 1.5 Case "LFO-5 Return then advance" `[lfo][LFO-5]`: grid D, SawUp, four ticks equal `-1.0f`, `-1+2/256`, `-1+4/256`, `-1+6/256` (floats of exact doubles), `phase()` after tick 4 is exactly `4/256`. RED.
  - Covers: LFO-5 "Return then advance".
- [x] 1.6 Case "LFO-5 Rate change keeps phase and first affects the next tick's value" `[lfo][LFO-5]`: grid D SawUp, 10 ticks, `setRateHz(8)` before tick 10; `phase()` immediately `10/256` bit-exact, tick 10 returns `2*(10/256)-1`, `phase()` after is `12/256`, tick 11 returns `2*(12/256)-1`. Also "No jump on rate automation" (sine, cr 1500, rate changes at ticks 100/211/523 among 0.5, 3, 17, 50; phase delta equals the increment in force; `|v[n+1]-v[n]| <= 2*pi*(50/1500)+1e-6`) and "Zero rate resumes from the held phase" (3 Hz, 123 ticks, rate 0 for 500 ticks, back to 3: outputs and phase held, then 0.002 per tick within 1e-9). RED.
  - Covers: LFO-5 all four scenarios.
- [x] 1.7 Case "LFO-2 Defaults" `[lfo][LFO-2]`: fresh `Lfo`: first tick `== 0.0f`, `phase() == 0.0`, `cycle() == 0`; after 1500 ticks one cycle elapsed within 1e-9. RED (stub returns 2.0f).
  - Covers: LFO-2 "Defaults".

### 1C. Shapes (RED per shape)

- [x] 1.8 Case "LFO-6 Phase-0 values per shape" `[lfo][LFO-6]`: after `reset()`, `retrigger()`, `setPhase(0)`, `value()`: Sine and Triangle `== 0.0f` (+0 or -0), SawUp `-1.0f`, SawDown `+1.0f`. RED per shape (implement one shape at a time; record the order).
- [x] 1.9 Case "LFO-6 Shapes match the model over cycles" `[lfo][LFO-6]`: cr 1024 / 4 Hz and cr 1500 / 7.3 Hz, offset 0, 10 cycles, each of Sine, Triangle, SawUp, SawDown within 1e-6 of the model at the `IntPhase` model phase. RED per shape. G part: float-phase mutant is not caught here at these lengths; it is proven in commit 3.
- [x] 1.10 Case "LFO-6 Triangle and saw are piecewise linear; sine symmetry points" `[lfo][LFO-6]`: grid D, 256 ticks; triangle at ticks 64/128/192 is +1/0/-1 within 1e-6; second differences 0 except ticks 63..65, 127..129, 191..193; saw differences `+2/256`/`-2/256` except at the wrap; sine 0, +1, 0, -1 at phases 0, 0.25, 0.5, 0.75. RED. Mutant S2 (triangle shifted by 0.25) fails here.
  - Covers: LFO-6 all four scenarios.
- [x] 1.11 Case "LFO-7 Square: phase 0, edge, duty and width clamp" `[lfo][LFO-7]`: width 0.5 grid D: ticks 0..127 `+1.0f`, 128..255 `-1.0f` (boundary p = 0.5 gives -1); duty widths 0.05, 0.1, 0.3125, 0.5, 0.75, 0.95 give `ceil(256*width)` `+1` ticks per cycle over 20 cycles, and cr 1500 / 7.3 Hz over 1000 cycles within one tick per cycle; width clamp table (`-1, 0, 0.01, 0.05, 0.95, 0.99, 1, 7, -inf, +inf, NaN` -> 13, 13, 13, 13, 244, 244, 244, 244, 13, 244, 128); cr 1378, 1500, 44100/32 with 50 Hz and widths 0.05/0.95 show both halves each cycle for 10 cycles. RED. Mutants S3 (`<=` for `<`, width 0.25 on grid D) and W1 (change clamp limits/NaN fallback) fail here.
  - Covers: LFO-7 all four scenarios.

### 1D. Offset, setPhase, lifecycle (RED)

- [x] 1.12 Case "LFO-8 Phase offset at evaluation" `[lfo][LFO-8]`: grid D, offsets 0, 0.25, 0.5, 0.75, 0.125, -0.25, 1.25, 5.5, each non-S&H shape, 256 ticks, compare with model at `wrap(p_n + offset)` (continuous 1e-6, Square exact); state-untouched check for offsets 0.3, 7.9, -2.2, NaN, +inf (`phase()`/`cycle()` bit-exact before and after); "Wrap at the top" (offset 0.75 SawUp: tick `n` equals saw of `((n+192) mod 256)/256` exactly, tick 63 `2*(255/256)-1`, tick 64 `-1`); "Offset sum rounding to 1" (`setPhase(1 - 2^-53)` plus offsets that round the sum to 1.0: output in [-1, 1], effective cycle `cycle + 1`, checked via a Square/Saw legal value now and via S&H in commit 2). RED.
  - Mutants: `>` for `>=` in `value()` offset wrap (visible in "Wrap at the top" and "rounding to 1"); offset wrap `o - floor(o)` mapping of 1.0 removed.
  - Covers: LFO-8 scenarios except "Offset steps S&H" (commit 2).
- [x] 1.13 Case "LFO-9 setPhase wrapping, extremes, value at new phase" `[lfo][LFO-9]`: 0, 0.5, 1, -0.25, 2.5, -1e-20, -0.0, 1e300, -1e300, NaN, +inf, -inf give `0, 0.5, 0, 0.75, 0.5, 0, 0, [0,1), [0,1), 0, 0, 0`; `setPhase(1 - 2^-53)` keeps it bit-exact through one tick at rate 0 with legal output; grid D `setPhase(0.3125)` each continuous shape and Square equal model at 0.3125 then next tick at `0.3125 + 1/256`; `cycle()` unchanged by `setPhase` (S&H "Cycle kept" is commit 2). RED (G for NaN/inf rows; mutant remove 1.0-to-0 mapping proves the `-1e-20` row).
  - Covers: LFO-9 "Wrapping", "Largest phase below 1 is kept", "Value at the new phase".
- [x] 1.14 Case "LFO-2 Lifecycle: reset, prepare, retrigger, setters" `[lfo][LFO-2]`: "Reset keeps settings" (Square, width 0.25, offset 0.3, 5 Hz, seed 9, 700 ticks, `reset()`, 700 ticks equal a fresh `Lfo` bit-exact); "Prepare keeps settings and resets" (`prepare(1500)`: phase 0.0, cycle 0, same ticks); "Retrigger on continuous shapes" (phase 0.4, `retrigger()`: phase 0.0, cycle +1, next tick the phase-0 value); setters change only their own field and none changes the cycle (`setPhase` is the only phase mutator); "Process no-op" (`process(nullptr, 64)`, `process(buf, 0)`, `process(buf, -1)`: buf and state unchanged). RED; "Process no-op" is G, proven by mutant P1 (advance on a no-op call).
  - Covers: LFO-2 scenarios except the S&H ones ("Reset replays", "Retrigger moves to the next S&H value", "Retrigger with offset repeats once": commit 2).

### 1E. Rate and control-rate sanitising (RED)

- [x] 1.15 Case "LFO-3 Rate clamp and control-rate sanitising" `[lfo][LFO-3]`: grid C (cr 100) with requests 26, 1e9, 1e308, +inf: after `n` ticks (1..40) `phase() == (n mod 4)/4`, `cycle() == floor(n/4)`, values in [-1, 1]; hold for NaN, -1, -1e308, -inf, 0 (phase bit-exact `0.3`, cycle 0, all outputs equal the first); maximum scales with cr in {1, 4, 100, 1000, 1500, 1e9}, request 1000 Hz, 4000 ticks, position equals `n*min(50, 0.25*cr)/cr` within 1e-9 (exactly 0.25 per tick for cr <= 200); "Prepare re-applies the clamp" (`setRateHz(50)`, `prepare(100)`, 8 ticks at 0.25, `prepare(1500)` at 50/1500); "Invalid control rate" (NaN, +inf, -inf, 0, 0.5, -3, 1e9*1.0001, 1e308 fall back to 1500: 3 Hz position `n*3/1500` within 1e-9; valid boundaries `prepare(1.0)` gives 0.25 per tick, `prepare(1e9)` gives `n*3/1e9`). RED.
  - Mutants: change each limit (1, 1e9, 50, 0.25) and each fallback (1500, NaN/-inf/+inf rate handling); `prepare` skips re-clamp; `prepare` resets settings.
  - Covers: LFO-3 all five scenarios.

### 1F. Block splitting and robustness (partly G)

- [x] 1.16 Case "LFO-12 Block-size independence" `[lfo][LFO-12]`: cr in {1500, 44100/32, 1024}, five commit-1 shapes, offset 0.37, width 0.2, 5000 ticks; per tick vs `process` chunks 1, 7, 64, 512 (last short) bit-exact plus final `phase()`/`cycle()`; `setRateHz` before absolute ticks 1234 and 2500, `retrigger()` before 777 and `setPhase(0.6)` before 3000, with chunk boundaries placed so calls land on those ticks; "Process equals repeated tick" (`process(buf, 1000)` vs 1000 ticks on a copy). One run compared with the model first. G on stub (stub returns 2.0 consistently); proven by mutants B1 (block-split state: `process` caches the increment or phase across a call) and P2 (process advances one extra at buffer end).
  - Covers: LFO-12 all four scenarios (S&H shape joins the shape loop in commit 2).
- [x] 1.17 Case "LFO-13 Robustness input matrix" `[lfo][LFO-13]`: one `Lfo` per shape (five plus `static_cast<LfoShape>(99)` and `-1`), each bad input from the table applied in turn then all together (`setRateHz` NaN, +inf, -inf, -1, 0, 1e308, denorm_min, 1e9; `prepare` NaN, +inf, -inf, 0, 0.5, 1, 1e9, 1e9*1.001, 1e308, -1; `setPhaseOffset` NaN, +inf, -inf, -1e308, 1e308, -3.7, 2.2; `setPulseWidth` NaN, +inf, -inf, -1, 0, 1, 1e308; `setPhase` NaN, +inf, -inf, -1e308, 1e308, -1e-20; `setShape` 99, -1; `setSeed` 0, 1, UINT64_MAX, 0x8000000000000000), then `value()`, 2000 `tick()`, 2000 `process()`: every output finite and in [-1, 1], `phase()` in [0, 1) after every call. Add "Unknown shape acts as sine" (99 vs `Sine`, 5000 ticks bit-exact) and "Sanitised value equals the neutral value" (NaN offset vs 0, +inf `setPhase` vs `setPhase(0)`, NaN width vs 0.5, bit-exact). RED for the unknown-shape rows (stub returns 2.0f), G for the finite/range sweeps; mutant U1 (unknown shape returns 0) and removing the NaN-offset fallback prove them. Seed extremes ("Seed extremes") moves to commit 2.
  - Covers: LFO-13 "Input matrix", "Unknown shape acts as sine", "Sanitised value equals the neutral value".

### 1G. GREEN and closure

- [x] 1.18 Record RED: with the local stub, run `build/tests/Debug/nisyandan_tests.exe "[lfo]"` and record which cases fail (expected: 1.2, 1.4..1.15, 1.17 unknown-shape rows) and which are G (1.1 after stub, 1.16, part of 1.2, part of 1.17). Note the compile-level RED of 1.1 separately.
- [x] 1.19 Implement `Lfo.h` per the design algorithm, with spec changes: `LfoShape : int` values `Sine 0, Triangle 1, SawUp 2, SawDown 3, Square 4, SampleAndHold 5`; members `requestedHz_`, `controlRate_`, `inc_`, `phase_`, `offset_`, `width_`, `cycle_`, `seed_`, `shape_`; `setRateHz`, `setPhase`, `wrap01`, `updateIncrement`, `advance`, `value`, `tick`, `process`, `phase()`, `cycle()`; `prepare` sanitises (1500 fallback outside [1, 1e9]); `retrigger` sets phase 0 and `++cycle_` (unsigned wrap). Header comment: IEEE requirement (no `/fp:fast`, `-ffast-math`), aliasing at control rate, edges quantised to one tick and possibly one tick late at inexact rates, seeding two LFOs differently, retrigger-with-offset repeats once, last-tick-completed retrigger skips an unheard index, `std::sin` bit-exact only within one build.
  - Files: `Source/core/include/nisyandan/Lfo.h`.
- [x] 1.20 Run V (Debug and Release core, plugin Debug, `core_links_no_juce`, zero warnings). Run `[lfo]` in Debug and Release.
- [x] 1.21 Mutation checks, each must fail at least one named case then revert:
  - L1 drop one `noexcept` -> 1.1 (compile error).
  - L2 `value()` mutates state / advances -> 1.2, 1.14.
  - Phase: advance before returning -> 1.5; `phase_ = 0` on wrap -> 1.4, 1.15 (grid C exact phases); float phase (`float phase_`) -> 1.4 or 1.15 exactness; remove `++cycle_` -> 1.4; `>` for `>=` in `advance` -> 1.4 (exact wrap at grid D tick 256); `>` for `>=` in `value()` offset wrap -> 1.12.
  - Shapes: swap SawUp/SawDown -> 1.8; triangle shifted by 0.25 -> 1.10; `<=` for `<` in square -> 1.11; unknown shape returns 0 -> 1.17; Triangle branch thresholds 0.25/0.75 changed -> 1.9, 1.10.
  - Lifecycle: `retrigger` without `++cycle_` -> 1.14; `reset` keeps cycle -> 1.14; `setPhase` clears cycle -> 1.13; `setRateHz` clears phase -> 1.6; `prepare` skips clamp / resets settings -> 1.15, 1.14.
  - Sanitising: change each limit and each fallback (rate max 50 and 0.25*cr, cr bounds 1 and 1e9, cr fallback 1500, width 0.05/0.95/0.5, offset/phase non-finite -> 0); remove 1.0-to-0 mapping in `wrap01` -> 1.13, 1.12.
  - Process: advance on no-op call -> 1.14; extra advance at buffer end, split-dependent state -> 1.16.
- [x] 1.22 Measure the diff: run a diff count of code + tests + README after the commit. If it exceeds ~590 changed lines, apply the cut line (see Review Workload Forecast) before starting commit 2. Commit as `feat(core): add Lfo phase accumulator and continuous shapes`. Resolved: measured 869 lines for commit 1 and 132 for commit 2 (branch total +1007/-1 in four files); the ~590 checkpoint was exceeded and accepted by the maintainer size exception, not by a chained PR. Commits 95736d7, 352b854 and 1bc97e2.

---

## Commit 2: `feat(core): add Lfo sample-and-hold and seed` (DEFERRED: moved to follow-up change `mod-lfo-sample-hold`; maintainer decision, size exception recorded for this PR) (~140 lines; design tests 11-13)

Goal: `SampleAndHold` value from `hash(seed, k)`, `setSeed`, S&H index semantics in lifecycle, README status. Skipped entirely if the cut line fires (then moves to a follow-up PR).

### 2A. RED tests (stub: `SampleAndHold` still returns Sine; `randomAt` is a stub returning `2.0f`)

- [ ] 2.1 DEFERRED to mod-lfo-sample-hold: Case "LFO-10 Model matches the published hashes" `[lfo][LFO-10]`: test-side `Sm64` for seeds 0, 1, 0x123456789ABCDEF0, outputs 0..4 equal the 15 vector constants; counter form equals sequential form for `k` in 0..1000. Pure model test (no `Lfo`): GREEN from the start, documented as a G model self-check; its value is that every later `Lfo` comparison is trusted. Prove non-vacuity by temporarily corrupting one constant in the model and observing failure (not an `Lfo` mutant).
  - Covers: LFO-10 "Model matches published hashes".
- [ ] 2.2 DEFERRED to mod-lfo-sample-hold: Case "LFO-10 Lfo outputs equal the vectors" `[lfo][LFO-10]`: S&H offset 0, each seed via `setSeed`, `reset()`, `value()` at `k` = 0 and after each `retrigger()` for `k` = 1..4 equal `(float)v(seed, k)` bit-exact, and for `k` = 0..2 equal `static_cast<float>` of the literal doubles in the second table; "Vectors through the wrap" (seed 0, grid D, ticks 0, 256, 512, 768, 1024 for `k` = 0..4); "Seed 0 is valid and default" (fresh `Lfo` set to S&H: `value() == static_cast<float>(0.7666215896606445)`); "Range" (1e6 cycles via model and via `Lfo` on grid C, finite and in [-1, 1]; note: `process` into a buffer, no assertion inside the loop). RED (stub).
  - Mutants prove it: change each hash constant and shift (`0x9E3779B97F4A7C15`, `0xBF58476D1CE4E5B9`, `0x94D049BB133111EB`, shifts 30/27/31/40), `>> 41` for `>> 40`, `k` for `k + 1`, 53-bit mapping form.
  - Covers: LFO-10 "Lfo outputs equal the vectors", "Vectors through the wrap", "Range", "Seed 0 is valid and default".
- [ ] 2.3 DEFERRED to mod-lfo-sample-hold: Case "LFO-11 S&H holds per cycle, is deterministic per seed, seeds differ" `[lfo][LFO-11]`: "Constant within a cycle" (seed 0, grid D, 20 cycles: 256 values bit-exact equal per cycle, change at tick `256*c`, consecutive values differ); "Deterministic per seed" (seed 42, per tick vs `process` chunks, 10000 ticks, repeats after `reset()`); "Different seeds differ" (`k` = 0..4 pairwise across the three seeds, at least 62 of 64 differ between seeds 0 and 1). RED.
- [ ] 2.4 DEFERRED to mod-lfo-sample-hold: Case "LFO-11 Seed change keeps position; seed change mid-hold; shape switch" `[lfo][LFO-11]`: seed 0 at cycle 5, stored phase 0.7 (5*256+179 ticks on grid D), `setSeed(1)`: `phase()`/`cycle()` bit-exact unchanged, `value()` equals `(float)v(1, 5)`, next tick same value; mid-hold `setSeed(1)` holds new-seed value to the wrap then next-cycle new-seed value; `setShape(Sine)` then back keeps phase/cycle and the S&H value. RED. Mutant: `setSeed` clears cycle fails here.
- [ ] 2.5 DEFERRED to mod-lfo-sample-hold: Case "LFO-11 Distribution" `[lfo][LFO-11]`: seeds 0, 1, 0x123456789ABCDEF0, grid C (4 ticks per cycle), one sample at tick `4c`, `c < 100000`: `|mean| <= 0.01`, stddev in [0.55, 0.60], all in [-1, 1]. G-ish on the stub only if tuned; proven by the hash mutants above (statistical bound is not the primary detector; do not tune the bounds to the output).
- [ ] 2.6 DEFERRED to mod-lfo-sample-hold: Case "LFO-2 S&H lifecycle: reset replays, retrigger index, retrigger with offset" `[lfo][LFO-2][LFO-10]`: "Reset replays" (seed 7, cr 1500, 50 Hz, 5000 ticks, `reset()`, 5000 ticks equal fresh); "Retrigger moves to the next S&H value" (seed 0, `value()`, `retrigger()` twice: values equal model `k` = 0, 1, 2, `cycle()` 0, 1, 2, pairwise different); "Retrigger with offset repeats once" (offset 0.5, stored phase 0.6 effective cycle `c+1`, `retrigger()`: value equal before and after, next cycle change at stored phase 0.5). RED. Mutants: `retrigger` without `++cycle_`, `reset` keeps cycle.
- [ ] 2.7 DEFERRED to mod-lfo-sample-hold: Case "LFO-8/9 S&H with offset, setPhase and rounding" `[lfo][LFO-8][LFO-9]`: "Offset steps S&H" (seed 0, grid D, offset 0.25, 768 ticks: `k`=0 for ticks 0..191, `k`=1 for 192..447, `k`=2 for 448..703, then 3); "Cycle kept" (S&H seed 0 at cycle 3, `setPhase(0.9)` then `setPhase(0.1)`: `cycle()` 3, `value()` equals `v(0, 3)`); "Offset sum rounding to 1" S&H side (`setPhase(1 - 2^-53)` + offset rounding to 1.0: effective cycle `cycle + 1`); `setPhase(-1e-20)` and `setPhaseOffset(-1e-20)` keep the S&H index. RED; the `-1e-20` rows are G, proven by removing the 1.0-to-0 mapping. Mutants: remove `++c` in `value()`; `>` for `>=` in `value()`.
- [ ] 2.8 DEFERRED to mod-lfo-sample-hold: Extend existing cases (not a new case): "LFO-12" shape loop adds `SampleAndHold` (seed 77); "LFO-13 Input matrix" adds S&H; new case "LFO-13 Seed extremes" `[lfo][LFO-13]`: seeds `UINT64_MAX` and 0x8000000000000000, `k` = 0..1000 equal model (including modulo 2^64 wrap of `seed + (k+1)*gamma`) and in [-1, 1]. G for the matrix, RED for seed extremes; mutant: 128-bit or non-wrapping arithmetic not applicable; use "constant changed" mutants.
- [ ] 2.9 DEFERRED to mod-lfo-sample-hold: Record RED against the commit-2 stub (cases 2.2..2.7 fail; 2.1 and 2.5 are G as stated).

### 2B. GREEN

- [ ] 2.10 DEFERRED to mod-lfo-sample-hold: Implement in `Lfo.h`: `randomAt(seed, k)` (`hash = M(seed + (k + 1) * gamma)`, `(double)(hash >> 40) * 2^-23 - 1`, cast to float), `SampleAndHold` case in `value()` using the effective cycle `c`, `setSeed`. Header comment: seeding two LFOs differently, the 24-bit mapping rationale (never +1.0f). Files: `Source/core/include/nisyandan/Lfo.h`.
- [ ] 2.11 DEFERRED to mod-lfo-sample-hold: README: one status sentence and add `Lfo` to the core row (~5 lines). Files: `README.md`.
- [ ] 2.12 DEFERRED to mod-lfo-sample-hold: Run V; run `[lfo]` Debug and Release.
- [ ] 2.13 DEFERRED to mod-lfo-sample-hold: Mutation checks (each must fail a named case, then revert): hash constants (3), shifts (30, 27, 31, 40), `>> 41` for `>> 40`, `cycle` for `cycle + 1`, `k` replaced by stored `cycle_` ignoring offset, 53-bit mapping, `setSeed` clears cycle, `setSeed` moves phase, remove `++c` in `value()`, `>` for `>=` in `value()`, retrigger without `++cycle_`, `reset` keeps cycle, `setPhase` clears cycle, remove the 1.0-to-0 mapping (S&H index on `-1e-20`).
- [ ] 2.14 DEFERRED to mod-lfo-sample-hold: Measure the diff; commit as `feat(core): add Lfo sample-and-hold and seed`.

---

## Commit 3: `test(core): Lfo long-run drift and rate coverage` (~25-60 lines; spec LFO-4 remainder)

Goal: test-only. Code is unchanged, so RED is proven by mutation, not by a failing build.

- [x] 3.1 Case "LFO-4 Drift: 3 Hz at 1500 Hz over 1e7 ticks" `[lfo][LFO-4]`: cr 1500, 3 Hz, `reset()`, 1e7 ticks via `process` with a 4096-float buffer and no assertion inside the loop; observe `|(cycle() + phase()) - n*3/1500| <= 1e-9` (integer-arithmetic model) at every `n` multiple of 1000 and at `n = 1e7`; `phase()` in [0, 1) at every observation; at `n = 1e7` either `cycle() == 20000` with phase within 1e-9 of 0, or `cycle() == 19999` with phase within 1e-9 of 1. Record the Debug run time in the apply notes (no wall-clock assertion).
  - RED/mutant: float `phase_` fails; `phase_ = 0` on wrap fails; remove `++cycle_` fails; `+=` with truncated inc fails. All must fail this case. G otherwise (real code already correct).
  - Covers: LFO-4 "3 Hz at 1500 Hz over 1e7 ticks".
- [x] 3.2 Case "LFO-4 Other rates and control rates" `[lfo][LFO-4]`: cr in {1500, 1378.125, 3000}, rates 0.1, 1, 7.3, 20, 50 within the clamp, 1e6 ticks, position within 1e-9 of `n*r/cr` at every 1000th tick; each cycle takes `floor(cr/r)` or `ceil(cr/r)` ticks (count wrap-to-wrap spacing via `cycle()` increments). G; mutants as 3.1 plus a mutant that adds `1e-12` to the increment.
  - Covers: LFO-4 "Other rates".
- [x] 3.3 Run V (Debug and Release; Debug time of the 1e7 case recorded; if Debug exceeds a few seconds, reduce observation overhead rather than ticks). Commit as `test(core): Lfo long-run drift and rate coverage`.

---

## Commit 4 (separate): `docs: add mod-lfo-core SDD artifacts`

- [x] 4.1 Commit proposal, spec, design, tasks (and, later, verify/archive reports) under `openspec/changes/mod-lfo-core/`. Not counted against the 800-line budget. Ticked in the archived copy; the docs commit is recorded in the archive report (its size is not measured there; see the PR description).

---

## Spec coverage map

| Spec | Tasks |
|---|---|
| LFO-1 | 1.1, 1.2, existing `core_links_no_juce` |
| LFO-2 | 1.7, 1.14, 2.6 |
| LFO-3 | 1.15 |
| LFO-4 | 1.4, 3.1, 3.2 |
| LFO-5 | 1.5, 1.6 |
| LFO-6 | 1.8, 1.9, 1.10 |
| LFO-7 | 1.11 |
| LFO-8 | 1.12, 2.7 |
| LFO-9 | 1.13, 2.7 |
| LFO-10 | 2.1, 2.2 |
| LFO-11 | 2.3, 2.4, 2.5 |
| LFO-12 | 1.16, 2.8 |
| LFO-13 | 1.17, 2.8 |

Parallelism: single writer, one header, so commits are sequential. Inside commit 1, cases 1.4..1.17 are independent of each other and may be written in any order, but all follow 1.1 and precede 1.19; implement shapes one by one in the RED order recorded in 1.8. Inside commit 2, 2.1 can be done first and alone (pure model). Commit 3 follows commit 2 only for history order; its code does not depend on S&H.

## Review Workload Forecast

| Part | Expected changed lines |
|---|---|
| Code (`Lfo.h`) | ~110-130 (design ~100 plus header comment and accessors) |
| Tests (`test_lfo.cpp`, helpers and models included) | ~480-700 (the spec has 13 requirements and about 50 scenarios, more than the design's ~400-line test estimate; 65% overshoot would reach ~650) |
| `tests/CMakeLists.txt` | ~1 |
| README | ~5 |
| Review total (code + tests + README) | ~600-840 (design estimate ~535) |
| SDD docs (separate commit, not budgeted) | proposal, spec, design, tasks |

- Commit split: 1 ~370 (measure after commit 1), 2 ~140-210, 3 ~25-60.
- Chained PRs recommended: Yes, conditionally. Single PR stays the default; the cut line below is the trigger.
- Cut line: if the diff exceeds ~590 changed lines after commit 1, move commit 2 (S&H, seed, README sentence) to a follow-up PR. After a cut: `SampleAndHold = 5` stays in the enum (permanent value, falls through to Sine, reserved in a comment), `setSeed` and the seed member are left out (or kept as a documented no-op only if the spec requirement set moved with it), tests 2.1..2.8 and the S&H rows of 1.12/1.13/1.14/1.16/1.17 move to the follow-up, and the drift case 3.1 keeps only its saw check against the cycle counter. LFO-10 and LFO-11 and the S&H scenarios of LFO-2, LFO-8, LFO-9, LFO-12, LFO-13 move to the follow-up spec; the orchestrator must split the spec before verify.
- 800-line budget risk: Medium to High (the spec is larger than the design assumed; the ~590 checkpoint after commit 1 catches it early).
- 400-line guideline risk: High (single PR is already above it); mitigated by three reviewable commits.
- Decision needed before apply: Yes. Confirm that a cut at the ~590-line checkpoint (S&H as follow-up PR, chained) is acceptable, or pre-split now. Also note the design's open questions are resolved by the spec addendum (S&H 24-bit mapping, 1 Hz default).
- Out of scope, carried forward: fast-math / fp-contract guard chore (separate change, preferably landed first; mention in PR description).

## Batch 2 notes (test-only plus comments)

- 3.1 done: `LFO-4 Drift: 3 Hz at 1500 Hz over 1e7 ticks` (Debug 0.065 s, Release 0.024 s). 3.2 done: `LFO-4 Other rates and control rates` (Debug 0.19 s, Release 0.019 s). Deviation: cr/r exact-integer combos (1500/0.1, 1500/20, 1500/50, 3000/0.1, 3000/1) take floor+1 ticks for one cycle (inexact increment, wrap one tick late); the gap check allows one tick of slack there only. Spec wording "floor or ceil" is strict; needs a spec clarification.
- Reviewer suggestions closed: Defaults proves Sine and width 0.5; maxDrift keeps NaN; matrix count derived and SampleAndHold omission explained; file-header map; Lfo.h comments (setSeed, split header).

## Batch 3 notes (verify findings cleanup; tests, README, comments, spec sentence)

- W1 done (README status paragraph and Architecture core row list `Lfo`; sample-and-hold stated as reserved). W2 done (case `LFO-2 Default rate is 1 Hz after prepare without setRateHz`; mutant M93 killed). S1 done (case `LFO-2 Reserved SampleAndHold evaluates as Sine`, to be replaced or removed by mod-lfo-sample-hold; mutant M78 killed). S2 done (spec Reserved section sentence). S3 and S5 done (Lfo.h comments only). 1.22 and 4.1 were ticked at archive time by orchestrator instruction (exceptional reconciliation, see archive-report.md; maintainer size exception recorded for 1.22).

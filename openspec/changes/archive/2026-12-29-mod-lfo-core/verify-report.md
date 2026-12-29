# Verification Report: mod-lfo-core

Change: mod-lfo-core. Mode: Strict TDD, artifact store hybrid. Branch feat/mod-lfo-core, HEAD 352b854 (95736d7 feat Lfo, 352b854 tests). Scope: LFO-1..LFO-9, LFO-12, LFO-13 (S&H, seed, LFO-10/11 deliberately deferred to mod-lfo-sample-hold; size exception accepted: commit 1 869 lines, commit 2 132; not reported as defects).

## Verdict: PASS WITH WARNINGS (0 CRITICAL, 4 WARNING, 5 SUGGESTION)

## Completeness
- Tasks: 24 ticked (1.1-1.21, 3.1-3.3). Unticked and not deferred: 1.22 (measure diff and commit: both commits exist, the size checkpoint was resolved by the maintainer's exception) and 4.1 (SDD docs commit: openspec/changes/mod-lfo-core and mod-lfo-sample-hold are still untracked). Tasks 2.1-2.14 are marked DEFERRED in tasks.md.
- No core task is incomplete.

## Execution evidence
| Check | Command | Result |
|---|---|---|
| Fresh configure + build Debug (clean dir, local Catch2 checkout) | cmake -S . -B <new> ; cmake --build --config Debug | exit 0, 0 compiler warnings (only the MSBuild MSB8029 note about building inside %TEMP%, environmental) |
| Fresh build Release | cmake --build --config Release | exit 0, 0 warnings |
| Core ctest Debug | ctest -C Debug | 109/109 pass (includes core_links_no_juce) |
| Core ctest Release | ctest -C Release | 109/109 pass |
| Lfo tag | nisyandan_tests.exe "[lfo]" Debug and Release | 19 cases, 779 assertions, all pass; ctest -R "LFO-" 19/19 |
| Plugin build Debug (Standalone, VST3, tests) | cmake --build build-plugin | exit 0, no warnings |
| Plugin ctest Debug | ctest -C Debug | 23/23 pass |
| /W4 /WX in force | cmake/ProjectWarnings.cmake | confirmed; a 2nd clean build of the mutation copy also gave 0 warnings/errors |

## Spec compliance matrix (all COMPLIANT unless noted; covering case passed at runtime)
| Req | Scenario | Covering test case | Status |
|---|---|---|---|
| LFO-1 | noexcept, trivial copy, enum values | LFO-1 API is noexcept... (STATIC_REQUIRE, 14 members) | COMPLIANT |
| LFO-1 | No JUCE | core_links_no_juce | COMPLIANT |
| LFO-1 | value() const == next tick | LFO-1 value() is const... (5 shapes, model-checked first) | COMPLIANT |
| LFO-1 | Copy continues identically | same case | COMPLIANT |
| LFO-2 | Defaults | LFO-2 Defaults | COMPLIANT for tick/phase/cycle/shape/width; default rate 1 Hz is only pinned through the hard-coded initial inc_, see W2 |
| LFO-2 | Reset keeps settings / Prepare keeps settings | LFO-2 Lifecycle (sections) | COMPLIANT |
| LFO-2 | Retrigger on continuous shapes | LFO-2 Lifecycle "retrigger" | COMPLIANT (mod 2^64 wrap not reachable by test, see S4) |
| LFO-2 | Setters keep phase and cycle | LFO-2 Lifecycle | COMPLIANT |
| LFO-2 | Process no-op | LFO-2 Lifecycle | COMPLIANT |
| LFO-3 | Clamp to maximum (grid C, 25.5 .. +inf) | LFO-3 section 1 | COMPLIANT |
| LFO-3 | Zero, negative, NaN hold | LFO-3 section 2 | COMPLIANT |
| LFO-3 | Maximum scales with cr | LFO-3 section 3 | COMPLIANT |
| LFO-3 | Prepare re-applies the clamp | LFO-3 section 4 | COMPLIANT |
| LFO-3 | Invalid control rate + boundaries | LFO-3 section 5 | COMPLIANT |
| LFO-4 | Dyadic grid exact | LFO-4 Dyadic grid D is exact | COMPLIANT |
| LFO-4 | 3 Hz at 1500 Hz, 1e7 ticks | LFO-4 Drift (Debug 0.065 s) | COMPLIANT |
| LFO-4 | Other rates (15 combos, floor/ceil gaps, non-vacuity) | LFO-4 Other rates and control rates | COMPLIANT |
| LFO-5 | Return then advance | LFO-5 Return then advance | COMPLIANT |
| LFO-5 | Rate change keeps phase; no jump; zero rate resumes | LFO-5 Rate change... (3 sections) | COMPLIANT |
| LFO-6 | Phase-0 values; model over a cycle; piecewise linear; sine symmetry | LFO-6 x4 cases | COMPLIANT |
| LFO-7 | Phase 0 and edge; duty; width clamp (11 values); both halves | LFO-7 Square (4 sections) | COMPLIANT |
| LFO-8 | Offset shifts; state untouched; wrap at top; rounding to 1 | LFO-8 (4 sections) | COMPLIANT (rounding scenario uses SawUp only, as the spec says) |
| LFO-9 | Wrapping; largest below 1; value at new phase, cycle kept | LFO-9 (3 sections) | COMPLIANT |
| LFO-12 | Chunk sizes; rate change; retrigger/setPhase at same tick; process == tick | LFO-12 Block-size independence | COMPLIANT (rate change, retrigger and setPhase events run together in one event list, not as separate runs) |
| LFO-13 | Input matrix (5 shapes + 99 + -1, 44 inputs, singly and all together) | LFO-13 Robustness input matrix | COMPLIANT |
| LFO-13 | Unknown shape acts as sine; sanitised == neutral | LFO-13 Unknown shape... | COMPLIANT |
| Reserved | SampleAndHold(5) evaluates as Sine | none | UNTESTED (deliberately; spec says callers must not rely on it, see S1) |
| Reserved | setSeed no effect, kept by reset/prepare | LFO-1 value() case sets seed 5 and compares against the model; keep-by-reset unobservable | PARTIAL (no effect: pinned for the 5 shapes; kept: no public observable, see S2) |

Scenarios counted: 44 spec scenarios (11 requirements) all COMPLIANT, 0 FAILING; plus 2 statements of the Reserved section: 1 UNTESTED (S&H fall-through), 1 PARTIAL (seed).

## Independent mutation run (106 mutants, own list, against a byte-copy of Source/ and tests/ in a sibling temp dir; repo never touched)
Result: 96 killed, 10 survived (6 provably equivalent, 1 unobservable, 1 untestable, 2 genuine gaps).

Killed (id: killing test case(s), abbreviated):
- Sine: M01 cos, M02 pi not 2pi, M03 phase shift 1e-5: LFO-6 model/symmetry, LFO-2 Defaults, LFO-1 value().
- Triangle: M04 slope, M05 mid branch, M06 third branch, M07/M08 thresholds, M11 phase-0 offset, M106 intercept: LFO-6 model + piecewise, LFO-1, LFO-12, LFO-13 matrix.
- Saw: M12 saw-up offset, M13 slope, M14 saw-down = saw-up, M15 phase-0: LFO-5 Return-then-advance, LFO-6 Phase-0 / model / piecewise.
- Square: M16 `<=` (LFO-7, LFO-8), M17 inverted (LFO-1, LFO-2 Lifecycle, LFO-12), M18 ignores width (LFO-12, LFO-2 Lifecycle), M19-M22 clamp limits (LFO-7 width clamp), M23 NaN fallback 0.25, M24 NaN not handled (LFO-7, LFO-13 neutral), M104 width not clamped (LFO-7).
- Rate and control rate: M26 max 51, M28/M29 0.3/0.5 factor, M33 ignore cr, M34 ignore 50, M103 clamp rewrites stored request (all LFO-3 grid C / re-clamp); M27 max 49 (LFO-4 Other rates); M30 negative/NaN rate passes (LFO-13 matrix); M32 always max (9 cases); M35-M37 cr bounds 1, 1e9, 0 (LFO-3 invalid cr and boundaries); M38 `||`, M39 NaN passes (LFO-13 matrix); M40 fallback 1000, M92 default inc, M98 default cr (LFO-2 Defaults).
- Prepare: M41 skip re-clamp (LFO-3), M42 skip reset, M43/M44 reset settings (LFO-2 Lifecycle, LFO-3).
- Accumulation: M45 `>` for `>=` (LFO-4 grid D), M46 phase=0 on wrap (LFO-4 Other rates, LFO-6, LFO-12), M47 no cycle++, M48 cycle+=2 (LFO-4 x3, LFO-2 Defaults), M49 advance-then-value (LFO-5, LFO-1, LFO-6), M88 float phase state, M89 float inc, M90 inc+1e-12, M91 inc*(1+1e-7) (LFO-4 Drift and Other rates).
- Lifecycle: M50 retrigger no cycle++, M52 +=2, M53 resets cycle (LFO-2 Lifecycle); M51 retrigger keeps phase, M55 reset keeps phase, M56 reset clears shape/offset (LFO-6 Phase-0); M54 reset keeps cycle (LFO-2, LFO-3); M58 setPhase clears cycle, M100 setPhase ++cycle (LFO-9); M71/M72 setRate clears phase/cycle, M73 setShape, M74 setWidth, M75/M76 setSeed clears cycle/phase (LFO-2 Lifecycle, LFO-5).
- Wrap and offset: M59 no setPhase wrap, M60 no 1.0->0 (LFO-9, LFO-13), M61 trunc, M62 NaN passes, M101 fmod (LFO-9, LFO-8, LFO-13), M63 offset no wrap, M105 non-finite -> 0.5 (LFO-9, LFO-13), M64/M65 offset touches cycle/phase (LFO-8, LFO-2), M66 `>` for `>=` (LFO-8 wrap at the top), M67 no wrap, M68 wrap to 0, M69 sign, M70 ignores offset, M102 offset scaled (LFO-8, LFO-12, LFO-1).
- Seed/unknown/process: M77 seed alters sine (LFO-1 value()), M79 unknown 99 -> 0, M80 -1 -> 0 (LFO-13 Unknown shape), M81 null check removed (access violation in LFO-2 process no-op), M84 extra advance, M85 one short, M86 no advance on last (LFO-12, LFO-4 Drift), M87 value() mutates (9 cases), M99 SampleAndHold=6 (static_assert in LFO-1 API test).

Survivors:
| Id | Mutant | Verdict |
|---|---|---|
| M09, M10 | triangle `<=` at 0.25 / 0.75 | Equivalent (4p and 2-4p meet exactly at 0.25 and 0.75) |
| M25 | width clamp `w <= kMin` | Equivalent (returns kMin either way) |
| M31 | `hz >= 0` for `hz > 0` | Equivalent (0 stays 0, NaN false in both) |
| M82, M83 | process `n < 0` / check on n removed | Equivalent (the for loop already does nothing for n <= 0); the null-pointer check is the live one (M81 killed) |
| M57 | reset() also clears seed_ | Unobservable (no getter, no output effect) |
| M97 | cycle_ as uint32 | Untestable without a cycle setter (needs 2^32 wraps); spec forbids the setter (out of scope) |
| M78 | SampleAndHold(5) returns 0 instead of Sine | Test gap by decision (spec: "callers MUST NOT rely"), see S1 |
| M93 | default requested rate 1.0 -> 2.0 | GENUINE TEST GAP, see W2 |

Repo integrity after all experiments: `git status` shows only the two untracked openspec change folders; `git diff HEAD -- Source tests` is empty; `git hash-object` of Lfo.h = 24630daa4145f960bffea3fb910f5f565d37b6d6 and test_lfo.cpp = 5637a95863295d20bb0cb7a1941432f050e78ac0, identical to the HEAD blobs.

## Strict TDD compliance
| Check | Result |
|---|---|
| TDD evidence in apply-progress | Present (batch 1 as prose: compile-level RED, sentinel stub RED 16/17, staged GREEN, 43 mutants; batch 2 as a table) |
| Test files exist | Yes (tests/test_lfo.cpp, 827 lines, 19 cases) |
| GREEN confirmed | 19/19 pass on re-execution, Debug and Release |
| Triangulation | Adequate: multiple shapes, rates, grids, widths per behaviour |
| Safety net | n/a (new files; tests/CMakeLists.txt +1 line) |
| Assertion quality | No tautologies, no ghost loops (every loop has a non-vacuity guard: model-first compare, non-empty counts, wraps >= 0.99 * expected, `all.size()` count), no type-only asserts. 0 CRITICAL, 0 WARNING |
Test layer: all unit (19 cases, 1 file). Coverage tool: not available/needed (no coverage run); 106-mutant run is the strength evidence.

## Design coherence
Header-only `Lfo`, `value()` const + `tick()` = value + advance, `process` loops `tick()`, wrap01 as designed, offset wrapped in setter, requested rate stored with derived increment, `LfoShape : int` fixed values, double phase + uint64 cycle: all match the design. Deviations (all spec-driven and recorded in tasks.md): `setRateHz`, `SampleAndHold`, `phase()/cycle()` accessors, defaults, S&H/seed deferral. README change listed in design File Changes was not made (W1).

## Specific checks requested
- SampleAndHold(5) as Sine: implemented (`default: break;` falls to sin), documented in Lfo.h line 8 and enum comment; no test. Mutant M78 survives. Judgement: low risk, the spec itself says not to rely on it and the follow-up replaces it. A 6-line test would have to be deleted by mod-lfo-sample-hold. Optional (S1).
- setSeed no effect: pinned indirectly. `LFO-1 value()` calls `setSeed(5)` for all 5 shapes before comparing with the model (M77 killed), `LFO-2 Lifecycle` and `LFO-13` apply seeds. Kept by reset()/prepare(): there is no public way to observe it, so no test can assert it (M57 unobservable). Not a defect; becomes testable in mod-lfo-sample-hold.
- LFO-4 clarification (one tick late when cr/r is an exact integer): matches Lfo.h behaviour (inexact inc_) and the test (slack of one tick each side only where floor == ceil: combos 1500/0.1, 1500/20, 1500/50, 3000/0.1, 3000/1). Spec text, test and header agree. Header says only "late"; spec and test also allow "one fewer" (S3).
- README: Status says "No audio filter and no modulation yet" and the core paragraph and Architecture row list ParamSmoother, Identity, SvfDesign, SvfFilter only. No Lfo mention anywhere (W1).
- Lfo.h comment accuracy: all statements about rate clamp, double phase, IEEE, sin bit-exactness, setSeed, reset/prepare are accurate. Lines 24-28 describe sample-and-hold retrigger consequences although S&H does not exist in this change (S5).
- Known accepted items not reported: fp-contract/strict-IEEE guard chore, naive saw/square aliasing, one-cell-late modulation, sine bit-exact within one build.

## Issues
CRITICAL: none.

WARNING
- W1 README not updated. Spec "Test files and layout" says the README status line and core contents are updated as part of the change; design File Changes lists README; task 2.11 deferred it with S&H. `README.md` has no Lfo mention (status paragraph, Architecture row). Add one status sentence and `Lfo` to the core row, or amend the spec sentence before archive.
- W2 Test gap on the default requested rate (mutant M93 survives). `requestedHz_ = 1.0` is only observable after `prepare()` with no prior `setRateHz`, but no test does that; Defaults only exercises the separately hard-coded `inc_ = 1/1500`. A fresh `Lfo` followed by `prepare(1500)` could silently change to 2 Hz. Suggested test: `Lfo l; l.prepare(1500.0);` run 1500 ticks, expect position 1 within 1e-9 (also `prepare(100)` giving 0.01 per tick). Spec LFO-2 says default behaves as if prepare(1500) had been called with rate 1 Hz.
- W3 Task bookkeeping: 1.22 not ticked (diff measured: 869 lines, exceeds the 590 checkpoint, resolved by the maintainer exception) and 4.1 (SDD docs commit) pending; the openspec folders are untracked. Tick 1.22 with a pointer to the exception and commit the docs before archive.
- W4 Process: size exception (869 / 132 and now 969 insertions in HEAD~2..HEAD) is accepted by the maintainer; kept as a note for the PR description together with the fp-contract chore.

SUGGESTION
- S1 Optional tiny test that SampleAndHold(5) equals Sine bit-exactly, if the maintainer wants the Reserved section pinned; it must then be removed by mod-lfo-sample-hold.
- S2 setSeed kept by reset()/prepare() cannot be observed; defer to mod-lfo-sample-hold.
- S3 Lfo.h line 24-25 could say an edge may land one tick late or early (spec and test allow both).
- S4 retrigger()'s modulo 2^64 wrap and cycle_ width are unreachable (M97); a `sizeof`-independent check is impossible without a cycle setter (out of scope). Accept.
- S5 Lfo.h lines 24-28 mention sample-and-hold retrigger consequences that have no effect in this change; add "(once sample-and-hold lands)" to avoid confusion.

## Result
No CRITICAL issues; the change can proceed to archive after W1 (README) and W2 (default-rate test) are addressed or consciously waived, and W3 (tick 1.22, commit SDD docs) is done.

## Post-verify addendum

Recorded after the verdict above (verdict unchanged). Source: orchestrator measurements at HEAD 1bc97e2 (commits 95736d7 feat, 352b854 tests, 1bc97e2 cleanup tests). No fresh sdd-verify was run after 1bc97e2; this is a carried follow-up.

Commit 1bc97e2 closes the findings below:
- W1 closed: README status paragraph and the core row now list `Lfo`; sample-and-hold is stated as reserved.
- W2 closed: case `LFO-2 Default rate is 1 Hz after prepare without setRateHz` (prepare(1500) with no prior setRateHz, 1500 ticks give one cycle). Mutant M93 (default requested rate 1.0 changed to 2.0) is killed.
- S1 closed: case `LFO-2 Reserved SampleAndHold evaluates as Sine`. Mutant M78 (SampleAndHold returns 0) is killed. The case is to be removed or replaced by mod-lfo-sample-hold.
- S2 closed: spec "Reserved / deferred" section states that the seed has no observable effect and is kept by reset() and prepare().
- S3 closed: Lfo.h comments state that an edge may land one tick late or early.
- S5 closed: Lfo.h comments on sample-and-hold retrigger consequences are marked "(once sample-and-hold lands)".
- W3 closed: tick 1.22 (size checkpoint resolved by the maintainer exception) and task 4.1 (SDD docs commit).
- W4 recorded for the PR description: size exception (measured branch total +1007/-1 in four files, over the 800-line budget; accepted by the maintainer).
- S4 accepted: the uint64 cycle wrap cannot be tested without a cycle setter, which is out of scope.

Counts after 1bc97e2: core ctest 109 to 111 in Debug and Release; `[lfo]` 19 to 21 cases; 779 to 854 assertions.

Not re-run: the 106-mutant list was not repeated after 1bc97e2. The two new cases target the survivors M78 and M93 only.

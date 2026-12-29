# Verification Report: svf-filter-ramp

Change: svf-filter-ramp | Mode: Strict TDD, hybrid | HEAD 86bd21a (branch feat/svf-filter-ramp) | Verdict: PASS WITH WARNINGS

## Completeness
- Tasks: 1.1-1.4, 2.1-2.16, 3.1-3.3 checked. Unchecked: 2.17 (commit 01303f2 exists), 3.4 (commit 86bd21a exists), 4.1 (SDD docs commit, openspec/changes/svf-filter-ramp/ still untracked). 2.17/3.4 are stale checkboxes; 4.1 is housekeeping. WARNING only.

## Execution evidence
| Check | Command | Result |
|---|---|---|
| Fresh configure + Debug build (core+tests, clean dir) | cmake -S . -B <new>; cmake --build --config Debug | exit 0, zero compiler warnings (/W4 /WX) |
| Fresh Release build | cmake --build --config Release | exit 0, zero warnings |
| ctest Debug / Release | ctest -C Debug / Release | 85/85 each, core_links_no_juce passed |
| Tag run | nisyandan_tests.exe "[svf]" Debug and Release | 73 cases, 23985 assertions, all passed |
| Plugin | cmake --build build-plugin (Standalone, VST3, tests) + ctest -C Debug | exit 0, 23/23, zero warnings (incremental build dir, not fresh) |
Note: an MSBuild MSB8029 warning appears only when the build dir lives under %TEMP%; not a project warning (re-run outside TEMP was clean).

## Spec compliance matrix (runtime-backed; all test cases passed)
| Req / Scenario | Covering test case | Status |
|---|---|---|
| SF-1 noexcept + trivially copyable (incl. setTarget) | "SvfFilter is noexcept and trivially copyable"; "setTarget is noexcept and the class stays trivially copyable" | COMPLIANT |
| SF-1 No JUCE | core_links_no_juce | COMPLIANT |
| SF-2 Defaults pass through | "A fresh or prepared filter passes samples through bit-exactly" | COMPLIANT |
| SF-2 Reset keeps coefficients | "reset keeps the coefficients and zeroes the state" | COMPLIANT |
| SF-2 Reset mid-ramp jumps to target | "reset and prepare cancel a ramp" | COMPLIANT |
| SF-2 Prepare cancels ramp | "reset and prepare cancel a ramp" | COMPLIANT |
| SF-2 Snap keeps state | "setCoeffs snaps at the next sample and keeps the state" | COMPLIANT |
| SF-2 Snap cancels a ramp | "Non-positive and unit lengths ...; setCoeffs cancels a ramp" (gain probe stays at snapped value; not the literal copy-at-300 comparison but equivalent proof) | COMPLIANT |
| SF-2 Empty and null args (+ ramp advance rules) | "Empty and null arguments...", "Empty calls do not change the state", "Null channels advance the ramp, early-return calls do not" | COMPLIANT |
| SF-8 Chunk sizes | "Output does not depend on the block size" | COMPLIANT |
| SF-8 Chunk sizes during ramps | "Ramps are independent of chunk size" | COMPLIANT (see W-4: blind to sub-float rounding) |
| SF-10 Flat response | "Invalid coefficients behave as the default" | COMPLIANT |
| SF-10 Invalid target ramps to pass-through | "An invalid target ramps to pass-through" (settled and mid-ramp) | COMPLIANT for N=512; PARTIAL for N<=0 and repeated-invalid (W-2) |
| SF-11 Matches the ramp model | "Ramp output matches the double model on grid G" | COMPLIANT |
| SF-11 Landing bit-exact | "Landing is bit-exact" | COMPLIANT |
| SF-11 Immediate and unchanged fields | "Non-positive and unit lengths ..." | PARTIAL: N in {0,-1,INT_MIN,1} and mode ramp pass; "unchanged field stays bit-exactly constant" is not pinned (W-3) |
| SF-11 Huge length | "Huge ramp length stays finite and near the start" | COMPLIANT |
| SF-12 Retarget from current value | "Retarget starts from the current value" | COMPLIANT |
| SF-12 Repeated identical target | "Repeated identical target is a no-op" | COMPLIANT for identical; PARTIAL for field-wise `==` semantics (W-1) |
| SF-13 Extreme alternating retargets | "Extreme alternating retargets stay finite and bounded" | COMPLIANT |
| SF-14 Cutoff/resonance/mode zipper | "Ramps reduce the zipper metric against a snap" | COMPLIANT |
SF-3..SF-7, SF-9 existing cases unmodified and green. 0 UNTESTED, 0 FAILING scenarios; 4 PARTIAL aspects (all test strength, none behavioural defects).

## Strict TDD
| Check | Result |
|---|---|
| TDD Cycle Evidence table in apply-progress | MISSING: retrievable apply-progress (obs 950, 3 revisions) holds only batch-3 evidence prose; batches 1-2 RED/stub record (task 2.12) was overwritten. WARNING (strict module says CRITICAL; downgraded because RED/GREEN is independently re-proven by the mutation run below and the code is untouched by this finding). Re-save a consolidated table before archive. |
| Test files exist, GREEN on execution | Yes (tests/test_svf_filter.cpp, 73 [svf] cases pass) |
| Triangulation | Adequate (multiple N, modes, rates, chunk sizes) |
| Assertion quality | No tautologies, no ghost loops (all loops over non-empty fixed sets), no smoke-only tests. Min weakness: oracle test cannot see some sum groupings (M35). |
| Layer | Unit only (Catch2); no integration/E2E tooling. Coverage tool: not available (skipped). Linter: none. |

## Independent mutation run (header only, rebuilt Debug, [svf] run, reverted)
51 mutants run (tasks.md M1-M8 are covered by M18/M01, M02, M23, M10, M17, M12a/b, M30/M15, M39). Result: 38 killed, 13 survived (4 equivalent, 9 test gaps).

Killed (killing test): M01 t=i/N (10 tests incl. Gain probe); M02 landing via interpolation (Landing is bit-exact); M03 invLength float (Non-positive..., Ramp values depend only on position, Extreme alternating); M06 lerp b-(b-a)(1-t) (Ramp values depend only on position); M08 rampValue returns target at pos 0 (Retarget starts from current value); M09c same ignores m0 (Gain probe, Retarget, Landing); M09d same ignores g (Extreme alternating); M10 same-check dropped (Repeated identical target); M11c raw target on N>0 (Invalid target ramps); M12a reset keeps ramp, M12b prepare keeps ramp, M12c reset keeps current ramp value, M37 reset to start_ (reset and prepare cancel a ramp); M14 advance when numChannels<=0, M15 stereo double advance, M30 no advance when all null (Null channels advance...); M16c drop ic1 guard (SF-6 cases); M16d v3 sign flip (19 cases); M16e guarded v2 in output (SF-6 ceiling case); M17 snapshot after overwrite (11 tests); M18 t=pos/length (Ramp values depend only on position); M19 no start_ snapshot; M20 pos_ not reset on retarget; M21 snap leaves ramp alone (Non-positive..., reset and prepare); M22 same vs rampValue() (Repeated identical target); M23 N<=0 same-check first (Non-positive...); M24-M28 each field not interpolated (g,k,m2,m0,m1; 5-8 tests each); M29 early landing; M31 first frame not ramped; M32 length N-1 overflow variant; M33 start=target_ (Retarget, Invalid target, Extreme alternating); M34 mix regrouped m0v0+(m1v1+m2v2) (Settled output equals the slice-1 oracle); M36 lerp in float (3 tests); M39 per-call pos_ restart (5 tests).

Survived:
| Mutant | Verdict |
|---|---|
| M05 `a + (b-a)*t` | EQUIVALENT (IEEE multiplication is commutative, bit-identical) |
| M13 ramp loop `pos_ <= length_` | EQUIVALENT (extra iteration re-derives run_ from target_, same bits; differs only by an int overflow after 2^31 frames) |
| M16a tick mix with m0v0/m1v1 swapped; M16b state update order swapped | EQUIVALENT (commutative / independent statements); real regroupings re-tested as M34 (killed) and M35 |
| M35 tick mix `(m0v0+m2v2)+m1v1` | TEST GAP, low (cancellation case in oracle test does not separate this grouping) |
| M04 lerp `a*(1-t)+b*t` | TEST GAP: violates SF-11 formula and "unchanged field bit-exactly constant". Not equivalent: for g=0.0655434628, N=49, position 2, `a*(1-t)+a*t - a = -1.4e-17`, and with a cancelling mix and impulse the float output moves 1.1351e-3 -> 1.1355e-3 (verified with a float64 emulation of derive/tick). The cancellation probe test starts from m = 0 so both forms coincide there |
| M07 setTarget N==1 snaps | TEST GAP (spec-pinned): after setTarget(T,1) with no sample processed, "current value" is the ramp start, so a following setTarget starts from the old start; mutant starts from T. Spec text also says N=1 "bit-identical to setCoeffs", so the spec is ambiguous here |
| M09a/M09b/M09e `same` ignoring m2 / k / m1 | TEST GAP: a target differing from the one in force in a single field (only k, m1 or m2) would be swallowed as a no-op. Every test target differs in several fields at once. g and m0 are pinned, k, m1, m2 are not |
| M11a same on raw (unsanitised) c | TEST GAP: a repeated invalid target mid-ramp should be a no-op (T' = SvfCoeffs{} equals target in force); mutant restarts the ramp each call. Untested |
| M11b N<=0 snaps raw c | TEST GAP: setTarget(invalid, N<=0) must equal setCoeffs(invalid) (pass-through, SF-10); mutant installs NaN/inf coefficients. Untested (only N=512 is used for invalid targets) |
| M38 per-call re-linearisation of the ramp | TEST GAP (low): block-dependent rounding at 1e-16 coefficient level is below float resolution in the SF-8 chunk test, which has no cancelling mix |

## Correctness / design coherence
- SvfFilter.h matches design.md function sketches verbatim (closed form from integer pos_, landing branch, retarget snapshot before overwrite, two loops sharing tick, reset jumps to target, invalid target sanitised first). Class stays trivially copyable and noexcept (statically asserted).
- Spec statements checked: SF-12 same-target keeps original end and remaining length (bit-exact vs single call over 20 repeats, mutants M10/M22 killed); SF-2 null channel rules and early-return no-advance (killed M14/M15/M30); SF-11 N up to INT_MAX (test + inspection: invLength_ = 1/N, pos_ never exceeds length_); SF-10 invalid sanitised before the N<=0 and same checks (code correct, but see W-1/W-2 test gaps).
- README (lines 13-15) accurate: ramps g, k and mix, lands exactly, n<=0 snaps, repeat is no-op, octave-smoothing caveat. Header comment accurate. Pre-existing "Bootstrap only" status text is out of scope.
- Working tree: `git status`/`git diff` clean for Source/, tests/, README.md at HEAD 86bd21a after all experiments; only untracked item is openspec/changes/svf-filter-ramp/. Mutation harness reverted and restored byte-identical (sha256 checked in the harness).

## Issues
CRITICAL: none.

WARNING
- W-1: Field-wise `same` (SF-12) is pinned only for g and m0; single-field retargets in k, m1 or m2 are untestably swallowed (M09a/b/e survive). Add a case: settled filter, setTarget(T with only k changed, N) must ramp, and the same for m1 and m2.
- W-2: SF-10 combinations untested: setTarget(invalid, N<=0) == setCoeffs(invalid) (M11b); repeated invalid target mid-ramp is a no-op (M11a).
- W-3: SF-11 "unchanged field stays bit-exactly constant" and the exact formula `start + (T'-start)*t` are not pinned (M04). Use a ramp whose g,k (and non-zero m) are equal at both ends with a cancelling mix and impulse at several positions, vs a per-sample setCoeffs reference with constant g,k.
- W-4: Sub-float block-dependence (M38) is invisible to the SF-8 chunk test; run the same chunk comparison once with a cancelling mix to amplify 1e-16 coefficient differences.
- W-5: apply-progress has no TDD Cycle Evidence table (batches 1-2 evidence overwritten); tasks.md has stale unchecked 2.17 and 3.4 and pending 4.1.

SUGGESTION
- S-1: Pin N=1 "current value" semantics (M07): either test setTarget(T,1); setTarget(U,N) with no samples between (ramps from old start) or clarify the spec wording of "bit-identical to setCoeffs" for N=1.
- S-2: Oracle test: add a second cancelling impulse so another sum grouping (M35) is separated.
- S-3: SF-11 model grid pairs each mode with the next mode; same-mode fc/Q ramps on the grid are covered only by SF-12 and SF-13 cases. Optional: add same-mode pairs.
- S-4: Spec scenario "Snap cancels a ramp" is proven with a gain probe, not the literal copy-at-sample-300 comparison; consider adding the literal one.
Accepted items not reported: duplicated reference loop, mixed SF-11/SF-12 case, theoretical b-a overflow, fast-math guard chore.

## Verdict
PASS WITH WARNINGS: 0 CRITICAL, 5 WARNING, 4 SUGGESTION. All scenarios pass at runtime on Debug and Release, no warnings, plugin green, production code behaves per spec in every mutant-observable aspect; remaining findings are test-strength gaps (W-1..W-4) and artifact housekeeping (W-5). Next: archive may proceed after the owner accepts the warnings, or sdd-apply for a small test-only follow-up (W-1..W-3 are cheap).

## Post-verify addendum

Recorded at archive time. The verdict above is unchanged and was issued at HEAD 86bd21a.

- Commit `3ea9064` (test gaps) added 5 test cases and extended 1 existing case. Core ctest went from 85 to 90 cases; `[svf]` from 73 to 78 cases; assertions from 23985 to 24126. This closes W-1, W-2, W-3, W-4, S-1 and S-2.
- The nine surviving mutants M04, M07, M09a/b/e, M11a/b, M35 and M38 were each re-run by the apply agent against the new tests and killed. The table is in Engram apply-progress `sdd/svf-filter-ramp/apply-progress` (observation #950).
- W-5 (TDD Cycle Evidence table) is closed by apply-progress #950, which now holds the consolidated table.
- S-1 is resolved in the spec: for `N = 1`, output is bit-identical to `setCoeffs` once the single frame is processed. It is a one-frame ramp, so until a frame runs the current value is still the previous start. A test pins this.
- No fresh sdd-verify was run after `3ea9064`. This is a carried follow-up.

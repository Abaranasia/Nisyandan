# Archive Report: svf-filter

**Date**: 2026-12-28
**Mode**: hybrid (files + Engram project `repos`)
**Branch**: feat/svf-filter (archived at 3a6341a, later doc-only follow-ups may sit on top; PR #3), stacked on `feat/svf-design`
**Archive status**: ARCHIVED (manual archive, see below). Committed as 3a6341a.

**Manual archive (single explanation)**: native SDD receipt binding (`bind-sdd`) is unavailable for this change, as it was for `svf-design` (`openspec/changes/archive/2026-12-28-svf-design/archive-report.md`), so the archive is manual, on the maintainer's explicit decision. It was done as a git-staged, rename-aware move: the old folder `openspec/changes/svf-filter/` was removed, its files moved to this archive folder and then edited (doc consistency fixes, spec sync). It was committed as 3a6341a after a 4-lens bounded review (lineage `review-ef70b15c3aa0ea7e` approved, pre-commit gate allow). The bounded review is the audit trail; no native SDD receipt binds the archive state.

**Residual risk**: native SDD receipt unavailable; commit D not re-verified by a fresh sdd-verify; the strict-IEEE (no fast-math) assumption of the NaN/Inf tests is unguarded; the strict-ceiling test follows `kStateCeiling` instead of pinning 1e6.

## Gate Status

| Gate | Result |
|---|---|
| Task Completion | PASS. All tasks checked in `tasks.md` (B.1-B.4, C.1-C.11, V.1-V.2, D.1). |
| Native Review Receipt | NOT SATISFIED for native SDD binding (see Manual archive above). B and C each had a separate bounded review during apply (see tasks.md); the archive commit had its own 4-lens review (approved). |
| Verify verdict | PASS WITH WARNINGS (0 CRITICAL, 6 WARNING, 4 SUGGESTION). All warnings resolved or accepted in `verify-report.md` (Resolution). |

## Engram Observation IDs

| Artifact | Topic key | Observation ID |
|---|---|---|
| Proposal | `sdd/svf-filter/proposal` | #936 |
| Spec | `sdd/svf-filter/spec` | #937 |
| Design | `sdd/svf-filter/design` | #938 |
| Tasks | `sdd/svf-filter/tasks` | #939 |
| Verify report | `sdd/svf-filter/verify-report` | #943 |
| Review transaction, ledger, receipt, gate-context | `sdd/svf-filter/review/*` | not looked up (manual archive, no receipt) |

Note: the Engram copies of proposal, design, tasks and verify-report predate the archive-time doc consistency fixes (budget statement, size sums, verify Resolution). The archived filesystem files are the authoritative final text.

## What Shipped

- `Source/core/include/nisyandan/SvfFilter.h`: header-only, JUCE-free, `noexcept`, allocation-free, trivially copyable TPT SVF (Simper/Zavalishin) with `prepare/reset/setCoeffs/process`; `double` state, up to two channels, in-place `float**`, `setCoeffs` snaps and keeps state, invalid coefficients act as `SvfCoeffs{}`, non-finite input becomes 0, output clamped to the finite float range, state guard `1e-20 < |x| < 1e6` (`kStateFloor`/`kStateCeiling`).
- F1 (closed): valid sample rate is finite and in `[1, 1e9]` Hz (`kSvfMaxSampleRate`), else the 48 kHz fallback (`SvfDesign.h`, `SvfDesign.cpp`).
- Tests: `tests/test_svf_filter.cpp` (new, SF-1..SF-10), F1 cases in `tests/test_svf_design.cpp` and `tests/test_svf_response.cpp`, registration in `tests/CMakeLists.txt`; README status line.
- Specs synced at archive (see below): main `svf-design` updated, main `svf-filter` created.

## Specs Synced

| Domain | Action | Details |
|---|---|---|
| `svf-design` (`openspec/specs/svf-design/spec.md`) | Updated | MODIFIED REQ-3 (new scenario "Sample rate above 1e9 is invalid"), MODIFIED REQ-7 (extended "Always finite", new "Extreme valid rate"), Conventions (valid rate `[1, 1e9]`, history note), Assumption 1, Out of scope line (svf-filter implemented as slice 1; ramping is `svf-filter-ramp`), "Known limitations" section removed. "(Previously: ...)" delta wording not carried over. REQ-8 unchanged. |
| `svf-filter` (`openspec/specs/svf-filter/spec.md`) | Created | SF-1..SF-10 with scenarios, Conventions, Out of scope (ramping = `svf-filter-ramp`). One content note: the SF-10 "Flat response" scenario now lists `m0`, `m1`, `m2` non-finite (the delta listed only `m1`); this matches the requirement text and the tests added in commit D for mutation survivor S1. |

## Commits

| Commit | Content |
|---|---|
| 59d1f74 (A) | SDD documents (docs-only) |
| e6dbc35 (B) | F1: `kSvfMaxSampleRate`, `effectiveSampleRate` bound, tests |
| 4767916 (C) | `SvfFilter.h`, `tests/test_svf_filter.cpp`, CMake, README |
| 4fee584 (D) | Cleanup after verify (batch 3) and `verify-report.md` |
| 3a6341a (archive) | Archive: spec sync, folder move to `archive/2026-12-28-svf-filter/`, doc fixes, this report |

### Size and budget exception

**Authoritative figures (measured from git by the orchestrator after the archive agent finished):**

| Commit | Content | Added | Removed |
|---|---|---|---|
| A `59d1f74` | SDD docs | 534 | 0 |
| B `e6dbc35` | F1 fix + tests (+ task ticks) | 56 | 9 |
| C `4767916` | SvfFilter, tests, README, doc reconciliation | 688 | 34 |
| D `4fee584` | cleanup, tests for 3 verify survivors (2 new cases + 1 extended), verify report | 334 | 192 |

Per-commit rows are gross git numbers and do not sum to the whole-PR line (1612/235 summed vs 1384/7), because later commits rewrite or move lines that earlier commits added (docs were edited in C, D and the archive). The whole-PR numbers are `git diff` against the base. Whole PR against its base (`feat/svf-design`), measured at tip `4fee584` (before the archive commit and its follow-ups, which only touch documentation): 1384 added / 7 removed in 14 files. Code + tests + README alone: 760 added / 7 removed (net 753). The rest is SDD documentation. Per-commit bounded-review sizes were 534 (A), 65 (B), 722 (C) and 526 (D) changed lines.

Measured against the 800-line budget, the code + tests + README slice is within it (net 753); the whole PR including its documentation is not (1384). The budget verdict therefore uses two bases: code + tests + README net 753 (within 800) versus whole-PR gross 1384 including SDD docs (not within). The exception is recorded once, here: the PR as a whole exceeds the 800-line budget only because of SDD documentation; the code slice stays within it.

The figures in `proposal.md`, `design.md` and `tasks.md` (A+B+C ~706, D net +142, PR ~848, B ~57, C ~645) are the estimates recorded during apply and cleanup, not git measurements. They were counted on different bases and are superseded by the table above wherever they differ.

## Tests and Mutation Evidence

- Verify run (at 4767916): Debug and Release clean builds, ctest 67/67, 66 Catch2 cases, 117025 assertions, 55 tagged `[svf]`, no compiler warnings (/W4 /WX).
- Mutation spot-check, 17 mutants: 14 of 17 killed immediately (the verify report names 13; the 14th is not individually named there): (flush floor removed / 1e-25 / 1e-15, ceiling removed / 1e9 / 1e3, input `isfinite` removed, invalid check removed, `k>=0`, `g>=0`, F1 1e9->1e12, F1 `<` vs `<=`, output clamp removed). Three survivors (S1 non-finite `m2` in `isValid`, S2 NaN branch of `toOutput`, S3 ceiling `<=` vs `<`) were closed in commit D by new tests, each failing against its mutant. Post-D evidence: the commit D cleanup batch reported core ctest 69/69 in Debug and Release (the cleanup batch reported 69/69; the count was 67 before D, so D added 2 test cases, and the third survivor was covered by extending the existing Invalid coefficients test), and each of the three D tests failed against its mutant. This was reported by the apply batch and reviewed (lineage `review-20e3d573c5a2a36b` approved), not re-run by a fresh sdd-verify (the verify report is at 4767916).
- TDD: B and C are squashed commits, so RED/GREEN order cannot be shown from git (W3, accepted); it rests on the apply notes.

## Accepted Warnings and Follow-ups

- W3 (accepted): RED/GREEN not verifiable from git history.
- S-c (not done): helpers (kPi/kNaN/kInf, mode lists) duplicated between `test_svf_design.cpp` and `test_svf_filter.cpp`; a shared test header is out of scope (earlier F3).
- S-b (partly done): tolerance literals 1e-6/1e-4 remain inline; the pin setting is held twice (`kPinFc`/`kPinQ`/`kPinFs` and the hand-written `kPin` coefficients) with 0.02/3000/2000 inline.
- Follow-up 1: guard the strict-IEEE (no fast-math) assumption of the NaN/Inf tests in CI/CMake.
- Follow-up 2: the strict-ceiling test follows `kStateCeiling` instead of pinning the literal 1e6.
- Carried from `svf-design`: F2 (named constants in `SvfDesign`), F3 (shared test header), F4 (stopband tolerance), F5 (stale test comments) were NOT taken up by this change (proposal decision) and remain open for `chore/svf-design-followups`.

## Handoff to svf-filter-ramp (slice 2)

- **API extension points**: `derive(const SvfCoeffs&)` is the ramp seam (private static, returns `Run{a1,a2,a3,m0,m1,m2}`); `run_` holds the active coefficients. Add `setTarget(const SvfCoeffs&, int rampSamples)` plus private `current_`, `step_`, `target_`, `remaining_`. At the top of each frame while `remaining_ > 0`: advance `current_`, then `run_ = derive(current_)`; the last step uses `target_`, so it equals `setCoeffs(target_)` exactly. `setCoeffs` must additionally cancel a ramp. Slice-1 signatures and results must not change and the class must stay trivially copyable (SF-1). Validate targets with `isValid` (invalid acts as `SvfCoeffs{}`).
- **State guard constants**: `SvfFilter::kStateFloor` (1e-20) and `SvfFilter::kStateCeiling` (1e6); `guardState` is applied to `ic1eq`/`ic2eq` after the output is computed. The energy argument (`ic1^2 + ic2^2` changes by `-4*g*k*v1^2` with zero input) holds for any `g, k > 0` sequence, so ramps are stable by construction; keep the `|y| <= 1e3` stability assertion far below the 1e6 ceiling. Low-cutoff stall (up to about 1.5e8 samples at 5 Hz/96 kHz) means never assert exact silence at low cutoff.
- **Test file layout**: `tests/test_svf_filter.cpp`, one banner per requirement SF-1..SF-10, every test tagged `[svf]` and `[SF-n]`; helpers (LCG noise, double reference biquad with its own `g`/`k`/mix table, shared denominator helper, named constants, unguarded double model used to pin guard values) live in the file's anonymous namespace. Slice 2 may add a separate file or a section; a shared test header (F3) would avoid growing the duplication. Ramp bit-exactness should be tested with chunks 1/7/512/4096 as in SF-8, including a retarget at the same absolute sample.
- **Strict-IEEE note**: bit-exact and NaN/Inf behaviour assume IEEE semantics (never `/fp:fast` or `-ffast-math`); bit-exact means `memcmp`-equal within one build; never feed `-0.0f` to pass-through tests. Follow-up 1 above (CI/CMake guard) should land before or with slice 2.
- Slice 2 forecast: ~280 lines (~355 with overshoot); stacked on this branch; mind the 800-line budget (this change exceeded it).

## Archive actions

- Delta specs synced to `openspec/specs/svf-design/spec.md` (updated) and `openspec/specs/svf-filter/spec.md` (created) BEFORE the move.
- The change folder was moved (git-staged, rename-aware) to `openspec/changes/archive/2026-12-28-svf-filter/` and edited there; `openspec/changes/svf-filter/` no longer exists. Specs under `specs/` in the archive are the audit-trail deltas.
- Committed as 3a6341a; see Manual archive above for the review and receipt status.

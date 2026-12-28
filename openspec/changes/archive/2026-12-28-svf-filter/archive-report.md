# Archive Report: svf-filter

**Date**: 2026-12-28
**Mode**: hybrid (files + Engram project `repos`)
**Branch**: feat/svf-filter (HEAD 4fee584; PR #3), stacked on `feat/svf-design`
**Archive status**: ARCHIVED MANUALLY on the maintainer's explicit decision, by the same precedent as `svf-design` (`openspec/changes/archive/2026-12-28-svf-design/archive-report.md`). No native receipt binds the final archive state.

## Gate Status

| Gate | Result |
|---|---|
| Task Completion | PASS. All tasks checked in `tasks.md` (B.1-B.4, C.1-C.11, V.1-V.2, D.1). |
| Native Review Receipt | NOT SATISFIED. Native `bind-sdd`/receipt binding is unavailable for this change, as it was for `svf-design`: the post-apply gate cannot be bound after the commits were made. Per the maintainer's instruction this is a manual archive; this agent did not run or re-run any native review command. B and C each had a separate bounded review during apply (see tasks.md). |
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

### Size and budget exception

**Authoritative figures (measured from git by the orchestrator after the archive agent finished):**

| Commit | Content | Added | Removed |
|---|---|---|---|
| A `59d1f74` | SDD docs | 534 | 0 |
| B `e6dbc35` | F1 fix + tests (+ task ticks) | 56 | 9 |
| C `4767916` | SvfFilter, tests, README, doc reconciliation | 688 | 34 |
| D `4fee584` | cleanup, 3 new tests, verify report | 334 | 192 |

Whole PR against its base (`feat/svf-design`): 1384 added / 7 removed in 14 files. Code + tests + README alone: 760 added / 7 removed (net 753). The rest is SDD documentation. Per-commit bounded-review sizes were 534 (A), 65 (B), 722 (C) and 526 (D) changed lines.

Measured against the 800-line budget, the code + tests + README slice is within it (net 753); the whole PR including its documentation is not (1384). This is recorded as a budget exception.

The figures in `proposal.md`, `design.md` and `tasks.md` (A+B+C ~706, D net +142, PR ~848, B ~57, C ~645) are the estimates recorded during apply and cleanup, not git measurements. They were counted on different bases and are superseded by the table above wherever they differ.

## Tests and Mutation Evidence

- Verify run (at 4767916): Debug and Release clean builds, ctest 67/67, 66 Catch2 cases, 117025 assertions, 55 tagged `[svf]`, no compiler warnings (/W4 /WX).
- Mutation spot-check, 17 mutants: 14 killed immediately (flush floor removed / 1e-25 / 1e-15, ceiling removed / 1e9 / 1e3, input `isfinite` removed, invalid check removed, `k>=0`, `g>=0`, F1 1e9->1e12, F1 `<` vs `<=`, output clamp removed). Three survivors (S1 non-finite `m2` in `isValid`, S2 NaN branch of `toOutput`, S3 ceiling `<=` vs `<`) were closed in commit D by new tests, each failing against its mutant. Commit D itself was not re-verified by a fresh sdd-verify run in this archive (the verify report is at 4767916; the D tests were reported as passing by the cleanup batch).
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

## Archive actions and manual-archive note

- Delta specs synced to `openspec/specs/svf-design/spec.md` (updated) and `openspec/specs/svf-filter/spec.md` (created) BEFORE the move.
- The change artifacts were written into `openspec/changes/archive/2026-12-28-svf-filter/` with the doc consistency fixes applied (proposal, design, tasks, verify-report; specs copied verbatim as the audit-trail deltas; no `openspec/changes/svf-filter/` path references needed fixing). The executor had no shell, so this was done as write-new-copies rather than a `git mv`; the old folder `openspec/changes/svf-filter/` must be removed by the maintainer (see the final handoff), otherwise the active changes directory still lists this change.
- Nothing was staged, committed or pushed.
- This archive is manual: no native receipt covers the final archive state (spec sync, folder move, this report). Audit trail: the bounded reviews of commits B and C recorded during apply, and the verify report.

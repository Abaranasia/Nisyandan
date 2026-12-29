# Archive Report: svf-design

**Date**: 2026-12-28
**Mode**: hybrid (files + Engram project `repos`)
**Archive status**: ARCHIVED MANUALLY on the maintainer's explicit decision (2026-12-28). No native receipt binds the final archive state.

## Gate Status

| Gate | Result |
|---|---|
| Task Completion | PASS. 19/19 tasks checked in `tasks.md`. |
| Native Review Receipt | NOT SATISFIED. Native `gentle-ai review bind-sdd` was refused: the compact post-apply gate is not `allow`, and the lifecycle gate reported `scope-changed` because the repository had moved past the staged scope. Engram topics `sdd/svf-design/review/{transaction,ledger,receipt,gate-context}` returned no results. The archive proceeded as a manual override by the maintainer. |
| Verify verdict | PASS WITH WARNINGS (0 CRITICAL). Post-verify fixes recorded in `verify-report.md` addendum. |

Archive actions performed:

- The delta spec WAS synced to `openspec/specs/svf-design/spec.md` (delta framing removed; a "Known limitations" section added).
- The change folder WAS moved to `openspec/changes/archive/2026-12-28-svf-design/`.

Audit trail: the content-bound native receipts for the four earlier commits (below). They cover those commits only. NO native receipt covers the final archive state (spec sync, folder move, this report).

## Engram Observation IDs

| Artifact | Topic key | Observation ID |
|---|---|---|
| Proposal | `sdd/svf-design/proposal` | #923 |
| Spec | `sdd/svf-design/spec` | #925 |
| Design | `sdd/svf-design/design` | #926 |
| Tasks | `sdd/svf-design/tasks` | #927 |
| Verify report | `sdd/svf-design/verify-report` | #932 |
| Review transaction, ledger, receipt, gate-context | `sdd/svf-design/review/*` | not found |

Filesystem copies: `openspec/changes/archive/2026-12-28-svf-design/{proposal.md, specs/svf-design/spec.md, design.md, tasks.md, verify-report.md}`.

## What Shipped

- `Source/core/include/nisyandan/SvfDesign.h` and `Source/core/src/SvfDesign.cpp`: stateless `noexcept` SVF design maths (mode mixes, cutoff and resonance mapping, `makeSvfCoeffs`, `svfResponse`, magnitude, dB and phase wrappers).
- `tests/test_svf_design.cpp` and `tests/test_svf_response.cpp`: 32 `[svf]` test cases, 14640 assertions. The response tests use an independent z-domain reference.
- Suite: 44 tests in total. Debug and Release pass (per verify and post-verify runs).

## Commits

| Commit | Content |
|---|---|
| 5517cb4 | Scaffold (SDD artifacts and header/stub skeleton) |
| 3ab4ee1 | Cleanup |
| aebaaa1 | Docs |
| 98e5a1b | Code, tests and CMake (feature commit) |

Mapping to delivery: 5517cb4 (scaffold) and 3ab4ee1 (cleanup) predate the change; aebaaa1 is the docs-only SDD commit and 98e5a1b is the code and tests commit of the svf-design PR (one PR, two commits, under a recorded size exception).

Line counts: 818 changed lines = 804 lines in the four new source and test files + 14 lines of README and CMake edits.

Receipts (audit trail): review-fbf2e19344d461ae (scaffold), review-42625844bdcfdb60 (cleanup), review-3bec8a62d4690461 (SDD docs), review-001998833ae855ea (SVF code).

## Verify Verdict and Post-Verify Fixes

Verdict: PASS WITH WARNINGS (0 CRITICAL, 3 WARNING, 3 SUGGESTION).

- WARNING 1 (1e-10 floor not pinned): resolved. Test `svfMagnitudeDb floor value is 1e-10` fails under the 1e-300 mutation.
- WARNING 2 (no formal TDD evidence table): resolved by the TDD Cycle Evidence table in `tasks.md`.
- WARNING 3 (REQ-9 NaN arm not demonstrated): resolved by spec wording. The NaN arm is defensive-only and unreachable via the public API.

## Follow-ups (not done)

| Id | Item | Where | Proposed carrier |
|---|---|---|---|
| F1 | `makeSvfCoeffs` yields non-finite `g` for `fs` near DBL_MAX. Fix: bound the effective sample rate above. | `Source/core/src/SvfDesign.cpp` (`effectiveSampleRate`) | `svf-filter` |
| F2 | Named constants for bare numeric literals. | `Source/core/include/nisyandan/SvfDesign.h` (constants), `SvfDesign.cpp` | `svf-filter` (same files as F1) |
| F3 | Shared test-support header to dedupe test helpers. | `tests/test_svf_design.cpp`, `tests/test_svf_response.cpp` | `chore/svf-design-followups` |
| F4 | Tighten the relative tolerance in deep stopbands. | `tests/test_svf_response.cpp` (z-domain tolerance) | `chore/svf-design-followups` |
| F5 | Remove stale "against the stubs" test comments and the unneeded `[[maybe_unused]]`. | `tests/test_svf_design.cpp`, `tests/test_svf_response.cpp` | `chore/svf-design-followups` |

F3..F5 may be folded into `svf-filter` if the user prefers.

## Next Planned Change

`svf-filter`: `SvfFilter.h` per-sample processing, built on the `SvfDesign` API. See the handoff below.

## Handoff to svf-filter

**What svf-filter builds**: `SvfFilter.h` (header-only) with per-sample processing, stereo, a coefficient ramp per sample toward the target set by `setTarget`, denormal and NaN guards, bit-exact output across block sizes 1, 7, 512 and 4096, and stability tests.

**SvfDesign contracts it relies on** (spec `openspec/specs/svf-design/spec.md`):

- REQ-7: `makeSvfCoeffs` returns finite fields for every input; `k` is clamped to [0.02, 2]; `g` is in (0, ~31.8] (`g < 40`).
- All public functions are `noexcept`, stateless, non-allocating and deterministic (REQ-2).
- Invalid sample rates (non-finite or `< 1` Hz) fall back to 48 kHz (REQ-3).

**Known limitation**: F1. REQ-7 can fail for finite sample rates near 1e308; do not assume REQ-7 for `fs > 1e9` until F1 lands (the F1 fix is carried by `svf-filter`).

**Size**: the 800-line review budget needs a slice plan: `SvfFilter` header-only (about 170 lines) plus about 400 lines of tests, plus F1 and F2 changes in `SvfDesign`.

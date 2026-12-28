# Archive Report: mod-lfo-core

**Date**: 2026-12-29
**Mode**: hybrid (files + Engram project `repos`)
**Branch**: feat/mod-lfo-core, HEAD 1bc97e2 (commits 95736d7, 352b854, 1bc97e2), stacked on `feat/svf-filter-ramp`
**Archive status**: ARCHIVED, intentional with warnings

**Manual archive (single explanation)**: the archive agent was not given a structured status with `reviewGate.result: allow`, and no Engram topics `sdd/mod-lfo-core/review/{transaction,ledger,receipt,gate-context}` exist (a search for `sdd/mod-lfo-core/review` returned nothing). The orchestrator directed the archive. It is recorded as intentional-with-warnings, the same way as `svf-filter-ramp`. The review lineages below are the audit trail.

**Residual risk**: no native receipt binds this archive state; no fresh sdd-verify after `1bc97e2`; the strict-IEEE (no fast-math) assumption is unguarded; the docs commit (task 4.1) is `3aef923` (`docs(sdd): archive mod-lfo-core and add mod-lfo main spec`), made after this report was first written.

## Gate Status

| Gate | Result |
|---|---|
| Task Completion | PASS for core tasks. Tasks 1.22 and 4.1 were unchecked in `tasks.md` and are ticked in the archived copy by orchestrator instruction (exceptional reconciliation, reason below). Tasks 2.1 to 2.14 are DEFERRED to `mod-lfo-sample-hold` (S&H and seed) and stay unchecked by design. |
| Native Review Receipt | NOT SATISFIED (no receipt topics in Engram, no structured status). Intentional archive per orchestrator direction; see Manual archive. |
| Verify verdict | PASS WITH WARNINGS (0 CRITICAL, 4 WARNING, 5 SUGGESTION) at 352b854. W1, W2, S1, S2, S3, S5 closed in `1bc97e2`; W3 closed by tick 1.22 and docs commit `3aef923`; W4 goes to the PR description; S4 accepted. Post-verify addendum in `verify-report.md`. |

### Exceptional reconciliation (task checkboxes)

- 1.22 (measure the diff and commit): both code commits exist and the measured total is recorded below. The ~590-line checkpoint was exceeded and resolved by the maintainer's size exception, not by a chained PR. Ticked in the archived copy.
- 4.1 (SDD docs commit): ticked in the archived copy by orchestrator instruction. The docs commit exists as `3aef923`.
- 2.1 to 2.14: DEFERRED, not implementation tasks of this change. They belong to `mod-lfo-sample-hold` and are marked DEFERRED in `tasks.md`.

## Engram Observation IDs

| Artifact | Topic key | Observation ID |
|---|---|---|
| Proposal | `sdd/mod-lfo-core/proposal` | #955 |
| Spec | `sdd/mod-lfo-core/spec` | #957 |
| Design | `sdd/mod-lfo-core/design` | #956 |
| Tasks | `sdd/mod-lfo-core/tasks` | #958 (stale: its preview says 1.1 to 1.21 ticked and batch 1 uncommitted) |
| Verify report | `sdd/mod-lfo-core/verify-report` | #961 (written at 352b854, before the addendum) |
| Review transaction, ledger, receipt, gate-context | `sdd/mod-lfo-core/review/*` | not found in Engram (no native receipt) |
| Review lineages | `review-4dfacb8d2d4219b5`, `review-bd4c429edf3ac7b7`, `review-12ade266e4cdbdd3` | commit-level lineages, see Reviews |

Note: the Engram copies predate the archive-time edits. The filesystem files are authoritative: the tasks file (1.22 and 4.1 ticked in the archived copy), the verify report (post-verify addendum) and the spec (the main spec was derived from it).

## What Shipped

- `Source/core/include/nisyandan/Lfo.h` (header-only, JUCE-free): `Lfo` and `LfoShape : int` with `Sine = 0`, `Triangle = 1`, `SawUp = 2`, `SawDown = 3`, `Square = 4`, `SampleAndHold = 5` (reserved).
- Phase model: `double` phase in [0, 1) plus `uint64_t` cycle counter; `value()` is const and equals the next `tick()`; `tick()` returns then advances; `process(out, n)` loops over `tick()`.
- Rate: requested rate stored, increment derived; effective rate clamped to `[0, min(50, 0.25 * cr)]` Hz; control rate sanitised to 1500 Hz outside [1, 1e9].
- Shapes: sine, triangle, saw up, saw down, square with pulse width clamped to [0.05, 0.95].
- Offset and `setPhase` wrapped at evaluation and in setters; NaN and infinite inputs sanitised; unknown shape evaluates as sine.
- Lifecycle: `reset()`, `prepare()`, `retrigger()`, `setPhase()`, `setRateHz()`, `setShape()`, `setPulseWidth()`, `setPhaseOffset()`.
- Reserved, no effect: `SampleAndHold` evaluates as sine; `setSeed` stores a seed kept by `reset()` and `prepare()`. S&H and the seed move to `mod-lfo-sample-hold`.
- Tests: `tests/test_lfo.cpp` (`[lfo]`, 21 cases after `1bc97e2`), registered in `tests/CMakeLists.txt`.
- README: status paragraph and core row list `Lfo` (sample-and-hold stated as reserved).

## Commits and Size

Measured from git by the orchestrator against the parent branch:

| Commit | Content | Lines (+/-) |
|---|---|---|
| 95736d7 | feat(core): Lfo phase accumulator, five shapes, sanitising, lifecycle | +869/-0 |
| 352b854 | test(core): tests for the feat commit | +116/-16 |
| 1bc97e2 | test(core): cleanup tests (two cases, README, comment qualifiers, spec sentence) | +41/-4 |
| 3aef923 | docs(sdd): archive mod-lfo-core and add mod-lfo main spec (task 4.1) | not measured here (docs only) |

Code + tests + README, measured for the whole branch against the parent: **+1007/-1 in 4 files** (`Lfo.h` 141, `test_lfo.cpp` 861, `README.md` 4/-1, `tests/CMakeLists.txt` 1).

- Budget: 800 changed lines (code + tests + README). **Over budget.** SIZE EXCEPTION accepted by the maintainer. Decision recorded: ship as one PR; defer S&H and seed to `mod-lfo-sample-hold`. Why: `Lfo.h` is about 141 lines, and the tests are data-heavy (exact-grid models, input matrices) and back a 43+ mutant suite.
- Per-commit sums (1026 insertions, 20 deletions) double count lines that a later commit rewrote. The branch total above is the figure to use.

## Reviews

| Commit | Lens set | Lineage | Result |
|---|---|---|---|
| 95736d7 | 4R (risk, resilience, readability, reliability) | `review-4dfacb8d2d4219b5` | 0 blockers; suggestions closed in 352b854 |
| 352b854 | reliability | `review-bd4c429edf3ac7b7` | no findings |
| 1bc97e2 | reliability | `review-12ade266e4cdbdd3` | no findings |

Tool finding: a single-lens `review finalize` needs `--evidence`. Recorded as a process learning.

## Verify Outcome

PASS WITH WARNINGS at 352b854 (0 CRITICAL, 4 WARNING, 5 SUGGESTION), then closed in `1bc97e2`:

- Independent mutation run at 352b854: 106 mutants, 96 killed, 10 survived.
  - 6 equivalent: M09, M10 (triangle `<=` at 0.25 and 0.75), M25 (width clamp `w <= kMin`), M31 (`hz >= 0`), M82 and M83 (`process` checks for `n`, covered by the loop guard).
  - 1 unobservable: M57 (`reset()` clears `seed_`; no getter).
  - 1 untestable: M97 (`cycle_` as `uint32_t`; needs 2^32 wraps and no cycle setter is in scope).
  - 2 test gaps, both closed in `1bc97e2`: M78 (`SampleAndHold` returns 0) by case `LFO-2 Reserved SampleAndHold evaluates as Sine`; M93 (default requested rate 1.0 changed to 2.0) by case `LFO-2 Default rate is 1 Hz after prepare without setRateHz`.
- Apply agent's own mutants: 43 + 9 + 2, all killed.
- Counts after `1bc97e2`: core ctest 109 to 111 in Debug and Release; `[lfo]` 19 to 21 cases; 779 to 854 assertions.
- Verify warnings and suggestions: W1 (README) closed; W2 (default rate) closed; W3 (tick 1.22, docs commit `3aef923`) closed; W4 (size exception) recorded in the PR description; S1 closed (test pins `SampleAndHold` as sine; to be replaced by `mod-lfo-sample-hold`); S2 closed (spec Reserved section); S3 closed (Lfo.h comment on early or late edges); S4 accepted (uint64 cycle wrap untestable without a cycle setter); S5 closed (Lfo.h comments qualified "once sample-and-hold lands").
- No fresh sdd-verify after `1bc97e2` (carried follow-up).

## Specs Synced

| Domain | Action | Details |
|---|---|---|
| `mod-lfo` (`openspec/specs/mod-lfo/spec.md`) | Created (new capability) | Built from the change spec `specs/mod-lfo/spec.md`: LFO-1 to LFO-9, LFO-12, LFO-13 in full; LFO-10 and LFO-11 as reserved stubs; "Reserved / deferred", "Test files and layout" and "Out of scope" rewritten as current state, with S&H pointing to `mod-lfo-sample-hold`. |

Deviation from the change spec, recorded for traceability: the main spec adds one scenario under LFO-2, "Default rate after prepare" (fresh `Lfo`, `prepare(1500)`, 1500 ticks give one cycle at 1 Hz). It pins the behaviour of the `1bc97e2` test. The archived change spec does not contain this scenario.

No other main spec was changed.

## Accepted Follow-ups

- Strict-IEEE and fp-contract guard chore (reject `/fp:fast` and `-ffast-math`; pin floating-point contraction, for example `-ffp-contract=off` or the MSVC equivalent). Not landed. The `Lfo` code itself only needs the no-fast-math half (all products feeding additions are exact, so FMA cannot change the bits); the contraction pin matters for the bit-exact tests of `SvfFilter`. The guard chore covers both. Land before or with the next slice; mention in the PR description.
- Naive saw and square alias at control rate. Mitigated by the 50 Hz cap; documented in `Lfo.h`.
- One-cell modulation latency: `SvfFilter::setTarget` lands at the end of its ramp, so values reach the filter one cell late. Owned by `mod-filter-drive`.
- Sine is bit-exact only within one build (`std::sin` is not specified bit for bit).
- The `process()` checks `n <= 0` are equivalent to the loop guard; kept for clarity.
- The uint64 cycle wrap is untestable without a cycle setter (S4); out of scope.
- The `LFO-2 Reserved SampleAndHold evaluates as Sine` case is to be removed or replaced by `mod-lfo-sample-hold`.
- No fresh sdd-verify after `1bc97e2`.

## Seed Folder (not archived)

`openspec/changes/mod-lfo-sample-hold/` stays in `openspec/changes/`, un-archived. It is the seed for the next change: a draft spec (LFO-10, LFO-11 and the S&H scenarios, with SplitMix64 vectors checked against the published reference for seed 0) and a README with open questions (retrigger replay semantics, S&H accessor fit, seed semantics, per-LFO seeding). Not touched by this archive.

## Roadmap (next)

`mod-lfo-sample-hold`, `mod-adsr`, `mod-matrix`, `mod-filter-drive` (ModGrid and driver), `mod-env-follower`, `plugin-modulation`.

Open decisions from the exploration, carried forward: ADSR gate source, time semantics, `kModBlock` 32.

## Process Learning

- A single-lens `review finalize` needs `--evidence` (same finding as `svf-filter-ramp`).

## Archive Actions

- Main spec created at `openspec/specs/mod-lfo/spec.md` BEFORE the move.
- Verify addendum appended to `openspec/changes/mod-lfo-core/verify-report.md` (verdict unchanged).
- Change folder copied to `openspec/changes/archive/2026-12-29-mod-lfo-core/` (proposal.md, design.md, tasks.md with 1.22 and 4.1 ticked, verify-report.md with addendum, archive-report.md, specs/mod-lfo/spec.md). The original folder `openspec/changes/mod-lfo-core/` was removed afterwards.

## Risks and Unreconciled Items (recorded outcomes)

- The docs commit (task 4.1) exists as `3aef923` (`docs(sdd): archive mod-lfo-core and add mod-lfo main spec`). The old `openspec/changes/mod-lfo-core/` folder was removed.
- The archive copies were compared byte for byte against the originals at archive time (the wording fixes in the follow-up docs commit then edited the archived proposal, design, tasks, spec and this report on purpose): proposal, design, archive-report and spec were identical; `tasks.md` differed only by the 1.22 and 4.1 ticks and their notes; `verify-report.md` differed only by line endings and one reworded table cell.
- The Engram copies (#955 to #961) predate archive-time edits. The tasks copy (#958) is stale.
- Test and line counts in the addendum and in this report are orchestrator measurements. The archive agent could not re-run tests or diff the repository (no shell).

# Archive Report: svf-filter-ramp

**Date**: 2026-12-28
**Mode**: hybrid (files + Engram project `repos`)
**Branch**: feat/svf-filter-ramp, HEAD 3ea9064, stacked on `feat/svf-filter` (archived at 3a6341a)
**Archive status**: ARCHIVED, intentional with warnings (manual archive, see below)

**Manual archive (single explanation)**: no native SDD review receipt exists for this change. The Engram topics `sdd/svf-filter-ramp/review/{transaction,ledger,receipt,gate-context}` were searched and are absent, and no structured status with `reviewGate.result: allow` was provided to the archive agent. The owner explicitly requested the archive, as for `svf-filter` (`openspec/changes/archive/2026-12-28-svf-filter/archive-report.md`). The review lineages listed below are the audit trail, and the archive is recorded as intentional-with-warnings.

**Residual risk**: no native receipt binds this archive state; no fresh sdd-verify after `3ea9064`; the strict-IEEE (no fast-math) assumption is unguarded; the 1e308 `b - a` overflow suggestion is not fixed; W-5 is closed by apply-progress #950 only.

## Gate Status

| Gate | Result |
|---|---|
| Task Completion | PASS for implementation tasks (1.1-3.5 checked). 4.1 (SDD docs commit) is ticked and landed as `87b56fd`. |
| Native Review Receipt | NOT SATISFIED (no receipt topics in Engram). Intentional archive per owner request; see Manual archive. |
| Verify verdict | PASS WITH WARNINGS (0 CRITICAL, 5 WARNING, 4 SUGGESTION) at 86bd21a. Test gaps W-1..W-4, S-1, S-2 closed in `3ea9064`; W-5 closed by apply-progress #950. Post-verify addendum in `verify-report.md`. |

## Engram Observation IDs

| Artifact | Topic key | Observation ID |
|---|---|---|
| Proposal | `sdd/svf-filter-ramp/proposal` | #946 |
| Spec | `sdd/svf-filter-ramp/spec` | #947 |
| Design | `sdd/svf-filter-ramp/design` | #948 |
| Tasks | `sdd/svf-filter-ramp/tasks` | #949 |
| Apply progress (TDD evidence, batch 4, W-5) | `sdd/svf-filter-ramp/apply-progress` | #950 (4 revisions) |
| Verify report | `sdd/svf-filter-ramp/verify-report` | #951 |
| Review transaction, ledger, receipt, gate-context | `sdd/svf-filter-ramp/review/*` | not found in Engram (no native receipt) |

Note: the Engram copies of proposal, spec, design and tasks predate the archive-time edits. The archived filesystem files are authoritative. The verify-report Engram copy predates the post-verify addendum.

## What Shipped

- `Source/core/include/nisyandan/SvfFilter.h`: `setTarget(const SvfCoeffs&, int rampSamples) noexcept`, a linear ramp of `g, k, m0, m1, m2` in closed form (`a + t*(b - a)`, `t = pos*invLength`) with landing on the exact sanitised target. Retarget starts from the current value; same-target is a no-op; `N <= 0` and `setCoeffs` snap and cancel; invalid targets are sanitised to `SvfCoeffs{}` and ramped to pass-through. `reset()` mid-ramp jumps to the target; `prepare()` cancels.
- Tick extraction (commit 11704dd): the slice-1 frame body moved verbatim into `tick(ChannelState&, const Run&, float)`, behind an oracle characterisation test. Output unchanged.
- Tests: `tests/test_svf_filter.cpp` (ramp cases tagged with their SF IDs; existing cases unmodified), plus the 3ea9064 gap-closing cases. Core ctest is 90/90 at 3ea9064 (`[svf]` 78 cases, 24126 assertions).
- README status lines updated to state that ramping is in.
- Specs synced at archive (see below): main `svf-filter` spec merged, main `svf-design` out-of-scope text updated.

## Specs Synced

| Domain | Action | Details |
|---|---|---|
| `svf-filter` (`openspec/specs/svf-filter/spec.md`) | Updated | MODIFIED SF-1, SF-2, SF-8, SF-10 replaced in place; ADDED SF-11, SF-12, SF-13, SF-14 appended in order after SF-10. Purpose and Out of scope rewritten (no "next change: ramping" text left). Conventions gained the delta definitions (ramp length, current value, sanitised target, settled, ramp model, full scale). SF-3, SF-4, SF-5, SF-6, SF-7 and SF-9 untouched. The "(Previously: ...)" notes of the delta were not carried into the main spec, following the `svf-filter` and `svf-design` precedent. |
| `svf-design` (`openspec/specs/svf-design/spec.md`) | Updated | The Out of scope paragraph said coefficient ramping was "the next change". It now states that ramping is implemented by `svf-filter` (`setTarget`), landed in `svf-filter-ramp`. No other text changed. |

Delta preamble note: the delta's preamble said "SF-11 to SF-15" but only SF-11..SF-14 are defined; the preamble was corrected to SF-14 at archive time. No SF-15 exists.

## Commits

| Commit | Content |
|---|---|
| 11704dd (A) | refactor(core): extract SvfFilter tick, with oracle test |
| 01303f2 (B) | feat(core): add SvfFilter::setTarget coefficient ramp, tests SF-1..SF-12 cases, header, README |
| 86bd21a (C) | test(core): ramp stability (SF-13) and zipper reduction (SF-14) |
| 3ea9064 (D) | test(core): closes verify W-1..W-4, S-1, S-2 (5 new cases, 1 extended, perSampleRamp helper) |
| (docs commit) | `87b56fd` docs: archive svf-filter-ramp and promote main specs. Its size is not measured here; see PR description. |

### Size

Measured from git by the orchestrator:

| Commit | Content | Lines (+/-) |
|---|---|---|
| A 11704dd | refactor tick | 75 (+66/-9) |
| B 01303f2 | feat setTarget | 487 (+471/-16) |
| C 86bd21a | tests SF-13/14 | 51 |
| D 3ea9064 | test gaps | 103 (+98/-5) |

Code + tests + README: about 716 changed lines (sum of the per-commit figures above), within the 800-line budget. Per-commit sums can double count lines that a later commit rewrote, so treat 716 as an upper-bound style figure, not a whole-PR diff. The whole PR including the SDD docs commit is not measured here and will be reported in the PR description.

## Verify Outcome

PASS WITH WARNINGS at 86bd21a, then the test gaps closed:
- W-1..W-4, S-1, S-2 closed by `3ea9064`. Core ctest 85 to 90, `[svf]` 73 to 78 cases, assertions 23985 to 24126.
- The nine surviving mutants M04, M07, M09a/b/e, M11a/b, M35, M38 were re-run by the apply agent and killed.
- W-5 closed by apply-progress #950.
- No fresh sdd-verify after `3ea9064` (carried follow-up).

## Review Lineages

| Commit | Lens set | Lineage | Result |
|---|---|---|---|
| A 11704dd | reliability | `review-ad2f052c21a8206e` | findings not supplied to the archive agent (lineage only) |
| B 01303f2 | 4R (risk, resilience, readability, reliability) | `review-b5ed699d31d166e5` | 3 suggestions: duplicated reference loop, mixed test case, theoretical `b - a` overflow for mix gains near 1e308 of opposite sign |
| C 86bd21a | reliability | `review-84130ebaa8775d37` | no findings |
| D 3ea9064 | reliability | `review-5542650802813328` | no findings |

Tool finding: single-lens `review finalize` needs `--evidence`.

## Accepted Follow-ups

- Strict-IEEE / no-fast-math guard chore (`/fp:fast` and `-ffast-math` must be rejected in CMake; also pin floating-point contraction, `/fp:precise` with `-ffp-contract=off` or the MSVC equivalent, because the bit-exact tests compare a header expression with a test-side copy and fused multiply-add could round them differently). Not landed. The bit-exact tests depend on it. Should land before or with the next slice.
- The 1e308 `b - a` overflow suggestion from review B (mix gains of opposite sign near 1e308). The mix never feeds the state and output stays finite, so this is accepted, not fixed.
- Duplicated reference loops in two older tests.
- S-3 and S-4 optional test suggestions (same-mode ramp pairs; literal copy-at-300 comparison for "Snap cancels a ramp"). Skipped.
- No fresh sdd-verify after `3ea9064`.
- Design risk: ramp smoothing must be done by the caller in the octave domain. A wide ramp near `0.49*fs` is steep in pitch and close to a snap.

## Roadmap (next)

LFOs, envelope, mod matrix; APVTS wiring; chart UI; external modulation; CI, pluginval and sanitizers; license decision.

## Archive Actions

- Delta specs merged into `openspec/specs/svf-filter/spec.md` (MODIFIED and ADDED blocks applied) and the `svf-design` out-of-scope text updated, BEFORE the move.
- The change folder was copied to `openspec/changes/archive/2026-12-28-svf-filter-ramp/` (proposal.md, design.md, tasks.md, verify-report.md with the post-verify addendum, specs/svf-filter/spec.md, archive-report.md). The originals under `openspec/changes/svf-filter-ramp/` were verified byte-identical to the copies and then removed by the orchestrator, so only the archive folder remains.
- Tasks: 4.1 (SDD docs commit) is ticked in the archived tasks.md; the commit is `87b56fd`.

# Archive Report: mod-lfo-sample-hold

**Change**: mod-lfo-sample-hold
**Archived**: 2026-12-29
**Archive folder**: `openspec/changes/archive/2026-12-29-mod-lfo-sample-hold/` (moved before this phase, not moved again)
**Store mode**: hybrid (Engram + filesystem)
**Closure**: intentional-with-warnings (verification PASS WITH WARNINGS, 0 critical)

## Artifact Traceability

| Artifact | Engram observation | Filesystem |
|---|---|---|
| proposal | #977 `sdd/mod-lfo-sample-hold/proposal` | `proposal.md` |
| spec (delta) | #980 `sdd/mod-lfo-sample-hold/spec` | `specs/mod-lfo/spec.md` |
| design | #979 `sdd/mod-lfo-sample-hold/design` | `design.md` |
| tasks | #981 `sdd/mod-lfo-sample-hold/tasks` | `tasks.md` |
| verify-report | #987 `sdd/mod-lfo-sample-hold/verify-report` | `verify-report.md` |
| review transaction / ledger / receipt / gate-context | not found in Engram | none |

## Task Completion Gate

`tasks.md` (and observation #981) has 17 of 17 tasks checked (`- [x]`). No stale-checkbox reconciliation was needed or performed.

## Review Gate

No `sdd/mod-lfo-sample-hold/review/{transaction,ledger,receipt,gate-context}` observations exist, and no structured status with `reviewGate.result: allow` was supplied to this phase. The verify report also states "Not checked: review receipt or lifecycle gate". The archive was executed on the user's explicit instruction. This is recorded as a known gap, not as a verified pass.

## Specs Synced

Domain `mod-lfo`: `openspec/specs/mod-lfo/spec.md` updated in place (main spec created earlier; this change merged the delta).

| Delta section | Action |
|---|---|
| ADDED LFO-10 Sample-and-hold hash and value mapping | Replaced the reserved LFO-10 requirement in place (no duplicate) |
| ADDED LFO-11 Sample-and-hold behaviour and seed | Replaced the reserved LFO-11 requirement in place (no duplicate) |
| MODIFIED LFO-1, LFO-2, LFO-5, LFO-8, LFO-9, LFO-12, LFO-13 | Applied: text and scenarios updated; new S&H scenarios added under LFO-2, LFO-8 and LFO-9 |
| REMOVED | None |
| Non-requirement: Scope, Purpose, Conventions | Updated per the delta table; S&H definitions (`k`, periodic shapes, six shapes, exact S&H comparison, citation) added |
| Non-requirement: Reserved / deferred | Section deleted |
| Non-requirement: Test files and layout | Rewritten: LFO-1 through LFO-13 covered, no "reserved" wording |
| Non-requirement: Out of scope | S&H item removed; automatic seeding added; remaining items kept |

Delta-only annotations `(Previously: ...)` were not copied into the main spec, since they record change history rather than behaviour. Requirements LFO-3, LFO-4, LFO-6 and LFO-7 are untouched.

Counts: 2 requirements replaced in place (LFO-10, LFO-11), 7 requirements modified, 0 removed, 0 requirements duplicated.

## Verification Carried Forward

From #987 (verdict pass, 0 blockers, 0 critical, requirements 9/9, scenarios 47/47):
- Debug 131/131 and Release 131/131 ctest passed, including `core_links_no_juce`. Clean rebuild, no warnings.
- Tasks 17/17 complete.

## Warnings Carried Forward

1. Oracle gap: 14 of the 15 SplitMix64 known-answer hashes are not verified against an external source (no JDK, task 1.1). Only seed 0, k = 0 matches the published reference. The Python recomputation and the test model share the same formula, so a shared transcription error would not be caught. Disclosed in the spec, the test comment and the change README.
2. `tests/test_lfo.cpp` (about line 1198): the LFO-12 S&H anchor derives `k` from `Lfo::cycle()` and `phase()`, while the spec conventions require a model that does not call `Lfo`. Other S&H cases use the independent `IntPhase` model. Not fixed in this phase (no source edits allowed).
3. `design.md` still has the JDK open question unchecked, although the change README resolves it.
4. Authored diff outside `openspec/` is 453 lines, above the 400-line review budget and within the 800-line project budget. Recorded as `size:exception` in the tasks forecast.
5. Review receipt not validated (see Review Gate).

## Lifecycle Notes

- No source edits, commits or pushes were made by this phase.
- Engram save uses `topic_key` `sdd/mod-lfo-sample-hold/archive-report`, type `architecture`, with `capture_prompt: false`, and omits `project` as instructed.

# Archive Report: plugin-filter-wiring

**Date**: 2027-01-01
**Mode**: hybrid
**Status**: Intentional archive with warnings. Native review receipt NOT satisfied (see Gates).

## Actions

- Main specs created (new capabilities, no existing main spec, no merge needed) at:
  - `openspec/specs/core-fp-guard/spec.md`
  - `openspec/specs/filter-engine/spec.md`
  - `openspec/specs/plugin-filter/spec.md`
  - `openspec/specs/plugin-state/spec.md`
- Each delta spec contains only full requirement blocks (no ADDED/MODIFIED/REMOVED/RENAMED sections), so it was copied verbatim. Existing main specs `svf-design`, `svf-filter`, `mod-envelope`, `mod-lfo` were not touched.
- Change folder move: PENDING. The archive agent had no move tool. The orchestrator must run:
  `Move-Item -LiteralPath 'H:\Proyectos\Juce\Plugins\Nisyandan\openspec\changes\plugin-filter-wiring' -Destination 'H:\Proyectos\Juce\Plugins\Nisyandan\openspec\changes\archive\2027-01-01-plugin-filter-wiring'`
  This report sits inside the change folder, so it moves with it.
- No source edits, commits or pushes made by archive.

## Source Observations (Engram traceability)

| Artifact | Topic key | Observation ID |
|---|---|---|
| Proposal | sdd/plugin-filter-wiring/proposal | #967 |
| Spec | sdd/plugin-filter-wiring/spec | #968 |
| Design | sdd/plugin-filter-wiring/design | #969 |
| Tasks | sdd/plugin-filter-wiring/tasks | #970 |
| Apply progress | sdd/plugin-filter-wiring/apply-progress | #971 (cited by verify report, not re-read) |
| Verify report | sdd/plugin-filter-wiring/verify-report | #972 |
| Review transaction, ledger, receipt, gate-context | sdd/plugin-filter-wiring/review/* | none found |

Filesystem sources: `openspec/changes/plugin-filter-wiring/` (proposal.md, design.md, exploration.md, tasks.md, verify-report.md, specs/{filter-engine,plugin-filter,plugin-state,core-fp-guard}/spec.md). Engram #968 matches the delta files.

## Gates

- **Verify**: PASS. 0 CRITICAL, 0 WARNING, 4 SUGGESTION (#972). Requirements 13/13, scenarios 21/21. Core 177/177 and plugin 194/194 in Debug and Release, all exit 0.
- **Task completion**: 22/22 tasks checked in `tasks.md` (1.1 to 1.10, 2.1 to 2.11, 3.1). No stale checkboxes, no reconciliation needed.
- **Native review receipt**: PENDING. No `reviewGate.result: allow` status was supplied and no `sdd/plugin-filter-wiring/review/*` topics exist. The archive skill normally blocks on this with no override. The orchestrator chose to run the receipt after archive, and the user explicitly approved that order. Recorded as an intentional archive with warnings. The receipt must be run and validated against the final candidate before the cycle is treated as closed.
- **Size budget**: 1141+/145- lines outside openspec against main, over the 800 budget. `tasks.md` records an approved `size:exception`.

## Warnings Carried Forward

1. Review receipt pending (see Gates). Pre-commit, pre-push and pre-PR gates must validate the receipt, and it must cover the uncommitted tasks 2.11 and 3.1 edits.
2. Manual host check (2.11) and pluginval predate the task 3.1 include in `Adsr.h`. pluginval was not re-run (#972).
3. Verify suggestions, unresolved: S1 fast-math probes cover `SvfDesign.h` and `FilterEngine.h` only transitively, and FE-1 no-allocation is not asserted. S2 a non-numeric state value clamps to the range minimum, not the default. S3 the design open question and proposal success-criteria boxes are unchecked. S4 the guard paragraph in `design.md` does not mention `Adsr.h`.

## Follow-up

- Move the change folder (command above).
- Run `gentle-ai review validate` or the native review receipt for the final candidate, then the pre-commit gate.
- Optionally tick the proposal success-criteria boxes and refresh `design.md` guard paragraph (S3, S4).

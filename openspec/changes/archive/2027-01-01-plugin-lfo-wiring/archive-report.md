# Archive Report: plugin-lfo-wiring

**Date**: 2027-01-01
**Mode**: hybrid
**Status**: Intentional archive before review. Native review receipt NOT satisfied (see Gates).

## Actions

- Main spec created (new capability): `openspec/specs/filter-modulation/spec.md` (FM-1 to FM-5). The delta header was adapted to the style of the existing main specs.
- Main specs updated (only the modified requirements replaced, all others kept):
  - `openspec/specs/filter-engine/spec.md`: FE-2, FE-3
  - `openspec/specs/plugin-filter/spec.md`: PF-1, PF-4
  - `openspec/specs/plugin-state/spec.md`: PS-1 (renamed from "Schema 2 round-trip" to "Schema 3 round-trip"), PS-2
  - `openspec/specs/core-fp-guard/spec.md`: FG-1
- Change folder moved to `openspec/changes/archive/2027-01-01-plugin-lfo-wiring`.
- No source edits, commits or pushes made by archive.

## Why archived before review

The `sdd-archive` agent blocked because its rule wants an approved review first. The orchestrator asked the user "Can I archive before the review, as we did before?" and the user answered "yes go ahead". This is therefore an intentional archive before review. The spec merge and this report were done as a separate mechanical task.

## Gates

- **Verify**: PASS WITH WARNINGS, after the user's listening check (task 4.5: no clicks in any LFO mode, both LFOs work as expected). 0 CRITICAL, 1 WARNING, 3 SUGGESTION. Requirements 12/12, scenarios 20/20. Core 198/198 and plugin 222/222 in Debug and Release; pluginval strictness 5 passed. The opening paragraph, Completeness table and C1 entry of `verify-report.md` record the state before the listening check.
- **Native review receipt**: PENDING. It must be run and validated against the final candidate before the cycle is treated as closed.
- **Size budget**: about 1069 changed lines, over the 800 budget. `size:exception` approved by the user (`tasks.md`).

## Warnings Carried Forward

1. Native review pending. The pre-commit, pre-push and pre-PR gates must validate the receipt.
2. W1: `tests/plugin/golden/state_v3.bin`, `Source/core/include/nisyandan/FilterModulation.h` and `tests/test_filter_modulation.cpp` are untracked and must be included in the commit (task 3.7 is checked, but its commit part is not done).
3. The old-session check by ear was not reported; it is covered by the golden state tests.
4. Suggestions, unresolved: S1 the extremes test uses loose cutoff bounds; S2 fast-math probes cover `SvfDesign.h` and `FilterEngine.h` only transitively; S3 `openspec/config.yaml` still says pluginval is not configured.

## Follow-up

- Run the native review for the final candidate, then the pre-commit gate.

# Tasks: LFO Sample-and-Hold and Seed

## Review Workload Forecast

| Field | Value |
|---|---|
| Estimated changed lines | 275-420 (header 45, tests 220-360, README 8; SDD docs excluded) |
| 400-line budget risk | Medium (project budget: 800) |
| Chained PRs recommended | No |
| Suggested split | Single PR |
| Delivery strategy | exception-ok |
| Chain strategy | size-exception |

Decision needed before apply: No
Chained PRs recommended: No
Chain strategy: size-exception
400-line budget risk: Medium

### Suggested Work Units

| Unit | Goal | PR | Focused test | Runtime harness | Rollback |
|---|---|---|---|---|---|
| 1 | S&H, seed, tests, docs | PR 1 | `ctest --test-dir build -C Debug --output-on-failure` | N/A: no caller or plugin wiring | `Lfo.h`, `test_lfo.cpp`, `README.md` |

One work-unit commit for code, tests and README; never commit the RED state.

## Phase 1: Oracle

- [x] 1.1 Check the 15 spec hashes (64-bit) against Java `SplittableRandom(seed).nextLong()`, confirming the published seed 0 value first. Mismatch: stop. No JDK: record as unverified, continue. Result: no JDK, not run; only the seed 0 first value is externally verified.

## Phase 2: RED (`tests/test_lfo.cpp`)

- [x] 2.1 Add literal vectors (provenance comment) and sequential model. LFO-10: "Model matches the vectors" (passes without `Lfo`).
- [x] 2.2 LFO-10: "Lfo outputs equal the vectors", "Vectors through the wrap", "Default seed", "Extreme seeds and range".
- [x] 2.3 LFO-11: "Constant within a cycle", "Deterministic per seed", "Tested seeds differ", "Distribution".
- [x] 2.4 LFO-11: "Seed change keeps position", "Seed change mid-hold", "Shape switch"; seed `s + gamma` equals seed `s` one cycle later.
- [x] 2.5 LFO-2: "S&H replays and keeps the seed", "Retrigger moves to the next S&H value", "Retrigger with offset repeats once", "Retrigger skips an unheard value".
- [x] 2.6 LFO-8: "Offset steps S&H", "Offset sum rounding to 1" (S&H part); LFO-9: "S&H value follows the cycle, not the phase".
- [x] 2.7 LFO-1/12: S&H in "value() is const and equal to the next tick", "Copy continues identically", "Chunk sizes", "Rate change at the same absolute tick", "Retrigger and setPhase at the same absolute tick", "Process equals repeated tick"; anchor to the model. Keep `kShapes` unchanged.
- [x] 2.8 LFO-13: add S&H to "Input matrix". Replace the reserved-as-Sine case; update the file header comment.
- [x] 2.9 Build and run; record which new cases fail. Any passing on Sine needs a mutant in 4.1.

## Phase 3: GREEN

- [x] 3.1 `Source/core/include/nisyandan/Lfo.h`: derive `k` in the `value()` wrap branch; add private static `randomAt` and the `SampleAndHold` case, per design.
- [x] 3.2 Same file: remove "reserved" comments; document `setSeed`, shifted seeds, retrigger repeat/skip.

## Phase 4: Verify

- [x] 4.1 Apply design mutants temporarily; each "must fail" one breaks a test; restore.
- [x] 4.2 Debug and Release: build without warnings, all ctest pass, including `core_links_no_juce`; other-shape tests unchanged.

## Phase 5: Docs

- [x] 5.1 `README.md`: S&H implemented; give each LFO a distinct seed.
- [x] 5.2 `openspec/changes/mod-lfo-sample-hold/README.md`: replace "seed, not yet proposed" status and resolve open questions; keep the Verified section (spec cites it), adding the 1.1 and 4.2 results.

Main spec updates happen at archive.

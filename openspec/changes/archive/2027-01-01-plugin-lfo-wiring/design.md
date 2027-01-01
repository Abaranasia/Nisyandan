# Design: Plugin LFO Wiring

## Technical Approach

A header-only `FilterModulation` owns two `Lfo`s and four depth smoothers. `FilterEngine` ticks it once per 32-sample cell and adds its offsets to the smoothed base. The plugin only copies eight more atomics per block. Nothing modulated reaches a parameter.

## Architecture Decisions

| Topic | Choice | Rejected | Why |
|---|---|---|---|
| Parameter entry | New `FilterEngine::setModulation()` | Field in `FilterParams` | Existing `FilterParams` calls and tests stay untouched |
| "Unmodulated" | Decided per destination | One global flag | Resonance-only modulation keeps the exact cutoff; all depths 0 still gives today's path |
| Cutoff offset | Existing `cutoffHzFromOctaves(base, octaves)` | Add to log2 before `exp2` | Base code stays verbatim; offset 0 returns the base exactly |
| Depth smoothing | 10 ms, one step per cell | Smoothing LFO output | Keeps fast shapes; edges already ramp over one cell |
| Rate and shape | Unsmoothed; phase is continuous | Glide or fade | A shape step ramps over one cell, like a square edge |
| Sample & Hold seeds | 1 (LFO 1), 2 (LFO 2), set in the constructor | Persisted or random | `Lfo.h` documents such seeds as sharing no hash within 2^30 cycles |

## Interfaces / Contracts

```cpp
// FilterModulation.h
struct LfoParams {
    float rateHz = 1.0f, cutoffDepth = 0.0f, resonanceDepth = 0.0f; // octaves; resonance units
    LfoShape shape = LfoShape::Sine;
};
struct ModulationParams { LfoParams lfo[2]; };
struct ModulationOffsets {
    double octaves = 0.0, resonance = 0.0;
    bool cutoffActive = false, resonanceActive = false;
};
class FilterModulation {
public:
    static constexpr int kNumLfos = 2;
    FilterModulation() noexcept;                                      // fixed seeds
    void prepare(double controlRate, double smoothingSeconds) noexcept; // then reset()
    void reset() noexcept;            // LFO phase and cycle 0; next tick snaps depths; keeps parameters
    void setParams(const ModulationParams&) noexcept;
    ModulationOffsets tick() noexcept; // once per cell
};
// FilterEngine.h
void setModulation(const ModulationParams& p) noexcept;
```

`FilterEngine::prepare()` calls `modulation_.prepare()` and `FilterEngine::reset()` calls `modulation_.reset()`.

`setParams`: a non-finite field keeps its last valid value; depths clamp to ±8 octaves and ±1; `Lfo` clamps the rate. The engine passes `sampleRate_ / kCellSamples` and its existing `kSmoothingSeconds`.

The envelope slice can append a field to `ModulationParams`, add to the same sums and give `tick()` a gate. No hooks are added now.

## Data Flow

    atomics -> setParams + setModulation (latched)
    each cell: base smoothers -> modulation tick -> offsets -> clamp -> design -> mode mix -> ramp

`updateCell()` order:

1. Snap or retarget the base smoothers and mode, then step them (unchanged).
2. Compute the base `cutoff` with today's expression (unchanged).
3. `m = modulation_.tick()`, always, even at depth 0. For each LFO it snaps or retargets the depths, steps them, ticks the LFO and sums `depth * lfo` in double.
4. If `m.cutoffActive`: `cutoff = clampCutoffHz(clamp(cutoffHzFromOctaves(cutoff, m.octaves), 20, 20000), sampleRate_)`. The sample-rate limit is applied last, so it wins.
5. If `m.resonanceActive`: resonance = `clamp(base + m.resonance, 0, 1)`.
6. Store `cutoffHz_`, design, apply the mode fade, then set or ramp the coefficients (unchanged).

**First cell after prepare/reset**: depths snap to their latched values in the same cell as the base, LFOs start at phase 0, and coefficients apply without a ramp. Later depth changes glide from the next cell.

**Return to depth 0**: a destination is active while any of its depth smoothers, after stepping, is unsettled or non-zero. `ParamSmoother` lands exactly on its target once within 1e-7, so the unmodulated path resumes **in the cell where the last depth lands on 0**: about 183 ms after leaving 8 octaves, 243 cells (about 162 ms) from resonance depth 1. That cell ramps to the unmodulated coefficients; later cells hold them exactly. Audio then converges as the filter's history decays; it is not bit-identical from that sample. Depths at 0 since reset are bit-identical throughout.

**Clamps**: an inactive cutoff keeps the 5 Hz to 0.49 fs clamp. The plugin base is never below 20 Hz, so activation cannot jump there; a direct core user with a base below 20 Hz would hear one.

`effectiveCutoffHz()` reports the modulated value of the last cell; before the first cell it is still the clamped base.

**Real-time safety**: everything is `noexcept` with fixed-size members; added cost is two LFO and four smoother steps per cell.

## Plugin

- Append in this permanent order: `lfo1Rate`, `lfo1Shape`, `lfo1CutoffDepth`, `lfo1ResonanceDepth`, then the same for `lfo2`. IDs are literal constants; `versionHint` 2.
- Text: Hz and "oct" with 2 decimals, "%" with 1, all through `parseNumber`. Depth ranges are linear, so the default is exactly 0. Shape index equals `LfoShape`.
- `kTotalParams` 11, `kStateSchemaVersion` 3; v2 to v3 is a comment only.

## File Changes

| File | Action | Description |
|---|---|---|
| `Source/core/include/nisyandan/FilterModulation.h` | Create | Class above; includes `FpGuard.h` directly |
| `Source/core/include/nisyandan/FilterEngine.h`, `Source/core/src/FilterEngine.cpp` | Modify | Member, `setModulation`, steps 3 to 5 |
| `Source/plugin/ParameterLayout.{h,cpp}`, `PluginProcessor.{h,cpp}` | Modify | Parameters, atomics, schema |
| `tests/test_filter_modulation.cpp` | Create | Class tests |
| `tests/test_filter_engine.cpp` | Modify | Engine tests; existing cases unchanged |
| `tests/CMakeLists.txt` | Modify | New test file; `FilterModulation` in the `fp_guard` list |
| `tests/plugin/test_plugin_{state,audio,parameters}.cpp` | Modify | See below |
| `tests/plugin/golden/state_v3.bin` | Create | From `[golden-write]` |
| `README.md`, `openspec/config.yaml` | Modify | Status, parameters, free-running and loudness notes |

## Testing Strategy (RED first, in this order)

| Layer | Test |
|---|---|
| Guard | `fp_guard_FilterModulation` |
| `FilterModulation` | Equals independent `Lfo` + `ParamSmoother` oracles; first tick snaps; enabling depth after N ticks matches an LFO advanced N ticks; active flags per destination, including the exact cell they clear; a depth crossing 0 stays active; equal settings give different S&H sequences; reset repeats; hostile values stay finite |
| `FilterEngine` | Depths 0 with non-default rates and shapes: bit-exact with an engine never given modulation, under automation; modulated output bit-exact for blocks 1/7/512/4096 at three rates, and against an `SvfFilter` oracle; cutoff within 20..20000 Hz and 0.49 fs at extremes; 5 Hz clamp kept when unmodulated; `effectiveCutoffHz()` equals the base exactly from the resume cell; random modulation finite and bounded; square step smaller than an instant coefficient switch |
| Plugin | 11-parameter layout, hints, choices, text; processor equals engine with modulation; 8 sliders, 3 combos; v1/v2 goldens give depth 0; v3 restores all 11 values; schema assertions become 3; **the "newer schema" test uses version 5**, which the envelope slice's schema 4 will not invalidate |

## Threat Matrix

N/A: no routing, shell, subprocess, VCS/PR automation, executable-file classification or process-integration boundary.

## Migration / Rollout

No data step. Write the v3 golden only after the layout is final.

## Open Questions

None blocking. `core-fp-guard` FG-1 has a delta adding `FilterModulation.h`; the proposal does not list it.

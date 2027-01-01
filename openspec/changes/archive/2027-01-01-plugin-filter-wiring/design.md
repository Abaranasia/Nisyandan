# Design: Plugin Filter Wiring

## Technical Approach

A JUCE-free `FilterEngine` owns the control grid, smoothing and mode fade on top of the unchanged `SvfFilter`. The plugin reads three atomics per block and forwards them. Checked against the four specs (FE, PF, PS, FG).

## Architecture Decisions

| Topic | Options | Decision and rationale |
|---|---|---|
| Grid | Per host block; fixed cell | Fixed 32-sample cell, phase carried across blocks. Parameters are latched and read only at cell starts. Any block length works without buffers. |
| `setTarget` use | Retarget mid-ramp; retarget on completion | Call `setTarget(c, 32)` only at cell starts. Mid-ramp it would restart from the current value with a new length; at a cell start the previous ramp has landed exactly, so there is no drift, and the same-target no-op is safe. |
| Mode fade | One 5 ms `setTarget` ramp; dual filters; blend the mix per cell | Blend `m0..m2` per cell. A single long ramp freezes `g`/`k` or is cut short by the next cell. Here `g`/`k` keep following automation, and filter state never depends on the mix. |
| Mode change during a fade | Re-blend; latch | Latch: finish the current fade, then fade to the latest mode (within two fades of the request, at most 10.7 ms at 44.1, 48 and 96 kHz). No extra state. |
| FP guard | Force `/fp:precise`; detect | Detect. A forced flag would silently override `/fp:fast`, but such builds must fail. |
| Hostile state | Clamp in range lambdas; sanitise before load | Sanitise before `replaceState`. JUCE's `jlimit` passes NaN through and out-of-range input trips `jassert`. |
| v1 golden | Handmade XML; real capture | Real capture from the parameter-free build, as the first plugin commit. |

## Interfaces / Contracts

```cpp
struct FilterParams { float cutoffHz = 1000.0f, resonance = 0.0886f; SvfMode mode = SvfMode::LowPass; };

class FilterEngine {                       // FilterEngine.h + src/FilterEngine.cpp
public:
    static constexpr int kCellSamples = 32;
    void prepare(double sampleRate) noexcept;            // invalid rate -> kSvfFallbackSampleRate; then reset()
    void reset() noexcept;                               // zero state, phase 0, next process() snaps; keeps params
    void setParams(const FilterParams&) noexcept;        // latch; a non-finite field keeps its last valid value
    void process(float* const* ch, int numCh, int n) noexcept; // in place; SvfFilter null/empty rules
    float effectiveCutoffHz() const noexcept;            // clamped cutoff used at the last cell; audio thread only
};                                                       // (before the first cell: the latched, clamped cutoff)
```

The constructor prepares at the fallback rate. Smoothers run at `fs / 32` with tau 10 ms, on `log2(clampCutoffHz(cutoff, fs))` and on resonance clamped to 0..1.

At each cell start:

```
first cell: snap smoothers and mode, cancel fade, filter.setCoeffs(design)
otherwise:
  advance smoothers
  if fadeLeft == 0 and latched != mode: from = mode; mode = latched; fadeLeft = fadeCells
  fc = octave smoother settled ? latched cutoff : exp2(oct)   (clamped; exposed by effectiveCutoffHz)
  c = makeSvfCoeffs(fc, res, mode, fs)
  if fadeLeft > 0: w = --fadeLeft / fadeCells; c.m += w * (svfMix(from, c.k) - c.m)
  filter.setTarget(c, 32)
```

`fadeCells = max(1, lround(0.005 * fs / 32))`: 5.1, 5.3 and 5.0 ms at 44.1, 48 and 96 kHz. The last cell has `w == 0`, so it lands exactly on the design.

`ParamSmoother` takes and returns float, so `exp2(log2(fc))` differs slightly from `fc`. Using the latched cutoff once settled (and on the snap) makes a fresh engine bit-exact with the reference, as FE-2 requires.

### Floating-point guard

- `FpGuard.h` raises `#error "NISYANDAN_FP_GUARD ..."` if `_M_FP_FAST`, `_M_FP_CONTRACT` or `__FAST_MATH__` is defined, `__FINITE_MATH_ONLY__` is 1, or `_MSC_VER < 1930`. `SvfDesign.h` (hence `SvfFilter.h`, `FilterEngine.h`), `ParamSmoother.h` and `Lfo.h` include it: every public header with floating-point maths, as FG-1 lists. `Identity.h` has none.
- `nisyandan_core` gets `-ffp-contract=off` as a **PUBLIC** option when `NOT MSVC`, or `/clang:-ffp-contract=off` when `MSVC` is set and the compiler ID is `Clang` (clang-cl). Core, `nisyandan_tests`, `NisyandanPlugin` and `NisyandanPluginTests` all link the core directly. The format wrappers do not include core headers.
- MSVC `cl` needs no flag: `/fp:precise` is the default and does not contract from VS 2022 on; older versions are rejected by the header.
- The pinned JUCE flag targets set no floating-point option.

### Plugin

- `processBlock`: `ScopedNoDenormals`, clear MIDI, return if empty, load atomics (relaxed), `setParams`, `process`. The extra-output clearing goes, because input and output layouts always match.
- Layouts: mono to mono, stereo to stereo. `reset()` calls the engine. Tail is 3.0 s (20 Hz at Q 25 needs about 2.75 s to reach -60 dB).
- `createEditor()` returns `new juce::GenericAudioProcessorEditor(*this)`, which builds one control per parameter (PF-4).
- Cutoff range lambdas compute `20 * 1000^p` and its inverse in double; the inverse clamps to 0..1 against rounding.
- `setStateInformation`: for each child matching a parameter ID, drop a non-finite `value` (default applies), otherwise apply `snapToLegalValue`. Mode 99 becomes All Pass. Then `replaceState` and stamp.
- v1 to v2 has no data step, only a comment: JUCE gives missing parameters their defaults.

## Data Flow

    APVTS atomics -> FilterParams -> latch -> [cell start] smooth -> design + fade -> SvfFilter -> buffer

## File Changes

| File | Action |
|---|---|
| `Source/core/include/nisyandan/{FilterEngine,FpGuard}.h`, `Source/core/src/FilterEngine.cpp` | Create |
| `Source/core/include/nisyandan/{SvfDesign,ParamSmoother,Lfo}.h` | Modify: include guard |
| `Source/core/CMakeLists.txt`, `tests/CMakeLists.txt` | Modify: source, option, probes |
| `Source/plugin/{ParameterLayout,PluginProcessor}.{h,cpp}`, `Source/plugin/CMakeLists.txt` | Modify |
| `Source/plugin/PluginEditor.{h,cpp}` | Delete |
| `tests/test_filter_engine.cpp`, `tests/plugin/golden/state_v{1,2}.bin` | Create |
| `tests/plugin/{test_plugin_state,test_plugin_audio}.cpp`, `tests/plugin/CMakeLists.txt` | Modify |
| `.gitattributes` (`*.bin binary`), `README.md` | Modify |

## Testing Strategy

| Layer | RED tests |
|---|---|
| Guard | Three excluded object targets, one per header (`SvfFilter.h`, `ParamSmoother.h`, `Lfo.h`), built with fast-math; ctest builds each and requires `NISYANDAN_FP_GUARD` in the output |
| Glide (FE-3) | Through `effectiveCutoffHz()`: 100 to 6400 Hz and back, log2 values at equal times sum to `log2(100) + log2(6400)`; each glide is monotonic (1e-6 relative rounding allowance) and ends exactly on target |
| Settling (FE-3) | 500 ms after a cutoff and resonance change, output matches the reference within `1e-5 * max(1, peak)` |
| Engine | Bit-exact blocks and rates; first block snaps; reset; NaN parameters; bounded random automation; null, empty, mono |
| Fade | Fixed cutoff: output equals the linear blend of two reference filters. **Moving cutoff: after the fade, output is bit-exact with an engine in the target mode throughout** (proves automation was not frozen) |
| Plugin | IDs, ranges, defaults, choice order; output equals a directly driven engine; layouts; editor; hostile state |
| State | v1 loads defaults over non-default values; v2 loads 2500 Hz, 0.5, Notch. Compare values with tolerance, not blobs |

**Golden writer**: a hidden Catch2 case, `[.golden-write]`, saves `state_v<schema>.bin` to the directory in the `NISYANDAN_GOLDEN_DIR` environment variable. It skips if the variable is unset and never overwrites. Run it before touching `ParameterLayout`, commit `state_v1.bin`, then run it again after the schema bump.

## Threat Matrix

N/A: no routing, shell, VCS automation or runtime process boundary. The guard ctest only invokes `cmake --build` on fixed targets.

## Migration / Rollout

Forecast: about 765 lines, or about 1,020 if tests overshoot by 65%. Recommended: **two PRs, no scope cut**.

1. Core: guard, engine, tests (about 380; 505 with overshoot).
2. Plugin: v1 capture first, then parameters, state, wiring (about 385; 515 with overshoot).

Optional cuts, estimated savings including tests:

| Cut | Lines | Cost |
|---|---|---|
| Guard to its own PR | 50 | Third deferral; bit-exact tests stay unguarded |
| Mode fade (one-cell ramp, 0.7 ms) | 35 | Possible clicks |
| State sanitiser | 35 | NaN can reach a parameter; the engine still ignores it |
| Mono | 15 | Stereo only; can be added later |

## Open Questions

- [ ] Two PRs, or one with a size exception? Does not block the task breakdown.

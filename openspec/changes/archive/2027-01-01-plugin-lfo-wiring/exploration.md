## Exploration: plugin-modulation-wiring

### Current State
- `Lfo` (header-only): prepare(controlRate) (fallback 1500 Hz, resets position), reset, retrigger, setPhase, setRateHz (clamp 0..min(50, 0.25*rate)), setShape (Sine 0, Triangle, SawUp, SawDown, Square, SampleAndHold 5; values permanent), setPulseWidth, setPhaseOffset, setSeed, value/tick/process. Bipolar [-1,1]. S&H is a pure function of (seed, cycle); default seed 0, so two LFOs need distinct seeds.
- `Adsr` (header-only): prepare(controlRate), reset, setAttack/Decay/ReleaseSeconds (0..60), setSustain, gateOn/gateOff, value/tick/process, stage/level. Unipolar [0,1]. Defaults 0.01 s, 0.2 s, 0.5, 0.3 s. No gate queue: gate on+off with no tick between is lost.
- `FilterEngine`: FilterParams{cutoffHz,resonance,mode}; setParams latches; 32-sample cell grid carried across process() calls; updateCell() smooths log2(cutoff) and resonance (10 ms), designs once, ramps coefficients over the cell; first cell after reset snaps; settled path uses the exact latched cutoff.
- Plugin: filterCutoff, filterResonance, filterMode; schema 2; versionHint 1; NEEDS_MIDI_INPUT FALSE; acceptsMidi false; processBlock clears midi; generic editor; tail 3 s; no bypass.

### Core approaches
| Approach | Pros | Cons | Effort |
|---|---|---|---|
| A. LFO/ADSR as direct FilterEngine members | least code | engine grows into filter + mod bank; tested only through audio | Low |
| B. New core Modulation class (sources + depths, tick() returns {octaves, resonance}), owned by FilterEngine and ticked in updateCell | testable alone, shares the grid, FilterEngine stays small | one more type | Medium |
| C. Adapter ticks modulators and calls setParams | no core change | cannot see the grid, block-size dependent, base smoother smears modulators, breaks thin adapter | rejected |

Recommendation: B. The core cannot take per-tick modulation today (setParams is per call, grid phase private). Order in updateCell: smooth base, tick modulators, add offsets, clamp, design. No smoothing on modulator outputs; DO smooth the depth params (10 ms). When all depths are 0 and settled, keep the current exact path so output is bit-identical. Modulators tick even at depth 0. Prepare them with sampleRate/32. Block-size independence follows from the existing grid.

### Envelope gate source
| Source | Needs | Pros | Cons |
|---|---|---|---|
| Audio input threshold gate | new core detector (per-sample peak with release, hysteresis, channel link, evaluated at cell boundaries from previous cell), envThreshold param | works in every host, no routing, no identity change | level dependent; legato material does not retrigger |
| MIDI note input | NEEDS_MIDI_INPUT TRUE, acceptsMidi true, MidiBuffer read, split process() at event offsets, pending-gate latch (Adsr has no queue), held-note count, all-notes-off; set JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0 (defaults to 1 with MIDI input) | exact musical control | per-DAW MIDI routing to effects; AU type would change aufx -> aumf (JUCEUtils.cmake); AU not built today; VST3 codes unchanged, category stays Fx |
| Sidechain | aux bus, layout and test changes | external trigger | routing, larger scope |
| Host beat retrigger | playhead | no routing | only with transport, not dynamic |

Recommendation: audio input gate first; MIDI later as an appended `envSource` param (default Audio). Do not ship a source choice param with one entry (choice lists are effectively frozen).

### Parameters (permanent, versionHint 2)
Slice 1 (LFOs, schema 3), 8 params:
- lfo1Rate, lfo2Rate: 0.01..50 Hz log, default 1
- lfo1Shape, lfo2Shape: Sine, Triangle, Saw Up, Saw Down, Square, Sample & Hold (index == LfoShape), default Sine
- lfo1CutoffDepth, lfo2CutoffDepth: -8..+8 octaves, default 0
- lfo1ResonanceDepth, lfo2ResonanceDepth: -1..+1 (percent), default 0
Slice 2 (envelope, schema 4), 7 params:
- envAttack 0.001..10 s log default 0.01; envDecay 0.001..10 default 0.2; envSustain 0..1 default 0.5; envRelease 0.001..10 default 0.3
- envThreshold -60..0 dB default -30
- envCutoffDepth -8..+8 oct default 0; envResonanceDepth -1..+1 default 0
Later: pulse width, phase offset, tempo sync (lfoNSync bool + lfoNDivision choice), LFO retrigger, envSource/MIDI, bypass, mod matrix.
Tempo sync: not now (playhead, fallback BPM, and an Lfo phase+cycle setter for S&H).
Migration: v2->v3 (and v3->v4) have no data step; APVTS gives missing params their defaults. Keep v1, v2 goldens; add v3, v4; v1/v2 sessions sound unchanged because depths default 0.
S&H seeds: fixed constants, distinct per LFO, not persisted.

### Realtime, reset, testing
- Lfo/Adsr are allocation-free. Finite-check new params in setParams.
- reset/prepare must reset LFO phase, ADSR, detector, gate latch. LFO free-runs from reset, so renders are not locked to song position.
- Modulation can push cutoff to the 5 Hz core clamp; at max resonance the tail then far exceeds the declared 3 s. Clamp effective cutoff to 20..20000 Hz (still within 0.49 fs).
- Resonance up to +28 dB (LP/HP), +34 dB (Peak) swept by modulation with no output gain.
- S&H/square steps ramp over one cell (~0.7 ms); add a click/bounded test.
- Bypass not present; decide modulator behaviour during bypass when added.
- Core TDD: zero depth bit-exact with today; bit-exact blocks 1/7/512/4096 at 44.1/48/96k; trajectory vs independent Lfo/Adsr instances; offsets clamp; extremes finite; S&H decorrelated; reset determinism; gate hysteresis/no chatter on low sine.
- Plugin tests that must change: kTotalParams/layout, schema == 2 assertions, newer-schema test (3 -> 5 after both slices), editor slider/combo counts, golden writer values, audio tests with modulation.
- Specs: delta filter-engine, plugin-filter (PF-1 says "exactly these", PF-3 tail), plugin-state; new modulation capability and gate detector.

### Size
Slice 1: core ~120, core tests ~230, plugin ~90, plugin tests ~150, docs ~20 = ~610 (500-750).
Slice 2: core ~130, core tests ~300, plugin ~60, plugin tests ~110, docs ~20 = ~620 (500-800).
Total ~1200 vs 800 budget (config: single-pr-default). Previous change ran 1141 lines. Recommend two PRs.

### Decisions for the user
1. Two PRs (LFOs then envelope) vs one size exception. Rec: two.
2. Gate source. Rec: audio input threshold now, MIDI later.
3. Routing: fixed depth per source and destination vs mod matrix (global skill suggests matrix). Rec: fixed depths; two destinations do not justify a matrix.
4. Two LFOs in the first release of modulation. Rec: yes (matches README/config plan).
5. Depth ranges -8..+8 oct and -1..+1. Rec: as stated; cannot be changed after release.
6. Tempo sync. Rec: later.
7. Clamp modulated cutoff to 20..20000 Hz. Rec: yes.

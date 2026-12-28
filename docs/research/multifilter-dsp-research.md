# Multi-mode Modulated Filter — DSP / Modulation / Visualisation Research

Date: 2026-12-28. Scope: JUCE/C++ VST3 + Standalone, ADSR/envelope-follower + 2 LFOs -> cutoff & resonance, live response chart + spectrum overlay, future external mod sources.

Evidence note: URLs marked (fetched/search-confirmed) were seen this session; everything else is from established DSP knowledge and **must be re-checked** (esp. licenses) before copying code. The Cytomic PDF came back as binary, so the SVF formulas below are from memory of that paper; they are standard and cross-checkable against the PDF and the hollance gist (ref list).

---
## TL;DR — Recommendation

| Area | Choice | Why / tradeoff |
|---|---|---|
| Core filter | **Cytomic/Simper TPT (ZDF) SVF**, double precision state optional, float coeffs | One structure gives LP/BP/HP/Notch/Peak/AP/Bell/Shelves via 3 mix coeffs (m0,m1,m2). Stable and click-free under fast cutoff/Q modulation (state = integrator charges, not delayed samples). Cheap (2 mults for coeff update after tan). Tradeoff: `tan()` per update; 12 dB/oct only per stage. |
| 24 dB | **Two cascaded SVF stages** (mode "24 dB"), Q split per stage (e.g. k_stage = k^0.5-ish, tune by ear) | Stays on one topology; avoids a second engine in v1. Tradeoff: not a true Butterworth 4-pole unless Qs are set to Butterworth pair (Q=0.54, 1.31) when res=0. |
| Optional later | ZDF Moog-style ladder as a separate "Character" mode | Different morph/response; needs Newton/predictor solve with saturation. Not v1. |
| Biquad (RBJ) | **Only for the analytic display of static cases / not for audio** | Biquad (DF1/TDF2) glitches under fast mod: coefficients change but state is in sample-domain; Q/low-fc coefficients near-singular. |
| Nonlinearity | Soft clip (tanh-like) on the integrator feedback path, **2x oversampling** only when "Drive"/self-oscillation is on; bypass otherwise | Keeps clean mode bit-transparent and cheap; oversampling cost x2-4 only when needed. |
| Morph | Continuous blend of m0/m1/m2 (LP->Notch->HP, LP->BP->HP) — **modulatable "Mode" param** | Linear interpolation of mix coeffs is exact (filter is linear in outputs) and free. |
| Modulation | **2 LFO + 1 ADSR + 1 Envelope Follower** as `ModSource`s -> **matrix of {src, dst, depth(bipolar), optional curve}** -> destinations *Cutoff (octaves)*, *Resonance (normalised)*, later Mode/Drive/Mix | Matrix from day one = external sources are just more rows. Cutoff in **octave domain**, resonance in normalised 0..1 domain. |
| Update rate | **Sub-block of 16 samples** (compile-time const `kModBlock`), per-sample linear interpolation of `g`/`k` (or of cutoff-in-octaves then `tan`) inside the sub-block; a **per-sample path** switch for audio-rate (later) | 16 samples @44.1k = 0.36 ms ≈ 2.7 kHz control rate: no zipper for LFO/ADSR; tan() cost amortised. Per-sample for audio-rate FM only. |
| Viz | **Analytic** magnitude curve from the *current* modulated (g,k,m0,m1,m2) published by the audio thread + **measured FFT** overlay of in & out. Ghost band = min/max of cutoff over last ~1 s (or static ± matrix depth). | Analytic is smooth, instant and responds per-frame; FFT shows truth incl. nonlinearity & input content. |
| Audio->GUI | Snapshot struct (cutoff Hz, k, mode mix, mod values) via **atomics / seqlock**; audio samples via **`juce::AbstractFifo`** (SimpleEQ pattern); GUI at 60 Hz with **`juce::VBlankAttachment`** | No locks/allocs on audio thread. |

Key design rule for the external-source phase: **sources are written by whoever (MIDI/OSC/host) into lock-free atomics or a block buffer; the matrix only reads normalised floats.** Details in §2.

---
## 1. Filter topologies

### 1.1 TPT / ZDF SVF (recommended)
Refs: Zavalishin, *The Art of VA Filter Design* (ref R1); Simper, *SvfLinearTrapOptimised2* (R2).

Cytomic form (trapezoidal integration, zero-delay feedback solved in closed form):
```
g  = tan(pi * fc / fs)            // fc clamped to <= ~0.49*fs (tan blows up at Nyquist)
k  = 1 / Q                        // k = 2 -> Q 0.5 ; k = 0 -> self-osc (undamped)
a1 = 1 / (1 + g*(g + k));  a2 = g*a1;  a3 = g*a2
per sample, input v0:
  v3 = v0 - ic2eq
  v1 = a1*ic1eq + a2*v3            // band-pass (peak gain 1/k)
  v2 = ic2eq + a2*ic1eq + a3*v3    // low-pass
  ic1eq = 2*v1 - ic1eq ;  ic2eq = 2*v2 - ic2eq
  out = m0*v0 + m1*v1 + m2*v2
```
Mix coefficients (m0,m1,m2): LP (0,0,1) · BP (0,1,0) [unity-peak BP: (0,k,0)] · HP (1,-k,-1) · Notch (1,-k,0) · Peak (1,-k,-2) · Allpass (1,-2k,0) · Bell with gain A=10^(dB/40), k=1/(Q*A): (1, k(A²-1), 0) · Low shelf (g=tan/√A, k=1/Q): (1, k(A-1), A²-1) · High shelf (g=tan*√A): (A², k(1-A)A, 1-A²). (Verify against the PDF before shipping.)

Why it suits heavy modulation: state variables are integrator charges (physically meaningful), so changing g/k mid-stream changes dynamics smoothly; no "state-space mismatch" transients like DF1/TDF2 biquads. Zavalishin shows TPT SVF stays well-behaved under time-varying cutoff (R1, "time-varying" discussion in the SVF chapter and Ch. 3 "Instantaneously unstable feedback" for the ZDF method).

**Transfer function (for the chart):** with Ω = tan(ω/2)/g, s = jΩ, ω = 2πf/fs:
`H = [ m0·(s²+k s+1) + m1·s + m2 ] / (s² + k s + 1)`
(LP: 1/(s²+ks+1); HP: s²/…; BP: s/…). Bilinear mapping is already folded into g, so the magnitude is exact for the digital filter, incl. frequency warping near Nyquist. 24 dB mode: |H|² of the stage squared (or product of two stage H's with different k).

### 1.2 Ladder (Huovilainen / Moog ZDF)
- Huovilainen DAFx-04 (R5): 4 one-pole stages + tanh per stage, 2x oversampling, half-sample feedback delay compensation. Classic, mellow, 24 dB LP only (HP/BP via mixing stage taps). Non-ZDF -> resonance/cutoff relation drifts at high fc.
- ZDF Moog (Zavalishin R1 ch.5 / Pirkle / Stinchcombe R6/R7): solve the feedback loop with predictor or Newton–Raphson per sample; accurate k at high fc.
- Cost & modulation: per-sample tanh x4 + solve; fine at 1 voice (this is a mono FX, so a 4-8 voice budget is not an issue). Use ladder as a *later* mode.
- Reference implementations: ddiakopoulos/MoogLadders (collection of Stilson/Huovilainen/Improved/Krajeski…), Surge `VintageLadders.h` in sst-filters (GPL3, reference only).

### 1.3 Sallen-Key / MS-20 and others
MS-20-style: 2-pole SK with diode-ish nonlinear feedback -> aggressive resonance. Implementable as the same SVF with a clipper in the resonance path (`v1` feedback through asymmetrical saturator). Surge has `OBXDFilter` / `K35` (K35 = MS-20 style) in sst-filters (GPL3). Treat as "Drive/Character" variants of the SVF core, not separate engines.

### 1.4 Biquad (RBJ) & why it clicks
RBJ cookbook (R3). Direct-form biquads:
- State holds past *samples* (x[n-1], y[n-1]…); swapping coefficients per sample makes state inconsistent with new coefficients -> transients/clicks; TDF2 less bad but still.
- Poles near the unit circle at low fc/high Q: coefficient precision, `a1≈-2`, `a2≈1`; quantisation/gain explosion with float.
- Coefficient interpolation in the (b,a) domain doesn't map to monotonic pole movement -> can go unstable.
Mitigations if biquads must be used: smooth in cutoff/Q domain and recompute coeffs each sub-block, use lattice/normalised-ladder/SVF structures, double precision. In this plugin: **biquad only if an external analytic comparison is wanted**, or in unit tests as a reference magnitude (the SVF magnitude should match the RBJ one for same fc/Q within bilinear tolerance).

### 1.4b Multimode set to expose
Modes (via m0..m2): LP, HP, BP, Notch, Peak, Allpass (v1); Bell/LowShelf/HighShelf (v1.1, need a Gain param, needs `A`-dependent `g/k` so keep separate coefficient path). Slope: 12 / 24 dB. A "Mode morph" float 0..N runs LP→BP→HP→Notch→(LP) by interpolating (m0,m1,m2) between neighbours. Note the BP m1 scaling: use unity-peak BP (m1=k) when morphing so loudness doesn't leap.

### 1.5 Oversampling & nonlinearity
- Saturation in-loop (tanh on `ic1eq`/`v1` feedback, or on input drive) generates harmonics that alias; resonance self-oscillation with tanh is the main reason to oversample.
- Practical: `juce::dsp::Oversampling` 2x polyphase IIR (low latency, reports `getLatencyInSamples()`) or linear-phase FIR (latency; avoid in a filter that may be A/B'd). Make oversampling **param-gated**: clean mode = 1x (no latency), "Drive" on = 2x (report latency changes carefully: changing latency while playing causes host glitches -> prefer fixed latency or IIR with ~0 samples).
- Cheaper alternative: analytic ADAA tanh (antiderivative anti-aliasing, 1st order) at 1x; good for mild drive. (R8 refs.)
- Resonance gain compensation: a pure SVF's LP gain at fc is Q; passband unity. Common comp: `out *= 1/(1 + res_amt*c)` on the *input* (Moog-style bass loss is musical on ladders; not needed for SVF). Offer "Resonance Comp" toggle: scale by `~sqrt(k)`-ish or by `1/(1+ (1/k - 0.707)*c)` for BP; use RMS-matched tuning by test.

### 1.6 Stability & smoothing under (audio-rate) modulation
- TPT SVF is unconditionally stable for k>0, g>0 for *frozen* params; time-varying is stable in practice. Keep `k >= ~0.02`(or tiny epsilon) unless self-oscillation is intended; with nonlinearity in the loop self-osc is bounded.
- Smooth **in the control domain**, not the coefficient domain: smooth cutoff in octaves (`juce::SmoothedValue<float, ValueSmoothingTypes::Multiplicative>` on Hz, or Linear on octaves), then compute `g = tan(...)` each sub-block; interpolate `g` linearly per sample inside the sub-block (cheap, no tan). Multiplicative smoothing = exponential = perceptually uniform for frequency.
- At audio-rate FM (LFO > ~100 Hz or sidechain as mod): switch to per-sample `g`. Use a fast tan approximation (Padé/minimax polynomial, error < 0.1 cent below 0.45*fs) or table+lerp to keep cost sane; recompute `a1,a2,a3` per sample (1 div) — use `_mm_rcp`+1 Newton or accept the div.
- Clamp: `fc ∈ [5 Hz, 0.49 fs]`, `Q/k` within safe range, flush denormals (`juce::ScopedNoDenormals`), reset state on NaN guard (`if(!std::isfinite(ic)) ic=0`).
- Double precision state is cheap for one mono/stereo filter and removes low-fc noise; coefficients float is fine.

### 1.7 Parameter mappings
- Cutoff: `f = f0 · 2^(oct)`, user knob 20 Hz–20 kHz skew log (`NormalisableRange` with skew centered ≈1 kHz or exact log). Modulation adds **octaves** (e.g. depth 1.0 = ±5 octaves → `oct_total = oct_base + Σ dᵢ·srcᵢ·5`), then clamp. Equal depth sounds equal at any base cutoff (Hz-domain add would be useless at low fc).
- Resonance: UI 0..1 → `Q = Qmin·(Qmax/Qmin)^res` with Qmin 0.5, Qmax ~20-50 (or 1/k with k = 2·(1-res)^p). Log mapping gives usable feel across range; avoid linear-in-Q. Mod adds in normalised domain, clamp 0..1.
- Display units: Hz, Q, dB; automation values are normalised (APVTS). Mod-adjusted values are *never* written back to params.

---
## 2. Modulation architecture

### 2.1 Sources
- **LFO x2**: shapes sine, tri, saw up/down, square(PWM), S&H, smoothed-random (glide). Rate: free Hz (0.01–50 Hz, log) or **tempo-synced** (1/32…8 bars, triplet/dotted) using `AudioPlayHead::getPosition()->getPpqPosition()` (phase = frac(ppq·rateInBeats) — lock to transport, survives loops/jumps); standalone: internal clock or free only. Params: phase offset, polarity (uni/bi), retrigger {Free, Note (MIDI note-on), Transport-start}, fade-in (optional), smoothing for S&H. Phase accumulate in double; wrap with `phase -= floor(phase)`.
- **ADSR**: trigger from MIDI note-on/off (gate) and/or from the **envelope follower crossing a threshold** (auto-trigger on input transients — the classic "auto-wah" mode). Exponential segments (one-pole towards target w/ overshoot target for attack) rather than linear; retrigger from current level to avoid clicks; a "loop"/sustain-hold option later.
- **Envelope follower**: detector on input (or sidechain bus): peak (|x|, attack/release one-pole, separate coeffs `exp(-1/(τ·fs))`) or RMS (squared + one-pole + sqrt). Params: attack 0.1–100 ms, release 5–2000 ms, input gain/sensitivity, detect HPF (avoid bass-driven pumping), output normalised 0..1 via dB mapping (-60..0 dB → 0..1) rather than linear amplitude (so soft signals still modulate). Update per-sample (cheap) but publish one value per sub-block.
- Normalise every source to a **common range** (unipolar 0..1 or bipolar -1..1 declared per source), so the matrix needs no source-specific code.

### 2.2 Matrix
Struct: `{ SourceId src; DestId dst; float depth /*-1..1 bipolar*/; Polarity srcPol; /*optional: curve, smooth_ms*/ }`. Fixed pool (e.g. 8 slots) pre-allocated; edited via APVTS params (`mod1_src` choice, `mod1_dst`, `mod1_depth`) so state-save and host automation of depth work for free. Per sub-block:
```
for each dst: acc[dst] = 0
for each active slot: acc[dst] += depth * srcValue[src]
cutoff_oct = baseOct + acc[Cutoff]*kCutoffRangeOct ; res = clamp(baseRes + acc[Res], 0, 1)
```
UX: Serum/Vital-style drag source -> knob shows modulation ring (arc of base±depth) and live indicator dot. Per-destination amount knob is simpler for v1 (2 LFOs + ENV + ADSR x 2 dests = 8 depth knobs fixed, no routing UI) — **but implement internally as the matrix**, expose fixed slots first.

### 2.3 Control rate vs audio rate
| Approach | Pros | Cons |
|---|---|---|
| Per-block (host size 64–2048) | trivial | zipper/steps, host-dependent behaviour, bad for fast LFO/ADSR attack |
| **Sub-block 16–32 + per-sample interpolation** (recommended) | host-independent, cheap, no zipper | LFO > ~1 kHz aliasing of the control signal (document: LFO max ~50 Hz) |
| Per-sample (tan per sample) | audio-rate FM, exact | ~10-30 ns/sample extra; fine for 1 mono/stereo filter |
Surge XT: block size is a compile-time constant (32 samples for the plugin; Rack build uses 8, per the Surge Rack XT manual — search-confirmed https://surge-synthesizer.github.io/rack_xt_manual); modulators run per block and filter coefficients are interpolated across the block (`CoefficientMaker` + `process_block` with per-sample coefficient deltas, from memory of `QuadFilterUnit`). Vital: per-voice modulation computed at control rate (≈ one value per 64-sample-ish block, with SIMD `poly_float`), "audio-rate" modulation available for some sources (LFO to osc), smoothing on destinations; Serum similar (not source-available). u-he (Diva/Zebra): closed source, documented behaviour: "modulation rate" quality setting trades CPU for audio-rate fidelity — i.e. same sub-block idea exposed as a quality setting (from manuals; unverified).
=> Expose `kModBlock` as constant in v1; make it runtime-switchable to 1 for an "audio-rate" quality mode later.

### 2.4 Smoothing
`juce::SmoothedValue` for **UI/automation** params (cutoff base, res base, mix) with 5–20 ms ramp; do NOT smooth modulator outputs with long times (kills fast LFO/ADSR); at most 1-sub-block lerp. Order: (1) host/UI param → smoother → base value; (2) modulators → matrix sum → total; (3) total clamped → coefficient calc.

### 2.5 Keeping the door open for external sources
1. `ModSource` abstraction: `virtual void prepare(fs, maxBlock); virtual void process(int numSamples, float* outBuf /*or scalar per sub-block*/)`. External sources just implement it by reading lock-free storage.
2. **MIDI CC / pitch bend / aftertouch**: `processBlock` reads `MidiBuffer`, stores `std::atomic<float> ccValue[128]` or sample-accurate list; CC source output = smoothed value (slew 2–10 ms to avoid steps; 7-bit CC is stepped). Standalone gets MIDI in via `StandalonePluginHolder`; VST3 hosts route MIDI to effects only if `acceptsMidi()` returns true (set `JucePlugin_WantsMidiInput`; many hosts need the plugin set as an instrument/“synth” category to send MIDI to FX — check target DAWs).
3. **Sidechain / audio-rate**: declare an optional 2nd input bus (`BusesProperties().withInput("Sidechain", stereo, false)`); envelope follower or raw audio as source; for audio-rate use the per-sample path.
4. **OSC**: `juce::OSCReceiver` callback on message thread -> writes `std::atomic<float>` (or a small `AbstractFifo` of {id,value,timestamp}) -> source reads on audio thread. Never touch matrix structures from OSC thread.
5. **Host automation**: normal APVTS parameters; additionally expose **N generic "Macro 1..4" parameters (0..1, automatable)** as sources — this is how hosts without modulation APIs can modulate internally and is the standard trick. (CLAP has native per-param modulation; JUCE VST3 does not — CLAP via `free-audio/clap-juce-extensions` is a possible later path; verify current state.)
6. Keep **mod values observable** (`std::atomic<float> lastValue` per source) — also needed for the GUI mod rings.
7. Stable IDs: enum `SourceId` with reserved ranges (internal 0–99, MIDI 100–299, macros 300–309, OSC 400+) so saved presets survive adding sources; matrix params reference IDs, not indices.

---
## 3. Frequency-response visualisation

### 3.1 Analytic vs measured
- **Analytic** (primary): evaluate `H(e^{jω})` at N≈256–512 log-spaced points from the SVF coefficients (formula in §1.1). Cost trivial (≈ 512 complex divides). Supports phase (`atan2`), group delay optional. `juce::dsp::FilterDesign` + `IIR::Coefficients::getMagnitudeForFrequencyArray()` do this for biquads only (JUCE `dsp` module; SimpleEQ uses it) — write own `svfMagnitude(g,k,m0,m1,m2,f,fs)` for the SVF, test it against a measured sine sweep/impulse FFT of the real filter in a unit test.
- **Measured** (secondary): FFT of input and output, shows actual spectrum, nonlinear/oversampled behaviour, and the filtered input — what FabFilter Pro-Q / Pro-MB show. Don't compute the filter curve from FFT ratio (noisy, undefined where input silent).
- Combine: spectrum fill (in = grey, out = accent colour) under the analytic curve line.

### 3.2 Showing the *current modulated* cutoff
- Audio thread publishes once per sub-block/block: `struct VizSnapshot { float cutoffHz, k, mixM0, mixM1, mixM2; float lfo1, lfo2, adsr, env; }` → GUI reads latest. Single writer / single reader: use a **seqlock** (version counter atomic) or **triple buffer**; for ≤ 4–8 floats, plain `std::atomic<float>` each is acceptable (tearing only changes the drawn frame slightly — document it).
- Draw: bright live curve = current snapshot; **ghost/range**: (a) *min/max trail* — GUI keeps min/max cutoff over the last 0.5–1 s (decaying peak hold) and draws a translucent band/ two faint curves at extremes; or (b) *static range* from base ± Σ|depth|·range, rendered as a horizontal bar on the cutoff marker (like Vital's mod range on knob). Also a cutoff marker/handle with drag = edit base cutoff/Q (Pro-Q style).
- The GUI frame is a sample of a fast process; with a 5 Hz LFO sampled at 60 fps it looks smooth; for fast LFOs show the band, not the moving curve.

### 3.3 Axes & rendering
- X: log frequency 20 Hz–20 kHz: `x = w·log(f/20)/log(1000)`; grid at 20/50/100/200/…/20k. Y response: ±24 dB (selectable ±12/±36), resonance peaks can exceed → clamp & clip to bounds. Y spectrum: –90…0 dB, separate scale (right axis) or same axis with offset.
- Sample points on log-spaced f (not linear FFT bins). For the FFT overlay, map bins to x and **resample to ~ 512 log points with max-of-bin or power-average per pixel column** (high end is many bins/pixel, low end <1 bin/pixel -> interpolate).
- Smoothing: dB-domain attack/release on bins (e.g. 20 ms/200 ms-ish at 60 fps → per-frame `s += (new>s ? a : r)*(new-s)`), optional 1/6–1/3 octave smoothing, **peak-hold** line decaying ~10–20 dB/s. FFT: order 11 (2048) @ 44.1/48 k, Hann, 50% overlap (hop 1024); order 12 for better LF if CPU permits; scale by `1/N`, window-compensate, dB = `20 log10(max(mag,1e-9))`.
- Paint: build `juce::Path` once per frame (no alloc in paint beyond Path), `strokePath` + `fillPath` with gradient; cache grid as `juce::Image`/ `Component::setBufferedToImage(true)` for the static layer, dynamic layer separate component. Avoid OpenGL in v1 (plugin-hosting pitfalls).

### 3.4 Thread-safe hand-off
- Samples: audio thread pushes mono/stereo-mixed in & out samples into a lock-free ring (`juce::AbstractFifo` + `std::array<float,N>`; or the *SingleChannelSampleFifo* of SimpleEQ, which accumulates fixed-size blocks → `AbstractFifo<Block>`). GUI/analyser thread pulls blocks, runs FFT (`juce::dsp::FFT` + `WindowingFunction`) — **FFT in the GUI (timer) thread or a dedicated low-priority thread, never in processBlock**.
- Pushing: `if (fifo.getFreeSpace() >= n) write else drop` (never block). Latency ≈ <50 ms fine.
- Params/snapshots: atomics (above). Don't read APVTS values on GUI to infer *modulated* values (they're base values only).
- GUI refresh: `juce::VBlankAttachment` (JUCE ≥ 7.0.?) syncs to display; fallback `juce::Timer` 30–60 Hz. Pause analyser work when the editor is closed/hidden (`isShowing()`).

### 3.5 What others do
- **SimpleEQ tutorial** (Matkat Music): `FFTDataGenerator` + `AnalyzerPathGenerator` + response curve from `ChainSettings`, timer 60 Hz; response `getMagnitudeForFrequencyArray` per pixel column. Best minimal template (R9/repo table).
- **Surge XT**: `FilterEditor`/“filter analysis” widget draws the response of the *current* filter type from the actual `FilterCoefficientMaker` (analytic, via sst-filters `FilterCoefficientMaker` + evaluating the unit); shows modulation ranges as colored bars on knobs (no moving curve). GPL3.
- **Vital**: spectrum/“filter response” display in the filter section draws analytic curve + FFT of voice output; mod ranges shown as rings on knobs; GPL3.
- **FabFilter Pro-Q/Volcano** (closed): live spectrum behind curve, mod shown by knob rings and moving curve for the *current* value. Our design matches this.
- **ZLEqualizer / chowdsp** (open): see repo table for analyser + response code.

---
## 4. Open-source repos to read

| # | Repo | License | Borrow |
|---|---|---|---|
| 1 | https://github.com/matkatmusic/SimpleEQ | (check LICENSE; tutorial repo) | Analyser FIFO + FFT path + response curve + `VBlank`/timer UI skeleton |
| 2 | https://github.com/Chowdhury-DSP/chowdsp_utils | BSD-3 (permissive; verify) | `chowdsp_filters` (SVF/ladder/ARP/Nonlinear SVF), `chowdsp_dsp_utils` (smoothing, oversampling wrappers), `chowdsp_plugin_utils`, spectrum plots in `chowdsp_visualizers` |
| 3 | https://github.com/FigBug/Gin | BSD-3 (verify) | JUCE helper module: LFO, ADSR, SVF/`Filter`, `Analyser`, parameter smoothing, mod-matrix-friendly `Processor` utilities |
| 4 | https://github.com/pichenettes/eurorack (stmlib/dsp) | MIT for stmlib (verify per-dir; some modules GPL3) | `stmlib/dsp/filter.h` Svf (Cytomic-style, fast tan approx `OnePole`), clean control-rate conventions |
| 5 | https://github.com/ddiakopoulos/MoogLadders | mixed (many public-domain/Unlicense; verify per-file) | Stilson, Huovilainen, Improved(D'Angelo), Krajeski ladder reference implementations for the later ladder mode |
| 6 | https://gist.github.com/hollance/2891d89c57adc71d9560bcf0e1e55c4b | verify (gist; no license seen) | Compact Cytomic SVF C++ w/ all mixes (search-confirmed it exists) |
| 7 | https://github.com/sudara/pamplejuce | MIT | CMake + CI + pluginval + Catch2 template for JUCE plugins (build/test infra) |
| 8 | https://github.com/airwindows/airwindows | MIT | Hundreds of small filters/saturators (e.g. biquad/tilt variants) — idea source, simple code |
| 9 | https://github.com/surge-synthesizer/sst-filters | **GPL3** (search-confirmed) — reference only | `QuadFilterUnit`, `VintageLadders`, `OBXDFilter`, `K35`, `CytomicSVF.h`: topology variants & coefficient-interpolation scheme |
| 10 | https://github.com/surge-synthesizer/sst-basic-blocks | **GPL3** (verify) — reference only | LFO, ADSR (`ADSREnvelope.h`), `BlockInterpolators` (per-block→per-sample lerp), modulation helpers |
| 11 | https://github.com/surge-synthesizer/surge | **GPL3** — reference only | Mod matrix, filter-analysis widget, block-size architecture |
| 12 | https://github.com/mtytel/vital | **GPL3** — reference only | `synth_module`/`ModulationConnection` matrix, `poly_float` smoothing, spectrum/filter response display |
| 13 | https://github.com/ZL-Audio/ZLEqualizer | **GPL3** — reference only | Dynamic EQ GUI: response curve + analyser overlay + drag handles in JUCE |
| 14 | https://github.com/JoshMarler/filter-gui-demo | verify | Minimal JUCE filter response drawing with `Path` (search-confirmed) |
| 15 | https://github.com/juce-framework/JUCE (`modules/juce_dsp`: `StateVariableTPTFilter`, `FilterDesign`, `Oversampling`, `FFT`, `LadderFilter`) | JUCE 8: AGPLv3 / commercial | Already in-tree; `StateVariableTPTFilter` is a ZDF SVF (no mix coeffs, no per-sample cutoff API beyond `setCutoffFrequency`) — write own for morph + response eval |

GPL repos: read for ideas/architecture, **do not copy code** into a closed-source plugin. (If the plugin itself will be GPL/AGPL because of JUCE licensing, the constraint is different — decide licensing first.)

---
## 5. References

| ID | Reference | URL |
|---|---|---|
| R1 | Zavalishin, *The Art of VA Filter Design* v2.1.x (TPT, ZDF, SVF, ladder, nonlinear) | https://www.native-instruments.com/fileadmin/ni_media/downloads/pdf/VAFilterDesign_2.1.0.pdf |
| R2 | Simper (Cytomic), *Linear Trapezoidal Integrated SVF (Optimised)* + other technical papers | https://cytomic.com/technical-papers/ (PDF: https://cytomic.com/files/dsp/SvfLinearTrapOptimised2.pdf, fetched; binary) |
| R3 | Bristow-Johnson, *Audio EQ Cookbook* (biquads, for reference/tests) | https://www.w3.org/TR/audio-eq-cookbook/ |
| R4 | Surge XT manual (modulation, filters) | https://surge-synthesizer.github.io/manual-xt (search-confirmed) ; Rack XT manual (block size 8) https://surge-synthesizer.github.io/rack_xt_manual |
| R5 | Huovilainen, *Non-linear digital implementation of the Moog ladder filter*, DAFx-04 | https://dafx.de/papers/DAFX04_Huovilainen.pdf (verify URL) |
| R6 | Stilson & Smith, *Analyzing the Moog VCF with Implications for Design*, ICMC 1996 | https://ccrma.stanford.edu/~stilti/papers/moogvcf.pdf (verify) |
| R7 | D'Angelo & Välimäki, *An Improved Virtual Analog Model of the Moog Ladder Filter*, ICASSP 2013 | https://ieeexplore.ieee.org/document/6637724 (verify) |
| R8 | Parker, Zavalishin, Le Bivic, *Reducing the Aliasing of Nonlinear Waveshaping Using Continuous-Time Convolution* (ADAA), DAFx-16 | https://www.dafx.de/paper-archive/2016/dafxpapers/20-DAFx-16_paper_41-PN.pdf (verify) |
| R9 | Matkat Music, *Build a Parametric EQ w/ JUCE (SimpleEQ)* — repo above + YouTube series | https://github.com/matkatmusic/SimpleEQ |
| R10 | Välimäki & Huovilainen, *Oscillator and Filter Algorithms for Virtual Analog Synthesis*, CMJ 2006 | https://direct.mit.edu/comj/article/30/2/19/94142 (verify) |
| R11 | JUCE forum: "Drawing a filter response", "SVF resonant?" threads | https://forum.juce.com/t/drawing-a-filter-response/29128 · https://forum.juce.com/t/svf-resonant/56889 (search-confirmed) |
| R12 | Pirkle, *Designing Software Synthesizer Plugins in C++* (filters, mod matrix, ADSR) | book |
| R13 | FreeEQ8 write-up: SVF vs RBJ, lock-free JUCE design | https://dev.to/tizwildin/freeeq8-state-variable-eq-architecture-svf-vs-rbj-lock-free-juce-design-and-realtime-safe-dsp-2l0c (search-confirmed; read critically) |

---
## 6. Suggested build order (for the next phase)
1. `SvfCore` (Cytomic, mix coeffs, double state) + unit tests vs RBJ magnitude & vs measured sweep; per-sample and sub-block interpolation paths.
2. `svfMagnitude(...)` analytic function (shared by DSP tests and GUI) — one source of truth.
3. Modulators (`Lfo`, `Adsr`, `EnvFollower`) behind `ModSource`; `ModMatrix` (8 slots) -> `{cutoffOct, res}`.
4. `VizSnapshot` atomics + sample FIFOs; `SpectrumAnalyser` (FFT thread/timer) + `ResponseView` with `VBlankAttachment`.
5. Oversampled drive mode; 24 dB cascade; mode morph; resonance compensation.
6. External sources: MIDI CC → macros → sidechain → OSC (each an additional `ModSource`, no matrix change).
7. Tests: pluginval (strictness 5+), Catch2 DSP tests (no NaN at extreme mod, no clicks: max |Δy| bound under sweeping fc), realtime-safety check (no alloc in `processBlock`).

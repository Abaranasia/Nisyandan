# Exploration: plugin-filter-wiring

> Copied from Engram `sdd/plugin-filter-wiring/explore` (observation 966). The open questions at the end were later settled by the maintainer; `proposal.md` holds the decisions and a revised size forecast.

## Current State

- Plugin is a stereo pass-through (processBlock only clears extra outputs); APVTS "NisyandanState" has an empty layout; kStateSchemaVersion=1, kTotalParams=0; editor is a title label; no reset() override; getTailLengthSeconds 0.
- Core has SvfDesign (makeSvfCoeffs(fcHz, res 0..1, SvfMode, fs); Q=0.5*50^res; fc clamp [5, 0.49fs]; SvfMode {LowPass,HighPass,BandPass,Notch,Peak,Allpass}), SvfFilter (<=2 ch, setCoeffs snaps, setTarget(c,N) ramps per sample, repeat target is no-op, prepare() resets coeffs to H=1), ParamSmoother, Lfo. No grid/engine exists; the SvfFilter caller owns grid and octave smoothing.
- Existing plugin tests assert bit-exact pass-through, empty layout and schema 1: they must be rewritten.

## Affected Areas

- Source/core: new include/nisyandan/FilterEngine.h + src, CMakeLists
- tests/test_filter_engine.cpp, tests/CMakeLists.txt
- Source/plugin: ParameterLayout.{h,cpp}, PluginProcessor.{h,cpp}, PluginEditor.{h,cpp} (delete), CMakeLists
- tests/plugin: state, audio, params tests, golden blobs; .gitattributes; README.md

## Parameters (permanent)

- filterCutoff: 20..20000 Hz, exact log mapping via NormalisableRange lambdas (mid 632 Hz), continuous, default 1000. Clamp input inside lambdas (NaN safety).
- filterResonance: 0..1 linear (core mapping already exponential), default ln(sqrt2)/ln50 = 0.0886 (Q 0.707), shown as percent.
- filterMode: AudioParameterChoice "Low Pass, High Pass, Band Pass, Notch, Peak, All Pass", index == SvfMode value, default 0. List effectively frozen: appending changes VST3 normalised mapping index/(n-1). Slope or bell/shelf must be separate params. SvfMode values become permanent.
- versionHint 1. Alternative IDs: cutoff/resonance/mode (shorter but ambiguous once LFO/env params exist).
- Peak (LP-HP) at res 0 (k=2) is (1-s)/(1+s): flat magnitude.
- Resonance peaks: LP/HP up to +28 dB (Q=25), Peak up to +34 dB.

## Scope now vs later

Output gain: later (maintainer decision, safety). Slope 24 dB: later, separate param. Bypass param: later but BEFORE first release (adding own getBypassParameter changes the VST3 bypass param id vs JUCE's internal one).

## Smoothing / control grid

Recommended: JUCE-free core FilterEngine (setParams once per block, process in sub-chunks of a 32-sample grid, grid phase carried across blocks, ParamSmoother prepared at fs/32 with tau 10 ms on log2(cutoff) and on resonance, makeSvfCoeffs per cell, setTarget(c,32)). Mode change: ~5 ms mix ramp without retargeting until done (32 samples = 0.7 ms may click). Sub-chunking handles n > maxBlock with no buffers. One cell latency (known).

Alternative: juce::SmoothedValue in adapter (less core code, not testable JUCE-free, contradicts thin adapter, mod work would redo it).

## Layouts

Stereo plus mono->mono (cheap, SvfFilter handles 1 ch; widening is safe later). No mono->stereo.

## State

Bump schema to 2. v1->v2 migration has no data step: APVTS replaceState gives missing PARAMs their default (verified JUCE 9.0.7 juce_AudioProcessorValueTreeState.cpp:406-440, even if current values differ). Note: a new PARAM child may lack a "value" property until flushed (flushToTree needsUpdate), so do not assert blob equality after v1 load without checking. Golden blobs v1 (bootstrap) and v2 (non-default values), binary, .gitattributes binary, explicit regeneration script. Schema 1 was never released so not bumping is defensible but AGENTS.md says bump.

## Reset / prepare

prepare: engine.prepare(fs); first process after prepare/reset snaps smoothers and setCoeffs (no ramp from H=1 or from defaults). Override AudioProcessor::reset(): zero state, grid phase 0, snap. Tail: constant about 3 s (20 Hz at Q=25 rings about 2.7 s to -60 dB).

## Editor

Recommended: return juce::GenericAudioProcessorEditor, delete PluginEditor.{h,cpp}. Alternative: keep title-only (no usable controls); custom sliders with attachments (+~100 lines, thrown away by chart/UI change).

## Test plan

Core (TDD first): matches reference SvfFilter at settled params; bit-exact for blocks 1/7/512/4096 at 44.1/48/96k incl. param changes at aligned positions; first block snaps; reset/re-prepare determinism; octave trajectory; mode-switch click bound; bounded/finite extremes and random automation; n=0, null channels, mono.

Plugin: ids/order/ranges/skew midpoint/defaults/choice order vs SvfMode; raw values drive audio (compare with core engine); state round-trip; golden v1 and v2; hostile values (nan, out of range, mode 99); block > prepared; layouts; editor construct; reset.

## Forecast (changed lines, code+tests, no SDD docs)

core 130, core tests 220, plugin src 130, editor deletion 45, plugin tests 250, CMake/README/goldens glue 40 = about 815 upper, 600-850 range. 800 budget risk Medium-High. Cuts: mono, mode fade, fp guard to own PR.

## Risks / follow-ups

Strict-IEEE/fp-contract guard was flagged "land before or with next slice" and still missing. No pluginval/CI. Manual DAW/standalone smoke needed.

## Open questions

IDs; default resonance; output protection now vs later; mono; fp guard in this PR; schema bump vs keep 1.

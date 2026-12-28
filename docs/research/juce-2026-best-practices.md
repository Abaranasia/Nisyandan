# JUCE 2026 best practices (research, 2026-12-28)

Scope: VST3 + Standalone, Windows/MSVC VS2026, CMake, Catch2. Pinned today: JUCE 9.0.0.
Legend: **[V]** = verified against a fetched source this session. **UNVERIFIED** = from prior knowledge / not confirmed in fetched pages. Treat UNVERIFIED as a lead, not a rule.

---------------------------------------------------------------------------------------------------

## 0. What changed since our pinned JUCE 9.0.0 / action items

### Release state [V]
- Latest JUCE: **9.0.7 (2026-12-07)**. Prior: 9.0.6 (2026-11-19), 9.0.5 (2026-11-02). Security-only backports: 8.0.18-security, 7.0.15-security (same day as 9.0.7).
  https://api.github.com/repos/juce-framework/JUCE/releases
- JUCE 9 announced 2026-07-21; pricing/EULA unchanged vs JUCE 8 (JUCE 8 subscriptions auto-upgraded).
  https://forum.juce.com/t/juce-9-is-available-now/69175 , https://forum.juce.com/t/juce-9-no-pricing-or-eula-changes/69000
- 9.0.7 is a **security-hardening** release: protection against invalid data from VST2/VST3/LV2 plug-ins and invalid input from VST2/VST3/AU/LV2 hosts; malformed GIF/SVG/FLAC/MP3/Vorbis/Opus/CAF; ZipFile symlinks; overflow fixes. Also: Direct2D device-removal fixes, **Windows OpenGL DPI change handling**, AU state notification fix.
- 9.0.6: **Windows always-on-top and plug-in scaling fixes**, input-only WASAPI devices fixed, AAX SDK 2.10.
- 9.0.5: multiple **Direct2D rendering fixes**, **VST3 hosting scaling fixes**.
- 8.0.12: Projucer defaults to VS2026 exporter. 8.0.6 turned a VS toolchain error into a warning. [V]

### ACTION ITEMS
1. **Bump pin 9.0.0 -> 9.0.7** (security + Direct2D + Windows scaling/DPI + OpenGL-DPI fixes). Pin by tag (`GIT_TAG 9.0.7`), not branch. Re-run full test + pluginval after bump.
2. Re-read the 9.0.x BREAKING_CHANGES entries below against our code (grep for each API). https://raw.githubusercontent.com/juce-framework/JUCE/master/BREAKING_CHANGES.md
3. Decide explicitly on Windows renderer policy (Direct2D default vs software/OpenGL) per plugin and test at 100/150/200% DPI (see §3).
4. Add `--skip-gui-tests` consideration + junit/json output to pluginval CI (see §2).
5. Add an rtsan / ASan+UBSan lane (clang-cl or Linux clang) for the JUCE-free DSP core (see §2).
6. CLAP: **not in JUCE 9.x core**; do not plan around it (see §0.3).
7. Re-verify we do not depend on removed/renamed APIs: `NativeMessageBox::show/showAsync` (renamed), `Drawable` no longer a `Component`, `AlertWindow::createAlertWindow`, `Component::addToDesktop` non-virtual.
8. Catch2 current: **v3.16.1 (2026-10-08)** [V]; 3.16.1 fixes "optimizations disabled after including benchmarking headers under MSVC" - relevant to our benchmarks. Bump if we are below. https://api.github.com/repos/catchorg/Catch2/releases

### 0.1 JUCE 9 BREAKING_CHANGES summary [V] (https://raw.githubusercontent.com/juce-framework/JUCE/master/BREAKING_CHANGES.md)
- 9.0.6: `MessageBoxOptions::makeOptionsYesNo` no longer dismisses on Esc/Return (use `withButton` with roles).
- 9.0.5: ValueTree/var stream readers + JSON parser reject nesting > 256; XmlDocument limits (nesting 256, entity nesting 40), no external DTDs unless InputSource supplied; Windows `isAbsolutePath()` treats leading `/` as absolute and `getChildFile()` resolves drive-less paths against File's drive; ZipFile rejects unsafe symlinks/oversized entries; `NativeMessageBox::show*` -> `showForOptions*`; `MessageBoxOptions::withButton` needs result code; `AlertWindow::createAlertWindow` -> `createAlertWindowForOptions`; `Component::createNewPeer` takes `DesktopWindowOptions`, `addToDesktop` non-virtual; DropShadower is one component; Projucer default macOS 12 / iOS 15.
- 9.0.3: `SystemStats::isOperatingSystem64Bit()` reports OS not process (use `JUCE_64BIT`).
- 9.0.2: `ThreadPool::addJob` takes one template callable returning void or `JobStatus`; `AudioDeviceSelectorComponent::getMidiInputSelectorListBox` removed (relevant to Standalone settings UIs).
- 9.0.1: `OpenGLImageType::create` honours `Image::SingleChannel`; **`OpenGLContext::setImageCacheSize` now bytes (default 32 MB)**; zlib/libjpeg/libpng/libflac built as C, symbols not namespaced (ODR clash risk if we link our own copies); WebView interop TS package moved (npm `@juce-framework/webview`).
- 9.0.0: **multi-touch disabled on Windows by default** (gestures delivered instead; opt in via `TopLevelWindow::setUsingWindowsMultiTouch(true)` / `AudioProcessorEditor::usesWindowsMultiTouch()`); `Drawable::createFromSVG(XmlElement)` removed; `Drawable` no longer inherits `Component` (use `DrawableComponent`); `DrawableShape` stroke/dash types changed (`Span<const float>`); Linux uses EGL not GLX; libxi-dev needed on Linux.

### 0.2 JUCE 9 features [V] (https://forum.juce.com/t/juce-9-is-available-now/69175)
- SVG via lunasvg (gradients, blend modes, dashes, clip paths); `Drawable` tree in `juce_graphics`.
- Variable fonts (weight/width/slant axes).
- Software renderer: `PixelARGB` refactor for auto-vectorised fills.
- New macOS CoreAudio aggregate-device implementation (not relevant on Windows).
- OpenGL ES on embedded Linux; `juceaide` dependency-free (faster CMake configure, headless).
- Windows touch gestures by default.
- **AudioProcessor v2 (APv2): work in progress**, not shipped. Goal: sample-accurate automation, CLAP-specific features, UMP MIDI; parameters held by value on the derived processor with a compat layer; first expected feature = multiple AudioProcessors in one binary. Oct 2026 statement: "still some distance off". Do not design around it.
- Known issue reported: `mouseWheelMove` wrong coordinates when `setGlobalScaleFactor` > 1. Avoid `setGlobalScaleFactor` for scaling; use `setScaleFactor`/transforms on editor.

### 0.3 Formats / platform status
- Official JUCE 9 formats [V]: VST, VST3, AU, AUv3, AAX, LV2 (plugin + host), Unity, Standalone. **CLAP: not listed** in README or CMake API. https://raw.githubusercontent.com/juce-framework/JUCE/master/README.md , https://raw.githubusercontent.com/juce-framework/JUCE/master/docs/CMake%20API.md
- CLAP route today: third-party `free-audio/clap-juce-extensions` (MIT, "JUCE 6, 7 and 8" in title; JUCE 9 NOT mentioned [V]); not supported by JUCE team; `wrapperType` reports Undefined; discrete params translate poorly. https://github.com/free-audio/clap-juce-extensions . Official CLAP depends on APv2 (roadmap Q3 2024 listed CLAP under JUCE 9): https://juce.com/?p=1627 (old; UNVERIFIED current plan).
- Windows ARM64 + Arm64EC are supported targets [V] (README). Min Windows 10 1607, min **VS2019**, **C++17** (C++20 if `JUCE_USE_WINDOWS_MIDI_SERVICES`), **CMake >= 3.22** [V].
- VS2026: Projucer exporter exists (8.0.12 made it default) [V]; pluginval CI builds with "Visual Studio 18 2026" per forum [V]: https://forum.juce.com/t/error-building-pluginval-missing-chrono-literals/69018 . No official "VS2026 supported" announcement found -> treat as working, validate ourselves (CMake generator `Visual Studio 18 2026`). Thread: https://forum.juce.com/t/visual-studio-2026-support/67671
- WebView: JUCE 9.0.1 added npm TS package; `NEEDS_WEBVIEW2` CMake option links WebView2 statically via NuGet (`JUCE_WEBVIEW2_PACKAGE_LOCATION`) [V]. Reports of x86 WebView2 crash on JUCE 8.0.12 (UNVERIFIED if fixed). Not used by us; skip unless needed.

---------------------------------------------------------------------------------------------------

## 1. Architecture & real-time rules

### 1.1 Layering
DO
- Keep a **JUCE-free DSP core static lib** (`core`): plain C++17/20, no `juce::` types, takes `float*` / spans, explicit `prepare(sr, maxBlock, channels)`, `reset()`, `process(...)`. Unit-test it with Catch2 with no JUCE link (fast, runs in rtsan/ASan lanes).
- Plugin layer = thin adapter: APVTS -> core params struct (read once per block), buffers -> core, latency/tail reporting, state.
- One immutable "ParamSnapshot" struct built at the top of `processBlock` from atomics; core never touches APVTS.
- Share via CMake `INTERFACE`/`STATIC` target + `juce_add_plugin` linking `PRIVATE core` and `juce::juce_audio_utils juce::juce_dsp` etc.
DON'T
- Don't include `JuceHeader.h` in core; don't let core own `juce::AudioBuffer`.
- Don't put UI state (zoom, selected tab) in APVTS parameters; use a separate `ValueTree` child (`state.getOrCreateChildWithName("ui")`).
Source: general community practice, e.g. Pamplejuce structure https://github.com/sudara/pamplejuce (UNVERIFIED as "recommended" by JUCE; JUCE docs don't mandate).

### 1.2 Parameters: APVTS vs alternatives
- APVTS remains the standard, still current in JUCE 9 (no replacement shipped; APv2 is in progress [V]). Stay on APVTS; isolate it behind a small `Params` class so APv2 migration is local.
- Use `juce::ParameterID { "id", versionHint }`: versionHint "influences parameter ordering in AU, for backward compat in Logic/GarageBand" [V] https://docs.juce.com/master/classjuce_1_1ParameterID.html . Docs say nothing about VST3.
DO
- Treat param IDs as **permanent API** (VST3 hosts persist automation/presets by ID; VST3 IDs are hashed from the string - UNVERIFIED detail). Never rename; to retire a param keep it registered (hidden/`isAutomatable=false`) or provide migration (below).
- Add new params with `versionHint` = current plugin param-schema version (increase per release that adds params). Set it even for VST3-only: free, and AU-ready.
- Use `AudioParameterFloat/Choice/Bool/Int` with `NormalisableRange` + explicit `AudioParameterFloatAttributes().withLabel(..).withStringFromValueFunction(..)`; make text conversion functions robust (host-driven text->value calls on message thread).
- Read params with `getRawParameterValue()` -> `std::atomic<float>*` cached at construction (pointer stays valid for processor lifetime).
- Mark meters/read-only outputs as non-automatable.
- `setLatencySamples()` only from non-audio thread / `prepareToPlay` (or when value changes, via message thread-safe path). UNVERIFIED hosts-specific behaviour: changing latency mid-playback causes host re-sync and may glitch.
DON'T
- Don't call `setValueNotifyingHost` from the audio thread for normal params (use gesture begin/end from UI thread; audio-thread writes should be rare and only via `beginChangeGesture` pairs on message thread or host-supported mechanisms) - UNVERIFIED nuance.
- Don't use parameter *index*-based assumptions; use IDs.
- Don't rebuild the parameter layout dynamically after construction.

### 1.3 State save/load & migration
DO
- Store `state.createXml()` / `copyState()` + root property **`schemaVersion`** (int) in a separate non-parameter property. On `setStateInformation`: parse -> check tag -> run ordered migration steps `v1->v2->...` on the `ValueTree` -> `replaceState`.
- Validate untrusted input: JUCE 9.0.5 rejects nesting >256 in ValueTree/var streams and XML nesting >256 [V] - state reading may now return invalid trees; always check `isValid()`/`hasTagName` and fall back to defaults.
- Use binary (`ValueTree::writeToStream`) or XML via `copyXmlToBinary`; keep one format forever, version it.
- `setStateInformation` can be called from non-message threads by some hosts; don't touch UI there. Defer heavy work; ensure params applied via APVTS (thread-safe).
- Ship a **state golden test**: committed blobs of every released version load and produce expected param values (Catch2).
DON'T
- Don't rename/remove property names without a migration; don't store absolute paths without existence checks.

### 1.4 processBlock rules
DO
- `juce::ScopedNoDenormals noDenormals;` first line (sets FTZ/DAZ for the scope; x64+ARM64). Also add DC-offset/tiny-noise or flush in feedback paths if your own filters run in the core outside the scope (UNVERIFIED but standard).
- Pre-allocate everything in `prepareToPlay`/`prepare` (max block from `getMaximumExpectedSamplesPerBlock`; **never assume actual block <= maxBlock** for safety: clamp or sub-block loop - hosts do violate; UNVERIFIED frequency but widely reported).
- Handle `buffer.getNumSamples() == 0`, mono/stereo mismatches, clearing extra output channels (`buffer.clear(ch, 0, n)` for channels > inputs).
- Handle **bypass**: expose `getBypassParameter()` returning an `AudioParameterBool` so hosts get a real bypass parameter; implement `processBlockBypassed` (latency-compensated dry path if latency != 0, crossfade to avoid clicks).
- `isBusesLayoutSupported`: accept only layouts you test (mono->mono, stereo->stereo; sidechain optional). Check `layouts.getMainInputChannelSet() == layouts.getMainOutputChannelSet()`; for optional sidechain declare a disabled-by-default aux bus `BusesProperties().withInput("Sidechain", stereo, false)` and test `getBus(true,1)->isEnabled()` per block.
- `getTailLengthSeconds()` for reverbs/delays; return correct value so hosts don't cut tails. `reset()`/`releaseResources()`: clear state; `prepareToPlay` may be called repeatedly (sample-rate/buffer-size changes) -> must be idempotent and rebuild all SR-dependent coefficients.
- Parameter smoothing: `juce::SmoothedValue<float, Linear/Multiplicative>` with `reset(sr, 0.02)`; call `setTargetValue` once per block, `skip(n)` for unused, per-sample `getNextValue()` only if needed; 5-50 ms typical; use multiplicative for gain/freq (UNVERIFIED defaults).
- Real-time safe: no `new/delete/malloc`, no `std::vector` growth, no `std::string` building, no mutex/`CriticalSection` blocking, no file/network/logging, no `DBG` in release hot path, no `std::function` assignment, no `dynamic_cast` heavy RTTI, no exceptions as control flow, no `juce::String`, no `MessageManager` calls, no `Thread::sleep`, no `shared_ptr` refcount destroy on audio thread (last-ref free = dealloc).
DON'T
- Don't use `std::try_lock`/`ScopedTryLock` as a "safe" lock lightly: Timur Doumler's analysis: preferred design is immutable data/lock-free so audio thread never waits; try-lock acceptable only with fallback path and rare contention; spinlocks burn CPU [partly V via secondary summaries]. https://timur.audio/using-locks-in-real-time-audio-processing-safely , https://forum.juce.com/t/is-it-safe-to-use-std-try-lock-or-scopedtrylock-on-the-realtime-thread/28198
- Don't trust hosts to call `prepareToPlay` before `processBlock` on same thread; don't assume stable thread identity.
- **JUCE itself can allocate** in some wrapper paths (reported malloc in `VST3PluginInstance::processBlock` = hosting side, not our plugin): https://forum.juce.com/t/memory-allocation-deep-inside-vst3plugininstance-processblock/63717 [V]. Our plugin's own wrapper allocations (e.g. VST3 client buffer mapping) cannot be fixed by us; use rtsan suppressions for JUCE internals only.

### 1.5 Audio -> GUI data
DO
- Scalars (meters, gain reduction): `std::atomic<float>` with relaxed order; UI reads at display rate.
- Arrays/curves/FFT: SPSC FIFO: `juce::AbstractFifo` + preallocated buffer (audio writes, UI reads), or a seqlock/triple-buffer for "latest snapshot" structs. Drop data if full - never block.
- GUI -> audio: parameters via APVTS; heavy objects (IR, tables) built on message/background thread, handed over via atomic pointer swap with deferred deletion on a non-audio thread (RCU/`ReferenceCountedObject` + release on message thread).
- Repaint driver: **`juce::VBlankAttachment`** (display-synced, takes a timestamp callback; component must outlive it) [V docs] vs `juce::Timer` (30 Hz fine for meters). Prefer VBlankAttachment for animation/charts; the docs don't compare them (UNVERIFIED perf claims). Stop animating when editor not visible. https://docs.juce.com/master/classjuce_1_1VBlankAttachment.html
DON'T
- Don't use `triggerAsyncUpdate`/`MessageManager::callAsync` from the audio thread (allocates) - UNVERIFIED for all versions, but `callAsync` allocates a message.
- Don't `repaint()` from audio thread.

### 1.6 Modulated parameters shown in UI (host automation vs own modulation)
- VST3/AU/JUCE give no standard "modulated value" channel to display; the parameter value the host sees is the *base* (automated) value. APv2 aims at CLAP-style non-destructive modulation but is unshipped [V].
- Pattern (UNVERIFIED as official; matches community practice - search results only partial: https://forum.juce.com/t/i-need-some-knob-gui-design-advice/26064): keep the APVTS param = base value; compute `effective = f(base, modulation)` in DSP; publish `effective` (and per-source mod depth) to the UI via atomics/FIFO; **custom slider/LookAndFeel draws** a base thumb plus a mod ring/arc (secondary range overlay). The slider is attached to base only (SliderAttachment untouched) so host automation and user drag don't fight.
- Never write the modulated value back to the parameter. For display of "what the host is automating", the slider already follows automation via attachment.
- Draw modulation as range band `[base - depth, base + depth]` clipped to range; don't sum multiple mod sources naively in UI (clamping) - mirror DSP's formula (HISE forum comment, secondary).

### 1.7 Oversampling, sample-rate changes, latency
- `juce::dsp::Oversampling` (polyphase IIR vs FIR equiripple): report `getLatencyInSamples()` via `setLatencySamples` (sum with own lookahead); re-`initProcessing(maxBlock)` and `reset()` in `prepareToPlay`; switching factor at runtime changes latency -> prefer fixed-per-instance or quality param that requires re-init off audio thread (UNVERIFIED hosts handle runtime latency change variably).
- Do filter design at the *oversampled* rate (`sr * factor`); smoothers too.
- Avoid dsp::ProcessorChain pitfalls: `juce::dsp` is fine for prototyping; the JUCE-free core should not depend on it. No juce::dsp breaking changes appear in 9.0.x BREAKING_CHANGES [V] (searched the list; none).
- Sample-rate change: `prepareToPlay` is re-invoked; reallocate there only.

### 1.8 MIDI, tempo sync
- MIDI CC mapping: handle in `processBlock` by iterating `MidiBuffer` with sample offsets; map CC -> a *parameter* via `param->setValueNotifyingHost` **not** from audio thread; instead feed a core-side "midi modulation" input (atomic) and keep host-visible param untouched, or use VST3 MIDI CC mapping (`VST3ClientExtensions::getMidiControllerAssignments`, UNVERIFIED name/availability - verify in `juce_audio_processors` headers before use).
- Tempo sync: `getPlayHead()->getPosition()` (returns `Optional<PositionInfo>`); use `getBpm()`, `getPpqPosition()`, `getIsPlaying()` each block; all Optional - guard; fall back to a default BPM (120) in standalone. Compute note-length in samples from bpm + sr; smooth changes.
- Sidechain: separate bus; use `getBusBuffer(buffer, true, 1)`; don't assume enabled.

---------------------------------------------------------------------------------------------------

## 2. Testing & quality

### 2.1 Catch2 + CMake (core)
- Catch2 **v3.16.1** current [V]. Use FetchContent/CPM, `Catch2::Catch2WithMain`, `include(Catch)` + `catch_discover_tests(core_tests)`. 3.15.3/3.16.0 rewrote/fixed `catch_discover_tests` (faster; test names with CMake list chars fixed) [V] - bump if we hit discovery bugs.
- 3.16.1: fix for MSVC "optimizations disabled after including benchmarking headers" [V]. Keep benchmarks in a separate target built Release.
- Pamplejuce layout: `Tests` + `Benchmarks` targets, Catch2 v3.8.1 at time of fetch, runs benchmarks in CI [V]. https://github.com/sudara/pamplejuce
- Test JUCE-dependent code (APVTS/state migration) in a second test exe linking `juce::juce_audio_processors` with `juce::juce_recommended_*` flags; instantiate processor directly (`createPluginFilter()`), call `prepareToPlay`, `processBlock` with test buffers; need `juce::ScopedJuceInitialiser_GUI` for message-thread-dependent code.
- Golden/offline render tests: fixed seed inputs (impulse, sine sweeps, noise), render N blocks with varied block sizes (1, 7, 64, 513, 4096) and assert identical output within epsilon (block-size independence), check no NaN/Inf, DC, denormals, silence-in -> silence-out. Golden files = float32 `.wav`/`.bin` + tolerance (-120 dB); regenerate only via explicit script; platform-specific FP -> tolerance not bit-exact (MSVC vs clang) (UNVERIFIED but standard).
- Parameter-extremes fuzz: random automation per block; assert stability (no NaN, bounded).

### 2.2 pluginval [V unless noted]
- Strictness 1-10; **level 5 = lowest generally regarded as host-compatible** (README); high levels add parameter fuzzing, multiple state restores. Use 5 as CI gate, 10 as pre-release. https://github.com/Tracktion/pluginval
- GitHub Action: `Tracktion/pluginval/validate@v2` with `plugins:`, `strictness-level`, `args: --skip-gui-tests` ; manual: `pluginval validate --strictness-level 5 --skip-gui-tests --junit-xml reports/pluginval.xml <plugin>`; exit code non-zero on failure; `--json-results`, `--output-dir`. https://github.com/Tracktion/pluginval/blob/develop/docs/Adding%20pluginval%20to%20CI.md
- Windows: `pluginval_Windows.zip` from releases/latest/download, or `choco install pluginval` (third-party). `--validate-in-process` / `--timeout-ms` exist? UNVERIFIED (not in fetched doc) - check `pluginval -h`.
- Can be wired as a CMake target in JUCE 8/9 projects for debugging with stack traces (README) [V].
- Supports VST/VST3/AU; **Standalone is not validated** - test Standalone manually/smoke test (launch + exit headless) in CI (UNVERIFIED approach).

### 2.3 JUCE UnitTest
- `juce::UnitTest` + `UnitTestRunner` fine for in-plugin/debug-only tests, but Catch2 gives better CI integration (ctest, junit). Don't ship tests in plugin binary.

### 2.4 Real-time safety tooling
- **RealtimeSanitizer (clang)**: `-fsanitize=realtime`; annotate `[[clang::nonblocking]]` on process functions; `__rtsan::ScopedDisabler` for known JUCE-internal violations; `RTSAN_OPTIONS=halt_on_error=...:suppressions=...` [V]. https://clang.llvm.org/docs/RealtimeSanitizer.html . Doc page doesn't mention Windows support -> **assume Linux/macOS only** (UNVERIFIED for Windows). Run it on the JUCE-free core tests in a Linux clang CI job; also compile-time Function Effect Analysis (`nonblocking`) complements it [V]. Clang version introducing rtsan: UNVERIFIED (clang 20+ believed).
- ASan/UBSan: MSVC supports `/fsanitize=address` (ASan only; no UBSan) UNVERIFIED version; for UBSan/TSan use clang on Linux CI. JUCE leak detector (`JUCE_LEAK_DETECTOR`) fine in Debug.
- **melatonin_perfetto**: `TRACE_DSP()` at top of `processBlock`; `-DPERFETTO=ON`; macros compile out when off; traces in memory (80 MB default); dynamic strings cost; quit app gracefully or no trace file [V]. https://github.com/sudara/melatonin_perfetto
- Tracy: UNVERIFIED (not researched here); Perfetto route is JUCE-specific and verified.
- CPU benchmarks: Catch2 `BENCHMARK` on core `process()` with realistic block sizes; report ns/sample + realtime factor; gate with generous thresholds (CI noise).

---------------------------------------------------------------------------------------------------

## 3. UI

### 3.1 LookAndFeel / components
DO
- Subclass `juce::LookAndFeel_V4`, override `drawRotarySlider/drawLinearSlider/drawButton...`; set colours via `setColour`; create LAF as member **declared before** components using it and `setLookAndFeel(nullptr)` in editor destructor (dangling LAF crash).
- Use `AudioProcessorEditor::setResizable(true, true)` + `setResizeLimits` + `getConstrainer()->setFixedAspectRatio()`; layout with `FlexBox`/`Grid` in `resized()` using relative sizes; persist editor size in the non-param UI ValueTree.
- Scaling: let host/OS DPI drive; use `Desktop::getInstance().getDisplays()` sparingly. Use `setScaleFactor` on the editor for user "UI scale" option; **avoid `setGlobalScaleFactor`** (known wheel-coordinate bug in JUCE 9 [V]).
- Windows 9.0.5/9.0.6 fixed VST3 hosting scaling, always-on-top and plug-in scaling issues [V]; retest after bump at 100/125/150/200% in multiple hosts.
- SVG: JUCE 9 `Drawable::createFromSVGString/File` + lunasvg; `DrawableComponent` wrapper; cache as `Image` for repeated draws [V API change].
- melatonin_inspector: `melatonin::Inspector inspector{*this};` Ctrl+I; per-component paint timings need JUCE >= 8.0.13; MIT; hold in `unique_ptr`, compile out in release [V]. https://github.com/sudara/melatonin_inspector

### 3.2 Fast charts: renderer choice (Windows)
- JUCE 8+ Windows default renderer is **Direct2D**; community reports mixed perf (many regressions early in 8.0.x; JUCE shipped many D2D fixes in 8.0.7-8.0.11 and 9.0.5, 9.0.7 [V releases]). Forum: https://forum.juce.com/t/direct2d-should-i-let-my-users-disable-it/67318 , https://forum.juce.com/t/upgraded-to-juce-8-unusable-windows-performance/62106
- Reported guidance (forum, 8.0.x era; UNVERIFIED for 9.0.7): OpenGL + D2D = higher CPU/GPU than OpenGL + software; `juce::Image` defaults to Direct2D image type even when window uses software -> pass `SoftwareImageType` explicitly when creating images for software paths. Measure, don't assume.
- DO: benchmark editor with melatonin_inspector FPS/paint timings and Perfetto `TRACE_COMPONENT()`.
- Charts DO: cache static backgrounds (grid, labels) in an `Image` regenerated only on `resized()`/theme change; cache `juce::Path` built from data only when data changed; reuse `Path` objects (`clear()` keeps capacity); decimate to <= pixel width points; use `g.strokePath` with `PathStrokeType`; avoid per-frame `Font`/`String` construction; `setBufferedToImage(true)` for static components; mark components `setOpaque(true)`; invalidate only dirty rects (`repaint(rect)`).
- OpenGL: `OpenGLContext` attach to editor; in 9.0.1 `setImageCacheSize` now **bytes** (default 32 MB) [V]; Windows OpenGL DPI-change fix in 9.0.7 [V]. OpenGL in plugins has host-specific issues (UNVERIFIED current state) -> default to no OpenGL unless profiled need.
- Software-image caches: image type selection above.

### 3.3 Windows gotchas
- DPI: per-monitor aware hosts; verify drag between monitors; JUCE 9.0.6/9.0.7 fixes [V].
- Standalone: `StandaloneFilterWindow` + `PluginHolder` audio settings via `AudioDeviceManager`; persist settings in `PropertiesFile`; ASIO requires Steinberg ASIO SDK (`JUCE_ASIO=1`, SDK license; cannot redistribute SDK; UNVERIFIED current SDK license terms - ASIO SDK became GPLv3-available in 2025 per community, UNVERIFIED). Default WASAPI; WASAPI input-only device bug fixed in 9.0.6 [V]. Show Options button via `JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP` / `juce_set... ` UNVERIFIED names; check `juce_audio_plugin_client` standalone docs.
- `AudioDeviceSelectorComponent::getMidiInputSelectorListBox` removed in 9.0.2 [V]; MIDI selector no longer a ListBox.
- Windows touch: gestures default in 9.0 [V]; if charts rely on `mouseDrag` multitouch semantics, test touchscreens/pads.
- Windows MIDI Services (MIDI 2.0): opt-in `NEEDS_WINDOWS_MIDI_SERVICES`, requires C++20 [V].

---------------------------------------------------------------------------------------------------

## 4. Build / release

### 4.1 CMake [V: https://raw.githubusercontent.com/juce-framework/JUCE/master/docs/CMake%20API.md]
- `juce_add_plugin(Target FORMATS VST3 Standalone ...)`; valid: `Standalone Unity VST3 AU AUv3 AAX VST LV2` (no CLAP). `PLUGIN_MANUFACTURER_CODE` (4 chars, >=1 uppercase), `PLUGIN_CODE` (4 chars, exactly 1 uppercase for AU; **defaults to a random code regenerated at each configure -> set explicitly and never change**), `IS_SYNTH`, `NEEDS_MIDI_INPUT/OUTPUT`, `IS_MIDI_EFFECT`, `COPY_PLUGIN_AFTER_BUILD`, `VST3_COPY_DIR`, `VST3_AUTO_MANIFEST` (moduleinfo.json post-build; set FALSE if signing must come first, then `juce_enable_vst3_manifest_step`), `juce_enable_copy_plugin_step` after signing.
- `juce_generate_juce_header` optional; prefer module-specific includes. `juce_add_binary_data` -> unique `HEADER_NAME`. `JUCE_ENABLE_MODULE_SOURCE_GROUPS` + `USE_FOLDERS` for IDE tidy.
- `JUCE_MODULES_ONLY` skips juceaide (for core-only tests linking JUCE modules) [V].
- Target the plugin's shared code via `Target_Standalone` / `_VST3` per-format targets for tests: link tests to `<Target>` shared-code lib? (Pamplejuce links tests to the plugin target; UNVERIFIED details).
- Pin JUCE with FetchContent/CPM by tag; link `juce::juce_recommended_config_flags juce_recommended_lto_flags juce_recommended_warning_flags`. Set `CMAKE_MSVC_RUNTIME_LIBRARY` consistently, `/utf-8`, `/permissive-`. Generator on our box: `Visual Studio 18 2026` or Ninja + MSVC.
- Windows ARM64: add `-A ARM64` build lane when ready (supported platform [V]; VST3 ARM64EC/ARM64 host availability UNVERIFIED).

### 4.2 Pamplejuce ideas [V from README summary] https://github.com/sudara/pamplejuce
- C++23, CMake 3.25+, CPM deps; Catch2 + Benchmarks targets; `VERSION` file propagated to JUCE; melatonin_inspector; `.clang-format`; GH Actions matrix (Linux/macOS/Windows) running tests, benchmarks, pluginval; mac sign+notarize; **Windows signing via Azure Trusted Signing**; Intel IPP option. Installers and sanitizers: not mentioned there.
- Steal: `VERSION` single source of truth; CI matrix; Azure Trusted Signing; benchmark job; ccache/sccache (UNVERIFIED in repo).

### 4.3 CI (GitHub Actions) - recommended lanes
1. Windows MSVC (VS2026 runner availability: `windows-2025-vs2026` image? UNVERIFIED; fall back to `windows-2025`+VS2022 if not) Release: build, ctest, benchmarks smoke, pluginval L5.
2. Linux clang: core tests under ASan+UBSan, and rtsan job on core process().
3. Optional macOS if ever shipped.
Cache `_deps`/CPM_SOURCE_CACHE; pin action versions by SHA; upload pluginval junit artifacts.

### 4.4 Installers & signing
- Inno Setup: `[Files]` VST3 bundle to `{commoncf64}\VST3`, standalone to `{autopf}`; `AppId` stable GUID forever; per-version uninstall; check running host (UNVERIFIED best practices; Inno docs not fetched). https://jrsoftware.org/ishelp/
- Code signing: sign `.vst3` binary, standalone exe, and installer; timestamp (RFC3161). Azure Trusted Signing (Pamplejuce) [V]; EV/OV certs alternative (UNVERIFIED costs). If using `VST3_AUTO_MANIFEST`, sign before manifest if manifest hashes content (UNVERIFIED) - CMake docs advise disabling auto-manifest when signing must run first [V].
- VST3 install path: `C:\Program Files\Common Files\VST3` [UNVERIFIED but standard].

### 4.5 Licensing [V: https://juce.com/get-juce/]
- Starter free <= $20k revenue; Indie $40/mo or $800 perpetual <= $300k; Pro $175/mo or $3,500 perpetual; Educational free; otherwise **AGPLv3** (dual-licensed; closed-source distribution needs a licence). JUCE 4-8 owners: 30% off JUCE 9 perpetual. JUCE 9 EULA unchanged from JUCE 8 [V]. Splash/reporting: page silent -> read EULA https://juce.com/legal/juce-9-licence/ (UNVERIFIED terms).
- VST3 SDK is MIT/ now (since SDK 3.8, 2025: VST3 SDK relicensed MIT) UNVERIFIED here - verify at https://steinbergmedia.github.io/vst3_dev_portal/.
- Third-party libs (clap-juce-extensions MIT, melatonin_inspector MIT [V]; perfetto license UNVERIFIED).

---------------------------------------------------------------------------------------------------

## 5. Community sources & agent-friendly docs

- Real-time rules: Timur Doumler - "Using locks in real-time audio processing, safely" (ADC20 + article) https://timur.audio/using-locks-in-real-time-audio-processing-safely [secondary summary only]. Ross Bencina - "Real-time audio programming 101: time waits for nothing" http://www.rossbencina.com/code/real-time-audio-programming-101-time-waits-for-nothing (UNVERIFIED fetch; widely cited).
- ADC "Real-time 101 part I/II" (ADC 2019) exist [V schedule]; speakers not confirmed by my search (commonly attributed to Fabian Renn-Giles and Dave Rowland - UNVERIFIED). Dave Rowland: ADC 2022 optimisation talk [V existence]. Also "Real-time safe" talks by David Rowland & Dave Rowland "Do's and Don'ts of Real-time audio" (UNVERIFIED title).
- Tracktion: pluginval (L5 baseline) [V], Tracktion Engine, `choc` library (lock-free FIFOs, RT-safe utils; UNVERIFIED current).
- Chowdhury DSP: chowdsp_utils (JUCE-optional DSP/param helpers; UNVERIFIED JUCE 9 compat) https://github.com/Chowdhury-DSP/chowdsp_utils
- melatonin: inspector [V], perfetto [V], plus `melatonin_blur`, `melatonin_audio_sparklines` (UNVERIFIED).
- Pamplejuce [V] template; Sudara's Pamplejuce talks/blog (UNVERIFIED).
- JUCE roadmap posts: https://forum.juce.com/t/juce-roadmap-updates/62275 ; newest found: Q3 2025 (UNVERIFIED later). JUCE has no public bug tracker; feature requests via forum.
- **LLM/agent docs**: no official JUCE `llms.txt` or MCP found [V by search negative; absence of evidence]. Community: `juce-docs-mcp-server` by jos-ccrma (made with Claude 3.7, README says not updated, suggests building your own per JUCE version) https://forum.juce.com/t/mcp-server-for-juce-docs/65454 , repo https://github.com/josmithiii/mcp-servers-jos . Recommendation: treat stale-API risk as real; instead point agents at the pinned JUCE checkout in `_deps` (module headers are the ground truth) + our BREAKING_CHANGES notes. Doc mirror seen: https://ccrma.stanford.edu/~jos/juce_modules/ (old version, stale - don't use).
- Official docs: https://docs.juce.com/master/ ; CMake API https://github.com/juce-framework/JUCE/blob/master/docs/CMake%20API.md ; repo https://github.com/juce-framework/JUCE

---------------------------------------------------------------------------------------------------

## 6. Quick DO/DON'T cheat-sheet for shared skills
DO: pin JUCE by tag (now 9.0.7); JUCE-free core + Catch2; APVTS with permanent IDs + versionHint + schemaVersion migration; ScopedNoDenormals; cache param atomics; SmoothedValue; AbstractFifo/atomics to UI; VBlankAttachment; draw modulation as overlay on base-value slider; explicit PLUGIN_CODE; pluginval L5 in CI (L10 pre-release); rtsan/ASan on core; sign before manifest; test at multiple DPIs and block sizes.
DON'T: rename param IDs; allocate/lock/log in processBlock; write modulated values into params; use `setGlobalScaleFactor`; assume CLAP/APv2; rely on unversioned docs/LLM memory for JUCE APIs; use random PLUGIN_CODE; assume actual block <= prepared max.

## 7. Open items (could not verify)
- Official VS2026 support statement; GitHub-hosted VS2026 runner label.
- rtsan on Windows/clang-cl; minimum clang version.
- Whether Direct2D remains default and its current perf vs OpenGL in 9.0.7 (only 8.0.x-era forum data).
- JUCE 9.0.0-9.0.4 detailed release notes (API returned sparse data for 9.0.2-9.0.4).
- VST3 modulation/MIDI-CC-mapping API names in JUCE 9; ASIO SDK licence status; VST3 SDK licence current.
- CLAP official timeline (tied to APv2).

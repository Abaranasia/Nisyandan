# Agent notes: Nisyandan (JUCE realtime multi-mode filter)

Conventions come from the author's global agent skills (installed under `~/.claude/skills/`, applied by trigger context):

| Skill | Covers |
|---|---|
| `juce-plugin-architecture` | core + plugin layering, JUCE pin, plugin codes, parameter IDs, state migration, realtime rules |
| `juce-modulation-dsp` | filter/modulation DSP (SVF/TPT, LFO, ADSR, smoothing) for the JUCE-free core |
| `juce-realtime-visualization` | audio-to-GUI data, live response chart, repaint performance |
| `juce-testing-ci` | Catch2, ctest, sanitizers, pluginval, CI, golden state tests |

## Architecture rules

- `Source/core` (`nisyandan_core`, namespace `nisyandan`) is JUCE-free C++17 and real-time safe (no allocation, locks, logging or exceptions in process paths; allocate only in `prepare()`). It is guarded by a configure-time check and the `core_links_no_juce` ctest.
- `Source/plugin` is the only place that may use JUCE. It stays a thin adapter: read parameter atomics once per block, hand buffers to the core, handle state.
- Strict TDD: write the failing test first for every change to the core.
- Parameter IDs are permanent API. Never rename, reorder, narrow or retype a shipped ID; append new ones, bump `versionHint` and `kStateSchemaVersion`, add an ordered state migration and a golden state blob.
- Plugin identity (`PLUGIN_CODE` `Nsyd`, manufacturer `Altr`, bundle id `com.alter.nisyandan`) is frozen once released. `Source/core/include/nisyandan/Identity.h` mirrors it and a plugin test keeps the two in sync.
- JUCE stays pinned in `cmake/JucePin.cmake` (9.0.7); the pinned download is the default. A local JUCE is opt-in via `NISYANDAN_JUCE_DIR` (default empty) and bypasses the pin with a warning. Verify before bumping; see the file.

## Reference-only policy

Existing filters (Surge, Vital, sst-filters, and similar) are reference material for ideas and behaviour only. Never copy their code, tables or structure; implement from the underlying maths and cite papers or documentation instead.

## Project docs

- [README.md](README.md): purpose, build and test commands, status
- [docs/research](docs/research): research notes
- [troubleshooting/](troubleshooting/README.md): solved-bug knowledge base

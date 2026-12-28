# Troubleshooting knowledge base

Solved, non-trivial JUCE / DSP / build problems live here so the next session does not re-debug them.
It is empty for now; the structure is created on demand.

- One problem per file: `troubleshooting/<category>/<sanitized-symptom>-<YYYYMMDD>.md`.
- Categories: `build-failures`, `runtime-issues`, `api-usage`, `validation-problems`, `gui-issues`, `dsp-issues`, `parameter-issues`, `performance-issues`, `thread-safety`.
- Each doc states: symptom, root cause, fix, and how it was verified.
- Search before writing (`rg "<symptom>" troubleshooting/`) and cross-link related docs instead of duplicating.

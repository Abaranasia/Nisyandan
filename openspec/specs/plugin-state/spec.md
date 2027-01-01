# Spec: plugin-state

Capability: `plugin-state` (new). RFC 2119 keywords.

## Purpose

Sessions recall parameters safely across schema versions.

## Requirements

### Requirement: PS-1 Schema 2 round-trip

Saved state MUST carry `schemaVersion` 2 and restore all three parameters. A newer version MUST load best-effort and keep its number on re-save.

#### Scenario: Round-trip
- GIVEN non-default values saved
- WHEN loaded into a new processor
- THEN values match

#### Scenario: Newer schema
- GIVEN a state with `schemaVersion` 3
- WHEN loaded and saved
- THEN known values apply and it stays 3

### Requirement: PS-2 Migration and golden states

v1 state MUST load with all three parameters at default and re-save as schema 2. Committed binary v1 and v2 golden blobs MUST load; the v1 blob MUST come from the pre-change build. Regeneration MUST be explicit, never a test side effect.

#### Scenario: v1 golden
- GIVEN a processor with non-default values
- WHEN the v1 blob is loaded
- THEN all three are at default and re-save says 2

#### Scenario: v2 golden
- WHEN the v2 blob is loaded
- THEN its recorded non-default values are restored

### Requirement: PS-3 Hostile input

Malformed or foreign state MUST leave current values unchanged without crashing. Invalid parameter values MUST resolve to finite in-range values.

#### Scenario: Rejected data
- WHEN null, empty, truncated, random or wrong-root data is loaded
- THEN values are unchanged

#### Scenario: Bad values
- GIVEN cutoff `nan` or 1e9, resonance -5, mode 99
- WHEN loaded and audio processed
- THEN parameters are in range and output is finite

# Delta for plugin-state

## RENAMED Requirements

### Requirement: PS-1 Schema 2 round-trip → PS-1 Schema 3 round-trip

(Reason: the schema number changes.)
(Migration: update test names and assertions.)

## MODIFIED Requirements

### Requirement: PS-1 Schema 3 round-trip

Saved state MUST carry `schemaVersion` 3 and restore all eleven parameters. A newer version MUST load best-effort and keep its number on re-save.
(Previously: schema 2, three parameters.)

#### Scenario: Round-trip
- GIVEN non-default values saved
- WHEN loaded into a new processor
- THEN values match

#### Scenario: Newer schema
- GIVEN a state with `schemaVersion` 5
- WHEN loaded and saved
- THEN known values apply and it stays 5

### Requirement: PS-2 Migration and golden states

v1 state MUST load with all eleven parameters at default. v2 state MUST restore the three filter values and set the eight LFO parameters to default. Both MUST re-save as schema 3. Committed binary v1, v2 and v3 golden blobs MUST load; the v1 blob MUST come from the pre-change build. Regeneration MUST be explicit, never a test side effect.
(Previously: v1 to schema 2, with v1 and v2 goldens.)

#### Scenario: v1 golden
- GIVEN a processor with non-default values
- WHEN the v1 blob is loaded
- THEN all eleven are at default and re-save says 3

#### Scenario: v2 golden
- GIVEN a processor with non-default LFO values
- WHEN the v2 blob is loaded
- THEN its recorded filter values are restored, LFO values are default, and re-save says 3

#### Scenario: v3 golden
- WHEN the v3 blob is loaded
- THEN its recorded non-default values are restored

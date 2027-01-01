# Spec: core-fp-guard

Capability: `core-fp-guard` (new). RFC 2119 keywords.

## Purpose

Core maths is never compiled with unsafe floating-point semantics.

## Requirements

### Requirement: FG-1 Fast-math fails the build

Every first-party target compiling core code, including header-only code in plugin and test targets, MUST fail to build under fast-math (`/fp:fast`, `-ffast-math`), with a message naming the cause. The guard MUST cover every public core header containing floating-point maths, directly or through an include: `SvfDesign.h`, `SvfFilter.h`, `ParamSmoother.h`, `Lfo.h`, `Adsr.h`, `FilterEngine.h` and `FilterModulation.h`. `Identity.h` has none and is exempt.

#### Scenario: Fast-math consumer
- GIVEN a core, plugin or test translation unit including any covered header
- WHEN compiled with fast-math
- THEN compilation fails

### Requirement: FG-2 No floating-point contraction

Those targets MUST compile core code without fusing multiply-add operations.

#### Scenario: Normal build
- GIVEN the default Debug and Release builds
- WHEN built and tested
- THEN they succeed, and every such translation unit has contraction disabled

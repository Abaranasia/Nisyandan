# Delta for core-fp-guard

## MODIFIED Requirements

### Requirement: FG-1 Fast-math fails the build

Every first-party target compiling core code, including header-only code in plugin and test targets, MUST fail to build under fast-math (`/fp:fast`, `-ffast-math`), with a message naming the cause. The guard MUST cover every public core header containing floating-point maths, directly or through an include: `SvfDesign.h`, `SvfFilter.h`, `ParamSmoother.h`, `Lfo.h`, `Adsr.h`, `FilterEngine.h` and `FilterModulation.h`. `Identity.h` has none and is exempt.
(Previously: the list did not include `FilterModulation.h`.)

#### Scenario: Fast-math consumer
- GIVEN a core, plugin or test translation unit including any covered header
- WHEN compiled with fast-math
- THEN compilation fails

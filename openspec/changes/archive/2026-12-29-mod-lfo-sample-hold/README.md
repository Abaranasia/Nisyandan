# mod-lfo-sample-hold

Implemented change: seeded sample-and-hold (S&H) for the core `Lfo`. See `proposal.md`, `design.md`, `specs/mod-lfo/spec.md` and `tasks.md`; the main spec is updated at archive.

Origin: `mod-lfo-core` shipped without S&H and without the seed, by maintainer decision (size budget).

## Verified

Only the seed 0 first output `0xE220A8397B1DCDAF` was matched to the published SplitMix64 reference. The other hash vectors in the draft spec were computed with an independent Python implementation of the same algorithm, not matched to a published source. The mapping `v = (double)(hash >> 40) * 2^-23 - 1` is exact in float and never reaches +1.0f. The mapped floats have not been re-run against any `Lfo` code.

Results added by this change:

- External oracle (task 1.1): not run, no JDK was available for `java.util.SplittableRandom`. Only the seed 0 first value stays externally verified. The other 14 hashes are reproduced by the test-side sequential model, which was written from the same formula and so is not independent evidence.
- Code (task 4.2): the mapped floats now match `Lfo` bit-exactly; Debug and Release build without warnings and pass 131/131 tests, including `core_links_no_juce`.
- Mutants (task 4.1): every "must fail" mutant of the design broke at least one test; changing the final shift from 31 to 30 survived, as the design predicts.

## Resolved questions

1. `retrigger()` moves to the next cycle; `reset()` and `prepare()` replay from cycle 0.
2. `value()` equals the next `tick()`: both use the same effective cycle, including with a phase offset and after `retrigger()`.
3. Any `uint64_t` seed is valid, including 0; `setSeed` applies to the next evaluated value and keeps phase and cycle.
4. The caller gives each LFO a distinct seed; nothing is derived per instance.

With an offset, `retrigger()` can repeat the S&H value once, and `retrigger()` right after a tick that completed a cycle skips an index that was never heard; both are documented in the core header.

# Working in this repo

A JUCE 9 VST3/CLAP instrument: a polyphonic drawbar organ, rebuilt from scratch after a
32-bit SynthEdit VST2 (Killapluggies "Emily the Strange"). Its name and artwork belong to
someone else: keep this one's own name and look. Read `README.md` for the model.

## Build and test

```powershell
.\build.ps1          # configure if needed, build Release, run tests, install
```

CMake is **not on PATH**. Use `C:\Program Files\CMake\bin\cmake.exe` if invoking it
directly. Generator `Visual Studio 17 2022 -A x64`. `JUCE/` is a junction to
`../transient-plugin/JUCE` (gitignored; CI fetches the pinned tag).

**Run `OrganTest.exe` after every change to the engine or processor.**
`OrganTest.exe --snapshot out.png [preset]` renders the editor, for layout checks.

Installing fails while a host has the plugin open. Ask for the host to be closed rather
than retrying.

Releases follow the other Simple plugins: bump `project(... VERSION ...)`, write
`RELEASE_NOTES.md` (the workflow reads it), tag `v*` and push the tag.

## Conventions

- JUCE house style: `juce::` qualified, no `using namespace`, Allman braces, space before
  the argument paren, 4 spaces.
- Keep `juce_recommended_warning_flags` clean.
- Audio-thread code allocates nothing and builds no `juce::String`: parameters are read
  through the cached `Params` pointers. Only `prepare` allocates.
- Colours live in `Palette` functions.
- Tests set every setting they depend on explicitly. Processor tests call
  `setRateAndBufferSizeDetails` before `prepareToPlay`, as hosts do.

## Invariants: do not "simplify" these away

- **Everything is per sample** except filter coefficients and the reverb parameters,
  which are per block. MIDI is applied at its sample position. `testBlockSizeIndependence`
  pins it (ragged blocks == 1024, and larger-than-prepared blocks are split).
- **Smoothed controls land exactly on their targets**, and the first block after a reset
  starts at its settings: Depth 0 must be bit-identical left and right.
- **The master phase wraps at 2 cycles**, so the 0.5× and 1.5× partials stay continuous.
- **The limiter never lets a peak through**: the release step comes before the ceiling
  check.
- **The click noise is seeded** (`0x0e9a`), so renders repeat.
- Parameter IDs (`bar_sub` … `bar_8`, `attack`, …) are stored in projects: never rename
  them. Never change the `CLAP_ID` or `PLUGIN_CODE` (`Sorg`).

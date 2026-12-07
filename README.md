# Simple Organ

A polyphonic drawbar organ (VST3 + CLAP, JUCE 9), rebuilt from scratch after a 32-bit
SynthEdit VST2 that no modern host loads. Its own code, name and look; the sound and
controls follow the original's layout.

![editor](docs/editor.png)

## The model

Each voice sums sine partials at the nine drawbar ratios, locked to one master phase
(it wraps every two cycles, so the 0.5× sub and 1.5× fifth stay whole):

| Drawbar | Sub | 1st | P5th | 2nd | 3rd | 4th | 5th | 6th | 8th |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Ratio | 0.5 | 1 | 1.5 | 2 | 3 | 4 | 5 | 6 | 8 |
| Footage | 16' | 8' | 5⅓' | 4' | 2⅔' | 2' | 1⅗' | 1⅓' | 1' |

One drawbar at full is 0.2 peak. Partials fade out between 0.4 and 0.45 of the sample
rate instead of aliasing. 24 voices; the same key retriggers its own voice with phase and
level carried on (no click); a stolen voice is the quietest releasing one, else the oldest.

Per voice: **ADSR** (linear attack; decay and release exponential, about −43 dB over
their time), **Shape** (a sine wavefolder blended in), **Click** (band-passed noise,
about 2 ms, on key down and softer on key up).

Then on the mix:

1. **Bright**: a 2-pole low-pass from 300 Hz to 20 kHz (log).
2. **Drive**: tanh, level-compensated by √gain, blended in over the first 3 dB.
3. **Motion**: rotary-style. Left and right read a delay line at opposite points of a
   sine (up to 2 ms) and their levels swing opposite ways (up to 30%). Speed changes
   ramp over about 0.7 s, like a rotor. The mod wheel adds to Depth. At Depth 0 both
   sides read the newest sample, so it is exactly dry.
4. **Pan**: balance, unity at the centre.
5. **Reverb**: `juce::Reverb` on a copy, mixed back as dry × (1 − Mix/2) + wet × Mix.
   **Gate** follows the dry sound: once it has been quiet (under −50 dB) for the hold
   time (1 s at 1%, 20 ms at 100%), the tail is cut over 10 ms.
6. **Volume**, then **Limit**: up to 18 dB of push into a −0.3 dBFS ceiling with
   instant attack and 80 ms release, so nothing passes the ceiling.

## Build

```powershell
.\build.ps1          # configure if needed, build Release, run tests, install
```

`OrganTest.exe --snapshot out.png [preset]` renders the editor.

License: AGPLv3 (JUCE).

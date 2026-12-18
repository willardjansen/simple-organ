# Simple Organ: installing

A polyphonic drawbar organ with funky extras: key click, wavefolding Shape, drive,
rotary-style Motion, gated reverb and a limiter.

---

## Install

### Windows

Unzip and put `Simple Organ.vst3` in:

```
C:\Program Files\Common Files\VST3\
```

For **Bitwig** (and Reaper, Studio One and other CLAP hosts), you can use
`Simple Organ.clap` instead. Put it in:

```
C:\Program Files\Common Files\CLAP\
```

Then rescan plugins in your DAW.

### macOS

The build is universal (Apple Silicon and Intel) and needs macOS 11 or later. It has not
been tested in a DAW on macOS yet. Unzip and put `Simple Organ.vst3` in:

```
/Library/Audio/Plug-Ins/VST3/
```

For CLAP hosts, put `Simple Organ.clap` in:

```
/Library/Audio/Plug-Ins/CLAP/
```

To install for your user only, use the same folders under `~/Library/Audio/Plug-Ins/`.

The build is not signed with a Developer ID or notarised, so macOS blocks a downloaded
copy and your DAW may report it as broken. Clear the quarantine flag once, in Terminal:

```
xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/Simple Organ.vst3"
xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/CLAP/Simple Organ.clap"
```

Then rescan plugins in your DAW.

---

## Basic use

Simple Organ is an **instrument**. Put it on an instrument track (Cubase) or a MIDI
track (Live, Bitwig) and play. The keyboard at the bottom of the window plays it too.

It responds to note on/off, pitch bend (±2 semitones), the mod wheel (adds Motion
depth), the sustain pedal and all-notes-off.


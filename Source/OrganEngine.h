/*
    Simple Organ -- a drawbar organ with funky extras.
    Copyright (C) 2026 Willard Jansen

    This program is free software: you can redistribute it and/or modify it under the
    terms of the GNU Affero General Public License as published by the Free Software
    Foundation, either version 3 of the License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful, but WITHOUT ANY
    WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
    PARTICULAR PURPOSE. See the GNU Affero General Public License for more details.

    You should have received a copy of the GNU Affero General Public License along with
    this program. If not, see <https://www.gnu.org/licenses/>.
*/

#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <vector>

//==============================================================================
/** A polyphonic drawbar organ.

    Each voice sums sine partials at the drawbar ratios (a sub-octave, the fundamental,
    a fifth, then harmonics 2 to 8), all locked to one master phase so chords and
    retriggers never click. The voice goes through an ADSR, an optional key click and a
    wavefolding Shape. The mixed voices then go through Bright (a low-pass), Drive, a
    rotary-style Motion (opposed delay and level wobble on left and right), Pan, a
    reverb whose tail can be gated, Volume, and a peak Limit.

    Everything is per sample except the reverb and filter coefficients, which are per
    block from the block's settings. Not thread-safe: process() runs on the audio thread;
    prepare() allocates and nothing else does.
*/
class OrganEngine
{
public:
    static constexpr int numDrawbars = 9;
    static constexpr int numVoices = 24;

    /** Frequency of each drawbar as a multiple of the note's, in panel order. */
    static constexpr std::array<double, numDrawbars> ratios { 0.5, 1.0, 1.5, 2.0, 3.0, 4.0, 5.0, 6.0, 8.0 };

    struct Settings
    {
        std::array<float, numDrawbars> drawbars { 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
        float attackMs = 5.0f, decayMs = 300.0f, sustain = 1.0f, releaseMs = 60.0f;
        float bright = 0.75f;     // 0 to 1: low-pass from 300 Hz to fully open
        float click = 0.3f;       // 0 to 1
        float driveDb = 0.0f;     // 0 to 24
        float shape = 0.0f;       // 0 to 1: wavefolding
        float speedHz = 6.0f;     // motion rate
        float depth = 0.25f;      // 0 to 1
        float size = 0.5f, width = 1.0f, damp = 0.5f, gate = 0.0f, mix = 0.15f;
        float volumeDb = -6.0f;
        float pan = 0.0f;         // -1 to 1
        float limit = 0.2f;       // 0 to 1: drive into the limiter, 0 to 18 dB
    };

    static constexpr float ceiling = 0.966f;   // -0.3 dBFS

    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    /** Renders into buffer (1 or 2 channels), playing the MIDI at its sample positions:
        notes, pitch bend (±2 semitones), the mod wheel (adds Motion depth), the sustain
        pedal and all-notes-off. */
    void process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, const Settings&);

    /** Voices sounding, for the editor. */
    int getActiveVoices() const noexcept     { return activeVoices.load(); }

private:
    enum class Stage { off, attack, decay, sustain, release };

    struct Voice
    {
        int note = -1;
        bool held = false;           // key down
        bool sustained = false;      // key up, kept by the pedal
        Stage stage = Stage::off;
        double phase = 0.0;          // master phase, wraps at 2 cycles so 0.5x and 1.5x stay whole
        double level = 0.0;          // envelope
        double click = 0.0;          // key-click envelope
        float clickLow = 0.0f, clickHigh = 0.0f;
        long long age = 0;
    };

    void handle (const juce::MidiMessage&);
    void noteOn (int note);
    void noteOff (int note);
    void renderSample (float& left, float& right);
    float voiceSample (Voice&);

    double rate = 48000.0;
    Settings settings;

    std::array<Voice, numVoices> voices {};
    long long noteCounter = 0;
    bool pedal = false;
    double bend = 0.0;               // semitones
    double modWheel = 0.0;           // 0 to 1

    // Per-sample smoothed controls.
    std::array<double, numDrawbars> drawbarNow {};
    double driveNow = 0.0, shapeNow = 0.0, depthNow = 0.0, speedNow = 6.0, volumeNow = 0.5, panNow = 0.0, limitNow = 0.0;
    bool fresh = true;               // the first block after reset starts at its settings, not gliding to them
    double smooth = 0.001;           // per-sample coefficient for 20 ms
    double speedSmooth = 0.0001;     // slower, so speed changes ramp like a rotor

    // Envelope rates, per block.
    double attackStep = 0.0, decayCoeff = 0.0, releaseCoeff = 0.0;

    std::vector<float> sineTable;

    // Bright: a 2-pole SVF low-pass, coefficients per block.
    float ic1 = 0.0f, ic2 = 0.0f;
    float lpA1 = 1.0f, lpA2 = 0.0f, lpA3 = 0.0f;

    // Motion.
    std::vector<float> delayLine;    // mono, the mixed voices after drive
    int delayMask = 0, delayWrite = 0;
    double motionPhase = 0.0;

    // Reverb, run on a copy so the tail can be gated.
    juce::Reverb reverb;
    juce::AudioBuffer<float> wet;
    double gateFollower = 0.0, gateGain = 1.0;
    int gateHold = 0;

    double limiterGain = 1.0;

    juce::Random noise { 0x0e9a };    // fixed, so renders repeat

    std::atomic<int> activeVoices { 0 };
};

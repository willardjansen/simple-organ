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

/*
    Headless harness: drives the engine directly, and the processor for parameters,
    presets, MIDI and state. Run the OrganTest target; exit code 0 == pass.

        OrganTest                    run the tests
        OrganTest --snapshot a.png   render the editor, for layout checks

    Unless a test says otherwise: 48 kHz, note 69 (A4, 440 Hz).
*/

#include "../Source/OrganEngine.h"
#include "../Source/PluginEditor.h"
#include "../Source/PluginProcessor.h"
#include "../Source/Presets.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <cmath>
#include <iostream>
#include <vector>

namespace
{

constexpr double sr = 48000.0;
constexpr int ms = 48;

int failures = 0;

void check (bool condition, const juce::String& what)
{
    std::cout << (condition ? "  [ok]   " : "  [FAIL] ") << what << std::endl;

    if (! condition)
        ++failures;
}

void section (const char* name)
{
    std::cout << std::endl << name << std::endl;
}

using Settings = OrganEngine::Settings;

/** One drawbar, nothing else: no click, no effects, no limiter, unity volume. */
Settings plain (int drawbar = 1)
{
    Settings s;
    s.drawbars.fill (0.0f);
    s.drawbars[(size_t) drawbar] = 1.0f;
    s.attackMs = 1.0f;
    s.releaseMs = 5.0f;
    s.click = 0.0f;
    s.bright = 1.0f;
    s.driveDb = 0.0f;
    s.shape = 0.0f;
    s.depth = 0.0f;
    s.mix = 0.0f;
    s.limit = 0.0f;
    s.volumeDb = 0.0f;
    return s;
}

struct Event
{
    int position;
    juce::MidiMessage message;
};

Event on (int pos, int note = 69)   { return { pos, juce::MidiMessage::noteOn (1, note, (juce::uint8) 100) }; }
Event off (int pos, int note = 69)  { return { pos, juce::MidiMessage::noteOff (1, note) }; }

/** Renders `length` samples in blocks of `block` (0 == ragged). */
juce::AudioBuffer<float> render (OrganEngine& engine, const Settings& s, int length, const std::vector<Event>& events,
                                 int block = 512)
{
    juce::AudioBuffer<float> out (2, length);
    out.clear();

    static const int ragged[] = { 1, 37, 512, 3, 129, 1000, 64, 7 };
    int start = 0, r = 0;

    while (start < length)
    {
        const auto n = juce::jmin (length - start, block > 0 ? block : ragged[r++ % 8]);
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, start, n);
        juce::MidiBuffer midi;

        for (const auto& e : events)
            if (e.position >= start && e.position < start + n)
                midi.addEvent (e.message, e.position - start);

        engine.process (view, midi, s);
        start += n;
    }

    return out;
}

juce::AudioBuffer<float> play (const Settings& s, int length, const std::vector<Event>& events, int block = 512)
{
    OrganEngine engine;
    engine.prepare (sr, 1024);
    return render (engine, s, length, events, block);
}

float pitchOf (const juce::AudioBuffer<float>& b, int from, int to)
{
    const auto* d = b.getReadPointer (0);
    auto crossings = 0;

    for (int i = from + 1; i < to; ++i)
        if ((d[i - 1] < 0.0f) != (d[i] < 0.0f))
            ++crossings;

    return (float) crossings * 0.5f * (float) sr / (float) (to - from);
}

float peakOf (const juce::AudioBuffer<float>& b, int from, int to)
{
    auto p = 0.0f;

    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        p = juce::jmax (p, b.getMagnitude (ch, from, to - from));

    return p;
}

float rmsOf (const juce::AudioBuffer<float>& b, int from, int to)
{
    return b.getRMSLevel (0, from, to - from);
}

float largestStep (const juce::AudioBuffer<float>& b, int from, int to)
{
    auto step = 0.0f;

    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        const auto* d = b.getReadPointer (ch);

        for (int i = from + 1; i < to; ++i)
            step = juce::jmax (step, std::abs (d[i] - d[i - 1]));
    }

    return step;
}

bool finite (const juce::AudioBuffer<float>& b)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (ch, i)))
                return false;

    return true;
}

bool same (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, float tolerance = 0.0f)
{
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < a.getNumSamples(); ++i)
            if (std::abs (a.getSample (ch, i) - b.getSample (ch, i)) > tolerance)
                return false;

    return true;
}

//==============================================================================
void testSilenceWithoutNotes()
{
    section ("Silence without notes");
    const auto out = play (Settings {}, 48000, {});
    check (peakOf (out, 0, 48000) == 0.0f, "no notes, no sound, effects and all");
}

void testDrawbarPitches()
{
    section ("Drawbar pitches");

    const float expected[] = { 220.0f, 440.0f, 660.0f, 880.0f, 1320.0f, 1760.0f, 2200.0f, 2640.0f, 3520.0f };

    for (int k = 0; k < OrganEngine::numDrawbars; ++k)
    {
        const auto out = play (plain (k), 48000, { on (0) });
        const auto hz = pitchOf (out, 4800, 43200);
        check (std::abs (hz - expected[k]) < expected[k] * 0.01f,
               "drawbar " + juce::String (k) + " plays " + juce::String (expected[k], 0) + " Hz (" + juce::String (hz, 1) + ")");
    }

    const auto level = peakOf (play (plain (1), 24000, { on (0) }), 4800, 24000);
    check (level > 0.19f && level < 0.205f, "one drawbar at full peaks at 0.2 (" + juce::String (level, 3) + ")");
}

void testEnvelope()
{
    section ("Envelope");

    auto s = plain (1);
    s.releaseMs = 100.0f;
    const auto out = play (s, 48000, { on (0), off (12000) });
    check (peakOf (out, 6000, 12000) > 0.19f, "full level while held");
    check (peakOf (out, 12000 + 100 * ms, 12000 + 110 * ms) < 0.2f * 0.012f, "down by about 40 dB one Release later");
    check (peakOf (out, 12000 + 300 * ms, 48000) == 0.0f, "then silent");

    auto stab = plain (1);
    stab.decayMs = 100.0f;
    stab.sustain = 0.25f;
    const auto st = play (stab, 24000, { on (0) });
    const auto held = peakOf (st, 12000, 24000);
    check (held > 0.045f && held < 0.055f, "Decay falls to Sustain 25% (" + juce::String (held, 3) + ")");

    auto slow = plain (1);
    slow.attackMs = 200.0f;
    const auto sl = play (slow, 24000, { on (0) });
    check (peakOf (sl, 0, 50 * ms) < 0.06f && peakOf (sl, 200 * ms, 240 * ms) > 0.19f, "Attack ramps up over its time");

    check (largestStep (play (plain (1), 24000, { on (0) }), 0, 24000) < 0.05f, "starts without a click");
    check (largestStep (play (plain (1), 48000, { on (0), off (6000), on (6500), off (12000), on (12100) }), 0, 48000) < 0.05f,
           "retriggering the same key during its release never clicks");
}

void testClick()
{
    section ("Key click");

    auto s = plain (1);
    s.click = 1.0f;
    const auto clicked = play (s, 4800, { on (0) });
    const auto clean = play (plain (1), 4800, { on (0) });

    juce::AudioBuffer<float> diff (2, 4800);
    diff.makeCopyOf (clicked);
    diff.addFrom (0, 0, clean, 0, 0, 4800, -1.0f);
    diff.addFrom (1, 0, clean, 1, 0, 4800, -1.0f);

    check (peakOf (diff, 0, 2 * ms) > 0.02f, "a tick on the key going down");
    check (peakOf (diff, 20 * ms, 4800) < 1.0e-4f, "gone within 20 ms");
}

void testPolyphonyAndControllers()
{
    section ("Polyphony and controllers");

    std::vector<Event> many;

    for (int n = 0; n < 40; ++n)
        many.push_back (on (n * 100, 40 + n));

    auto loud = plain (1);
    loud.limit = 1.0f;
    const auto chord = play (loud, 24000, many);
    check (finite (chord), "40 notes on 24 voices: stealing stays finite");
    check (peakOf (chord, 0, 24000) <= OrganEngine::ceiling + 1.0e-4f, "Limit keeps a huge chord under the ceiling ("
           + juce::String (peakOf (chord, 0, 24000), 3) + ")");

    OrganEngine engine;
    engine.prepare (sr, 1024);
    render (engine, plain (1), 4800, many);
    check (engine.getActiveVoices() == OrganEngine::numVoices, "all 24 voices in use");

    const auto bent = play (plain (1), 48000, { { 0, juce::MidiMessage::pitchWheel (1, 16383) }, on (0) });
    const auto hz = pitchOf (bent, 4800, 43200);
    check (std::abs (hz - 493.9f) < 5.0f, "pitch bend all the way up is +2 semitones (" + juce::String (hz, 1) + ")");

    const auto pedal = play (plain (1), 48000, { { 0, juce::MidiMessage::controllerEvent (1, 64, 127) }, on (0), off (6000),
                                                 { 30000, juce::MidiMessage::controllerEvent (1, 64, 0) } });
    check (peakOf (pedal, 20000, 29000) > 0.19f, "the sustain pedal holds a released key");
    check (peakOf (pedal, 34000, 48000) == 0.0f, "and lets it go with the pedal");
}

void testMotion()
{
    section ("Motion");

    const auto still = play (plain (1), 24000, { on (0) });
    auto equal = true;

    for (int i = 0; i < 24000; ++i)
        equal = equal && still.getSample (0, i) == still.getSample (1, i);

    check (equal, "Depth 0: left and right are identical");

    auto s = plain (1);
    s.depth = 1.0f;
    const auto moving = play (s, 48000, { on (0) });
    check (std::abs (rmsOf (moving, 4800, 48000) - moving.getRMSLevel (1, 4800, 43200)) < 0.05f
           && ! same (moving, still), "Depth 100%: left and right move apart");

    const auto pitch = pitchOf (moving, 4800, 43200);
    check (std::abs (pitch - 440.0f) < 3.0f, "and it wavers around the true pitch (" + juce::String (pitch, 1) + ")");

    const auto wheel = play (plain (1), 24000, { { 0, juce::MidiMessage::controllerEvent (1, 1, 127) }, on (0) });
    check (! same (wheel, still, 1.0e-3f), "the mod wheel adds motion");
}

void testReverbGate()
{
    section ("Reverb and Gate");

    auto s = plain (1);
    s.mix = 1.0f;
    s.size = 0.9f;
    const auto ringing = play (s, 96000, { on (0), off (12000) });
    s.gate = 0.9f;
    const auto gated = play (s, 96000, { on (0), off (12000) });

    const auto tail = rmsOf (ringing, 24000, 48000), cut = rmsOf (gated, 24000, 48000);
    check (tail > 1.0e-3f, "the reverb rings on after the note (" + juce::String (tail, 4) + ")");
    check (cut < tail * 0.01f, "Gate cuts the tail off (" + juce::String (cut, 6) + ")");
    check (largestStep (gated, 0, 96000) < 0.1f, "without a click");
}

void testDriveShapeAndExtremes()
{
    section ("Drive, Shape and extremes");

    auto driven = plain (1);
    driven.driveDb = 18.0f;
    auto folded = plain (1);
    folded.shape = 1.0f;
    const auto clean = play (plain (1), 24000, { on (0) });

    check (! same (play (driven, 24000, { on (0) }), clean, 0.01f), "Drive changes the sound");
    check (! same (play (folded, 24000, { on (0) }), clean, 0.01f), "Shape changes the sound");

    Settings wild;
    wild.drawbars.fill (1.0f);
    wild.driveDb = 24.0f;
    wild.shape = 1.0f;
    wild.click = 1.0f;
    wild.depth = 1.0f;
    wild.speedHz = 10.0f;
    wild.mix = 1.0f;
    wild.size = 1.0f;
    wild.gate = 1.0f;
    wild.volumeDb = 6.0f;
    wild.limit = 1.0f;

    std::vector<Event> chord;

    for (int n = 24; n <= 108; n += 7)
        chord.push_back (on (100, n));

    const auto out = play (wild, 96000, chord, 0);
    check (finite (out) && peakOf (out, 0, 96000) <= OrganEngine::ceiling + 1.0e-4f, "everything at full stays finite and under the ceiling");
}

void testBlockSizeIndependence()
{
    section ("Block size independence");

    Settings s;   // the defaults: click, motion, reverb and limiter all on
    s.gate = 0.5f;
    const std::vector<Event> events { on (100), on (5000, 64), off (30000), off (40000, 64), on (50000, 72) };
    check (same (play (s, 96000, events, 0), play (s, 96000, events, 1024), 1.0e-6f), "ragged blocks == 1024");

    OrganEngine engine;
    engine.prepare (sr, 64);
    const auto big = render (engine, s, 96000, events, 4096);
    check (same (big, play (s, 96000, events, 1024), 1.0e-6f), "blocks larger than prepared are split, not overrun");
}

//==============================================================================
void prepare (SimpleOrganAudioProcessor& p, int block = 512)
{
    p.setRateAndBufferSizeDetails (sr, block);
    p.prepareToPlay (sr, block);
}

void testProcessor()
{
    section ("Processor");

    SimpleOrganAudioProcessor p;
    prepare (p);

    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
    auto peak = 0.0f;

    for (int b = 0; b < 40; ++b)
    {
        buffer.clear();
        p.processBlock (buffer, midi);
        midi.clear();
        peak = juce::jmax (peak, buffer.getMagnitude (0, 512));
    }

    check (peak > 0.05f && peak <= OrganEngine::ceiling, "a MIDI note plays (peak " + juce::String (peak, 3) + ")");

    p.keyboardState.noteOn (1, 64, 1.0f);
    buffer.clear();
    p.processBlock (buffer, midi);
    check (p.getActiveVoices() == 2, "the editor keyboard plays too");
}

void testPresets()
{
    section ("Presets");

    for (int i = 0; i < Presets::count(); ++i)
    {
        SimpleOrganAudioProcessor p;
        prepare (p);
        p.setCurrentProgram (i);

        juce::AudioBuffer<float> buffer (2, 512);
        auto peak = 0.0f;
        auto ok = true;

        for (int b = 0; b < 200; ++b)
        {
            juce::MidiBuffer midi;

            if (b == 0)
                for (int n : { 48, 55, 60, 64, 67 })
                    midi.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0);

            if (b == 100)
                for (int n : { 48, 55, 60, 64, 67 })
                    midi.addEvent (juce::MidiMessage::noteOff (1, n), 0);

            buffer.clear();
            p.processBlock (buffer, midi);
            peak = juce::jmax (peak, buffer.getMagnitude (0, 512), buffer.getMagnitude (1, 512));
            ok = ok && finite (buffer);
        }

        check (ok && peak > 0.05f && peak <= 1.0f, Presets::name (i) + ": a chord plays, peak " + juce::String (peak, 2));
    }
}

void testStateRoundTrip()
{
    section ("State");

    SimpleOrganAudioProcessor a;
    a.setCurrentProgram (3);
    a.apvts.getParameter ("bar_6")->setValueNotifyingHost (0.42f);

    juce::MemoryBlock state;
    a.getStateInformation (state);

    SimpleOrganAudioProcessor b;
    b.setStateInformation (state.getData(), (int) state.getSize());

    check (b.getCurrentProgram() == 3, "the preset comes back");
    check (std::abs (b.apvts.getParameter ("bar_6")->getValue() - 0.42f) < 0.01f, "and so do the drawbars");
}

int snapshot (const juce::File& file, int preset)
{
    SimpleOrganAudioProcessor p;
    prepare (p);

    if (preset > 0)
        p.setCurrentProgram (preset);

    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat().writeImageToStream (image, out);
    std::cout << "wrote " << file.getFullPathName() << std::endl;
    return 0;
}

} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;

    if (argc >= 3 && juce::String (argv[1]) == "--snapshot")
        return snapshot (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]),
                         argc >= 4 ? juce::String (argv[3]).getIntValue() : 0);

    testSilenceWithoutNotes();
    testDrawbarPitches();
    testEnvelope();
    testClick();
    testPolyphonyAndControllers();
    testMotion();
    testReverbGate();
    testDriveShapeAndExtremes();
    testBlockSizeIndependence();

    testProcessor();
    testPresets();
    testStateRoundTrip();

    std::cout << std::endl << (failures == 0 ? "All tests passed." : juce::String (failures) + " test(s) FAILED.")
              << std::endl;

    return failures == 0 ? 0 : 1;
}

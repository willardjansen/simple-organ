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

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

namespace
{
    using Attributes = juce::AudioParameterFloatAttributes;

    juce::String signedDb (float v, int)       { return (v > 0.04f ? "+" : "") + juce::String (v, 1) + " dB"; }
    juce::String plainDb (float v, int)        { return juce::String (v, 1) + " dB"; }
    juce::String percent (float v, int)        { return juce::String (juce::roundToInt (v)) + "%"; }
    juce::String hertz (float v, int)          { return juce::String (v, 2) + " Hz"; }

    juce::String milliseconds (float v, int)
    {
        return v < 10.0f ? juce::String (v, 1) + " ms"
             : v < 1000.0f ? juce::String (juce::roundToInt (v)) + " ms"
                           : juce::String (v / 1000.0f, 2) + " s";
    }

    juce::String panText (float v, int)
    {
        const auto r = juce::roundToInt (v);
        return r == 0 ? juce::String ("C") : juce::String (std::abs (r)) + (r < 0 ? "L" : "R");
    }

    juce::String volumeText (float v, int max) { return v <= -59.9f ? juce::String ("-inf") : signedDb (v, max); }

    juce::NormalisableRange<float> skewed (float lo, float hi, float centre, float step = 0.0f)
    {
        juce::NormalisableRange<float> r (lo, hi, step);
        r.setSkewForCentre (centre);
        return r;
    }

    std::unique_ptr<juce::AudioParameterFloat> floatParam (const juce::String& id, const juce::String& name,
                                                           juce::NormalisableRange<float> range, float def,
                                                           juce::String (*text) (float, int))
    {
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, range, def,
                                                            Attributes().withStringFromValueFunction (text));
    }

    const char* const drawbarIds[OrganEngine::numDrawbars] =
        { "bar_sub", "bar_1", "bar_p5", "bar_2", "bar_3", "bar_4", "bar_5", "bar_6", "bar_8" };

    const char* const drawbarNames[OrganEngine::numDrawbars] =
        { "Sub", "1st", "P5th", "2nd", "3rd", "4th", "5th", "6th", "8th" };

    // The classic 88 8000 000 registration: sub, fundamental and fifth.
    const float drawbarDefaults[OrganEngine::numDrawbars] = { 100.0f, 100.0f, 100.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
}

const char* SimpleOrganAudioProcessor::drawbarId (int index)
{
    return drawbarIds[juce::jlimit (0, OrganEngine::numDrawbars - 1, index)];
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout SimpleOrganAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    const juce::NormalisableRange<float> pct { 0.0f, 100.0f, 1.0f };

    {
        auto g = std::make_unique<juce::AudioProcessorParameterGroup> ("drawbars", "Drawbars", " | ");

        for (int i = 0; i < OrganEngine::numDrawbars; ++i)
            g->addChild (floatParam (drawbarIds[i], juce::String ("Drawbar ") + drawbarNames[i], pct, drawbarDefaults[i], percent));

        layout.add (std::move (g));
    }

    {
        auto g = std::make_unique<juce::AudioProcessorParameterGroup> ("env", "Envelope", " | ");
        g->addChild (floatParam ("attack", "Attack", skewed (1.0f, 2000.0f, 60.0f), 5.0f, milliseconds));
        g->addChild (floatParam ("decay", "Decay", skewed (10.0f, 5000.0f, 400.0f), 300.0f, milliseconds));
        g->addChild (floatParam ("sustain", "Sustain", pct, 100.0f, percent));
        g->addChild (floatParam ("release", "Release", skewed (5.0f, 5000.0f, 300.0f), 60.0f, milliseconds));
        layout.add (std::move (g));
    }

    {
        auto g = std::make_unique<juce::AudioProcessorParameterGroup> ("tone", "Tone", " | ");
        g->addChild (floatParam ("bright", "Bright", pct, 75.0f, percent));
        g->addChild (floatParam ("click", "Click", pct, 30.0f, percent));
        g->addChild (floatParam ("drive", "Drive", { 0.0f, 24.0f, 0.1f }, 0.0f, plainDb));
        g->addChild (floatParam ("shape", "Shape", pct, 0.0f, percent));
        layout.add (std::move (g));
    }

    {
        auto g = std::make_unique<juce::AudioProcessorParameterGroup> ("motion", "Motion", " | ");
        g->addChild (floatParam ("speed", "Speed", skewed (0.3f, 10.0f, 2.0f, 0.01f), 6.0f, hertz));
        g->addChild (floatParam ("depth", "Depth", pct, 25.0f, percent));
        layout.add (std::move (g));
    }

    {
        auto g = std::make_unique<juce::AudioProcessorParameterGroup> ("reverb", "Reverb", " | ");
        g->addChild (floatParam ("size", "Size", pct, 50.0f, percent));
        g->addChild (floatParam ("width", "Width", pct, 100.0f, percent));
        g->addChild (floatParam ("damp", "Damp", pct, 50.0f, percent));
        g->addChild (floatParam ("gate", "Gate", pct, 0.0f, percent));
        g->addChild (floatParam ("mix", "Mix", pct, 15.0f, percent));
        layout.add (std::move (g));
    }

    {
        auto g = std::make_unique<juce::AudioProcessorParameterGroup> ("output", "Output", " | ");
        g->addChild (floatParam ("volume", "Volume", { -60.0f, 6.0f, 0.1f }, -6.0f, volumeText));
        g->addChild (floatParam ("pan", "Pan", { -100.0f, 100.0f, 1.0f }, 0.0f, panText));
        g->addChild (floatParam ("limit", "Limit", pct, 20.0f, percent));
        layout.add (std::move (g));
    }

    return layout;
}

//==============================================================================
SimpleOrganAudioProcessor::SimpleOrganAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    auto raw = [this] (const juce::String& id)
    {
        auto* p = apvts.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    };

    auto& p = params;

    for (size_t i = 0; i < (size_t) OrganEngine::numDrawbars; ++i)
        p.drawbars[i] = raw (drawbarIds[i]);

    p.attack  = raw ("attack");
    p.decay   = raw ("decay");
    p.sustain = raw ("sustain");
    p.release = raw ("release");
    p.bright  = raw ("bright");
    p.click   = raw ("click");
    p.drive   = raw ("drive");
    p.shape   = raw ("shape");
    p.speed   = raw ("speed");
    p.depth   = raw ("depth");
    p.size    = raw ("size");
    p.width   = raw ("width");
    p.damp    = raw ("damp");
    p.gate    = raw ("gate");
    p.mix     = raw ("mix");
    p.volume  = raw ("volume");
    p.pan     = raw ("pan");
    p.limit   = raw ("limit");
}

bool SimpleOrganAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto main = layouts.getMainOutputChannelSet();
    return main == juce::AudioChannelSet::mono() || main == juce::AudioChannelSet::stereo();
}

void SimpleOrganAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    keyboardState.reset();
}

void SimpleOrganAudioProcessor::reset()
{
    engine.reset();
}

OrganEngine::Settings SimpleOrganAudioProcessor::readSettings() const
{
    auto v = [] (Raw r) { return r->load(); };
    const auto& p = params;

    OrganEngine::Settings s;

    for (size_t i = 0; i < (size_t) OrganEngine::numDrawbars; ++i)
        s.drawbars[i] = v (p.drawbars[i]) * 0.01f;

    s.attackMs = v (p.attack);
    s.decayMs = v (p.decay);
    s.sustain = v (p.sustain) * 0.01f;
    s.releaseMs = v (p.release);
    s.bright = v (p.bright) * 0.01f;
    s.click = v (p.click) * 0.01f;
    s.driveDb = v (p.drive);
    s.shape = v (p.shape) * 0.01f;
    s.speedHz = v (p.speed);
    s.depth = v (p.depth) * 0.01f;
    s.size = v (p.size) * 0.01f;
    s.width = v (p.width) * 0.01f;
    s.damp = v (p.damp) * 0.01f;
    s.gate = v (p.gate) * 0.01f;
    s.mix = v (p.mix) * 0.01f;
    s.volumeDb = v (p.volume) <= -59.9f ? -200.0f : v (p.volume);
    s.pan = v (p.pan) * 0.01f;
    s.limit = v (p.limit) * 0.01f;
    return s;
}

void SimpleOrganAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    // Notes clicked on the editor's keyboard join the host's.
    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);

    engine.process (buffer, midi, readSettings());
    midi.clear();
}

//==============================================================================
int SimpleOrganAudioProcessor::getNumPrograms()
{
    return Presets::count();
}

void SimpleOrganAudioProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, Presets::count()))
        return;

    currentPreset = index;
    Presets::apply (apvts, index);

    // Without this, a preset picked in the plugin's own menu leaves the host's preset
    // field showing the previous one (seen in Cubase).
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

const juce::String SimpleOrganAudioProcessor::getProgramName (int index)
{
    return Presets::name (index);
}

//==============================================================================
juce::AudioProcessorEditor* SimpleOrganAudioProcessor::createEditor()
{
    return new SimpleOrganAudioProcessorEditor (*this);
}

void SimpleOrganAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SimpleOrganAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            currentPreset = juce::jlimit (0, Presets::count() - 1, (int) state.getProperty ("preset", 0));
            apvts.replaceState (state);
        }
    }
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SimpleOrganAudioProcessor();
}

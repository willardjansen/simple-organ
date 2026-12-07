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

#include "OrganEngine.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <atomic>

//==============================================================================
/** An instrument: MIDI plays a drawbar organ. The editor's keyboard plays it too. */
class SimpleOrganAudioProcessor final : public juce::AudioProcessor
{
public:
    /** Parameter IDs of the drawbars, in panel order. Stored in projects: never rename. */
    static const char* drawbarId (int index);

    SimpleOrganAudioProcessor();
    ~SimpleOrganAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    bool isBusesLayoutSupported (const BusesLayout&) const override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                            { return true; }

    const juce::String getName() const override                { return JucePlugin_Name; }

    bool acceptsMidi() const override                          { return true; }
    bool producesMidi() const override                         { return false; }
    bool isMidiEffect() const override                         { return false; }
    double getTailLengthSeconds() const override               { return 5.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override                           { return currentPreset; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==============================================================================
    OrganEngine::Settings readSettings() const;
    int getActiveVoices() const noexcept                       { return engine.getActiveVoices(); }

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Looked up once, so the audio thread never builds an ID string.
    using Raw = std::atomic<float>*;

    struct Params
    {
        std::array<Raw, OrganEngine::numDrawbars> drawbars;
        Raw attack, decay, sustain, release;
        Raw bright, click, drive, shape;
        Raw speed, depth;
        Raw size, width, damp, gate, mix;
        Raw volume, pan, limit;
    };

    Params params {};
    OrganEngine engine;
    int currentPreset = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SimpleOrganAudioProcessor)
};

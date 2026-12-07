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

#include "PluginProcessor.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <memory>
#include <vector>

namespace Palette
{
    inline juce::Colour background()  { return juce::Colour (0xff17151a); }
    inline juce::Colour panel()       { return juce::Colour (0xff25222a); }
    inline juce::Colour well()        { return juce::Colour (0xff0f0e12); }
    inline juce::Colour accent()      { return juce::Colour (0xffe0a040); }
    inline juce::Colour tone()        { return juce::Colour (0xffe8645a); }
    inline juce::Colour motion()      { return juce::Colour (0xff4fb8e8); }
    inline juce::Colour space()       { return juce::Colour (0xff9b7be0); }
    inline juce::Colour neutral()     { return juce::Colour (0xff8fa3b3); }
    inline juce::Colour textDim()     { return juce::Colour (0xff9aa4ad); }

    // Drawbar tabs in the traditional colours: brown for the sub and fifth, white for
    // the octaves, black for the rest.
    inline juce::Colour barBrown()    { return juce::Colour (0xff8a5a36); }
    inline juce::Colour barWhite()    { return juce::Colour (0xffe8e2d4); }
    inline juce::Colour barBlack()    { return juce::Colour (0xff3a363e); }
}

//==============================================================================
/** One drawbar: a vertical slider drawn as a pull-out bar with its footage. */
class DrawbarLook final : public juce::LookAndFeel_V4
{
public:
    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float minSliderPos, float maxSliderPos, juce::Slider::SliderStyle, juce::Slider&) override;
};

//==============================================================================
class SimpleOrganAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                              private juce::Timer
{
public:
    explicit SimpleOrganAudioProcessorEditor (SimpleOrganAudioProcessor&);
    ~SimpleOrganAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    struct Knob
    {
        juce::Slider slider;
        juce::Label caption;
        std::unique_ptr<SliderAttachment> attachment;
    };

    Knob& addKnob (const juce::String& paramId, const juce::String& caption,
                   juce::Colour, const juce::String& tooltip);

    static void placeKnob (Knob&, juce::Rectangle<int>);
    void placeGrid (const std::vector<Knob*>&, juce::Rectangle<int> panel, int columns);

    void timerCallback() override;

    SimpleOrganAudioProcessor& processor;

    DrawbarLook drawbarLook;
    std::array<Knob, OrganEngine::numDrawbars> drawbars;
    std::array<juce::Label, OrganEngine::numDrawbars> footage;

    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<Knob*> envKnobs, toneKnobs, motionKnobs, reverbKnobs, outputKnobs;

    juce::ComboBox presetBox;
    juce::Label status;
    juce::MidiKeyboardComponent keyboard { processor.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard };

    juce::Rectangle<int> drawbarPanel, envPanel, tonePanel, motionPanel, reverbPanel, outputPanel;

    juce::TooltipWindow tooltips { this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SimpleOrganAudioProcessorEditor)
};

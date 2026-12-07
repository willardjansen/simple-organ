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

#include "PluginEditor.h"
#include "Presets.h"

namespace
{
    constexpr int knobWidth = 72;
    constexpr int knobHeight = 100;
    constexpr int barWidth = 52;
    constexpr int headerHeight = 26;
    constexpr int gap = 10;

    const char* const barNames[OrganEngine::numDrawbars] =
        { "Sub", "1st", "P5th", "2nd", "3rd", "4th", "5th", "6th", "8th" };

    // Organ footages, for anyone who thinks in them.
    const char* const barFootages[OrganEngine::numDrawbars] =
        { "16'", "8'", "5\xe2\x85\x93'", "4'", "2\xe2\x85\x94'", "2'", "1\xe2\x85\x97'", "1\xe2\x85\x93'", "1'" };

    const char* const barTips[OrganEngine::numDrawbars] = {
        "An octave below the note (16').",
        "The note itself (8'), the 1st harmonic.",
        "A fifth above the note (5 1/3'), the classic organ 'quint'.",
        "An octave up (4'), the 2nd harmonic.",
        "An octave and a fifth up (2 2/3'), the 3rd harmonic.",
        "Two octaves up (2'), the 4th harmonic.",
        "Two octaves and a major third up (1 3/5'), the 5th harmonic.",
        "Two octaves and a fifth up (1 1/3'), the 6th harmonic.",
        "Three octaves up (1'), the 8th harmonic: whistle and sparkle.",
    };

    juce::Colour barColour (int index)
    {
        switch (index)
        {
            case 0: case 2:          return Palette::barBrown();
            case 1: case 3: case 5: case 8: return Palette::barWhite();
            default:                 return Palette::barBlack();
        }
    }
}

//==============================================================================
void DrawbarLook::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                    float, float, juce::Slider::SliderStyle, juce::Slider& slider)
{
    const auto track = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
    const auto slot = track.withSizeKeepingCentre (18.0f, track.getHeight());

    g.setColour (Palette::well());
    g.fillRoundedRectangle (slot, 4.0f);

    // Nine steps, as on a real drawbar.
    g.setColour (juce::Colour (0xff3a3640));

    for (int step = 0; step <= 8; ++step)
    {
        const auto ty = track.getBottom() - (float) step / 8.0f * track.getHeight();
        g.drawHorizontalLine ((int) ty, slot.getRight() + 3.0f, slot.getRight() + (step % 4 == 0 ? 10.0f : 6.0f));
    }

    const auto colour = slider.findColour (juce::Slider::thumbColourId);

    // The shaft up to the tab, then the tab.
    const auto shaft = juce::Rectangle<float> (slot.getX() + 5.0f, sliderPos, slot.getWidth() - 10.0f, track.getBottom() - sliderPos);
    g.setColour (colour.withAlpha (0.35f));
    g.fillRect (shaft);

    const auto tab = juce::Rectangle<float> (track.getCentreX() - 15.0f, sliderPos - 9.0f, 30.0f, 18.0f);
    g.setColour (colour);
    g.fillRoundedRectangle (tab, 3.0f);
    g.setColour (juce::Colour (0xff8a8590));
    g.drawRoundedRectangle (tab, 3.0f, 1.0f);
    g.setColour (colour.getPerceivedBrightness() > 0.5f ? juce::Colours::black.withAlpha (0.35f)
                                                        : juce::Colours::white.withAlpha (0.25f));
    g.drawHorizontalLine ((int) tab.getCentreY(), tab.getX() + 5.0f, tab.getRight() - 5.0f);
}

//==============================================================================
SimpleOrganAudioProcessorEditor::SimpleOrganAudioProcessorEditor (SimpleOrganAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    // ---------------------------------------------------------------- header
    for (int i = 0; i < Presets::count(); ++i)
        presetBox.addItem (Presets::name (i), i + 1);

    presetBox.setSelectedId (processor.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.setTooltip ("Factory presets. Choosing one sets every control.");
    presetBox.onChange = [this]
    {
        if (presetBox.getSelectedId() > 0)
            processor.setCurrentProgram (presetBox.getSelectedId() - 1);
    };
    addAndMakeVisible (presetBox);

    status.setColour (juce::Label::textColourId, Palette::textDim());
    status.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (status);

    // ---------------------------------------------------------------- drawbars
    for (int i = 0; i < OrganEngine::numDrawbars; ++i)
    {
        auto& bar = drawbars[(size_t) i];
        const auto id = SimpleOrganAudioProcessor::drawbarId (i);

        bar.slider.setSliderStyle (juce::Slider::LinearVertical);
        bar.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 48, 18);
        bar.slider.setColour (juce::Slider::thumbColourId, barColour (i));
        bar.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        bar.slider.setLookAndFeel (&drawbarLook);
        bar.slider.setTooltip (juce::String (barTips[i]) + " Up is louder; double-click resets it.");
        addAndMakeVisible (bar.slider);
        bar.attachment = std::make_unique<SliderAttachment> (processor.apvts, id, bar.slider);

        if (auto* param = processor.apvts.getParameter (id))
            bar.slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));

        bar.caption.setText (barNames[i], juce::dontSendNotification);
        bar.caption.setJustificationType (juce::Justification::centred);
        bar.caption.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        addAndMakeVisible (bar.caption);

        auto& f = footage[(size_t) i];
        f.setText (juce::String::fromUTF8 (barFootages[i]), juce::dontSendNotification);
        f.setJustificationType (juce::Justification::centred);
        f.setFont (juce::FontOptions (11.0f));
        f.setColour (juce::Label::textColourId, Palette::textDim());
        addAndMakeVisible (f);
    }

    // ---------------------------------------------------------------- knobs
    const auto ac = Palette::accent();
    envKnobs = {
        &addKnob ("attack", "Attack", ac, "How long a note takes to reach full level. An organ is near zero."),
        &addKnob ("decay", "Decay", ac, "How long it then takes to fall to Sustain."),
        &addKnob ("sustain", "Sustain", ac, "The level held while the key is down. 100% is a plain organ; lower makes stabs and plucks."),
        &addKnob ("release", "Release", ac, "How long a note takes to fade after the key comes up."),
    };

    const auto tc = Palette::tone();
    toneKnobs = {
        &addKnob ("bright", "Bright", tc, "A low-pass on the whole organ. All the way up is fully open."),
        &addKnob ("click", "Click", tc, "The key click: a tick of noise as each key goes down (and a softer one as it comes up)."),
        &addKnob ("drive", "Drive", tc, "Overdrive, from warm to a dirty growl."),
        &addKnob ("shape", "Shape", tc, "Folds the waveform back on itself for strange, buzzy, vocal tones. 0% is a clean organ."),
    };

    const auto mc = Palette::motion();
    motionKnobs = {
        &addKnob ("speed", "Speed", mc, "Rate of the rotary wobble. Changes ramp like a spinning speaker: slow is chorale, fast is tremolo."),
        &addKnob ("depth", "Depth", mc, "How much it wobbles: pitch and level, opposite on left and right. The mod wheel adds to it."),
    };

    const auto sc = Palette::space();
    reverbKnobs = {
        &addKnob ("size", "Size", sc, "Room size and tail length."),
        &addKnob ("width", "Width", sc, "Stereo width of the reverb."),
        &addKnob ("damp", "Damp", sc, "How quickly the tail loses its highs."),
        &addKnob ("gate", "Gate", sc, "Cuts the tail off once you stop playing: further up is sooner. 0% lets it ring."),
        &addKnob ("mix", "Mix", sc, "How much reverb."),
    };

    const auto nc = Palette::neutral();
    outputKnobs = {
        &addKnob ("volume", "Volume", nc, "Output level."),
        &addKnob ("pan", "Pan", nc, "Left to right."),
        &addKnob ("limit", "Limit", nc, "Pushes the organ into a limiter, up to 18 dB: louder, denser, squashed. The output never goes past -0.3 dB while it is on."),
    };

    // ---------------------------------------------------------------- keyboard
    keyboard.setAvailableRange (24, 108);
    keyboard.setLowestVisibleKey (36);
    keyboard.setKeyWidth (16.0f);
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, Palette::accent());
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, Palette::accent().withAlpha (0.4f));
    keyboard.setWantsKeyboardFocus (false);
    addAndMakeVisible (keyboard);

    setSize (856, 536);
    timerCallback();
    startTimerHz (15);
}

SimpleOrganAudioProcessorEditor::~SimpleOrganAudioProcessorEditor()
{
    for (auto& bar : drawbars)
        bar.slider.setLookAndFeel (nullptr);
}

SimpleOrganAudioProcessorEditor::Knob& SimpleOrganAudioProcessorEditor::addKnob (
    const juce::String& paramId, const juce::String& caption, juce::Colour colour, const juce::String& tooltip)
{
    auto knob = std::make_unique<Knob>();

    knob->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knob->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 68, 18);
    knob->slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
    knob->slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff3a3640));
    knob->slider.setColour (juce::Slider::thumbColourId, colour.brighter (0.4f));
    knob->slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    knob->slider.setTooltip (tooltip);
    addAndMakeVisible (knob->slider);

    knob->caption.setText (caption, juce::dontSendNotification);
    knob->caption.setJustificationType (juce::Justification::centred);
    knob->caption.setFont (juce::FontOptions (13.0f));
    addAndMakeVisible (knob->caption);

    knob->attachment = std::make_unique<SliderAttachment> (processor.apvts, paramId, knob->slider);

    if (auto* param = processor.apvts.getParameter (paramId))
        knob->slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));

    knobs.push_back (std::move (knob));
    return *knobs.back();
}

void SimpleOrganAudioProcessorEditor::placeKnob (Knob& knob, juce::Rectangle<int> area)
{
    knob.caption.setBounds (area.removeFromTop (16));
    knob.slider.setBounds (area);
}

void SimpleOrganAudioProcessorEditor::placeGrid (const std::vector<Knob*>& list, juce::Rectangle<int> panel, int columns)
{
    auto inner = panel.reduced (8, 0);
    inner.removeFromTop (headerHeight);

    for (size_t k = 0; k < list.size(); ++k)
    {
        const auto col = (int) k % columns, row = (int) k / columns;
        placeKnob (*list[k], { inner.getX() + col * knobWidth, inner.getY() + row * knobHeight, knobWidth, knobHeight });
    }
}

//==============================================================================
void SimpleOrganAudioProcessorEditor::timerCallback()
{
    const auto voices = processor.getActiveVoices();
    status.setText (juce::String (voices) + (voices == 1 ? " voice" : " voices"), juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, voices > 0 ? Palette::accent() : Palette::textDim());

    if (presetBox.getSelectedId() != processor.getCurrentProgram() + 1)
        presetBox.setSelectedId (processor.getCurrentProgram() + 1, juce::dontSendNotification);
}

void SimpleOrganAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (Palette::background());

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (19.0f, juce::Font::bold));
    g.drawText ("Simple Organ", 16, 21, 170, 24, juce::Justification::centredLeft);

    auto drawPanel = [&g] (juce::Rectangle<int> r, const juce::String& title, juce::Colour colour)
    {
        g.setColour (Palette::panel());
        g.fillRoundedRectangle (r.toFloat(), 6.0f);

        auto header = r.removeFromTop (headerHeight).reduced (10, 0);
        g.setColour (colour);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (title, header, juce::Justification::centredLeft);
    };

    drawPanel (drawbarPanel, "DRAWBARS", Palette::accent());
    drawPanel (envPanel, "ENVELOPE", Palette::accent());
    drawPanel (tonePanel, "TONE", Palette::tone());
    drawPanel (motionPanel, "MOTION", Palette::motion());
    drawPanel (reverbPanel, "REVERB", Palette::space());
    drawPanel (outputPanel, "OUTPUT", Palette::neutral());
}

void SimpleOrganAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);

    // ---------------------------------------------------------------- header
    auto header = area.removeFromTop (34);
    header.removeFromLeft (170);
    presetBox.setBounds (header.removeFromLeft (200).reduced (0, 5));
    status.setBounds (header);

    area.removeFromTop (gap);

    // ---------------------------------------------------------------- drawbars, envelope, tone
    auto top = area.removeFromTop (headerHeight + 2 * knobHeight);
    drawbarPanel = top.removeFromLeft (OrganEngine::numDrawbars * barWidth + 16);
    top.removeFromLeft (gap);
    envPanel = top.removeFromLeft (2 * knobWidth + 16);
    top.removeFromLeft (gap);
    tonePanel = top;

    {
        auto inner = drawbarPanel.reduced (8, 0);
        inner.removeFromTop (headerHeight);
        inner.removeFromBottom (6);

        for (int i = 0; i < OrganEngine::numDrawbars; ++i)
        {
            auto column = inner.removeFromLeft (barWidth);
            footage[(size_t) i].setBounds (column.removeFromTop (14));
            drawbars[(size_t) i].caption.setBounds (column.removeFromBottom (18));
            drawbars[(size_t) i].slider.setBounds (column);
        }
    }

    placeGrid (envKnobs, envPanel, 2);
    placeGrid (toneKnobs, tonePanel, 2);

    area.removeFromTop (gap);

    // ---------------------------------------------------------------- motion, reverb, output
    auto middle = area.removeFromTop (headerHeight + knobHeight + 6);
    motionPanel = middle.removeFromLeft (2 * knobWidth + 16);
    middle.removeFromLeft (gap);
    reverbPanel = middle.removeFromLeft (5 * knobWidth + 16);
    middle.removeFromLeft (gap);
    outputPanel = middle;

    placeGrid (motionKnobs, motionPanel, 2);
    placeGrid (reverbKnobs, reverbPanel, 5);
    placeGrid (outputKnobs, outputPanel, 3);

    area.removeFromTop (gap);
    keyboard.setBounds (area);
}

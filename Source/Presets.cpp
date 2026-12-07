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

#include "Presets.h"

#include <initializer_list>
#include <iterator>
#include <utility>

namespace
{
    struct Preset
    {
        const char* name;
        std::initializer_list<std::pair<const char*, float>> values;   // real units
    };

    // Values are in the parameters' own units: %, ms, dB, Hz. Anything not listed goes
    // back to its default.
    // Drawbars are in %: a classic 0-8 drawbar setting is 12.5% a step.
    const Preset presets[] = {
        { "Init", {} },

        { "Jazz Combo", {
            { "click", 45.0f }, { "speed", 0.8f }, { "depth", 15.0f }, { "mix", 10.0f } } },

        { "Full Gospel", {
            { "bar_2", 100.0f }, { "bar_3", 100.0f }, { "bar_4", 100.0f }, { "bar_5", 100.0f },
            { "bar_6", 100.0f }, { "bar_8", 100.0f }, { "drive", 6.0f }, { "depth", 40.0f },
            { "speed", 6.5f }, { "limit", 35.0f }, { "volume", -10.0f } } },

        { "Funk Stab", {
            { "attack", 1.0f }, { "decay", 180.0f }, { "sustain", 20.0f }, { "release", 80.0f },
            { "click", 70.0f }, { "drive", 10.0f }, { "shape", 20.0f }, { "depth", 10.0f } } },

        { "Strange Fold", {
            { "bar_p5", 0.0f }, { "bar_3", 75.0f }, { "bar_8", 60.0f }, { "shape", 65.0f }, { "drive", 8.0f },
            { "bright", 85.0f }, { "depth", 30.0f }, { "speed", 3.5f }, { "mix", 20.0f } } },

        { "Gated Chords", {
            { "bar_2", 75.0f }, { "click", 50.0f }, { "size", 90.0f }, { "gate", 80.0f },
            { "mix", 45.0f }, { "depth", 15.0f } } },

        { "Soft Pad", {
            { "bar_sub", 0.0f }, { "bar_1", 80.0f }, { "bar_p5", 0.0f }, { "bar_2", 60.0f }, { "bar_3", 30.0f },
            { "attack", 400.0f }, { "release", 1200.0f }, { "click", 0.0f }, { "bright", 55.0f },
            { "speed", 0.6f }, { "depth", 30.0f }, { "size", 80.0f }, { "mix", 35.0f } } },

        { "Whistle Top", {
            { "bar_sub", 0.0f }, { "bar_p5", 0.0f }, { "bar_2", 60.0f }, { "bar_4", 70.0f }, { "bar_8", 100.0f },
            { "drive", 4.0f }, { "click", 40.0f } } },

        { "Dirty Rock", {
            { "bar_2", 100.0f }, { "drive", 16.0f }, { "depth", 30.0f }, { "speed", 6.0f },
            { "limit", 40.0f }, { "volume", -9.0f } } },
    };
}

int Presets::count()
{
    return (int) std::size (presets);
}

juce::String Presets::name (int index)
{
    return juce::isPositiveAndBelow (index, count()) ? presets[index].name : "";
}

void Presets::apply (juce::AudioProcessorValueTreeState& apvts, int index)
{
    if (! juce::isPositiveAndBelow (index, count()))
        return;

    const auto& preset = presets[index];

    for (auto* p : apvts.processor.getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p);

        if (ranged == nullptr)
            continue;

        auto normalised = ranged->getDefaultValue();

        for (const auto& [id, real] : preset.values)
            if (ranged->getParameterID() == id)
                normalised = ranged->convertTo0to1 (real);

        ranged->beginChangeGesture();
        ranged->setValueNotifyingHost (normalised);
        ranged->endChangeGesture();
    }
}

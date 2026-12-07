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

#include "OrganEngine.h"

namespace
{
    constexpr int tableSize = 2048;
    constexpr double partialScale = 0.2;      // one drawbar at full is 0.2 peak
    constexpr double brightLowHz = 300.0;
    constexpr double clickDecaySeconds = 0.002;
    constexpr double clickLevel = 0.35;
    constexpr double maxMotionDelaySeconds = 0.002;
    constexpr double motionLevelDepth = 0.3;
    constexpr double gateThreshold = 0.003;   // about -50 dB
    constexpr double maxLimitDb = 18.0;
    constexpr double limiterReleaseSeconds = 0.08;

    double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
}

//==============================================================================
void OrganEngine::prepare (double sampleRate, int maxBlockSize)
{
    rate = sampleRate > 0.0 ? sampleRate : 48000.0;

    sineTable.resize (tableSize + 1);

    for (int i = 0; i <= tableSize; ++i)
        sineTable[(size_t) i] = (float) std::sin (juce::MathConstants<double>::twoPi * i / tableSize);

    // Motion needs 2 ms plus interpolation; round up to a power of two.
    auto size = 1;

    while (size < (int) (rate * maxMotionDelaySeconds) + 8)
        size <<= 1;

    delayLine.assign ((size_t) size, 0.0f);
    delayMask = size - 1;

    wet.setSize (2, juce::jmax (1, maxBlockSize));
    reverb.setSampleRate (rate);

    smooth = 1.0 - std::exp (-1.0 / (0.02 * rate));
    speedSmooth = 1.0 - std::exp (-1.0 / (0.7 * rate));

    reset();
}

void OrganEngine::reset()
{
    for (auto& v : voices)
        v = Voice {};

    pedal = false;
    bend = 0.0;
    modWheel = 0.0;

    fresh = true;

    ic1 = ic2 = 0.0f;
    std::fill (delayLine.begin(), delayLine.end(), 0.0f);
    delayWrite = 0;
    motionPhase = 0.0;

    reverb.reset();
    gateFollower = 0.0;
    gateGain = 1.0;
    gateHold = 0;
    limiterGain = 1.0;
    activeVoices.store (0);
}

//==============================================================================
void OrganEngine::handle (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        noteOn (m.getNoteNumber());
    }
    else if (m.isNoteOff())
    {
        noteOff (m.getNoteNumber());
    }
    else if (m.isPitchWheel())
    {
        bend = 2.0 * (m.getPitchWheelValue() - 8192) / 8192.0;
    }
    else if (m.isControllerOfType (1))
    {
        modWheel = m.getControllerValue() / 127.0;
    }
    else if (m.isSustainPedalOn())
    {
        pedal = true;
    }
    else if (m.isSustainPedalOff())
    {
        pedal = false;

        for (auto& v : voices)
            if (v.sustained)
            {
                v.sustained = false;
                v.stage = Stage::release;
            }
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        pedal = false;

        for (auto& v : voices)
            if (v.stage != Stage::off)
            {
                v.held = v.sustained = false;
                v.stage = Stage::release;
            }
    }
}

void OrganEngine::noteOn (int note)
{
    // The same key again restarts its own voice from where it is: phase and level carry
    // on, so a repeated note never clicks.
    Voice* chosen = nullptr;

    for (auto& v : voices)
        if (v.note == note && v.stage != Stage::off)
            chosen = &v;

    if (chosen == nullptr)
        for (auto& v : voices)
            if (v.stage == Stage::off)
            {
                chosen = &v;
                break;
            }

    if (chosen == nullptr)
    {
        // Steal: the quietest releasing voice, else the oldest.
        for (auto& v : voices)
            if (v.stage == Stage::release && (chosen == nullptr || v.level < chosen->level))
                chosen = &v;

        if (chosen == nullptr)
            for (auto& v : voices)
                if (chosen == nullptr || v.age < chosen->age)
                    chosen = &v;
    }

    auto& v = *chosen;

    if (v.note != note || v.stage == Stage::off)
    {
        v.phase = 0.0;
        v.clickLow = v.clickHigh = 0.0f;

        v.level = 0.0;   // a free or stolen voice starts from silence
    }

    v.note = note;
    v.held = true;
    v.sustained = false;
    v.stage = Stage::attack;
    v.click = 1.0;
    v.age = ++noteCounter;
}

void OrganEngine::noteOff (int note)
{
    for (auto& v : voices)
        if (v.note == note && v.held)
        {
            v.held = false;

            if (pedal)
            {
                v.sustained = true;
            }
            else
            {
                v.stage = Stage::release;
                v.click = juce::jmax (v.click, 0.5);   // keys click on the way up too, softer
            }
        }
}

//==============================================================================
float OrganEngine::voiceSample (Voice& v)
{
    // ---------------------------------------------------------------- envelope
    switch (v.stage)
    {
        case Stage::attack:
            v.level += attackStep;

            if (v.level >= 1.0)
            {
                v.level = 1.0;
                v.stage = Stage::decay;
            }
            break;

        case Stage::decay:
            v.level = settings.sustain + (v.level - settings.sustain) * decayCoeff;

            if (std::abs (v.level - settings.sustain) < 1.0e-4)
            {
                v.level = settings.sustain;
                v.stage = Stage::sustain;
            }
            break;

        case Stage::sustain:
            v.level += (settings.sustain - v.level) * smooth;
            break;

        case Stage::release:
            v.level *= releaseCoeff;

            if (v.level < 1.0e-5)
            {
                v.level = 0.0;
                v.stage = Stage::off;
                v.note = -1;
                v.click = 0.0;
                return 0.0f;
            }
            break;

        case Stage::off:
            return 0.0f;
    }

    // ---------------------------------------------------------------- partials
    const auto hz = 440.0 * std::pow (2.0, (v.note - 69 + bend) / 12.0);
    const auto nyquistSafe = 0.45 * rate;
    double sum = 0.0;

    for (size_t k = 0; k < (size_t) numDrawbars; ++k)
    {
        const auto amount = drawbarNow[k];

        if (amount <= 0.0)
            continue;

        const auto partialHz = hz * ratios[k];

        // Fade partials out between 0.4 and 0.45 of the sample rate, rather than alias.
        const auto guard = juce::jlimit (0.0, 1.0, (nyquistSafe - partialHz) / (0.05 * rate));

        if (guard <= 0.0)
            continue;

        auto p = v.phase * ratios[k];
        p -= std::floor (p);
        const auto pos = p * tableSize;
        const auto i = (int) pos;
        const auto t = (float) (pos - i);
        const auto s = sineTable[(size_t) i] + t * (sineTable[(size_t) i + 1] - sineTable[(size_t) i]);

        sum += amount * guard * s;
    }

    v.phase += hz / rate;

    if (v.phase >= 2.0)
        v.phase -= 2.0;

    auto y = sum * partialScale;

    // ---------------------------------------------------------------- shape
    // A wavefolder: soft at first, folding back on itself further up.
    if (shapeNow > 0.0)
    {
        const auto folded = std::sin (y * juce::MathConstants<double>::halfPi * (1.0 + 4.0 * shapeNow));
        y += (folded * 0.7 - y) * shapeNow;
    }

    y *= v.level;

    // ---------------------------------------------------------------- click
    // A band of noise around 1 to 5 kHz that dies in a couple of milliseconds.
    if (v.click > 1.0e-4 && settings.click > 0.0f)
    {
        const auto n = noise.nextFloat() * 2.0f - 1.0f;
        v.clickHigh += 0.45f * (n - v.clickHigh);
        v.clickLow += 0.12f * (n - v.clickLow);
        y += (v.clickHigh - v.clickLow) * v.click * clickLevel * settings.click;
    }

    v.click *= std::exp (-1.0 / (clickDecaySeconds * rate));

    return (float) y;
}

void OrganEngine::renderSample (float& left, float& right)
{
    // ---------------------------------------------------------------- smoothing
    // Each lands exactly on its target once close, so 0 really is 0.
    const auto glide = [] (double& x, double target, double c)
    {
        x += (target - x) * c;

        if (std::abs (target - x) < 1.0e-6)
            x = target;
    };

    for (size_t k = 0; k < (size_t) numDrawbars; ++k)
        glide (drawbarNow[k], settings.drawbars[k], smooth);

    glide (driveNow, settings.driveDb, smooth);
    glide (shapeNow, settings.shape, smooth);
    glide (depthNow, juce::jmin (1.0, settings.depth + modWheel), smooth);
    glide (speedNow, settings.speedHz, speedSmooth);
    glide (panNow, settings.pan, smooth);

    // ---------------------------------------------------------------- voices
    auto x = 0.0f;
    auto sounding = 0;

    for (auto& v : voices)
        if (v.stage != Stage::off)
        {
            x += voiceSample (v);
            ++sounding;
        }

    activeVoices.store (sounding, std::memory_order_relaxed);

    // ---------------------------------------------------------------- bright
    {
        const auto v3 = x - ic2;
        const auto v1 = lpA1 * ic1 + lpA2 * v3;
        const auto v2 = ic2 + lpA2 * ic1 + lpA3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        x = v2;
    }

    // ---------------------------------------------------------------- drive
    // tanh with the level kept roughly steady; it fades in over the first 3 dB so the
    // knob never steps off zero.
    if (driveNow > 1.0e-3)
    {
        const auto g = dbToGain (driveNow);
        const auto driven = std::tanh (g * x) / std::sqrt (g);
        const auto blend = juce::jmin (1.0, driveNow / 3.0);
        x = (float) (x + (driven - x) * blend);
    }

    // ---------------------------------------------------------------- motion
    // Left and right read the line at opposite points of the rotor, and their levels
    // swing opposite ways too. At depth 0 both read the newest sample exactly.
    delayLine[(size_t) delayWrite] = x;

    const auto read = [this] (double delaySamples)
    {
        const auto pos = (double) delayWrite - delaySamples;
        const auto i = (int) std::floor (pos);
        const auto t = (float) (pos - i);
        const auto a = delayLine[(size_t) (i & delayMask)];
        const auto b = delayLine[(size_t) ((i + 1) & delayMask)];
        return a + t * (b - a);
    };

    const auto twoPi = juce::MathConstants<double>::twoPi;
    const auto sweep = depthNow * maxMotionDelaySeconds * rate;
    const auto sl = std::sin (twoPi * motionPhase);
    const auto cl = std::cos (twoPi * motionPhase);

    auto l = read (sweep * (0.5 + 0.5 * sl)) * (float) (1.0 - depthNow * motionLevelDepth * (0.5 + 0.5 * cl));
    auto r = read (sweep * (0.5 - 0.5 * sl)) * (float) (1.0 - depthNow * motionLevelDepth * (0.5 - 0.5 * cl));

    delayWrite = (delayWrite + 1) & delayMask;
    motionPhase += speedNow / rate;
    motionPhase -= std::floor (motionPhase);

    // ---------------------------------------------------------------- pan
    // Balance: the centre is unity on both sides.
    l *= (float) juce::jmin (1.0, 1.0 - panNow);
    r *= (float) juce::jmin (1.0, 1.0 + panNow);

    left = l;
    right = r;
}

//==============================================================================
void OrganEngine::process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, const Settings& s)
{
    settings = s;
    settings.sustain = juce::jlimit (0.0f, 1.0f, s.sustain);

    if (fresh)
    {
        fresh = false;

        for (size_t i = 0; i < (size_t) numDrawbars; ++i)
            drawbarNow[i] = s.drawbars[i];

        driveNow = s.driveDb;
        shapeNow = s.shape;
        depthNow = juce::jmin (1.0, s.depth + modWheel);
        speedNow = s.speedHz;
        volumeNow = dbToGain (s.volumeDb);
        panNow = s.pan;
        limitNow = s.limit;
    }

    // ---------------------------------------------------------------- per-block rates
    attackStep = 1.0 / juce::jmax (1.0, s.attackMs * 0.001 * rate);
    decayCoeff = std::exp (-1.0 / juce::jmax (1.0, s.decayMs * 0.001 * rate / 5.0));      // ~ -43 dB over Decay
    releaseCoeff = std::exp (-1.0 / juce::jmax (1.0, s.releaseMs * 0.001 * rate / 5.0));

    {
        const auto hz = brightLowHz * std::pow (20000.0 / brightLowHz, (double) juce::jlimit (0.0f, 1.0f, s.bright));
        const auto g = std::tan (juce::MathConstants<double>::pi * juce::jmin (hz, 0.45 * rate) / rate);
        const auto k = 1.0 / 0.7071;
        const auto a1 = 1.0 / (1.0 + g * (g + k));
        lpA1 = (float) a1;
        lpA2 = (float) (g * a1);
        lpA3 = (float) (g * g * a1);
    }

    juce::Reverb::Parameters rp;
    rp.roomSize = 0.3f + 0.69f * juce::jlimit (0.0f, 1.0f, s.size);
    rp.damping = juce::jlimit (0.0f, 1.0f, s.damp);
    rp.width = juce::jlimit (0.0f, 1.0f, s.width);
    rp.wetLevel = 1.0f / 3.0f;   // juce::Reverb scales wet by 3: this is unity
    rp.dryLevel = 0.0f;
    rp.freezeMode = 0.0f;
    reverb.setParameters (rp);

    const auto targetVolume = dbToGain (s.volumeDb);
    const auto gateRelease = std::exp (-1.0 / (0.02 * rate));
    const auto holdSamples = (int) (rate * (1.0 - 0.98 * s.gate));   // Gate 1% holds 1 s, 100% 20 ms
    const auto gateStep = 1.0 / (0.01 * rate);
    const auto limiterRelease = 1.0 - std::exp (-1.0 / (limiterReleaseSeconds * rate));

    const auto numSamples = buffer.getNumSamples();
    const auto numChannels = buffer.getNumChannels();
    auto* outL = buffer.getWritePointer (0);
    auto* outR = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;

    auto event = midi.begin();

    for (int start = 0; start < numSamples;)
    {
        // Blocks larger than prepared are split here, not overrun.
        const auto n = juce::jmin (numSamples - start, wet.getNumSamples());

        // ------------------------------------------------------------ dry
        for (int i = start; i < start + n; ++i)
        {
            while (event != midi.end() && (*event).samplePosition <= i)
            {
                handle ((*event).getMessage());
                ++event;
            }

            float l, r;
            renderSample (l, r);
            outL[i] = l;

            if (outR != nullptr)
                outR[i] = r;
        }

        // ------------------------------------------------------------ reverb
        wet.copyFrom (0, 0, buffer, 0, start, n);
        wet.copyFrom (1, 0, buffer, outR != nullptr ? 1 : 0, start, n);
        reverb.processStereo (wet.getWritePointer (0), wet.getWritePointer (1), n);

        const auto* wetL = wet.getReadPointer (0);
        const auto* wetR = wet.getReadPointer (1);

        for (int i = 0; i < n; ++i)
        {
            auto l = outL[start + i];
            auto r = outR != nullptr ? outR[start + i] : l;

            // The gate follows the dry sound: once it has been quiet for the hold time,
            // the tail is cut over 10 ms.
            gateFollower = juce::jmax ((double) juce::jmax (std::abs (l), std::abs (r)), gateFollower * gateRelease);

            if (s.gate <= 0.0f || gateFollower > gateThreshold)
            {
                gateHold = holdSamples;
                gateGain = juce::jmin (1.0, gateGain + gateStep * 5.0);
            }
            else if (gateHold > 0)
            {
                --gateHold;
                gateGain = juce::jmin (1.0, gateGain + gateStep * 5.0);
            }
            else
            {
                gateGain = juce::jmax (0.0, gateGain - gateStep);
            }

            const auto wetGain = (float) (s.mix * gateGain);
            const auto dryGain = 1.0f - 0.5f * s.mix;
            l = l * dryGain + wetL[i] * wetGain;
            r = r * dryGain + wetR[i] * wetGain;

            // -------------------------------------------------------- volume, limit
            volumeNow += (targetVolume - volumeNow) * smooth;
            limitNow += (s.limit - limitNow) * smooth;

            if (std::abs (targetVolume - volumeNow) < 1.0e-7)
                volumeNow = targetVolume;

            if (std::abs (s.limit - limitNow) < 1.0e-6)
                limitNow = s.limit;

            l *= (float) volumeNow;
            r *= (float) volumeNow;

            if (limitNow > 1.0e-4)
            {
                // Pushed into a ceiling: the gain drops at once on a peak, so nothing
                // passes the ceiling, and recovers over 80 ms.
                const auto push = (float) dbToGain (limitNow * maxLimitDb);
                l *= push;
                r *= push;

                const auto peak = juce::jmax (std::abs (l), std::abs (r));
                limiterGain += (1.0 - limiterGain) * limiterRelease;

                if (peak * limiterGain > ceiling)
                    limiterGain = ceiling / peak;

                l *= (float) limiterGain;
                r *= (float) limiterGain;
            }

            outL[start + i] = l;

            if (outR != nullptr)
                outR[start + i] = r;
        }

        start += n;
    }

    for (int ch = 2; ch < numChannels; ++ch)
        buffer.clear (ch, 0, numSamples);
}

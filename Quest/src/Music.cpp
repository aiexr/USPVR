#include "Game.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vr
{
// Prepare short, pitched menu cues off the real-time audio thread.
MenuSounds::MenuSounds()
{
    auto note = [&](MenuCue cue, float start, float length, float hz, float gain) {
        auto& clip = clips[int(cue)];
        const int offset = int(start*SampleRate), count = int(length*SampleRate);
        clip.resize(std::max(clip.size(),size_t(offset+count)));
        for (int i = 0; i < count; ++i)
        {
            const float t = i/float(SampleRate), tail = 1.f-i/float(count);
            const float phase = 6.2831853f*hz*t;
            clip[offset+i] += gain*std::min(1.f,t*500)*tail*tail*
                              (std::sin(phase)+0.18f*std::sin(phase*2));
        }
    };
    note(MenuCue::Move,0,0.044f,880,0.052f);
    note(MenuCue::Change,0,0.075f,1175,0.06f);
    note(MenuCue::Select,0,0.10f,587,0.09f);
    note(MenuCue::Select,0.042f,0.14f,880,0.08f);
    note(MenuCue::Back,0,0.08f,587,0.075f);
    note(MenuCue::Back,0.045f,0.13f,392,0.075f);
    note(MenuCue::Complete,0,0.25f,440,0.08f);
    note(MenuCue::Complete,0.075f,0.25f,659,0.08f);
    note(MenuCue::Complete,0.15f,0.36f,880,0.08f);
}

void MenuSounds::render(float* stereo, int frames, MenuCue trigger)
{
    if (trigger != MenuCue::None)
    {
        current = trigger;
        cursor = 0;
    }
    const auto& clip = clips[int(current)];
    for (int i = 0; i < frames; ++i)
        stereo[2*i] = stereo[2*i+1] = cursor < clip.size() ? clip[cursor++] : 0.f;
}

// Reuse Afterglow's synthesized count-in, then repeat its first click on
// exact beat boundaries. Render silence after the last beat while the output
// queue drains so the presentation clock can reach the end of the exercise.
void renderMetronome(float* stereo, int start, int frames, const std::vector<float>& music)
{
    constexpr int beat = SampleRate * Beat;
    constexpr int end = SampleRate * TimingExercise::Duration;
    for (int i = 0; i < frames; ++i)
    {
        const int frame = start+i;
        const int source = frame < CountInBeats*beat ? frame : frame%beat;
        stereo[2*i] = stereo[2*i+1] = frame < end ? music[source] : 0.f;
    }
}

// Render the score once. The real-time callback only copies samples.
std::vector<float> synthesize(float duration)
{
    constexpr float tau = 6.2831853f;
    constexpr int beat = SampleRate * Beat;
    const int roots[] = {38, 34, 41, 36, 38, 34, 33, 36};
    const int lead[] = {74, 69, 65, 69, 72, 69, 77, 76, 74, 69, 65, 67, 69, 72, 69, 65};
    std::vector<float> samples(int((duration + 1) * SampleRate));
    auto voice = [&](int start, int length, int key, float gain, float decay)
    {
        float frequency = 440 * std::exp2((key - 69) / 12.f);
        for (int i = 0; i < length && start+i < int(samples.size()); ++i)
        {
            float t = float(i) / SampleRate, p = tau * frequency * t;
            float env = std::min({1.f, i / 200.f, (length-i) / 800.f}) * std::exp(-decay*t);
            samples[start+i] += gain * env * (std::sin(p) + 0.28f * std::sin(2.003f*p));
        }
    };
    uint32_t noise = 7;
    for (int b = 0; b < int(duration / Beat); ++b)
    {
        int start = b * beat;
        if (b < CountInBeats)
        {
            voice(start, beat / 4, b == CountInBeats-1 ? 88 : 81, 0.3f, 32);
            continue;
        }
        int bar = (b-CountInBeats) / 4;
        int root = roots[bar % 8];
        int key = lead[(b-CountInBeats) % 16];
        voice(start, beat, root, 0.21f, 3);
        voice(start, beat, key, 0.12f, 6);
        voice(start + beat * 3/4, beat, key, 0.04f, 7);
        if (bar >= 4)
        {
            voice(start + beat/2, beat/2, root + 19, 0.085f, 8);
            if (bar >= 12) voice(start + beat/2, beat/2, key + 12, 0.065f, 9);
        }
        for (int i = 0; i < beat / 2; ++i)
        {
            noise = noise * 1664525u + 1013904223u;
            float n = (noise >> 8) / 8388608.f - 1;
            float t = float(i) / SampleRate;
            float kick = std::sin(tau * (49*t + 2.6f*(1-std::exp(-46*t))));
            samples[start+i] += 0.46f * kick * std::exp(-16*t);
            if (b % 2) samples[start+i] += 0.25f*n*std::exp(-19*t);
            samples[start+beat/2+i] += 0.1f*n*std::exp(-68*t);
        }
    }
    for (auto& s : samples) s = std::clamp(s, -0.95f, 0.95f);
    return samples;
}
}

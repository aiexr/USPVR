#include "Game.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>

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
    note(MenuCue::Move,0,0.069f,1046.5f,0.14f);
    note(MenuCue::Move,0.012f,0.051f,1568.f,0.056f);
    note(MenuCue::Change,0,0.075f,1175,0.14f);
    note(MenuCue::Select,0,0.10f,587,0.16f);
    note(MenuCue::Select,0.042f,0.14f,880,0.15f);
    note(MenuCue::Back,0,0.08f,587,0.075f);
    note(MenuCue::Back,0.045f,0.13f,660,0.14f);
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

// Reuse Elise's synthesized count-in, then repeat its first click on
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

float Transport::seconds(int64_t queued) const
{
    return (position-queued*rate)/(100.f*SampleRate);
}

int Transport::render(float* stereo, int frames, const std::vector<float>& music)
{
    constexpr uint32_t unit = 100*SampleRate;
    constexpr uint32_t intro = CountInDuration*unit;
    const uint32_t offset = start*unit;
    const uint32_t end = source == Preview ? std::min<uint32_t>(music.size()*100,offset+intro+4*unit)
                                           : music.size()*100;
    int i = 0;
    for (; i < frames && position < end; ++i, position += rate)
    {
        // Replay the four clicks immediately before a practice seek, without
        // exposing the preceding section or moving the map's time origin.
        const auto t = position < offset+intro ? position-offset : position;
        const auto index = t/100;
        float sample = music[index];
        if (t%100 && index+1 < music.size())
            sample += (music[index+1]-sample)*(t%100)*0.01f;
        if (source == Preview)
            sample *= std::min({1.f,(position-offset-intro)/(unit*0.008f),(end-position)/(unit*0.10f)});
        stereo[2*i] = stereo[2*i+1] = sample;
    }
    std::fill(stereo+2*i,stereo+2*frames,0.f);
    return i;
}

// Decode the mono 48 kHz signed little-endian mix before opening AAudio.
// Keep the count-in separate from the music for metronome calibration.
std::vector<float> prepareTrack(const std::string& pcm, float duration)
{
    constexpr int beat = SampleRate * Beat, intro = CountInBeats * beat;
    const int frames = intro + int(pcm.size()/2);
    if (frames <= intro || pcm.size()%2 || std::abs(duration*SampleRate-frames)>2)
        throw std::runtime_error("Chart and audio lengths differ");
    std::vector<float> samples(frames+SampleRate); // silence for late timing offsets
    for (int b = 0; b < CountInBeats; ++b)
    {
        const float hz = b == CountInBeats-1 ? 1318.51f : 880.f;
        for (int i = 0; i < beat/4; ++i)
        {
            float t = float(i)/SampleRate, p = 6.2831853f*hz*t;
            float env = std::min({1.f,i/200.f,(beat/4-i)/800.f})*std::exp(-32*t);
            samples[b*beat+i] = 0.3f*env*(std::sin(p)+0.28f*std::sin(2.003f*p));
        }
    }
    for (size_t i = 0; i < pcm.size(); i += 2)
    {
        const int value = uint8_t(pcm[i]) + 256*uint8_t(pcm[i+1]);
        samples[intro+i/2] = (value >= 32768 ? value-65536 : value)/32768.f;
    }
    return samples;
}
}

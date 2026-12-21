#pragma once
#include <aaudio/AAudio.h>
#include <atomic>
#include <optional>
#include <vector>
#include "Effects.hpp"

namespace vr
{
class Audio
{
public:
    explicit Audio(std::vector<float> track);
    ~Audio();
    void play(Page page, bool restart);
    void pause();
    void cue(MenuCue sound) { pending = sound; }
    std::optional<float> seconds();
    EffectRack effects;

private:
    MenuSounds sounds;
    std::atomic<MenuCue> pending{MenuCue::None};
    std::vector<float> music;
    AAudioStream* stream = nullptr;
    std::atomic<int> cursor{0};
    enum class Source { Silent, Song, Metronome };
    std::atomic<Source> source{Source::Silent};
    float lastTime = 0;
    void open();
    static aaudio_data_callback_result_t fill(AAudioStream*, void*, void*, int32_t);
};
}

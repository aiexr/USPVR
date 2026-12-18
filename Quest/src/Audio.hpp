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
    explicit Audio(float duration);
    ~Audio();
    void play(Page page, bool restart);
    void pause();
    std::optional<float> seconds();
    EffectRack effects;

private:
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

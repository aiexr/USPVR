#pragma once
#include <aaudio/AAudio.h>
#include <atomic>
#include <vector>
#include "Effects.hpp"

namespace vr
{
class Audio
{
public:
    explicit Audio(float duration);
    ~Audio();
    void play(bool restart);
    void pause();
    float seconds();
    EffectRack effects;

private:
    std::vector<float> music;
    AAudioStream* stream = nullptr;
    std::atomic<int> cursor{0};
    std::atomic<bool> playing{false};
    float lastTime = 0;
    void open();
    static aaudio_data_callback_result_t fill(AAudioStream*, void*, void*, int32_t);
};
}

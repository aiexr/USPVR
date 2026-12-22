#pragma once
#include "Game.hpp"
#include <atomic>

namespace vr
{
class EffectRack
{
public:
    EffectRack();
    ~EffectRack();
    void set(Effects settings);
    void process(float* stereo, int frames, int rate = 100);

private:
    struct Processors;
    std::unique_ptr<Processors> dsp;
    std::atomic<int> gate{0}, crush{0};
    std::atomic<float> laser{0}, beat{Beat};
};
}

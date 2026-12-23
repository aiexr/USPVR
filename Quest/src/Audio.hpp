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
    void play(const Game& game, bool restart);
    void pause();
    void close();
    bool ensureOutput();
    void preview(const std::string& pcm);
    void stopPreview() { sampling=false; }
    void replaceTrack(std::vector<float> track);
    void cue(MenuCue sound) { pending = sound; }
    std::optional<float> seconds();
    EffectRack effects;

private:
    MenuSounds sounds;
    std::atomic<MenuCue> pending{MenuCue::None};
    std::vector<float> music, selected;
    std::vector<int16_t> snippet;
    std::atomic<bool> sampling{false};
    size_t sampleCursor=0;
    std::atomic<bool> useSelected{false}, reading{false};
    AAudioStream* stream = nullptr;
    std::atomic<bool> disconnected{false};
    std::atomic<unsigned> audible{0};
    unsigned logged=0;
    // Publish seek, rate and source together. An old callback cannot overwrite a seek.
    static_assert(std::atomic<Transport>::is_always_lock_free);
    std::atomic<Transport> transport{Transport{}};
    float lastTime = 0;
    void open();
    static aaudio_data_callback_result_t fill(AAudioStream*, void*, void*, int32_t);
};
}

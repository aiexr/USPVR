#include "Audio.hpp"
#include "Game.hpp"
#include <algorithm>
#include <ctime>
#include <thread>
#include <stdexcept>

namespace vr
{
Audio::Audio(std::vector<float> track) : music(std::move(track)) { open(); }
Audio::~Audio() { if (stream) AAudioStream_close(stream); }

void Audio::open()
{
    AAudioStreamBuilder* builder = nullptr;
    if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK) throw std::runtime_error("AAudio builder");
    AAudioStreamBuilder_setSampleRate(builder, SampleRate);
    AAudioStreamBuilder_setChannelCount(builder, 2);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
    AAudioStreamBuilder_setDataCallback(builder, fill, this);
    auto result = AAudioStreamBuilder_openStream(builder, &stream);
    AAudioStreamBuilder_delete(builder);
    if (result != AAUDIO_OK) throw std::runtime_error(AAudio_convertResultToText(result));
    AAudioStream_setBufferSizeInFrames(stream, 2 * AAudioStream_getFramesPerBurst(stream));
    if (AAudioStream_requestStart(stream) != AAUDIO_OK) throw std::runtime_error("AAudio start");
}

aaudio_data_callback_result_t Audio::fill(AAudioStream*, void* context, void* data, int32_t frames)
{
    auto& audio = *static_cast<Audio*>(context);
    auto out = static_cast<float*>(data);
    audio.reading=true;
    auto before = audio.transport.load();
    auto next = before;
    if (next.source == Transport::Silent)
        audio.sounds.render(out,frames,audio.pending.exchange(MenuCue::None));
    else
    {
        if (next.source == Transport::Metronome)
        {
            renderMetronome(out,next.position/100,frames,audio.music);
            next.position += frames*100;
        }
        else
        {
            const int count = next.render(out,frames,audio.useSelected ? audio.selected : audio.music);
            if (next.source == Transport::Song && count) audio.effects.process(out,count,next.rate);
        }
        audio.transport.compare_exchange_strong(before,next);
    }
    audio.reading=false;
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void Audio::play(const Game& game, bool restart)
{
    auto next = transport.load();
    useSelected = !game.tutorial && game.chart.id!=bundledChartId;
    const bool preview = game.page == Page::Practice;
    next.source = preview ? Transport::Preview : game.page == Page::Metronome ? Transport::Metronome : Transport::Song;
    if (restart)
    {
        next.start = preview || game.practice ? game.practiceStart : 0;
        next.rate = preview ? game.practiceRate : game.playbackRate();
        lastTime = next.start + (preview ? CountInDuration : 0);
        next.position = uint32_t(lastTime)*SampleRate*100;
    }
    pending = MenuCue::None;
    transport.store(next);
}

void Audio::replaceTrack(std::vector<float> track)
{
    // Only called in song select. Drain the previous callback before swapping
    // buffers. New callbacks see Silent and never touch the selected track.
    pause();
    while (reading.load()) std::this_thread::yield();
    selected=std::move(track);
}

void Audio::pause()
{
    auto before = transport.load();
    auto next = before;
    do
    {
        next = before;
        next.source = Transport::Silent;
    } while (!transport.compare_exchange_weak(before,next));
}

std::optional<float> Audio::seconds()
{
    if (AAudioStream_getState(stream) == AAUDIO_STREAM_STATE_DISCONNECTED)
    {
        // A new output route invalidates the latency samples from this run.
        const bool measuring = transport.load().source == Transport::Metronome;
        if (measuring) pause();
        AAudioStream_close(stream);
        stream = nullptr;
        open();
        if (measuring) return std::nullopt;
    }
    int64_t frame, nanos;
    int64_t queued = AAudioStream_getBufferSizeInFrames(stream);
    if (AAudioStream_getTimestamp(stream, CLOCK_MONOTONIC, &frame, &nanos) == AAUDIO_OK)
    {
        timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        int64_t elapsed = now.tv_sec * 1000000000LL + now.tv_nsec - nanos;
        queued = std::max<int64_t>(0, AAudioStream_getFramesWritten(stream) - frame -
                                    elapsed * SampleRate / 1000000000LL);
    }
    lastTime = std::max(lastTime, transport.load().seconds(queued));
    return lastTime;
}
}

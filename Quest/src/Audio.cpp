#include "Audio.hpp"
#include "Game.hpp"
#include <algorithm>
#include <ctime>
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
    const auto source = audio.source.load();
    int pos = audio.cursor.load();
    if (source == Source::Silent)
        audio.sounds.render(out,frames,audio.pending.exchange(MenuCue::None));
    else if (pos >= int(audio.music.size()))
        std::fill_n(out, 2 * frames, 0.f);
    else if (source == Source::Metronome)
    {
        renderMetronome(out,pos,frames,audio.music);
        audio.cursor.compare_exchange_strong(pos,pos+frames);
    }
    else
    {
        int count = std::min(frames, int(audio.music.size()) - pos);
        for (int i = 0; i < count; ++i)
            out[2*i] = out[2*i+1] = audio.music[pos+i];
        audio.effects.process(out,count);
        std::fill(out + 2*count, out + 2*frames, 0.f);
        audio.cursor.compare_exchange_strong(pos, pos + count);
    }
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void Audio::play(Page page, bool restart)
{
    if (restart)
    {
        cursor = 0;
        lastTime = 0;
    }
    source = page == Page::Metronome ? Source::Metronome : Source::Song;
}

void Audio::pause() { source = Source::Silent; }

std::optional<float> Audio::seconds()
{
    if (AAudioStream_getState(stream) == AAUDIO_STREAM_STATE_DISCONNECTED)
    {
        // A new output route invalidates the latency samples from this run.
        const bool measuring = source.load() == Source::Metronome;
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
    lastTime = std::max(lastTime, (cursor.load() - queued) / float(SampleRate));
    return lastTime;
}
}

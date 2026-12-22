#include "Effects.hpp"
#include "stdafx.h"
#include <Beatmap/AudioEffects.hpp>
#include <Audio/DSP.hpp>

namespace vr
{
// All processor state belongs to the audio thread. The render thread only
// publishes the held FX parameters and interpolated laser output from Scoring.
struct EffectRack::Processors
{
    GateDSP gate{SampleRate};
    BitCrusherDSP crusher{SampleRate};
    BQFDSP peak{SampleRate};
    LimiterDSP limiter{SampleRate};
    const AudioEffect& filter = AudioEffect::GetDefault(EffectType::PeakingFilter);
    int division = 0, rate = 100;
    float last = 0, beat = Beat;

    Processors()
    {
        const auto& defaults = AudioEffect::GetDefault(EffectType::Gate);
        gate.mix = defaults.mix.Sample();
        gate.SetGating(defaults.gate.gate.Sample());
    }
};

EffectRack::EffectRack() : dsp(std::make_unique<Processors>()) {}
EffectRack::~EffectRack() = default;

void EffectRack::set(Effects settings)
{
    beat.store(settings.beat);
    gate.store(settings.gate);
    crush.store(settings.crush);
    laser.store(settings.laser);
}

void EffectRack::process(float* stereo, int frames, int rate)
{
    auto& p = *dsp;
    int division = gate.load();
    const float seconds=beat.load();
    if (division && (p.division != division || p.rate != rate || p.beat != seconds))
        p.gate.SetLength(4000.0 * seconds / division * 100 / rate);
    p.beat=seconds;
    p.rate = rate;
    p.division = division;
    if (division) p.gate.Process(stereo, frames);
    int period = crush.load();
    if (period)
    {
        p.crusher.SetPeriod(period);
        p.crusher.Process(stereo, frames);
    }

    // Match USC's peaking filter sweep and fade at either end of the lane.
    float input = std::clamp(laser.load(),0.f,1.f);
    if (input > 0 || p.last > 0)
    {
        const auto& peak = p.filter.peaking;
        float mix = std::min({1.f,input/0.1f,(1-input)/0.2f});
        p.peak.SetPeaking(peak.q.Sample(input),peak.freq.Sample(input),peak.gain.Sample(input)*mix);
        p.peak.Process(stereo, frames);
    }
    p.last = input;
    p.limiter.Process(stereo, frames);
    for (int i = 0; i < 2*frames; ++i) stereo[i] = std::clamp(stereo[i],-1.f,1.f);
}
}

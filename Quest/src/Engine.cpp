#include "Game.hpp"
#include "stdafx.h"
#include <Scoring.hpp>
#include <Gauge.hpp>
#include <stdexcept>
#include <cstdlib>

namespace vr
{
// USC's reader expects CRLF.
static std::shared_ptr<Beatmap> readMap(const std::string& source, int bars)
{
    std::istringstream input(source);
    std::string row;
    Buffer bytes;
    int separators = 0;
    while (std::getline(input,row))
    {
        if (!row.empty() && row.back() == '\r') row.pop_back();
        bytes.insert(bytes.end(),row.begin(),row.end());
        bytes.push_back('\r');
        bytes.push_back('\n');
        if (row == "--" && ++separators == bars+1) break;
    }
    auto map = std::make_shared<Beatmap>();
    MemoryReader reader(bytes);
    if (separators != bars+1 || !map->Load(reader) || !map->HasObjectState())
        throw std::runtime_error("Invalid KSH chart");
    return map;
}

Chart parseChart(const std::string& source, const std::string& id)
{
    Chart chart;
    chart.id = id;
    chart.full = readMap(source,Chart::FullBars);
    const auto& info = chart.full->GetMapSettings();
    chart.song = {info.title.c_str(),info.artist.c_str(),info.level,std::atoi(info.bpm.c_str())};
    for (const auto& state : chart.full->GetObjectStates())
    {
        const MultiObjectState* obj = *state;
        float start = obj->time / 1000.f;
        if (obj->type == ObjectType::Single)
            chart.notes.push_back({obj->button.index,start,start});
        else if (obj->type == ObjectType::Hold)
            chart.notes.push_back({obj->hold.index,start,start + obj->hold.duration / 1000.f});
        else if (obj->type == ObjectType::Laser)
        {
            const auto& laser = obj->laser;
            chart.sweeps.push_back({laser.index,start,start + laser.duration / 1000.f,
                                    laser.points[0]*2-1,laser.points[1]*2-1});
        }
    }
    // Compute once, in chart time. Chords count each BT/FX start in the group.
    const float seconds = chart.duration-CountInDuration;
    size_t first = 0, peak = 0, oneHand = 0, handTrip = 0;
    size_t tricky = std::max<size_t>(1,chart.full->GetTimingPoints().size())-1;
    std::array<float,6> last{-10,-10,-10,-10,-10,-10};
    float lasers = 0;
    for (const auto& sweep : chart.sweeps) lasers += sweep.end-sweep.start;
    for (size_t i = 0; i < chart.notes.size(); ++i)
    {
        const auto& n = chart.notes[i];
        while (chart.notes[first].start <= n.start-1.f) ++first;
        peak = std::max(peak,i-first+1);
        if (n.start-last[n.lane] <= Beat/2) ++tricky;
        last[n.lane] = n.start;
        // A button on the occupied side requires a reach across the deck.
        unsigned mask = 0;
        for (const auto& sweep : chart.sweeps)
            if (n.start >= sweep.start && n.start < sweep.end) mask |= 1u << sweep.hand;
        if (mask == 1 || mask == 2)
        {
            ++oneHand;
            const int side = n.lane < 4 ? n.lane/2 : n.lane-4;
            if (mask == (1u << side)) ++handTrip;
        }
    }
    // Local estimates, scaled to the bundled chart's tempo and length.
    const float count = float(std::max<size_t>(1,chart.notes.size()));
    chart.radar = {chart.notes.size()/(seconds*4),peak/8.f,lasers/seconds,
                   oneHand*3/count,handTrip*4/count,tricky*4/count};
    for (float& value : chart.radar) value = std::min(1.f,value);
    return chart;
}

class Session
{
public:
    BeatmapPlayback playback;
    ::Input controls;
    Scoring scoring;
    std::array<float,2> pulses{};
    std::array<LaneHit,6> hits{};

    int chipSuper = 0, earlyCritical = 0, subMillisecondUs = 0;
    size_t processed = 0;

    void collect(Score& score)
    {
        // Only replay entries represent individual ticks. The other entries
        // aggregate entire hold/laser chains and would count them twice.
        auto& split = score.split;
        while (processed < scoring.hitStats.size())
        {
            const auto& hit = *scoring.hitStats[processed++];
            if (!hit.forReplay) continue;
            const bool miss = hit.rating == ScoreHitRating::Miss;
            switch (hit.object->type)
            {
            case ObjectType::Hold: ++(miss ? split.longError : split.longHit); break;
            case ObjectType::Laser: ++(miss ? split.laserError : split.laserHit); break;
            case ObjectType::Single:
                if (miss && hit.delta < 0) ++split.earlyError;
                break;
            default: break;
            }
        }
        split.earlyNear = scoring.timedHits[0];
        split.earlyCritical = earlyCritical;
    }

    void buttonHit(::Input::Button button, ScoreHitRating rating, ObjectState* note, MapTime delta)
    {
        if (rating != ScoreHitRating::Perfect && rating != ScoreHitRating::Good) return;
        const int lane = static_cast<int>(button);
        if (!note || lane < 0 || lane >= 6) return;
        // Keep USC's perfect score and gauge. Split only timed chip hits.
        Rating stamp = rating == ScoreHitRating::Perfect ? Rating::Perfect : Rating::Good;
        if (stamp == Rating::Perfect && std::abs(delta*1000+subMillisecondUs) <= 20800)
        {
            stamp = Rating::Super;
            ++chipSuper;
        }
        else if (stamp == Rating::Perfect && delta < 0) ++earlyCritical;
        hits[lane] = {playback.GetLastTime()/1000.f,note->time/1000.f,stamp};
        const int hand = lane < 4 ? lane / 2 : lane - 4;
        pulses[hand] = std::max(pulses[hand],lane < 4 ? 0.32f : 0.62f);
    }

    void hold(::Input::Button button, ObjectState* note)
    {
        const int lane = static_cast<int>(button);
        if (lane < 0 || lane >= 6) return;
        hits[lane] = {playback.GetLastTime()/1000.f,note->time/1000.f,Rating::Super};
        const int hand = lane < 4 ? lane/2 : lane-4;
        pulses[hand] = std::max(pulses[hand],0.48f);
    }

    Session(const Beatmap& map, int length, int begin, int first) : playback(map)
    {
        if (!playback.Reset(begin-200,first)) throw std::runtime_error("USC playback failed");
        playback.hittableObjectEnter = scoring.hitWindow.miss;
        playback.hittableObjectLeave = scoring.hitWindow.good;
        scoring.SetPlayback(playback);
        scoring.SetInput(&controls);
        scoring.SetEndTime(length);
        scoring.Reset(MapTimeRange(first));
        scoring.OnButtonHit.Add(this,&Session::buttonHit);
        scoring.OnObjectHold.Add(this,&Session::hold);
    }
};

Game::Game(Chart song) : chart(std::move(song)) {}
Game::~Game() = default;

void Game::start()
{
    buttons = {};
    if (!manualCenter) recenter();
    else
    {
        // Drop preview motion while preserving the manually chosen neutral pose.
        lastPose = input.grips;
        dial = movement = residual = {};
    }
    hits = {};
    hitTime = {-10,-10};
    lasers = {};
    onPath = {};
    score = {};
    effects = {};
    ++runId;
    time = countInStart();
    const auto& chart = activeChart();
    session = std::make_unique<Session>(*chart.full, std::lround(chart.duration*1000),
                                        int(time*1000),int(firstObjectTime()*1000));
    session->scoring.ScaleLaserAssist(settings.assist/50.f);
    score.total = session->scoring.mapTotals.maxScore / 2;
    show(Page::Playing);
}

void Game::trace(int h, float& knob)
{
    auto& usc = session->scoring;
    const auto& chart = activeChart();
    const auto& controls = trackingSettings();
    const bool arc = controls.mode == Mode::Arc;
    const auto aim = input.aim[h];
    const float x = arc ? (input.hands[h].x-centers[h].x)/reach : aim.x/LaneRadius;
    const float y = arc ? input.hands[h].y-centers[h].y : aim.y-controls.strikeY();
    const bool valid = arc ? std::abs(x) <= 1.f+0.04f/reach : aim.z == StrikeZ && std::abs(x) <= 1.25f;
    usc.laserInReach[h] = false;
    proximity[h] = 0;

    // USC judges slams in its own early/late window, including before the
    // segment begins. Only send gestures near the play surface.
    if (arc) knob = swipes[h].direction;
    if (!valid || std::abs(y-(arc ? heightAt(dial[h]) : 0)) > (arc ? 0.08f : 0.15f)) knob = 0;
    if (!valid) return;

    const Sweep* previous = nullptr;
    for (auto it = chart.sweeps.begin(); it != chart.sweeps.end(); ++it)
    {
        const auto& sweep = *it;
        if (sweep.hand != h || sweep.start < firstObjectTime()) continue;
        if (time < sweep.start) break;
        if (time >= sweep.end)
        {
            previous = &sweep;
            continue;
        }
        const float target = sweep.at(time);
        // Allow a short, symmetric timing margin around connected reversals.
        // Never carry assistance across a gap or between hands.
        constexpr float turnWindow = 0.10f;
        auto reverses = [](const Sweep& a, const Sweep& b)
        {
            return a.end == b.start && a.to == b.from &&
                   (a.to-a.from)*(b.to-b.from) < 0;
        };
        float turnDistance = turnWindow;
        if (previous && time-sweep.start < turnWindow && reverses(*previous,sweep))
            turnDistance = time-sweep.start;
        if (sweep.end-time < turnDistance)
        {
            for (auto next = it+1; next != chart.sweeps.end() && next->start <= sweep.end; ++next)
            {
                if (next->hand != h) continue;
                if (reverses(sweep,*next)) turnDistance = sweep.end-time;
                break;
            }
        }
        float bonus = 0.10f*(1-turnDistance/turnWindow);
        float height = arc ? 0.060f : 0.11f;
        if (onPath[h]) height *= 1.25f;
        if (arc && knob)
        {
            // A matching fast swipe can extend reach by up to 4 cm without
            // stacking with turn forgiveness or moving the measured hand.
            float speed = reach*(sweep.to-sweep.from)/(sweep.end-sweep.start);
            if (speed*knob >= 0.16f)
            {
                bonus = std::max(bonus,std::min(0.04f,0.18f*std::abs(speed))/reach);
                height = 0.085f;
            }
        }
        // At zero the player must physically intersect the ribbon. Keep
        // the original radius, turn and swipe allowance at the midpoint.
        const float strength = settings.assist/50.f;
        const float contact = arc ? 0.027f/reach : 0.047f/LaneRadius;
        const float radius = contact + strength*((onPath[h] ? 0.38f : 0.30f) + bonus-contact);
        height = 0.035f + strength*(height-0.035f);
        float distance = std::max(std::abs(x-target)/radius,
                                  std::abs(y-(arc ? heightAt(target) : 0))/height);
        proximity[h] = std::clamp(1.8f-distance,0.f,1.f);
        if (distance <= 1)
        {
            // Keep the measured pose independent. Only the contact marker and
            // the position passed to USC lock to the chart while in range.
            usc.absolutePosition[h] = 0.5f*(settings.assist ? target+1 : x+1);
            usc.laserInReach[h] = true;
        }
        break;
    }
}

void Game::tick()
{
    auto& playback = session->playback;
    auto& usc = session->scoring;
    const MapTime now = std::lround(time * 1000);
    float dt = std::max(0,now - playback.GetLastTime()) / 1000.f;
    session->pulses = {};
    // Recover the fraction lost when the audio clock is rounded to USC MapTime.
    session->subMillisecondUs = int(std::lround(double(time)*1000000)-long(now)*1000);
    playback.Update(now);
    const auto& controls = trackingSettings();
    usc.absoluteLasers = !controls.relativeLasers();
    const bool tracing = controls.mode == Mode::Arc || controls.mode == Mode::Point;
    usc.laserDistanceLeniency = tracing ? 0.115f :
        (usc.absoluteLasers ? 0.115f : 1.f/12.f)*(0.6f+settings.assist*0.008f);
    auto knobs = movement;
    for (int h = 0; h < 2; ++h)
    {
        usc.absolutePosition[h] = 0.5f*(dial[h]+1);
        usc.laserInReach[h] = true;
        if (tracing) trace(h,knobs[h]);
    }
    session->controls.Update(buttons,knobs);
    usc.Tick(dt);
    hits = session->hits;
    for (unsigned lane = 0; lane < hits.size(); ++lane)
        hits[lane].held = buttons[lane] && usc.IsObjectHeld(lane);
    for (int h = 0; h < 2; ++h)
    {
        if (!padButtons()) pulse[h] = std::max(pulse[h],session->pulses[h]);
        // Only button hits leave sparks. Laser feedback follows USC contact
        // on this frame, never the previous capture or a recenter pulse.
        if (session->pulses[h]) hitTime[h] = time;
        lasers[h] = usc.laserPositions[h]*2-1;
        const bool held = usc.IsLaserHeld(h);
        if (!padLasers() && held && !onPath[h]) pulse[h] = std::max(pulse[h],0.25f);
        onPath[h] = held;
    }
    effects = {};
    effects.laser = usc.GetLaserActive() ? usc.GetLaserOutput() : 0;
    if (usc.GetFXActive())
    {
        for (const auto& state : playback.GetBeatmap().GetObjectStates())
        {
            const MultiObjectState* obj = *state;
            if (obj->type != ObjectType::Hold || obj->hold.index < 4 ||
                now < obj->time || now >= obj->time + obj->hold.duration ||
                !usc.IsObjectHeld(obj->hold.index)) continue;
            if (obj->hold.effectType == EffectType::Gate) effects.gate = obj->hold.effectParams[0];
            if (obj->hold.effectType == EffectType::Bitcrush) effects.crush = obj->hold.effectParams[0];
        }
    }
    session->collect(score);
    const int super = session->chipSuper + score.split.longHit + score.split.laserHit;
    if (score.miss != int(usc.GetMisses()) || score.good != int(usc.GetGoods()) ||
        score.perfect != int(usc.GetPerfects()))
    {
        const auto rating = score.miss != int(usc.GetMisses()) ? Rating::Miss :
                     score.good != int(usc.GetGoods()) ? Rating::Good :
                            score.super != super ? Rating::Super : Rating::Perfect;
        // Continuous ticks extend the label without restarting its fade-in.
        if (score.last != rating || time-score.lastTime > 0.16f) score.burstStart = time;
        score.last = rating;
        score.lastTime = time;
    }
    score.super = super;
    score.perfect = usc.GetPerfects();
    score.good = usc.GetGoods();
    score.miss = usc.GetMisses();
    score.combo = usc.currentComboCounter;
    score.maxCombo = usc.maxComboCounter;
    score.points = usc.CalculateCurrentScore();
    score.gauge = usc.GetTopGauge()->GetValue();
    score.clear = usc.GetTopGauge()->GetClearState();
    score.grade = ToDisplayString(ToGradeMarkExt(score.points));
}
}

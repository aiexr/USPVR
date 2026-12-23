#include "Game.hpp"
#include "stdafx.h"
#include <Scoring.hpp>
#include <Gauge.hpp>
#include <stdexcept>
#include <cctype>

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
        if (row == "--") ++separators;
    }
    auto map = std::make_shared<Beatmap>();
    MemoryReader reader(bytes);
    if (separators != bars+1 || !map->Load(reader) || !map->HasObjectState())
        throw std::runtime_error("Invalid KSH chart");
    return map;
}

// Imported audio starts after our four clicks. Offset the chart once, before
// USC builds timing points, so playback, practice, lasers and scoring agree.
static std::string importKsh(const std::string& source,int& bars)
{
    if (source.size()>3*1024*1024 || source.find('\0')!=std::string::npos)
        throw std::runtime_error("Invalid KSH size");
    std::istringstream in(source);
    std::string header,body,line;
    int offset=0, rows=0, count=0;
    // USC advances by an integer number of ticks per KSH row. Reject a
    // subdivision it cannot represent instead of silently drifting off beat.
    int ticks=960;
    double bpm=0, measureMs=0, elapsedMs=0;
    auto finishMeasure=[&] {
        if (!rows || ticks%rows) throw std::runtime_error("Unsupported KSH subdivision");
        elapsedMs+=measureMs/rows;
        if (elapsedMs>3600000) throw std::runtime_error("KSH timing exceeds range");
        rows=0;
        measureMs=0;
    };
    bars=-1;
    bool tempo=false;
    auto number=[](const std::string& value, double low, double high) {
        size_t used=0;
        const double n=std::stod(value,&used);
        if (used!=value.size() || value.find_first_not_of("0123456789.-")!=std::string::npos || !std::isfinite(n) || n<low || n>high)
            throw std::runtime_error("Invalid timing value");
        return n;
    };
    while (std::getline(in,line))
    {
        if (line.size()>4096) throw std::runtime_error("KSH line too long");
        line.erase(line.find_last_not_of(" \r\t")+1);
        line.erase(0,line.find_first_not_of(" \t"));
        if (line.empty() || line.compare(0,2,"//")==0 || line[0]==';' || line[0]=='#') continue;
        if (line=="--")
        {
            if (bars>=0) finishMeasure();
            if (++bars>4096) throw std::runtime_error("Invalid KSH measure");
            body+="--\n";
            continue;
        }
        const auto split=line.find('=');
        if (split==std::string::npos)
        {
            if (bars<0 || line.size()<10 || line[4]!='|' || line[7]!='|' ||
                line.find_first_not_of("012")<4 || ++rows>1920 || ++count>60000)
                throw std::runtime_error("Invalid KSH notes");
            if (!tempo || !std::isalnum(static_cast<unsigned char>(line[5])) ||
                !std::isalnum(static_cast<unsigned char>(line[6]))) throw std::runtime_error("Invalid FX or tempo");
            measureMs+=ticks*250.0/bpm;
            for (int i : {8,9})
                if (std::string_view("-:0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmno").find(line[i])==std::string_view::npos)
                    throw std::runtime_error("Invalid laser");
            body+=line.substr(0,10)+"\n";
            continue;
        }
        const auto key=line.substr(0,split), value=line.substr(split+1);
        if (key=="t")
        {
            const auto first=value.substr(0,bars<0 ? value.find('-') : std::string::npos);
            bpm=number(first,1,10000);
            line="t="+first;
            if (bars<0) tempo=true;
        }
        else if (bars<0)
        {
            if (key=="o") { offset=int(number(value,-20000,60000)); continue; }
            if (key=="level") number(value,0,99);
            else if (key=="title" || key=="artist")
            {
                // Match the library's 128-character limit at a UTF-8 boundary.
                int characters=0;
                for (size_t i=split+1;i<line.size();++i)
                    if ((line[i]&0xc0)!=0x80 && ++characters>128) { line.resize(i); break; }
            }
            else if (key!="difficulty") continue;
        }
        else if (key=="beat")
        {
            auto slash=value.find('/');
            if (slash==std::string::npos || value.find_first_not_of("0123456789/")!=std::string::npos) throw std::runtime_error("Invalid meter");
            const int numerator=int(number(value.substr(0,slash),1,64));
            const int denominator=int(number(value.substr(slash+1),1,64));
            if (rows || 960*numerator%denominator) throw std::runtime_error("Unsupported meter");
            ticks=960*numerator/denominator;
        }
        else if (key=="tilt")
        {
            const auto mode=value.rfind("keep_",0)==0 ? value.substr(5) : value;
            if (mode!="normal" && mode!="bigger" && mode!="biggest" && mode!="zero")
            {
                try { number(value,-360,360); }
                catch (const std::exception&) { continue; }
            }
        }
        else if (key=="laserrange_l" || key=="laserrange_r") { if (value!="2x") continue; }
        else if (key=="fx-l" || key=="fx-r")
        {
            if (value!="Gate" && value!="BitCrusher") continue;
        }
        else continue; // No custom effect definitions, file references or camera scripts.
        (bars<0 ? header : body)+=line+"\n";
    }
    if (rows) { finishMeasure(); ++bars; body+="--\n"; }
    if (!tempo || bars<1 || count<1) throw std::runtime_error("Empty chart");
    return header+"o="+std::to_string(offset+int(CountInDuration*1000))+"\n"+body;
}

float Chart::beatAt(float time) const
{
    if (tempos.empty()) return Beat;
    auto it=std::upper_bound(tempos.begin(),tempos.end(),time,[](float t,const Tempo& p){return t<p.start;});
    return (it==tempos.begin() ? tempos.front() : *std::prev(it)).beat;
}

static Chart readChart(const std::string& source, const std::string& id, float importedDuration, bool preview)
{
    Chart chart;
    chart.id = id;
    if (importedDuration || preview)
    {
        if (!preview && !(importedDuration>=3 && importedDuration<=602)) throw std::runtime_error("Invalid song duration");
        int bars;
        const auto normalized=importKsh(source,bars);
        chart.full=readMap(normalized,bars);
        chart.duration=importedDuration;
    }
    else
    {
        // The tutorial and Elise include their lead-in as an empty first bar.
        std::istringstream input(source);
        int bars=-1;
        for (std::string line;std::getline(input,line);)
            if (line=="--" || line=="--\r") ++bars;
        if (bars<1 || bars>4096) throw std::runtime_error("Invalid measure count");
        chart.full=readMap(source,bars);
        chart.duration=bars*float(chart.full->GetTimingPoints().front().GetBarDuration()*.001);
    }
    for (const auto& point:chart.full->GetTimingPoints())
    {
        const float beat=point.beatDuration*.001;
        if (!std::isfinite(beat) || beat<=0) throw std::runtime_error("Invalid tempo");
        chart.tempos.push_back({point.time*.001f,beat});
    }
    for (size_t i=0;!preview && i<chart.tempos.size();++i)
    {
        const auto& tempo=chart.tempos[i];
        const float until=i+1<chart.tempos.size() ? std::min(chart.duration,chart.tempos[i+1].start) : chart.duration;
        for (double t=tempo.start;t<until-.0005;t+=tempo.beat)
            if (t>=0) chart.grid.push_back(t);
    }
    const auto& info = chart.full->GetMapSettings();
    chart.song = {info.title.c_str(),info.artist.c_str(),info.level,chart.bpmAt(0),0,0,0,id,{}};
    if (chart.song.title.empty())
        chart.song.title="Chart "+id.substr(0,8);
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
    if (importedDuration || preview)
    {
        const float limit=preview ? 602.f : chart.duration;
        if ((chart.notes.empty() && chart.sweeps.empty()) || chart.notes.size()+chart.sweeps.size()>30000)
            throw std::runtime_error("Unsupported note count");
        for (auto& note : chart.notes)
            if (note.lane<0 || note.lane>5 || note.start<0 || note.end<note.start || note.end>limit+.001f)
                throw std::runtime_error("Note outside audio");
        for (auto& laser : chart.sweeps)
            if (laser.hand<0 || laser.hand>1 || laser.start<0 || laser.end<laser.start || laser.end>limit+.001f)
                throw std::runtime_error("Laser outside audio");
    }
    // USC narrows a BT chip only when the same side has a simultaneous
    // FX chip. Resolve each timestamp once, independent of note ordering.
    for (size_t i=0;i<chart.notes.size();)
    {
        size_t end=i;
        bool fx[2]={};
        while (end<chart.notes.size() && chart.notes[end].start==chart.notes[i].start)
        {
            const auto& n=chart.notes[end++];
            if (n.lane>=4 && n.lane<=5 && n.end==n.start) fx[n.lane-4]=true;
        }
        for (;i<end;++i)
        {
            auto& n=chart.notes[i];
            n.overFx=n.lane>=0 && n.lane<4 && n.end==n.start && fx[n.lane/2];
        }
    }
    // Compute once, in chart time. Chords count each BT/FX start in the group.
    // Use the charted time, excluding trailing audio. The same KSH then gives
    // identical values on hover and at setup without decoding a recording.
    float end=CountInDuration+1.f;
    for (const auto& note : chart.notes) end=std::max(end,note.end);
    for (const auto& sweep : chart.sweeps) end=std::max(end,sweep.end);
    const float seconds=end-CountInDuration;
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
        if (n.start-last[n.lane] <= chart.beatAt(n.start)*.5f) ++tricky;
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

Chart parseChart(const std::string& source, const std::string& id, float importedDuration)
{
    return readChart(source,id,importedDuration,false);
}

SkillRadar previewRadar(const std::string& source)
{
    return readChart(source,{},0,true).radar;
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

    // Follow USC's two laser targets, including the lead-in to a laser.
    // Walk events from the beginning so a practice seek inherits earlier tilt.
    size_t rollIndex=0;
    TrackRollBehaviour behavior=TrackRollBehaviour::Normal;
    float peak=0;
    float advanceRoll(float angle,float dt,bool arcade)
    {
        const auto& objects=playback.GetBeatmap().GetObjectStates();
        while (rollIndex<objects.size() && objects[rollIndex]->time<=playback.GetLastTime())
        {
            const MultiObjectState* obj=*objects[rollIndex++];
            if (obj->type==ObjectType::Event && obj->event.key==EventKey::TrackRollBehaviour)
                behavior=obj->event.data.rollVal;
        }
        const float left=scoring.GetLaserRollOutput(0), right=scoring.GetLaserRollOutput(1);
        const float follow=std::clamp(left+right,-1.f,1.f);
        const bool keep=(behavior & TrackRollBehaviour::Keep)==TrackRollBehaviour::Keep;
        if (!keep || peak==0 || (follow*peak>0 && std::abs(follow)>std::abs(peak))) peak=follow;
        const int mode=int(behavior)&7;
        const bool manual=behavior==TrackRollBehaviour::Manual;
        const float deg=.017453293f;
        const float limit=(arcade ? 16.f : 8.f)*deg;
        const float intensity=mode ? (10.f+7.5f*(mode-1))*deg : 0;
        const float target=manual ? playback.GetZoom(3)*6.2831853f : peak*intensity;
        const bool slow=!manual && ((!left && !right) || (left==-1 && right==1));
        const float step=dt*deg*(slow ? 10.f : 40.f);
        return angle+std::clamp(std::clamp(target,-limit,limit)-angle,-step,step);
    }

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
            // Missed ticks have no success callback. Keep their lane even when
            // a chord contains multiple judgments on the same frame.
            const MultiObjectState* obj=*hit.object;
            if (miss && (obj->type==ObjectType::Single || obj->type==ObjectType::Hold))
            {
                const auto lane=obj->type==ObjectType::Single ? obj->button.index : obj->hold.index;
                if (lane<hits.size())
                    hits[lane]={playback.GetLastTime()/1000.f,obj->time/1000.f,Rating::Miss};
            }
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

Game::Game(Chart song) : chart(std::move(song)), bundled(chart) {}
Game::~Game() = default;
void Game::releaseSession() { session.reset(); }

void Game::start()
{
    roll = 0;
    buttons = {};
    keyTravel = {};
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
    const bool horizontal=arc && settings.arcade;
    const float y = arc ? input.hands[h].y-centers[h].y : aim.y-controls.strikeY();
    const float boost=std::max(0,settings.assist-50)/50.f;
    const bool valid = arc ? std::abs(x) <= 1.f+0.04f/reach : aim.z == StrikeZ && std::abs(x) <= 1.25f;
    usc.laserInReach[h] = false;
    proximity[h] = 0;

    // USC judges slams in its own early/late window, including before the
    // segment begins. Only send gestures near the play surface.
    if (arc) knob = swipes[h].direction;
    if (!valid || (!horizontal && std::abs(y-(arc ? heightAt(dial[h]) : 0)) > (arc ? 0.08f : 0.15f)*(1+boost))) knob = 0;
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
        const float strength = settings.assist/50.f + boost*(arc ? .65f : 1.05f);
        const float contact = arc ? 0.027f/reach : 0.047f/LaneRadius;
        const float radius = std::min(.90f,contact + strength*((onPath[h] ? 0.38f : 0.30f) + bonus-contact));
        height = 0.035f + strength*(height-0.035f);
        float distance = std::max(std::abs(x-target)/radius,
                                  horizontal ? 0.f : std::abs(y-(arc ? heightAt(target) : 0))/height);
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
    roll=settings.rolls ? session->advanceRoll(roll,dt,settings.arcade) : 0.f;
    session->collect(score);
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
    effects.beat = activeChart().beatAt(time);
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

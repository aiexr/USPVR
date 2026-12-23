#include "Game.hpp"
#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>
#include <sstream>

namespace vr
{
Rotation inverse(Rotation q) { return {-q.x, -q.y, -q.z, q.w}; }

Rotation operator*(Rotation a, Rotation b)
{
    return {a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
            a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
            a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w,
            a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z};
}

Point rotate(Rotation q, Point p)
{
    auto v = q * Rotation{p.x, p.y, p.z, 0} * inverse(q);
    return {v.x, v.y, v.z};
}

static float rollDelta(Rotation neutral, Rotation grip)
{
    // Project the relative rotation onto the controller's local -Z axis.
    auto q = inverse(neutral) * grip;
    return std::remainder(std::atan2(-q.z, q.w) * 114.59156f, 360.f);
}

static float knobDelta(Rotation previous, Rotation current)
{
    // Stage up, not the controller's tilted local axis. Clockwise viewed
    // from above is rightward. Take the short turn across the angle seam.
    const auto delta = current * inverse(previous);
    return std::remainder(std::atan2(-delta.y,delta.w)*114.59156f,360.f);
}

float twist(Rotation neutral, Rotation grip, int range, int deadZone)
{
    float degrees = rollDelta(neutral,grip);
    float distance = std::clamp((std::abs(degrees) - deadZone) / (range - deadZone), 0.f, 1.f);
    return std::copysign(distance, degrees);
}

std::string Settings::sensitivityLabel() const
{
    return std::to_string(analogSensitivity/100)+"."+std::to_string(100+analogSensitivity%100).substr(1)+"x";
}

void Settings::save(std::ostream& out) const
{
    out << range << ' ' << deadZone << ' ' << offsetMs << ' ' << 0 << ' '
        << best << ' ' << speed << ' ' << int(mode) << ' '
        << menu.distanceCm << ' ' << menu.scalePercent << ' ' << assist << ' ' << bundledChartId
        << ' ' << tilt << ' ' << arcade << ' ' << screenCm
        << ' ' << analogSensitivity << ' ' << analogDeadZone << ' ' << chainHeight << ' ' << refreshHz << ' ' << deckCm << ' ' << fingerPresses << ' ' << deckHeightCm << " hs " << heightCm << ' ' << rolls << '\n';
}

void Settings::load(std::istream& in)
{
    Settings s;
    int legacyBest;
    if (in >> s.range >> s.deadZone >> s.offsetMs >> legacyBest >> s.best >> s.speed
        && s.speed >= 50 && s.speed <= 1600 && s.range >= 20 && s.range <= 60
        && s.deadZone >= 0 && s.deadZone <= 8 && s.offsetMs >= -OffsetLimit && s.offsetMs <= OffsetLimit)
    {
        int value;
        if (in >> value && value >= 0 && value < ModeCount) s.mode = Mode(value);
        MenuLayout layout;
        if (in >> layout.distanceCm >> layout.scalePercent &&
            layout.distanceCm >= MenuLayout::NearCm && layout.distanceCm <= MenuLayout::FarCm &&
            layout.scalePercent >= MenuLayout::MinScale && layout.scalePercent <= MenuLayout::MaxScale)
            s.menu = layout;
        if (in >> value && value >= 0 && value <= 100 && value%10 == 0) s.assist = value;
        std::string song;
        // Earlier builds used a different song.
        if (!(in >> song) || song != bundledChartId || s.best < 0 || s.best > 10000000) s.best = 0;
        if (in >> value && value >= -8 && value <= 8) s.tilt = value;
        if (in >> value) s.arcade = value == 1;
        if (in >> value && value >= MinScreenCm && value <= MaxScreenCm) s.screenCm = value;
        if (in >> value && value >= 5 && value <= 2000) s.analogSensitivity = value;
        if (in >> value && value >= 0 && value <= 100) s.analogDeadZone = value;
        if (in >> value && value>=-2 && value<=2) s.chainHeight=value;
        if (in >> value && value>=72 && value<=120) s.refreshHz=value;
        if (in >> value && value>=21 && value<=37) s.deckCm=value;
        if (in >> value) s.fingerPresses=value!=0;
        if (in >> value && value>=-12 && value<=14) s.deckHeightCm=value;
        std::string unit;
        if (!(in >> unit) || unit!="hs") s.speed = s.speed<=250 ? s.speed*4 : 400;
        if (in >> value && value>=-LaserHeightLimitCm && value<=LaserHeightLimitCm && value%LaserHeightStepCm==0)
            s.heightCm=value;
        if (in >> value) s.rolls=value!=0;
        *this = s;
    }
}

void Game::setRefreshRates(const std::vector<float>& supported)
{
    refreshRates = {0};
    // Offer standard game modes only. Media and extended display modes
    // have different rendering constraints on Quest.
    for (int hz : {72,80,90,96,100,120})
        if (std::find(supported.begin(),supported.end(),float(hz)) != supported.end())
            refreshRates.push_back(hz);
    if (std::find(refreshRates.begin(),refreshRates.end(),settings.refreshHz) == refreshRates.end())
        settings.refreshHz = 0;
}

std::string Game::controllerProfile() const
{
    if (!gamepad.active()) return {};
    std::ostringstream out;
    out << useButtons << ' ' << useLasers << ' ';
    gamepad.save(out);
    return out.str();
}

bool Game::restoreController(std::istream& in)
{
    int keys,axes;
    bool buttons,lasers;
    if (!(in>>keys>>axes>>buttons>>lasers) || !gamepad.restore(in,keys,axes)) return false;
    useButtons=buttons;
    useLasers=lasers && gamepad.hasKnobs();
    calibrated=false;
    return true;
}

void Game::saveSettings(std::ostream& out) const
{
    auto saved=settings;
    if (chart.id!=bundledChartId) saved.best=bundledBest;
    saved.save(out);
    // A startup scan may still be showing only the bundled charts.
    if (page==Page::Browser && !waiting) browser.position().save(out);
    else lastLibrary.save(out);
    for (const auto& id:favorites) out << "favorite " << id << '\n';
    for (const auto& [id,speed] : mapSpeeds) out << id << ' ' << speed << '\n';
}

void Game::loadSettings(std::istream& in)
{
    // Keep optional fields from older builds on the first line.
    std::string line;
    std::getline(in,line);
    std::istringstream defaults(line);
    settings.load(defaults);
    const bool legacy=line.find(" hs")==std::string::npos;
    mapSpeeds.clear();
    favorites.clear();
    lastLibrary={};
    while (std::getline(in,line))
    {
        std::istringstream row(line);
        std::string id;
        int speed;
        if (!(row >> id)) continue;
        if (id=="library")
        {
            lastLibrary.load(row);
            continue;
        }
        if (id=="favorite")
        {
            if (row >> id) favorites.insert(id);
            continue;
        }
        if (row >> speed && speed >= 50 && speed <= (legacy ? 250 : 1600)) mapSpeeds[id] = legacy ? speed*4 : speed;
    }
}

std::string Game::speedLabel(int speed)
{
    return std::to_string(speed/100)+"."+std::to_string(speed%100/10)+"x";
}

int Game::noteSpeed() const
{
    const auto it = mapSpeeds.find(activeChart().id);
    return it != mapSpeeds.end() ? it->second : settings.speed;
}

// Append one complete play per line. A bad row must not hide later scores.
void LocalScore::write(std::ostream& out) const
{
    out << chartId << ' ' << (legacySpeed ? 1 : 2) << ' ' << result.points << ' ' << result.grade << ' '
        << result.clear << ' ' << result.gauge << ' ' << result.maxCombo << ' '
        << result.perfect << ' ' << result.good << ' ' << result.miss << ' '
        << int(mode) << ' ' << speed << ' ' << assist << ' ' << previousBest << ' ' << result.super << ' ' << rate;
    const auto& s = result.split;
    if (s.earlyNear >= 0)
        out << ' ' << s.longHit << ' ' << s.laserHit << ' ' << s.longError << ' ' << s.laserError
            << ' ' << s.earlyCritical << ' ' << s.earlyNear << ' ' << s.earlyError;
    out << '\n';
}

void Game::record(const LocalScore& play)
{
    if (scores.empty() || play.result.points >= scores[topPlay].result.points)
        topPlay = int(scores.size());
    clears += play.result.clear;
    settings.best = std::max(settings.best,play.result.points);
    scores.push_back(play);
}

void Game::loadScores(std::istream& in)
{
    history.clear();
    scores = {};
    topPlay = clears = 0;
    std::string row;
    while (std::getline(in,row))
    {
        std::istringstream line(row);
        std::string song;
        LocalScore entry{};
        auto& r = entry.result;
        int mode;
        int version;
        if (!(line >> song >> version >> r.points >> r.grade >> r.clear >> r.gauge >> r.maxCombo
                   >> r.perfect >> r.good >> r.miss >> mode >> entry.speed >> entry.assist >> entry.previousBest)) continue;
        const bool custom=song.size()==64 && song.find_first_not_of("0123456789abcdef")==std::string::npos;
        if ((song != bundledChartId && song!="Switchyard" && song!="Undertow" && !custom) || (version!=1 && version!=2) || entry.previousBest < 0 || entry.previousBest > 10000000 || mode < 0 || mode >= ModeCount ||
            r.points < 0 || r.points > 10000000 || r.grade.size() > 5 ||
            !(r.gauge >= 0 && r.gauge <= 1) || r.maxCombo < 0 || r.perfect < 0 ||
            r.good < 0 || r.miss < 0 || entry.speed < 50 || entry.speed > (version==1 ? 250 : 1600) ||
            entry.assist < 0 || entry.assist > 100) continue;
        line >> std::ws;
        if (line.eof()) r.super = -1;
        else if (!(line >> r.super) || r.super < 0 || r.super > r.perfect) continue;
        line >> std::ws;
        if (!line.eof() && (!(line >> entry.rate) || entry.rate < 50 || entry.rate > 150)) continue;
        line >> std::ws;
        auto& s = r.split;
        if (line.eof()) s.earlyNear = -1; // Older runs have aggregate counts only.
        else if (!(line >> s.longHit >> s.laserHit >> s.longError >> s.laserError
                        >> s.earlyCritical >> s.earlyNear >> s.earlyError) ||
                 s.longHit < 0 || s.longHit > r.super || s.laserHit < 0 || s.laserHit > r.super-s.longHit ||
                 s.longError < 0 || s.longError > r.miss || s.laserError < 0 || s.laserError > r.miss-s.longError ||
                 s.earlyCritical < 0 || s.earlyCritical > r.critical() ||
                 s.earlyNear < 0 || s.earlyNear > r.good ||
                 s.earlyError < 0 || s.earlyError > r.chipError()) continue;
        entry.legacySpeed = version==1;
        entry.mode = Mode(mode);
        entry.chartId=song;
        if (song==chart.id) record(entry);
        else history[song].push_back(entry);
    }
}

void Game::request(const std::string& op,const std::string& arg)
{
    songRequest=op;
    songArgument=arg;
    waiting=op!="load";
    loadingId=waiting ? "" : arg;
    if (!waiting)
    {
        if (browser.typing) browser.keyboard(false);
        browser.pinned=false;
        if (browser.filtering) browser.toggleFilters();
        selected=browser.resultKey();
    }
    songStatus=op=="load" ? "Loading chart and audio..." : op=="pick" ? "Choose files on Quest" :
               "Scanning...";
}

void Game::songError(const std::string& description)
{
    waiting=false;
    loadingId.clear();
    songStatus=description;
}

void Game::scanComplete(std::vector<SongInfo> songs,int skipped)
{
    installed=std::move(songs);
    // Retry failed reads after a rescan. Valid results are keyed by KSH content.
    for (auto it=radars.begin();it!=radars.end();)
        if (!it->second) it=radars.erase(it);
        else ++it;
    waiting=false;
    songStatus=std::to_string(installed.size())+" custom charts";
    if (skipped) songStatus+="   /   "+std::to_string(skipped)+" skipped";
    if (page==Page::Home && !skipped) songStatus.clear();
    if (page==Page::Browser)
    {
        openLibrary();
        if (skipped) songStatus=std::to_string(skipped)+" skipped. Check chart headers and audio paths.";
    }
}

void Game::chooseChart(Chart next)
{
    if (next.id!=chart.id)
    {
        if (chart.id==bundledChartId) bundledBest=settings.best;
        history[chart.id]=std::move(scores);
        releaseSession();
        chart=std::move(next);
        for (const auto& entry:installed)
            if (entry.id==chart.id) { chart.song.favoriteId=entry.favoriteId; break; }
        cacheRadar(chart.id,chart.radar);
        scores=std::move(history[chart.id]);
        topPlay=clears=practiceStart=0;
        settings.best=chart.id==bundledChartId ? bundledBest : 0;
        for (int i=0;i<int(scores.size());++i)
        {
            if (scores[i].result.points>=scores[topPlay].result.points) topPlay=i;
            clears+=scores[i].result.clear;
            settings.best=std::max(settings.best,scores[i].result.points);
        }
    }
    waiting=false;
    loadingId.clear();
    songStatus.clear();
    show(Page::Ready);
}

const SkillRadar* Game::hoveredRadar() const
{
    if (page!=Page::Browser || browser.choosingFolder || browser.typing || browser.matches.empty()) return nullptr;
    const auto& id=browser.matches[browser.index].id;
    if (id==chart.id) return &chart.radar;
    if (id==bundled.id) return &bundled.radar;
    const auto it=radars.find(id);
    return it!=radars.end() && it->second ? &*it->second : nullptr;
}

std::string Game::pendingRadar() const
{
    if (waiting || page!=Page::Browser || browser.choosingFolder || browser.typing || browser.matches.empty()) return {};
    const auto& id=browser.matches[browser.index].id;
    return id==chart.id || id==bundled.id || radars.count(id) ? std::string{} : id;
}

void Game::cacheRadar(const std::string& id, std::optional<SkillRadar> radar)
{
    radars[id]=radar;
}

void Game::openKeyboard()
{
    browser.keyboard(true);
    selected=SongBrowser::FirstKey;
    cue=MenuCue::Select;
    ray=false;
    lastStickCursor=input.cursor;
}

void Game::closeBrowser()
{
    if (!loadingId.empty())
    {
        loadingId.clear();
        songRequest.clear();
        songStatus.clear();
        selected=browser.resultKey();
    }
    else if (browser.choosingFolder)
    {
        browser.closeFolders(false);
        selected=SongBrowser::Folder;
    }
    else if (browser.filtering)
    {
        browser.toggleFilters();
        selected=SongBrowser::Filters;
    }
    else if (browser.pinned)
    {
        browser.select(browser.index);
        selected=browser.resultKey();
    }
    else if (browser.typing)
    {
        browser.keyboard(false);
        selected=browser.resultKey();
    }
    else { show(libraryReturn); return; }
    cue=MenuCue::Back;
    armed=false;
    resetStick();
    ray=false;
    lastStickCursor=input.cursor;
}

void Game::songSelect()
{
    if (installed.empty() && included.empty())
    {
        show(page==Page::Ready ? Page::Home : Page::Ready);
        return;
    }
    show(Page::Browser);
    cue=MenuCue::Back;
}

void Game::openLibrary()
{
    if (!waiting) songStatus.clear();
    std::vector<SongInfo> songs=installed;
    songs.insert(songs.end(),included.begin(),included.end());
    songs.push_back(bundled.song);
    for (auto& song:songs)
    {
        song.favorite=favorites.count(song.favoriteKey())!=0;
        if (song.id==chart.id)
        {
            song.best=settings.best;
            song.plays=int(scores.size());
            song.clears=clears;
        }
        else
        {
            if (song.id==bundledChartId) song.best=bundledBest;
            auto it=history.find(song.id);
            if (it==history.end()) continue;
            for (const auto& play:it->second)
            {
                ++song.plays;
                song.clears+=play.result.clear;
                song.best=std::max(song.best,play.result.points);
            }
        }
    }
    auto resume=lastLibrary;
    if (resume.chartId.empty() || page==Page::Ready || page==Page::Results) resume.chartId=chart.id;
    browser.open(std::move(songs),resume);
    selected=browser.resultKey();
}

void TimingExercise::tap()
{
    // The metronome uses raw playback time, never the existing song offset.
    const int beat = std::lround((elapsed-CountInDuration)/Beat);
    if (beat < 0 || beat >= Taps) return;
    const int error = std::lround((elapsed-CountInDuration-beat*Beat)*1000);
    if (beat <= lastBeat || std::abs(error) > 200)
    {
        ++extraTaps;
        return;
    }
    offsets[count++] = error;
    lastBeat = beat;
}

void TimingExercise::finish()
{
    // Require six different clicks in a tight cluster; a couple of missed
    // beats or outliers should not pull the estimate away from the rhythm.
    state = Unsteady;
    if (count < 6 || extraTaps > 2) return;
    std::sort(offsets.begin(),offsets.begin()+count);
    const float median = (offsets[(count-1)/2]+offsets[count/2])*0.5f;
    int consistent = 0;
    for (int i = 0; i < count; ++i)
        if (std::abs(offsets[i]-median) <= 35) ++consistent;
    if (consistent < 6) return;
    suggestedMs = std::clamp(int(std::lround(median/10))*10,-Settings::OffsetLimit,Settings::OffsetLimit);
    state = Preview;
}

const char* Settings::modeTip() const
{
    switch (mode)
    {
    case Mode::Wrist: return "Roll to position. Return to neutral to center.";
    case Mode::Dial: return "Roll each wrist in the laser's direction.";
    case Mode::Arc: return arcade ? "Move each hand sideways to trace the laser." : "Trace up and sideways. Swipe fast turns.";
    case Mode::Point: return "Aim at each ribbon on the white line.";
    case Mode::Knob: return "Twist like tabletop knobs. Clockwise moves right.";
    }
    return "";
}

bool Game::handReady(int hand) const
{
    const auto& controls = trackingSettings();
    if (padButtons() && padLasers()) return true;
    return input.tracked[hand] &&
           (controls.mode != Mode::Arc || input.positioned[hand]) &&
           (controls.mode != Mode::Point || input.aimPositioned[hand]);
}

bool Game::enabled(int row) const
{
    if (page == Page::Cabinet && row == 4) return refreshRates.size() > 1;
    if (page==Page::Browser) return browser.enabled(row);
    if (usingPad() && page == Page::Home && row == 1) return false;
    if (padLasers() && ((page == Page::Ready && row >= FirstLaser && row < BackRow) ||
                        (page == Page::Settings && row == 4))) return false;
    if (page == Page::Practice && row == 2) return ready();
    if (page == Page::Paused && row == 3) return ready();
    if (page == Page::Scores && row != 2)
        return row == 0 ? scoreIndex > 0 : scoreIndex+1 < int(scores.size());
    if (page == Page::Timing && row != 2) return input.tracked[0] && input.tracked[1];
    return row != 0 || (page != Page::Ready && page != Page::Paused) || ready();
}

void Game::recenter()
{
    const auto& controls = trackingSettings();
    neutral = lastPose = input.grips;
    centers = input.hands;
    swipes = {};
    dial = movement = residual = {};
    // Point uses the actual rays, not a hand-relative origin. Seed its filter
    // at the measured positions so a click cannot manufacture a laser turn.
    if (controls.mode == Mode::Point)
        for (int h = 0; h < 2; ++h)
            dial[h] = std::clamp(input.aim[h].x/LaneRadius,-1.f,1.f);
    // Keep the wider release window for a live capture. The next tick checks
    // contact against the new pose; a new run clears it in start().
    if (page != Page::Playing && page != Page::Paused)
    {
        onPath = {};
        proximity = {};
    }
    calibrated = true;
}

// Use physical travel, before clamping to the ends of the arc. A reversal
// cancels the previous gesture so it cannot carry through a zigzag.
void Game::Swipe::update(float x, float dt)
{
    float dx = x-lastX;
    if (!sampled || dt <= 0 || dt > 0.05f || std::abs(dx) > 4.f*dt)
    {
        *this = {};
        sampled = true;
        lastX = x;
        return;
    }
    lastX = x;
    grace = std::max(0.f,grace-dt);
    if (grace == 0) direction = 0;
    if (dx*direction < -0.003f) direction = grace = 0;
    if (dx*velocity < 0 && std::abs(dx) > 0.003f) velocity = travel = 0;
    velocity += (dx/dt-velocity)*(1-std::exp(-dt/0.025f));
    travel = travel*std::exp(-dt/0.065f) + dx;
    if (std::abs(velocity) >= 0.22f && std::abs(travel) >= 0.013f &&
        velocity*travel > 0 && dx*velocity > 0)
    {
        direction = std::copysign(1.f,velocity);
        grace = 0.09f;
    }
}

void Game::track()
{
    const auto& controls = trackingSettings();
    if (!ready()) { calibrated = manualCenter = false; return; }
    if (!calibrated) recenter();
    const float dt = std::clamp(input.frameSeconds,0.001f,0.05f);
    for (int h = 0; h < 2; ++h)
    {
        const float old = dial[h];
        if (controls.mode == Mode::Arc && page == Page::Playing)
            swipes[h].update(input.hands[h].x,input.frameSeconds);
        const auto& cap = input.contact[h];
        if (padLasers() && !cap.fingers)
        {
            movement[h] = std::abs(turns[h]) >= controls.analogDeadZone*0.001f ?
                          turns[h]*controls.analogSensitivity*0.01f : 0.f;
            dial[h] = std::remainder(old+2*movement[h],2.f);
        }
        else if (controls.relativeLasers())
        {
            // Both encoders share sensitivity, jitter rejection and jump limits.
            // At deck height, pressing keys or lifting a hand off the cap
            // must not unwind the turn. Free-air gestures still work above it.
            const bool overDeck = input.optical[h] && controls.arcade && controls.fingerPresses &&
                page==Page::Playing && input.hands[h].y<ArcadeDeck::Height+controls.elevation()+.18f;
            const float change = cap.fingers ? cap.degrees : overDeck ? 0.f :
                controls.mode == Mode::Knob ? knobDelta(lastPose[h],input.grips[h]) :
                                               rollDelta(lastPose[h],input.grips[h]);
            if (std::abs(change) < 45) residual[h] += change;
            const float band = cap.fingers ? 1.f+controls.deadZone*.35f : controls.deadZone*.14f;
            if (overDeck && !cap.fingers) residual[h]=0;
            const float held=std::clamp(residual[h],-band,band);
            const float degrees=residual[h]-held;
            residual[h]=held;
            movement[h]=degrees/(2*controls.range);
            // Match a grabbed cap to the fingers one-to-one. USC still
            // consumes the full sensitivity-adjusted delta.
            const float turn=cap.fingers ? degrees/180.f : 2*movement[h];
            dial[h] = std::remainder(old+turn,2.f);
        }
        else
        {
            float target;
            if (controls.mode == Mode::Arc)
                target = std::clamp((input.hands[h].x-centers[h].x)/reach,-1.f,1.f);
            else if (controls.mode == Mode::Point)
                target = std::clamp(input.aim[h].x/LaneRadius,-1.f,1.f);
            else
                target = twist(neutral[h],input.grips[h],controls.range,controls.deadZone);
            // Smooth resting jitter more than deliberate turns.
            float rate = 38 + 180*std::min(1.f,std::abs(target-old));
            dial[h] = old + (target-old)*(1-std::exp(-rate*dt));
            movement[h] = (dial[h]-old)*0.5f;
        }
        lastPose[h] = input.grips[h];
    }
}

float Sweep::at(float time) const
{
    return from + (to - from) * std::clamp((time - start) / (end - start), 0.f, 1.f);
}

void Input::setAim(int hand, Point origin, const MenuLayout& menu, float aimZ)
{
    // A tracked controller can point away from both gameplay and menu planes.
    aimPositioned[hand] = true;
    aim[hand] = {};
    if (hand == 1)
    {
        pointerOrigin = origin;
        pointing = false;
    }
    Point d = rotate(grips[hand],{0,0,-1});
    auto project = [&](float z) -> Point {
        float t = (z-origin.z)/d.z;
        return {origin.x+t*d.x,origin.y+t*d.y,z};
    };
    if (d.z >= -0.001f) return;
    if (origin.z > aimZ)
    {
        const Point hit = project(aimZ);
        aim[hand] = aimZ == StrikeZ ? hit :
            Point{hit.x/MonitorScale, StrikeY+(hit.y-MonitorStrike)/MonitorScale, StrikeZ};
    }
    if (hand == 1 && origin.z > menu.z())
    {
        const auto hit = project(menu.z());
        cursor = {hit.x/menu.scale(),hit.y/menu.scale(),PanelZ};
        pointing = true;
    }
}

void Fingertip::strike(const Fingertip& previous,float deckOffset,float elevation)
{
    // A joint is at the centre of the finger pad. Count contact at the pad surface,
    // then require a clear lift before another downstroke can count.
    const float press = ArcadeDeck::Top+elevation+.010f, lift = press+.010f;
    key = -1;
    armed = !inferred && tip && tip->y >= lift;
    if (!tip || inferred || armed || previous.inferred || !previous.tip) return;
    if (previous.key >= 0)
    {
        if (ArcadeDeck::key(previous.key).contains({tip->x,tip->y,tip->z-deckOffset},.011f)) key = previous.key;
        return;
    }
    if (!previous.armed) return;
    if (tip->y > press) { armed = true; return; }

    // Intersect the stroke segment with the resting key plane. A fast tap
    // can already be below the deck by the time the next pose arrives.
    const auto from = *previous.tip;
    const float t = (from.y-press)/(from.y-tip->y);
    const Point hit{from.x+t*(tip->x-from.x),press,from.z+t*(tip->z-from.z)-deckOffset};
    for (int i=0; i<=ArcadeDeck::Pause; ++i)
        if (ArcadeDeck::key(i).contains(hit,.006f)) { key = i; break; }
}

void Input::turnDeck(const Input& previous,float deckOffset,float elevation)
{
    for (int h=0; h<2; ++h)
    {
        if (!optical[h]) continue;
        auto center=ArcadeDeck::knob(h);
        center.y+=elevation;
        center.z+=deckOffset;
        auto& cap=contact[h];
        cap={};
        const auto last=previous.contact[h].fingers;
        // A fingertip on the rim can drag it. A thumb and finger on opposite
        // sides turn as a pair, so translating the grip doesn't steer it.
        for (int i=0;i<3;++i)
        {
            const auto& finger=fingers[h][i];
            if (!finger.tip || finger.inferred) continue;
            const auto p=*finger.tip;
            const float margin=(last & (1u<<i)) ? .017f : 0;
            if (p.y<center.y-ArcadeDeck::Cap-.012f-margin || p.y>center.y+.023f+margin) continue;
            if (std::hypot(p.x-center.x,p.z-center.z)<=ArcadeDeck::Radius+.014f+margin)
                cap.fingers|=1u<<i;
        }
        const unsigned common=last & cap.fingers;
        if (!common || frameSeconds>.08f) continue;
        auto direction=[&](const Input& pose) {
            const int i=(common&1) ? 0 : (common&2) ? 1 : 2;
            const auto tip=*pose.fingers[h][i].tip;
            const auto pivot=(common & (common-1)) ?
                *pose.fingers[h][(common&4) ? 2 : 1].tip : center;
            return Point{tip.x-pivot.x,0,tip.z-pivot.z};
        };
        const auto a=direction(previous), b=direction(*this);
        // A tight pinch at the axis has no reliable polar angle. Use palm yaw.
        if (std::min(std::hypot(a.x,a.z),std::hypot(b.x,b.z))<.019f)
            cap.degrees=knobDelta(previous.grips[h],grips[h]);
        else
            cap.degrees=std::atan2(a.x*b.z-a.z*b.x,a.x*b.x+a.z*b.z)*57.29578f;
    }
}

void Input::pressDeck(const Input& previous,float deckOffset,float elevation)
{
    for (int h=0; h<2; ++h)
    {
        if (!optical[h]) continue;
        for (size_t i=0; i<fingers[h].size(); ++i)
        {
            auto& finger = fingers[h][i];
            if (contact[h].fingers & (1u<<i)) continue;
            finger.strike(previous.fingers[h][i],deckOffset,elevation);
            if (finger.key == ArcadeDeck::Pause) menu = true;
            else if (finger.key >= 0) down[finger.key] = true;
        }
    }
}

void Input::setHand(int hand, float trigger, float grip, bool face, const Input& previous)
{
    const auto inner = hand ? RightTrigger : LeftTrigger;
    const auto outer = hand ? RightGrip : LeftGrip;
    down[inner] = trigger > (previous.down[inner] ? 0.35f : 0.55f);
    down[outer] = grip > (previous.down[outer] ? 0.35f : 0.55f);
    down[hand ? A : X] = face;
}

std::vector<std::string> Game::choices() const
{
    auto sensitivity = [&] { return "Analog sens.    "+settings.sensitivityLabel(); };
    auto deadZone = [&] { return "Analog dead zone    0."+std::to_string(1000+settings.analogDeadZone).substr(1); };
    switch (page)
    {
    case Page::Browser:
    {
        std::vector<std::string> labels;
        for (const auto& key : browser.keys) labels.push_back(key.label);
        return labels;
    }
    case Page::Home: return {"Play", "Tutorial", "Settings", "Quit", "Arcade", "Get Songs"};
    case Page::GetSongs: return {"Import files", "Scan folder", "My songs", "Back"};
    case Page::Scores: return {"Newer", "Older", "Back"};
    case Page::Settings:
    {
        const bool point = !padLasers() && settings.mode == Mode::Point;
        return {"Note speed     " + speedLabel(settings.speed),
                padLasers() ? sensitivity() : point ? "Laser Height     " + std::to_string(settings.laserHeightCm()) + " cm" :
                        std::string(trackingSettings().mode == Mode::Knob ? "Knob range     " : "Wrist range     ") +
                        std::to_string(settings.range) + " deg",
                padLasers() ? deadZone() : point ? "Reset Height" : "Dead zone     " + std::to_string(settings.deadZone) + " deg",
                "Calibrate timing     " + std::to_string(settings.offsetMs) + " ms",
                padLasers() ? "Gamepad knobs" : std::string("Laser   ") + settings.modeName(), "Menu comfort",
                "Laser assist    "+std::to_string(settings.assist)+"%", "Display", "Controller input", "Back"};
    }
    case Page::Comfort:
        return {"Distance    " + std::to_string(preview.distanceCm) + " cm",
                "Scale    " + std::to_string(preview.scalePercent) + "%",
                "Reset preview", "Save", "Cancel"};
    case Page::Timing:
        if (timing.hasPreview()) return {"Apply offset", "Try again", "Cancel"};
        return {timing.state == TimingExercise::Intro ? "Start metronome" : "Try again", "Reset to zero", "Cancel"};
    case Page::Ready:
    {
        std::vector<std::string> rows{"Play"};
        rows.insert(rows.end(),std::begin(ModeNames),std::end(ModeNames));
        rows.insert(rows.end(),{"Back","Practice","Scores","Search"});
        return rows;
    }
    case Page::Practice: return {"Start position","Playback speed","Start practice","Back"};
    case Page::Cabinet: return {std::string("View    ")+(settings.arcade ? "Arcade" : "Immersive"),
                                "Track tilt    "+std::string(settings.tilt>0 ? "+" : "")+std::to_string(settings.tilt)+" deg",
                                "Screen    "+std::to_string(settings.screenCm)+" cm",
                                "Chain height    "+std::to_string(settings.chainHeight),
                                "Refresh rate    "+(!enabled(4) ? "System" : settings.refreshHz ?
                                                    std::to_string(settings.refreshHz)+" Hz" : "Auto"),
                                "Deck distance    "+std::to_string(settings.deckCm)+" cm",
                                std::string("Deck height    ")+(settings.deckHeightCm>0 ? "+" : "")+
                                    std::to_string(settings.deckHeightCm)+" cm",
                                std::string("Track roll    ")+(settings.rolls ? "On" : "Off"), "Back"};
    case Page::Controller:
    {
        std::vector<std::string> rows{std::string("Buttons    ")+(padButtons() ? "Gamepad" : "Touch"),
                                   std::string("Lasers    ")+(padLasers() ? "Gamepad" : "Touch"),
                                   sensitivity(),deadZone(),gamepad.active() ? "Rebind gamepad" : "Bind gamepad"};
        rows.push_back(std::string("Finger presses    ")+(settings.fingerPresses ? "On" : "Off"));
        if (gamepad.hasKnobs())
            for (int h=0;h<2;++h)
                rows.push_back(std::string(h ? "VOL-R" : "VOL-L")+"    "+(gamepad.reversed(h) ? "Reversed" : "Normal"));
        rows.push_back("Back");
        return rows;
    }
    case Page::Paused: return {ready() ? "Resume" : "Resume unavailable", "Restart", tutorial ? "Home" : practice ? "Practice" : "Song select",
                               "Note speed    "+speedLabel(noteSpeed())};
    case Page::Speed: return {speedLabel(previewSpeed), "Set for this chart", "Set for all charts", "Cancel"};
    case Page::Results: return {"Retry", "Song select", "Home"};
    default: return {};
    }
}

// The laser styles form a separate column.
// Use the same panel coordinates for drawing and controller hit testing.
float Game::rowX(int index) const
{
    if (page == Page::Browser) return browser.keys[index].x;
    if (page == Page::Practice) return index == 2 ? 0.29f : index == 3 ? -0.55f : 0.f;
    if (page == Page::Speed) return 0.433f;
    if (page == Page::Scores) return (index-1)*0.53f;
    if (page == Page::Ready)
        return index == PlayRow || index == SearchRow ? 0.014f : index == PracticeRow ? 0.683f :
               index == BackRow ? -0.638f : index == ScoresRow ? -0.638f : 0.683f;
    if (page == Page::Results) return index==0 ? 0.f : index==1 ? 0.618f : -0.618f;
    if (page == Page::Home) return index == ArcadeRow ? HomeLogoX : 0.415f;
    return 0.f;
}

float Game::rowWidth(int index) const
{
    if (page == Page::Browser) return browser.keys[index].width;
    if (page == Page::Practice) return index == 2 ? 1.f : index == 3 ? 0.45f : 1.58f;
    if (page == Page::Scores) return 0.48f;
    if (page == Page::Speed) return 0.82f;
    if (page == Page::Controller) return 1.34f;
    if (page == Page::Ready)
        return index == PlayRow || index == SearchRow ? 0.714f : index == PracticeRow ? 0.415f :
               index == BackRow ? 0.395f : index == ScoresRow ? 0.395f : 0.415f;
    if (page == Page::Home) return index == ArcadeRow ? 0.526f : index == 3 ? 0.345f : 0.72f;
    return page == Page::Results ? 0.56f : 1.10f;
}

float Game::rowY(int index) const
{
    if (page == Page::Browser) return browser.keys[index].y;
    if (page == Page::Home)
    {
        constexpr float positions[]={0.417f,0.016f,-0.167f,-0.35f,-0.319f,0.199f};
        return positions[index];
    }
    if (page == Page::GetSongs) return .255f-index*.17f;
    float top = 0.15f;
    if (page == Page::Practice) return index == 0 ? 0.172f : index == 1 ? -0.15f : -0.456f;
    if (page == Page::Settings) return 0.300f - index*0.102f;
    if (page == Page::Controller) return .372f-index*(gamepad.hasKnobs() ? .096f : .125f);
    if (page == Page::Cabinet) return .377f-index*.097f;
    if (page == Page::Speed) return index == 0 ? 0.233f : 0.211f-index*0.194f;
    if (page == Page::Paused && index == 3) return -0.508f;
    if (page == Page::Scores) return -0.525f;
    if (page == Page::Comfort) return 0.20f - index*0.163f;
    if (page == Page::Ready)
    {
        if (index == SearchRow) return 0.552f;
        if (index >= FirstLaser && index < BackRow) return 0.378f-(index-FirstLaser)*0.151f;
        return index == ScoresRow ? -0.184f : -0.532f;
    }
    if (page == Page::Results) return -0.567f;
    if (page == Page::Timing) top = -0.08f;
    return top - index * 0.175f;
}

float Game::rowHalfHeight(int index) const
{
    if (page == Page::Browser) return browser.keys[index].height/2;
    if (page == Page::Home && index==0) return 0.107f;
    if (page == Page::Practice) return index == 0 ? 0.146f : 0.092f;
    if (page == Page::Speed && index == 0) return 0.101f;
    if (page == Page::Controller && gamepad.hasKnobs()) return .043f;
    if (page == Page::Cabinet) return .044f;
    if (page == Page::Controller) return .050f;
    if (page == Page::Ready)
    {
        if (index == SearchRow) return 0.081f;
        if (index >= FirstLaser && index < BackRow) return 0.061f;
        return index == PlayRow ? 0.088f : index == ScoresRow ? 0.049f : 0.068f;
    }
    return page == Page::Settings ? 0.047f : 0.073f;
}

int Game::pointedMode() const
{
    // Cursor coordinates are already in panel space, including comfort scale.
    for (int i = 0; i < ModeCount; ++i)
        if (std::abs(input.cursor.x-modeX(i)) <= TileWidth/2) return i;
    return -1;
}

static constexpr float stickPress = 0.65f, stickRelease = 0.35f;

void Game::resetStick()
{
    // Never carry a held direction through a page change, click or focus loss.
    stick = std::max(std::abs(input.scroll),std::abs(input.horizontal)) <= stickRelease ?
            Stick::Idle : Stick::Blocked;
}

Game::Stick Game::stickStep()
{
    const float x = input.horizontal, y = input.scroll;
    if (std::max(std::abs(x),std::abs(y)) <= stickRelease)
    {
        stick = Stick::Idle;
        return Stick::Idle;
    }
    if (stick == Stick::Blocked) return Stick::Idle;

    // Lock a diagonal to one axis. Opposite flicks need no intervening neutral frame.
    const bool vertical = stick == Stick::Idle ? std::abs(y) >= std::abs(x) :
                          stick == Stick::Up || stick == Stick::Down;
    const float value = vertical ? y : x;
    // Rolling off the active axis pauses it; only a centered stick unlocks
    // the other axis. A reversal on this axis still takes effect immediately.
    if (std::abs(value) <= stickRelease) return Stick::Idle;
    const Stick direction = vertical ? (value > 0 ? Stick::Up : Stick::Down) :
                                       (value > 0 ? Stick::Right : Stick::Left);
    if (stick != direction)
    {
        if (std::abs(value) <= stickPress) return Stick::Idle;
        stick = direction;
        repeatIn = 0.38f;
        return direction;
    }
    // Analog settings and practice sliders repeat horizontally. Keep fractional
    // time across frames, but never queue a burst of steps after a stalled frame.
    const bool repeats = page == Page::Browser || (page==Page::Cabinet && (selected==5 || selected==6)) || (page == Page::Practice && selected < 2) ||
                         (page == Page::Controller && (selected == 2 || selected == 3));
    if (!vertical && !repeats) return Stick::Idle;
    constexpr float interval = 0.13f;
    repeatIn -= std::clamp(input.frameSeconds,0.f,interval);
    if (repeatIn > 0) return Stick::Idle;
    repeatIn += interval;
    return direction;
}

void Game::selectRow(int row)
{
    if (page==Page::Browser)
    {
        const int target=browser.resultIndex(row);
        if (target>=0 && (target!=browser.index || browser.pinned)) browser.select(target);
    }
    if (selected == row) return;
    selected = row;
    cue = MenuCue::Move;
    focusFeedback = 1;
    activationFeedback = 0;
}

void Game::show(Page next)
{
    if (page==Page::Browser && !waiting) lastLibrary=browser.position();
    startPending = speedChanged = false;
    speedTravel = speedFeedback = scrollTravel = 0;
    pageEntered = menuTime;
    scrubbing = false;
    if (next == Page::Home || next == Page::Ready) practice = false;
    const bool back = next == Page::Home || (next == Page::Ready && page != Page::Home) ||
                      (next == Page::Settings && page != Page::Home);
    cue = next == Page::Playing || next == Page::Metronome ? MenuCue::None :
          next == Page::Results ? MenuCue::Complete : back ? MenuCue::Back : MenuCue::Select;
    if (next == Page::Ready || next == Page::Settings)
    {
        calibrated = manualCenter = false;
        centerFeedback = 0;
    }
    if (next == Page::Speed)
    {
        speedReturn = page;
        previewSpeed = noteSpeed();
    }
    if (next == Page::Playing)
    {
        swipes = {};
        lastPose = input.grips;
        movement = residual = {};
        if (!paused()) buttons = {};
    }
    // Return to the entry that opened the submenu, not its Back row.
    selected = 0;
    if (next == Page::Home)
    {
        if (tutorial) { selected = 1; tutorial = false; }
        if (page == Page::Settings) selected = 2;
        if (page == Page::GetSongs) selected = GetSongsRow;
    }
    else if (next == Page::Settings && page == Page::Controller) selected = 8;
    else if (next == Page::Settings && page == Page::Cabinet) selected = 7;
    else if (next == Page::Browser)
    {
        libraryReturn=page==Page::GetSongs ? page : Page::Home;
        openLibrary();
    }
    else if (next == Page::Scores)
    {
        scoreIndex = 0;
        selected = scores.size() > 1 ? 1 : 2;
    }
    else if (next == Page::Comfort) preview = settings.menu;
    else if (next == Page::Settings && page == Page::Comfort)
    {
        previewMenu(settings.menu);
        selected = 5;
    }
    else if (next == Page::Settings && (page == Page::Timing || page == Page::Metronome))
    {
        selected = 3;
        timing = {};
    }
    page = next;
    focusFeedback = page == Page::Playing || page == Page::Quit ? 0.f : 1.f;
    activationFeedback = 0;
    resetStick();
    ray = false;
    lastStickCursor = input.cursor;
    armed = false;
}

void Game::previewMenu(MenuLayout layout)
{
    preview = layout;
    // The current ray was sampled before this edit. Reproject immediately so
    // the rendered cursor stays on that ray even on the first preview frame.
    if (input.aimPositioned[1]) input.setAim(1,input.pointerOrigin,preview);
    lastStickCursor = input.cursor;
    ray = false;
    focusFeedback = 0;
    activationFeedback = 1;
}

void Game::chooseMode(Mode mode)
{
    if (settings.mode != mode)
    {
        cue = MenuCue::Change;
        settings.mode = mode;
        calibrated = manualCenter = false;
        centerFeedback = 0;
        // Do not display the previous mode's movement or lose the first turn
        // after selection.
        if (page == Page::Ready)
        {
            if (ready()) recenter();
            else dial = movement = {};
        }
    }
    if (modeRow(selected) || (page==Page::Ready && selected>=FirstLaser && selected<BackRow))
    {
        focusFeedback = 0;
        activationFeedback = 1;
    }
}

void Game::bindPad()
{
    binding = true;
    previousPad = gamepad;
    previousPad.release();
    gamepad.begin();
    dial = movement = {};
    calibrated = false;
}

void Game::seek()
{
    practiceStart = std::clamp(int(std::lround((input.cursor.x/SeekWidth+0.5f)*lastStart())),0,lastStart());
}

void Game::toggleArcade()
{
    settings.arcade = !settings.arcade;
    fadeRemaining = 2*FadeHalf;
    cue = MenuCue::Change;
    armed = false;
}

uint8_t Game::blackout() const
{
    // The eye buffers blend in linear light. Ease the perceived brightness.
    const float t = std::abs(fadeRemaining-FadeHalf)/FadeHalf;
    const float light = t*t*(3-2*t);
    return uint8_t(std::lround(255*(1-light*light)));
}

void Game::adjust(int setting, int direction)
{
    if (page == Page::Practice)
    {
        if (setting == 0) practiceStart = std::clamp(practiceStart+direction,0,lastStart());
        if (setting == 1) practiceRate = std::clamp(practiceRate+5*direction,50,150);
        return;
    }
    if (page == Page::Speed)
    {
        previewSpeed = std::clamp(previewSpeed+10*direction,50,1600);
        cue = MenuCue::Change;
        return;
    }
    if (page == Page::Controller && setting < 2)
    {
        if (!gamepad.active() || (setting == 1 && !gamepad.hasKnobs())) bindPad();
        else
        {
            bool& source = setting ? useLasers : useButtons;
            source = !source;
            calibrated = false;
            dial = movement = {};
        }
        cue = MenuCue::Change;
        return;
    }
    if (page == Page::Controller || (page == Page::Settings && padLasers() && (setting == 1 || setting == 2)))
    {
        const int row = page == Page::Controller ? setting : setting+1;
        if (row == 2) settings.analogSensitivity = std::clamp(settings.analogSensitivity+5*direction,5,2000);
        else if (row == 3) settings.analogDeadZone = std::clamp(settings.analogDeadZone+direction,0,100);
        else if (row==5) settings.fingerPresses=!settings.fingerPresses;
        else if (gamepad.hasKnobs() && (row==6 || row==7)) gamepad.reverse(row-6);
        else return;
        cue = MenuCue::Change;
        return;
    }
    if (page == Page::Cabinet)
    {
        if (setting == 0) return toggleArcade();
        else if (setting == 1) settings.tilt = std::clamp(settings.tilt+direction*2,-8,8);
        else if (setting == 2) settings.screenCm = std::clamp(settings.screenCm+direction*4,
                                                            Settings::MinScreenCm,Settings::MaxScreenCm);
        else if (setting == 3) settings.chainHeight=std::clamp(settings.chainHeight+direction,-2,2);
        else if (setting == 7) settings.rolls=!settings.rolls;
        else if (setting == 6) settings.deckHeightCm=std::clamp(settings.deckHeightCm+direction*2,-12,14);
        else if (setting == 5) settings.deckCm=std::clamp(settings.deckCm+direction*2,21,37);
        else if (setting == 4 && enabled(setting))
        {
            const auto current = std::find(refreshRates.begin(),refreshRates.end(),settings.refreshHz);
            const int index = int(current-refreshRates.begin());
            settings.refreshHz = refreshRates[std::clamp(index+direction,0,int(refreshRates.size())-1)];
        }
        else return;
        cue = MenuCue::Change;
        return;
    }
    if (page == Page::Comfort)
    {
        auto layout = preview;
        if (setting == 0)
            layout.distanceCm = std::clamp(layout.distanceCm+10*direction,MenuLayout::NearCm,MenuLayout::FarCm);
        else if (setting == 1)
            layout.scalePercent = std::clamp(layout.scalePercent+5*direction,MenuLayout::MinScale,MenuLayout::MaxScale);
        else return;
        cue = MenuCue::Change;
        previewMenu(layout);
        return;
    }
    auto cycle = [&](int& value, int step, int min, int max)
    {
        value += direction * step;
        if (value > max) value = min;
        if (value < min) value = max;
    };
    switch (setting)
    {
    case 0: cycle(settings.speed,10,50,1600); break;
    case 1:
        if (trackingSettings().mode == Mode::Point) settings.adjustLaserHeight(direction);
        else cycle(settings.range,5,20,60);
        break;
    case 2:
        if (settings.mode == Mode::Point) settings.resetLaserHeight();
        else cycle(settings.deadZone,1,0,8);
        break;
    case 3: cycle(settings.offsetMs,10,-Settings::OffsetLimit,Settings::OffsetLimit); break;
    case 6: cycle(settings.assist,10,0,100); break;
    case 4:
        chooseMode(Mode((int(settings.mode)+direction+ModeCount)%ModeCount));
        return;
    default: return; // Back has no sideways adjustment.
    }
    cue = MenuCue::Change;
    // Page changes give immediate feedback by showing the destination.
    // Only acknowledge edits on the row that actually received them.
    if (page == Page::Settings)
    {
        focusFeedback = 0;
        activationFeedback = 1;
    }
}

void Game::activate(bool pointer)
{
    if (!enabled(selected)) return;
    // Settings and mode changes stay on this page. Require release there too,
    // so overlapping trigger and A presses cannot commit the same row twice.
    armed = false;
    if (modeRow(selected))
    {
        if (pointer) chooseMode(Mode(pointedMode()));
        else adjust(4,1);
        return;
    }
    switch (page)
    {
    case Page::Home:
        if (selected == ArcadeRow) toggleArcade();
        else if (selected == 1) startTutorial();
        else if (selected == GetSongsRow) show(Page::GetSongs);
        else if (selected == 0) show(installed.empty() && included.empty() ? Page::Ready : Page::Browser);
        else show(selected == 2 ? Page::Settings : Page::Quit);
        break;
    case Page::Cabinet:
        if (selected == 8) show(Page::Settings);
        else adjust(selected,pointer && input.cursor.x < rowX() ? -1 : 1);
        break;
    case Page::Controller:
        if (selected == (gamepad.hasKnobs() ? 8 : 6)) show(Page::Settings);
        else if (selected == 4) bindPad();
        else adjust(selected,pointer && input.cursor.x < rowX() ? -1 : 1);
        break;
    case Page::Scores:
        if (selected == 2) show(Page::Ready);
        else browseScore(selected == 1 ? 1 : -1);
        break;
    case Page::Comfort:
        if (selected < 2) adjust(selected,pointer && input.cursor.x < rowX() ? -1 : 1);
        else if (selected == 2) previewMenu({});
        else
        {
            if (selected == 3) settings.menu = preview;
            show(Page::Settings);
        }
        break;
    case Page::Settings:
        if (selected == 9) show(Page::Home);
        else if (selected == 8) show(Page::Controller);
        else if (selected == 7) show(Page::Cabinet);
        else if (selected == 5) show(Page::Comfort);
        else if (selected == 3) show(Page::Timing);
        else adjust(selected,1);
        break;
    case Page::Timing:
    {
        const bool preview = timing.hasPreview();
        if (selected == 2) show(Page::Settings);
        else if (preview && selected == 0)
        {
            settings.offsetMs = timing.suggestedMs;
            show(Page::Settings);
        }
        else if (!preview && selected == 1)
        {
            timing = {};
            timing.state = TimingExercise::Reset;
            show(Page::Timing);
        }
        else
        {
            timing = {};
            show(Page::Metronome);
        }
        break;
    }
    case Page::Speed:
        if (selected == 0) adjust(0,pointer && input.cursor.x < rowX() ? -1 : 1);
        else
        {
            if (selected == 1) mapSpeeds[activeChart().id] = previewSpeed;
            if (selected == 2)
            {
                settings.speed = previewSpeed;
                mapSpeeds.clear();
            }
            show(speedReturn);
        }
        break;
    case Page::Practice:
        if (selected == 0 && pointer)
        {
            scrubbing = true;
            seek();
        }
        else if (selected < 2 && !pointer) selectRow(selected+1);
        else if (selected == 1) adjust(1,input.cursor.x < 0 ? -1 : 1);
        else if (selected == 2) { practice = true; start(); }
        else show(Page::Ready);
        break;
    case Page::GetSongs:
        if (selected==0) request("pick");
        else if (selected==1) request("scan");
        else if (selected==2) { browser={}; show(Page::Browser); }
        else show(Page::Home);
        break;
    case Page::Browser:
        if (selected==SongBrowser::Back) closeBrowser();
        else if (!browser.typing && selected==SongBrowser::Folder)
        {
            browser.showFolders();
            selected=browser.resultKey();
            cue=MenuCue::Select;
        }
        else if (browser.choosingFolder && browser.resultIndex(selected)>=0)
        {
            browser.closeFolders(true);
            selected=browser.resultKey();
            cue=MenuCue::Select;
        }
        else if (browser.localList() && selected==SongBrowser::Filters)
        {
            browser.toggleFilters();
            selected=browser.filtering ? SongBrowser::Status : browser.resultKey();
            cue=MenuCue::Select;
        }
        else if (browser.localList() && selected==SongBrowser::Star)
        {
            const auto id=browser.matches[browser.index].favoriteKey();
            if (!favorites.erase(id)) favorites.insert(id);
            browser.setFavorite(id,favorites.count(id)!=0);
            if (browser.matches.empty()) selected=SongBrowser::FavoriteFilter;
            cue=MenuCue::Change;
            activationFeedback=1;
        }
        else if (browser.localList() && selected>=SongBrowser::FirstDifficulty)
        {
            const bool more=!browser.difficulty(selected);
            browser.chooseDifficulty(selected);
            selected=more ? SongBrowser::FirstDifficulty : SongBrowser::Continue;
            cue=MenuCue::Change;
        }
        else if (!browser.typing && selected==SongBrowser::Search) openKeyboard();
        else if (browser.resultIndex(selected)>=0 && browser.chartCount()>1)
        {
            if (browser.typing) browser.keyboard(false);
            if (browser.filtering) browser.toggleFilters();
            // Lock the preview while the pointer crosses neighboring songs.
            browser.pinned=true;
            selected=browser.difficultyKey();
            cue=MenuCue::Select;
        }
        else if (browser.resultIndex(selected)>=0 || (browser.localList() && selected==SongBrowser::Continue))
        {
            const auto& song=browser.matches[browser.index];
            if (song.id==chart.id) show(Page::Ready);
            else if (song.id==bundledChartId) chooseChart(bundled);
            else if (song.id!=loadingId) request("load",song.id);
        }
        else
        {
            songStatus.clear();
            browser.press(selected);
            if (selected==SongBrowser::Clear && browser.localList() && !browser.filtering)
                selected=browser.resultKey();
            cue=MenuCue::Change;
            activationFeedback=1;
        }
        break;
    case Page::Ready:
        if (selected == SearchRow)
        {
            show(Page::Browser);
            openKeyboard();
        }
        else if (selected == PracticeRow) show(Page::Practice);
        else if (selected == BackRow) songSelect();
        else if (selected == ScoresRow) show(Page::Scores);
        else if (selected >= FirstLaser && selected < BackRow) chooseMode(Mode(selected-FirstLaser));
        else start();
        break;
    case Page::Paused:
        if (selected == 3) show(Page::Speed);
        else if (tutorial && selected == 1) startTutorial();
        else if (tutorial && selected == 2) show(Page::Home);
        else if (practice && selected == 2) show(Page::Practice);
        else if (selected == 1 && ready()) start();
        else if (selected == 2) songSelect();
        else show(selected == 0 ? Page::Playing : Page::Ready);
        break;
    case Page::Results:
        if (selected == 0 && ready()) start();
        else if (selected == 1) songSelect();
        else show(selected == 2 ? Page::Home : Page::Ready);
        break;
    default: show(Page::Home);
    }
}

int Game::hoveredScore() const
{
    if (!input.pointing || std::abs(input.cursor.x+0.491f) > 0.368f) return -1;
    for (int i=0; i<ScoreRows && scorePage()+i<int(scores.size()); ++i)
        if (std::abs(input.cursor.y-scoreRowY(i)) < 0.08f) return scorePage()+i;
    return -1;
}

void Game::browseScore(int delta)
{
    const int count = int(scores.size());
    if (!count) return;
    const int next = std::clamp(scoreIndex+delta,0,count-1);
    if (next != scoreIndex) cue = MenuCue::Move;
    scoreIndex = next;
    if (!enabled(selected) && count > 1) selected = scoreIndex ? 0 : 1;
}

// One 25-measure KSH chart uses the normal song clock and USC session.
// A rest before each laser pair allows a change of gesture and neutral pose.
void Game::startTutorial()
{
    if (!tutorialMap.full)
    {
        std::string ksh =
            "title=Tutorial\nt=120\nlevel=1\no=0\n--\n"
            "0000|00|--\n--\n"
            "1000|00|--\n0100|00|--\n--\n"
            "0010|00|--\n0001|00|--\n--\n"
            "0000|20|--\n0000|02|--\n--\n"
            "1001|00|--\n0000|00|--\n--\n"
            "0200|00|--\n0200|00|--\n0200|00|--\n0000|00|--\n--\n"
            "0020|00|--\n0020|00|--\n0020|00|--\n0000|00|--\n--\n"
            "0000|I0|--\n0000|I0|--\n0000|I0|--\n0000|00|--\n--\n"
            "0000|0B|--\n0000|0B|--\n0000|0B|--\n0000|00|--\n--\n";
        for (int i = 0; i < ModeCount; ++i)
            ksh += "0000|00|--\n--\n"
                   "0000|00|P-\n0000|00|B-\n0000|00|:-\n0000|00|P-\n--\n"
                   "0000|00|-P\n0000|00|-b\n0000|00|-:\n0000|00|-P\n--\n";
        tutorialMap = parseChart(ksh+"0000|00|--\n--\n","tutorial");
    }
    buttons = {};
    tutorial = true;
    demo = settings;
    demo.mode = Mode::Wrist;
    manualCenter = false;
    centerFeedback = 0;
    start();
}

void Game::updateTutorial(float seconds)
{
    const int section = std::clamp(int((seconds-18)/6),0,ModeCount-1);
    if (demo.mode == Mode(section)) return;
    demo.mode = Mode(section);
    calibrated = manualCenter = false;
    centerFeedback = 0;
    swipes = {};
    proximity = {};
    onPath = {};
}

void Game::suspend()
{
    pulse = {};
    centered = false;
    scrubbing = false;
    if (page == Page::Playing || page == Page::Speed) show(Page::Paused);
    else if (page == Page::Comfort) show(Page::Settings);
    else if (page == Page::Metronome || page == Page::Timing)
    {
        timing = {};
        timing.state = TimingExercise::Interrupted;
        show(Page::Timing);
    }
    else stick = Stick::Blocked;
    armed = false;
}

// Accumulate signed travel instead of counting motion events or frames.
static int knobSteps(float& remainder, float delta, float step)
{
    remainder += delta;
    const int steps = int(remainder/step);
    remainder -= steps*step;
    return steps;
}

void Game::readGamepad()
{
    const auto pad = gamepad.read();
    if (!usingPad()) return;
    turns = pad.turns;
    if (page == Page::Playing)
    {
        if (padButtons()) std::copy_n(pad.keys.begin(),6,input.down.begin());
        if (pad.startPressed)
        {
            startPending = true;
            speedChanged = false;
            speedTravel = 0;
        }
        if (startPending)
        {
            const int steps = knobSteps(speedTravel,pad.speedTurn,.10f);
            if (steps)
            {
                const int speed = std::clamp(noteSpeed()+10*steps,50,1600);
                if (speed != noteSpeed()) mapSpeeds[activeChart().id] = speed;
                speedChanged = true;
                speedFeedback = 1.f;
            }
            if (pad.startReleased)
            {
                input.back |= !speedChanged && std::abs(speedTravel)<.025f;
                startPending = false;
            }
        }
        if (padLasers()) input.center = 0;
    }
    else
    {
        if (paused() && padButtons())
            for (int i=0;i<6;++i) buttons[i] = buttons[i] && pad.keys[i];
        if (pad.keys[0] || pad.keys[3]) input.scroll = int(pad.keys[0])-int(pad.keys[3]);
        if (pad.keys[1] || pad.keys[2]) input.horizontal = int(pad.keys[2])-int(pad.keys[1]);
        input.back |= pad.keys[4];
        input.down[Input::A] |= pad.keys[6];
    }
}

void Game::update(const Input& next, float audioSeconds)
{
    updateFrame(next,audioSeconds);
    if (!loadingId.empty() && (page!=Page::Browser || !browser.localList() ||
        browser.filtering || browser.matches.empty() || browser.matches[browser.index].id!=loadingId))
    {
        loadingId.clear();
        songRequest.clear();
        songStatus.clear();
    }
}

void Game::updateFrame(const Input& next,float audioSeconds)
{
    cue = MenuCue::None;
    roomTime = std::fmod(roomTime + std::clamp(next.frameSeconds,0.f,0.1f),1200.f);
    if (page != Page::Playing) menuTime += std::clamp(next.frameSeconds,0.f,0.1f);
    pulse = {};
    const bool hadLeft = handReady(0), hadRight = handReady(1);
    Input previous = input;
    input = next;
    speedFeedback = std::max(0.f,speedFeedback-std::max(0.f,input.frameSeconds));
    if (input.optical != previous.optical) calibrated = manualCenter = false;
    if (gamepad.learning())
    {
        if (input.back && !previous.back) { gamepad = previousPad; binding = false; }
        else if (gamepad.waitingForKnobs() && input.down[Input::A] && !previous.down[Input::A])
        {
            gamepad.finishButtons();
            useButtons = true;
            useLasers = binding = false;
            armed = false;
        }
        return;
    }
    if (gamepad.active())
    {
        if (binding)
        {
            if (selected == 0 || selected == 1)
            {
                useButtons = selected == 0 || (previousPad.active() && useButtons);
                useLasers = selected == 1;
            }
            else if (!previousPad.hasKnobs()) useButtons = useLasers = true;
            binding = false;
        }
        readGamepad();
    }
    if (tutorial && page == Page::Playing) updateTutorial(audioSeconds-settings.offsetMs*0.001f);
    // Merge optical contacts after reading USB so either can play the deck.
    if (page==Page::Playing && settings.arcade && settings.fingerPresses)
    {
        if (trackingSettings().relativeLasers())
            input.turnDeck(previous,settings.deckOffset(),settings.elevation());
        input.pressDeck(previous,settings.deckOffset(),settings.elevation());
    }
    if ((page == Page::Ready || page == Page::Scores || page == Page::Browser) && std::abs(input.rightScroll) > std::abs(input.scroll))
        input.scroll = input.rightScroll;
    const bool left = handReady(0), right = handReady(1);
    const bool tracked = left && right;
    const bool back = input.back && !previous.back;
    centered = false;
    centerFeedback = tracked ? std::max(0.f,centerFeedback - std::max(0.f,input.frameSeconds)) : 0.f;
    const bool menu = input.menu && !previous.menu;
    if (paused() || (page == Page::Playing && (!tracked || back || menu)))
    {
        // The next setHand uses input.down for trigger/grip hysteresis. An
        // unavailable hand's zero or stale press must not change that history.
        // A real release ends a hold; a later menu press cannot restore it.
        auto pauseHand = [&](bool available, Input::Lane trigger, Input::Lane grip, Input::Lane face) {
            for (auto lane : {trigger,grip,face})
            {
                if (!available) input.down[lane] = previous.down[lane];
                else if (!padButtons() && !input.down[lane]) buttons[lane] = false;
            }
        };
        pauseHand(left,Input::LeftTrigger,Input::LeftGrip,Input::X);
        pauseHand(right,Input::RightTrigger,Input::RightGrip,Input::A);
    }
    // Freeze before tracking can invalidate calibration or USC can judge this frame.
    if ((page == Page::Playing || page == Page::Speed) && !tracked) { suspend(); return; }
    if (page == Page::Playing && menu) { suspend(); return; }
    // Inactive actions can read as released, then reappear held on recovery.
    if ((page == Page::Paused || page == Page::Ready) &&
        (left != hadLeft || right != hadRight))
    {
        resetStick();
        armed = false;
    }
    centered = !trackingSettings().relativeLasers() && (input.center & ~previous.center) && tracked &&
               (page == Page::Playing || page == Page::Ready ||
                (page == Page::Paused && armed));
    if (centered)
    {
        recenter();
        manualCenter = true;
        centerFeedback = CenterDuration;
        pulse = {0.24f,0.24f};
    }
    if (page == Page::Timing && timing.hasPreview() && (!input.tracked[0] || !input.tracked[1]))
    {
        suspend();
        return;
    }
    if (page == Page::Metronome)
    {
        if (back) { show(Page::Settings); return; }
        if (!input.tracked[0] || !input.tracked[1]) { suspend(); return; }
        timing.elapsed = audioSeconds;
        if (audioSeconds >= TimingExercise::Duration)
        {
            timing.finish();
            show(Page::Timing);
        }
        else if (input.down[Input::A] && !previous.down[Input::A]) timing.tap();
        return;
    }
    if (page==Page::Playing && settings.arcade && trackingSettings().mode==Mode::Point && roll)
    {
        // Invert the monitor's rotation before judging the two pointer rays.
        const float cs=std::cos(roll), sn=std::sin(roll), pivot=trackingSettings().strikeY();
        for (auto& p:input.aim)
            if (p.z==StrikeZ) p={cs*p.x+sn*(p.y-pivot),pivot+cs*(p.y-pivot)-sn*p.x,p.z};
    }
    if (page == Page::Playing || page == Page::Ready || (page == Page::Controller && padLasers())) track();
    if (page == Page::Playing)
    {
        if (back) { suspend(); return; }
        for (size_t i = 0; i < buttons.size(); ++i)
        {
            buttons[i] = input.down[i] && (buttons[i] || !previous.down[i]);
            // Give even a single-frame tap a visible spring return. Scoring
            // still consumes the unmodified button state on this frame.
            keyTravel[i] = buttons[i] ? 1.f : std::max(0.f,keyTravel[i]-std::max(0.f,input.frameSeconds)/.075f);
        }
        time = audioSeconds - settings.offsetMs * 0.001f * (playbackRate()/100.f);
        tick();
        if (time >= activeChart().duration)
        {
            if (tutorial) { show(Page::Home); return; }
            if (practice) { show(Page::Practice); return; }
            previousBest = settings.best;
            record({score,trackingSettings().mode,noteSpeed(),settings.assist,previousBest,playbackRate(),chart.id});
            show(Page::Results);
        }
        return;
    }
    if (page == Page::Quit) return;
    // Advance once per input frame, even while a button is held. Drawing the
    // same frame for either eye must not advance or retrigger the animation.
    const float dt = std::max(0.f,input.frameSeconds);
    focusFeedback = std::max(0.f,focusFeedback - dt/0.14f);
    activationFeedback = std::max(0.f,activationFeedback - dt/0.18f);
    if (fadeRemaining > 0)
    {
        // Always present one fully black frame, even if the frame interval
        // straddles the midpoint. Ignore menu actions while the room changes.
        const float stop = fadeRemaining > FadeHalf ? FadeHalf : 0.f;
        fadeRemaining = std::max(stop,fadeRemaining-std::min(dt,0.05f));
        resetStick();
        return;
    }
    if (waiting && (page==Page::Browser || page==Page::GetSongs)) { resetStick(); return; }
    if (input.center && tracked)
    {
        // Bringing the hands to rest moves the pointer. Keep the current row
        // until the player moves the ray again or deliberately clicks it.
        resetStick();
        ray = false;
        lastStickCursor = input.cursor;
        return;
    }
    // Only the available controller can operate the recovery menu. A missing
    // hand can still report button and stick actions, including spurious edges.
    const bool recovering = page == Page::Paused && !tracked;
    const bool useLeft = !recovering || left;
    const bool useRight = !recovering || right;
    // A fresh flick can begin on the same frame the confirm button is
    // released. Only button actions and pointer hover wait for the next frame.
    if (scrubbing)
    {
        scrubbing = input.down[Input::RightTrigger] && input.pointing;
        if (scrubbing)
        {
            seek();
            return;
        }
    }
    const bool buttonsReady = armed;
    if (!armed)
    {
        // A lane already down in USC is not a menu press. Keep it held while
        // arming B; activation below still requires a new edge.
        auto pending = [&](Input::Lane lane) {
            return input.down[lane] && !(paused() && buttons[lane]);
        };
        armed = !(useRight && (input.back || pending(Input::A) || pending(Input::RightTrigger))) &&
                !(recovering && left && pending(Input::X));
        if (!armed)
        {
            resetStick();
            return;
        }
    }
    if (buttonsReady && page == Page::Ready && !padLasers() && input.down[Input::X] && !previous.down[Input::X])
    {
        selectRow(0);
        pulse[0] = 0.16f;
        adjust(4,1);
        resetStick();
        ray = false;
        lastStickCursor = input.cursor;
        return;
    }
    if (buttonsReady && menu && page == Page::Paused && tracked) { show(Page::Playing); return; }
    if (buttonsReady && page == Page::Speed && (menu || back)) { show(speedReturn); return; }
    if (buttonsReady && useRight && back)
    {
        if (page == Page::Paused)
        {
            if (tracked) show(Page::Playing);
        }
        else if (page == Page::Timing || page == Page::Comfort || page == Page::Cabinet || page == Page::Controller) show(Page::Settings);
        else if (page==Page::Browser) closeBrowser();
        else if (page == Page::Ready || page == Page::Results) songSelect();
        else if (page == Page::Practice || page == Page::Scores) show(Page::Ready);
        else if (page != Page::Home) show(Page::Home);
        return;
    }
    // Confirm the visible row before applying a repeat or a new hover. An
    // explicit trigger click still targets the pointer, even during a hold.
    const bool confirm = (useRight && input.down[Input::A] && !previous.down[Input::A]) ||
                         (recovering && left && input.down[Input::X] && !previous.down[Input::X]);
    const bool pointing = useRight && input.pointing;
    const bool trigger = pointing && input.down[Input::RightTrigger] && !previous.down[Input::RightTrigger];
    auto pointAtRow = [&] {
        const int count = page==Page::Browser ? int(browser.keys.size()) : int(choices().size());
        for (int i = 0; i < count; ++i)
        {
            if (page==Page::Browser && (!browser.enabled(i) ||
                // A drifting pointer must not replace a confirmed song. A
                // trigger click or deliberate stick movement can still switch.
                ((browser.pinned || !loadingId.empty()) && !trigger && browser.resultIndex(i)>=0))) continue;
            if (std::abs(input.cursor.y-rowY(i)) > rowHalfHeight(i)) continue;
            if (modeRow(i) ? pointedMode() < 0 : std::abs(input.cursor.x-rowX(i)) > rowWidth(i)/2) continue;
            selectRow(i);
            return true;
        }
        return false;
    };
    if (buttonsReady && (confirm || trigger))
    {
        resetStick();
        if (trigger && page == Page::Scores && hoveredScore() >= 0)
        {
            browseScore(hoveredScore()-scoreIndex);
            pulse[1] = 0.16f;
            armed = false;
            return;
        }
        const bool clicked = trigger && pointAtRow();
        if ((clicked || confirm) && enabled(selected))
        {
            // Only physical Touch presses get a click. A bound gamepad also
            // synthesizes A for menu navigation, but has no Touch actuator.
            if (clicked || next.down[Input::A]) pulse[1] = 0.16f;
            else if (recovering && next.down[Input::X]) pulse[0] = 0.16f;
            activate(clicked);
        }
        return;
    }

    int knobScroll = 0;
    if (page == Page::Paused && usingPad() && gamepad.hasKnobs())
        knobScroll = knobSteps(scrollTravel,turns[0]+turns[1],.16f);
    const Stick step = knobScroll ? (knobScroll>0 ? Stick::Down : Stick::Up) :
                       useLeft ? stickStep() : Stick::Idle;
    if (knobScroll || (useLeft && stick != Stick::Idle))
    {
        ray = false;
        lastStickCursor = input.cursor;
        if (page == Page::Browser && step != Stick::Idle)
        {
            const int dx = int(step==Stick::Right)-int(step==Stick::Left);
            const int dy = int(step==Stick::Up)-int(step==Stick::Down);
            const auto old=browser.index;
            selectRow(browser.move(selected,dx,dy));
            if (old!=browser.index) { cue=MenuCue::Move; focusFeedback=1; }
        }
        else if (page == Page::Scores && (step == Stick::Up || step == Stick::Down))
            browseScore(step == Stick::Down ? 1 : -1);
        else if (step == Stick::Up || step == Stick::Down ||
                 ((page == Page::Scores || page == Page::Results) && (step == Stick::Left || step == Stick::Right)))
        {
            const int count = static_cast<int>(choices().size());
            const int direction = step == Stick::Up || step == Stick::Left ? -1 : 1;
            int row = selected;
            int moves = knobScroll ? std::min(std::abs(knobScroll),count-1) : 1;
            do
            {
                if (page==Page::Home)
                {
                    constexpr int order[]={0,GetSongsRow,1,2,3,ArcadeRow};
                    const int i=int(std::find(std::begin(order),std::end(order),row)-std::begin(order));
                    row=order[(i+count+direction)%count];
                }
                else row=(row+count+direction)%count;
            }
            while (!enabled(row) || --moves>0);
            selectRow(row);
        }
        else if (step == Stick::Left || step == Stick::Right)
        {
            const int direction = step == Stick::Right ? 1 : -1;
            if (page == Page::Settings || page == Page::Comfort || page == Page::Cabinet || page == Page::Controller)
            {
                if (enabled(selected)) adjust(selected,direction);
            }
            else if (page == Page::Home && (direction < 0 || selected == ArcadeRow))
                selectRow(direction < 0 ? ArcadeRow : 0);
            else if (page == Page::Practice) adjust(selected,direction);
            else if (page == Page::Ready)
            {
                int row = PlayRow;
                if (selected == PlayRow) row = direction < 0 ? BackRow : PracticeRow;
                else if (selected == BackRow && direction < 0) row = ScoresRow;
                else if (selected == PracticeRow && direction > 0) row = FirstLaser+int(settings.mode);
                else if (selected >= FirstLaser && selected < BackRow && direction > 0) row = PracticeRow;
                if (enabled(row)) selectRow(row);
            }
            else if (page == Page::Speed) adjust(0,direction);
        }
        return;
    }
    if (!buttonsReady) return;
    if (!pointing) { ray = false; return; }
    if (!ray && std::hypot(input.cursor.x-lastStickCursor.x,input.cursor.y-lastStickCursor.y) > 0.08f)
        ray = true;
    if (ray) pointAtRow();
}
}

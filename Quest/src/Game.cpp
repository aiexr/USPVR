#include "Game.hpp"
#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>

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

void Settings::save(std::ostream& out) const
{
    out << range << ' ' << deadZone << ' ' << offsetMs << ' ' << best[0] << ' '
        << best[1] << ' ' << speed << ' ' << int(mode) << ' '
        << menu.distanceCm << ' ' << menu.scalePercent << '\n';
}

void Settings::load(std::istream& in)
{
    Settings s;
    if (in >> s.range >> s.deadZone >> s.offsetMs >> s.best[0] >> s.best[1] >> s.speed
        && s.speed >= 50 && s.speed <= 250 && s.range >= 20 && s.range <= 60
        && s.deadZone >= 0 && s.deadZone <= 8 && s.offsetMs >= -OffsetLimit && s.offsetMs <= OffsetLimit)
    {
        int value;
        if (in >> value && value >= 0 && value < ModeCount) s.mode = Mode(value);
        MenuLayout layout;
        if (in >> layout.distanceCm >> layout.scalePercent &&
            layout.distanceCm >= MenuLayout::NearCm && layout.distanceCm <= MenuLayout::FarCm &&
            layout.scalePercent >= MenuLayout::MinScale && layout.scalePercent <= MenuLayout::MaxScale)
            s.menu = layout;
        *this = s;
    }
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
    case Mode::Arc: return "Trace up and sideways. Swipe fast turns.";
    case Mode::Point: return "Aim at each ribbon on the white line.";
    case Mode::Knob: return "Twist like tabletop knobs. Clockwise moves right.";
    }
    return "";
}

bool Game::handReady(int hand) const
{
    const auto& controls = trackingSettings();
    return input.tracked[hand] &&
           (controls.mode != Mode::Arc || input.positioned[hand]) &&
           (controls.mode != Mode::Point || input.aimPositioned[hand]);
}

bool Game::enabled(int row) const
{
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
        if (controls.relativeLasers())
        {
            // Both encoders share sensitivity, jitter rejection and jump limits.
            const float change = controls.mode == Mode::Knob ? knobDelta(lastPose[h],input.grips[h]) :
                                                               rollDelta(lastPose[h],input.grips[h]);
            if (std::abs(change) < 45) residual[h] += change;
            const float band = controls.deadZone * 0.14f;
            float held = std::clamp(residual[h],-band,band);
            movement[h] = (residual[h] - held) / (2*controls.range);
            residual[h] = held;
            dial[h] = std::clamp(old+2*movement[h],-1.f,1.f);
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

void Input::setAim(int hand, Point origin, const MenuLayout& menu)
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
    if (origin.z > StrikeZ) aim[hand] = project(StrikeZ);
    if (hand == 1 && origin.z > menu.z())
    {
        const auto hit = project(menu.z());
        cursor = {hit.x/menu.scale(),hit.y/menu.scale(),PanelZ};
        pointing = true;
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
    switch (page)
    {
    case Page::Home: return {"Play", "Tutorial", "Settings", "Quit"};
    case Page::Songs: return {Chart::name(false), Chart::name(true), "Back"};
    case Page::Settings:
    {
        const bool point = settings.mode == Mode::Point;
        return {"Note speed     " + std::to_string(settings.speed) + "%",
                point ? "Laser Height     " + std::to_string(settings.laserHeightCm()) + " cm" :
                        std::string(settings.mode == Mode::Knob ? "Knob range     " : "Wrist range     ") +
                        std::to_string(settings.range) + " deg",
                point ? "Reset Height" : "Dead zone     " + std::to_string(settings.deadZone) + " deg",
                "Calibrate timing     " + std::to_string(settings.offsetMs) + " ms",
                std::string("Laser   ") + settings.modeName(), "Menu comfort", "Back"};
    }
    case Page::Comfort:
        return {"Distance    " + std::to_string(preview.distanceCm) + " cm",
                "Scale    " + std::to_string(preview.scalePercent) + "%",
                "Reset preview", "Save", "Cancel"};
    case Page::Timing:
        if (timing.hasPreview()) return {"Apply offset", "Try again", "Cancel"};
        return {timing.state == TimingExercise::Intro ? "Start metronome" : "Try again", "Reset to zero", "Cancel"};
    case Page::Ready: return {"Play",
                              std::string(full ? "Laser mode    " : "Laser preview    ") + settings.modeName(),
                              "Rehearse lasers", "Back"};
    case Page::Paused: return {ready() ? "Resume" : "Resume unavailable", "Restart", "Song select"};
    case Page::Results: return {"Retry", "Song select", "Home"};
    default: return {};
    }
}

// The song action sits beside the cover. Back and rehearsal share a footer.
// Use the same panel coordinates for drawing and controller hit testing.
float Game::rowX(int index) const
{
    if (page == Page::Ready)
        return index == 0 ? 0.238f : index == 2 ? 0.564f : index == 3 ? -0.668f : 0.f;
    if (page == Page::Songs || page == Page::Results) return 0.37f;
    return page == Page::Home ? 0.415f : 0.f;
}

float Game::rowWidth(int index) const
{
    if (page == Page::Ready)
        return index == 0 ? 1.11f : index == 2 ? 0.55f : index == 3 ? 0.342f : ModeWidth*ModeCount;
    return page == Page::Home ? 0.72f : (page == Page::Songs || page == Page::Results) ? 1.04f : 1.10f;
}

float Game::rowY(int index) const
{
    float top = page == Page::Home ? 0.26f : 0.15f;
    if (page == Page::Settings) return 0.275f - index*0.129f;
    if (page == Page::Comfort) return 0.20f - index*0.163f;
    if (page == Page::Ready) return index == 0 ? 0.23f : index == 1 ? -0.143f : -0.54f;
    if (page == Page::Results) return -0.174f - index*0.178f;
    if (page == Page::Timing) top = -0.08f;
    if (page == Page::Songs) return 0.19f - index*0.235f;
    return top - index * 0.175f;
}

float Game::rowHalfHeight(int index) const
{
    if (page == Page::Songs && index < 2) return 0.10f;
    if (page == Page::Ready) return index == 0 ? 0.078f : 0.062f;
    return page == Page::Settings ? 0.056f : 0.073f;
}

int Game::pointedSpeed() const
{
    if (page != Page::Ready || !input.pointing || std::abs(input.cursor.y-SpeedY) > 0.053f) return 0;
    const float dx = input.cursor.x-SpeedX;
    if (std::abs(std::abs(dx)-SpeedStep) > 0.051f) return 0;
    return dx < 0 ? -1 : 1;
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
    // Horizontal adjustments are single-shot. Keep fractional time across
    // frames, but never queue a burst of steps after a stalled frame.
    if (!vertical) return Stick::Idle;
    constexpr float interval = 0.13f;
    repeatIn -= std::clamp(input.frameSeconds,0.f,interval);
    if (repeatIn > 0) return Stick::Idle;
    repeatIn += interval;
    return direction;
}

void Game::selectRow(int row)
{
    if (selected == row) return;
    selected = row;
    cue = MenuCue::Move;
    focusFeedback = 1;
    activationFeedback = 0;
}

void Game::show(Page next)
{
    pageEntered = menuTime;
    const bool back = next == Page::Home || (next == Page::Songs && page != Page::Home) ||
                      (next == Page::Settings && page != Page::Home) || page == Page::Rehearsal;
    cue = next == Page::Playing || next == Page::Metronome ? MenuCue::None :
          next == Page::Results ? MenuCue::Complete : back ? MenuCue::Back : MenuCue::Select;
    if (next == Page::Help)
    {
        guide = {};
        lesson = 0;
        demo = settings;
    }
    if ((next == Page::Ready && page != Page::Rehearsal) || next == Page::Settings)
    {
        calibrated = manualCenter = false;
        centerFeedback = 0;
    }
    if (next == Page::Playing)
    {
        swipes = {};
        lastPose = input.grips;
        movement = residual = {};
        if (page != Page::Paused) buttons = {};
    }
    // Return to the entry that opened the submenu, not its Back row.
    selected = 0;
    if (next == Page::Home)
    {
        if (page == Page::Help) selected = 1;
        if (page == Page::Settings) selected = 2;
    }
    else if (next == Page::Songs) selected = full ? 1 : 0;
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
        // after selection. Rehearsal has its own restart and calibration.
        if (page == Page::Ready)
        {
            if (ready()) recenter();
            else dial = movement = {};
        }
    }
    if (modeRow(selected))
    {
        focusFeedback = 0;
        activationFeedback = 1;
    }
}

void Game::adjust(int setting, int direction)
{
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
    case 0: cycle(settings.speed,10,50,250); break;
    case 1:
        if (settings.mode == Mode::Point) settings.adjustLaserHeight(direction);
        else cycle(settings.range,5,20,60);
        break;
    case 2:
        if (settings.mode == Mode::Point) settings.resetLaserHeight();
        else cycle(settings.deadZone,1,0,8);
        break;
    case 3: cycle(settings.offsetMs,10,-Settings::OffsetLimit,Settings::OffsetLimit); break;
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
        show(std::array{Page::Songs, Page::Help, Page::Settings, Page::Quit}[selected]);
        break;
    case Page::Songs:
        if (selected == 2) show(Page::Home);
        else { full = selected == 1; show(Page::Ready); }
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
        if (selected == 6) show(Page::Home);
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
    case Page::Ready:
        if (selected == 3) show(Page::Songs);
        else if (selected == 2)
        {
            show(Page::Rehearsal);
            restartRehearsal();
        }
        else start();
        break;
    case Page::Paused:
        show(std::array{Page::Playing, Page::Ready, Page::Songs}[selected]);
        break;
    case Page::Results:
        show(std::array{Page::Ready, Page::Songs, Page::Home}[selected]);
        break;
    default: show(Page::Home);
    }
}

unsigned ButtonGuide::target() const
{
    // Each bit is an actual gameplay lane. Zero ends an exercise.
    static constexpr unsigned patterns[Count][7] = {
        {1u<<Input::LeftGrip, 1u<<Input::LeftTrigger, 1u<<Input::RightTrigger,
         1u<<Input::RightGrip, 1u<<Input::X, 1u<<Input::A},
        {1u<<Input::LeftTrigger, 1u<<Input::RightGrip, 1u<<Input::X, 1u<<Input::A},
        {(1u<<Input::LeftGrip) | (1u<<Input::RightGrip),
         (1u<<Input::LeftTrigger) | (1u<<Input::RightTrigger), (1u<<Input::X) | (1u<<Input::A)}
    };
    return patterns[exercise][step];
}

void ButtonGuide::update(unsigned pressed, unsigned previous, float seconds)
{
    const unsigned wanted = target();
    if (!wanted) return;
    // A chord must overlap, but its buttons need not be released in one frame.
    if (matched)
    {
        if (!pressed)
        {
            ++step;
            held = 0;
            matched = false;
        }
        return;
    }
    if (pressed != wanted) { held = 0; return; }
    if (exercise == Holds)
    {
        if (previous == wanted) held = std::min(1.f,held+std::clamp(seconds,0.f,0.1f));
        matched = held >= 1.f;
    }
    else matched = (pressed & ~previous) != 0; // Releasing a wrong key is not a tap.
}

void Game::tutorial(const Input& previous)
{
    // The trigger and A are notes here, never menu confirmations.
    if (input.back && !previous.back) { show(Page::Home); return; }
    auto lanes = [](const Input& sample) {
        unsigned mask = 0;
        for (size_t lane = 0; lane < sample.down.size(); ++lane)
            if (sample.down[lane]) mask |= 1u << lane;
        return mask;
    };
    const unsigned pressed = lanes(input);
    const Stick action = input.tracked[0] ? stickStep() : Stick::Idle;
    if (action != Stick::Idle)
    {
        resetStick(); // One command per flick, even for vertical directions.
        if (action == Stick::Down)
        {
            full = false;
            show(Page::Ready);
            return;
        }
        const int direction = action == Stick::Left ? -1 : action == Stick::Right ? 1 : 0;
        constexpr int lessons = ButtonGuide::Count + ModeCount;
        lesson = (lesson+direction+lessons)%lessons;
        cue = direction ? MenuCue::Move : MenuCue::Change;
        armed = false;
        if (laserLesson())
        {
            demo.mode = Mode(lesson-ButtonGuide::Count);
            calibrated = manualCenter = false;
            restartRehearsal();
        }
        else guide = {ButtonGuide::Exercise(lesson)};
    }
    if (laserLesson())
    {
        if (!ready()) { armed = false; return; }
        if (!armed)
        {
            lastPose = input.grips;
            armed = !pressed && !input.center;
            return;
        }
        track();
        rehearsalTime += std::clamp(input.frameSeconds,0.f,0.1f);
        if (rehearsalTime >= RehearsalDuration) rehearsalTime -= RehearsalDuration;
        return;
    }
    if (!input.tracked[0] || !input.tracked[1]) armed = false;
    if (!armed)
    {
        guide.held = 0;
        guide.matched = false;
        armed = !pressed && input.tracked[0] && input.tracked[1];
        return;
    }
    guide.update(pressed,lanes(previous),input.frameSeconds);
}

std::array<float,2> Game::rehearsalTargets() const
{
    // One position per beat: left hand, right hand, then opposing reversals.
    static constexpr float positions[][2] = {
        {0,0}, {0,0}, {-0.35f,0}, {-0.7f,0}, {-0.35f,0}, {0,0},
        {0,0.35f}, {0,0.7f}, {0,0.35f}, {0,0},
        {-0.55f,0.55f}, {0.55f,-0.55f}, {-0.55f,0.55f}, {0.55f,-0.55f},
        {-0.55f,0.55f}, {0,0}, {0,0}
    };
    static_assert((std::size(positions)-1)*Beat == RehearsalDuration);
    if (rehearsalTime >= RehearsalDuration) return {};
    const float beat = rehearsalTime/Beat;
    const int i = int(beat);
    std::array<float,2> target;
    for (int h = 0; h < 2; ++h)
        target[h] = positions[i][h] + (beat-i)*(positions[i+1][h]-positions[i][h]);
    return target;
}

void Game::restartRehearsal()
{
    rehearsalTime = 0;
    centerFeedback = 0;
    if (ready() && (!manualCenter || trackingSettings().relativeLasers())) recenter();
}

void Game::rehearse(const Input& previous)
{
    // No menu hover, song clock, session or judgments. Keep the actual hand
    // response separate from the targets, including when they coincide.
    if (!armed) { lastPose = input.grips; residual = {}; }
    if (ready()) track();
    if (!armed)
    {
        armed = !input.down[Input::A] && !input.down[Input::X] && !input.back && !input.center;
        return;
    }
    // A stick click takes priority over rehearsal commands, but not the clock.
    if (!input.center && input.back && !previous.back) { show(Page::Ready); return; }
    if (!input.center && input.down[Input::X] && !previous.down[Input::X])
    {
        adjust(4,1);
        restartRehearsal();
        return;
    }
    if (!input.center && input.down[Input::A] && !previous.down[Input::A])
    {
        restartRehearsal();
        return;
    }
    if (ready()) rehearsalTime = std::min(RehearsalDuration,rehearsalTime+std::clamp(input.frameSeconds,0.f,0.1f));
}

void Game::suspend()
{
    if (page == Page::Playing) show(Page::Paused);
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

void Game::update(const Input& next, float audioSeconds)
{
    cue = MenuCue::None;
    if (page != Page::Playing) menuTime += std::clamp(next.frameSeconds,0.f,0.1f);
    pulse = {};
    const bool hadLeft = handReady(0), hadRight = handReady(1);
    Input previous = input;
    input = next;
    const bool left = handReady(0), right = handReady(1);
    const bool tracked = left && right;
    const bool back = input.back && !previous.back;
    centered = false;
    centerFeedback = tracked ? std::max(0.f,centerFeedback - std::max(0.f,input.frameSeconds)) : 0.f;
    if (page == Page::Paused || (page == Page::Playing && (!tracked || back)))
    {
        // The next setHand uses input.down for trigger/grip hysteresis. An
        // unavailable hand's zero or stale press must not change that history.
        // A real release ends a hold; a later menu press cannot restore it.
        auto pauseHand = [&](bool available, Input::Lane trigger, Input::Lane grip, Input::Lane face) {
            for (auto lane : {trigger,grip,face})
            {
                if (!available) input.down[lane] = previous.down[lane];
                else if (!input.down[lane]) buttons[lane] = false;
            }
        };
        pauseHand(left,Input::LeftTrigger,Input::LeftGrip,Input::X);
        pauseHand(right,Input::RightTrigger,Input::RightGrip,Input::A);
    }
    // Freeze before tracking can invalidate calibration or USC can judge this frame.
    if (page == Page::Playing && !tracked) { suspend(); return; }
    // Inactive actions can read as released, then reappear held on recovery.
    if ((page == Page::Paused || page == Page::Ready || page == Page::Rehearsal || laserLesson()) &&
        (left != hadLeft || right != hadRight))
    {
        resetStick();
        armed = false;
    }
    centered = (input.center & ~previous.center) && tracked &&
               (page == Page::Playing || page == Page::Ready ||
                ((page == Page::Paused || page == Page::Rehearsal || laserLesson()) && armed));
    if (centered)
    {
        recenter();
        manualCenter = true;
        centerFeedback = CenterDuration;
        pulse = {0.24f,0.24f};
    }
    if (page == Page::Help) { tutorial(previous); return; }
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
    if (page == Page::Rehearsal) { rehearse(previous); return; }
    if (page == Page::Playing || page == Page::Ready) track();
    if (page == Page::Playing)
    {
        if (back) { suspend(); return; }
        for (size_t i = 0; i < buttons.size(); ++i)
            buttons[i] = input.down[i] && (buttons[i] || !previous.down[i]);
        time = audioSeconds - settings.offsetMs * 0.001f;
        tick();
        if (time >= chart.length(full))
        {
            settings.best[full] = std::max(settings.best[full], score.points);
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
    const bool buttonsReady = armed;
    if (!armed)
    {
        // A lane already down in USC is not a menu press. Keep it held while
        // arming B; activation below still requires a new edge.
        auto pending = [&](Input::Lane lane) {
            return input.down[lane] && !(page == Page::Paused && buttons[lane]);
        };
        armed = !(useRight && (input.back || pending(Input::A) || pending(Input::RightTrigger))) &&
                !(recovering && left && pending(Input::X));
        if (!armed)
        {
            resetStick();
            return;
        }
    }
    if (buttonsReady && page == Page::Ready && input.down[Input::X] && !previous.down[Input::X])
    {
        selectRow(0);
        adjust(4,1);
        resetStick();
        ray = false;
        lastStickCursor = input.cursor;
        return;
    }
    if (buttonsReady && useRight && back)
    {
        if (page == Page::Paused)
        {
            if (tracked) show(Page::Playing);
        }
        else if (page == Page::Timing || page == Page::Comfort) show(Page::Settings);
        else if (page == Page::Ready || page == Page::Results) show(Page::Songs);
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
        const int count = static_cast<int>(choices().size());
        for (int i = 0; i < count; ++i)
        {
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
        if (trigger && pointedSpeed())
        {
            armed = false;
            adjust(0,pointedSpeed());
            return;
        }
        const bool clicked = trigger && pointAtRow();
        if (clicked || confirm) activate(clicked);
        return;
    }

    const Stick step = useLeft ? stickStep() : Stick::Idle;
    if (useLeft && stick != Stick::Idle)
    {
        ray = false;
        lastStickCursor = input.cursor;
        if (step == Stick::Up || step == Stick::Down)
        {
            const int count = static_cast<int>(choices().size());
            const int direction = step == Stick::Up ? -1 : 1;
            int row = selected;
            do row = (row + count + direction) % count;
            while (!enabled(row));
            selectRow(row);
        }
        else if (step == Stick::Left || step == Stick::Right)
        {
            const int direction = step == Stick::Right ? 1 : -1;
            if (page == Page::Settings || page == Page::Comfort) adjust(selected,direction);
            else if (page == Page::Ready || page == Page::Paused) adjust(0,direction);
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

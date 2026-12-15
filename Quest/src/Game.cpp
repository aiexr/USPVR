#include "Game.hpp"
#include <algorithm>
#include <cmath>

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

float twist(Rotation neutral, Rotation grip, int range, int deadZone)
{
    float degrees = rollDelta(neutral,grip);
    float distance = std::clamp((std::abs(degrees) - deadZone) / (range - deadZone), 0.f, 1.f);
    return std::copysign(distance, degrees);
}

const char* Settings::modeName() const
{
    switch (mode)
    {
    case Mode::Wrist: return "Wrist";
    case Mode::Dial: return "Dial";
    case Mode::Arc: return "Arc";
    case Mode::Point: return "Point";
    }
    return "";
}

bool Game::handReady(int hand) const
{
    return input.tracked[hand] &&
           (settings.mode != Mode::Arc || input.positioned[hand]) &&
           (settings.mode != Mode::Point || input.aimPositioned[hand]);
}

bool Game::enabled(int row) const
{
    return row != 0 || (page != Page::Ready && page != Page::Paused) || ready();
}

void Game::recenter()
{
    neutral = lastPose = input.grips;
    centers = input.hands;
    swipes = {};
    onPath = {};
    proximity = {};
    dial = movement = residual = {};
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
    if (!ready()) { calibrated = manualCenter = false; return; }
    if (!calibrated) recenter();
    const float dt = std::clamp(input.frameSeconds,0.001f,0.05f);
    for (int h = 0; h < 2; ++h)
    {
        const float old = dial[h];
        if (settings.mode == Mode::Arc && page == Page::Playing)
            swipes[h].update(input.hands[h].x,input.frameSeconds);
        if (settings.mode == Mode::Dial)
        {
            // Integrate incremental roll. Let sustained small movements through
            // while rejecting alternating tracking noise and large pose jumps.
            float change = rollDelta(lastPose[h],input.grips[h]);
            if (std::abs(change) < 45) residual[h] += change;
            const float band = settings.deadZone * 0.14f;
            float held = std::clamp(residual[h],-band,band);
            movement[h] = (residual[h] - held) / (2*settings.range);
            residual[h] = held;
            dial[h] = std::clamp(old+2*movement[h],-1.f,1.f);
        }
        else
        {
            float target;
            if (settings.mode == Mode::Arc)
                target = std::clamp((input.hands[h].x-centers[h].x)/reach,-1.f,1.f);
            else if (settings.mode == Mode::Point)
                target = std::clamp(input.aim[h].x/LaneRadius,-1.f,1.f);
            else
                target = twist(neutral[h],input.grips[h],settings.range,settings.deadZone);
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

void Input::setAim(int hand, Point origin)
{
    // A tracked controller can point away from both gameplay and menu planes.
    aimPositioned[hand] = true;
    Point d = rotate(grips[hand],{0,0,-1});
    auto project = [&](float z) -> Point {
        float t = (z-origin.z)/d.z;
        return {origin.x+t*d.x,origin.y+t*d.y,z};
    };
    if (d.z >= -0.001f) return;
    if (origin.z > StrikeZ) aim[hand] = project(StrikeZ);
    if (hand == 1 && origin.z > PanelZ)
    {
        cursor = project(PanelZ);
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
    case Page::Home: return {"Play", "How to play", "Settings", "Quit"};
    case Page::Songs: return {"Practice     /     18 sec", "Full mix     /     50 sec", "Back"};
    case Page::Help: return {"Back"};
    case Page::Settings:
    {
        const bool point = settings.mode == Mode::Point;
        return {"Note speed     " + std::to_string(settings.speed) + "%",
                point ? "Laser Height     " + std::to_string(settings.laserHeightCm()) + " cm" :
                        "Wrist range     " + std::to_string(settings.range) + " deg",
                point ? "Reset Height" : "Dead zone     " + std::to_string(settings.deadZone) + " deg",
                "Timing     " + std::to_string(settings.offsetMs) + " ms",
                std::string("Laser   ") + settings.modeName(), "Back"};
    }
    case Page::Ready: return {"Start", std::string("Laser mode    ") + settings.modeName(), "Back"};
    case Page::Paused: return {ready() ? "Resume" : "Resume unavailable", "Restart", "Song select"};
    case Page::Results: return {"Retry", "Song select", "Home"};
    default: return {};
    }
}

float Game::rowY(int index) const
{
    float top = page == Page::Home ? 0.26f : 0.15f;
    if (page == Page::Settings) top = 0.27f;
    if (page == Page::Help) top = -0.46f;
    if (page == Page::Ready) top = -0.095f;
    if (page == Page::Results) top = -0.08f;
    if (page == Page::Songs) top = 0.05f;
    return top - index * (page == Page::Settings ? 0.152f : 0.175f);
}

void Game::show(Page next)
{
    if (next == Page::Ready || next == Page::Settings)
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
    page = next;
    selected = 0;
    ray = false;
    lastStickCursor = input.cursor;
    armed = false;
}

void Game::adjust(int setting, int direction)
{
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
    case 3: cycle(settings.offsetMs,10,-150,150); break;
    case 4:
        settings.mode = Mode((int(settings.mode)+direction+ModeCount)%ModeCount);
        calibrated = manualCenter = false;
        break;
    }
}

void Game::activate()
{
    if (!enabled(selected)) return;
    switch (page)
    {
    case Page::Home:
        show(std::array{Page::Songs, Page::Help, Page::Settings, Page::Quit}[selected]);
        break;
    case Page::Songs:
        if (selected == 2) show(Page::Home);
        else { full = selected == 1; show(Page::Ready); }
        break;
    case Page::Settings:
        if (selected == 5) show(Page::Home);
        else adjust(selected,1);
        break;
    case Page::Ready:
        if (selected == 2) show(Page::Songs);
        else if (selected == 1) adjust(4,1);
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

void Game::suspend()
{
    if (page == Page::Playing) show(Page::Paused);
    armed = false;
}

void Game::update(const Input& next, float audioSeconds)
{
    pulse = {};
    const bool hadLeft = handReady(0), hadRight = handReady(1);
    Input previous = input;
    input = next;
    const bool left = handReady(0), right = handReady(1);
    const bool tracked = left && right;
    const bool back = input.back && !previous.back;
    centered = false;
    centerFeedback = tracked ? std::max(0.f,centerFeedback - input.frameSeconds) : 0.f;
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
    if ((page == Page::Paused || page == Page::Ready) && (left != hadLeft || right != hadRight))
        armed = false;
    centered = input.center && !previous.center && tracked &&
               (page == Page::Playing || page == Page::Ready || (page == Page::Paused && armed));
    if (centered)
    {
        recenter();
        manualCenter = true;
        centerFeedback = 0.72f;
        pulse = {0.24f,0.24f};
    }
    if (page == Page::Playing || page == Page::Ready) track();
    if (page == Page::Playing)
    {
        if (back) { suspend(); return; }
        for (size_t i = 0; i < buttons.size(); ++i)
            buttons[i] = input.down[i] && (buttons[i] || !previous.down[i]);
        time = audioSeconds - settings.offsetMs * 0.001f;
        tick();
        if (time >= (full ? chart.duration : 18.f))
        {
            settings.best[full] = std::max(settings.best[full], score.points);
            show(Page::Results);
        }
        return;
    }
    if (page == Page::Quit || (input.center && tracked)) return;
    // Only the available controller can operate the recovery menu. A missing
    // hand can still report button and stick actions, including spurious edges.
    const bool recovering = page == Page::Paused && !tracked;
    const bool useLeft = !recovering || left;
    const bool useRight = !recovering || right;
    if (!armed)
    {
        // A lane already down in USC is not a menu press. Keep it held while
        // arming B; activation below still requires a new edge.
        auto pending = [&](Input::Lane lane) {
            return input.down[lane] && !(page == Page::Paused && buttons[lane]);
        };
        armed = !(useRight && (input.back || pending(Input::A) || pending(Input::RightTrigger))) &&
                !(recovering && left && pending(Input::X));
        return;
    }
    if (page == Page::Ready && input.down[Input::X] && !previous.down[Input::X])
    {
        adjust(4,1);
        selected = 0;
        return;
    }
    if (useRight && back)
    {
        if (page == Page::Paused)
        {
            if (tracked) show(Page::Playing);
        }
        else if (page == Page::Ready || page == Page::Results) show(Page::Songs);
        else if (page != Page::Home) show(Page::Home);
        return;
    }
    if (useLeft && std::abs(input.horizontal) > 0.65f && std::abs(previous.horizontal) <= 0.65f)
    {
        int direction = input.horizontal > 0 ? 1 : -1;
        if (page == Page::Settings) adjust(selected,direction);
        else if (page == Page::Ready || page == Page::Paused) adjust(0,direction);
        return;
    }
    int count = static_cast<int>(choices().size());
    if (useLeft && std::abs(input.scroll) > 0.65f && std::abs(previous.scroll) <= 0.65f)
    {
        const int direction = input.scroll > 0 ? -1 : 1;
        do selected = (selected + count + direction) % count;
        while (!enabled(selected));
        ray = false;
        lastStickCursor = input.cursor;
    }
    const bool pointing = useRight && input.pointing;
    if (!pointing) ray = false;
    else if (std::hypot(input.cursor.x - lastStickCursor.x, input.cursor.y - lastStickCursor.y) > 0.08f)
        ray = true;
    int hover = -1;
    for (int i = 0; i < count; ++i)
        if (pointing && std::abs(input.cursor.x-rowX()) <= rowWidth()/2 &&
            std::abs(input.cursor.y - rowY(i)) <= 0.073f) hover = i;
    if (ray && hover >= 0) selected = hover;
    bool trigger = input.down[Input::RightTrigger] && !previous.down[Input::RightTrigger];
    if (trigger && hover >= 0) selected = hover;
    if ((trigger && hover >= 0) || (useRight && input.down[Input::A] && !previous.down[Input::A]) ||
        (recovering && left && input.down[Input::X] && !previous.down[Input::X])) activate();
}
}

#include "Game.hpp"
#include "Scene.hpp"
#include "Effects.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

using namespace vr;

static void require(bool success, const char* test)
{
    if (!success) throw std::runtime_error(test);
}

static Input rest()
{
    Input i;
    i.tracked = {true,true};
    i.positioned = {true,true};
    i.hands = {Point{-0.22f,-0.25f,-0.42f},Point{0.22f,-0.25f,-0.42f}};
    return i;
}

static void step(Game& game, int direction = 0, bool back = false)
{
    auto in = rest();
    game.update(in,0);
    in.scroll = direction;
    in.down[Input::A] = !direction && !back;
    in.back = back;
    game.update(in,0);
}

static void aim(Game& game, int row)
{
    Input in = rest();
    in.pointing = true;
    in.cursor = {0.15f,game.rowY(row),PanelZ};
    game.update(in,0);
    in.down[Input::RightTrigger] = true;
    game.update(in,0);
}

static Rotation roll(float degrees)
{
    float angle = degrees * 3.14159265f / 360;
    return {0,0,-std::sin(angle),std::cos(angle)};
}

static void perfectRun(const Chart& chart, bool full, int hz, Mode mode = Mode::Wrist)
{
    Game game(chart);
    game.settings.mode = mode;
    game.settings.speed = hz == 72 ? 50 : hz == 90 ? 100 : 250;
    bool gate = false, crusher = false, laser = false;
    step(game);
    if (full) step(game,-1);
    step(game);
    step(game);
    require(game.page == Page::Playing && game.full == full,"menu start");
    Scene scene;
    for (int frame = 0; frame <= hz * (full ? 50 : 18); ++frame)
    {
        float t = frame / float(hz);
        Input in = rest();
        in.frameSeconds = 1.f/hz;
        for (auto& n : chart.notes)
            if (t >= n.start && t < std::max(n.start+0.08f,n.end)) in.down[n.lane] = true;
        for (auto& s : chart.sweeps)
        {
            if (t < s.start || t > s.end) continue;
            float x = s.at(t);
            in.hands[s.hand].x = rest().hands[s.hand].x + reach*x;
            in.hands[s.hand].y = rest().hands[s.hand].y + heightAt(x);
            in.aim[s.hand] = {LaneRadius*x,StrikeY,StrikeZ};
            in.grips[s.hand] = roll(x*28 + std::copysign(2.f,x));
        }
        game.update(in,t);
        gate |= game.effects.gate > 0;
        crusher |= game.effects.crush > 0;
        laser |= game.effects.laser > 0;
        if (frame % hz == 0)
        {
            scene.draw(game);
            require(!scene.vertices.empty() && scene.vertices.size()%6 == 0,"scene geometry");
        }
    }
    require(gate && crusher && laser == full,"chart drives USC effects");
    auto& score = game.score;
    require(score.clear && score.gauge >= 0.7f && score.grade == "PUC","normal clear");
    std::cerr << "hits " << score.perfect << "/" << score.total << " near " << score.good << " errors " << score.miss << '\n';
    require(game.page == Page::Results && score.perfect == score.total,"perfect replay");
    require(score.points == 10000000 && game.settings.best[full] == 10000000,"high score");
    std::cout << hz << " Hz " << (full ? "full" : "practice") << " perfect " << score.perfect << '\n';
    step(game);
    step(game);
    require(game.page == Page::Playing && game.score.combo == 0,"retry resets game");
    game.update(rest(),2.36f);
    require(game.score.miss == 1,"miss at first note");
    game.suspend();
    require(game.page == Page::Paused,"focus loss pauses");
    auto saved = game.settings.speed;
    game.update(rest(),0);
    Input adjust = rest();
    adjust.horizontal = 1;
    game.update(adjust,0);
    require(game.settings.speed == (saved == 250 ? 50 : saved+10),"paused note speed");
    step(game);
    require(game.page == Page::Playing && game.score.miss == 1,"resume preserves score");
    game.update({},3);
    require(game.page == Page::Paused,"tracking loss pauses");
    aim(game,2);
    require(game.page == Page::Songs,"pause to song select");
}

static void startFull(Game& game, Mode mode)
{
    game.settings.mode = mode;
    step(game);
    step(game,-1);
    step(game);
    step(game);
    require(game.page == Page::Playing && game.full,"full mix");
}

static void traceTests(const Chart& chart)
{
    Game game(chart);
    startFull(game,Mode::Arc);
    game.centers[1].z -= 0.18f;
    for (int speed : {50,100,250})
    {
        game.settings.speed = speed;
        TrackLayout layout(game);
        float last = layout.deck(0,0).z;
        require(last >= -0.8f && last <= -0.55f,"Arc line at hand distance");
        for (float fraction : {0.f,0.25f,0.5f,1.f})
        {
            float t = fraction*game.ahead();
            Point note = layout.deck(-0.17f,t);
            require(note.z <= last,"notes approach the strike line");
            last = note.z;
            for (auto c : game.centers)
            {
                Point laser = layout.arc(c,0.6f,t);
                require(laser.z == note.z && std::abs(laser.y-note.y-heightAt(0.6f)) < 0.00001f,
                        "simultaneous notes and ribbons share depth");
            }
        }
    }
    Input in = rest();
    for (int i=0; i<18*72; ++i) game.update(in,i/72.f);
    in.hands[0].x += 0.048f;
    game.update(in,18);
    require(!game.onPath[0] && game.proximity[0] > 0,"glow before contact");
    in.hands[0].x -= 0.016f;
    game.update(in,18.014f);
    require(game.onPath[0] && std::abs(game.lasers[0]) < 0.02f && game.dial[0] > 0.1f,
            "contact snaps without dragging raw input");
    in.hands[0].x += 0.016f;
    game.update(in,18.028f);
    require(game.onPath[0],"wider magnetic release range");
    in.hands[0].x += 0.085f;
    game.update(in,18.042f);
    require(!game.onPath[0] && game.proximity[0] == 0,"pull away releases laser");

    Input rays = rest();
    rays.setAim(0,{-0.2f,StrikeY,-0.4f});
    require(!rays.pointing && rays.aim[0].x == -0.2f,"left ray independent of menu");
    rays.setAim(1,{0.15f,StrikeY,-0.4f});
    require(rays.pointing && rays.cursor.z == PanelZ && rays.aim[1].z == StrikeZ,"right ray hits both planes");
    Game point(chart);
    startFull(point,Mode::Point);
    require(TrackLayout(point).deck(0,0).z == StrikeZ,"Point uses the far line");
    for (int i=0; i<=18*72; ++i) point.update(rest(),i/72.f);
    require(!point.onPath[0],"missing aim cannot hold center");
    rays.aim[0] = {0,StrikeY+0.2f,StrikeZ};
    point.update(rays,18.014f);
    require(!point.onPath[0],"high aim misses");
    rays.aim[0].y = StrikeY;
    point.update(rays,18.028f);
    require(point.onPath[0] && !point.onPath[1],"aim hits matching ribbon");
}

static void swipeTest(const Chart& chart,int hz,int h,float time,float direction,bool expected)
{
    Game game(chart);
    startFull(game,Mode::Arc);
    const auto sweep = std::find_if(chart.sweeps.begin(),chart.sweeps.end(),[&](Sweep s) {
        return h == s.hand && time >= s.start && time < s.end;
    });
    require(sweep != chart.sweeps.end(),"test sweep");
    float sign = std::copysign(1.f,sweep->to-sweep->from);
    Input in = rest();
    in.frameSeconds = 1.f/hz;
    in.hands[h].y -= 0.2f;
    const int frames = std::round(0.036f*hz);
    for (int i=0; i<hz*time-frames-1; ++i) game.update(in,i/float(hz));
    for (int i=frames; i>=0; --i)
    {
        float x = sweep->at(time) - sign*(0.44f+direction*0.12f*i/frames);
        in.hands[h] = rest().hands[h];
        in.hands[h].x += reach*x;
        in.hands[h].y += heightAt(x);
        game.update(in,time-i/float(hz));
    }
    require(game.onPath[h] == expected,"swipe speed and direction gate");
    for (int i=1; i<=hz/6; ++i) game.update(in,time+i/float(hz));
    require(!game.onPath[h],"swipe expires");
}

int main()
{
    std::ifstream song("Afterglow.ksh");
    auto chart = parseChart(std::string(std::istreambuf_iterator<char>(song),{}));
    std::cout << chart.notes.size() << " notes " << chart.sweeps.size() << " segments\n";
    require(chart.duration == 50 && chart.notes.front().start == 2,"song and count-in");
    for (int lane = 0; lane < 6; ++lane)
        require(std::any_of(chart.notes.begin(),chart.notes.end(),[&](Note n) {
            return n.lane == lane && n.end > n.start;
        }),"all lanes have holds");
    for (int h = 0; h < 2; ++h)
        require(std::any_of(chart.sweeps.begin(),chart.sweeps.end(),[&](Sweep s) {
            return s.hand == h && s.to != s.from;
        }),"both lasers move");
    bool rejected = false;
    try { parseChart("t=120\n--\n0000|20|--\nt=180\n--\n"); }
    catch (const std::runtime_error&) { rejected = true; }
    require(rejected,"truncated song");
    Rotation neutral{0.6f,0,0,0.8f};
    require(std::abs(twist(neutral,neutral*roll(2),40,3)) < 0.001f,"dead zone");
    require(std::abs(twist(neutral,neutral*roll(-21.5f),40,3)+0.5f) < 0.001f,"local twist");
    require(twist(neutral,neutral*roll(60),40,3) == 1,"clamp");
    auto pcm = synthesize(chart.duration);
    require(pcm.size() == SampleRate*51,"tail for timing offsets");
    require(std::all_of(pcm.begin(),pcm.end(),[](float sample) { return std::abs(sample) <= 1; }),"pcm range");
    require(*std::max_element(pcm.begin(),pcm.end()) > 0.4f,"audible samples");

    // Exercise the stereo callback's actual USC DSP chain without AAudio.
    std::vector<float> dry(24000);
    for (size_t i = 0; i < dry.size(); ++i) dry[i] = pcm[2*SampleRate + i/2];
    EffectRack baseline;
    auto reference = dry;
    baseline.process(reference.data(),12000);
    for (auto fx : {Effects{16,0,0}, Effects{0,5,0}, Effects{0,0,0.6f}})
    {
        EffectRack rack;
        rack.set(fx);
        auto wet = dry;
        rack.process(wet.data(),12000);
        require(wet != reference && std::all_of(wet.begin(),wet.end(),[](float s) {
            return std::isfinite(s) && std::abs(s) <= 1;
        }),"DSP changes stereo samples without clipping");
    }
    Input buttons;
    buttons.setHand(0,0,0,true,rest());
    buttons.setHand(1,0,0,true,rest());
    require(buttons.down == std::array<bool,6>{false,false,false,false,true,true},"X and A control FX");
    buttons.setHand(0,0,1,false,rest());
    buttons.setHand(1,0,1,false,rest());
    require(buttons.down == std::array<bool,6>{true,false,false,true,false,false},"outer grips");
    buttons.setHand(0,1,0,false,rest());
    buttons.setHand(1,1,0,false,rest());
    require(buttons.down == std::array<bool,6>{false,true,true,false,false,false},"inner triggers");
    Game game(chart);
    aim(game,1);
    require(game.page == Page::Help,"point at help");
    game.update(game.input,0);
    require(game.page == Page::Help,"held trigger");
    step(game,0,true);
    aim(game,2);
    aim(game,0);
    aim(game,1);
    aim(game,2);
    aim(game,3);
    require(game.settings.speed == 110 && game.ahead() < 1.65f,"speed setting");
    require(game.settings.range == 35 && game.settings.deadZone == 3 && game.settings.offsetMs == 10,"settings");
    aim(game,5);
    aim(game,0);
    aim(game,1);
    require(game.page == Page::Ready && game.full,"ray song select");
    game.update({},0);
    Input missing;
    missing.down[Input::A] = true;
    game.update(missing,0);
    require(game.page == Page::Ready,"both hands required");
    Input sideways = rest();
    game.update(sideways,0);
    sideways.horizontal = -1;
    game.update(sideways,0);
    game.update(sideways,0);
    require(game.settings.speed == 100,"one speed step per stick flick");
    step(game);
    auto in = rest();
    in.down[0] = true;
    game.update(in,2.09f);
    require(game.score.good == 1,"good window");
    game.update(in,2.84f);
    require(game.score.miss == 1 && game.score.combo == 0,"miss breaks combo");
    Game reset(chart);
    step(reset);
    step(reset,-1);
    step(reset);
    Input click = rest();
    click.center = true;
    click.grips[0] = roll(12);
    reset.update(click,0);
    require(reset.centered,"manual preview center");
    click.center = false;
    reset.update(click,0);
    step(reset);
    reset.update(click,0.1f);
    require(reset.page == Page::Playing && std::abs(reset.dial[0]) < 0.001f,"start preserves center");
    click.down[0] = true;
    reset.update(click,2.f);
    int before = reset.score.points;
    click.center = true;
    click.grips[0] = roll(-12);
    reset.update(click,2.02f);
    require(reset.centered && reset.dial[0] == 0 && reset.score.points == before &&
            before > 0 && reset.time == 2.02f && reset.page == Page::Playing,"mid-song reset");
    click.grips[0] = roll(-6);
    reset.update(click,2.04f);
    require(!reset.centered && reset.dial[0] > 0,"held click does not pin movement");
    reset.suspend();
    reset.update(rest(),0);
    click.horizontal = 1;
    reset.update(click,0);
    require(reset.centered && reset.page == Page::Paused && reset.settings.speed == 100,
            "click during pause does not change speed");
    // The stage stays fixed while the player leans forward and looks down.
    // Both dial rings must remain visible without moving the physical input.
    Game close(chart);
    step(close);
    step(close);
    auto near = rest();
    Point head{0.2f,-0.14f,-0.41f};
    Rotation view{-0.28f,0,0,0.96f};
    near.hands = {head,head};
    close.update(near,0);
    Scene scene;
    scene.draw(close,head,view);
    for (int h = 0; h < 2; ++h)
    {
        bool visible = false;
        for (const auto& v : scene.vertices)
        {
            if (v.a != 190 || v.r != (h ? 255 : 84)) continue;
            auto p = v.position;
            auto local = rotate(inverse(view),{p.x-head.x,p.y-head.y,p.z-head.z});
            require(local.z < -0.4f && std::abs(local.x) < 0.30f && std::abs(local.y) < 0.18f,
                    "dial stays in view");
            visible = true;
        }
        require(visible && close.input.hands[h].z == head.z,"near dial visible without changing input");
    }
    Game preview(chart);
    step(preview);
    step(preview,-1);
    step(preview);
    preview.update(rest(),0);
    Input turn = rest();
    turn.grips[0] = roll(20);
    for (int i = 0; i < 10; ++i) preview.update(turn,0);
    require(preview.dial[0] > 0.6f && preview.dial[1] == 0,"independent absolute wrist");
    turn.center = true;
    preview.update(turn,0);
    require(preview.dial[0] == 0,"recenter");
    turn.center = false;
    turn.down[Input::X] = true;
    preview.update(turn,0);
    require(preview.settings.mode == Mode::Dial,"X cycles to dial");
    turn.down[Input::X] = false;
    for (int i = 0; i < 60; ++i)
    {
        turn.grips[0] = roll(20+i);
        preview.update(turn,0);
    }
    require(preview.movement[0] > 0,"dial continues beyond calibrated range");
    turn.down[Input::X] = true;
    preview.update(turn,0);
    require(preview.settings.mode == Mode::Arc,"X cycles to arc");
    step(preview);
    auto offPath = rest();
    offPath.hands[0].y -= 0.16f;
    for (int i = 0; i <= 19*72; ++i) preview.update(offPath,i/72.f);
    require(!preview.onPath[0] && preview.effects.laser == 0,"missed arc does not activate filter");
    traceTests(chart);
    for (int hz : {72,90,120})
    {
        swipeTest(chart,hz,0,21.375f,1,true);
        swipeTest(chart,hz,1,25.375f,1,true);
        swipeTest(chart,hz,0,21.375f,-1,false);
        swipeTest(chart,hz,0,21.375f,0,false);
        swipeTest(chart,hz,0,18.625f,1,false);
        perfectRun(chart,false,hz);
        perfectRun(chart,true,hz,Mode::Point);
        perfectRun(chart,true,hz);
        perfectRun(chart,true,hz,Mode::Arc);
        perfectRun(chart,true,hz,Mode::Dial);
    }
}

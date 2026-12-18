#include "Scene.hpp"
#include <algorithm>
#include <cmath>
#include <string_view>

namespace vr
{
constexpr unsigned ice = 0xeefdff, cyan = 0x54ebff, pink = 0xff659d, gold = 0xffbc58;
constexpr unsigned ink = 0x0b1127, muted = 0x9eb6d7, panel = 0x1a2644;
constexpr unsigned handColor[] = {cyan, pink};

void Scene::quad(Point a, Point b, Point c, Point d, unsigned color, uint8_t alpha)
{
    for (auto p : {a,b,c,a,c,d})
        vertices.push_back({p, uint8_t(color >> 16), uint8_t(color >> 8), uint8_t(color), alpha});
}

void Scene::rect(float x, float y, float w, float h, unsigned color)
{
    float l = x - w/2, r = x + w/2, t = y + h/2, b = y - h/2;
    quad({l,t,PanelZ}, {r,t,PanelZ}, {r,b,PanelZ}, {l,b,PanelZ}, color);
}

static void drawRun(Scene& scene, float x, float y, float size, std::string_view line,
                    unsigned color, float depth)
{
    const float unit = size/49;
    const float skew = size > 0.055f ? 0.16f : 0;
    for (unsigned char c : line)
    {
        if (c < 32 || c >= 128) continue;
        const int id = c-32;
        float l = x-7*unit, r = l+94*unit, top = y+44*unit, bottom = y-50*unit;
        float u = (id%16*96+1)/1536.f, v = (id/16*96+1)/576.f;
        if (c != ' ')
        {
            for (int corner : {0,1,2,0,2,3})
            {
                bool right = corner == 1 || corner == 2;
                bool low = corner >= 2;
                float py = low ? bottom : top;
                scene.vertices.push_back({{(right ? r : l)+(py-y)*skew,py,depth},
                    uint8_t(color>>16),uint8_t(color>>8),uint8_t(color),255,
                    u+(right ? 94/1536.f : 0),v+(low ? 94/576.f : 0)});
            }
        }
        x += (scene.advance[id]+2)*unit;
    }
}

void Scene::text(float x, float y, float size, const std::string& line, unsigned color, float depth)
{
    const float unit = size/49;
    for (unsigned char c : line)
        if (c >= 32 && c < 128) x -= (advance[c-32]+2)*unit*0.5f;
    drawRun(*this,x,y,size,line,color,depth);
}

void Scene::ring(Point p, float radius, float width, unsigned color, uint8_t alpha, float aspect)
{
    static const auto circle = [] {
        std::array<Point,48> unit{};
        for (int i = 0; i < 48; ++i)
        {
            const float a = 6.2831853f*i/48;
            unit[i] = {std::cos(a),std::sin(a),0};
        }
        return unit;
    }();
    auto point = [&](Point unit, float r) -> Point {
        return {p.x+r*unit.x,p.y+aspect*r*unit.y,p.z};
    };
    Point outer = point(circle.back(),radius), inner = point(circle.back(),radius-width);
    for (auto unit : circle)
    {
        const Point nextOuter = point(unit,radius), nextInner = point(unit,radius-width);
        quad(outer,nextOuter,nextInner,inner,color,alpha);
        outer = nextOuter;
        inner = nextInner;
    }
}

void Scene::backdrop(const Game& game)
{
    // A stationary horizon lets the player turn without moving the stage.
    const float beat = std::exp(-7*std::fmod(std::max(0.f,game.time),Beat));
    for (int i = 0; i < 44; ++i)
    {
        float y = -1.7f+i*0.13f;
        float glow = std::exp(-std::abs(y+0.2f)*1.18f);
        quad({-13,y,-8},{13,y,-8},{13,y+0.131f,-8},{-13,y+0.131f,-8},
             0x592aaf,uint8_t(glow*100));
    }
    for (int i = 0; i < 174; ++i)
    {
        float x = ((i*179)%347-173)*0.05f;
        float y = (i*i*73%257)*0.036f-1.5f;
        float w = i%5 ? 0.007f : 0.014f;
        quad({x-w,y,-7},{x,y+w,-7},{x+w,y,-7},{x,y-w,-7},i%4 ? muted : cyan,150);
    }
    for (int i = -16; i <= 16; ++i)
    {
        float x = i*0.7f;
        quad({x,-1.5f,-8},{x+0.008f,-1.5f,-8},{x+0.008f,-1.5f,1},{x,-1.5f,1},0x3e4f9c,130);
    }
    for (int i = 0; i < 12; ++i)
    {
        float z = -i*0.7f;
        quad({-10,-1.5f,z},{10,-1.5f,z},{10,-1.5f,z-0.008f},{-10,-1.5f,z-0.008f},0x3e4f9c,130);
    }
    for (int h = 0; h < 2; ++h)
        for (int i = 0; i < 32; ++i)
        {
            float x = (h ? 1 : -1)*(1.45f+0.125f*i);
            float y = -0.95f+(0.52f+0.18f*beat)*std::sin(1.4f*i+game.time*3);
            quad({x,-1.6f,-5},{x+0.08f,-1.6f,-5},{x+0.08f,y,-5},{x,y,-5},handColor[h],60);
        }
}

static unsigned chartColor(bool full) { return full ? pink : cyan; }
static const char* chartControls(bool full) { return full ? "Buttons + two lasers" : "Buttons only"; }

static unsigned menuHighlight(const Game& game)
{
    // Keep the selected row light enough for dark text even on the first
    // frame. Keep each chart's tint after the initial focus animation.
    const bool chart = (game.page == Page::Songs && game.selected < 2) ||
                       (game.page == Page::Ready && game.selected == 0);
    const bool pressed = game.activationFeedback > 0;
    const float t = pressed ? game.activationFeedback : game.focusFeedback;
    if (!chart && t == 0) return ice;
    const float ease = t*t*(3-2*t);
    const float amount = chart ? 0.20f + 0.28f*ease : ease*(pressed ? 0.65f : 0.48f);
    const bool full = game.page == Page::Songs ? game.selected == 1 : game.full;
    const unsigned accent = chart ? chartColor(full) : pressed ? gold : cyan;
    auto channel = [&](int shift) {
        const float base = (ice >> shift) & 255;
        return unsigned(base + (((accent >> shift) & 255)-base)*amount + 0.5f) << shift;
    };
    return channel(16) | channel(8) | channel(0);
}

void Scene::modeIcon(Mode mode, float x, float y, unsigned color)
{
    auto p = [=](float dx, float dy) -> Point { return {x+dx,y+dy,PanelZ}; };
    switch (mode)
    {
    case Mode::Wrist: // Tilt about a fixed pivot.
        quad(p(-0.017f,-0.019f),p(-0.004f,-0.026f),p(0.023f,0.027f),p(0.010f,0.034f),color);
        rect(x-0.01f,y-0.027f,0.048f,0.008f,color);
        break;
    case Mode::Dial:
        ring(p(0,0),0.035f,0.008f,color,255);
        rect(x+0.012f,y+0.012f,0.013f,0.013f,color);
        break;
    case Mode::Arc:
        for (int i = -4; i <= 4; ++i)
            rect(x+i*0.009f,y-0.018f+0.0027f*i*i,0.009f,0.013f,color);
        break;
    case Mode::Point:
        ring(p(0,0),0.026f,0.006f,color,255);
        rect(x,y,0.007f,0.074f,color);
        rect(x,y,0.074f,0.007f,color);
        break;
    case Mode::Knob: // A horizontal face and a raised base.
        ring(p(0,0.008f),0.042f,0.010f,color,255,0.51f);
        rect(x,y-0.026f,0.068f,0.007f,color);
        rect(x+0.015f,y+0.012f,0.012f,0.010f,color);
        break;
    }
}

void Scene::centerNotice(const Game& game, float y)
{
    // Stable, two-hand confirmation. Only the time bar changes, not the text
    // position or the panel depth. Never place an overlay on the strike line.
    constexpr float half = 0.40f;
    rect(0,y,2*half,0.087f,ink);
    text(0,y+0.005f,0.036f,"Hands centered",ice);
    const float span = half*game.centerFeedback/Game::CenterDuration;
    rect(-span/2,y-0.034f,span,0.006f,cyan);
    rect(span/2,y-0.034f,span,0.006f,pink);
}

void Scene::menu(const Game& game)
{
    const auto page = game.page;
    // Lay out menu text by glyph advances, not the number of padding spaces.
    auto menuText = [&](float x, float y, float size, std::string_view line, unsigned color,
                        float width = 1.60f, float align = 0.5f)
    {
        float units = 0;
        for (unsigned char c : line)
            if (c >= 32 && c < 128) units += advance[c-32]+2;
        if (!units) return;
        size = std::min(size,49*width/units);
        drawRun(*this,x-align*units*(size/49),y,size,line,color,PanelZ);
    };
    quad({-0.93f,0.70f,PanelZ},{0.93f,0.70f,PanelZ},{0.93f,-0.70f,PanelZ},
         {-0.93f,-0.70f,PanelZ},ink,229);
    rect(-0.46f,0.70f,0.94f,0.006f,cyan);
    rect(0.47f,0.70f,0.92f,0.006f,pink);
    if (page == Page::Rehearsal)
    {
        menuText(0,0.575f,0.060f,"Laser rehearsal",ice);
        menuText(0,0.46f,0.038f,std::string(game.settings.modeName()) + "    /    No score",gold);
        menuText(0,0.365f,0.035f,game.settings.modeTip(),ice);
        menuText(0,0.27f,0.033f,"A   Repeat     /     X   Mode     /     B   Get ready",muted);
        if (game.centerFeedback > 0) centerNotice(game,0.175f);
        else menuText(0,0.175f,0.032f,"Click either stick to center. Match dots to rings.",ice);
        const char* cue = !game.ready() ? "Paused: bring both controllers into view" :
                          game.rehearsalTime >= Game::RehearsalDuration ? "Done! Press A to repeat" :
                          game.rehearsalTime < 5*Beat ? "Left hand" :
                          game.rehearsalTime < 9*Beat ? "Right hand" : "Both hands: reverse";
        menuText(0,0.065f,0.042f,cue,gold);
        rehearsal(game);
        return;
    }
    if (page == Page::Metronome)
    {
        const auto& timing = game.timing;
        const int beat = int(timing.elapsed/Beat);
        const bool listen = beat < CountInBeats;
        const int current = listen ? beat : beat-CountInBeats;
        const int total = listen ? CountInBeats : TimingExercise::Taps;
        menuText(0,0.52f,0.064f,"Audio timing",ice);
        menuText(0,0.30f,0.047f,listen ? "Listen for four clicks" : "Tap A on each click",listen ? gold : cyan);
        menuText(0,0.13f,0.055f,std::to_string(current+1)+" / "+std::to_string(total),ice);
        for (int i = 0; i < total; ++i)
        {
            const float x = (i-(total-1)*0.5f)*0.16f;
            rect(x,-0.025f,0.124f,0.045f,i == current ? (listen ? gold : cyan) : i < current ? muted : panel);
        }
        menuText(0,-0.22f,0.039f,"Taps recorded: " + std::to_string(timing.count),ice);
        menuText(0,-0.38f,0.034f,"Release A between taps. Follow the sound.",muted);
        menuText(0,-0.59f,0.035f,"B   Cancel",ice);
        return;
    }
    const char* headings[] = {"", "Afterglow", "How to play", "Settings", "Get ready",
                              "", "Paused", "Results", "", "", "Audio timing", "", "Menu comfort"};
    if (page != Page::Home)
        text(0,page == Page::Ready ? 0.58f : 0.534f,0.079f,headings[int(page)],ice);
    auto duration = [&](bool full) { return std::to_string(std::lround(game.chart.length(full))) + " sec"; };
    const auto& score = game.score;
    switch (page)
    {
    case Page::Home:
    {
        // Sunset disc, paired laser trails and an offset wordmark.
        const Point center{-0.425f,0.12f,PanelZ};
        for (int i = 0; i < 40; ++i)
        {
            float y = (i-19.5f)*0.016f;
            float w = 2*std::sqrt(0.32f*0.32f-y*y);
            rect(center.x,center.y+y,w,i < 18 ? 0.009f : 0.0162f,
                 (0x55+4*i)*65536u + (0x32+i)*256u + (0xee - i));
        }
        ring(center,0.349f,0.002f,pink,100);
        ring(center,0.366f,0.004f,cyan,80);
        for (int i = 0; i < 4; ++i)
        {
            float x = -0.77f+i*0.07f;
            quad({x,-0.26f,PanelZ},{x+0.036f,-0.26f,PanelZ},{x+0.51f,0.41f,PanelZ},
                 {x+0.482f,0.41f,PanelZ},i < 2 ? cyan : pink,180);
        }
        rect(-0.42f,0.075f,0.825f,0.226f,ink);
        text(-0.43f,0.075f,0.126f,"USC VR",ice);
        text(-0.42f,-0.36f,0.032f,"AFTERGLOW    /    120 BPM",cyan);
        break;
    }
    case Page::Songs:
        menuText(0,0.386f,0.035f,"120 BPM    /    Times include the four-beat count-in",muted);
        if (game.selected < 2)
        {
            const bool full = game.selected == 1;
            menuText(0,-0.46f,0.039f,std::string(Chart::name(full)) + " best    " +
                     std::to_string(game.settings.best[full]),chartColor(full));
        }
        break;
    case Page::Help:
    {
        const auto& guide = game.guide;
        const unsigned target = guide.target();
        constexpr const char* names[] = {"Taps", "Holds", "Chords"};
        constexpr const char* prompts[] = {"Tap the outlined lane, then release.",
                                           "Hold the outlined lane until the bar fills.",
                                           "Press both outlined lanes together."};
        for (int i = 0; i < ButtonGuide::Count; ++i)
        {
            const float x = (i-1)*0.46f;
            rect(x,0.39f,0.43f,0.089f,i == guide.exercise ? ice : panel);
            menuText(x,0.39f,0.039f,names[i],i == guide.exercise ? ink : muted,0.39f);
        }
        const char* prompt = !game.input.tracked[0] || !game.input.tracked[1] ? "Bring both controllers into view" :
                             game.waitingForRelease() ? "Release the buttons to begin" :
                             !target && guide.exercise == ButtonGuide::Chords ? "All done! Flick down for Practice." :
                             !target ? "Complete! Flick right for the next exercise." :
                             guide.matched ? "Nice! Release all buttons." : prompts[guide.exercise];
        menuText(0,0.26f,0.038f,prompt,ice);
        constexpr const char* controls[] = {"Left grip","Left trigger","Right trigger","Right grip","X   Left FX","A   Right FX"};
        for (int lane = 0; lane < 6; ++lane)
        {
            // Four keys across the strike line, two wide FX pads below them.
            const bool fx = lane >= Input::X;
            const int hand = fx ? lane-Input::X : lane/2;
            const float x = fx ? (hand ? 0.4f : -0.4f) : (lane-1.5f)*0.40f;
            const float y = fx ? -0.163f : 0.05f;
            const float width = fx ? 0.76f : 0.36f;
            const unsigned accent = fx ? gold : handColor[hand];
            const bool down = game.input.tracked[hand] && game.input.down[lane];
            if (target & (1u<<lane)) rect(x,y,width+0.022f,0.182f,ice);
            rect(x,y,width,0.16f,down ? accent : panel);
            rect(x,y-0.052f,down ? width-0.04f : 0.055f,0.012f,down ? ink : accent);
            menuText(x,y+0.012f,0.036f,controls[lane],down ? ink : accent,width-0.026f);
        }
        if (guide.exercise == ButtonGuide::Holds && target)
        {
            rect(0,-0.329f,1.54f,0.026f,panel);
            const float w = 1.54f*guide.held;
            if (w > 0) rect(-0.77f+w/2,-0.329f,w,0.026f,guide.matched ? ice : gold);
        }
        else menuText(0,-0.329f,0.031f,"In a song, press as notes reach the white line.",muted);
        menuText(0,-0.472f,0.034f,"Left stick: left / right changes exercise, up repeats",ice);
        menuText(0,-0.60f,0.036f,"Stick down   Practice     /     B   Back",cyan);
        return;
    }
    case Page::Ready:
    {
        menuText(0,0.46f,0.046f,std::string(Chart::name(game.full)) + "    /    " + duration(game.full) +
                 "    /    " + chartControls(game.full),chartColor(game.full));
        if (game.full || game.selected == 1 || game.selected == 2)
            menuText(0,0.36f,0.035f,game.settings.modeTip(),ice);
        else menuText(0,0.36f,0.035f,"Count four beats, then press notes on the white line",ice);
        for (int h = 0; h < 2; ++h)
        {
            float x = h ? 0.36f : -0.36f;
            if (game.settings.mode == Mode::Knob)
            {
                // Clockwise face rotation and rightward bar travel agree.
                const float cx = h ? 0.76f : -0.76f;
                const float angle = game.dial[h]*1.45f;
                ring({cx,0.25f,PanelZ},0.071f,0.010f,handColor[h],255,0.55f);
                rect(cx+0.045f*std::sin(angle),0.25f+0.025f*std::cos(angle),0.017f,0.014f,ice);
            }
            rect(x,0.25f,0.59f,0.012f,panel);
            rect(x,0.25f,0.006f,0.052f,muted);
            rect(x+game.dial[h]*0.29f,0.25f,0.039f,0.059f,handColor[h]);
        }
        const bool ready = game.ready();
        const char* status = ready ? "Click either stick or press Y to center" :
                                     "Bring both controllers into view to start";
        const char* action;
        if (game.selected == 3)
            action = "A or B   Back to song select";
        else if (game.selected == 2)
            action = "A   Rehearse for 8 seconds     /     No score";
        else if (game.selected == 1)
            action = "Aim + trigger to choose     /     A or X   Next mode";
        else
            action = ready ? "A   Start     /     X   Mode     /     B   Back" :
                             "X   Mode     /     B   Back";
        if (game.centerFeedback > 0) centerNotice(game,0.145f);
        else menuText(0,0.145f,0.032f,std::string(game.full ? "Laser: " : "Preview: ") + game.settings.modeName() +
                      "   /   " + status,gold);
        menuText(0,0.049f,0.032f,action,ice);
        break;
    }
    case Page::Paused:
        if (!game.ready())
        {
            menuText(0,0.412f,0.036f,"Tracking lost. Bring both controllers into view.",gold);
            menuText(0,-0.39f,0.033f,"Resume and centering need both controllers",ice);
        }
        else if (game.centerFeedback > 0) centerNotice(game,-0.39f);
        else
        {
            const char* tip = "Click either stick or press Y to center";
            if (game.waitingForRelease())
            {
                if (game.input.back) tip = "Release B, then press B to resume";
                else if (game.input.center) tip = "Release the stick click or Y to continue";
                else if (game.input.down[Input::A] && !game.buttons[Input::A]) tip = "Release A to continue";
                else if (game.input.down[Input::RightTrigger] && !game.buttons[Input::RightTrigger])
                    tip = "Release the right trigger to continue";
            }
            else if (game.buttons[Input::RightTrigger] || game.buttons[Input::A])
                tip = "Press B to resume without releasing notes";
            menuText(0,-0.39f,0.033f,tip,gold);
        }
        menuText(0,0.305f,0.038f,std::string(game.settings.modeName()) + "    /    Combo " + std::to_string(score.combo),cyan);
        break;
    case Page::Comfort:
        menuText(0,0.38f,0.036f,"Live preview    /    The play area stays fixed",cyan);
        break;
    case Page::Settings:
        if (game.selected == 4)
            menuText(0,0.405f,0.034f,std::string(game.settings.modeName()) + ": " + game.settings.modeTip(),ice);
        else menuText(0,0.405f,0.034f,game.selected == 3 ? "A   Guided timing test     /     Left or right   Adjust 10 ms" :
                      game.selected == 5 ? "Preview menu distance and scale" : "Move the left stick sideways to adjust",muted);
        break;
    case Page::Timing:
    {
        const auto& timing = game.timing;
        auto ms = [](int offset) { return (offset > 0 ? "+" : "") + std::to_string(offset) + " ms"; };
        menuText(0,0.37f,0.039f,"Current offset: " + ms(game.settings.offsetMs),ice);
        if (timing.hasPreview())
            menuText(0,0.245f,0.043f,"Suggested: " + ms(timing.suggestedMs),cyan);
        else if (!game.input.tracked[0] || !game.input.tracked[1])
            menuText(0,0.245f,0.038f,"Bring both controllers into view to calibrate.",gold);
        else if (timing.state == TimingExercise::Interrupted)
            menuText(0,0.245f,0.038f,"Interrupted. No changes saved.",gold);
        else if (timing.state == TimingExercise::Unsteady)
            menuText(0,0.245f,0.036f,"Try again: aim for at least six steady taps.",gold);
        else menuText(0,0.245f,0.036f,"Listen for four clicks, then tap A on the next eight.",cyan);
        menuText(0,0.105f,0.034f,"Early taps need a negative offset. Late taps need a positive one.",muted);
        break;
    }
    case Page::Results:
        menuText(0,0.32f,0.061f,score.grade+"     "+std::to_string(score.points)+(score.clear ? "     Clear" : "     Failed"),gold);
        menuText(0,0.17f,0.038f,"Critical " + std::to_string(score.perfect) + "    Near " +
                 std::to_string(score.good) + "    Error " + std::to_string(score.miss),ice);
        menuText(0,0.065f,0.036f,"Max combo " + std::to_string(score.maxCombo) + "     Gauge " +
                 std::to_string(int(score.gauge*100))+"%",cyan);
        break;
    default: break;
    }
    if ((page == Page::Paused && game.handReady(0)) || page == Page::Ready)
        menuText(0,page == Page::Paused ? -0.50f : -0.62f,0.032f,
                 "Stick left / right     Note speed " + std::to_string(game.settings.speed) + "%",muted);

    const float x = game.rowX(), w = game.rowWidth()/2;
    const float size = page == Page::Settings ? 0.044f : 0.048f;
    constexpr float inset = 0.10f;
    const auto choices = game.choices();
    for (int i = 0; i < int(choices.size()); ++i)
    {
        const auto& label = choices[i];
        const bool enabled = game.enabled(i);
        const bool focus = enabled && game.selected == i;
        const float y = game.rowY(i), h = game.rowHalfHeight(i);
        if (game.modeRow(i))
        {
            // Focus is transient; the filled tile always shows the actual mode.
            const int hover = focus && game.ray && game.input.pointing &&
                std::abs(game.input.cursor.y-y) <= h ? game.pointedMode() : -1;
            for (int m = 0; m < ModeCount; ++m)
            {
                const float cx = Game::modeX(m);
                const bool active = game.settings.mode == Mode(m);
                const unsigned color = active ? ink : ice;
                rect(cx,y,Game::TileWidth,2*h,active ? (focus ? menuHighlight(game) : cyan) : panel);
                modeIcon(Mode(m),cx-0.094f,y,active ? ink : muted);
                menuText(cx+0.045f,y,0.037f,ModeNames[m],color,0.18f);
                if (active || m == hover)
                    rect(cx,y-h+0.006f,active ? 0.12f : 0.27f,0.008f,active ? ink : gold);
            }
            if (focus)
                for (float side : {-1.f,1.f}) rect(side*0.82f,y,0.012f,2*h,gold);
            continue;
        }
        const unsigned foreground = !enabled ? muted : focus ? ink : ice;
        rect(x,y,2*w,2*h,focus ? menuHighlight(game) : panel);
        if (focus)
        {
            // A solid chevron leaves the label stationary and clear of the pointer margin.
            const float a = x-w+0.027f;
            quad({a,y+0.032f,PanelZ},{a+0.018f,y+0.032f,PanelZ},
                 {a+0.046f,y,PanelZ},{a+0.028f,y,PanelZ},ink);
            quad({a+0.028f,y,PanelZ},{a+0.046f,y,PanelZ},
                 {a+0.018f,y-0.032f,PanelZ},{a,y-0.032f,PanelZ},ink);
        }
        if (page == Page::Songs && i < 2)
        {
            const bool full = i == 1;
            const unsigned accent = chartColor(full);
            rect(x-w+0.007f,y,0.014f,2*h,accent);
            menuText(x-w+inset,y+0.038f,0.054f,label,foreground,0.75f,0.f);
            menuText(x-w+inset,y-0.044f,0.035f,chartControls(full),
                     focus ? ink : muted,0.75f,0.f);
            menuText(x+w-inset,y,0.047f,duration(full),focus ? ink : accent,0.30f,1.f);
            continue;
        }
        // Game::choices separates values with padding, optionally around a slash.
        const std::string_view row(label);
        const auto split = row.find("  ");
        const auto value = row.find_first_not_of(" /",split);
        if (value == std::string_view::npos)
            menuText(x,y,size,row,foreground,2*(w-inset));
        else if (page == Page::Comfort)
        {
            const unsigned accent = focus ? ink : cyan;
            menuText(x-w+0.13f,y,size,"-",accent);
            menuText(x+w-0.13f,y,size,"+",accent);
            menuText(x-0.31f,y,0.042f,row.substr(0,split),foreground,0.30f,0.f);
            menuText(x+0.31f,y,0.042f,row.substr(value),accent,0.27f,1.f);
        }
        else
        {
            menuText(x-w+inset,y,size,row.substr(0,split),foreground,w-inset+0.06f,0.f);
            menuText(x+w-inset,y,size,row.substr(value),focus ? ink : cyan,w-inset-0.18f,1.f);
        }
    }
    if (page == Page::Paused && !game.ready())
    {
        if (game.handReady(0)) menuText(0,-0.616f,0.032f,"Left stick to move     /     X to select",muted);
        if (game.handReady(1)) menuText(0,-0.616f,0.032f,"Aim and pull the right trigger to select",muted);
    }
    else if (page == Page::Settings && game.selected == 4)
        menuText(0,-0.616f,0.032f,"Aim + trigger to choose     /     Stick left or right     /     B   Back",muted);
    else if (page == Page::Comfort)
        menuText(0,-0.616f,0.032f,"Stick left / right or aim at - / +     /     B   Cancel",muted);
    else if (page != Page::Ready)
        menuText(0,-0.616f,0.032f,page == Page::Paused ? "Aim + right trigger     /     Stick + A     /     B   Resume" :
                 page == Page::Home ? "Flick or hold left stick     /     A selects     /     Aim + right trigger" :
                 "Aim + right trigger     /     Stick + A     /     B   Back",muted);
    if (game.input.pointing && (page != Page::Paused || game.handReady(1)))
    {
        auto p = game.input.cursor;
        ring(p,0.025f,0.007f,ink,255);
        ring(p,0.021f,0.005f,ice,255);
        rect(p.x,p.y,0.009f,0.009f,ice);
    }
}

void Scene::rehearsal(const Game& game)
{
    const auto targets = game.rehearsalTargets();
    const bool point = game.settings.mode == Mode::Point;
    const bool arc = game.settings.mode == Mode::Arc;
    if (point)
    {
        // Draw directly on the gameplay aim plane, not a second menu plane.
        const float y = game.settings.strikeY();
        quad({-LaneRadius,y+0.004f,StrikeZ},{LaneRadius,y+0.004f,StrikeZ},
             {LaneRadius,y-0.004f,StrikeZ},{-LaneRadius,y-0.004f,StrikeZ},ice);
    }
    for (int h = 0; h < 2; ++h)
    {
        const unsigned color = handColor[h];
        const float x = h ? 0.43f : -0.43f;
        text(x,-0.062f,0.035f,h ? "Right" : "Left",color);
        const float t = targets[h];
        Point target, actual;
        bool visible = game.ready();
        if (point)
        {
            target = {LaneRadius*t,game.settings.strikeY(),StrikeZ};
            actual = game.input.aim[h];
            visible = visible && actual.z == StrikeZ && std::abs(actual.x) < 0.70f &&
                      actual.y < 0 && actual.y > -0.70f;
        }
        else
        {
            constexpr float span = 0.315f, base = -0.34f;
            target = {x+span*t,base,PanelZ};
            actual = {x+span*game.dial[h],base,PanelZ};
            if (arc)
            {
                target.y += heightAt(t);
                actual.x = x + span*std::clamp((game.input.hands[h].x-game.centers[h].x)/reach,-1.f,1.f);
                actual.y += std::clamp(game.input.hands[h].y-game.centers[h].y,-0.16f,0.18f);
                for (int i = -15; i <= 15; ++i)
                    rect(x+span*i/15,base+heightAt(i/15.f),0.015f,0.008f,muted);
            }
            else
            {
                rect(x,base,2*span,0.009f,muted);
                rect(x,base,0.006f,0.048f,muted);
            }
        }
        // Nested sizes keep both hands distinguishable when Point rays cross.
        const float radius = point && h ? 0.064f : 0.046f;
        const bool matched = visible && std::hypot(actual.x-target.x,actual.y-target.y) < 0.045f;
        if (matched) ring(target,radius+0.009f,0.005f,ice,210);
        ring(target,radius,0.009f,color,255);
        if (visible)
        {
            const float dot = point && !h ? 0.025f : 0.016f;
            ring(actual,dot,dot,color,255);
        }
    }
    if (!point)
    {
        rect(0,-0.59f,1.48f,0.012f,panel);
        const float width = 1.48f*game.rehearsalTime/Game::RehearsalDuration;
        rect(-0.74f+width/2,-0.59f,width,0.012f,gold);
    }
}

TrackLayout::TrackLayout(const Game& game) : ahead(game.ahead()), y(game.settings.strikeY())
{
    if (game.settings.mode != Mode::Arc) return;
    // A single strike line for both hands, stationary between recenters.
    const auto& c = game.centers;
    z = std::clamp((c[0].z+c[1].z)*0.5f - 0.06f,-0.80f,-0.55f);
    y = std::clamp((c[0].y+c[1].y)*0.5f + 0.06f,0.54f*z,-0.15f);
}

Point TrackLayout::deck(float x, float seconds) const
{
    // Preserve the original apparent scroll rate as the near edge moves closer.
    float t = seconds / ahead;
    float d = t / (t + (1-t)*(StrikeZ/z));
    return {x, y + (0.47675f-y)*d, z + (-3.673f-z)*d};
}

Point TrackLayout::arc(Point center, float x, float seconds) const
{
    Point p = deck(center.x + reach*x,seconds);
    p.y += heightAt(x);
    return p;
}

void Scene::countIn(const Game& game)
{
    // Sample the same calibrated clock as the approaching notes. A late frame
    // goes straight to the current beat; no animation state survives a retry.
    const float beats = std::max(0.f,game.time)/Beat;
    const int current = int(beats);
    const int remaining = CountInBeats-current;
    const unsigned accent = remaining == 1 ? cyan : gold;
    text(0,0.597f,0.075f,std::to_string(remaining),accent);
    for (int i = 0; i < CountInBeats; ++i)
    {
        const float x = (i-(CountInBeats-1)*0.5f)*0.093f;
        rect(x,0.505f,0.078f,0.014f,i < current ? muted : panel);
        if (i == current)
        {
            const float width = 0.078f*(1-(beats-current));
            rect(x-0.039f+width/2,0.505f,width,0.014f,accent);
        }
    }
    // Keep the cue in the HUD, above the far end of the highway.
    static constexpr const char* first[] = {"First: Left grip", "First: Left trigger", "First: Right trigger",
                                             "First: Right grip", "First: X", "First: A"};
    text(0,0.435f,0.036f,first[game.chart.notes.front().lane],remaining == 1 ? cyan : ice);
}

void Scene::hud(const Game& game, bool counting)
{
    // Fixed stage-space columns keep the numbers off the approaching lanes.
    // A dark backing separates the glyphs from the animated sky in both eyes.
    const auto& score = game.score;
    constexpr float column = 0.48f;
    rect(0,0.54f,1.44f,0.30f,ink);
    for (float side : {-1.f,1.f}) rect(side*0.24f,0.54f,0.004f,0.22f,panel);
    const float progress = std::clamp(game.time/game.chart.length(game.full),0.f,1.f);
    rect(0,0.69f,1.44f,0.012f,panel);
    if (progress > 0) rect((progress-1)*0.72f,0.69f,1.44f*progress,0.012f,cyan);

    // Fixed 2-3-3 digit groups up to 10 000 000. No horizontal jumps at
    // powers of ten or when the font gives adjacent digits different widths.
    text(-column,0.606f,0.032f,"SCORE",muted);
    int points = score.points;
    char digits[8];
    for (int i = 7; i >= 0; --i) { digits[i] = char('0'+points%10); points /= 10; }
    bool leading = true;
    for (int i = 0; i < 8; ++i)
    {
        leading = leading && digits[i] == '0' && i != 7;
        constexpr float size = 0.046f;
        const float x = -column+(i-3.5f)*0.044f + (i < 2 ? -0.015f : i < 5 ? 0.f : 0.015f);
        const float half = (advance[digits[i]-32]+2)*size/98;
        drawRun(*this,x-half,0.503f,size,{digits+i,1},leading ? muted : ice,PanelZ);
    }

    if (counting) countIn(game);
    else
    {
        text(0,0.637f,0.031f,"COMBO",muted);
        text(0,0.542f,0.074f,std::to_string(score.combo),ice);
        if (score.last != Rating::None && game.time-score.lastTime < 0.32f)
        {
            constexpr const char* labels[] = {"","CRITICAL","NEAR","ERROR"};
            constexpr unsigned colors[] = {ice,cyan,gold,pink};
            text(0,0.434f,0.046f,labels[int(score.last)],colors[int(score.last)]);
        }
    }

    const unsigned gaugeColor = score.clear ? cyan : gold;
    text(column,0.606f,0.032f,"GAUGE",muted);
    text(column,0.521f,0.044f,std::to_string(int(score.gauge*100))+"%",gaugeColor);
    constexpr float bar = 0.34f, left = column-bar/2;
    rect(column,0.447f,bar,0.020f,panel);
    if (score.gauge > 0) rect(left+bar*score.gauge/2,0.447f,bar*score.gauge,0.020f,gaugeColor);
    rect(left+bar*0.70f,0.447f,0.006f,0.038f,ice);
    if (game.centerFeedback > 0) centerNotice(game,0.756f);
}

void Scene::highway(const Game& game)
{
    const float ahead = game.ahead();
    const bool arc = game.settings.mode == Mode::Arc;
    const TrackLayout layout(game);
    auto track = [&](float x, float dt) { return layout.deck(x,dt); };
    auto strip = [&](float x, float x2, float width, float t, float end, unsigned color) {
        quad(track(x-width/2,t), track(x+width/2,t), track(x2+width/2,end), track(x2-width/2,end), color);
    };
    const float unit = ahead / 1.65f;
    const bool counting = game.time < CountInDuration && game.score.last == Rating::None && !game.chart.notes.empty();
    // Draw the deck last so even a large lean cannot put HUD ink over notes.
    hud(game,counting);
    strip(0,0,0.96f,0,ahead,ink);
    for (int i = -2; i <= 2; ++i) strip(i*0.17f,i*0.17f,0.006f,0,ahead,panel);
    for (float t = std::ceil(game.time/Beat)*Beat-game.time; t < ahead; t += Beat)
        strip(0,0,0.68f,t,t+0.012f*unit,0x283659);
    for (int h = 0; h < 2; ++h)
    {
        float edge = h ? 0.43f : -0.43f;
        strip(edge,edge,0.085f,0,ahead,panel);
        strip(edge,edge,0.012f,0,ahead,handColor[h]);
    }
    if (game.full) trails(game,layout);
    strip(0,0,0.96f,-0.012f*unit,0.012f*unit,ice);
    for (int lane = 5; lane >= 0; --lane)
    {
        bool fx = lane >= 4;
        float x = fx ? (lane == 4 ? -0.17f : 0.17f) : (lane-1.5f)*0.17f;
        float width = fx ? 0.316f : 0.148f;
        if (game.buttons[lane]) strip(x,x,width,-0.042f*unit,0.005f*unit,fx ? gold : cyan);
        for (auto& note : game.chart.notes)
        {
            if (note.lane != lane || note.end < game.time || (!game.full && note.start >= Chart::PracticeDuration) || note.start > game.time+ahead) continue;
            float t = std::max(0.f, note.start-game.time);
            if (note.end > note.start)
                strip(x,x,width*0.72f,t,std::min(ahead,note.end-game.time),fx ? 0xad642b : 0x618ac4);
            // Accent the first playable beat behind the normal note face.
            if (counting && note.start == CountInDuration)
                strip(x,x,width+0.018f,t,t+0.070f*unit,cyan);
            strip(x,x,width,t,t+0.052f*unit,fx ? 0x914710 : 0x718eb2);
            strip(x,x,width,t,t+0.036f*unit,fx ? gold : ice);
        }
    }
    if (game.full && !arc && game.settings.mode != Mode::Point)
        for (int h = 0; h < 2; ++h)
        {
            float x = LaneRadius*game.lasers[h];
            float depth = h ? -0.068f : -0.035f;
            if (game.onPath[h]) ring(track(x,0),0.06f,0.009f,handColor[h],220);
            strip(x,x,0.074f,depth*unit,(depth+0.034f)*unit,handColor[h]);
            strip(x,x,0.014f,depth*unit,(depth+0.034f)*unit,ice);
        }
    const char* labels[] = {"LG","LT","RT","RG"};
    const auto line = track(0,0);
    float pitch = arc ? 0.17f : 0.21f;
    float depth = arc ? line.z : PanelZ;
    float scale = depth/PanelZ;
    // Labels sit behind the strike line. Match its apparent vertical shift
    // so lowering the Point deck cannot put a ribbon across the lane names.
    float labelY = arc ? line.y-0.12f*scale : -0.54f + (line.y-StrikeY)*PanelZ/StrikeZ;
    for (int i = 0; i < 4; ++i)
        text((i-1.5f)*pitch,labelY,0.039f*scale,labels[i],game.buttons[i] ? cyan : ice,depth);
    text(-pitch,labelY-0.10f*scale,0.032f*scale,"X   FX",gold,depth);
    text(pitch,labelY-0.10f*scale,0.032f*scale,"A   FX",gold,depth);
}

// Keep the center open for the aim ring and notes. Put each hand's badge
// on its own side so both remain visible when the ribbons meet.
void Scene::captureMark(Point target, float width, const Sweep& sweep, bool rightSide, Mode mode)
{
    target.x += (rightSide ? 1.95f : -1.95f)*width;
    // Arc rises from the deck: placing its badge below the ribbon makes it
    // pass through the opaque strike line. Keep the entire diamond above it.
    target.y += (mode == Mode::Arc ? 1.35f : -0.92f)*width;
    auto p = [&](float x, float y) -> Point {
        return {target.x+x*width,target.y+y*width,target.z};
    };
    auto diamond = [&](float radius, unsigned color) {
        quad(p(-radius,0),p(0,radius),p(radius,0),p(0,-radius),color);
    };
    diamond(0.78f,handColor[sweep.hand]);
    diamond(0.62f,ink);
    // Read the current segment, not the player's smoothed motion. The arrow
    // flips on the exact turn frame, even during magnetic retention.
    if (sweep.from == sweep.to)
        diamond(0.29f,ice);
    else
    {
        const float d = sweep.to > sweep.from ? 1.f : -1.f;
        for (float side : {-1.f,1.f})
            quad(p(-0.22f*d,side*0.31f),p(0.02f*d,side*0.31f),
                 p(0.35f*d,0),p(0.06f*d,0),ice);
    }
}

// Both eyes see the same faceted ribbon in world space.
void Scene::trails(const Game& game, const TrackLayout& layout)
{
    const bool arc = game.settings.mode == Mode::Arc;
    const float width = arc ? 0.027f : 0.047f;
    const Sweep* captured[2]{};
    Point targets[2];
    for (auto it = game.chart.sweeps.rbegin(); it != game.chart.sweeps.rend(); ++it)
    {
        const auto& sweep = *it;
        int h = sweep.hand;
        float begin = std::max(0.f,sweep.start-game.time);
        float end = std::min(game.ahead(),sweep.end-game.time);
        if (end <= begin) continue;
        auto path = [&](float t) -> Point {
            float x = sweep.at(game.time+t), d = t/game.ahead();
            if (arc) return layout.arc(game.centers[h],x,t);
            Point p = layout.deck(LaneRadius*x,t);
            p.y += 0.12f*std::sin(d*3.14159f);
            return p;
        };
        auto offset = [](Point p, float x, float y) -> Point { return {p.x+x,p.y+y,p.z}; };
        int count = 1+int((end-begin)*48);
        Point far = path(end);
        Point foot = layout.deck(far.x,end);
        for (int i = count-1; i >= 0; --i)
        {
            float t = begin+(end-begin)*i/count;
            Point near = path(t);
            float w = width;
            if (arc)
            {
                // Project the timing of a lifted ribbon onto the button lanes.
                Point base = layout.deck(near.x,t);
                quad(offset(base,-w,0),offset(base,w,0),offset(foot,w,0),
                     offset(foot,-w,0),handColor[h],90);
                foot = base;
            }
            float glow = (game.onPath[h] ? 1.f : 0.65f*game.proximity[h]) *
                         std::max(0.f,1-t/(game.ahead()*0.38f));
            if (glow > 0)
                quad(offset(near,-w*2.3f,0),offset(near,w*2.3f,0),offset(far,w*2.3f,0),
                     offset(far,-w*2.3f,0),handColor[h],uint8_t(48*glow));
            quad(offset(near,-w*1.7f,0),offset(near,w*1.7f,0),offset(far,w*1.7f,0),
                 offset(far,-w*1.7f,0),handColor[h],uint8_t(37+95*glow));
            quad(offset(near,-w,0),offset(near,w,0),offset(far,w,0),
                 offset(far,-w,0),h ? 0x872752 : 0x08789c,210);
            for (float sign : {-1.f,1.f})
                quad(offset(near,sign*w,0),offset(near,0,w*0.45f),
                     offset(far,0,w*0.45f),offset(far,sign*w,0),handColor[h],sign < 0 ? 210 : 110);
            float core = w*(0.12f+0.24f*glow);
            quad(offset(near,-core,w*0.45f),offset(near,core,w*0.45f),
                 offset(far,core,w*0.45f),offset(far,-core,w*0.45f),ice,uint8_t(205+50*glow));
            far = near;
        }
        if (begin == 0)
        {
            ring(far,width*1.5f,width*0.30f,handColor[h],245);
            if (game.onPath[h])
            {
                captured[h] = &sweep;
                targets[h] = far;
            }
        }
    }
    // Composite after both ribbons, but before the strike line and notes.
    // When the hands cross, keep the badges outside the pair of targets.
    const bool crossed = captured[0] && captured[1] && targets[0].x > targets[1].x;
    for (int h = 0; h < 2; ++h)
        if (captured[h]) captureMark(targets[h],width,*captured[h],(h == 1) != crossed,game.settings.mode);
}

void Scene::hands(const Game& game, Point head, Rotation facing)
{
    for (int h = 0; h < 2; ++h)
    {
        const bool playing = game.page == Page::Playing;
        const bool active = playing && game.onPath[h];
        const unsigned color = handColor[h];
        auto hand = game.input.hands[h];
        if (playing && game.settings.mode == Mode::Point && game.full)
        {
            auto target = game.input.aim[h];
            if (target.z == StrikeZ)
            {
                if (active) target = {LaneRadius*game.lasers[h],game.settings.strikeY(),StrikeZ};
                target.x = std::clamp(target.x,-0.67f,0.67f);
                target.y = std::clamp(target.y,-0.69f,0.22f);
                if (game.input.positioned[h])
                {
                    auto start = game.input.hands[h];
                    auto side = [](Point p,float w) -> Point { return {p.x+w,p.y+w,p.z}; };
                    quad(side(start,-0.002f),side(start,0.002f),side(target,0.004f),
                         side(target,-0.004f),color,active ? 190 : 105);
                }
                float radius = h ? 0.047f : 0.033f;
                ring(target,radius,0.008f,color,255);
                ring(target,radius-0.009f,0.003f,ice,220);
            }
        }
        const bool arc = game.settings.mode == Mode::Arc && game.ready();
        if (arc)
        {
            // Match trace(): each hand's neutral height maps to the same
            // clamped strike line, even with uneven arm heights or reach.
            const TrackLayout layout(game);
            const auto& center = game.centers[h];
            if (active) hand = layout.arc(center,game.lasers[h],0);
            else
            {
                hand = layout.deck(hand.x,0);
                hand.y += game.input.hands[h].y-center.y;
            }
            if (!playing)
                for (int i = -10; i <= 10; ++i)
                    ring(layout.arc(center,i/10.f,0),0.005f,0.004f,color,145);
        }
        else hand.y += 0.06f;
        // Keep the indicators distinct even with both hands against the headset.
        Point p = rotate(inverse(facing),{hand.x-head.x,hand.y-head.y,hand.z-head.z});
        float close = game.input.positioned[h] ? std::clamp((p.z+0.38f)/0.14f,0.f,1.f) : 1.f;
        close = close*close*(3-2*close);
        p.x += ((h ? 0.235f : -0.235f)-p.x)*close;
        p.y += (-0.113f-p.y)*close;
        p.z += (-0.53f-p.z)*close;
        const float hitGlow = playing ? std::max(0.f,1-(game.time-game.hitTime[h])/0.23f) : 0;
        const size_t first = vertices.size();
        ring(p,0.026f+0.013f*(active ? 1.f : hitGlow),0.006f,color,190);
        ring(p,0.019f,0.002f,ice,200);
        float angle = game.dial[h]*2.2f;
        ring({p.x+0.026f*std::sin(angle),p.y+0.026f*std::cos(angle),p.z},
             0.005f,0.005f,ice,240);
        if (hitGlow > 0)
        {
            for (int i = 0; i < 9; ++i)
            {
                float phase = std::fmod(game.time*2.4f+i*0.37f,1.f);
                float a = i*2.4f+game.time*4;
                float r = 0.035f+0.05f*phase;
                Point spark{p.x+r*std::cos(a),p.y+r*std::sin(a),p.z-phase*0.08f};
                float w = 0.004f*hitGlow;
                quad({spark.x-w,spark.y,spark.z},{spark.x,spark.y+w*2,spark.z},
                     {spark.x+w,spark.y,spark.z},{spark.x,spark.y-w*2,spark.z},i%2 ? color : ice,
                     uint8_t(255*(1-phase)));
            }
        }
        // Face the viewer, then transform both eyes' shared geometry back to
        // stage coordinates. A head tilt must not turn a dial edge-on.
        for (size_t i = first; i < vertices.size(); ++i)
        {
            Point v = rotate(facing,vertices[i].position);
            vertices[i].position = {head.x+v.x,head.y+v.y,head.z+v.z};
        }
    }
}

void Scene::draw(const Game& game, Point head, Rotation facing)
{
    vertices.clear();
    backdrop(game);
    if (game.page == Page::Playing) highway(game);
    else
    {
        const size_t first = vertices.size();
        menu(game);
        // Both eyes project the same stage-space panel. Exclude the backdrop,
        // controller poses and Point rehearsal's actual strike-plane targets.
        const auto& layout = game.menuLayout();
        const float z = layout.z(), scale = layout.scale();
        if (z != PanelZ || scale != 1.f)
            for (size_t i = first; i < vertices.size(); ++i)
            {
                auto& p = vertices[i].position;
                if (p.z == PanelZ) p = {p.x*scale,p.y*scale,z};
            }
    }
    if (game.page == Page::Playing || game.page == Page::Ready) hands(game,head,facing);
}
}

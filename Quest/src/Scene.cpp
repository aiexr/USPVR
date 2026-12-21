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

// Select the face before fitting the text to its available width.
static int fontOffset(float size) { return size >= 0.042f ? 96 : 0; }

static void drawRun(Scene& scene, float x, float y, float size, std::string_view line,
                    unsigned color, float depth, int face)
{
    const float unit = size/49;
    const float skew = face && size*PanelZ/depth > 0.055f ? 0.16f : 0;
    for (unsigned char c : line)
    {
        if (c < 32 || c >= 128) continue;
        const int id = face+c-32;
        float l = x-7*unit, r = l+94*unit, top = y+44*unit, bottom = y-50*unit;
        float u = (id%16*96+1)/1536.f, v = (id/16*96+1)/1152.f;
        if (c != ' ')
        {
            for (int corner : {0,1,2,0,2,3})
            {
                bool right = corner == 1 || corner == 2;
                bool low = corner >= 2;
                float py = low ? bottom : top;
                scene.vertices.push_back({{(right ? r : l)+(py-y)*skew,py,depth},
                    uint8_t(color>>16),uint8_t(color>>8),uint8_t(color),255,
                    u+(right ? 94/1536.f : 0),v+(low ? 94/1152.f : 0)});
            }
        }
        x += (scene.advance[id]+2)*unit;
    }
}

void Scene::text(float x, float y, float size, const std::string& line, unsigned color, float depth)
{
    const float unit = size/49;
    const int face = fontOffset(size*PanelZ/depth);
    for (unsigned char c : line)
        if (c >= 32 && c < 128) x -= (advance[face+c-32]+2)*unit*0.5f;
    drawRun(*this,x,y,size,line,color,depth,face);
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

// Each wall section starts beyond the chart, then accelerates past the player.
// Derive positions from playback time so a pause or missed frame cannot add drift.
void Scene::walls(float seconds)
{
    constexpr int sections = 8;
    const float phase = seconds/(2*Beat);
    for (int h = 0; h < 2; ++h)
    {
        const float side = h ? 1.f : -1.f;
        const unsigned light = handColor[h];
        for (int i = 0; i < sections; ++i)
        {
            const float cycle = phase + float(i)/sections;
            const float t = cycle - std::floor(cycle);
            const float z = -13.f + 3.f*t + 10.5f*t*t;
            const float length = (3.f+21.f*t)/sections;
            const float fade = std::min(1.f,5.f*t);
            // Raked fins and inset light strips recede on both sides of the deck.
            auto p = [=](float along, float y) -> Point {
                const float depth = z - along*length;
                return {side*(1.23f-0.10f*depth+0.19f*std::abs(y)),y,depth};
            };
            auto band = [&](float a, float b, float lo, float hi, unsigned color, int alpha) {
                quad(p(a,lo),p(b,lo),p(b,hi),p(a,hi),color,uint8_t(alpha*fade));
            };
            for (float edge : {-1.55f,2.3f})
            {
                band(0,0.91f,0,edge,h ? 0x351741 : 0x122851,208);
                band(0,0.075f,0,edge,light,80);
                band(0,0.018f,0,edge,light,183);
                band(0,0.88f,edge*0.69f,edge*0.715f,light,172);
                band(0.05f,0.81f,edge*0.64f,edge*0.65f,light,82);
            }
            const float y = 0.26f*(i%4-1.5f);
            band(0,0.9f,y-0.036f,y+0.036f,light,75);
            band(0,0.6f,y-0.012f,y+0.012f,light,218);
        }
    }
}

void Scene::skyline(float seconds)
{
    // Two depths of buildings, slowly cycling window lights and passing traffic.
    for (int layer = 0; layer < 2; ++layer)
    {
        const float z = layer ? -5.f : -7.5f;
        for (int i = -24; i <= 24; ++i)
        {
            const float x = (i+layer*0.5f)*0.43f;
            const float top = -0.9f+float((i*i*7+111+i*3+layer*5)%17)*(layer ? 0.067f : 0.116f);
            const unsigned light = x < 0 ? cyan : pink;
            quad({x,-1.5f,z},{x+0.4f,-1.5f,z},{x+0.4f,top,z},{x,top,z},layer ? 0x111631 : 0x2c2053);
            quad({x,top,z},{x+0.4f,top,z},{x+0.4f,top-0.014f,z},{x,top-0.014f,z},light,94);
            for (int j = 0; j < 5; ++j)
            {
                const float l = x+0.04f+0.09f*((i*i+j)%3), y = top-0.1f-j*0.11f;
                if (y < -1.45f) break;
                quad({l,y,z},{l+0.094f,y,z},{l+0.094f,y-0.026f,z},{l,y-0.026f,z},light,
                     uint8_t(62+44*std::sin(seconds*0.9f+i*35.f+j*17.f)));
            }
        }
        for (int i = 0; i < 4; ++i)
        {
            const float dir = i%2 ? 1.f : -1.f;
            const float x = dir*(std::fmod(seconds*(1.f+0.19f*i)+i*5+layer*3,20.f)-10.f);
            const float y = 0.33f+i*0.35f;
            for (int j = 0; j < 6; ++j)
            {
                const float a = x-dir*j*0.087f, b = a-dir*0.087f;
                quad({a,y,z},{b,y,z},{b,y+0.014f,z},{a,y+0.014f,z},i%2 ? cyan : pink,uint8_t(180-j*32));
            }
        }
    }
}

void Scene::backdrop(const Game& game)
{
    // A stationary horizon lets the player turn without moving the stage.
    const bool playing = game.page == Page::Playing;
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
    if (playing) walls(std::max(0.f,game.time));
    else skyline(game.menuTime);
}

static unsigned chartColor(bool full) { return full ? pink : cyan; }
static const char* chartControls(bool full) { return full ? "Buttons + two lasers" : "Buttons only"; }

static unsigned menuHighlight(const Game& game)
{
    // Keep the selected row light enough for dark text even on the first
    // frame. Keep each chart's tint after the initial focus animation.
    const bool chart = game.page == Page::Songs && game.selected < 2;
    const bool pressed = game.activationFeedback > 0;
    const float t = pressed ? game.activationFeedback : game.focusFeedback;
    if (!chart && t == 0) return ice;
    const float ease = t*t*(3-2*t);
    const float amount = chart ? 0.20f + 0.28f*ease : ease*(pressed ? 0.65f : 0.48f);
    const bool full = game.selected == 1;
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
        for (int i = -8; i < 8; ++i)
        {
            const float a = i*0.005f, b = (i+1)*0.005f;
            const float l = 25*a*a-0.024f, r = 25*b*b-0.024f;
            quad(p(a,l),p(b,r),p(b,r+0.011f),p(a,l+0.011f),color);
        }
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

// Lay out menu text by glyph advances, not the number of padding spaces.
void Scene::menuText(float x, float y, float size, std::string_view line, unsigned color,
                     float width, float align)
{
    const int face = fontOffset(size);
    float units = 0;
    for (unsigned char c : line)
        if (c >= 32 && c < 128) units += advance[face+c-32]+2;
    if (!units) return;
    size = std::min(size,49*width/units);
    drawRun(*this,x-align*units*(size/49),y,size,line,color,PanelZ,face);
}

void Scene::rounded(float x, float y, float w, float h, float r, unsigned color)
{
    const float dx = w/2-r, dy = h/2-r;
    rect(x,y,w,2*dy,color);
    for (float side : {-1.f,1.f})
    {
        Point a{x-w/2,y+side*dy,PanelZ}, b{x+w/2,a.y,PanelZ};
        for (int i = 1; i <= 8; ++i)
        {
            const float angle = i*0.19634954f;
            const float extent = dx+r*std::cos(angle), edge = y+side*(dy+r*std::sin(angle));
            Point c{x+extent,edge,PanelZ}, d{x-extent,edge,PanelZ};
            quad(a,b,c,d,color);
            a = d;
            b = c;
        }
    }
}

// Opposite clipped corners leave the middle band at the full hit width.
void Scene::plate(float x, float y, float w, float h, float cut, unsigned color)
{
    const float l = x-w/2, r = x+w/2, t = y+h/2, b = y-h/2;
    rect(x,y,w,h-2*cut,color);
    quad({l,t,PanelZ},{r-cut,t,PanelZ},{r,t-cut,PanelZ},{l,t-cut,PanelZ},color);
    quad({l,b+cut,PanelZ},{r,b+cut,PanelZ},{r,b,PanelZ},{l+cut,b,PanelZ},color);
}

// Shared brushed edge and recessed face for the cabinet panels.
void Scene::bezel(float x, float y, float w, float h, float cut, unsigned fill, unsigned trim)
{
    plate(x,y,w+0.027f,h+0.027f,cut+0.008f,ink);
    plate(x,y,w+0.017f,h+0.017f,cut+0.005f,trim);
    plate(x,y,w+0.007f,h+0.007f,cut+0.002f,ink);
    const size_t start = vertices.size();
    plate(x,y,w,h,cut,fill);
    // Shade the dark faces. Preserve the tint on highlighted white rows.
    const bool shade = (fill >> 16) < 128;
    for (size_t i = start; shade && i < vertices.size(); ++i)
    {
        auto& v = vertices[i];
        const float t = (v.position.y-y)/h+0.5f;
        const float k = 0.81f + 0.24f*t;
        v.r = std::min(255.f,v.r*k+10*t);
        v.g = std::min(255.f,v.g*k+19*t);
        v.b = std::min(255.f,v.b*k+27*t);
    }
    const float l = x-w/2, r = x+w/2;
    rect(l+w*0.16f,y+h/2+0.006f,w*0.32f,0.007f,ice);
    rect(r-w*0.09f,y-h/2-0.006f,w*0.18f,0.007f,trim);
}

void Scene::vents(float x, float y, int count, unsigned color)
{
    for (int i = 0; i < count; ++i, x += 0.027f)
        quad({x,y-0.014f,PanelZ},{x+0.015f,y-0.014f,PanelZ},
             {x+0.034f,y+0.014f,PanelZ},{x+0.019f,y+0.014f,PanelZ},color);
}

// A miniature version of the sunset stage for Afterglow.
void Scene::cover(float cx, float cy, float width)
{
    const auto first = vertices.size();
    constexpr float x = -0.595f, y = 0.36f;
    auto p = [](float u, float v) -> Point { return {x+u,y+v,PanelZ}; };
    rounded(x,y,0.412f,0.412f,0.023f,0x462969);
    for (int i = 0; i < 40; ++i)
    {
        float v = (i-19.5f)*0.006f;
        float w = 2*std::sqrt(0.12f*0.12f-v*v);
        rect(x,y+0.04f+v,w,i < 19 ? 0.004f : 0.0061f,0xff458e + i*0x300);
    }
    for (int i = 0; i < 20; ++i)
    {
        const float left = -0.2f+0.02f*i;
        const float top = -0.056f+std::abs(left)*0.47f+0.035f*std::sin(i*4.3f);
        quad(p(left,-0.08f),p(left,top),p(left+0.02f,top),p(left+0.02f,-0.08f),ink);
        if (i%3) rect(x+left+0.01f,y+top-0.01f,0.009f,0.003f,i%2 ? cyan : pink);
    }
    rect(x,y-0.131f,0.4f,0.11f,ink);
    for (int i = 1; i < 6; ++i) rect(x,y-0.075f-i*i*0.004f,0.4f,0.002f,0x673a9c);
    for (float side : {-1.f,1.f})
    {
        const unsigned color = side < 0 ? cyan : pink;
        quad(p(0,-0.074f),p(0.01f*side,-0.074f),p(0.14f*side,-0.197f),p(0.105f*side,-0.197f),color);
        quad(p(0.04f*side,-0.074f),p(0.044f*side,-0.074f),p(0.20f*side,-0.153f),p(0.20f*side,-0.145f),color);
    }
    for (size_t i = first; i < vertices.size(); ++i)
    {
        auto& p = vertices[i].position;
        p.x = cx + (p.x-x)*width/0.412f;
        p.y = cy + (p.y-y)*width/0.412f;
    }
}

static float arrival(const Game& game)
{
    const float t = std::clamp((game.menuTime-game.pageEntered)/0.24f,0.f,1.f);
    return 1-(1-t)*(1-t)*(1-t);
}

// A light, upright title set into a folded silver header.
void Scene::marquee(float x, float y, float width, std::string_view label)
{
    const float w = width/2;
    auto p = [&](float dx, float dy) -> Point { return {x+dx,y+dy,PanelZ}; };
    quad(p(-w,0.073f),p(w,0.073f),p(w-0.078f,-0.078f),p(-w+0.078f,-0.078f),ink);
    quad(p(-w,0.073f),p(w,0.073f),p(w-0.078f,-0.066f),p(-w+0.078f,-0.066f),0xdce7f2);
    quad(p(-w+0.038f,0.008f),p(w-0.038f,0.008f),p(w-0.078f,-0.066f),p(-w+0.078f,-0.066f),0xacbbd0);
    rect(x,y+0.073f,width,0.008f,ice);
    rect(x,y-0.066f,width-0.15f,0.006f,cyan);
    float units = 0;
    for (char c : label) units += advance[c-32]+2;
    const float scale = std::min(0.069f/49,(width-0.17f)/units);
    drawRun(*this,x-units*scale/2,y,49*scale,label,ink,PanelZ,0);
}

void Scene::results(const Game& game)
{
    const auto& score = game.score;
    const float reveal = arrival(game);
    const float age = game.menuTime-game.pageEntered;
    const unsigned accent = score.clear ? gold : pink;
    const float jacket = -0.565f;
    // Keep the grade separate from the gauge. A high grade can still fail.
    bezel(jacket,0,0.68f,1.19f,0.056f,ink,accent);
    cover(jacket,0.264f,0.54f);
    plate(jacket,0.014f,0.626f,0.113f,0.037f,ice);
    menuText(jacket,0.014f,0.056f,"Afterglow",ink,0.54f);
    menuText(jacket,-0.108f,0.045f,Chart::name(game.full),chartColor(game.full),0.59f);

    const float cy = -0.36f;
    const float radius = 0.173f*(0.60f+0.40f*reveal);
    auto point = [&](float angle, float r) -> Point {
        return {jacket+radius*r*std::cos(angle),cy+radius*r*std::sin(angle),PanelZ};
    };
    for (int i = 0; i < 20; ++i)
    {
        float a = i*0.314159f+age*0.18f;
        quad(point(a,0.86f),point(a+0.12f,0.86f),point(a+0.05f,1.28f),point(a+0.025f,1.28f),accent,105);
    }
    for (float side : {-1.f,1.f})
        for (int i = 0; i < 3; ++i)
        {
            float y = cy+0.024f-i*0.042f;
            float outer = jacket+side*(0.33f-i*0.034f);
            quad({jacket,y,PanelZ},{outer,y+0.108f,PanelZ},{outer-side*0.026f,y+0.056f,PanelZ},
                 {jacket,y-0.04f,PanelZ},i == 1 ? ice : accent);
        }
    for (int i = 0; i < 8; ++i)
    {
        const float a = (i+0.5f)*0.785398f, b = a+0.785398f;
        quad(point(a,1.09f),point(b,1.09f),point(b,0.94f),point(a,0.94f),i%2 ? ice : accent);
        quad(point(a,0.94f),point(b,0.94f),point(b,0),point(a,0),ink);
    }
    ring({jacket,cy,PanelZ},radius*0.83f,0.006f,accent,180);
    const float w = score.grade.size() > 1 ? 0.335f : 0.26f;
    if (score.grade.size() > 1) plate(jacket,cy,0.394f,0.153f,0.032f,ink);
    menuText(jacket,cy-0.015f,0.189f,score.grade,0x030616,w);
    menuText(jacket,cy-0.007f,0.189f,score.grade,accent,w);
    menuText(jacket,cy+0.004f,0.189f,score.grade,ice,w);

    const float x = game.rowX(), width = game.rowWidth();
    bezel(x,0.271f,width,0.672f,0.063f,ink,muted);
    marquee(x,0.553f,0.93f,score.clear ? "TRACK CLEAR" : "TRACK FAILED");
    menuText(x,0.407f,0.033f,"S C O R E",accent);
    std::string points = std::to_string(score.points);
    if (points.size() < 8) points.insert(0,8-points.size(),'0');
    menuText(x,0.285f,0.118f,points,ice,0.936f);
    menuText(x-0.45f,0.16f,0.034f,"MAX CHAIN   "+std::to_string(score.maxCombo),cyan,0.485f,0);
    menuText(x+0.45f,0.16f,0.034f,"RATE   "+std::to_string(int(score.gauge*100))+"%",ice,0.37f,1);
    rect(x,0.099f,0.91f,0.018f,panel);
    const float fill = 0.91f*std::clamp(score.gauge,0.f,1.f)*reveal;
    rect(x-0.455f+fill/2,0.099f,fill,0.018f,accent);
    rect(x+0.182f,0.099f,0.007f,0.033f,ice);
    const int counts[] = {score.perfect,score.good,score.miss};
    constexpr const char* labels[] = {"CRITICAL","NEAR","ERROR"};
    constexpr unsigned colors[] = {gold,cyan,pink};
    for (int i = 0; i < 3; ++i)
    {
        float col = x+(i-1)*0.327f;
        plate(col,0.017f,0.314f,0.095f,0.019f,panel);
        menuText(col-0.14f,0.017f,0.031f,labels[i],colors[i],0.158f,0);
        menuText(col+0.132f,0.017f,0.035f,std::to_string(counts[i]),ice,0.086f,1);
    }
}

void Scene::songMenu(const Game& game)
{
    const size_t first = vertices.size();
    const float open = arrival(game);
    const unsigned tint = game.selected == 2 ? muted : chartColor(game.selected == 1);
    const float jacket = -0.56f-0.036f*(1-open);
    bezel(jacket,0.041f,0.698f,1.03f,0.062f,ink,tint);
    plate(jacket,0.209f,0.59f,0.59f,0.02f,muted);
    cover(jacket,0.209f,0.568f);
    rect(jacket,-0.09f,0.56f*open,0.007f,tint);
    menuText(jacket,-0.18f,0.078f,"Afterglow",ice,0.58f);
    menuText(jacket,-0.31f,0.037f,"120 BPM",muted);
    if (game.selected < 2 && game.settings.best[game.selected] > 0)
    {
        const bool full = game.selected == 1;
        menuText(jacket,-0.396f,0.037f,std::string(Chart::name(full)) + " best    " +
                 std::to_string(game.settings.best[full]),tint,0.59f);
    }

    const float x = game.rowX(), w = game.rowWidth(), l = x-w/2, r = x+w/2;
    marquee(x-0.127f,0.466f,0.79f,"CHART SELECT");
    for (int i = 0; i < 14; ++i)
    {
        const float h = 0.024f+0.052f*std::abs(std::sin(game.menuTime*5+i*0.74f));
        rect(r-0.024f-0.015f*i,0.428f+h/2,0.010f,h,i < 7 ? pink : cyan);
    }
    const auto choices = game.choices();
    for (int i = 0; i < 3; ++i)
    {
        const bool focus = game.selected == i, full = i == 1;
        const float y = game.rowY(i), h = 2*game.rowHalfHeight(i);
        const unsigned accent = i == 2 ? muted : chartColor(full);
        if (focus) plate(x,y,w+0.035f,h+0.035f,0.05f,accent);
        bezel(x,y,w,h,0.038f,focus ? menuHighlight(game) : ink,focus ? ice : 0x557697);
        vents(r-0.193f,y-h/2+0.008f,5,accent);
        rect(l+0.036f,y,0.012f,h-0.056f,accent);
        if (i == 2)
        {
            menuText(x,y,0.042f,choices[i],focus ? ink : muted);
            continue;
        }
        menuText(l+0.079f,y+0.038f,0.061f,choices[i],focus ? ink : ice,0.62f,0);
        menuText(l+0.079f,y-0.046f,0.035f,chartControls(full),focus ? panel : muted,0.64f,0);
        plate(r-0.157f,y,0.245f,0.092f,0.023f,focus ? ink : panel);
        menuText(r-0.157f,y,0.037f,std::to_string(std::lround(game.chart.length(full)))+" sec",accent,0.21f);
    }

    // Fade in the chart list without moving targets or dimming the pointer.
    if (open < 1)
        for (size_t i = first; i < vertices.size(); ++i)
            vertices[i].a = uint8_t(vertices[i].a*(0.45f+0.55f*open));
}

// The filled tile indicates the current mode. The outline follows focus.
void Scene::modePicker(const Game& game, int row)
{
    const float y = game.rowY(row), h = game.rowHalfHeight(row);
    const bool focus = game.selected == row;
    const int hover = focus && game.ray && game.input.pointing &&
        std::abs(game.input.cursor.y-y) <= h ? game.pointedMode() : -1;
    for (int i = 0; i < ModeCount; ++i)
    {
        const float x = Game::modeX(i);
        const bool active = game.settings.mode == Mode(i);
        if (i == hover || (focus && hover < 0 && active))
            plate(x,y,Game::TileWidth+0.008f,2*h+0.012f,0.027f,ice);
        plate(x,y,Game::TileWidth-0.004f,2*h,0.024f,active ? 0x4450b5 : panel);
        if (active) rect(x,y-h,0.2f,0.007f,cyan);
        modeIcon(Mode(i),x-0.093f,y,active ? ice : muted);
        menuText(x+0.041f,y,0.036f,ModeNames[i],ice,0.18f);
    }
}

void Scene::readyMenu(const Game& game)
{
    const auto choices = game.choices();
    const bool ready = game.ready();
    bezel(0,0.36f,1.72f,0.53f,0.06f,ink,muted);
    vents(0.55f,0.62f,7,ice);
    rect(-0.02f,0.625f,1.62f*arrival(game),0.006f,chartColor(game.full));
    cover(-0.595f,0.36f,0.355f+0.057f*arrival(game));
    menuText(-0.317f,0.51f,0.083f,"Afterglow",ice,0.77f,0);
    menuText(0.79f,0.505f,0.033f,"120 BPM",muted,0.28f,1);
    menuText(-0.317f,0.382f,0.042f,Chart::name(game.full),chartColor(game.full),0.31f,0);
    menuText(0.01f,0.382f,0.032f,chartControls(game.full),muted,0.53f,0);
    menuText(0.79f,0.382f,0.033f,std::to_string(std::lround(game.chart.length(game.full)))+" sec",ice,0.2f,1);

    // Primary action and the two smaller footer targets share focus behavior.
    for (int row : {0,2,3})
    {
        const bool primary = row == 0, focus = game.selected == row && game.enabled(row);
        float x = game.rowX(row), y = game.rowY(row), w = game.rowWidth(row), h = 2*game.rowHalfHeight(row);
        const unsigned fill = focus ? (primary ? cyan : menuHighlight(game)) : primary && ready ? 0x175379 : panel;
        const unsigned color = focus ? ink : game.enabled(row) ? ice : muted;
        bezel(x,y,w,h,0.036f,fill,focus ? ice : muted);
        if (primary)
        {
            const float l = x-0.117f;
            quad({l,y+0.031f,PanelZ},{l+0.045f,y,PanelZ},{l,y-0.031f,PanelZ},{l,y,PanelZ},color);
        }
        menuText(x+(primary ? 0.035f : 0),y,primary ? 0.052f : 0.037f,choices[row],color,w-0.055f);
    }

    bezel(0,-0.18f,1.72f,0.48f,0.056f,ink,muted);
    ring({-0.754f,-0.014f,PanelZ},0.037f,0.004f,muted,255);
    text(-0.754f,-0.014f,0.032f,"X",ice);
    menuText(-0.68f,-0.014f,0.036f,game.full ? "Laser mode" : "Laser preview",ice,0.61f,0);
    menuText(0.345f,Game::SpeedY,0.032f,"Note speed",muted,0.38f,1);
    menuText(Game::SpeedX,Game::SpeedY,0.033f,std::to_string(game.settings.speed)+"%",ice,0.18f);
    for (int direction : {-1,1})
    {
        const float x = Game::SpeedX+direction*Game::SpeedStep;
        const bool hover = game.pointedSpeed() == direction;
        rounded(x,Game::SpeedY,0.102f,0.094f,0.026f,hover ? cyan : panel);
        text(x,Game::SpeedY,0.038f,direction < 0 ? "<" : ">",hover ? ink : ice);
    }
    modePicker(game,1);

    // Keep the live preview in panel space. A close hand must never cover a button.
    for (int hand = 0; hand < 2; ++hand)
    {
        const float x = hand ? 0.64f : -0.64f;
        const unsigned color = game.handReady(hand) ? handColor[hand] : muted;
        auto marker = [&](float t) -> Point {
            return {x+t*0.136f,-0.33f+(game.settings.mode == Mode::Arc ? t*t*0.064f : 0),PanelZ};
        };
        for (int i = -12; i < 12; ++i)
        {
            Point a = marker(i/12.f), b = marker((i+1)/12.f);
            quad(a,b,{b.x,b.y+0.007f,PanelZ},{a.x,a.y+0.007f,PanelZ},color,130);
        }
        const Point p = marker(std::clamp(game.dial[hand],-1.f,1.f));
        ring(p,0.034f,0.034f,ink,255);
        ring(p,0.033f,0.008f,color,255);
        const float angle = game.dial[hand]*1.45f;
        ring({p.x+0.018f*std::sin(angle),p.y+0.018f*std::cos(angle),PanelZ},0.006f,0.006f,ice,255);
    }
    if (game.centerFeedback > 0) centerNotice(game,-0.312f);
    else if (!ready) menuText(0,-0.311f,0.035f,"Bring both controllers into view",gold,0.88f);
    else
    {
        constexpr const char* tips[] = {"Roll your wrists to steer", "Roll with the laser",
            "Trace the ribbons in the air", "Aim at the strike line", "Turn like tabletop knobs"};
        menuText(0,-0.311f,0.033f,tips[int(game.settings.mode)],ice,0.87f);
    }
    rounded(-0.105f,game.rowY(3),0.74f,0.11f,0.035f,ink);
    menuText(-0.105f,game.rowY(3),0.030f,"Click either stick to center",muted,0.70f);
}

void Scene::menu(const Game& game)
{
    const auto page = game.page;
    if (page == Page::Ready || page == Page::Songs)
    {
        if (page == Page::Ready) readyMenu(game);
        else songMenu(game);
        pointer(game.input);
        return;
    }
    if (page != Page::Home && page != Page::Results)
    {
        quad({-0.93f,0.70f,PanelZ},{0.93f,0.70f,PanelZ},{0.93f,-0.70f,PanelZ},
             {-0.93f,-0.70f,PanelZ},ink,229);
        rect(-0.46f,0.70f,0.94f,0.006f,cyan);
        rect(0.47f,0.70f,0.92f,0.006f,pink);
    }
    if (page == Page::Rehearsal)
    {
        menuText(0,0.575f,0.060f,"Laser rehearsal",ice);
        menuText(0,0.46f,0.038f,std::string(game.settings.modeName()) + "    /    No score",gold);
        menuText(0,0.365f,0.035f,game.settings.modeTip(),ice);
        menuText(0,0.27f,0.033f,"A   Repeat     /     X   Mode     /     B   Back",muted);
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
    const char* headings[] = {"", "Afterglow", "TUTORIAL", "SETTINGS", "Get ready",
                              "", "PAUSED", "Results", "", "", "AUDIO TIMING", "", "MENU COMFORT"};
    if (page != Page::Home && page != Page::Results)
        marquee(0,0.552f,1.02f,headings[int(page)]);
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
        bezel(-0.42f,0.075f,0.825f,0.226f,0.05f,ink,ice);
        vents(-0.782f,0.19f,5,cyan);
        vents(-0.216f,-0.038f,5,pink);
        menuText(-0.43f,0.075f,0.134f,"USC VR",ice,0.71f);
        break;
    }
    case Page::Help:
    {
        const auto& guide = game.guide;
        const unsigned target = guide.target();
        constexpr const char* names[] = {"Taps", "Holds", "Chords", "Lasers"};
        constexpr const char* prompts[] = {"Tap the outlined lane, then release.",
                                           "Hold the outlined lane until the bar fills.",
                                           "Press both outlined lanes together."};
        for (int i = 0; i <= ButtonGuide::Count; ++i)
        {
            const float x = (i-1.5f)*0.396f;
            const bool active = i == (game.laserLesson() ? ButtonGuide::Count : guide.exercise);
            plate(x,0.39f,0.38f,0.089f,0.021f,active ? ice : panel);
            menuText(x,0.39f,0.042f,names[i],active ? ink : muted,0.35f);
        }
        if (game.laserLesson())
        {
            const auto& mode = game.trackingSettings();
            modeIcon(mode.mode,-0.40f,0.25f,cyan);
            menuText(-0.32f,0.25f,0.059f,mode.modeName(),ice,0.47f,0);
            menuText(0.24f,0.25f,0.036f,std::to_string(int(mode.mode)+1)+" / "+std::to_string(ModeCount),cyan);
            const int phase = game.rehearsalTime < 5*Beat ? 0 : game.rehearsalTime < 9*Beat ? 1 : 2;
            static constexpr const char* captions[ModeCount][3] = {
                {"Roll your left wrist to follow the cyan ring.", "Roll your right wrist, then return to neutral.", "Match both rings. Level wrists bring the dots home."},
                {"Roll left as the cyan ring moves out.", "Roll right, then reverse with the pink ring.", "Change direction with each turn. Use short rolls."},
                {"Lift your left hand out along the curve.", "Trace the pink arc with your right hand.", "Sweep both hands across the arcs. Swipe the sharp turns."},
                {"Aim your left controller at the cyan ring on the line.", "Aim your right controller at the pink ring.", "Keep both dots inside the rings as they cross."},
                {"Turn your left hand like a knob on a table.", "Turn clockwise to move the pink dot right.", "Turn both knobs back and forth with the rings."}
            };
            plate(0,0.125f,1.77f,0.115f,0.023f,ink);
            if (game.centerFeedback > 0) centerNotice(game,0.125f);
            else menuText(0,0.125f,0.042f,!game.ready() ? "Bring both controllers into view" :
                          game.waitingForRelease() ? "Release the buttons to begin" :
                          captions[int(mode.mode)][phase],ice,1.68f);
            rehearsal(game);
            menuText(0,0.016f,0.031f,"Stick left / right    Change lesson        Up    Repeat        B    Exit",muted);
            return;
        }
        const char* prompt = !game.input.tracked[0] || !game.input.tracked[1] ? "Bring both controllers into view" :
                             game.waitingForRelease() ? "Release the buttons to begin" :
                             !target && guide.exercise == ButtonGuide::Chords ? "Flick right to try the lasers." :
                             !target ? "Flick right for the next exercise." :
                             guide.matched ? "Release the buttons." : prompts[guide.exercise];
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
        menuText(0,-0.472f,0.034f,"Stick left / right    Change lesson        Up    Repeat",ice);
        menuText(0,-0.60f,0.036f,"Stick down   Practice     /     B   Back",cyan);
        return;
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
        results(game);
        break;
    default: break;
    }
    if (page == Page::Paused && game.handReady(0))
        menuText(0,-0.50f,0.032f,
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
            modePicker(game,i);
            continue;
        }
        const unsigned foreground = !enabled ? muted : focus ? ink : ice;
        if (page == Page::Home || page == Page::Results)
        {
            bezel(x,y,2*w,2*h,0.034f,focus ? menuHighlight(game) : ink,focus ? cyan : 0x587694);
            if (focus) vents(x+w-0.125f,y-h+0.004f,4,cyan);
            const float width = (2*w-0.06f)*arrival(game);
            rect(x-w+width/2,y+h,width,0.005f,focus ? cyan : 0x385078);
        }
        else rect(x,y,2*w,2*h,focus ? menuHighlight(game) : panel);
        if (focus)
        {
            // A solid chevron leaves the label stationary and clear of the pointer margin.
            const float a = x-w+0.027f;
            quad({a,y+0.032f,PanelZ},{a+0.018f,y+0.032f,PanelZ},
                 {a+0.046f,y,PanelZ},{a+0.028f,y,PanelZ},ink);
            quad({a+0.028f,y,PanelZ},{a+0.046f,y,PanelZ},
                 {a+0.018f,y-0.032f,PanelZ},{a,y-0.032f,PanelZ},ink);
        }
        // Game::choices separates values with padding, optionally around a slash.
        const std::string_view row(label);
        const auto split = row.find("  ");
        const auto value = row.find_first_not_of(" /",split);
        if (value == std::string_view::npos && (page == Page::Home || page == Page::Results))
        {
            std::string title(label);
            for (char& c : title) if (c >= 'a' && c <= 'z') c -= 'a'-'A';
            menuText(x,y-0.005f,0.047f,title,focus ? muted : 0x000000,2*(w-inset));
            menuText(x,y,0.047f,title,foreground,2*(w-inset));
        }
        else if (value == std::string_view::npos)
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
    if (page != Page::Paused || game.handReady(1)) pointer(game.input);
}

void Scene::pointer(const Input& input)
{
    if (!input.pointing) return;
    const auto p = input.cursor;
    ring(p,0.025f,0.007f,ink,255);
    ring(p,0.021f,0.005f,ice,255);
    rect(p.x,p.y,0.009f,0.009f,ice);
}

void Scene::rehearsal(const Game& game)
{
    const auto targets = game.rehearsalTargets();
    const bool point = game.trackingSettings().mode == Mode::Point;
    const bool arc = game.trackingSettings().mode == Mode::Arc;
    if (point)
    {
        // Draw directly on the gameplay aim plane, not a second menu plane.
        const float y = game.trackingSettings().strikeY();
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
            target = {LaneRadius*t,game.trackingSettings().strikeY(),StrikeZ};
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
        // Demonstrate wrist roll head-on and tabletop rotation from above.
        if (game.laserLesson() && !arc && !point)
        {
            const float aspect = game.trackingSettings().mode == Mode::Knob ? 0.48f : 1.f;
            const float angle = t*1.5f;
            const Point pivot{x,-0.19f,PanelZ};
            ring(pivot,0.069f,0.006f,color,190,aspect);
            ring({x+0.051f*std::sin(angle),pivot.y+0.051f*aspect*std::cos(angle),PanelZ},
                 0.014f,0.014f,ice,255);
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
    const auto& score = game.score;
    bezel(-0.836f,0.542f,0.758f,0.236f,0.040f,ink,muted);
    vents(-0.685f,0.666f,6,cyan);
    cover(-1.093f,0.547f,0.182f);
    menuText(-0.965f,0.592f,0.052f,"Afterglow",ice,0.425f,0);
    menuText(-0.965f,0.507f,0.032f,"120 BPM    /    "+std::to_string(game.settings.speed)+"%",cyan,0.45f,0);
    const float progress = std::clamp(game.time/game.chart.length(game.full),0.f,1.f);
    rect(-0.74f,0.45f,0.45f,0.009f,panel);
    if (progress > 0) rect(-0.965f+progress*0.225f,0.45f,0.45f*progress,0.009f,cyan);

    bezel(0.875f,0.546f,0.68f,0.204f,0.051f,ink,ice);
    vents(0.974f,0.438f,7,pink);
    plate(0.666f,0.642f,0.27f,0.065f,0.02f,ice);
    text(0.666f,0.642f,0.031f,"SCORE",ink);
    rect(0.986f,0.644f,0.35f,0.008f,pink);

    // Fixed positions prevent horizontal jumps at powers of ten.
    int points = score.points;
    char digits[8];
    for (int i = 7; i >= 0; --i) { digits[i] = char('0'+points%10); points /= 10; }
    bool leading = true;
    for (int i = 0; i < 8; ++i)
    {
        leading = leading && digits[i] == '0' && i != 7;
        const float size = i < 4 ? 0.078f : 0.058f;
        const float x = i < 4 ? 0.605f+i*0.081f : 0.94f+(i-4)*0.063f;
        const float half = (advance[fontOffset(size)+digits[i]-32]+2)*size/98;
        drawRun(*this,x-half,i < 4 ? 0.527f : 0.516f,size,{digits+i,1},leading ? muted : ice,PanelZ,fontOffset(size));
    }

    const float x = game.settings.mode == Mode::Arc ? 1.14f : 0.851f;
    constexpr float base = -0.25f, height = 0.49f;
    const float gauge = std::clamp(score.gauge,0.f,1.f);
    const unsigned accent = score.clear ? pink : cyan;
    bezel(x,0.326f,0.227f,0.123f,0.028f,ink,muted);
    text(x,0.358f,0.029f,"RATE",ice);
    text(x,0.304f,0.043f,std::to_string(int(gauge*100))+"%",accent);
    plate(x,-0.005f,0.091f,height+0.05f,0.023f,ice);
    rect(x,-0.005f,0.076f,height+0.016f,ink);
    for (int i = 0; i < 20; ++i)
    {
        const float bottom = base+height*i/20;
        const float cell = height/20-0.004f;
        const float fill = cell*std::clamp(gauge*20-i,0.f,1.f);
        rect(x,bottom+cell/2,0.056f,cell,panel);
        if (fill > 0) rect(x,bottom+fill/2,0.056f,fill,i < 14 ? cyan : pink);
    }
    rect(x,base+height*0.7f,0.127f,0.009f,ice);
    if (counting) countIn(game);
    if (game.centerFeedback > 0) centerNotice(game,0.756f);
}

void Scene::chain(const Game& game, const TrackLayout& layout)
{
    // Anchor feedback to the deck in both eyes and let approaching notes occlude it.
    const auto& score = game.score;
    const auto at = layout.deck(0,game.ahead()*0.30f);
    const float scale = at.z/PanelZ;
    const float age = game.time-score.lastTime;
    const float pulse = std::clamp(1-age/0.13f,0.f,1.f);
    const size_t first = vertices.size();
    text(0,at.y+0.064f*scale,0.027f*scale,"CHAIN",ice,at.z);
    text(0,at.y,scale*(0.061f+0.009f*pulse),std::to_string(score.combo),ice,at.z);
    if (score.last != Rating::None && age < 0.32f)
    {
        constexpr const char* labels[] = {"","CRITICAL","NEAR","ERROR"};
        constexpr unsigned colors[] = {ice,gold,cyan,pink};
        const auto hit = layout.deck(0,game.ahead()*0.065f);
        text(0,hit.y,0.036f*hit.z/PanelZ,labels[int(score.last)],colors[int(score.last)],hit.z);
    }

    // Outline the glyphs where flat laser ribbons can pass behind them.
    if (game.full && game.settings.mode != Mode::Arc)
    {
        const size_t end = vertices.size();
        for (float dy : {-0.003f,0.003f})
            for (float dx : {-0.003f,0.003f})
                for (size_t i = first; i < end; ++i)
                {
                    auto v = vertices[i];
                    v.position.x += dx*v.position.z/PanelZ;
                    v.position.y += dy*v.position.z/PanelZ;
                    v.r = v.g = v.b = 0;
                    vertices.push_back(v);
                }
        std::rotate(vertices.begin()+first,vertices.begin()+end,vertices.end());
    }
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
    // Draw the deck over the outer panels and the notes over the chain.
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
    if (game.full && !arc) trails(game,layout);
    if (!counting) chain(game,layout);
    if (game.full && arc) trails(game,layout);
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
        const bool active = game.onPath[h];
        const unsigned color = handColor[h];
        auto hand = game.input.hands[h];
        if (game.settings.mode == Mode::Point && game.full)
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
        }
        else hand.y += 0.06f;
        // Keep the indicators distinct even with both hands against the headset.
        Point p = rotate(inverse(facing),{hand.x-head.x,hand.y-head.y,hand.z-head.z});
        float close = game.input.positioned[h] ? std::clamp((p.z+0.38f)/0.14f,0.f,1.f) : 1.f;
        close = close*close*(3-2*close);
        p.x += ((h ? 0.235f : -0.235f)-p.x)*close;
        p.y += (-0.113f-p.y)*close;
        p.z += (-0.53f-p.z)*close;
        const float hitGlow = std::max(0.f,1-(game.time-game.hitTime[h])/0.23f);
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
    if (game.page == Page::Playing) hands(game,head,facing);
}
}

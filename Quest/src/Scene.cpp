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

// Interpolate opacity across the strip in the existing single draw call.
void Scene::fadeQuad(Point a, Point b, Point c, Point d, unsigned color, int start, int end)
{
    quad(a,b,c,d,color,uint8_t(start));
    auto* v = vertices.data()+vertices.size()-6;
    v[2].a = v[4].a = v[5].a = uint8_t(end);
}

// Non-text UVs stay negative so glyphs and materials share the vertex stream.
void Scene::surface(size_t start, float x, float y, float width, float height, Finish finish)
{
    for (size_t i = start; i < vertices.size(); ++i)
    {
        auto& v = vertices[i];
        v.u = -2+2*(v.position.x-x)/width;
        v.v = 2*(v.position.y-y)/height;
        v.finish = finish;
    }
}

void Scene::halo(Point c, float rx, float ry, unsigned color, int opacity)
{
    if (opacity <= 0) return;
    quad({c.x-rx,c.y+ry,c.z},{c.x+rx,c.y+ry,c.z},{c.x+rx,c.y-ry,c.z},{c.x-rx,c.y-ry,c.z},
         color,uint8_t(opacity));
    surface(vertices.size()-6,c.x,c.y,2*rx,2*ry,Finish::Halo);
}

void Scene::chamber(float seconds)
{
    // Receding octagonal ribs. Reflections travel along the stationary structure.
    for (int layer = 6; layer >= 0; --layer)
    {
        const float z = -3.6f-layer*1.15f;
        const float radius = 2.42f+layer*0.11f;
        for (int i = 0; i < 8; ++i)
        {
            auto p = [&](float u, float r, float depth = 0.f) -> Point {
                const float a = (i+0.5f)*0.785398f;
                const float x = std::cos(a), y = std::sin(a);
                return {r*(x+u*(0.707107f*(x-y)-x)),r*(y+u*(0.707107f*(x+y)-y)),z+depth};
            };
            const unsigned accent = i%4 < 2 ? 0x479de5 : 0x886ff9;
            const float light = 0.5f+0.5f*std::cos(seconds*2.2f+layer*0.86f+i*0.78f);
            fadeQuad(p(0,radius),p(1,radius),p(1,radius+0.11f,-1.15f),p(0,radius+0.11f,-1.15f),
                     0x294667,165,18);
            quad(p(0,radius),p(1,radius),p(0.92f,radius-0.19f),p(0.08f,radius-0.19f),0x101a30);
            quad(p(0.08f,radius-0.19f),p(0.92f,radius-0.19f),p(0.86f,radius-0.24f),p(0.14f,radius-0.24f),0x28405e);
            fadeQuad(p(0.18f,radius-0.24f),p(0.82f,radius-0.24f),p(0.75f,radius-0.40f),p(0.25f,radius-0.40f),
                     accent,int(60*light),0);
            quad(p(0.18f,radius-0.24f),p(0.82f,radius-0.24f),p(0.80f,radius-0.26f),p(0.20f,radius-0.26f),
                 accent,uint8_t(62+171*light));
        }
    }
}

void Scene::backdrop(const Game& game)
{
    fadeQuad({-16,0,-12},{16,0,-12},{16,10,-12},{-16,10,-12},0x2663a0,132,0);
    fadeQuad({-16,0,-12},{16,0,-12},{16,-10,-12},{-16,-10,-12},0x2663a0,132,0);
    if (game.page == Page::Playing) walls(std::max(0.f,game.time));
    else
    {
        halo({0,0,-11},14,10,0x5236ac,175);
        chamber(game.menuTime);
    }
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
    surface(start,x,y,w,h,shade ? Finish::Alloy : Finish::Enamel);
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

// Elise: a cut-glass rose over a keyboard. The same geometry scales down
// to the tiny HUD and chart-list jackets without an extra texture.
void Scene::cover(float x, float y, float width)
{
    auto p = [&](float u,float v) -> Point { return {x+u*width,y+v*width,PanelZ}; };
    rect(x,y,width,width,0x170c2b);
    fadeQuad(p(-0.5f,0.5f),p(0.5f,0.5f),p(0.5f,-0.5f),p(-0.5f,-0.5f),0x972046,255,0);
    halo(p(-0.05f,0.055f),width*0.45f,width*0.44f,0xff412e,210);
    for (int i = 0; i < 16; ++i)
    {
        float a = i*0.0625f-0.5f, b = a+0.058f;
        float h = -0.34f+0.25f*a;
        quad(p(a,-0.5f),p(b,-0.5f),p(b,h+0.015f),p(a,h),i%3 ? ice : muted);
        if (i%7 != 2 && i%7 != 6 && i)
            quad(p(a-0.018f,h-0.103f),p(a+0.018f,h-0.094f),p(a+0.018f,h+0.01f),p(a-0.018f,h),ink);
    }
    ring(p(-0.054f,0.064f),width*0.386f,width*0.009f,0xffce86,255);
    auto petal = [&](float a, float r, float spread) {
        auto tip = [&](float angle, float length) {
            return p(-0.054f+length*std::cos(angle),0.064f+length*std::sin(angle));
        };
        Point base = tip(a-0.46f,r*0.34f), l = tip(a-spread,r*0.82f);
        Point t = tip(a,r), right = tip(a+spread,r*0.77f), crease = tip(a+0.1f,r*0.68f);
        quad(base,l,t,crease,0xe51b55);
        quad(base,crease,t,right,0x7e1047);
        quad(l,t,right,crease,0xff7887);
        quad(l,t,tip(a,r*0.934f),l,0xffefcb);
    };
    for (int i = 0; i < 9; ++i) petal(i*0.698132f,0.40f-0.02f*(i%3),0.49f);
    for (int i = 0; i < 6; ++i) petal(i*1.047198f+0.35f,0.24f,0.69f);
    for (int i = 0; i < 4; ++i) petal(i*1.570796f,0.124f,0.92f);
    for (int i = 0; i < 15; ++i)
    {
        float a = (i%2 ? -1 : 1)*(0.30f+0.024f*(i%7)), b = 0.44f-(i*7%15)*0.055f;
        quad(p(a,b),p(a+0.026f,b+0.029f),p(a+0.017f,b-0.016f),p(a-0.014f,b-0.042f),i%3 ? gold : ice);
    }
    halo(p(-0.17f,0.27f),width*0.28f,width*0.025f,ice,244);
    halo(p(-0.17f,0.27f),width*0.018f,width*0.16f,ice,244);
    if (width > 0.30f)
    {
        plate(x+width*0.12f,y-width*0.245f,width*0.71f,width*0.181f,width*0.062f,0x200e2a);
        menuText(x+width*0.12f,y-width*0.245f,width*0.143f,"ELISE",ice,width*0.64f);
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

static std::string points8(int value)
{
    auto digits = std::to_string(value);
    if (digits.size() < 8) digits.insert(0,8-digits.size(),'0');
    return digits;
}

static std::string difference(int delta)
{
    return (delta < 0 ? "-" : "+")+points8(std::abs(delta));
}

// Two stepped shoulders join the jacket to the lower instrument panel.
void Scene::sleeve(float x, unsigned accent)
{
    for (float side : {-1.f,1.f})
    {
        auto p = [&](float dx, float y) -> Point { return {x+side*dx,y,PanelZ}; };
        quad(p(0,0.59f),p(0.28f,0.59f),p(0.365f,0.432f),p(0,-0.33f),muted);
        quad(p(0.365f,0.432f),p(0.365f,-0.03f),p(0.24f,-0.184f),p(0.24f,0.55f),ice);
        quad(p(0,0.566f),p(0.326f,0.566f),p(0.326f,0),p(0,-0.36f),ink);
        quad(p(0.33f,0.412f),p(0.356f,0.374f),p(0.356f,0.042f),p(0.33f,0.01f),accent);
        halo(p(0.342f,0.232f),0.066f,0.31f,accent,139);
        quad(p(0.32f,-0.024f),p(0.359f,0.02f),p(0.359f,-0.47f),p(0.24f,-0.59f),muted);
        quad(p(0.32f,-0.11f),p(0.34f,-0.083f),p(0.34f,-0.37f),p(0.32f,-0.395f),accent);
    }
    cover(x,0.261f,0.57f);
    bezel(x,-0.338f,0.651f,0.508f,0.085f,ink,accent);
    plate(x,-0.057f,0.746f,0.099f,0.043f,ice);
    plate(x,-0.057f,0.718f,0.084f,0.035f,ink);
}

void Scene::results(const Game& game)
{
    const auto& score = game.score;
    const float reveal = arrival(game);
    const float age = game.menuTime-game.pageEntered;
    const unsigned accent = score.clear ? gold : pink;
    const float jacket = -0.565f;
    // Keep the grade separate from the gauge. A high grade can still fail.
    sleeve(jacket,accent);
    menuText(jacket,-0.057f,0.047f,Chart::name(game.full),chartColor(game.full),0.57f);
    vents(jacket-0.314f,-0.054f,4,accent);
    vents(jacket+0.198f,-0.054f,4,accent);
    halo({jacket,-0.35f,PanelZ},0.37f,0.29f,accent,145);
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
    const auto face = vertices.size();
    menuText(jacket,cy+0.004f,0.189f,score.grade,ice,w);
    for (size_t i = face; i < vertices.size(); ++i) vertices[i].finish = Finish::Foil;
    const float glint = 0.5f+0.5f*std::cos(4*age);
    halo({jacket+0.119f,cy+0.055f,PanelZ},0.14f,0.009f,ice,int(244*glint));
    halo({jacket+0.119f,cy+0.055f,PanelZ},0.008f,0.09f,ice,int(244*glint));

    const float x = game.rowX(), width = game.rowWidth();
    bezel(x,0.271f,width,0.672f,0.063f,ink,muted);
    marquee(x,0.553f,0.93f,score.clear ? "TRACK CLEAR" : "TRACK FAILED");
    const int delta = score.points-game.previousBest;
    const auto number = vertices.size();
    menuText(x,0.384f,0.112f,points8(score.points),ice,0.922f);
    for (size_t i = number; i < vertices.size(); ++i) vertices[i].finish = Finish::Foil;
    plate(x,0.249f,1.028f,0.09f,0.041f,muted);
    plate(x,0.249f,1.014f,0.081f,0.039f,ink);
    const unsigned change = delta > 0 ? gold : delta < 0 ? pink : muted;
    if (!game.saveFailed) menuText(x-0.458f,0.249f,0.033f,"BEST  "+points8(game.previousBest),ice,0.414f,0);
    if (game.saveFailed)
        menuText(x-0.245f,0.249f,0.035f,"SAVE FAILED",pink,0.40f);
    else if (delta > 0)
        menuText(x+0.042f,0.249f,0.030f,"NEW",change,0.13f);
    menuText(x+0.46f,0.249f,0.044f,difference(delta),change,0.334f,1);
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
    const int mix = game.scoreChart;
    const auto& history = game.scores[mix];
    const unsigned tint = chartColor(mix);
    const float jacket = -0.56f-0.036f*(1-open);
    sleeve(jacket,tint);
    menuText(jacket-0.29f,-0.057f,0.034f,"Beethoven",ice,0.351f,0);
    menuText(jacket+0.29f,-0.057f,0.033f,"120 BPM",tint,0.176f,1);
    menuText(jacket,-0.163f,0.035f,std::string(Chart::name(mix))+"   /   BEST",tint,0.54f);
    menuText(jacket,-0.269f,0.077f,points8(game.settings.best[mix]),ice,0.552f);
    if (history.empty())
    {
        menuText(jacket,-0.397f,0.034f,"Piano    V. Gao",muted);
        menuText(jacket,-0.493f,0.034f,"USC VR edit",ice);
    }
    else
    {
        plate(jacket,-0.398f,0.68f,0.104f,0.046f,ink);
        const auto& recent = history.back();
        int delta = recent.result.points-recent.previousBest;
        menuText(jacket-0.278f,-0.398f,0.032f,"LAST",muted,0.13f,0);
        menuText(jacket+0.278f,-0.398f,0.045f,difference(delta),delta < 0 ? pink : gold,0.37f,1);
        menuText(jacket,-0.508f,0.032f,"CLEAR RATE    "+std::to_string(game.clears[mix]*100/history.size())+"%",ice,0.47f);
    }

    const float x = game.rowX(), w = game.rowWidth(), l = x-w/2, r = x+w/2;
    marquee(x-0.127f,0.466f,0.79f,"CHART SELECT");
    for (int i = 0; i < 14; ++i)
    {
        const float h = 0.024f+0.052f*std::abs(std::sin(game.menuTime*5+i*0.74f));
        rect(r-0.024f-0.015f*i,0.428f+h/2,0.010f,h,i < 7 ? pink : cyan);
    }
    const auto choices = game.choices();
    for (int i = 0; i < 4; ++i)
    {
        const bool focus = game.selected == i, full = i == 1;
        const float y = game.rowY(i), h = 2*game.rowHalfHeight(i);
        const unsigned accent = i >= 2 ? muted : chartColor(full);
        if (focus)
        {
            halo({x,y,PanelZ},0.84f,0.224f,accent,193);
            plate(x,y,w+0.044f,h+0.043f,0.067f,accent);
        }
        bezel(x,y,w,h,0.053f,focus ? menuHighlight(game) : ink,focus ? ice : 0x557697);
        if (i >= 2)
        {
            vents(r-0.174f,y-h/2+0.008f,4,accent);
            const auto label = i == 2 ? std::string(Chart::name(mix))+" scores" : choices[i];
            if (i == 2)
            {
                ring({l+0.095f,y,PanelZ},0.044f,0.005f,focus ? ink : tint,255);
                menuText(l+0.095f,y,0.034f,"X",focus ? ink : tint);
            }
            menuText(x,y,0.042f,label,focus ? ink : ice);
            continue;
        }
        auto p = [&](float u, float v) -> Point { return {l+u,y+v,PanelZ}; };
        quad(p(0,0.1f),p(0.26f,0.1f),p(0.17f,-0.1f),p(0.067f,-0.1f),accent);
        cover(l+0.111f,y,0.177f);
        quad(p(0.206f,-0.007f),p(1.04f,-0.007f),p(1.04f,-0.1f),p(0.165f,-0.1f),0x070d21);
        menuText(l+0.26f,y+0.045f,0.055f,choices[i],focus ? ink : ice,0.387f,0);
        menuText(l+0.234f,y-0.051f,0.033f,chartControls(full),ice,0.429f,0);
        menuText(r-0.047f,y-0.051f,0.033f,std::to_string(std::lround(game.chart.length(full)))+" sec",accent,0.16f,1);
        const auto& plays = game.scores[i];
        const bool clear = game.clears[i] > 0;
        if (plays.empty())
        {
            plate(r-0.20f,y+0.041f,0.258f,0.070f,0.032f,ink);
            menuText(r-0.20f,y+0.041f,0.030f,"NO PLAY",muted,0.18f);
            continue;
        }
        for (int j = 0; j < 2; ++j)
        {
            const float cx = r-0.282f+j*0.16f;
            auto badge = [&](float d, unsigned color) {
                for (float side : {-1.f,1.f})
                    quad({cx-d,y+0.034f,PanelZ},{cx+d,y+0.034f,PanelZ},
                         {cx+d*0.58f,y+0.034f+side*d*0.67f,PanelZ},
                         {cx-d*0.58f,y+0.034f+side*d*0.67f,PanelZ},color);
            };
            const unsigned metal = j ? gold : clear ? cyan : pink;
            badge(0.085f,metal);
            badge(0.077f,ink);
            std::string label = j ? plays[game.topPlay[i]].result.grade : clear ? "CLR" : "FAIL";
            menuText(cx,y+0.034f,0.043f,label,metal,0.114f);
        }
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
    menuText(-0.317f,0.51f,0.083f,"Elise",ice,0.77f,0);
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
    const char* headings[] = {"", "Elise", "LOCAL SCORES", "SETTINGS", "Get ready",
                              "", "PAUSED", "Results", "", "", "AUDIO TIMING", "", "MENU COMFORT"};
    if (page != Page::Home && page != Page::Results)
        marquee(0,0.552f,1.02f,headings[int(page)]);
    const auto& score = game.score;
    switch (page)
    {
    case Page::Home:
    {
        // Two banks of swept metal fins frame the title.
        for (float side : {-1.f,1.f})
        {
            auto p = [&](float u, float v) -> Point { return {-0.42f+side*u,0.075f+v,PanelZ}; };
            const unsigned light = side < 0 ? cyan : pink;
            for (int i = 0; i < 4; ++i)
            {
                const float x = 0.46f-0.066f*i, y = 0.328f-0.057f*i;
                quad(p(0,-0.19f),p(x,y),p(x-0.06f,y-0.132f),p(0,-0.235f),i%2 ? muted : ice);
                quad(p(0,-0.24f),p(x-0.06f,y-0.132f),p(x-0.09f,y-0.20f),p(0,-0.295f),light);
            }
            quad(p(0,0.40f),p(0.148f,0.126f),p(0,-0.375f),p(0,0.04f),light);
            quad(p(0,0.40f),p(0.148f,0.126f),p(0,0.19f),p(0,0.19f),ice);
        }
        bezel(-0.42f,0.075f,0.825f,0.226f,0.05f,ink,ice);
        vents(-0.782f,0.19f,5,cyan);
        vents(-0.216f,-0.038f,5,pink);
        const auto face = vertices.size();
        menuText(-0.43f,0.075f,0.134f,"USC VR",ice,0.71f);
        for (size_t i = face; i < vertices.size(); ++i) vertices[i].finish = Finish::Foil;
        halo({-0.42f,0.19f,PanelZ},0.34f,0.021f,cyan,195);
        halo({-0.42f,-0.038f,PanelZ},0.34f,0.021f,pink,195);
        break;
    }
    case Page::Scores:
    {
        const auto& plays = game.scores[game.scoreChart];
        menuText(0,0.39f,0.053f,std::string("Elise   /   ")+Chart::name(game.scoreChart),chartColor(game.scoreChart));
        const int best = game.settings.best[game.scoreChart];
        if (best) menuText(0,0.284f,0.038f,"PERSONAL BEST    "+std::to_string(best),gold);
        if (plays.empty())
        {
            menuText(0,0,0.043f,"No recorded plays yet",muted);
            break;
        }
        const auto& run = plays[plays.size()-1-game.scoreIndex];
        const auto& r = run.result;
        bezel(0,-0.047f,1.58f,0.51f,0.06f,ink,muted);
        menuText(-0.55f,0.069f,0.093f,r.grade,gold,0.34f);
        menuText(0,0.083f,0.076f,points8(r.points),ice,0.64f);
        const int delta = r.points-run.previousBest;
        menuText(0,-0.005f,0.032f,difference(delta),delta < 0 ? pink : gold);
        menuText(0.55f,0.069f,0.045f,r.clear ? "CLEAR" : "FAILED",r.clear ? cyan : pink,0.34f);
        menuText(0,-0.066f,0.035f,"CRITICAL "+std::to_string(r.perfect)+"    NEAR "+std::to_string(r.good)+
                 "    ERROR "+std::to_string(r.miss)+"    CHAIN "+std::to_string(r.maxCombo),ice,1.43f);
        std::string setup = game.scoreChart ? std::string(ModeNames[int(run.mode)])+"    Assist "+std::to_string(run.assist)+"%    " : "";
        menuText(0,-0.196f,0.034f,setup+"Speed "+std::to_string(run.speed)+"%    Rate "+std::to_string(int(r.gauge*100))+"%",muted);
        menuText(0,-0.383f,0.031f,"Play "+std::to_string(plays.size()-game.scoreIndex)+" / "+std::to_string(plays.size()),ice);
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
        menuText(0,0.305f,0.038f,std::string(game.trackingSettings().modeName()) + "    /    Combo " + std::to_string(score.combo),cyan);
        break;
    case Page::Comfort:
        menuText(0,0.38f,0.036f,"Live preview    /    The play area stays fixed",cyan);
        break;
    case Page::Settings:
        if (game.selected == 4)
            menuText(0,0.405f,0.034f,std::string(game.settings.modeName()) + ": " + game.settings.modeTip(),ice);
        else menuText(0,0.405f,0.034f,game.selected == 3 ? "A   Guided timing test     /     Left or right   Adjust 10 ms" :
                      game.selected == 6 ? "Higher values widen laser capture and hold it longer." :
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

    const float size = page == Page::Settings ? 0.044f : 0.048f;
    constexpr float inset = 0.10f;
    const auto choices = game.choices();
    for (int i = 0; i < int(choices.size()); ++i)
    {
        const float x = game.rowX(i), w = game.rowWidth(i)/2;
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
            bezel(x,y,2*w,2*h,0.047f,focus ? menuHighlight(game) : ink,focus ? cyan : 0x587694);
            const unsigned edge = focus ? cyan : muted;
            for (float side : {-1.f,1.f})
            {
                const float end = x+side*w;
                quad({end,y,PanelZ},{end-side*0.077f,y-side*h,PanelZ},
                     {end-side*0.105f,y-side*h,PanelZ},{end-side*0.028f,y,PanelZ},edge);
            }
            if (focus)
            {
                vents(x+w-0.165f,y-h+0.004f,4,cyan);
                halo({x+w-0.11f,y+h,PanelZ},0.23f,0.022f,cyan,225);
            }
            const float width = (2*w-0.06f)*arrival(game);
            rect(x-w+width/2,y+h,width,0.005f,focus ? cyan : 0x385078);
        }
        else plate(x,y,2*w,2*h,0.029f,focus ? menuHighlight(game) : panel);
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

TrackLayout::TrackLayout(const Game& game) : ahead(game.ahead()), y(game.trackingSettings().strikeY())
{
    if (game.trackingSettings().mode != Mode::Arc) return;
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
    text(0,0.435f,0.036f,first[game.activeChart().notes.front().lane],remaining == 1 ? cyan : ice);
}

void Scene::tutorialCaption(const Game& game)
{
    struct Cue { float until; const char* line; };
    static constexpr Cue intro[] = {
        {2.2f,"Tap left grip at the white line."}, {3.2f,"Left trigger."},
        {4.2f,"Right trigger."}, {5.2f,"Right grip."},
        {6.2f,"Orange notes are FX. Press X."}, {7.2f,"Press A for right FX."},
        {8.3f,"Squeeze both grips together."}, {10.8f,"Hold left trigger through the tail."},
        {12.8f,"Hold right trigger."}, {14.8f,"Hold X for the left FX."},
        {16.8f,"Hold A for the right FX."}, {18,"Relax your hands. Lasers next."}
    };
    static constexpr const char* moves[ModeCount][2] = {
        {"Roll your left wrist left, then level it.", "Roll your right wrist right."},
        {"Roll left with cyan. Reverse at the bend.", "Roll right with pink, then back."},
        {"Lift your left hand along the cyan arc.", "Trace pink with your right hand."},
        {"Aim left at cyan on the white line.", "Aim right at the pink ribbon."},
        {"Turn the left knob counterclockwise.", "Turn the right knob clockwise."}
    };
    const auto& controls = game.trackingSettings();
    const bool laser = game.time >= 18 && game.time < 48;
    const char* line = "Complete. Returning to the menu.";
    if (laser) line = moves[int(controls.mode)][game.time >= 21.7f+6*int(controls.mode)];
    else for (const auto& cue : intro) if (game.time < cue.until) { line = cue.line; break; }
    plate(0,0.487f,1.41f,0.214f,0.034f,ink);
    menuText(0,0.536f,0.044f,laser ? controls.modeName() : "Tutorial",gold);
    menuText(0,0.439f,0.036f,line,ice,1.31f);
}

void Scene::hud(const Game& game, bool counting)
{
    const auto& score = game.score;
    if (game.tutorial)
    {
        tutorialCaption(game);
        if (game.centerFeedback > 0) centerNotice(game,0.701f);
        return;
    }
    bezel(-0.836f,0.542f,0.758f,0.236f,0.040f,ink,muted);
    vents(-0.685f,0.666f,6,cyan);
    cover(-1.093f,0.547f,0.182f);
    menuText(-0.965f,0.592f,0.052f,"Elise",ice,0.425f,0);
    menuText(-0.965f,0.507f,0.032f,"120 BPM    /    "+std::to_string(game.settings.speed)+"%",cyan,0.45f,0);
    const float progress = std::clamp(game.time/game.activeChart().length(game.full),0.f,1.f);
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

    const float x = game.trackingSettings().mode == Mode::Arc ? 1.14f : 0.851f;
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
    if (game.full && game.trackingSettings().mode != Mode::Arc)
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

// All fragments originate on the actual lane at the calibrated judgment plane.
void Scene::impact(Point center, float radius, unsigned color, float phase, bool sustained)
{
    const float light = sustained ? 0.72f : (1-phase)*(1-phase);
    auto p = [&](float x, float y) -> Point { return {center.x+radius*x,center.y+radius*y,center.z}; };
    halo(center,radius*1.04f,radius*0.67f,color,int(218*light));
    halo(center,radius*0.36f,radius*1.21f,color,int(210*light));
    halo(center,radius*1.12f,radius*0.10f,ice,int(255*light));
    halo(center,radius*0.42f,radius*0.43f,ice,int(255*light));
    for (int i = 0; i < 12; ++i)
    {
        const float t = sustained ? std::fmod(phase+i*0.37f,1.f) : phase;
        const float x = (i*7%13-6)*0.17f, y = 0.52f+(i%4)*0.36f;
        const float r = 0.18f+t, w = 0.055f*(1-t);
        quad(p(x*r-w,y*r),p(x*(r+w*4),y*(r+w*4)),p(x*r+w,y*r),p(x*(r-w*3),y*(r-w*3)),
             i%3 ? color : ice,uint8_t(255*(1-t)));
    }
}

void Scene::highway(const Game& game)
{
    const float ahead = game.ahead();
    const bool arc = game.trackingSettings().mode == Mode::Arc;
    const TrackLayout layout(game);
    auto track = [&](float x, float dt) { return layout.deck(x,dt); };
    auto strip = [&](float x, float x2, float width, float t, float end, unsigned color) {
        quad(track(x-width/2,t), track(x+width/2,t), track(x2+width/2,end), track(x2-width/2,end), color);
    };
    const float unit = ahead / 1.65f;
    const bool counting = game.time < CountInDuration && game.score.last == Rating::None && !game.activeChart().notes.empty();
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
    strip(0,0,0.96f,-0.021f*unit,0.021f*unit,0xcf6542);
    strip(0,0,0.96f,-0.012f*unit,0.012f*unit,ice);
    // A single luminous contact sits across the line, under approaching chips.
    if (game.full)
        for (int h = 0; h < 2; ++h)
        {
            if (!game.onPath[h]) continue;
            const float x = game.lasers[h];
            Point p = arc ? layout.arc(game.centers[h],x,0) : track(LaneRadius*x,0);
            const float w = arc ? 0.027f : 0.047f;
            const float pulse = 1.f + 0.085f*std::sin(25*game.time);
            halo(p,w*3.1f,w*2.45f,handColor[h],165);
            halo(p,w*1.65f,w*1.45f,handColor[h],245);
            halo(p,w*2.45f,w*0.14f,ice,235);
            halo(p,w*0.19f,w*1.48f*pulse,ice,190);
            halo(p,w*0.82f*pulse,w*0.71f*pulse,ice,255);
        }
    for (int lane = 5; lane >= 0; --lane)
    {
        bool fx = lane >= 4;
        float x = fx ? (lane == 4 ? -0.17f : 0.17f) : (lane-1.5f)*0.17f;
        float width = fx ? 0.316f : 0.148f;
        const auto& hit = game.hits[lane];
        for (auto& note : game.activeChart().notes)
        {
            if (note.lane != lane || note.end < game.time || (!game.full && note.start >= Chart::PracticeDuration) || note.start > game.time+ahead) continue;
            if (note.end == note.start && note.start == hit.noteTime) continue;
            float t = std::max(0.f, note.start-game.time);
            if (note.end > note.start)
            {
                const float end = std::min(ahead,note.end-game.time);
                strip(x,x,width*0.72f,t,end,hit.held && !t ? gold : fx ? 0xad642b : 0x618ac4);
                if (hit.held && !t) strip(x,x,width*0.25f,t,end,ice);
            }
            // Accent the first playable beat behind the normal note face.
            if (counting && note.start == CountInDuration)
                strip(x,x,width+0.018f,t,t+0.070f*unit,cyan);
            strip(x,x,width,t,t+0.052f*unit,fx ? 0x914710 : 0x718eb2);
            strip(x,x,width,t,t+0.036f*unit,fx ? gold : ice);
        }
    }
    for (int lane = 0; lane < 6; ++lane)
    {
        const auto& hit = game.hits[lane];
        const float age = game.time-hit.time;
        if (hit.rating == Rating::None || age < 0 || (!hit.held && age >= 0.21f)) continue;
        const float x = lane >= 4 ? (lane == 4 ? -0.17f : 0.17f) : (lane-1.5f)*0.17f;
        impact(track(x,0),lane >= 4 ? 0.121f : 0.077f,hit.rating == Rating::Good ? cyan : gold,
               hit.held ? std::fmod(age*4,1.f) : age/0.21f,hit.held);
    }
    if (game.full && !arc && game.trackingSettings().mode != Mode::Point)
        for (int h = 0; h < 2; ++h)
        {
            float x = LaneRadius*game.lasers[h];
            float depth = h ? -0.068f : -0.035f;
            strip(x,x,0.074f,depth*unit,(depth+0.034f)*unit,handColor[h]);
            strip(x,x,0.014f,depth*unit,(depth+0.034f)*unit,ice);
        }
}

// Keep the center open for the contact light and notes. Put each hand's badge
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
    const bool arc = game.trackingSettings().mode == Mode::Arc;
    const float width = arc ? 0.027f : 0.047f;
    const Sweep* captured[2]{};
    Point targets[2];
    for (auto it = game.activeChart().sweeps.rbegin(); it != game.activeChart().sweeps.rend(); ++it)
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
            // Glass rails around a translucent, scrolling inner filament.
            const unsigned light = handColor[h], hue = h ? 0xff1076 : 0x007aff;
            const float wave = 0.5f+0.5f*std::cos((game.time+2.6f*t)*13.f);
            for (float sign : {-1.f,1.f})
            {
                const float edge = sign*w;
                fadeQuad(offset(near,edge,0),offset(far,edge,0),offset(far,edge*(1.75f+glow),0),
                         offset(near,edge*(1.75f+glow),0),hue,int(98+95*glow),0);
                fadeQuad(offset(near,edge,0),offset(far,edge,0),offset(far,0,w*0.44f),
                         offset(near,0,w*0.44f),hue,233,int(80+74*wave+55*glow));
                quad(offset(near,edge,0),offset(far,edge,0),offset(far,edge*0.86f,w*0.09f),
                     offset(near,edge*0.86f,w*0.09f),light);
                quad(offset(near,edge*0.90f,w*0.08f),offset(far,edge*0.90f,w*0.08f),
                     offset(far,edge*0.84f,w*0.1f),offset(near,edge*0.84f,w*0.1f),ice,uint8_t(155+100*wave));
            }
            const float core = w*(0.08f+0.12f*wave+0.24f*glow);
            quad(offset(near,-core,w*0.44f),offset(near,core,w*0.44f),offset(far,core,w*0.44f),
                 offset(far,-core,w*0.44f),ice,uint8_t(78+84*wave+92*glow));
            far = near;
        }
        if (begin == 0)
        {
            if (!game.onPath[h])
            {
                ring(far,width,0.004f,handColor[h],205);
                continue;
            }
            captured[h] = &sweep;
            targets[h] = far;
        }
    }
    // Composite after both ribbons, but before the strike line and notes.
    // When the hands cross, keep the badges outside the pair of targets.
    const bool crossed = captured[0] && captured[1] && targets[0].x > targets[1].x;
    for (int h = 0; h < 2; ++h)
        if (captured[h]) captureMark(targets[h],width,*captured[h],(h == 1) != crossed,game.trackingSettings().mode);
}

void Scene::hands(const Game& game, Point head, Rotation facing)
{
    for (int h = 0; h < 2; ++h)
    {
        const bool active = game.onPath[h];
        const unsigned color = handColor[h];
        auto hand = game.input.hands[h];
        if (game.trackingSettings().mode == Mode::Point && game.full)
        {
            auto target = game.input.aim[h];
            if (target.z == StrikeZ)
            {
                if (active && game.settings.assist) target = {LaneRadius*game.lasers[h],game.trackingSettings().strikeY(),StrikeZ};
                target.x = std::clamp(target.x,-0.67f,0.67f);
                target.y = std::clamp(target.y,-0.69f,0.22f);
                if (game.input.positioned[h])
                {
                    auto start = game.input.hands[h];
                    auto side = [](Point p,float w) -> Point { return {p.x+w,p.y+w,p.z}; };
                    quad(side(start,-0.002f),side(start,0.002f),side(target,0.004f),
                         side(target,-0.004f),color,active ? 190 : 105);
                }
                if (active && game.settings.assist) continue;
                float radius = h ? 0.047f : 0.033f;
                ring(target,radius,0.008f,color,255);
                ring(target,radius-0.009f,0.003f,ice,220);
            }
        }
        const bool arc = game.trackingSettings().mode == Mode::Arc && game.ready();
        if (arc)
        {
            // Match trace(): each hand's neutral height maps to the same
            // clamped strike line, even with uneven arm heights or reach.
            const TrackLayout layout(game);
            const auto& center = game.centers[h];
            if (active && game.settings.assist) continue;
            hand = layout.deck(hand.x,0);
            hand.y += game.input.hands[h].y-center.y;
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
        ring(p,arc ? 0.019f : 0.026f+0.013f*(active ? 1.f : hitGlow),arc ? 0.0035f : 0.006f,color,190);
        if (!arc)
        {
            ring(p,0.019f,0.002f,ice,200);
            float angle = game.dial[h]*2.2f;
            ring({p.x+0.026f*std::sin(angle),p.y+0.026f*std::cos(angle),p.z},
                 0.005f,0.005f,ice,240);
        }
        if (!arc && hitGlow > 0)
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

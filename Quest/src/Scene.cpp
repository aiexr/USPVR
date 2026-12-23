#include "Scene.hpp"
#include <algorithm>
#include <cmath>
#include <string_view>

namespace vr
{
using namespace palette;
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

// The original 96px faces occupy the top left of the atlas. Other cells
// store a 24-bit code point and the advance measured by FontAtlas.java.
void Scene::loadFont(const uint8_t* bytes)
{
    std::copy_n(bytes,advance.size(),advance.begin());
    extraGlyphs.clear();
    for (unsigned slot=0;slot<AtlasCells;++slot)
    {
        const auto* entry=bytes+advance.size()+slot*4;
        const unsigned code=(entry[0]<<16)|(entry[1]<<8)|entry[2];
        if (code) extraGlyphs.emplace(code,ExtraGlyph{uint16_t(slot),entry[3]});
    }
}

// Always consume at least one byte, even for a malformed imported header.
static uint32_t nextCodepoint(std::string_view& text)
{
    const uint8_t first=text.front();
    text.remove_prefix(1);
    if (first<0x80) return first;
    if (first<0xc2 || first>0xf4) return 0xfffd;
    const int more=first<0xe0 ? 1 : first<0xf0 ? 2 : 3;
    uint32_t cp=first & (0x3f>>more);
    for (int i=0;i<more;++i)
    {
        if (text.empty() || (text.front()&0xc0)!=0x80) return 0xfffd;
        cp=(cp<<6)|(text.front()&0x3f);
        text.remove_prefix(1);
    }
    if ((more==2 && cp<0x800) || (more==3 && cp<0x10000) ||
        (cp>=0xd800 && cp<=0xdfff) || cp>0x10ffff) return 0xfffd;
    return cp;
}

// Measure and draw with the same glyphs, including full-width punctuation.
template<class Emit>
static float layoutRun(const Scene& scene,std::string_view line,int face,Emit emit)
{
    float pen=0;
    while (!line.empty())
    {
        auto cp=nextCodepoint(line);
        if (cp<32 || cp==127 || cp==0xfeff || (cp>=0xfe00 && cp<=0xfe0f)) continue;
        if (cp>=128)
        {
            auto it=scene.extraGlyphs.find(cp);
            if (it!=scene.extraGlyphs.end())
            {
                int slot=it->second.slot;
                if (cp!=0x3000) emit(pen-4,30,60,slot%128*32+1,slot/128*32+1,30);
                pen+=it->second.advance+2;
                continue;
            }
            cp='?';
        }
        int id=face+cp-32;
        if (cp!=' ') emit(pen-7,44,94,id%16*96+1,id/16*96+1,94);
        pen+=scene.advance[id]+2;
    }
    return pen;
}

static float measureRun(const Scene& scene,std::string_view line,int face)
{
    return layoutRun(scene,line,face,[](auto...){});
}

static void drawRun(Scene& scene, float x, float y, float size, std::string_view line,
                    unsigned color, float depth, int face)
{
    const float unit=size/49;
    const float skew=face && size*PanelZ/depth>0.055f ? 0.16f : 0;
    layoutRun(scene,line,face,[&](float left,int top,int side,int u,int v,int pixels) {
        for (int corner : {0,1,2,0,2,3})
        {
            bool right=corner==1 || corner==2;
            bool low=corner>=2;
            float py=y+(top-(low ? side : 0))*unit;
            float px=x+(left+(right ? side : 0))*unit;
            scene.vertices.push_back({{px+(py-y)*skew,py,depth},
                uint8_t(color>>16),uint8_t(color>>8),uint8_t(color),255,
                float(u+(right ? pixels : 0))/Scene::AtlasSize,float(v+(low ? pixels : 0))/Scene::AtlasSize});
        }
    });
}

void Scene::text(float x, float y, float size, const std::string& line, unsigned color, float depth)
{
    const int face=fontOffset(size*PanelZ/depth);
    drawRun(*this,x-measureRun(*this,line,face)*size/98,y,size,line,color,depth,face);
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
    const float phase = seconds;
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
                band(0,0.91f,0,edge,h ? 0x2f2226 : 0x18272b,208);
                for (size_t j=vertices.size()-6;j<vertices.size();++j) vertices[j].finish=Finish::Hull;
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

void Scene::deck(float radius)
{
    quad({-radius,-1.62f,-radius},{radius,-1.62f,-radius},
         {radius,-1.62f,radius},{-radius,-1.62f,radius},ink);
    for (size_t i=vertices.size()-6;i<vertices.size();++i) vertices[i].finish=Finish::Deck;
}

void Scene::chamber(float seconds)
{
    // A suspended stage. Haze softens the far supports, leaving the centre dark.
    halo({0,-1,-14},23,9,0x287a95,90);
    for (int i=0;i<205;++i)
    {
        const float z=3.6f+(i*43%137)*0.066f;
        const float x=z*((i*79%199)/89.f-1.1f);
        const float y=z*(0.82f*std::sin(i*97.f+seconds*0.019f));
        const float size=0.003f+0.0025f*(i%5);
        halo({x,y,-z},size,size,i%4 ? 0xbfefff : gold,65+i%133);
    }
    deck(12);
    fadeQuad({-12,-1.62f,-12},{12,-1.62f,-12},{12,-1.62f,-5},{-12,-1.62f,-5},0x204650,252,0);
    halo({0,-1.59f,-11.5f},13,1.6f,0x43828f,90);
    for (float side : {-1.f,1.f})
    {
        for (int i=5;i>=0;--i)
        {
            const float z=-3.1f-i*1.72f;
            const float x=side*(2.15f+0.74f*i);
            auto p=[&](float u,float v) -> Point { return {x+side*(u+0.36f*v),v,z}; };
            const int opacity=225-36*i;
            quad(p(0,-1.62f),p(.42f,-1.62f),p(.42f,5),p(0,5),0x081116,opacity);
            fadeQuad(p(0,-1.62f),p(0,5),p(.17f,5),p(.17f,-1.62f),0x68939a,opacity/2,0);
            const auto color=i%3 ? 0x6bd0df : 0xffac45;
            const float v=0.1f+0.31f*std::sin(i+seconds*.57f);
            quad(p(.09f,-1.51f),p(.114f,-1.51f),p(.114f,5),p(.09f,5),color,opacity);
            for (float sign : {-1.f,1.f})
                fadeQuad(p(.1f,-1.51f),p(.1f,5),p(.1f+.21f*sign,5),p(.1f+.21f*sign,-1.51f),color,opacity/9,0);
            halo(p(.1f,v),.32f,.76f,color,opacity/5);
            halo(p(.1f,-1.52f),.64f,.29f,color,opacity/3);
        }
        for (float u : {1.52f,1.65f})
            quad({side*u,-1.61f,0},{side*(u+.016f),-1.61f,0},{side*(u+.016f),-1.61f,-12},
                 {side*u,-1.61f,-12},u<1.6f ? gold : ice,153);
    }
}

void Scene::backdrop(const Game& game)
{
    if (game.page != Page::Playing) { chamber(game.menuTime); return; }
    fadeQuad({-16,0,-12},{16,0,-12},{16,10,-12},{-16,10,-12},0x414b4e,62,0);
    fadeQuad({-16,0,-12},{16,0,-12},{16,-10,-12},{-16,-10,-12},0x414b4e,62,0);
    walls(std::max(0.f,game.time));
}

static unsigned menuHighlight(const Game& game)
{
    const bool pressed = game.activationFeedback > 0;
    const float t = pressed ? game.activationFeedback : game.focusFeedback;
    if (t == 0) return ice;
    const float amount = t*t*(3-2*t)*(pressed ? 0.65f : 0.48f);
    const unsigned accent = pressed ? 0xff8d1a : gold;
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
    case Mode::Knob: // Round cap, index line and lower collar.
        ring(p(0,0.005f),0.032f,0.007f,color,255);
        rect(x,y+0.021f,0.007f,0.018f,color);
        for (int i=-5;i<5;++i)
        {
            const float a = 0.22f*i, b = a+0.22f;
            auto collar=[&](float angle,float r){ return p(r*std::sin(angle),0.005f-r*std::cos(angle)); };
            quad(collar(a,0.038f),collar(b,0.038f),collar(b,0.045f),collar(a,0.045f),color);
        }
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
    const float units=measureRun(*this,line,face);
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
    surface(start,x,y,w,h,Finish::Alloy);
}

void Scene::housing(float x,float y,float w,float h,float radius)
{
    rounded(x,y-.005f,w+.016f,h+.021f,radius+.008f,0x080f13);
    rounded(x,y,w+.008f,h+.008f,radius+.004f,0x51646b);
    const size_t start=vertices.size();
    rounded(x,y,w,h,radius,ink);
    surface(start,x,y,w,h,Finish::Alloy);
}

void Scene::vents(float x, float y, int count, unsigned color)
{
    for (int i = 0; i < count; ++i, x += 0.027f)
        quad({x,y-0.014f,PanelZ},{x+0.015f,y-0.014f,PanelZ},
             {x+0.034f,y+0.014f,PanelZ},{x+0.019f,y+0.014f,PanelZ},color);
}

// Elise: a cut-glass rose over a keyboard. The same geometry scales down
// to the tiny HUD and chart-list jackets without an extra texture.
void Scene::cover(float x, float y, float width, const SongInfo& song)
{
    auto p = [&](float u,float v) -> Point { return {x+u*width,y+v*width,PanelZ}; };
    auto jacket=jackets.find(song.id);
    if (jacket!=jackets.end() && jacket->second>=0)
    {
        const int slot=jacket->second;
        quad(p(-.5f,.5f),p(.5f,.5f),p(.5f,-.5f),p(-.5f,-.5f),ice);
        // Inset by half a texel so the smaller list thumbnails never bleed.
        auto* tile=vertices.data()+vertices.size()-6;
        for (int i=0;i<6;++i)
        {
            tile[i].finish=Finish::Jacket;
            tile[i].u=((slot%Columns)*Tile+.5f+(i==1 || i==2 || i==4 ? Tile-1 : 0))/(Columns*Tile);
            tile[i].v=((slot/Columns)*Tile+.5f+(i==2 || i>=4 ? Tile-1 : 0))/(Columns*Tile);
        }
        return;
    }
    if (song.id!=bundledChartId)
    {
        unsigned seed=0;
        for (unsigned char c:song.favoriteKey()) seed=seed*31+c;
        const unsigned colors[]={0x24d5ba,0xff974b,0xff527f,0xd6f05e,0x4cb9ff};
        const auto glow=colors[seed%5];
        rect(x,y,width,width,0x0a171f);
        halo(p(.13f,.12f),width*.41f,width*.4f,glow,185);
        for (int i=0;i<14;++i)
        {
            float u=i*.065f-.42f, v=.17f+.25f*std::sin(i*.52f+seed%11);
            quad(p(u,-.4f),p(u+.032f,-.4f),p(u+.032f,v),p(u,v-.03f),i%4 ? glow : ice);
        }
        ring(p(.08f,.06f),.285f*width,width*.016f,ice,225);
        return;
    }
    rect(x,y,width,width,0x271311);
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
        plate(x+width*0.12f,y-width*0.245f,width*0.71f,width*0.181f,width*0.062f,0x1c100c);
        menuText(x+width*0.12f,y-width*0.245f,width*0.143f,"ELISE",ice,width*0.64f);
    }
}

static float arrival(const Game& game)
{
    const float t = std::clamp((game.menuTime-game.pageEntered)/0.24f,0.f,1.f);
    return 1-(1-t)*(1-t)*(1-t);
}

void Scene::marquee(float x, float y, float width, std::string_view label)
{
    menuText(x,y,0.061f,label,ice,width);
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

// A stamped brass or steel rank crest. Use the score for the metal so a
// failed gauge never changes the rank earned on the chart.
void Scene::medal(const Score& score, float x, float y, float radius, float age)
{
    const bool brass = score.points >= 9800000;
    const unsigned rim = brass ? 0xffbd46 : 0xc4dae3;
    const unsigned shadow = brass ? 0x9c450e : 0x405567;
    const unsigned enamel = brass ? 0xb3271b : 0x126070;
    auto p = [&](float u,float v) -> Point { return {x+radius*u,y+radius*v,PanelZ}; };
    auto radial = [&](float a,float r) { return p(r*std::cos(a),r*std::sin(a)); };
    halo(p(0,0),radius*2.1f,radius*1.56f,rim,126);
    for (float side : {-1.f,1.f})
    {
        auto wing = [&](float u,float v) { return p(side*u,v); };
        for (int i=0;i<5;++i)
        {
            const float tip=2.04f-i*0.155f, h=1.01f-i*0.38f;
            const float base=0.30f-i*0.19f;
            quad(wing(0.6f,base),wing(tip,h),wing(tip-0.135f,h-0.32f),wing(0.6f,base-0.195f),shadow);
            quad(wing(0.6f,base),wing(tip,h),wing(tip-0.19f,h-0.212f),wing(0.6f,base-0.106f),i==2 ? ice : rim);
            quad(wing(0.6f,base),wing(tip,h),wing(tip-0.10f,h-0.087f),wing(0.6f,base-0.036f),ice);
        }
    }
    for (int i=0;i<24;++i)
    {
        const float a=i*0.2617994f, b=a+0.2617994f, c=(a+b)/2;
        quad(radial(a,1),radial(c,i%2 ? 1.09f : 1.23f),radial(b,1),p(0,0),i%2 ? rim : shadow);
        quad(radial(a,1.01f),radial(b,1.01f),radial(b,0.86f),radial(a,0.86f),i%3 ? rim : ice);
        quad(radial(a,1),radial(b,1),radial(c,0.87f),radial(a,1),i%2 ? ice : shadow,178);
        quad(radial(a,0.86f),radial(b,0.86f),p(0,0),p(0,0),ink);
        quad(radial(a,0.79f),radial(b,0.79f),radial(b,0.68f),radial(a,0.68f),i%2 ? enamel : shadow);
    }
    for (float side : {-1.f,1.f})
    {
        quad(p(-0.30f,side*0.82f),p(0,side*1.27f),p(0.30f,side*0.82f),p(0,side*0.52f),rim);
        quad(p(-0.19f,side*0.82f),p(0,side*1.15f),p(0.19f,side*0.82f),p(0,side*0.63f),enamel);
        quad(p(-0.19f,side*0.82f),p(0,side*1.15f),p(0,side*0.82f),p(0,side*0.63f),ice,128);
    }
    plate(x,y,2.65f*radius,0.98f*radius,0.28f*radius,shadow);
    plate(x,y,2.58f*radius,0.91f*radius,0.26f*radius,rim);
    plate(x,y,2.48f*radius,0.83f*radius,0.24f*radius,ink);
    menuText(x,y-radius*0.058f,0.71f*radius,score.grade,shadow,1.95f*radius);
    const auto first = vertices.size();
    menuText(x,y+radius*0.02f,0.71f*radius,score.grade,ice,1.95f*radius);
    for (size_t i=first;i<vertices.size();++i) vertices[i].finish = Finish::Foil;
    const int glint = int(128+116*std::cos(4*age));
    halo(p(0.94f,0.46f),radius*0.89f,radius*0.058f,ice,glint);
    halo(p(0.94f,0.46f),radius*0.057f,radius*0.58f,ice,glint);
}

void Scene::results(const Game& game)
{
    const auto& score = game.score;
    const auto& s = score.split;
    const auto accent = score.clear ? gold : pink;
    const float reveal = arrival(game);
    const int delta = score.points-game.previousBest;
    constexpr unsigned line = 0x344147;
    housing(0,0.111f,1.86f,1.117f,0.045f);
    cover(-0.707f,0.436f,0.328f,game.chart.song);
    menuText(-0.464f,0.563f,0.043f,score.clear ? "TRACK CLEAR" : "TRACK FAILED",accent,0.72f,0);
    const auto change = delta<0 ? pink : gold;
    menuText(-0.475f,0.432f,0.117f,points8(score.points),ice,0.88f,0);
    if (game.saveFailed)
        menuText(-0.462f,0.295f,0.037f,"SAVE FAILED",pink,0.35f,0);
    else
    {
        menuText(-0.462f,0.295f,0.035f,"BEST   "+points8(game.previousBest),muted,0.387f,0);
        if (delta>0) menuText(-0.044f,0.295f,0.033f,"NEW",gold,0.112f,0);
    }
    menuText(0.43f,0.295f,0.042f,difference(delta),change,0.34f,1);
    medal(score,0.669f,0.442f,0.115f*(0.75f+0.25f*reveal),game.menuTime-game.pageEntered);
    rect(0,0.213f,1.73f,0.004f,line);

    // One cell per scoring tick. A dash indicates that a rating cannot occur.
    constexpr const char* labels[] = {"SUPER","CRITICAL","NEAR","ERROR"};
    constexpr unsigned colors[] = {gold,0x6ce8cb,ice,pink};
    const int cells[][3] = {{score.chipSuper(),s.longHit,s.laserHit},
                            {score.critical(),-1,-1},{score.good,-1,-1},
                            {score.chipError(),s.longError,s.laserError}};
    constexpr const char* types[] = {"CHIP","LONG","TSUMAMI"};
    constexpr float columns[] = {-0.495f,-0.32f,-0.123f};
    for (int i=0;i<3;++i)
        menuText(columns[i],0.136f,0.031f,types[i],muted,0.175f);
    for (int row=0;row<4;++row)
    {
        const float y=0.043f-row*0.098f;
        menuText(-0.866f,y,0.041f,labels[row],colors[row],0.241f,0);
        for (int i=0;i<3;++i)
        {
            const int count=cells[row][i];
            menuText(columns[i],y,0.046f,count<0 ? "-" : std::to_string(count),count<0 ? 0x53646c : ice,0.149f);
        }
    }

    // Timed chips split around the central SUPER band. Unheld ticks don't
    // have a signed offset and stay in the note table.
    const int counts[] = {s.earlyError,s.earlyNear,s.earlyCritical,score.super,
                          score.critical()-s.earlyCritical,score.good-s.earlyNear,score.chipError()-s.earlyError};
    rect(0.012f,-0.059f,0.004f,0.475f,line);
    const int peak = std::max(1,*std::max_element(std::begin(counts),std::end(counts)));
    for (int i=0;i<7;++i)
    {
        const float y=0.146f-0.068f*i;
        const auto color=i<3 ? pink : i==3 ? gold : cyan;
        if (i==1 || i==5) menuText(0.059f,y,0.035f,i==1 ? "EARLY" : "LATE",color,0.144f,0);
        menuText(0.246f,y,0.032f,labels[std::abs(3-i)],i==3 ? gold : muted,0.183f,0);
        menuText(0.57f,y,0.036f,std::to_string(counts[i]),ice,0.124f,1);
        const float fill=counts[i] ? std::max(0.007f,0.262f*counts[i]/peak)*reveal : 0;
        rect(0.739f,y,0.262f,0.022f,line);
        if (fill>0) rect(0.608f+fill/2,y,fill,0.022f,color);
    }
    rect(0,-0.317f,1.73f,0.004f,line);
    menuText(-0.866f,-0.381f,0.038f,"MAX CHAIN    "+std::to_string(score.maxCombo),ice,0.575f,0);
    menuText(0.06f,-0.381f,0.038f,"RATE    "+std::to_string(int(score.gauge*100))+"%",ice,0.325f,0);
    rect(0.65f,-0.381f,0.434f,0.018f,line);
    const float fill=0.434f*std::clamp(score.gauge,0.f,1.f)*reveal;
    if (fill>0) rect(0.433f+fill/2,-0.381f,fill,0.018f,accent);
    rect(0.737f,-0.381f,0.006f,0.034f,ice);
}

void Scene::radar(const SkillRadar& values, float x, float y, float reveal, float r)
{
    constexpr const char* labels[] = {"NOTES","PEAK","TSUMAMI","ONE-HAND","HAND-TRIP","TRICKY"};
    // Build the grid in the back, then raise the data off it. Keep all six
    // values at one depth so parallax never suggests a higher or lower rating.
    const size_t start = vertices.size();
    auto point = [&](int i, float radius, float lift=0.f) -> Point {
        const float a = i*1.04719755f;
        return {x+r*radius*std::sin(a),y+r*radius*std::cos(a),PanelZ+lift};
    };
    auto line = [&](Point a, Point b, float w, unsigned color) {
        float dx = b.x-a.x, dy = b.y-a.y, scale = w/std::max(0.0001f,std::hypot(dx,dy));
        dx *= scale;
        dy *= scale;
        quad({a.x-dy,a.y+dx,a.z},{b.x-dy,b.y+dx,b.z},
             {b.x+dy,b.y-dx,b.z},{a.x+dy,a.y-dx,a.z},color);
    };
    for (int i = 0; i < 6; ++i)
    {
        const int j = (i+1)%6;
        Point c{x,y,PanelZ};
        quad(c,point(i,1),point(j,1),c,ink);
        line(c,point(i,1),0.0017f,0x515d61);
        for (float k : {0.33f,0.67f,1.f})
            line(point(i,k),point(j,k),0.002f,k == 1 ? muted : 0x515d61);
    }
    const float lift = 0.091f*reveal;
    for (int i=0;i<6;++i)
    {
        const int j=(i+1)%6;
        const float a=values[i]*reveal, b=values[j]*reveal;
        quad(point(i,a),point(j,b),point(j,b,lift),point(i,a,lift),0x178b9d,160);
    }
    for (int i=0;i<6;++i)
    {
        const int j=(i+1)%6;
        Point c{x,y,PanelZ+lift};
        auto a = point(i,values[i]*reveal,lift), b = point(j,values[j]*reveal,lift);
        quad(c,a,b,c,cyan,140);
        line(a,b,0.004f,cyan);
    }
    for (int i=0;i<6;++i)
    {
        constexpr unsigned accents[] = {0xff749c,gold,cyan,0x92efa0,0xe9e5dd,0xff8c66};
        ring(point(i,values[i]*reveal,lift),0.009f,0.009f,accents[i],255);
        auto label = point(i,1.24f);
        const float align = i%3 == 0 ? 0.5f : i < 3 ? 0.f : 1.f;
        const size_t first=vertices.size();
        // Preserve the label against both the dark room and the bright horizon.
        menuText(label.x,label.y-0.005f,0.034f,labels[i],ink,0.178f,align);
        menuText(label.x,label.y,0.034f,labels[i],accents[i],0.178f,align);
        for (size_t k=first;k<vertices.size();++k) vertices[k].position.z+=0.038f;
    }
    for (size_t k=start;k<vertices.size();++k) vertices[k].finish=Finish::MenuDepth;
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
        const bool highlighted=i==hover || (focus && hover<0 && active);
        const auto fg=highlighted ? ink : active ? cyan : ice;
        keycap(x,y,Game::TileWidth-.012f,2*h,.018f,highlighted ? menuHighlight(game) : active ? activeFace : panel,highlighted);
        if (active) rect(x,y-h+.005f,0.2f,0.007f,cyan);
        modeIcon(Mode(i),x-0.093f,y,fg);
        menuText(x+0.041f,y,0.036f,ModeNames[i],fg,0.18f);
    }
}

void Scene::knobMeters(const Game& game, float y)
{
    for (int i=0;i<2;++i)
    {
        const float x=i ? 0.44f : -0.44f;
        menuText(x,y+0.087f,0.039f,i ? "VOL-R" : "VOL-L",handColor[i]);
        rect(x,y,0.60f,0.019f,panel);
        rect(x+0.295f*game.dial[i],y,0.027f,0.070f,handColor[i]);
    }
}

void Scene::star(float x,float y,float radius,unsigned color,bool filled)
{
    auto point=[&](int i,float scale) -> Point {
        const float r=scale*radius*(i%2 ? .47f : 1.f);
        return {x+r*std::sin(.62831853f*i),y+r*std::cos(.62831853f*i),PanelZ};
    };
    const float inside=filled ? 0.f : .64f;
    for (int i=0;i<10;++i)
        quad(point(i,1),point(i+1,1),point(i+1,inside),point(i,inside),color);
}

// Local songs share a list row. Keep the chart controls in a fixed location
// across songs so the player can move between levels without chasing a target.
void Scene::libraryMenu(const Game& game)
{
    const auto& b=game.browser;
    constexpr float left=-.707f, right=.738f;
    if (!b.count() && !b.filtering) housing(0,-.083f,1.45f,.64f,.046f);
    else
    {
        housing(left,-.118f,1.304f,1.364f,.046f);
        housing(right,-.118f,1.242f,1.364f,.046f);
    }
    auto button=[&](int id,bool active=false) {
        const auto& k=b.keys[id];
        const bool focus=game.selected==id;
        keycap(k.x,k.y,k.width,k.height,.026f,focus ? menuHighlight(game) : active ? activeFace : panel,focus);
        return focus ? ink : active ? cyan : ice;
    };
    auto folderIcon=[&](float x,float y,unsigned color) {
        rounded(x,y,.083f,.056f,.009f,color);
        rounded(x-.020f,y+.028f,.043f,.020f,.006f,color);
    };
    constexpr int toolbar[]={SongBrowser::Back,SongBrowser::Folder,SongBrowser::Search,SongBrowser::FavoriteFilter,SongBrowser::Filters};
    for (int id:toolbar)
    {
        if (!b.enabled(id)) continue;
        const auto& k=b.keys[id];
        const bool active=(id==SongBrowser::Folder && !b.folder.empty()) ||
            (id==SongBrowser::Filters && (b.filtering || b.filterActive())) ||
            (id==SongBrowser::FavoriteFilter && b.favoritesOnly) || (id==SongBrowser::Search && !b.query.empty());
        const auto fg=button(id,active);
        const float x=k.x-k.width/2+.074f;
        const auto accent=game.selected==id ? ink : cyan;
        switch (id)
        {
        case SongBrowser::Back: menuText(x,k.y,.053f,"<",fg); break;
        case SongBrowser::Folder: folderIcon(x,k.y,accent); break;
        case SongBrowser::Search:
            ring({x,k.y+.008f,PanelZ},.032f,.007f,accent,255);
            quad({x+.014f,k.y-.014f,PanelZ},{x+.022f,k.y-.006f,PanelZ},
                 {x+.05f,k.y-.034f,PanelZ},{x+.042f,k.y-.042f,PanelZ},accent);
            break;
        case SongBrowser::FavoriteFilter:
            star(x,k.y,.044f,game.selected==id ? ink : gold,b.favoritesOnly);
            break;
        case SongBrowser::Filters:
            for (int j=-1;j<=1;++j)
            {
                rect(x,k.y+j*.026f,.077f,.006f,accent);
                rect(x+(j ? -.015f : .015f),k.y+j*.026f,.015f,.022f,accent);
            }
            break;
        }
        const auto& label=id==SongBrowser::Search && !b.query.empty() ? b.query : k.label;
        menuText(k.x+.047f,k.y,.046f,label,fg,k.width-.153f);
        if (active) rect(k.x,k.y-k.height/2+.004f,k.width-.068f,.008f,cyan);
    }

    if (b.choosingFolder)
    {
        housing(0,.714f,.78f,.158f,.035f);
        marquee(0,.714f,.69f,"FOLDERS");
    }
    for (int i=0;i<SongBrowser::Rows && b.top+i<b.count();++i)
    {
        const int id=i ? SongBrowser::FirstKey+i-1 : SongBrowser::Result;
        const auto& k=b.keys[id];
        const bool focus=game.selected==id, current=b.index==b.top+i;
        const auto fg=focus ? ink : ice;
        const auto accent=focus ? ink : cyan;
        if (focus || current)
        {
            rounded(k.x,k.y,k.width,k.height,.022f,focus ? menuHighlight(game) : activeFace);
            rect(k.x-k.width/2+.006f,k.y,.012f,.125f,focus ? gold : cyan);
        }
        else if (i && b.top+i-1!=b.index)
            rect(left,k.y+.111f,1.114f,.002f,0x34484f);
        if (b.choosingFolder)
        {
            const auto& pack=b.folders[b.top+i];
            folderIcon(-1.191f,k.y,accent);
            menuText(-1.068f,k.y,.053f,pack.name.empty() ? "All folders" : pack.name,fg,.706f,0);
            menuText(-.165f,k.y,.042f,std::to_string(pack.charts),accent,.16f,1);
            continue;
        }
        const auto& song=b.matches[b.top+i];
        cover(-1.19f,k.y,.143f,song);
        menuText(-1.065f,k.y+.037f,.055f,song.title,fg,.666f,0);
        menuText(-1.065f,k.y-.041f,.036f,song.artist,focus ? ink : muted,.645f,0);
        if (song.favorite) star(-.208f,k.y+.033f,.039f,focus ? ink : gold,true);
        const int count=b.chartCount(b.top+i);
        menuText(-.16f,k.y-.043f,.034f,count==1 ? "Lv "+std::to_string(song.level) :
                 std::to_string(count)+" charts",accent,.204f,1);
    }
    if (b.count())
    {
        rect(left,-.607f,1.13f,.003f,0x405157);
        menuText(left,-.694f,.041f,b.pageLabel(),muted,.54f);
        for (int id:{SongBrowser::Previous,SongBrowser::Next})
            if (b.enabled(id)) menuText(b.keys[id].x,b.keys[id].y,.06f,b.keys[id].label,button(id));
    }
    else if (!game.waiting)
        menuText(b.filtering ? left : 0,b.filtering ? -.07f : .049f,.052f,b.favoritesOnly ? "No matching favorites" : "No matching songs",muted,1.08f);

    if (b.choosingFolder)
    {
        const auto& pack=b.folders[b.index];
        rounded(right-.115f,.375f,.214f,.082f,.022f,cyan);
        rounded(right,.23f,.444f,.322f,.025f,cyan);
        rounded(right,.235f,.406f,.26f,.012f,ice);
        plate(right,.166f,.46f,.205f,.024f,activeFace);
        menuText(right,.166f,.05f,pack.charts==1 ? "1 chart" : std::to_string(pack.charts)+" charts",ice,.388f);
        menuText(right,-.056f,.06f,pack.name.empty() ? "All folders" : pack.name,ice,1.07f);
        for (int i=0;i<int(pack.titles.size());++i)
            menuText(right,-.234f-.138f*i,.046f,pack.titles[i],muted,1.f);
        return;
    }
    if (b.filtering)
    {
        marquee(right,.455f,1.06f,"SORT & FILTER");
        for (int id=SongBrowser::Status;id<=SongBrowser::Direction;++id)
        {
            const auto& k=b.keys[id];
            const auto fg=button(id);
            menuText(right,k.y,.052f,k.label,fg,.793f);
            menuText(right+.431f,k.y,.044f,">",fg);
        }
    }
    if (b.enabled(SongBrowser::Clear))
    {
        const auto& k=b.keys[SongBrowser::Clear];
        menuText(k.x,k.y,.05f,k.label,button(SongBrowser::Clear));
    }
    else
    {
        const auto& song=b.matches[b.index];
        cover(.346f,.36f,.274f,song);
        menuText(.539f,.439f,.060f,song.title,ice,.556f,0);
        menuText(.539f,.355f,.037f,song.artist,muted,.56f,0);
        menuText(.539f,.259f,.037f,song.folder,cyan,.69f,0);
        const auto& fav=b.keys[SongBrowser::Star];
        const auto fg=button(SongBrowser::Star,song.favorite);
        star(fav.x,fav.y,.054f,game.selected==SongBrowser::Star ? fg : gold,song.favorite);
        if (b.chartCount()==1)
        {
            rect(right,.148f,1.034f,.003f,0x405157);
            menuText(right,.057f,.048f,(song.difficulty.empty() ? "" : song.difficulty+"   ")+"Lv "+std::to_string(song.level),cyan,1.f);
        }
        else for (int id=SongBrowser::FirstDifficulty;id<int(b.keys.size());++id)
        {
            if (!b.enabled(id)) continue;
            const auto& k=b.keys[id];
            const auto* chart=b.difficulty(id);
            const bool active=chart && chart->id==song.id;
            const auto color=button(id,active);
            if (chart && !chart->difficulty.empty())
            {
                menuText(k.x,k.y+.03f,.049f,"Lv "+k.label,color,k.width-.04f);
                menuText(k.x,k.y-.038f,.032f,chart->difficulty,color,k.width-.036f);
            }
            else menuText(k.x,k.y,.048f,chart ? "Lv "+k.label : k.label,color,k.width-.04f);
            if (active) rect(k.x,k.y-.074f,k.width-.061f,.009f,cyan);
        }
        menuText(.396f,-.161f,.038f,"BEST",cyan);
        menuText(.396f,-.264f,.068f,song.plays || song.best ? points8(song.best) : "-",ice,.454f);
        menuText(.396f,-.386f,.039f,std::to_string(song.bpm)+" BPM",muted);
        if (auto values=game.hoveredRadar())
        {
            // Raise the polygon along the viewing ray. Straight Z extrusion
            // drifts off the grid this far from the middle of the menu.
            const size_t start=vertices.size();
            radar(*values,.951f,-.275f,1.f,.153f);
            const auto& layout=game.menuLayout();
            for (size_t i=start;i<vertices.size();++i)
            {
                auto& p=vertices[i].position;
                const float scale=1+(p.z-PanelZ)*layout.scale()/layout.z();
                p.x*=scale;
                p.y*=scale;
            }
        }
        const auto& open=b.keys[SongBrowser::Continue];
        const auto color=button(SongBrowser::Continue,true);
        menuText(right,open.y,.057f,open.label,color);
        menuText(right+.421f,open.y,.052f,">",color);
    }
    if (!game.songStatus.empty()) menuText(0,-.855f,.037f,game.songStatus,gold,2.4f);
}

void Scene::browserMenu(const Game& game)
{
    const auto& browser=game.browser;
    if (!browser.typing) { libraryMenu(game); return; }
    housing(0,0,1.90f,1.414f,0.052f);
    const auto& query=browser.query;
    rounded(0,.594f,1.194f,.116f,.018f,0x060c0f);
    const auto visible = query.size()>26 ? "..."+query.substr(query.size()-23) : query;
    menuText(-.558f,.594f,.042f,query.empty() ? "Search title or artist" : visible+(std::fmod(game.menuTime,1.f)<.6f ? " |" : ""),
             query.empty() ? muted : ice,1.11f,0);
    rect(0,.537f,1.168f,.005f,cyan);
if (!game.songStatus.empty()) menuText(0,.129f,.032f,game.songStatus,gold,1.46f);
    for (int i=0;i<int(browser.keys.size());++i)
    {
        const auto& k=browser.keys[i];
        const bool focus=game.selected==i;
        const auto fg=focus ? ink : ice;
        const bool letter=i>=SongBrowser::FirstKey && k.label.size()==1;
        const auto face=focus ? menuHighlight(game) : letter ? 0x24353c : panel;
        if (i==SongBrowser::Result)
        {
            if (browser.matches.empty())
            {
                menuText(0,k.y,.042f,"No matching songs",muted);
                continue;
            }
            const auto& song=browser.matches[browser.index];
            keycap(k.x,k.y,k.width,k.height,.02f,focus ? face : activeFace,focus);
            cover(-.633f,k.y,.134f,song);
            menuText(-.53f,k.y+.036f,.052f,song.title,fg,.76f,0);
            menuText(-.53f,k.y-.038f,.033f,song.artist,focus ? ink : muted,.83f,0);
            menuText(.681f,k.y+.033f,.037f,"Lv "+std::to_string(song.level)+"    "+
                     std::to_string(song.bpm)+" BPM",fg,.39f,1);
            menuText(.681f,k.y-.038f,.031f,std::to_string(browser.index+1)+" / "+
                     std::to_string(browser.matches.size()),focus ? ink : cyan,.3f,1);
            continue;
        }
        if (!browser.enabled(i)) continue;
        keycap(k.x,k.y,k.width,k.height,.018f,face,focus);
        menuText(k.x,k.y,letter ? .052f : .042f,k.label,fg,k.width-.044f);
    }
}

void Scene::readyMenu(const Game& game)
{
    const auto choices = game.choices();
    const float open = arrival(game);
    const float left = game.rowX(Game::ScoresRow);
    const float rail = game.rowX(Game::FirstLaser);
    constexpr float middle = 0.014f;
    housing(left,0.188f,0.487f,0.923f,0.037f);
    const bool played = !game.scores.empty();
    cover(left,played ? 0.41f : 0.367f,0.375f+0.045f*open,game.chart.song);
    const float recordY = played ? 0.129f : 0.018f;
    menuText(left-0.202f,recordY,0.031f,"BEST",cyan,0.102f,0);
    menuText(left+0.202f,recordY,0.040f,!played && !game.settings.best ? "-" : points8(game.settings.best),ice,0.268f,1);
    if (played)
    {
        const auto& recent = game.scores.back();
        const int delta = recent.result.points-recent.previousBest;
        menuText(left-0.202f,0.058f,0.031f,"LAST",muted,0.114f,0);
        menuText(left+0.202f,0.058f,0.034f,difference(delta),delta < 0 ? pink : gold,0.256f,1);
        medal(game.scores[game.topPlay].result,left,-0.042f,0.061f,game.menuTime);
    }
    action(game,Game::ScoresRow,choices[Game::ScoresRow],false,false);
    // The title doubles as the library control, so Play stays one press away.
    const float titleY=game.rowY(Game::SearchRow);
    const bool focus=game.selected==Game::SearchRow;
    keycap(middle,titleY,game.rowWidth(Game::SearchRow),2*game.rowHalfHeight(Game::SearchRow),
           .036f,focus ? menuHighlight(game) : ink,focus);
    menuText(middle-.048f,titleY,0.089f,game.chart.song.title,focus ? ink : ice,.51f);
    const float lens=middle+.255f;
    ring({lens,titleY+.009f,PanelZ},.031f,.007f,focus ? ink : cyan,255);
    quad({lens+.014f,titleY-.014f,PanelZ},{lens+.022f,titleY-.006f,PanelZ},
         {lens+.05f,titleY-.034f,PanelZ},{lens+.042f,titleY-.042f,PanelZ},focus ? ink : cyan);
    menuText(middle,0.427f,0.037f,(game.chart.id==bundledChartId ? "Beethoven" : game.chart.song.artist)+"    "+std::to_string(game.chart.song.bpm)+" BPM    Lv "+std::to_string(game.chart.song.level),ice,0.68f);
    radar(game.chart.radar,middle,0.032f,open);

    for (int row : {Game::BackRow,Game::PracticeRow,Game::PlayRow})
        action(game,row,choices[row],row==Game::PlayRow,row==Game::BackRow);
    if (game.padLasers())
    {
        housing(rail,0.188f,0.47f,0.923f,0.037f);
        menuText(rail,0.534f,0.046f,"Gamepad",ice);
        for (int i=0;i<2;++i)
        {
            const float y=0.283f-0.242f*i;
            menuText(rail,y+0.086f,0.039f,i ? "VOL-R" : "VOL-L",handColor[i]);
            rect(rail,y,0.36f,0.019f,panel);
            rect(rail+0.17f*game.dial[i],y,0.027f,0.07f,handColor[i]);
        }
        menuText(rail,-0.148f,0.033f,"Analog sens.   "+game.settings.sensitivityLabel(),ice,0.412f);
        if (!game.ready()) menuText(0,-0.35f,0.035f,"Bring both controllers into view",gold);
        return;
    }
    menuText(rail,0.568f,0.045f,"Lasers",ice);
    for (int i=0;i<ModeCount;++i)
    {
        const int row = Game::FirstLaser+i;
        const float y=game.rowY(row), w=game.rowWidth(row), h=game.rowHalfHeight(row);
        const bool active=game.settings.mode==Mode(i), focus=game.selected==row;
        const auto fg=focus ? ink : active ? cyan : ice;
        keycap(rail,y,w,2*h,0.026f,focus ? menuHighlight(game) : active ? activeFace : panel,focus);
        modeIcon(Mode(i),rail-0.128f,y,fg);
        menuText(rail-0.043f,y,0.043f,choices[row],fg,0.172f,0);
        if (active) ring({rail+0.155f,y,PanelZ},0.013f,0.013f,fg,255);
    }
    if (game.centerFeedback > 0) centerNotice(game,-0.361f);
    else if (!game.ready()) menuText(0,-0.361f,0.036f,"Bring both controllers into view",gold);
}

// Extrude away from the calibrated aim plane. Both eyes see the thickness
// of each key while its face, label and controller hit target stay together.
void Scene::keycap(float x,float y,float w,float h,float radius,unsigned face,bool focus)
{
    const float depth=focus ? 0.068f : 0.041f;
    const float dx=w/2-radius, dy=h/2-radius;
    const size_t start=vertices.size();
    Point previous{x+w/2,y-dy,PanelZ};
    for (int corner=0;corner<4;++corner)
    {
        const float cx=x+(corner==0 || corner==3 ? dx : -dx);
        const float cy=y+(corner<2 ? dy : -dy);
        for (int i=0;i<=5;++i)
        {
            const float a=(corner*5+i)*0.31415927f;
            const Point next{cx+radius*std::cos(a),cy+radius*std::sin(a),PanelZ};
            const auto rim=[&](Point v,float z) -> Point {
                return {v.x+(v.x-x)*.014f,v.y+(v.y-y)*.068f,PanelZ-z};
            };
            const bool upper=previous.x>next.x;
            quad(rim(previous,depth),rim(next,depth),rim(next,.008f),rim(previous,.008f),
                 focus ? 0x94602d : 0x0b1115);
            quad(rim(previous,.008f),rim(next,.008f),next,previous,
                 focus ? gold : upper ? 0x64818b : 0x26363c);
            previous=next;
        }
    }
    for (size_t i=start;i<vertices.size();++i) vertices[i].finish=Finish::MenuDepth;
    const size_t front=vertices.size();
    rounded(x,y,w,h,radius,face);
    surface(front,x,y,w,h,Finish::Enamel);
}

void Scene::action(const Game& game, int row, std::string_view label, bool launch, bool back)
{
    const float x=game.rowX(row), y=game.rowY(row), w=game.rowWidth(row), h=game.rowHalfHeight(row);
    const bool enabled=game.enabled(row), focus=enabled && row==game.selected;
    const auto face=focus ? menuHighlight(game) : launch && enabled ? 0x493418 : panel;
    const auto fg=!enabled ? muted : focus ? ink : launch ? gold : ice;
    keycap(x,y,w,2*h,back ? h*.83f : .021f,face,focus);
    const float u=x-w/2+.08f;
    if (launch)
        quad({u-.02f,y+.032f,PanelZ},{u+.028f,y,PanelZ},{u-.02f,y-.032f,PanelZ},{u-.02f,y,PanelZ},fg);
    if (back) menuText(u,y,.045f,"<",fg);
    const bool icon=launch || back;
    menuText(x+(icon ? .036f : 0.f),y,launch ? .053f : .042f,label,fg,w-(icon ? .17f : .056f));
}

void Scene::homeKey(const Game& game, int row, std::string_view label)
{
    const float x=game.rowX(row), y=game.rowY(row), w=game.rowWidth(row), h=game.rowHalfHeight(row);
    const bool focus=game.selected==row && game.enabled(row);
    const unsigned face=focus ? menuHighlight(game) : 0x162329;
    const unsigned fg=focus ? ink : game.enabled(row) ? ice : muted;
    const float icon=x-w/2+0.089f;
    auto p=[&](float u,float v) -> Point {return {icon+u,y+v,PanelZ};};
    if (row==0)
    {
        action(game,row,label,true,false);
        return;
    }
    keycap(x,y,w,2*h,row==3 ? .043f : .021f,face,focus);
    if (row==Game::ArcadeRow)
    {
        const bool checked=game.settings.arcade;
        rounded(icon,y,.088f,.088f,.012f,focus ? ink : checked ? gold : muted);
        rounded(icon,y,.074f,.074f,.008f,checked ? gold : ink);
        if (checked)
        {
            quad(p(-.03f,.001f),p(-.021f,.010f),p(-.003f,-.009f),p(-.012f,-.020f),ink);
            quad(p(-.021f,-.011f),p(.021f,.027f),p(.031f,.018f),p(-.011f,-.022f),ink);
        }
    }
    else if (row==Game::GetSongsRow)
    {
        rect(icon,y+.018f,.014f,.057f,fg);
        quad(p(-.032f,.01f),p(.032f,.01f),p(0,-.023f),p(0,-.023f),fg);
        rect(icon,y-.04f,.079f,.01f,fg);
    }
    else if (row==1)
    {
        for (float u : {-0.024f,0.024f})
        {
            ring(p(u-0.008f,u*0.25f-0.023f),0.016f,0.016f,fg,255,0.8f);
            rect(icon+u+0.003f,y+u*0.25f+0.008f,0.010f,0.062f,fg);
        }
        quad(p(-.026f,.016f),p(.032f,.031f),p(.032f,.046f),p(-.026f,.031f),fg);
    }
    else if (row==2)
    {
        for (int i=-1;i<=1;++i)
        {
            rect(icon,y+i*.029f,.086f,.007f,fg);
            rect(icon+(i ? -.019f : .019f),y+i*.029f,.018f,.023f,fg);
        }
    }
    else if (row==3)
    {
        ring(p(0,0),.036f,.009f,focus ? ink : 0xff8061,255);
        rect(icon,y+.033f,.034f,.021f,face);
        rect(icon,y+.025f,.009f,.042f,focus ? ink : 0xff8061);
    }
    menuText(x+.055f,y,row==3 ? .038f : .048f,label,fg,w-.196f);
}

void Scene::practiceMenu(const Game& game)
{
    housing(0,0,1.75f,1.26f,0.04f);
    marquee(0,0.527f,1.03f,"PRACTICE");
    const auto choices=game.choices();
    auto stamp=[](int seconds) {
        return std::to_string(seconds/60)+(seconds%60 < 10 ? ":0" : ":")+std::to_string(seconds%60);
    };
    const float y=game.rowY(0), w=Game::SeekWidth;
    const float seek=w*(float(game.practiceStart)/std::max(1,game.lastStart())-0.5f);
    menuText(-0.74f,0.365f,0.043f,choices[0],ice,0.75f,0);
    menuText(0.74f,0.365f,0.049f,stamp(game.practiceStart)+" / "+stamp(game.lastStart()+1),gold,0.61f,1);
    const bool focus=game.selected==0;
    rect(0,y,1.584f,0.28f,focus ? gold : panel);
    rect(0,y,1.57f,0.265f,ink);
    // Spread the entire recording across the seek bar, including tempo changes.
    constexpr int beats=96;
    std::array<int,beats> density{};
    for (const auto& note : game.chart.notes)
    {
        const int index=int((note.start-CountInDuration)*beats/(game.chart.duration-CountInDuration));
        if (index>=0 && index<beats) ++density[index];
    }
    for (int i=0;i<beats;++i)
    {
        const float u=w*((i+0.5f)/beats-0.5f);
        if (i%8==0) rect(u,y,0.002f,0.22f,panel);
        rect(u,y,w/beats*0.69f,0.017f+0.034f*std::min(5,density[i]),u<seek ? 0x566167 : cyan);
    }
    halo({seek,y,PanelZ},0.055f,0.186f,gold,148);
    rect(seek,y,0.01f,0.249f,ice);
    for (float side : {-1.f,1.f})
    {
        const float a=y+side*0.13f;
        quad({seek-0.03f,a,PanelZ},{seek+0.03f,a,PanelZ},{seek,a-side*0.045f,PanelZ},{seek,a,PanelZ},gold);
    }
    const float v=game.rowY(1);
    const auto accent=game.selected==1 ? gold : muted;
    for (int side : {-1,1})
    {
        ring({side*0.69f,v,PanelZ},0.087f,0.009f,accent,255);
        menuText(side*0.69f,v,0.071f,side<0 ? "-" : "+",accent);
    }
    menuText(-0.518f,v,0.044f,choices[1],ice,0.59f,0);
    menuText(0.508f,v,0.081f,std::to_string(game.practiceRate)+"%",accent,0.418f,1);
    for (int i=0;i<=20;++i) rect((i-10)*0.052f,v-0.099f,0.037f,i%5 ? 0.009f : 0.021f,
                                  game.practiceRate>=50+i*5 ? accent : panel);
    action(game,2,choices[2],true,false);
    action(game,3,choices[3],false,true);
}

void Scene::speedMenu(const Game& game)
{
    // Project a second, unjudged pass through the real chart onto the menu.
    housing(-0.457f,0,0.82f,1.22f,0.04f);
    const TrackLayout layout(game);
    const auto near = layout.deck(0,0), far = layout.deck(0,game.ahead());
    const size_t first = vertices.size();
    highway(game);
    for (size_t i=first;i<vertices.size();++i)
    {
        auto& p = vertices[i].position;
        const float scale = near.z/p.z;
        const float t = (1-scale)/(1-near.z/far.z);
        const float width = 0.745f-0.535f*t;
        p = {-0.457f+width*p.x,-0.467f+0.867f*t,PanelZ};
    }
    menuText(-0.457f,0.512f,0.044f,game.tutorial ? "Tutorial" : game.chart.song.title,ice,.64f);
    housing(0.435f,0,0.88f,1.22f,0.04f);
    marquee(0.435f,0.508f,0.82f,"NOTE SPEED");
    const auto labels = game.choices();
    const float x = game.rowX(0), y = game.rowY(0), w = game.rowWidth(0);
    const bool focus = game.selected == 0;
    const auto color = focus ? ink : ice;
    keycap(x,y,w,2*game.rowHalfHeight(0),0.03f,focus ? menuHighlight(game) : panel,focus);
    menuText(x,y,0.077f,labels[0],color,w-0.075f);
    menuText(x-0.31f,y,0.060f,"<",color);
    menuText(x+0.31f,y,0.060f,">",color);
    for (int i=1;i<int(labels.size());++i) action(game,i,labels[i],false,i==3);
    menuText(0.435f,-0.518f,0.034f,
             std::string(game.customSpeed() ? "This chart   " : "All charts   ")+Game::speedLabel(game.noteSpeed()),muted);
}

void Scene::menu(const Game& game)
{
    const auto page = game.page;
    if (game.gamepad.learning())
    {
        const auto& pad = game.gamepad;
        bezel(0,0,1.58f,0.78f,0.075f,ink,cyan);
        marquee(0,0.277f,0.94f,"GAMEPAD");
        menuText(0,0.075f,0.073f,pad.prompt(),ice,1.39f);
        if (pad.keyboardButtons())
            menuText(0,-0.063f,0.038f,"Keyboard buttons detected. Use HID joystick mode for knobs.",gold,1.41f);
        else if (pad.waitingForKnobs())
            menuText(0,-0.063f,0.038f,"Turn one knob at a time in HID joystick mode.",cyan,1.41f);
        menuText(0,-0.225f,0.042f,pad.waitingForKnobs() ? "A   Use Touch for lasers       B   Cancel" : "B   Cancel",muted);
        return;
    }
    if (page == Page::GetSongs)
    {
        housing(0,0,1.78f,1.31f,.04f);
        marquee(0,.53f,.95f,"GET SONGS");
        const auto items=game.choices();
        for (int i=0;i<int(items.size());++i) action(game,i,items[i],false,i+1==int(items.size()));
        const char* hints[]={"Choose a ZIP or a KSH and its audio together",
                             "Android/data/io.github.aiexr.uspvr/files/songs","",""};
        menuText(0,-.54f,.038f,game.songStatus.empty() ? hints[game.selected] : game.songStatus,cyan,1.58f);
        pointer(game.input);
        return;
    }
    if (page == Page::Browser || page == Page::Ready || page == Page::Speed || page == Page::Practice)
    {
        if (page == Page::Browser) browserMenu(game);
        else if (page == Page::Speed) speedMenu(game);
        else if (page == Page::Practice) practiceMenu(game);
        else readyMenu(game);
        pointer(game.input);
        return;
    }
    if (page != Page::Home && page != Page::Results)
    {
        housing(0,0,1.86f,1.40f,0.045f);
    }
    if (page == Page::Metronome)
    {
        const auto& timing = game.timing;
        const int beat = int(timing.elapsed/Beat);
        const bool listen = beat < CountInBeats;
        const int current = listen ? beat : beat-CountInBeats;
        const int total = listen ? CountInBeats : TimingExercise::Taps;
        marquee(0,0.52f,1.02f,"AUDIO TIMING");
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
    const char* headings[] = {"", "LOCAL SCORES", "SETTINGS", "",
                              "", "PAUSED", "Results", "", "AUDIO TIMING", "", "MENU COMFORT", "DISPLAY", "CONTROLLER INPUT"};
    if (page != Page::Home && page != Page::Results)
        marquee(0,0.552f,1.02f,headings[int(page)]);
    const auto& score = game.score;
    switch (page)
    {
    case Page::Home:
    {
        const float x=Game::HomeLogoX;
        // Same folded mark as the launcher, in its 108-unit viewport.
        for (float side : {-1.f,1.f})
        {
            auto p=[&](float u,float v) -> Point { return {x+side*u*.0046f,.235f+(55-v)*.0046f,PanelZ}; };
            const auto light=side<0 ? cyan : pink;
            quad(p(0,14),p(14,40),p(0,35),p(0,35),ice);
            quad(p(45,21),p(16,41),p(5,72),p(30,53),ice);
            quad(p(0,35),p(0,96),p(14,43),p(14,43),light);
            quad(p(38,41),p(17,58),p(4,83),p(26,64),light);
        }
        const float pulse=.5f+.5f*std::sin(game.roomTime*1.6f);
        halo({x,.23f,PanelZ},.4f,.36f,0x458396,int(26+22*pulse));
        menuText(x,-.043f,.143f,"USP VR",ice,.753f);
        break;
    }
    case Page::Scores:
    {
        const auto& plays = game.scores;
        if (plays.empty())
        {
            menuText(0,0,0.043f,"No recorded plays yet",muted);
            break;
        }
        menuText(-0.84f,0.399f,0.052f,game.chart.song.title,ice,0.46f,0);
        menuText(0.84f,0.399f,0.04f,"BEST    "+points8(game.settings.best),gold,0.76f,1);
        const int hover = game.ray ? game.hoveredScore() : -1;
        const int index = hover<0 ? game.scoreIndex : hover;
        for (int i=0;i<Game::ScoreRows;++i)
        {
            const int n=game.scorePage()+i;
            if (n>=int(plays.size())) break;
            const auto& s=plays[plays.size()-1-n].result;
            const float y=Game::scoreRowY(i);
            const bool focus=n==index;
            plate(-0.491f,y,0.736f,0.155f,0.034f,focus ? activeFace : panel);
            if (focus) rect(-0.847f,y,0.013f,0.086f,cyan);
            medal(s,-0.731f,y,0.054f,game.menuTime);
            menuText(-0.59f,y+0.026f,0.053f,points8(s.points),focus ? cyan : ice,0.43f,0);
            menuText(-0.59f,y-0.039f,0.028f,"Play "+std::to_string(plays.size()-n),muted,0.23f,0);
            menuText(-0.159f,y-0.039f,0.028f,s.clear ? "CLEAR" : "FAILED",s.clear ? cyan : pink,0.16f,1);
        }
        const auto& run=plays[plays.size()-1-index];
        const auto& r=run.result;
        rounded(0.399f,-0.019f,0.91f,0.654f,0.03f,ink);
        const int delta=r.points-run.previousBest;
        menuText(0.001f,0.221f,0.046f,ModeNames[int(run.mode)],ice,0.38f,0);
        menuText(0.793f,0.221f,0.041f,difference(delta),delta<0 ? pink : gold,0.39f,1);
        auto stat=[&](float y,const char* name,int value,bool speed=false) {
            menuText(0.005f,y,0.038f,name,muted,0.52f,0);
            menuText(0.793f,y,0.045f,speed ? Game::speedLabel(value) : std::to_string(value)+"%",ice,0.235f,1);
        };
        stat(0.133f,"Laser assist",run.assist);
        stat(0.059f,"Note speed",run.speed,!run.legacySpeed);
        stat(-0.015f,"Playback rate",run.rate);
        stat(-0.089f,"Gauge",int(r.gauge*100));
        rect(0.399f,-0.145f,0.81f,0.003f,muted);
        std::string detail = r.super < 0 ? "" : "SUPER "+std::to_string(r.super)+"    ";
        menuText(0.399f,-0.20f,0.029f,detail+"CRIT "+std::to_string(r.critical())+"    NEAR "+std::to_string(r.good)+
                 "    ERR "+std::to_string(r.miss)+"    CHAIN "+std::to_string(r.maxCombo),ice,0.805f);
        if (r.split.earlyNear>=0)
        {
            menuText(0.189f,-0.279f,0.031f,"EARLY NEAR   "+std::to_string(r.split.earlyNear),pink,0.388f);
            menuText(0.607f,-0.279f,0.031f,"LATE NEAR   "+std::to_string(r.good-r.split.earlyNear),cyan,0.388f);
        }
        break;
    }
    case Page::Paused:
        if (game.usingPad() && game.ready()) menuText(0,-0.36f,0.034f,
            game.gamepad.hasKnobs() ? "Either knob   Scroll      START   Select" : "START   Select",gold);
        else if (!game.ready())
        {
            menuText(0,0.412f,0.036f,"Tracking lost. Bring both controllers into view.",gold);
            menuText(0,-0.36f,0.033f,"Resume needs both controllers",ice);
        }
        else if (game.centerFeedback > 0) centerNotice(game,-0.39f);
        else
        {
            const char* tip = game.trackingSettings().relativeLasers() ? "" : "Click either stick or press Y to center";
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
            menuText(0,-0.36f,0.033f,tip,gold);
        }
        menuText(0,0.305f,0.038f,std::string(game.trackingSettings().modeName()) + "    /    Combo " + std::to_string(score.combo),cyan);
        break;
    case Page::Comfort:
        menuText(0,0.38f,0.036f,"Live preview    /    The play area stays fixed",cyan);
        break;
    case Page::Controller:
        if (game.padLasers()) knobMeters(game,-0.594f);
        break;
    case Page::Cabinet:
        if (game.activeHz || game.refreshRejected)
        {
            std::string status = game.refreshRejected ? "Rate unavailable" : "";
            if (game.activeHz)
            {
                if (!status.empty()) status += "    /    ";
                status += "Active display    "+std::to_string(game.activeHz)+" Hz";
            }
            menuText(0,-0.518f,0.037f,status,game.refreshRejected ? gold : cyan);
        }
        if (game.usingPad())
            menuText(0,-0.598f,0.035f,"BT-A / D   Scroll     BT-B / C   Adjust     START   Select     FX-L   Back",muted);
        break;
    case Page::Settings:
        if (game.usingPad())
            menuText(0,0.405f,0.034f,"BT-B / C   Adjust     START   Select     FX-L   Back",cyan);
        else if (game.selected == 4)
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
            std::string title(label);
            for (char& c : title) if (c >= 'a' && c <= 'z') c -= 'a'-'A';
            if (page==Page::Home) homeKey(game,i,title);
            else action(game,i,title,i==0,i==2);
            continue;
        }
        const bool back = i+1==int(choices.size()) && page!=Page::Paused;
        const bool launch = (page==Page::Paused && i==0) || (page==Page::Controller && i==4);
        if (back || launch || (page==Page::Paused && i==1))
        {
            action(game,i,label,launch,back);
            continue;
        }
        keycap(x,y,2*w,2*h,.014f,focus ? menuHighlight(game) : panel,focus);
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
        if (value == std::string_view::npos)
            menuText(x,y,size,row,foreground,2*(w-inset));
        else if (page == Page::Comfort || (page == Page::Cabinet && i > 0 && i<7 && enabled) || (page == Page::Controller && (i==2 || i==3)))
        {
            const unsigned accent = focus ? ink : cyan;
            menuText(x-w+0.13f,y,size,"-",accent);
            menuText(x+w-0.13f,y,size,"+",accent);
            menuText(x-w+0.22f,y,0.042f,row.substr(0,split),foreground,2*w-0.75f,0.f);
            menuText(x+w-0.22f,y,0.042f,row.substr(value),accent,0.27f,1.f);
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

TrackLayout::TrackLayout(const Game& game) : ahead(game.ahead()), y(game.trackingSettings().strikeY())
{
    if (game.trackingSettings().mode == Mode::Arc && !game.settings.arcade)
    {
        // A single strike line for both hands, stationary between recenters.
        const auto& c = game.centers;
        z = std::clamp((c[0].z+c[1].z)*0.5f - 0.06f,-0.80f,-0.55f);
        y = std::clamp((c[0].y+c[1].y)*0.5f + 0.06f,0.54f*z,-0.15f);
    }
    const float angle = (game.settings.tilt+(game.settings.arcade ? 0.f : 8.f))*0.017453293f;
    const float rise = 0.47675f-y, run = 3.673f+z;
    dy = rise*std::cos(angle)+run*std::sin(angle);
    dz = rise*std::sin(angle)-run*std::cos(angle);
}

Point TrackLayout::deck(float x, float seconds) const
{
    // Preserve the original apparent scroll rate as the near edge moves closer.
    float t = seconds / ahead;
    float d = t / (t + (1-t)*(StrikeZ/z));
    return {x, y + dy*d, z + dz*d};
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
    const float beats = std::max(0.f,game.time-game.countInStart())/Beat;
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
    if (!game.practice && !game.padButtons()) text(0,0.435f,0.036f,first[game.activeChart().notes.front().lane],remaining == 1 ? cyan : ice);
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
    if (laser)
    {
        const bool right = game.time >= 21.7f+6*int(controls.mode);
        line = moves[int(controls.mode)][right];
        if (controls.arcade && controls.mode==Mode::Arc)
            line = right ? "Slide your right hand right, then back." : "Slide your left hand left, then back.";
    }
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
    cover(-1.093f,0.547f,0.182f,game.activeChart().song);
    menuText(-0.965f,0.592f,0.052f,game.practice ? "Practice "+std::to_string(game.practiceRate)+"%" : game.activeChart().song.title,ice,0.425f,0);
    menuText(-0.965f,0.507f,0.032f,std::to_string(game.activeChart().bpmAt(game.time)*game.playbackRate()/100)+" BPM    /    "+Game::speedLabel(game.noteSpeed()),cyan,0.45f,0);
    if (game.speedFeedback>0)
        menuText(-.836f,.355f,.063f,"SPEED   "+Game::speedLabel(game.noteSpeed()),gold,.65f);
    const float progress = std::clamp(game.time/game.activeChart().duration,0.f,1.f);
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
    const auto at = layout.deck(0,game.ahead()*(0.30f+.10f*game.settings.chainHeight));
    const float scale = at.z/PanelZ;
    const float age = game.time-score.lastTime;
    const float pulse = std::clamp(1-age/0.13f,0.f,1.f);
    const size_t first = vertices.size();
    text(0,at.y+0.064f*scale,0.027f*scale,"CHAIN",ice,at.z);
    text(0,at.y,scale*(0.061f+0.009f*pulse),std::to_string(score.combo),ice,at.z);
    // Outline the glyphs where flat laser ribbons can pass behind them.
    if (game.trackingSettings().mode != Mode::Arc)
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

static float laneX(int lane)
{
    return lane < 4 ? (lane-1.5f)*0.17f : (lane == 4 ? -0.17f : 0.17f);
}

static unsigned judgmentTint(Rating rating)
{
    switch (rating)
    {
    case Rating::Super: return 0xe3faff;
    case Rating::Perfect: return 0xffe4ac;
    case Rating::Good: return 0xb1d9f5;
    case Rating::Miss: return 0xffa6ad;
    default: return ice;
    }
}

void Scene::judgments(const Game& game, Point strike, float scale)
{
    // Use song time so both eyes see the same envelope, including after pause.
    auto ease = [](float t) {
        t = std::clamp(t,0.f,1.f);
        return t*t*(3-2*t);
    };
    auto stamp = [&](Rating rating, float age, float x, float lift, float size, float attack) {
        if (rating == Rating::None || age >= 0.32f) return;
        constexpr const char* labels[] = {"","CRITICAL","NEAR","ERROR","SUPER"};
        const std::string_view label = labels[int(rating)];
        const unsigned edge = judgmentTint(rating);
        const float fade = (0.24f+0.76f*ease(attack/0.037f))*(1-ease((age-0.115f)/0.205f));
        const float pop = 1-ease(attack/0.115f);
        const float y = strike.y+scale*(lift+0.021f*ease(attack/0.28f)-0.014f*pop);
        x = strike.x+x*scale;
        const float height = size*scale*(1+0.15f*pop)*(rating == Rating::Super ? 1.28f : 1.f);
        float width = 0;
        for (char c : label) width += (advance[96+c-32]+2)*height/49;
        halo({x,y,strike.z},width*0.88f,height*1.48f,edge,int(144*fade));
        // A dark keyline keeps the letters legible across bright lasers.
        const size_t first = vertices.size();
        for (float offset : {-0.085f,0.085f})
            drawRun(*this,x-width/2,y+height*offset,height,label,0,strike.z,96);
        const size_t face = vertices.size();
        drawRun(*this,x-width/2,y,height,label,ice,strike.z,96);
        for (size_t i=first;i<vertices.size();++i)
        {
            auto& v = vertices[i];
            v.a = uint8_t(255*fade);
            if (i >= face && rating == Rating::Super)
                v.finish = Finish::SplitGlyph;
            else if (i >= face && v.position.y < y)
            {
                v.r = uint8_t(edge>>16);
                v.g = uint8_t(edge>>8);
                v.b = uint8_t(edge);
            }
        }
    };

    const auto& score = game.score;
    bool button = false;
    for (int lane=0;lane<6;++lane)
    {
        const auto& hit = game.hits[lane];
        if (hit.rating == Rating::None) continue;
        // Playback timestamps are rounded to milliseconds by the scoring engine.
        button |= std::abs(hit.time-score.lastTime)<0.001f && hit.rating==score.last;
        const float age = game.time-hit.time;
        stamp(hit.rating,age,laneX(lane),lane<4 ? 0.099f : 0.141f,lane<4 ? 0.020f : 0.024f,age);
    }
    // A laser tick or miss can occur in the middle of a button chord.
    if (!button)
        stamp(score.last,game.time-score.lastTime,0,0.058f,0.023f,game.time-score.burstStart);
}

// All fragments originate on the actual lane at the calibrated judgment plane.
void Scene::impact(Point center, float radius, unsigned color, float phase, bool sustained, bool chromatic)
{
    const float tail = sustained ? 0.8f : 1-phase;
    const float flash = sustained ? 0.65f+0.19f*std::sin(6.283185f*phase) : tail*tail;
    auto p = [&](float x, float y) -> Point { return {center.x+radius*x,center.y+radius*y,center.z}; };
    if (chromatic)
    {
        halo(p(-0.34f,0),radius*1.17f,radius*1.24f,cyan,int(106*tail));
        halo(p(0.34f,0),radius*1.17f,radius*1.24f,pink,int(106*tail));
    }
    else halo(center,radius*1.83f,radius*1.47f,color,int(245*tail));
    halo(center,radius*0.52f,radius*1.92f,ice,int(218*flash));

    // Two offset facets expand past the hot core. A hold relights one at a time.
    for (int layer=0;layer<2;++layer)
    {
        const float t = sustained ? std::fmod(phase+0.5f*layer,1.f) : phase;
        const float r = (0.38f+0.77f*t*(2-t))*(layer ? 0.79f : 1.f);
        const float spin = (layer ? -1.f : 1.f)*(0.15f+t*0.87f);
        const float c = std::cos(spin), s = std::sin(spin);
        auto corner = [&](float k, float u, float v) { return p(k*(u*c-v*s),k*(u*s+v*c)); };
        float u=0, v=1;
        for (int i=0;i<6;++i)
        {
            const float a=0.5f*u-0.8660254f*v, b=0.8660254f*u+0.5f*v;
            const float inner=r-0.044f+0.024f*t;
            if (chromatic && !layer)
            {
                // Two faint displaced outlines behind the white impact.
                for (float shift : {-.045f,.045f})
                {
                    auto fringe=[&](float k,float x,float y) {
                        Point q=corner(k,x,y);
                        q.x+=shift*radius;
                        return q;
                    };
                    quad(fringe(r,u,v),fringe(r,a,b),fringe(inner,a,b),fringe(inner,u,v),
                         shift<0 ? cyan : pink,uint8_t(128*(1-t)));
                }
            }
            quad(corner(r,u,v),corner(r,a,b),corner(inner,a,b),corner(inner,u,v),
                 layer ? ice : color,uint8_t(250*(1-t)));
            if ((i+layer)%2==0)
                halo(corner(r,u,v),radius*0.19f,radius*0.17f,ice,int(245*(1-t)));
            u=a;
            v=b;
        }
    }
    for (int i=0;i<22;++i)
    {
        const float t = sustained ? std::fmod(phase+i*0.37f,1.f) : phase;
        const float angle = 2.4f*i;
        const float r = 0.31f+(0.85f+0.155f*(i%6))*t*(2-t);
        const float x = std::cos(angle), y = std::sin(angle);
        const float w = (0.035f+0.017f*(i%3))*(1-t);
        const float length = w*(i%3 ? 1.45f : 5.f);
        quad(p(x*r-y*w,y*r+x*w),p(x*(r+length),y*(r+length)),
             p(x*r+y*w,y*r-x*w),p(x*(r-length),y*(r-length)),
             i%3 ? ice : color,uint8_t(255*(1-t)));
    }
    halo(center,radius*1.68f,radius*0.155f,ice,int(255*tail));
    halo(center,radius*0.95f,radius*0.84f,ice,int(255*tail));
    halo(center,radius*0.57f,radius*0.54f,ice,int(255*std::min(1.f,flash*3)));
}

// Attach the finish before projection onto the cabinet or speed preview.
// Screen-space highlights drift in stereo.
void Scene::trackFace(const TrackLayout& layout, float x, float width, float from, float to,
                      unsigned color, Finish finish, uint8_t opacity)
{
    const float left=x-width*.5f, right=x+width*.5f;
    quad(layout.deck(left,from),layout.deck(right,from),layout.deck(right,to),layout.deck(left,to),color,opacity);
    finishQuad(finish);
}

void Scene::finishQuad(Finish finish, float left, float right)
{
    auto* v=vertices.data()+vertices.size()-6;
    // Offset U by -2 to bypass the font atlas. V defaults to -1.
    v[0].u=v[3].u=v[5].u=-2.f+left;
    v[1].u=v[2].u=v[4].u=-2.f+right;
    v[2].v=v[4].v=v[5].v=1.f;
    for (int i=0;i<6;++i) v[i].finish=finish;
}

void Scene::strikeFrame(const TrackLayout& layout, float unit)
{
    auto at = [&](float x, float offset) { return layout.deck(x,offset*unit); };
    // The lane dividers end in small registration marks below the beam.
    for (int i=-2;i<=2;++i)
    {
        float x=.17f*i;
        quad(at(x-.010f,-.008f),at(x+.010f,-.008f),at(x+.002f,-.016f),at(x-.002f,-.016f),0xffdb91);
    }
    for (int hand=0;hand<2;++hand)
    {
        const float sign=hand ? 1.f : -1.f;
        auto cap = [&](float x, float width, float height, unsigned color) {
            const float left=sign*x-width*.5f, right=sign*x+width*.5f;
            quad(at(left,-height),at(right,-height),at(right,height),at(left,height),color);
        };
        cap(.45f,.072f,.026f,ink);
        cap(.45f,.064f,.022f,0x829aa8);
        cap(.45f,.064f,.017f,0x233444);
        cap(.45f,.064f,.007f,handColor[hand]);
        cap(.419f,.009f,.020f,ice);
        halo(at(sign*.419f,0),.075f,.048f,handColor[hand],175);
    }
}

void Scene::highway(const Game& game)
{
    const float ahead = game.ahead();
    const bool preview = game.page == Page::Speed;
    // Loop eight beats near the pause point without seeking the audio or USC.
    const float beat=game.activeChart().beatAt(game.time);
    const float earliest=std::max(0.f,CountInDuration-beat);
    const float start=std::clamp(game.time,earliest,std::max(earliest,game.activeChart().duration-16*beat));
    const float loop=std::min(8*beat,game.activeChart().duration-start);
    const float now = preview && loop>0 ? start+std::fmod(game.menuTime-game.pageEntered,loop) : game.time;
    const bool arc = !game.settings.arcade && game.trackingSettings().mode == Mode::Arc;
    const TrackLayout layout(game);
    auto track = [&](float x, float dt) { return layout.deck(x,dt); };
    auto strip = [&](float x, float x2, float width, float t, float end, unsigned color) {
        quad(track(x-width/2,t), track(x+width/2,t), track(x2+width/2,end), track(x2-width/2,end), color);
    };
    const float unit = ahead / 1.65f;
    const bool counting = !preview && now < game.countInStart()+CountInDuration && game.score.last == Rating::None && !game.activeChart().notes.empty();
    // Draw the deck over the outer panels and the notes over the chain.
    if (!preview && !game.settings.arcade) hud(game,counting);
    const size_t field=vertices.size();
    strip(0,0,0.96f,0,ahead,ink);
    for (int i = -2; i <= 2; ++i) strip(i*0.17f,i*0.17f,0.006f,0,ahead,panel);
    const auto& grid=game.activeChart().grid;
    for (auto it=std::lower_bound(grid.begin(),grid.end(),now);it!=grid.end() && *it<now+ahead;++it)
        strip(0,0,0.68f,*it-now,*it-now+0.012f*unit,0x444c4f);
    for (int h = 0; h < 2; ++h)
    {
        float edge = h ? 0.43f : -0.43f;
        strip(edge,edge,0.085f,0,ahead,panel);
        strip(edge,edge,0.012f,0,ahead,handColor[h]);
    }
    // Keep the graded wash behind the notes. FX spans two lanes and
    // paints first so a simultaneous BT judgment keeps its own color.
    if (!preview) for (int lane=5; lane>=0; --lane)
    {
        const auto& hit=game.hits[lane];
        const float age=std::max(0.f,now-hit.time);
        const float decay=std::max(0.f,1-age/.30f);
        const float grade=hit.rating==Rating::None ? 0.f : hit.held ? .75f : decay*decay;
        const float press=game.keyTravel[lane];
        if (grade<=0 && press<=0) continue;
        const bool fx=lane>=4;
        const float x=laneX(lane), w=fx ? .165f : .081f;
        const unsigned tint=grade>0 ? judgmentTint(hit.rating) : fx ? 0xff8c25 : 0x9dddff;
        auto wash=[&](float l,float r,float end,float strength) {
            fadeQuad(track(l,0),track(r,0),track(r,end*ahead),track(l,end*ahead),
                     tint,int(strength),0);
            if (grade>0 && hit.rating==Rating::Super)
                finishQuad(Finish::Prism,(l-x)/w,(r-x)/w);
        };
        wash(x-w,x+w,grade>0 ? .12f : .08f,std::max(40*grade,16*press));
        wash(x-w,x+w,.029f,std::max(60*grade,28*press));
        for (int side : {-1,1})
        {
            const float edge=x+side*(w-.004f);
            wash(edge-.003f,edge+.003f,.095f,std::max(63*decay,42*press));
        }
    }
    // Direction badges can cross the end caps and lane marks.
    strikeFrame(layout,unit);
    // FX holds, BT holds, FX chips, BT chips. Keep both chips at the
    // same timestamp and expose the underlying FX at the sides of each BT.
    const auto& notes=game.activeChart().notes;
    for (int pass=0;pass<4;++pass)
    {
        const bool fx=pass%2==0, hold=pass<2;
        for (const auto& note:notes)
        {
            if (note.start>now+ahead) break;
            if (note.end<now || note.start<game.firstObjectTime() ||
                (note.lane>=4)!=fx || (note.end>note.start)!=hold) continue;
            const auto hit=preview ? LaneHit{} : game.hits[note.lane];
            const float x=laneX(note.lane), t=std::max(0.f,note.start-now);
            if (hold)
            {
                const float end=std::min(ahead,note.end-now);
                const bool held=hit.held && !t;
                const float width=fx ? .322f : .121f;
                const unsigned tint=fx ? 0xff8319 : 0xffffff;
                // Linear-light blending makes even low alpha quite bright.
                // Leave room for a second hold to brighten independently.
                const uint8_t opacity=fx ? (held ? 122 : 54) : (held ? 104 : 28);
                trackFace(layout,x,width,t,end,tint,Finish::Hold,opacity);
                if (note.start>=now)
                    strip(x,x,width,t,std::min(end,t+.006f*unit),tint);
                if (note.end-now<=ahead)
                    strip(x,x,width,std::max(t,end-.005f*unit),end,tint);
                continue;
            }
            if (note.start==hit.noteTime) continue;
            const float width=fx ? .334f : note.overFx ? .131f : .164f;
            const float depth=(.026f+.012f*t/ahead)*unit;
            trackFace(layout,x,width,t,t+depth,fx ? 0xff9124 : 0xffffff,
                      fx ? Finish::FxChip : Finish::Chip,fx ? 201 : 250);
        }
    }
    // Draw both laser colors over the note faces in either view.
    trails(game,layout,now);
    if (!preview && !counting && !game.settings.arcade) chain(game,layout);
    // Center the white core on the judgment plane, with translucent spill
    // so the laser direction marks stay readable on either side.
    trackFace(layout,0,.96f,-.032f*unit,.032f*unit,0xff7918,Finish::Beam);
    strip(0,0,.96f,-.003f*unit,.003f*unit,ice);
    // A single luminous contact sits across the line, above approaching chips.
    for (int h = 0; h < 2; ++h)
    {
        if (preview || !game.onPath[h]) continue;
        const float x = game.lasers[h];
        Point p = arc ? layout.arc(game.centers[h],x,0) : track(LaneRadius*x,0);
        const float w = arc ? 0.027f : 0.047f;
        const float pulse = 1.f + 0.085f*std::sin(25*now);
        halo(p,w*3.1f,w*2.45f,handColor[h],165);
        halo(p,w*1.65f,w*1.45f,handColor[h],245);
        halo(p,w*2.45f,w*0.14f,ice,235);
        halo(p,w*0.19f,w*1.48f*pulse,ice,190);
        halo(p,w*0.82f*pulse,w*0.71f*pulse,ice,255);
    }
    if (preview) return;
    for (int lane = 0; lane < 6; ++lane)
    {
        const auto& hit = game.hits[lane];
        const float age = std::max(0.f,game.time-hit.time);
        if (hit.rating == Rating::None || (!hit.held && age >= 0.265f)) continue;
        const float x = laneX(lane), w = lane >= 4 ? 0.106f : 0.077f;
        const float phase = hit.held ? std::fmod(age*4,1.f) : age/0.265f;
        // Errors darken back to the lane without a success burst.
        if (hit.rating==Rating::Miss) continue;
        const unsigned color=judgmentTint(hit.rating);
        impact(track(x,0),w*.78f,color,phase,hit.held,hit.rating==Rating::Super);
        if (hit.rating == Rating::Super)
        {
            Point center = track(x,0);
            for (int i=0;i<8;++i)
            {
                const float a = i*0.785398f+0.4f;
                const float reach = w*(0.5f+phase*1.12f);
                Point star{center.x+std::cos(a)*reach,center.y+std::sin(a)*reach,center.z};
                halo(star,w*0.31f,w*0.055f,ice,int(250*(1-phase)));
                halo(star,w*0.056f,w*0.34f,ice,int(175*(1-phase)));
            }
        }
    }
    if (!game.settings.arcade) judgments(game,track(0,0),1);
    if (game.trackingSettings().mode != Mode::Arc && game.trackingSettings().mode != Mode::Point)
        for (int h = 0; h < 2; ++h)
        {
            // Stagger the two pointers below the line so crossings stay legible.
            const float x = LaneRadius*game.lasers[h];
            const float tip = (h ? -.040f : -.021f)*unit;
            const float base = tip-.017f*unit;
            quad(track(x-.041f,base),track(x+.041f,base),track(x+.008f,tip),track(x-.008f,tip),handColor[h]);
            strip(x,x,.009f,base,tip,ice);
        }
    if (!game.settings.arcade && game.roll)
    {
        // Bank the receding track, keeping physical aim and contact points
        // fixed at the strike plane in both eyes.
        const Point pivot=track(0,0);
        const float depth=pivot.z-track(0,ahead).z;
        const float sn=std::sin(game.roll), cs=std::cos(game.roll);
        for (size_t i=field;i<vertices.size();++i)
        {
            auto& p=vertices[i].position;
            const float t=std::clamp((pivot.z-p.z)/depth,0.f,1.f);
            p.y+=t*p.x*sn;
            p.x-=(pivot.z-p.z)*sn*.76f+t*p.x*(1-cs);
        }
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

// Both eyes see the same ribbon in world space.
void Scene::trails(const Game& game, const TrackLayout& layout, float now)
{
    const bool preview = game.page == Page::Speed;
    const bool arc = !preview && !game.settings.arcade && game.trackingSettings().mode == Mode::Arc;
    const float width = arc ? 0.027f : 0.047f;
    const Sweep* captured[2]{};
    Point targets[2];
    // Keep one consistent layer per color. Across coincident runs each
    // ribbon owns half the lane, even when their segment lengths differ.
    const auto& sweeps=game.activeChart().sweeps;
    const float ahead=game.ahead();
    for (int hand=0;hand<2;++hand)
    {
        auto other=sweeps.rbegin();
        for (auto it = sweeps.rbegin(); it != sweeps.rend(); ++it)
        {
            const auto& sweep = *it;
            if (sweep.hand!=hand || sweep.start < game.firstObjectTime()) continue;
            int h = sweep.hand;
            float begin = std::max(0.f,sweep.start-now);
            float end = std::min(ahead,sweep.end-now);
            if (end <= begin) continue;
            auto path = [&](float t) -> Point {
                float x = sweep.at(now+t);
                if (arc) return layout.arc(game.centers[h],x,t);
                return layout.deck(LaneRadius*x,t);
            };
            auto offset = [](Point p, float x, float y) -> Point { return {p.x+x,p.y+y,p.z}; };
            int count = 1+int((end-begin)/ahead*72);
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
                const float mid=now+t+(end-begin)/count*.5f;
                while (other!=sweeps.rend() && (other->hand==h || other->start>mid)) ++other;
                bool shared=false;
                if (other!=sweeps.rend() && other->end>mid && other->start>=game.firstObjectTime())
                {
                    const float x=other->at(mid);
                    const Point peer=arc ? layout.arc(game.centers[1-h],x,mid-now) : layout.deck(LaneRadius*x,mid-now);
                    shared=std::abs(peer.x-(near.x+far.x)*.5f)<.012f && std::abs(peer.y-(near.y+far.y)*.5f)<.012f;
                }
                const float glow = preview ? 0.f : (game.onPath[h] ? 1.f : .65f*game.proximity[h]) *
                                   std::max(0.f,1-t/(ahead*.38f));
                const unsigned hue=h ? 0xff0651 : 0x0085ff;
                const float l=shared && h ? 0 : -w, r=shared && !h ? 0 : w;
                auto band=[&](float a,float b,unsigned color,int alpha) {
                    quad(offset(near,a,0),offset(near,b,0),offset(far,b,0),offset(far,a,0),color,alpha);
                };
                band(l,r,hue,int(110+32*glow));
                band(l,l+w*.13f,handColor[h],238);
                band(r-w*.13f,r,handColor[h],238);
                if (glow>0) band(l+w*.13f,r-w*.13f,ice,int(75*glow));
                for (float sign : {-1.f,1.f})
                {
                    if (shared && (sign>0)!=bool(h)) continue;
                    const float edge=sign*w, outer=edge*(1.32f+.6f*glow);
                    fadeQuad(offset(near,edge,0),offset(far,edge,0),offset(far,outer,0),
                             offset(near,outer,0),hue,int(58+85*glow),0);
                }
                far = near;
            }
            if (!preview && begin == 0)
            {
                if (!game.onPath[h]) continue;
                captured[h] = &sweep;
                targets[h] = far;
            }
        }
    }
    // Composite after both ribbons, but before the strike line.
    // When the hands cross, keep the badges outside the pair of targets.
    const bool crossed = captured[0] && captured[1] && targets[0].x > targets[1].x;
    for (int h = 0; h < 2; ++h)
        if (captured[h]) captureMark(targets[h],width,*captured[h],(h == 1) != crossed,game.trackingSettings().mode);
}

void Scene::hands(const Game& game, Point head, Rotation facing)
{
    for (int h = 0; h < 2; ++h)
    {
        const bool preview = game.page == Page::Ready;
        if (preview && (game.input.optical[h] || !game.handReady(h) || !game.input.positioned[h])) continue;
        const bool active = !preview && game.onPath[h];
        const unsigned color = handColor[h];
        auto hand = game.input.hands[h];
        if (!preview && game.trackingSettings().mode == Mode::Point)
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
            continue;
        }
        const bool arc = game.trackingSettings().mode == Mode::Arc && game.ready();
        if (arc && !preview)
        {
            // Match trace(): each hand's neutral height maps to the same
            // clamped strike line, even with uneven arm heights or reach.
            const TrackLayout layout(game);
            const auto& center = game.centers[h];
            if (active && game.settings.assist) continue;
            hand = layout.deck(hand.x,0);
            hand.y += game.input.hands[h].y-center.y;
        }
        else if (!preview) hand=TrackLayout(game).deck(h ? .528f : -.528f,0);
        // Only menu previews face the viewer. In play each indicator belongs to the track.
        Point p = preview ? rotate(inverse(facing),{hand.x-head.x,hand.y-head.y,hand.z-head.z}) : hand;
        const size_t first = vertices.size();
        // Face the viewer, then transform both eyes' shared geometry back to
        // stage coordinates. A head tilt must not turn a dial edge-on.
        auto faceViewer = [&] {
            for (size_t i = first; i < vertices.size(); ++i)
            {
                Point v = rotate(facing,vertices[i].position);
                vertices[i].position = {head.x+v.x,head.y+v.y,head.z+v.z};
            }
        };
        // In menus the dial follows the physical grip. Shrink it near the
        // headset instead of docking it over the chart or the pointer.
        if (preview)
        {
            if (p.z > -0.10f) continue;
            const float radius = std::min(0.021f,-p.z*0.043f);
            const float angle = game.dialAngle(h);
            ring(p,radius,radius*0.19f,color,186);
            ring({p.x+radius*std::sin(angle),p.y+radius*std::cos(angle),p.z},radius*0.23f,radius*0.23f,ice,240);
            faceViewer();
            continue;
        }
        const float hitGlow = std::max(0.f,1-(game.time-game.hitTime[h])/0.23f);
        ring(p,arc ? 0.019f : 0.026f+0.013f*(active ? 1.f : hitGlow),arc ? 0.0035f : 0.006f,color,190);
        if (!arc)
        {
            halo(p,.038f,.038f,color,active ? 186 : 74);
            float angle = game.dialAngle(h);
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
    }
}

void Scene::draw(const Game& game, Point head, Rotation facing)
{
    vertices.clear();
    if (game.arcadeVisible())
    {
        booth(game.roomTime);
        if (game.page == Page::Playing)
        {
            cabinet(game);
            monitor(game);
            gloves(game,head);
            return;
        }
    }
    else backdrop(game);
    if (game.page == Page::Playing) highway(game);
    else
    {
        const size_t first = vertices.size();
        menu(game);
        // Both eyes project the same stage-space panel. Exclude the backdrop,
        // controller poses and the full-eye fade.
        const auto& layout = game.menuLayout();
        const float z = layout.z(), scale = layout.scale();
        if (z != PanelZ || scale != 1.f)
            for (size_t i = first; i < vertices.size(); ++i)
            {
                auto& p = vertices[i].position;
                if (p.z == PanelZ || vertices[i].finish == Finish::MenuDepth)
                    p = {p.x*scale,p.y*scale,z+(p.z-PanelZ)*scale};
            }
        if (game.arcadeVisible())
        {
            if (game.page==Page::Cabinet) controlDeck(game,0);
            gloves(game,head);
        }
        controllers(game,head);
        if (const auto alpha = game.blackout())
        {
            quad({-1,1,0},{1,1,0},{1,-1,0},{-1,-1,0},0,alpha);
            for (size_t i=vertices.size()-6; i<vertices.size(); ++i) vertices[i].finish = Finish::Blackout;
        }
    }
    if ((game.page == Page::Playing || game.page == Page::Ready) && !game.padLasers()) hands(game,head,facing);
}
}

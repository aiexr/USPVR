#include "Scene.hpp"

namespace vr
{
namespace
{
Point operator+(Point a, Point b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
Point operator-(Point a, Point b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
Point operator*(Point a, float k) { return {a.x*k,a.y*k,a.z*k}; }
float dot(Point a, Point b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
Point cross(Point a, Point b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
Point unit(Point a) { return a*(1.f/std::sqrt(std::max(1.e-10f,dot(a,a)))); }

struct Link
{
    Point start, end, across;
    float width, thickness, taper;
    unsigned color;
    float distance;
};

// Rounded, elliptical sections for both the palm and the finger bones.
// Emit only the visible faces, like the other depth-buffer-free cabinet parts.
void drawLink(std::vector<Vertex>& out, const Link& link, Point head)
{
    const Point axis = unit(link.end-link.start);
    Point normal = unit(cross(axis,link.across));
    if (dot(normal,normal)<.5f) normal = unit(cross(axis,std::abs(axis.y)<.8f ? Point{0,1,0} : Point{1,0,0}));
    const Point across = cross(normal,axis);
    constexpr float k = .70710678f;
    constexpr Point circle[] = {{1,0},{k,k},{0,1},{-k,k},{-1,0},{-k,-k},{0,-1},{k,-k}};
    std::array<Vertex,8> previous{}, ring{};
    const float cap = link.thickness*.86f;
    for (int row=0; row<6; ++row)
    {
        const float end = row<3 ? -1.f : 1.f;
        const float slope = row==0 || row==5 ? end : row==1 || row==4 ? end*k : 0.f;
        const float scale = std::abs(slope)==1 ? 0.f : slope==0 ? 1.f : k;
        const Point center = (row<3 ? link.start : link.end)+axis*(cap*slope);
        for (int i=0; i<8; ++i)
        {
            const auto c = circle[i];
            const float width = row<3 ? link.width*link.taper : link.width;
            const Point p = center + across*(width*c.x*scale) + normal*(link.thickness*c.y*scale);
            const Point n = unit(across*(c.x*scale*link.thickness/width)+normal*(c.y*scale)+axis*slope);
            const float light = .66f+.38f*dot(n,{-.30f,.90f,-.31f});
            auto channel = [&](int shift) { return uint8_t(std::min(255.f,((link.color>>shift)&255)*light+8)); };
            ring[i] = {p,channel(16),channel(8),channel(0),255};
        }
        if (row)
            for (int i=0; i<8; ++i)
            {
                const int j = (i+1)%8;
                const auto &a=previous[i], &b=previous[j], &c=ring[j], &d=ring[i];
                const auto face = cross(c.position-a.position,d.position-b.position);
                if (dot(face,head-a.position)<=0) continue;
                if (row>1) out.insert(out.end(),{a,b,c});
                if (row<5) out.insert(out.end(),{a,c,d});
            }
        previous = ring;
    }
}
}

void Scene::gloves(const Game& game, Point head)
{
    const auto& input = game.input;
    if (!input.optical[0] && !input.optical[1]) return;
    // Fifteen finger segments, a palm and a cuff per hand.
    std::array<Link,34> links;
    int count = 0;
    const bool deck = (game.page==Page::Playing || game.page==Page::Cabinet) && game.settings.fingerPresses;
    for (int h=0; h<2; ++h)
    {
        if (!input.optical[h]) continue;
        const unsigned accent = h ? palette::pink : palette::cyan;
        const auto& fingers = input.fingers[h];
        const Point palm = input.hands[h];
        const Point forward = rotate(input.grips[h],{0,0,-1});
        const Point wrist = input.wrists[h].value_or(palm-forward*.05f);
        Point across = rotate(input.grips[h],{1,0,0});
        Point front = palm+forward*.034f;
        float width = .039f;
        if (fingers[1].base && fingers[4].base)
        {
            across = *fingers[4].base-*fingers[1].base;
            front = (*fingers[1].base+*fingers[4].base)*.5f;
            width = std::clamp(.5f*std::sqrt(dot(across,across))+.009f,.029f,.052f);
        }
        auto link = [&](Point a, Point b, float w, float r, unsigned color, float taper=1.f) {
            const Point delta = (a+b)*.5f-head;
            if (dot(b-a,b-a)<.000001f) return;
            links[count++] = {a,b,across,w,r,taper,color,dot(delta,delta)};
        };
        const Point axis = unit(front-wrist);
        link(wrist,front-axis*.006f,width,.018f,0x455664,.76f);
        link(wrist-axis*.012f,wrist-axis*.006f,width*.79f,.017f,accent);
        for (int i=0; i<5; ++i)
        {
            const auto& finger = fingers[i];
            if (!finger.tip) continue;
            const float r = i==0 ? .0105f : i==4 ? .0075f : .009f;
            const bool pressed = deck && finger.key>=0;
            auto tip = *finger.tip;
            const bool turning=input.contact[h].fingers & (1u<<i);
            if (turning)
            {
                const auto center=ArcadeDeck::knob(h);
                if (std::hypot(tip.x-center.x,tip.z-center.z-game.settings.deckOffset())<ArcadeDeck::Radius)
                    tip.y=std::max(tip.y,center.y+game.settings.elevation()+r);
            }
            else if (deck && std::abs(tip.x)<.297f && tip.z>ArcadeDeck::Back+game.settings.deckOffset() && tip.z<ArcadeDeck::Front+game.settings.deckOffset())
            {
                const float floor = ArcadeDeck::Top+game.settings.elevation() - (pressed ? ArcadeDeck::Stroke : .015f);
                tip.y = std::max(tip.y,floor+r);
                if (tip.y<floor+.12f)
                {
                    auto shadow = [&](float x,float z) -> Point { return {tip.x+x,floor,tip.z+z}; };
                    quad(shadow(-.021f,-.021f),shadow(.021f,-.021f),shadow(.021f,.021f),shadow(-.021f,.021f),
                         pressed ? accent : 0,pressed ? 185 : 90);
                    finishQuad(Finish::Halo);
                }
            }
            auto base = finger.base.value_or(palm);
            auto bend = finger.bend.value_or((base+tip)*.5f);
            auto distal = finger.distal.value_or((bend+tip)*.5f);
            if (pressed || turning)
            {
                bend.y = std::max(bend.y,tip.y);
                distal.y = std::max(distal.y,tip.y);
            }
            link(base,bend,r*1.08f,r,0xdbe6e7);
            link(bend,distal,r,r*.94f,0xb6c8d0);
            link(distal,tip,r*.94f,r*.94f,finger.inferred ? palette::muted : (pressed || turning) ? palette::ice : accent);
        }
    }
    std::sort(links.begin(),links.begin()+count,[](const Link& a,const Link& b){return a.distance>b.distance;});
    for (int i=0; i<count; ++i) drawLink(vertices,links[i],head);
}

void Scene::controllers(const Game& game,Point head)
{
    const auto& in=game.input;
    for (int h=0; h<2; ++h)
    {
        if (!in.tracked[h] || !in.positioned[h] || in.optical[h]) continue;
        auto local=[&](Point p) { return in.hands[h]+rotate(in.grips[h],p); };
        const Point across=rotate(in.grips[h],{1,0,0});
        if (h && in.pointing && in.aimPositioned[h] && !game.gamepad.learning() &&
            game.page!=Page::Metronome && (game.page!=Page::Paused || game.handReady(1)))
        {
            const auto layout=game.menuLayout();
            const Point end={in.cursor.x*layout.scale(),in.cursor.y*layout.scale(),layout.z()};
            const Point start=local({0,.034f,-.034f});
            Point side=unit(cross(end-start,head-start));
            if (dot(side,side)<.5f) side=across;
            for (float sign : {-1.f,1.f})
                fadeQuad(start,end,end+side*(sign*.010f),start+side*(sign*.004f),palette::cyan,148,0);
            const auto w=side*.0013f;
            quad(start-w,start+w,end+w,end-w,palette::ice,228);
        }
        auto part=[&](Point a,Point b,float width,float depth,unsigned color) {
            drawLink(vertices,{local(a),local(b),across,width,depth,.9f,color,0},head);
        };
        const unsigned accent=h ? palette::pink : palette::cyan;
        const float sign=h ? 1.f : -1.f;
        part({0,-.066f,.030f},{0,.021f,-.006f},.021f,.022f,0xd5dfe4);
        part({0,.002f,-.029f},{0,.028f,-.026f},.015f,.009f,0x25353b);
        part({0,.019f,-.005f},{0,.031f,-.009f},.041f,.033f,0xe2eaee);
        part({0,.036f,-.009f},{0,.043f,-.006f},.038f,.027f,0x132428);
        part({-.014f*sign,.057f,-.013f},{-.014f*sign,.066f,-.010f},.011f,.009f,0x3e5158);
        for (float i : {-1.f,1.f})
            part({(.014f-i*.004f)*sign,.059f,-.008f+i*.010f},
                 {(.014f-i*.004f)*sign,.063f,-.006f+i*.010f},.006f,.005f,accent);
    }
}
}

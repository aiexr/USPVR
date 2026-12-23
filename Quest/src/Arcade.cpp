#include "Scene.hpp"
#include <algorithm>
#include <cmath>

namespace vr
{
namespace
{
constexpr unsigned dark=0x101315, blue=palette::cyan, rose=palette::pink, white=palette::ice, warm=0xffde88;
constexpr unsigned shell=0xe2dfd2, steel=0x8e9ba1, graphite=0x242b30, gasket=0x090d11;
}

// Native adaptation of WashingVR's procedural booth. Paint distant layers first,
// including the side and rear windows so the room holds up when looking around.
void Scene::booth(float seconds)
{
    for (int wall = 0; wall < 4; ++wall)
    {
        auto p = [wall](float x, float y, float z) -> Point {
            switch (wall)
            {
            case 0: return {x,y,-z};
            case 1: return {z,y,x};
            case 2: return {-x,y,z};
            default: return {-z,y,-x};
            }
        };
        auto slab = [&](float x,float y,float z,float w,float h,unsigned color,int opacity=255) {
            quad(p(x-w/2,y+h/2,z),p(x+w/2,y+h/2,z),p(x+w/2,y-h/2,z),p(x-w/2,y-h/2,z),color,opacity);
        };
        slab(0,0,16,32,32,white);
        for (size_t i=vertices.size()-6;i<vertices.size();++i) vertices[i].finish=Finish::Sky;
        for(int i=0;i<124;++i)
        {
            const float x=0.16f*((i*53+wall*17)%199-99);
            const float y=0.075f*((i*37+wall*61)%157);
            const float d=0.012f+(i%7)*0.004f;
            slab(x,y,16,d,d,white,110+int(80*std::sin(seconds*.72f+i)));
        }
        if (wall==0)
        {
            // Split the tilted rings so the back half passes behind the moon.
            constexpr Point c{9.12f,1.34f,-12.f};
            constexpr float radius=1.29f;
            auto orbit=[&](float a,float r) -> Point {
                const float u=r*std::cos(a), v=r*.21f*std::sin(a);
                return {c.x+.94f*u-.33f*v,c.y+.33f*u+.94f*v,c.z};
            };
            for(int half=0;half<2;++half)
            {
                for(int j=0;j<48;++j)
                {
                    float a=(j+48*half)*.06544985f, b=a+.06544985f;
                    for (float r : {2.03f,2.32f,2.63f})
                    {
                        const float width=r>2.5f ? .04f : .21f;
                        quad(orbit(a,r),orbit(a,r+width),orbit(b,r+width),orbit(b,r),warm,r<2.1f ? 70 : 167);
                    }
                }
                if (!half)
                {
                    slab(c.x,c.y,-c.z,radius*2,radius*2,white);
                    surface(vertices.size()-6,c.x,c.y,radius*2,radius*2,Finish::Moon);
                }
            }
            const Point sun{-10.36f,-1.84f,-14.f};
            halo(sun,6,5,0xff933f,146);
            halo(sun,6,.09f,warm,196);
            halo(sun,1.3f,1.3f,white,243);
        }
    }
    constexpr float span = 2.15f;
    quad({-span,1.23f,-span},{span,1.23f,-span},{span,1.23f,span},{-span,1.23f,span},0x0a1016);
    deck(span);
    for (int wall=0;wall<4;++wall)
    {
        bool side = wall%2;
        float sign = wall < 2 ? 1 : -1;
        auto bar = [&](float x,float y,float w,float h,unsigned color,int a=255) {
            auto v = [&](float u,float t) -> Point {
                return side ? Point{span*sign,t,u} : Point{u,t,-span*sign};
            };
            quad(v(x-w/2,y+h/2),v(x+w/2,y+h/2),v(x+w/2,y-h/2),v(x-w/2,y-h/2),color,a);
            if (a==255 && h>.06f)
                for(size_t i=vertices.size()-6;i<vertices.size();++i) vertices[i].finish=Finish::Hull;
        };
        bar(0,-1.24f,4.3f,.78f,0x151f26);
        bar(0,-.91f,4.3f,.21f,0x334650);
        bar(0,-.86f,4.3f,.035f,0x86979c);
        bar(0,-.79f,4.3f,.05f,dark);
        bar(0,-.785f,4.3f,.012f,warm);
        bar(0,1.05f,4.3f,.42f,0x172027);
        bar(0,.875f,4.3f,.082f,0x586a71);
        for (float signX : {-1.f,1.f})
        {
            const float x=signX*2.025f;
            bar(x,-.19f,.25f,2.85f,0x0e1418);
            bar(x,-.19f,.15f,2.85f,0x374851);
            bar(x,-.19f,.035f,2.85f,0x172027);
            for (float end : {-1.f,1.f})
            {
                auto corner=[&](float u,float v) -> Point {
                    const float a=signX*(1.95f-u), b=end*(.86f-v);
                    return side ? Point{span*sign,b,a} : Point{a,b,-span*sign};
                };
                quad(corner(0,0),corner(.46f,0),corner(0,.46f),corner(0,0),0x26343a);
                quad(corner(.47f,0),corner(.51f,0),corner(0,.51f),corner(0,.47f),0x849ca0);
                for(int i=0;i<4;++i)
                {
                    float u=.05f+i*.071f;
                    quad(corner(u,.047f),corner(u+.038f,.047f),corner(u+.096f,.123f),corner(u+.058f,.123f),warm);
                }
            }
            bar(x*.48f,1.024f,1.58f,.14f,dark);
            bar(x*.48f,1.024f,1.44f,.043f,warm);
            bar(x*.48f,1.024f,1.4f,.02f,white);
            for(int i=1;i<=5;++i) bar(x*.48f,1.024f,1.47f+i*.04f,.042f+i*.06f,warm,10);
        }
    }
}

// A folded edge around a flat face. The same profile faces forward on the
// monitor housing and upward on the controls. Dimensions are in metres.
void Scene::cabinetPanel(Point center,float w,float h,float cut,float rise,
                         unsigned color,Finish finish,bool horizontal)
{
    const float x=w*.5f, y=h*.5f;
    auto point = [&](float u,float v,float lift) -> Point {
        return horizontal ? Point{center.x+u,center.y+lift,center.z-v}
                          : Point{center.x+u,center.y+v,center.z+lift};
    };
    auto outline = [&](float inset,float lift) {
        const float a=x-inset,b=y-inset,c=cut-.5f*inset;
        return std::array<Point,8>{point(-a+c,b,lift),point(a-c,b,lift),
            point(a,b-c,lift),point(a,-b+c,lift),point(a-c,-b,lift),point(-a+c,-b,lift),
            point(-a,-b+c,lift),point(-a,b-c,lift)};
    };
    const bool key=finish==Finish::KeyLens;
    const float inset=key ? .003f : std::min(rise,cut);
    auto face=outline(inset,rise);
    if (rise>0)
    {
        auto base=outline(0,0);
        if (key)
        {
            // A vertical skirt slides through the socket. The crown keeps
            // the same profile throughout the stroke, including at bottom-out.
            auto shoulder=outline(0,rise-inset);
            for (int i=0;i<8;++i)
            {
                const int j=(i+1)%8;
                quad(base[i],base[j],shoulder[j],shoulder[i],color);
                finishQuad(Finish::KeySkirt,(base[i].x-center.x)/x,(base[j].x-center.x)/x);
            }
            base=shoulder;
        }
        constexpr float shade[]={1.19f,.93f,.62f,.47f,.34f,.45f,.57f,1.09f};
        for(int i=0;i<8;++i)
        {
            const int j=(i+1)%8;
            const float light=key ? .67f+.43f*shade[i] : shade[i];
            auto channel=[&](int shift) { return unsigned(std::min(255.f,((color>>shift)&255)*light)); };
            quad(base[i],base[j],face[j],face[i],(channel(16)<<16)|(channel(8)<<8)|channel(0));
        }
    }
    const size_t first=vertices.size();
    quad(face[0],face[1],face[4],face[5],color);
    quad(face[1],face[2],face[3],face[4],color);
    quad(face[0],face[5],face[6],face[7],color);
    for(size_t i=first;i<vertices.size();++i)
    {
        auto& v=vertices[i];
        v.u=-2.f+(v.position.x-center.x)/(x-inset);
        v.v=(horizontal ? center.z-v.position.z : v.position.y-center.y)/(y-inset);
        v.finish=finish;
        // Opaque key lenses use alpha for the height-to-width ratio.
        if (key) v.a=uint8_t(std::round(255*(y-inset)/(x-inset)));
    }
}

void Scene::cabinet(const Game& game)
{
    // Metres relative to the calibrated eye. Screen and control deck have independent reach.
    const float z=game.settings.monitorZ();
    const auto& grid=game.activeChart().grid;
    const auto next=std::upper_bound(grid.begin(),grid.end(),game.time);
    const float beat=next==grid.begin() ? 0.f : std::exp(-10.f*(game.time-*std::prev(next)));
    auto panel=[&](float x,float y,float depth,float w,float h,float cut,float edge,unsigned c) {
        cabinetPanel({x,y,depth},w,h,cut,edge,c,Finish::Casing,false);
    };
    panel(0,-.97f,z-.06f,.62f,1.30f,.052f,.02f,graphite);
    panel(0,-1.55f,z+.13f,.72f,.14f,.024f,.012f,steel);
    panel(0,-1.55f,z+.142f,.68f,.086f,.013f,.006f,gasket);

    // The speaker baffles and monitor share a single outer shell. Recessed
    // light guides indicate the left and right hand without crossing the glass.
    panel(0,0,z-.06f,1.211f,1.322f,.085f,.030f,graphite);
    panel(0,0,z-.03f,1.181f,1.292f,.077f,.019f,shell);
    for(int s : {-1,1})
    {
        const float x=.423f*s;
        const unsigned color=s<0 ? blue : rose;
        const bool tracking=game.onPath[s>0];
        panel(x,-.014f,z-.011f,.227f,1.103f,.059f,.006f,steel);
        panel(x,-.014f,z-.005f,.211f,1.089f,.056f,.005f,gasket);
        panel(x,-.014f,z,.189f,1.067f,.052f,.004f,graphite);
        const float power=.28f+.19f*beat+(tracking ? .36f : 0.f);
        const float led=x-.035f*s;
        panel(led,0,z+.004f,.043f,.588f,.017f,.004f,gasket);
        quad({led-.034f,-.293f,z+.009f},{led+.034f,-.293f,z+.009f},
             {led+.034f,.293f,z+.009f},{led-.034f,.293f,z+.009f},color,uint8_t(power*255));
        finishQuad(Finish::LightGuide);
        for(int j=0;j<12;++j)
        {
            const float slot=x+.037f*s;
            const float y=.214f-.039f*j;
            quad({slot-.020f,y,z+.005f},{slot+.020f,y,z+.005f},
                 {slot+.020f,y+.009f,z+.005f},{slot-.020f,y+.009f,z+.005f},gasket);
        }
        for(int t : {-1,1})
        {
            // Alpha controls the recessed light ring, not the speaker cone.
            const float y=t>0 ? .411f : -.420f;
            const float r=t>0 ? .108f : .133f;
            const float depth=z+.012f;
            quad({x-r,y+r,depth},{x+r,y+r,depth},{x+r,y-r,depth},{x-r,y-r,depth},
                 color,uint8_t(power*255));
            surface(vertices.size()-6,x,y,2*r,2*r,Finish::Speaker);
        }
    }
    panel(0,0,z-.012f,.611f,1.041f,.033f,.01f,steel);
    panel(0,0,z-.002f,.593f,1.022f,.027f,.009f,gasket);
    panel(0,0,z+.007f,.559f,.978f,.013f,.002f,graphite);
    panel(0,0,z+.009f,.536f,.952f,0,0,gasket);
    text(0,.561f,.055f,"USP VR",graphite,z-.010f);

    controlDeck(game,beat);
}

void Scene::controlDeck(const Game& game,float beat)
{
    const float z=game.settings.monitorZ();
    const float lift=game.settings.elevation();
    constexpr float front=ArcadeDeck::Front, back=ArcadeDeck::Back, y=ArcadeDeck::Height;
    const float shift=game.settings.deckOffset();
    // Keep this inset flush with the slope at every screen distance.
    auto fascia=[&](float x,float t) -> Point {
        return {x,-.514f+(y+lift+.514f)*t,z+.012f+(back+shift-z-.012f)*t};
    };
    auto band=[&](float halfWidth,float from,float to,unsigned color,Finish finish=Finish::Casing) {
        quad(fascia(-halfWidth,from),fascia(halfWidth,from),fascia(halfWidth,to),fascia(-halfWidth,to),color);
        finishQuad(finish);
    };
    band(.33f,0,1,graphite);
    band(.318f,.03f,1,shell);
    band(.294f,.13f,.89f,gasket);
    // Match the vertical hole pitch to the horizontal pitch as the screen moves.
    const float slopeLength=std::hypot(y+lift+.514f,back+shift-z-.012f);
    band(.288f,.16f,.86f,0x31383c,Finish::Grille);
    for(size_t i=vertices.size()-6;i<vertices.size();++i)
        vertices[i].v*=.70f*slopeLength/.576f;

    // Size the inlay in metres along the angled fascia.
    const float inlay=.036f/slopeLength;
    auto emblem=[&](float u,float v) { return fascia(.036f*u,.51f-inlay*v); };
    auto orbit=[&](float angle,float radius) {
        float a=std::cos(angle)*radius, b=std::sin(angle)*radius*.23f;
        return emblem(.94f*a-.34f*b,.34f*a+.94f*b);
    };
    constexpr float step=3.14159265f/24;
    // Set the same banded planet seen through the window into the grille.
    quad(emblem(-1.9f,-1.75f),emblem(1.9f,-1.75f),emblem(1.9f,1.45f),emblem(-1.9f,1.45f),0,240);
    finishQuad(Finish::Halo);
    auto halfRing=[&](int start) {
        for(int i=start;i<start+24;++i)
        {
            const float a=i*step, b=a+step;
            const unsigned metal=std::cos(3*a)>.55f ? white : shell;
            quad(orbit(a,1.23f),orbit(a,1.63f),orbit(b,1.63f),orbit(b,1.23f),gasket);
            quad(orbit(a,1.27f),orbit(a,1.56f),orbit(b,1.56f),orbit(b,1.27f),metal);
        }
    };
    halfRing(0);
    quad(emblem(-1,-1),emblem(1,-1),emblem(1,1),emblem(-1,1),white);
    finishQuad(Finish::Moon);
    halfRing(24);

    // Raised deck, wrist rail and replaceable control plate.
    const auto first=vertices.size();
    const float mid=(front+back)/2;
    cabinetPanel({0,y-.065f,front-.018f},.642f,.111f,.014f,.012f,graphite,Finish::Casing,false);
    cabinetPanel({0,y-.037f,front-.008f},.635f,.057f,.012f,.006f,shell,Finish::Casing,false);
    auto deckPart=[&](float x,float depth,float lift,float w,float d,float cut,float edge,unsigned c) {
        cabinetPanel({x,y+lift,depth},w,d,cut,edge,c,Finish::Casing,true);
    };
    deckPart(0,mid,-.014f,.668f,front-back,.029f,.014f,shell);
    deckPart(0,mid-.007f,0,.607f,.269f,.022f,.003f,gasket);
    cabinetPanel({0,y+.003f,mid-.007f},.593f,.259f,.018f,.002f,0x38454d,Finish::ControlPlate,true);

    // Inlaid hand guides run from the encoders to their two BT keys.
    for (int side : {-1,1})
    {
        auto mark=[&](float x,float v) -> Point { return {side*x,y+.005f,v}; };
        const auto color=side<0 ? blue : rose;
        quad(mark(.014f,-.579f),mark(.145f,-.579f),mark(.144f,-.576f),mark(.014f,-.576f),color,160);
        quad(mark(.145f,-.579f),mark(.168f,-.602f),mark(.168f,-.598f),mark(.144f,-.576f),color,160);
    }
    auto button=[&](ArcadeDeck::Key key,unsigned tint,float travel) {
        const auto [x,depth,w,d]=key;
        // Shallow pressed-steel bezel around a dark rubber insert.
        const float l=x-w*.5f-.023f, r=x+w*.5f+.023f;
        const float b=depth-d*.5f-.008f, f=depth+d*.5f+.034f;
        quad({l,y+.005f,b},{r,y+.005f,b},{r,y+.005f,f},{l,y+.005f,f},0,210);
        finishQuad(Finish::Halo);
        if (travel>0)
        {
            quad({l,y+.005f,b},{r,y+.005f,b},{r,y+.005f,f},{l,y+.005f,f},tint,uint8_t(130*travel));
            finishQuad(Finish::Halo);
        }
        deckPart(x,depth,.005f,w+.016f,d+.016f,.009f,.002f,graphite);
        deckPart(x,depth,.007f,w+.014f,d+.014f,.008f,.0015f,steel);
        deckPart(x,depth,.0085f,w+.008f,d+.008f,.006f,.0015f,gasket);
        const float rise=ArcadeDeck::Top-y-.010f-ArcadeDeck::Stroke*travel*travel;
        cabinetPanel({x,y+.010f,depth},w,d,.006f,rise,tint,Finish::KeyLens,true);
    };
    constexpr auto pause=ArcadeDeck::key(ArcadeDeck::Pause);
    button(pause,0xffb53d,0);
    auto symbol=[&](float u,float v) -> Point { return {u,ArcadeDeck::Top+.0002f,pause.z+v}; };
    quad(symbol(-.004f,-.006f),symbol(.006f,0),symbol(-.004f,.006f),symbol(-.004f,.006f),graphite);
    for(int i=0;i<6;++i)
    {
        const bool fx=i>=4;
        const auto key=ArcadeDeck::key(i);
        const unsigned idle=fx ? 0xff8526 : 0xd4e4ed;
        const float travel=game.page==Page::Playing ? game.keyTravel[i] : 0;
        const unsigned lit=fx ? 0xff2818 : 0x146aff;
        auto channel=[&](int shift) {
            return unsigned(((idle>>shift)&255)*(1-travel)+((lit>>shift)&255)*travel);
        };
        button(key,(channel(16)<<16)|(channel(8)<<8)|channel(0),travel);
    }
    for(int s : {-1,1})
    {
        const auto center=ArcadeDeck::knob(s>0);
        const float x=center.x, depth=center.z;
        const unsigned c=s<0 ? blue : rose;
        const bool active=game.onPath[s>0] || game.input.contact[s>0].fingers;
        auto pool=[&](float u,float v) -> Point { return {x+u,y+.005f,depth+v}; };
        quad(pool(-.078f,-.064f),pool(.078f,-.064f),pool(.078f,.064f),pool(-.078f,.064f),
             c,active ? 170 : 43);
        finishQuad(Finish::Halo);
        constexpr float r=.054f;
        quad(pool(-r,-r),pool(r,-r),pool(r,r),pool(-r,r),steel);
        finishQuad(Finish::Socket);
        for(float v : {-.626f,-.423f})
        {
            constexpr float head=.006f;
            const float u=.264f*s;
            quad({u-head,y+.005f,v-head},{u+head,y+.005f,v-head},
                 {u+head,y+.005f,v+head},{u-head,y+.005f,v+head},steel);
            finishQuad(Finish::Fastener);
        }
        const uint8_t power=active ? 255 : uint8_t(66+34*beat);

        constexpr float radius=ArcadeDeck::Radius, height=ArcadeDeck::Cap;
        // Paint the rear half first. Interpolate the horizontal component
        // of the cylinder normal for continuous reflections around the grip.
        constexpr int segments=48;
        auto rim = [&](int j) -> Point {
            const float a=j*(6.2831853f/segments);
            return {x+radius*std::cos(a),y+.006f,depth+radius*std::sin(a)};
        };
        Point a=rim(-segments/2);
        for(int j=1-segments/2;j<=segments/2;++j)
        {
            Point b=rim(j);
            quad(a,b,{b.x,y+height,b.z},{a.x,y+height,a.z},c,power);
            finishQuad(Finish::DialSide,(a.x-x)/radius,(b.x-x)/radius);
            a=b;
        }
        quad({x-radius,y+height,depth-radius},{x+radius,y+height,depth-radius},
             {x+radius,y+height,depth+radius},{x-radius,y+height,depth+radius},c,power);
        finishQuad(Finish::DialCap);
        const float angle=game.dialAngle(s>0);
        auto tick = [&](float d,float w) -> Point {
            return {x+d*std::sin(angle)+w*std::cos(angle), y+height+.001f,
                    depth-d*std::cos(angle)+w*std::sin(angle)};
        };
        quad(tick(.010f,-.003f),tick(.036f,-.003f),tick(.036f,.003f),tick(.010f,.003f),white);
    }
    for (size_t i=first;i<vertices.size();++i)
    {
        vertices[i].position.z+=shift;
        vertices[i].position.y+=lift;
    }
}

// Project the same judged notes once, from a fixed virtual camera. All pixels
// land on the glass before OpenXR applies either eye transform.
void Scene::monitor(const Game& game)
{
    const float z = game.settings.monitorZ();
    const TrackLayout layout(game);
    const Point near = layout.deck(0,0), far = layout.deck(0,game.ahead());
    const float height = 0.56f + game.settings.tilt*0.007f;
    const float slope = (far.y-near.y)/(far.z-near.z);
    const float strike = MonitorStrike + (game.trackingSettings().strikeY()-StrikeY)*MonitorScale;
    // Roll only the contents of the glass. The cabinet, score and rate stay level.
    const float sn=std::sin(game.roll),cs=std::cos(game.roll);
    auto bank=[&](Point p) -> Point {
        const float y=p.y-strike;
        return {std::clamp(p.x*cs-y*sn,-.267f,.267f),
                std::clamp(strike+p.x*sn+y*cs,-.475f,.475f),z};
    };
    auto project = [&](Point p) -> Point {
        const float factor = near.z/p.z;
        const float t = (1-factor)/(1-near.z/far.z);
        const float lift = p.y-near.y-slope*(p.z-near.z);
        return bank({MonitorScale*p.x*factor,strike+height*t+MonitorScale*lift*factor,z});
    };
    halo({0,0.18f,z},0.255f,0.24f,0x4e676e,195);
    for (int side : {-1,1})
    {
        for(int j=0;j<14;++j)
        {
            float t=std::fmod(j+std::max(game.time,0.f)*5.f,14.f)/14.f;
            auto v = [&](float u,float d) -> Point {
                return {side*(0.09f+0.17f*u),0.20f-u*(0.39f+d),z};
            };
            quad(v(t*t,0),v(t*t,0.025f),v(t,0.025f),v(t,0),side<0 ? blue : rose,60);
        }
    }
    size_t first = vertices.size();
    highway(game);
    for (size_t i=first;i<vertices.size();++i)
        vertices[i].position = project(vertices[i].position);

    const auto mode = game.trackingSettings().mode;
    for(int h=0;h<2;++h)
    {
        if(mode!=Mode::Arc && mode!=Mode::Point) continue;
        Point cursor = mode==Mode::Arc ? game.input.hands[h] : game.input.aim[h];
        if (mode==Mode::Arc)
        {
            cursor=layout.deck(LaneRadius*game.dial[h],0);
        }
        if(cursor.z==0) continue;
        if(game.onPath[h] && game.settings.assist)
            cursor=layout.deck(LaneRadius*game.lasers[h],0);
        ring(project(cursor),0.016f,0.005f,h ? rose : blue,255);
    }

    first = vertices.size();
    if (game.tutorial) tutorialCaption(game);
    else
    {
        // Song strip, speed and score sit above the vanishing point.
        bezel(0,1.216f,1.475f,0.203f,0.045f,0x2b3033,0x86bbd1);
        cover(-0.621f,1.217f,0.176f,game.activeChart().song);
        menuText(-0.484f,1.25f,0.064f,game.activeChart().song.title,white,0.35f,0);
        menuText(0.65f,1.25f,0.043f,game.practice ? "Practice "+std::to_string(game.practiceRate)+"%" : game.activeChart().song.artist,0xa9c9df,0.69f,1);
        const float progress = std::clamp(game.time/game.activeChart().duration,0.f,1.f);
        rect(0.081f,1.164f,1.14f,0.018f,dark);
        if (progress>0) rect(-0.489f+progress*0.57f,1.164f,1.14f*progress,0.018f,blue);

        bezel(-0.499f,0.951f,0.471f,0.185f,0.032f,0x2b3033,0x86bbd1);
        menuText(-0.679f,0.989f,0.041f,"BPM",white,0.156f,0);
        menuText(-0.315f,0.989f,0.046f,std::to_string(game.activeChart().bpmAt(game.time)*game.playbackRate()/100),blue,0.17f,1);
        menuText(-0.688f,0.913f,0.039f,"SPEED",white,0.169f,0);
        menuText(-0.304f,0.913f,0.043f,Game::speedLabel(game.noteSpeed()),blue,0.174f,1);
        if (game.speedFeedback>0)
            menuText(-.5f,.754f,.069f,"SPEED   "+Game::speedLabel(game.noteSpeed()),warm,.47f);
        bezel(0.385f,0.935f,0.697f,0.171f,0.042f,0x2b3033,white);
        plate(0.208f,1.038f,0.268f,0.063f,0.022f,white);
        text(0.208f,1.038f,0.038f,"SCORE",dark);
        rect(0.52f,1.039f,0.334f,0.011f,rose);
        menuText(0.659f,0.931f,0.086f,std::to_string(100000000+game.score.points).substr(1),white,0.555f,1);

        // Keep all 20 cells and the 70% clear marker outside the playing lanes.
        constexpr float x=0.675f, bottom=-0.56f, height=1.085f;
        const float rate=std::clamp(game.score.gauge,0.f,1.f);
        bezel(0.601f,0.636f,0.265f,0.154f,0.031f,0x2b3033,0x86bbd1);
        text(0.601f,0.673f,0.035f,"RATE",white);
        text(0.601f,0.606f,0.047f,std::to_string(int(rate*100))+"%",rate>=0.7f ? rose : blue);
        plate(x,bottom+height/2,0.099f,height+0.055f,0.029f,white);
        rect(x,bottom+height/2,0.077f,height+0.018f,dark);
        for (int i=0;i<20;++i)
        {
            float base=bottom+i*height/20, cell=height/20-0.005f;
            float fill=cell*std::clamp(rate*20-i,0.f,1.f);
            rect(x,base+cell/2,0.056f,cell,0x383f42);
            if (fill>0) rect(x,base+fill/2,0.056f,fill,i<14 ? blue : rose);
        }
        rect(x,bottom+height*0.7f,0.135f,0.012f,white);
    }
    if (game.centerFeedback>0) centerNotice(game,game.tutorial ? 0.315f : 0.73f);
    for(size_t i=first;i<vertices.size();++i)
    {
        auto& p=vertices[i].position;
        p={p.x*0.345f,(game.tutorial ? 0.203f : 0.f)+p.y*0.345f,z};
    }
    if(game.time>=game.countInStart()+CountInDuration || game.score.last!=Rating::None)
    {
        const auto& score = game.score;
        const float y=game.settings.chainHeight*.074f;
        text(0,y+0.022f,0.016f,"CHAIN",white,z);
        text(0,y-0.009f,0.032f,std::to_string(score.combo),white,z);
        first=vertices.size();
        judgments(game,{0,strike,z},MonitorScale);
        for (size_t i=first;i<vertices.size();++i) vertices[i].position=bank(vertices[i].position);
    }
    else if (!game.activeChart().notes.empty())
    {
        first=vertices.size();
        countIn(game);
        for(size_t i=first;i<vertices.size();++i)
        {
            auto& p=vertices[i].position;
            p={p.x*0.47f,p.y*0.47f-0.22f,z};
        }
    }
}
}

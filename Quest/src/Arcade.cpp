#include "Scene.hpp"
#include <algorithm>
#include <cmath>

namespace vr
{
namespace
{
constexpr unsigned dark = 0x101315, blue = 0x55efff, rose = 0xff568d, white = 0xf1ffff, warm = 0xffde88;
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

void Scene::cabinet(const Game& game)
{
    // Metres relative to the calibrated eye. The raised side panels frame a
    // 43-inch portrait display. Keep the controls below its bottom edge.
    const float z = game.settings.monitorZ();
    // Decay from the most recent grid beat, including tempo changes and
    // practice seeks. Use chart time so the cabinet follows playback rate.
    const auto& grid=game.activeChart().grid;
    const auto next=std::upper_bound(grid.begin(),grid.end(),game.time);
    const float beat=next==grid.begin() ? 0.f : std::exp(-10.f*(game.time-*std::prev(next)));
    auto plate3 = [&](float x,float y,float depth,float w,float h,unsigned color) {
        quad({x-w/2,y+h/2,depth},{x+w/2,y+h/2,depth},
             {x+w/2,y-h/2,depth},{x-w/2,y-h/2,depth},color);
    };
    plate3(0,-0.46f,z-0.03f,0.69f,2.28f,0x1c2123);
    plate3(0,-1.54f,z+0.21f,0.74f,0.16f,0x344665);
    plate3(0,-1.53f,z+0.21f,0.69f,0.022f,blue);
    for(int s : {-1,1})
    {
        unsigned color = s<0 ? blue : rose;
        auto blade = [&](float x,float y,float width,float u,float v,float end,unsigned c) {
            quad({s*x,y,z},{s*(x+width),y,z},{s*(u+end),v,z},{s*u,v,z},c);
            for(size_t i=vertices.size()-6;i<vertices.size();++i) vertices[i].finish=Finish::Hull;
        };
        blade(0.29f,0.55f,0.255f,0.29f,-0.56f,0.152f,0x18223d);
        blade(0.31f,0.35f,0.20f,0.31f,-0.44f,0.103f,0x42708c);
        blade(0.32f,0.335f,0.169f,0.32f,-0.39f,0.035f,color);
        blade(0.32f,0.335f,0.104f,0.32f,-0.39f,0.015f,white);
        blade(0.348f,0.258f,0.110f,0.34f,-0.30f,0.008f,0x15416d);
        blade(0.045f,-1.47f,0.045f,0.19f,-0.72f,0.098f,color);
        for(int j=0;j<16;++j)
        {
            const float y = 0.211f-j*0.035f;
            plate3(s*(0.432f-j*0.005f),y,z,0.063f-j*0.003f,0.011f,
                   (j+int(game.time*12))%8<3 ? white : color);
        }
        for(float y : {0.477f,-0.49f})
        {
            // Alpha controls LED brightness. The speaker cone and housing
            // stay opaque between beats.
            const float x=s*.426f, depth=z+.019f;
            constexpr float r=.176f;
            quad({x-r,y+r,depth},{x+r,y+r,depth},{x+r,y-r,depth},{x-r,y-r,depth},
                 color,uint8_t(130+beat*90+(game.onPath[s>0] ? 35 : 0)));
            surface(vertices.size()-6,x,y,2*r,2*r,Finish::Speaker);
        }
    }
    size_t first=vertices.size();
    bezel(0,0.597f,0.774f,0.196f,0.064f,0x183454,white);
    for (int s : {-1,1}) for (int i=0;i<3;++i)
    {
        float x=s*(0.19f+i*0.043f);
        quad({x,0.55f,PanelZ},{x+s*0.026f,0.55f,PanelZ},{x+s*0.077f,0.65f,PanelZ},
             {x+s*0.051f,0.65f,PanelZ},i==1 ? white : s<0 ? blue : rose);
    }
    text(0,0.596f,0.075f,"USP VR",white);
    for(size_t i=first;i<vertices.size();++i) vertices[i].position.z=z+0.034f;
    plate3(0,0,z,0.604f,1.012f,0x66869c);
    plate3(0,0,z,0.596f,1.006f,0x0b1224);
    plate3(0,0,z,0.536f,0.952f,0x0b0d0f);

    // The screen slides above a fixed deck. Only the fascia behind it changes depth.
    constexpr float front=-0.37f, back=-0.662f, y=-0.70f;
    const float fascia = (z+back)/2;
    quad({-0.31f,-0.51f,z},{0.31f,-0.51f,z},{0.31f,y,back},{-0.31f,y,back},0x1c2945);
    // Backlit bars follow the beat and brighten independently on hits.
    for (int side : {-1,1})
    {
        const unsigned accent = side < 0 ? blue : rose;
        const int h = side > 0;
        for (int j=0;j<19;++j)
        {
            float x = side*(0.016f+j*0.012f);
            float height = 0.013f+0.025f*(1+std::sin(0.83f*j+game.time*6.f))*
                           (game.onPath[h] ? 1.5f : 0.35f+beat);
            plate3(x,-0.613f,fascia,0.007f,0.092f,0x17191b);
            plate3(x,-0.659f+height/2,fascia,0.007f,height,accent);
        }
    }
    plate3(0,y-0.053f,front,0.64f,0.106f,0x1b2023);
    plate3(0,y-0.021f,front,0.64f,0.008f,rose);
    auto key = [&](float x,float depth,float w,float d,unsigned color,int alpha=255) {
        quad({x-w/2,y,depth-d/2},{x+w/2,y,depth-d/2},{x+w/2,y,depth+d/2},{x-w/2,y,depth+d/2},color,alpha);
    };
    key(0,(front+back)/2,0.64f,front-back,0x435876);
    key(0,(front+back)/2,0.556f,front-back-0.016f,0x15213b);
    for (int s : {-1,1})
    {
        const unsigned color = s<0 ? blue : rose;
        key(0.29f*s,(front+back)/2,0.004f,front-back-0.011f,color);
        for (int j=0;j<7;++j)
        {
            float x = s*(0.172f+j*0.013f), u = front-0.026f, v = u-0.164f;
            quad({x,y,u},{x+s*0.006f,y,u},{x+s*0.029f,y,v},{x+s*0.023f,y,v},color,j%3 ? 52 : 195);
        }
        key(0.20f*s,back+0.064f,0.123f,0.116f,0x344565);
        // Keep the pool of reflected light on the horizontal deck, behind the buttons.
        key(.203f*s,back+.075f,.21f,.15f,color,game.onPath[s>0] ? 204 : 80);
        finishQuad(Finish::Halo);
    }
    key(0,back+0.049f,0.082f,0.065f,0x344565);
    key(0,back+0.049f,0.066f,0.049f,blue);
    for(int i=0;i<6;++i)
    {
        const float x=i<4 ? (i-1.5f)*0.081f : (i-4.5f)*0.165f;
        const float depth=front-(i<4 ? 0.156f : 0.073f), w=i<4 ? 0.064f : 0.115f, d=i<4 ? 0.064f : 0.04f;
        key(x,depth,w+0.015f,d+0.015f,0x667e93);
        key(x,depth,w+0.009f,d+0.009f,dark);
        key(x,depth,w,d,game.buttons[i] ? (x<0 ? blue : rose) : i<4 ? white : 0xff9923);
    }
    for(int s : {-1,1})
    {
        const float x=0.203f*s, depth=back+0.064f;
        const unsigned c=s<0 ? blue : rose;
        const bool active=game.onPath[s>0];
        const uint8_t power=active ? 255 : uint8_t(118+38*beat);

        constexpr float radius=.044f, height=.057f;
        // Paint the rear half first. Interpolate the horizontal component
        // of the cylinder normal for continuous reflections around the grip.
        constexpr int segments=48;
        auto rim = [&](int j) -> Point {
            const float a=j*(6.2831853f/segments);
            return {x+radius*std::cos(a),y,depth+radius*std::sin(a)};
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
    auto project = [&](Point p) -> Point {
        const float factor = near.z/p.z;
        const float t = (1-factor)/(1-near.z/far.z);
        const float lift = p.y-near.y-slope*(p.z-near.z);
        return {std::clamp(MonitorScale*p.x*factor,-0.267f,0.267f),
                std::clamp(strike+height*t+MonitorScale*lift*factor,-0.475f,0.475f),z};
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
        menuText(-0.304f,0.913f,0.043f,std::to_string(game.noteSpeed())+"%",blue,0.174f,1);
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
        judgments(game,{0,strike,z},MonitorScale);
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

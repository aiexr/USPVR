#include "Scene.hpp"
#include <cmath>

namespace vr
{
namespace
{
constexpr unsigned dark = 0x090f23, blue = 0x55efff, rose = 0xff568d, white = 0xf1ffff, warm = 0xffde88;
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
        slab(0,0,16,32,32,0x342652);
        fadeQuad(p(-16,-5,16),p(16,-5,16),p(16,10,16),p(-16,10,16),0x9558ca,255,0);
        fadeQuad(p(-16,-5,16),p(16,-5,16),p(16,1,16),p(-16,1,16),0xf07da6,255,0);
        for (int layer = 0; layer < 2; ++layer)
        {
            const float z = layer ? 6.f : 11.f;
            for (int i = 0; i < 20; ++i)
            {
                const int seed = (i*71+wall*43+layer*37+i*i*13)%127;
                const float x = (i-9.5f)*z/10, w = z*(0.065f+0.004f*(seed%10));
                const float top = z*(0.0033f*seed-(layer ? 0.25f : 0.12f));
                slab(x,top-4,z,w,8,layer ? 0x27204a : 0x594080);
                slab(x-w*0.38f,top-4,z,w*0.24f,8,layer ? 0x171b38 : 0x423164);
                slab(x,top,z,w,z*0.004f,seed%2 ? 0xcd659f : 0x649cce);
                if (seed%3 == 0)
                {
                    slab(x,top+0.026f*z,z,0.006f*z,0.052f*z,0x333060);
                    slab(x,top+0.052f*z,z,0.009f*z,0.009f*z,rose);
                }
                for (int j=1;j<10;++j)
                {
                    const int k = (seed*17+j*11)%19;
                    if (k<6) continue;
                    slab(x+w*(k%3-1)*0.16f,top-j*z*0.024f,z,w*(k%2 ? 0.53f : 0.18f),
                         z*0.009f,k%4 ? 0x91caff : 0xffbd97,layer ? 148 : 80);
                }
            }
        }
        slab(0,-1.05f,3.6f,7.2f,0.11f,0x171c38);
        slab(0,-1.02f,3.6f,7.2f,0.014f,rose);
        if (wall == 0)
        {
            for (int i=0;i<5;++i)
            {
                float x = std::fmod(seconds*0.68f,12.f)-4.5f+i*0.84f;
                if (std::abs(x)>3.85f) continue;
                slab(x,-0.889f,3.6f,0.83f,0.19f,0x423867);
                slab(x,-0.94f,3.6f,0.83f,0.02f,rose);
                for(int j=-3;j<=3;++j) slab(x+j*0.11f,-0.86f,3.6f,0.083f,0.075f,warm);
            }
        }
    }
    constexpr float span = 2.15f;
    quad({-span,1.23f,-span},{span,1.23f,-span},{span,1.23f,span},{-span,1.23f,span},0x23213f);
    for(int i=-5;i<5;++i) for(int j=-5;j<5;++j)
    {
        auto tile = [](int a,int b) -> Point { return {a*0.43f,-1.62f,b*0.43f}; };
        quad(tile(i,j),tile(i+1,j),tile(i+1,j+1),tile(i,j+1),(i+j)%2 ? 0x242f4c : 0x151e39);
    }
    for (int wall=0;wall<4;++wall)
    {
        bool side = wall%2;
        float sign = wall < 2 ? 1 : -1;
        auto bar = [&](float x,float y,float w,float h,unsigned color,int a=255) {
            auto v = [&](float u,float t) -> Point {
                return side ? Point{span*sign,t,u} : Point{u,t,-span*sign};
            };
            quad(v(x-w/2,y+h/2),v(x+w/2,y+h/2),v(x+w/2,y-h/2),v(x-w/2,y-h/2),color,a);
        };
        bar(0,-1.19f,4.3f,0.86f,0x15233f);
        bar(0,-0.91f,4.3f,0.15f,0x246079);
        bar(0,-0.78f,4.3f,0.035f,rose);
        bar(0,1.01f,4.3f,0.44f,0x43385d);
        bar(0,0.81f,4.3f,0.053f,0x377a87);
        bar(0,0.85f,4.3f,0.015f,rose);
        for (float x : {-2.04f,-1.36f,1.36f,2.04f})
        {
            bar(x,-0.39f,0.127f,2.46f,0x182646);
            bar(x,-0.39f,0.075f,2.46f,0x236276);
            bar(x,-0.39f,0.017f,2.46f,0x58c9bd);
        }
        for (int i=-5;i<=5;++i)
        {
            float x=i*0.39f;
            unsigned color=i%2 ? rose : warm;
            bar(x,1.017f,0.36f,0.154f,0x271d3d);
            bar(x,1.017f,0.30f,0.069f,color);
            bar(x,1.026f,0.265f,0.029f,white,165);
            for(int j=1;j<=5;++j) bar(x,1.017f,0.32f+j*0.04f,0.08f+j*0.05f,color,12);
        }
    }
}

void Scene::cabinet(const Game& game)
{
    // Metres relative to the calibrated eye. The raised side panels frame a
    // 43-inch portrait display. Keep the controls below its bottom edge.
    const float z = game.settings.monitorZ();
    auto plate3 = [&](float x,float y,float depth,float w,float h,unsigned color) {
        quad({x-w/2,y+h/2,depth},{x+w/2,y+h/2,depth},
             {x+w/2,y-h/2,depth},{x-w/2,y-h/2,depth},color);
    };
    plate3(0,-0.46f,z-0.03f,0.69f,2.28f,0x111831);
    plate3(0,-1.54f,z+0.21f,0.74f,0.16f,0x344665);
    plate3(0,-1.53f,z+0.21f,0.69f,0.022f,blue);
    for(int s : {-1,1})
    {
        unsigned color = s<0 ? blue : rose;
        auto blade = [&](float x,float y,float width,float u,float v,float end,unsigned c) {
            quad({s*x,y,z},{s*(x+width),y,z},{s*(u+end),v,z},{s*u,v,z},c);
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
            Point center{s*0.426f,y,z+0.019f};
            const float beat = 1-std::fmod(std::max(0.f,game.time)*2,1.f);
            ring(center,0.119f,0.119f,0x10172b,255);
            ring(center,0.101f,0.012f,0x46637c,255);
            halo(center,0.19f,0.19f,color,80+int(beat*80));
            ring(center,0.083f,0.009f,color,255);
            ring(center,0.074f,0.058f,0x151939,255);
            ring(center,0.064f,0.004f,0x344260,255);
            ring(center,0.032f+0.005f*beat,0.019f,0x394f70,255);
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
    plate3(0,0,z,0.536f,0.952f,0x060921);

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
            float beat = std::max(0.f,1.f-std::fmod(std::max(game.time,0.f)*2.f,1.f)*1.55f);
            float height = 0.013f+0.025f*(1+std::sin(0.83f*j+game.time*6.f))*
                           (game.onPath[h] ? 1.5f : 0.35f+beat);
            plate3(x,-0.613f,fascia,0.007f,0.092f,0x11152c);
            plate3(x,-0.659f+height/2,fascia,0.007f,height,accent);
        }
    }
    plate3(0,y-0.053f,front,0.64f,0.106f,0x101933);
    plate3(0,y-0.021f,front,0.64f,0.008f,rose);
    auto key = [&](float x,float depth,float w,float d,unsigned color) {
        quad({x-w/2,y,depth-d/2},{x+w/2,y,depth-d/2},{x+w/2,y,depth+d/2},{x-w/2,y,depth+d/2},color);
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
        for(int cap=0;cap<2;++cap) for(int j=0;j<24;++j)
        {
            auto v = [&](int k,float h) -> Point {
                return {x+0.044f*std::cos(k*0.2617994f),y+h,depth+0.044f*std::sin(k*0.2617994f)};
            };
            if (!cap) quad(v(j,0),v(j+1,0),v(j+1,0.057f),v(j,0.057f),j%2 ? c : 0x476292);
            else quad(v(j,0.057f),v(j+1,0.057f),{x,y+0.057f,depth},{x,y+0.057f,depth},c);
        }
        const float angle=game.dial[s>0]*2.55f;
        auto tick = [&](float d,float w) -> Point {
            return {x+d*std::sin(angle)+w*std::cos(angle), y+0.058f,
                    depth-d*std::cos(angle)+w*std::sin(angle)};
        };
        quad(tick(0.014f,-0.004f),tick(0.044f,-0.004f),tick(0.044f,0.004f),tick(0.014f,0.004f),dark);
        if (game.onPath[s>0])
        {
            halo({x,y+0.042f,depth},0.109f,0.07f,c,195);
        }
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
    halo({0,0.18f,z},0.255f,0.24f,0x7856fa,195);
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
            cursor.y += near.y-game.centers[h].y;
            cursor.z = near.z;
        }
        if(cursor.z==0) continue;
        if(game.onPath[h] && game.settings.assist)
            cursor = mode==Mode::Arc ? layout.arc(game.centers[h],game.lasers[h],0)
                                     : layout.deck(LaneRadius*game.lasers[h],0);
        ring(project(cursor),0.016f,0.005f,h ? rose : blue,255);
    }

    first = vertices.size();
    if (game.tutorial) tutorialCaption(game);
    else
    {
        // Song strip, speed and score sit above the vanishing point.
        bezel(0,1.216f,1.475f,0.203f,0.045f,0x192644,0x86bbd1);
        cover(-0.621f,1.217f,0.176f);
        menuText(-0.484f,1.25f,0.064f,"Elise",white,0.35f,0);
        menuText(0.65f,1.25f,0.043f,"Beethoven",0xa9c9df,0.69f,1);
        const float progress = std::clamp(game.time/game.activeChart().duration,0.f,1.f);
        rect(0.081f,1.164f,1.14f,0.018f,dark);
        if (progress>0) rect(-0.489f+progress*0.57f,1.164f,1.14f*progress,0.018f,blue);

        bezel(-0.499f,0.951f,0.471f,0.185f,0.032f,0x192644,0x86bbd1);
        menuText(-0.679f,0.989f,0.041f,"BPM",white,0.156f,0);
        menuText(-0.315f,0.989f,0.046f,"120",blue,0.17f,1);
        menuText(-0.688f,0.913f,0.039f,"SPEED",white,0.169f,0);
        menuText(-0.304f,0.913f,0.043f,std::to_string(game.settings.speed)+"%",blue,0.174f,1);
        bezel(0.385f,0.935f,0.697f,0.171f,0.042f,0x192644,white);
        plate(0.208f,1.038f,0.268f,0.063f,0.022f,white);
        text(0.208f,1.038f,0.038f,"SCORE",dark);
        rect(0.52f,1.039f,0.334f,0.011f,rose);
        menuText(0.659f,0.931f,0.086f,std::to_string(100000000+game.score.points).substr(1),white,0.555f,1);

        // Keep all 20 cells and the 70% clear marker outside the playing lanes.
        constexpr float x=0.675f, bottom=-0.56f, height=1.085f;
        const float rate=std::clamp(game.score.gauge,0.f,1.f);
        bezel(0.601f,0.636f,0.265f,0.154f,0.031f,0x192644,0x86bbd1);
        text(0.601f,0.673f,0.035f,"RATE",white);
        text(0.601f,0.606f,0.047f,std::to_string(int(rate*100))+"%",rate>=0.7f ? rose : blue);
        plate(x,bottom+height/2,0.099f,height+0.055f,0.029f,white);
        rect(x,bottom+height/2,0.077f,height+0.018f,dark);
        for (int i=0;i<20;++i)
        {
            float base=bottom+i*height/20, cell=height/20-0.005f;
            float fill=cell*std::clamp(rate*20-i,0.f,1.f);
            rect(x,base+cell/2,0.056f,cell,0x253756);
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
    if(game.time>=CountInDuration || game.score.last!=Rating::None)
    {
        const auto& score = game.score;
        text(0,0.022f,0.016f,"CHAIN",white,z);
        text(0,-0.009f,0.032f,std::to_string(score.combo),white,z);
        if (score.last!=Rating::None && game.time-score.lastTime<0.32f)
        {
            constexpr const char* label[] = {"","CRITICAL","NEAR","ERROR"};
            constexpr unsigned colors[] = {white,warm,blue,rose};
            text(0,strike+0.089f,0.021f,label[int(score.last)],colors[int(score.last)],z);
        }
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

#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace vr
{
// Learn the Android key codes and the signed axes for one USB controller.
// Device IDs can change on reconnect, so bindings live for this session only.
class Gamepad
{
public:
    using Axes = std::array<float,48>;
    struct Frame
    {
        std::array<bool,7> keys{};
        bool startPressed = false;
        std::array<float,2> turns{};
    };

    void begin() { *this = {}; step = 0; }
    bool learning() const { return step >= 0 && step < 9; }
    bool active() const { return step == 9; }
    const char* prompt() const
    {
        constexpr const char* prompts[] = {"Press BT-A","Press BT-B","Press BT-C","Press BT-D",
            "Press FX-L","Press FX-R","Press START","Turn VOL-L clockwise","Turn VOL-R clockwise"};
        return learning() ? prompts[step] : "";
    }

    bool key(int id,int code,bool down)
    {
        if (step < 0 || (device != -1 && device != id)) return false;
        for (int i=0;i<std::min(step,7);++i)
        {
            if (codes[i] != code) continue;
            if (active() && down && !held[i]) pressed[i] = true;
            held[i] = down;
            return true;
        }
        if (step >= 7 || !down) return false;
        device = id;
        codes[step++] = code;
        return true;
    }

    bool motion(int id,const Axes& sample)
    {
        if (step < 1 || device != id) return false;
        if (sampled && step >= 7)
        {
            // An endless encoder wraps across the -1/+1 boundary.
            int best = -1;
            for (int i=0;i<int(sample.size());++i)
            {
                float delta = sample[i]-last[i];
                if (std::abs(delta)>1.5f) delta -= std::copysign(2.f,delta);
                if (active())
                {
                    for(int h=0;h<2;++h)
                        if (axis[h]==i) turns[h]+=direction[h]*delta;
                }
                else if (step==7 || axis[0]!=i)
                {
                    travel[i] += delta;
                    if (std::abs(travel[i]) >= 0.14f && (best<0 || std::abs(travel[i])>std::abs(travel[best])))
                        best = i;
                }
            }
            if (best>=0)
            {
                axis[step-7]=best;
                direction[step-7]=std::copysign(1.f,travel[best]);
                travel={};
                ++step;
            }
        }
        last = sample;
        sampled = true;
        return true;
    }

    Frame read()
    {
        Frame frame{held,pressed[6],turns};
        // Preserve a tap whose down and up both arrived between display frames.
        for (int i=0;i<7;++i) frame.keys[i] |= pressed[i];
        pressed = {};
        turns = {};
        return frame;
    }
    void release()
    {
        held = pressed = {};
        turns = {};
        sampled = false;
        travel = {};
    }
private:
    int device = -1, step = -1;
    bool sampled = false;
    std::array<int,7> codes{};
    std::array<bool,7> held{}, pressed{};
    std::array<int,2> axis{};
    std::array<float,2> turns{}, direction{};
    Axes travel{}, last{};
};
}

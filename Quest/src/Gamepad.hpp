#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <istream>
#include <ostream>

namespace vr
{
// Some controllers expose their buttons and analog axes as separate HID devices.
// Android resolves saved device descriptors to fresh IDs before restoring a binding.
class Gamepad
{
public:
    using Axes = std::array<float,48>;
    struct Frame
    {
        std::array<bool,7> keys{};
        bool startPressed = false, startReleased = false;
        std::array<float,2> turns{};
        float speedTurn = 0;
    };

    int buttonId() const { return device; }
    int knobId() const { return axisDevice; }

    void save(std::ostream& out) const
    {
        out << keyboard;
        for (int code:codes) out << ' ' << code;
        if (hasKnobs())
            for (int h=0;h<2;++h) out << ' ' << axis[h] << ' ' << direction[h] << ' ' << inverted[h];
    }

    bool restore(std::istream& in,int buttons,int knobs)
    {
        Gamepad saved;
        if (buttons<=0 || !(in>>saved.keyboard)) return false;
        for (auto& code:saved.codes) if (!(in>>code) || code<=0) return false;
        if (knobs!=-1)
        {
            for (int h=0;h<2;++h)
                if (!(in>>saved.axis[h]>>saved.direction[h]>>saved.inverted[h]) ||
                    saved.axis[h]<0 || saved.axis[h]>=int(last.size()) || std::abs(saved.direction[h])!=1) return false;
            if (knobs<=0 || saved.axis[0]==saved.axis[1]) return false;
        }
        saved.device=buttons;
        saved.axisDevice=knobs;
        saved.step=9;
        *this=saved;
        return true;
    }

    void begin() { *this = {}; step = 0; }
    bool learning() const { return step >= 0 && step < 9; }
    bool active() const { return step == 9; }
    bool waitingForKnobs() const { return step == 7 || step == 8; }
    bool keyboardButtons() const { return keyboard; }
    bool hasKnobs() const { return active() && axisDevice != -1; }
    bool reversed(int h) const { return inverted[h]; }
    void reverse(int h)
    {
        inverted[h] = !inverted[h];
        direction[h] *= -1;
        turns[h] = 0;
    }
    void finishButtons()
    {
        if (!waitingForKnobs()) return;
        step = 9;
        axisDevice = -1;
        release();
    }
    const char* prompt() const
    {
        constexpr const char* prompts[] = {"Press BT-A","Press BT-B","Press BT-C","Press BT-D",
            "Press FX-L","Press FX-R","Press START","Turn VOL-L clockwise","Turn VOL-R clockwise"};
        return learning() ? prompts[step] : "";
    }

    bool key(int id,int code,bool down,bool fromKeyboard=false)
    {
        if (step < 0 || (device != -1 && device != id)) return false;
        for (int i=0;i<std::min(step,7);++i)
        {
            if (codes[i] != code) continue;
            if (active() && down && !held[i]) pressed[i] = true;
            if (active() && i == 6 && !down && held[i]) startReleased = true;
            held[i] = down;
            return true;
        }
        if (step >= 7 || !down) return false;
        device = id;
        keyboard |= fromKeyboard;
        codes[step++] = code;
        return true;
    }

    bool motion(int id,const Axes& sample)
    {
        if (step < 7 || (active() && !hasKnobs())) return false;
        if (axisDevice != -1 && axisDevice != id) return false;
        if (!keyboard && device != id) return false;
        // Wait for deliberate travel before committing to an axis source.
        // Never subtract the last pose of one device from a different one.
        if (sampleDevice != id)
        {
            sampleDevice = id;
            sampled = false;
            travel = {};
        }
        if (sampled)
        {
            // An endless encoder wraps across the -1/+1 boundary.
            int best = -1;
            for (int i=0;i<int(sample.size());++i)
            {
                float delta = sample[i]-last[i];
                if (std::abs(delta)>1.5f) delta -= std::copysign(2.f,delta);
                if (active())
                {
                    // Route at event time. START can go down and up between
                    // display frames, including the entire knob movement.
                    for(int h=0;h<2;++h)
                        if (axis[h]==i)
                        {
                            if (h==0 && held[6]) speedTurn+=direction[h]*delta;
                            else turns[h]+=direction[h]*delta;
                        }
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
                axisDevice=id;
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
        Frame frame{held,pressed[6],startReleased,turns,speedTurn};
        // Preserve a tap whose down and up both arrived between display frames.
        for (int i=0;i<7;++i) frame.keys[i] |= pressed[i];
        pressed = {};
        turns = {};
        startReleased = false;
        speedTurn = 0;
        return frame;
    }
    void release()
    {
        held = pressed = {};
        turns = {};
        startReleased = false;
        speedTurn = 0;
        sampled = false;
        travel = {};
    }
private:
    int device = -1, axisDevice = -1, sampleDevice = -1, step = -1;
    bool sampled = false, keyboard = false;
    bool startReleased = false;
    float speedTurn = 0;
    std::array<int,7> codes{};
    std::array<bool,7> held{}, pressed{};
    std::array<int,2> axis{};
    std::array<float,2> turns{}, direction{};
    std::array<bool,2> inverted{};
    Axes travel{}, last{};
};
}

#pragma once
#include "Gamepad.hpp"

#include <algorithm>
#include <array>
#include <iosfwd>
#include <iterator>
#include <memory>

#include <string>
#include <vector>

class Beatmap;

namespace vr
{
constexpr int SampleRate = 48000;
constexpr float Beat = 0.5f;
constexpr int CountInBeats = 4;
constexpr float CountInDuration = CountInBeats * Beat;
constexpr float PanelZ = -1.65f;
constexpr float MonitorStrike = -0.357f, MonitorScale = 0.476f;
constexpr float StrikeY = -0.34f, StrikeZ = -1.33f, LaneRadius = 0.34f;

struct Rotation
{
    float x = 0, y = 0, z = 0, w = 1;
};
struct Point
{
    float x = 0, y = 0, z = 0;
};
Rotation inverse(Rotation q);
Rotation operator*(Rotation a, Rotation b);
Point rotate(Rotation q, Point p);
float twist(Rotation neutral, Rotation grip, int range, int deadZone);

struct Note
{
    int lane;
    float start, end;
};
struct Sweep
{
    int hand;
    float start, end, from, to;
    float at(float time) const;
};
struct Chart
{
    static constexpr int FullBars = 25;
    std::shared_ptr<Beatmap> full;
    float duration = FullBars * 4 * Beat;
    // Normalized density, burst, chord, hold, laser and simultaneous play.
    std::array<float,6> radar{};
    std::vector<Note> notes;
    std::vector<Sweep> sweeps;
};
Chart parseChart(const std::string& ksh);
std::vector<float> prepareTrack(const std::string& pcm, float duration);

// Menus are authored in panel-local metres. The gameplay HUD and strike
// plane always use their original stage coordinates.
struct MenuLayout
{
    static constexpr int NearCm = 145, FarCm = 195, MinScale = 90, MaxScale = 110;
    int distanceCm = 165, scalePercent = 100;
    float z() const { return -distanceCm/100.f; }
    float scale() const { return scalePercent/100.f; }
};

struct Input
{
    enum Lane { LeftGrip, LeftTrigger, RightTrigger, RightGrip, X, A };
    std::array<bool, 6> down{};
    void setHand(int hand, float trigger, float grip, bool face, const Input& previous);
    std::array<Rotation, 2> grips{};
    std::array<Point, 2> hands{};
    std::array<bool,2> positioned{}, aimPositioned{};
    // Track each edge separately: a held stick must not mask the other one.
    enum CenterButton : unsigned { LeftStick = 1, RightStick = 2, Y = 4 };
    unsigned center = 0;
    float frameSeconds = 1.f / 72;
    std::array<bool, 2> tracked{};
    bool back = false;
    float scroll = 0, rightScroll = 0, horizontal = 0;
    bool pointing = false;
    Point cursor, pointerOrigin;
    // Each aim ray intersects the vertical plane through the strike line.
    std::array<Point,2> aim{};
    void setAim(int hand, Point origin, const MenuLayout& menu, float aimZ = StrikeZ);
};

struct TimingExercise
{
    static constexpr int Taps = 8;
    static constexpr float Duration = CountInDuration + Taps*Beat;
    enum State { Intro, Unsteady, Interrupted, Preview, Reset } state = Intro;
    float elapsed = 0;
    int count = 0, suggestedMs = 0;
    bool hasPreview() const { return state == Preview || state == Reset; }
    void tap();
    void finish();

private:
    std::array<int,Taps> offsets{};
    int lastBeat = -1, extraTaps = 0;
};

void renderMetronome(float* stereo, int start, int frames, const std::vector<float>& music);

enum class MenuCue { None, Move, Select, Back, Change, Complete };

class MenuSounds
{
public:
    MenuSounds();
    void render(float* stereo, int frames, MenuCue trigger);
private:
    std::array<std::vector<float>,int(MenuCue::Complete)+1> clips;
    MenuCue current = MenuCue::None;
    size_t cursor = 0;
};

enum class Page { Home, Scores, Settings, Ready, Playing, Paused, Results, Quit, Rehearsal, Timing, Metronome, Comfort, Cabinet };
// Existing mode numbers are stored in Quest settings.
enum class Mode { Wrist, Dial, Arc, Point, Knob };
constexpr const char* ModeNames[] = {"Wrist", "Dial", "Arc", "Point", "Knob"};
constexpr int ModeCount = std::size(ModeNames);
static_assert(ModeCount == int(Mode::Knob)+1);
constexpr float reach = 0.155f;
inline float heightAt(float x) { return 0.12f*x*x; }
struct Settings
{
    int range = 30, deadZone = 2, offsetMs = 0, speed = 100, assist = 50;
    Mode mode = Mode::Wrist;
    MenuLayout menu;
    const char* modeName() const { return ModeNames[int(mode)]; }
    const char* modeTip() const;
    bool relativeLasers() const { return mode == Mode::Dial || mode == Mode::Knob; }
    int best = 0, tilt = 0;
    bool arcade = false;
    static constexpr int MinScreenCm = 68, MaxScreenCm = 100;
    int screenCm = 76;
    float monitorZ() const { return -0.01f*screenCm; }
    static constexpr int OffsetLimit = 150;
    void save(std::ostream& out) const;
    void load(std::istream& in);

    static constexpr int LaserHeightStepCm = 5;
    static constexpr int LaserHeightLimitCm = 15;
    int laserHeightCm() const { return heightCm; }
    void adjustLaserHeight(int direction)
    {
        heightCm = std::clamp(heightCm + direction*LaserHeightStepCm,
                              -LaserHeightLimitCm,LaserHeightLimitCm);
    }
    void resetLaserHeight() { heightCm = 0; }
    float strikeY() const
    {
        return mode == Mode::Point ? StrikeY + heightCm*0.01f : StrikeY;
    }

private:
    int heightCm = 0;
};
enum class Rating { None, Perfect, Good, Miss };
struct Score
{
    int perfect = 0, good = 0, miss = 0, combo = 0, maxCombo = 0;
    int points = 0, total = 0;
    float gauge = 0;
    bool clear = false;
    std::string grade;
    Rating last = Rating::None;
    float lastTime = -1;
};

struct LaneHit
{
    float time = -10, noteTime = -10;
    Rating rating = Rating::None;
    bool held = false;
};

struct LocalScore
{
    Score result;
    Mode mode;
    int speed, assist, previousBest;
    void write(std::ostream& out) const;
};

struct Effects
{
    int gate = 0, crush = 0;
    float laser = 0;
};

class Session;
class Game
{
public:
    explicit Game(Chart song);
    ~Game();
    Chart chart;
    Settings settings;
    Page page = Page::Home;
    int selected = 0;
    // Normalized, one-shot menu accents. Neither controls input or song time.
    float focusFeedback = 1, activationFeedback = 0;
    float menuTime = 0, pageEntered = 0, roomTime = 0;
    MenuCue cue = MenuCue::None;
    bool ray = false;
    bool centered = false;
    static constexpr float CenterDuration = 0.72f;
    float centerFeedback = 0;
    Input input;
    Gamepad gamepad;
    // Gameplay lanes exclude presses carried over from menu actions.
    std::array<bool, 6> buttons{};
    std::array<float, 2> dial{};
    float time = 0;
    static constexpr float RehearsalDuration = 16*Beat;
    bool tutorial = false;
    Settings trackingSettings() const
    {
        if (tutorial) return demo;
        auto result = settings;
        if (gamepad.active()) result.mode = Mode::Knob;
        return result;
    }
    const Chart& activeChart() const { return tutorial ? tutorialMap : chart; }
    std::array<LaneHit,6> hits{};
    std::vector<LocalScore> scores;
    int topPlay = 0, clears = 0;
    int previousBest = 0, scoreIndex = 0;
    bool saveFailed = false;
    void loadScores(std::istream& in);
    TimingExercise timing;
    bool usesAudio() const { return page == Page::Playing || page == Page::Metronome; }
    const MenuLayout& menuLayout() const { return page == Page::Comfort ? preview : settings.menu; }
    float rehearsalTime = 0;
    std::array<float,2> rehearsalTargets() const;
    Score score;
    Effects effects;
    std::array<float,2> pulse{};
    std::array<float,2> lasers{}, proximity{};
    std::array<Point,2> centers{};
    std::array<float,2> movement{}, hitTime{-10,-10};
    std::array<bool,2> onPath{};
    bool handReady(int hand) const;
    bool ready() const { return handReady(0) && handReady(1); }
    bool enabled(int row) const;
    bool waitingForRelease() const { return !armed; }
    float ahead() const { return 1.65f * 100 / settings.speed; }
    std::vector<std::string> choices() const;
    float rowY(int index) const;
    float rowHalfHeight(int index) const;
    bool modeRow(int index) const { return !gamepad.active() && ((page == Page::Ready && index == 1) || (page == Page::Settings && index == 4)); }
    static constexpr float ModeWidth = 1.60f / ModeCount, TileWidth = ModeWidth-0.012f;
    static constexpr float modeX(int i) { return (i-(ModeCount-1)*0.5f)*ModeWidth; }
    int pointedMode() const;
    static constexpr float SpeedX = 0.596f, SpeedY = -0.015f, SpeedStep = 0.155f;
    int pointedSpeed() const;
    float rowX(int index = 0) const;
    float rowWidth(int index = 0) const;
    void update(const Input& next, float audioSeconds);
    void suspend();

private:
    struct Swipe
    {
        float lastX = 0, velocity = 0, travel = 0, grace = 0, direction = 0;
        bool sampled = false;
        void update(float x, float dt);
    };
    std::array<Swipe,2> swipes{};
    std::array<Rotation, 2> neutral{}, lastPose{};
    std::array<float,2> residual{};
    bool calibrated = false, manualCenter = false;
    void recenter();
    void track();
    void readGamepad();
    std::array<float,2> turns{};
    void restartRehearsal();
    void rehearse(const Input& previous);
    Settings demo;
    Chart tutorialMap;
    void startTutorial();
    void record(const LocalScore& play);
    void browseScore(int delta);
    void updateTutorial(float seconds);
    enum class Stick { Idle, Up, Down, Left, Right, Blocked };
    Stick stick = Stick::Idle;
    float repeatIn = 0;
    void resetStick();
    Stick stickStep();
    Point lastStickCursor;
    bool armed = false;
    void show(Page next);
    void selectRow(int row);
    MenuLayout preview;
    void previewMenu(MenuLayout layout);
    void activate(bool pointer);
    void chooseMode(Mode mode);
    void adjust(int setting, int direction);
    void start();
    void tick();
    void trace(int hand, float& knob);
    std::unique_ptr<Session> session;
};
}

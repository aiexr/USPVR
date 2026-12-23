#pragma once
#include "Gamepad.hpp"
#include "SongBrowser.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <iosfwd>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>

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
constexpr float StrikeY = -0.34f, StrikeZ = -0.93f, LaneRadius = 0.34f;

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
    bool overFx = false;
};
struct Sweep
{
    int hand;
    float start, end, from, to;
    float at(float time) const;
};
inline constexpr char bundledChartId[] = "elise-v1";
using SkillRadar = std::array<float,6>;
struct Chart
{
    std::string id;
    SongInfo song;
    struct Tempo { float start, beat; };
    std::vector<Tempo> tempos;
    std::vector<float> grid;
    float beatAt(float time) const;
    int bpmAt(float time) const { return std::lround(60.f/beatAt(time)); }
    std::shared_ptr<Beatmap> full;
    float duration = 0;
    // Notes, peak, tsumami, one-hand, hand-trip and tricky estimates.
    SkillRadar radar{};
    std::vector<Note> notes;
    std::vector<Sweep> sweeps;
};
// Fractional source frames keep playback and the chart clock on the same timeline.
struct Transport
{
    enum Source : uint8_t { Silent, Song, Metronome, Preview };
    uint32_t position = 0; // hundredths of a source frame
    uint16_t start = 0; // music seconds, excluding count-in
    uint8_t rate = 100;
    Source source = Silent;
    float seconds(int64_t queued) const;
    int render(float* stereo, int frames, const std::vector<float>& music);
};

SkillRadar previewRadar(const std::string& source);
Chart parseChart(const std::string& ksh, const std::string& id, float importedDuration=0);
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

// Stage coordinates in metres, shared by the cabinet mesh and fingertip tests.
struct ArcadeDeck
{
    static constexpr float Front = -.37f, Back = -.662f, Height = -.70f;
    static constexpr float Top = Height+.025f, Stroke = .010f;
    static constexpr float Radius = .042f, Cap = .052f;
    static constexpr Point knob(int hand)
    {
        return {hand ? .219f : -.219f, Height+Cap, Back+.073f};
    }
    static constexpr int Pause = 6;
    struct Key
    {
        float x, z, width, depth;
        bool contains(Point p, float margin) const
        {
            return std::abs(p.x-x) <= width*.5f+margin && std::abs(p.z-z) <= depth*.5f+margin;
        }
    };
    static constexpr Key key(int lane)
    {
        if (lane == Pause) return {0,Back+.056f,.058f,.035f};
        if (lane >= 4) return {(lane-4.5f)*.165f,Front-.073f,.115f,.04f};
        return {(lane-1.5f)*.081f,Front-.156f,.064f,.064f};
    }
};

struct Fingertip
{
    std::optional<Point> base, bend, distal, tip;
    bool inferred = false; // Display only while occluded.
    bool armed = false;
    int key = -1;
    void strike(const Fingertip& previous,float deckOffset,float elevation);
};

struct Input
{
    enum Lane { LeftGrip, LeftTrigger, RightTrigger, RightGrip, X, A };
    std::array<bool, 6> down{};
    void setHand(int hand, float trigger, float grip, bool face, const Input& previous);
    std::array<Rotation, 2> grips{};
    std::array<Point, 2> hands{};
    std::array<bool,2> optical{};
    std::array<std::optional<Point>,2> wrists{};
    std::array<std::array<Fingertip,5>,2> fingers{};
    struct KnobContact
    {
        unsigned fingers = 0;
        float degrees = 0;
    };
    std::array<KnobContact,2> contact{};
    void turnDeck(const Input& previous,float deckOffset,float elevation);
    void pressDeck(const Input& previous,float deckOffset=0,float elevation=0);
    std::array<bool,2> positioned{}, aimPositioned{};
    // Track each edge separately: a held stick must not mask the other one.
    enum CenterButton : unsigned { LeftStick = 1, RightStick = 2, Y = 4 };
    unsigned center = 0;
    float frameSeconds = 1.f / 72;
    std::array<bool, 2> tracked{};
    bool back = false, menu = false;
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

enum class Page { Home, Scores, Settings, Ready, Playing, Paused, Results, Quit, Timing, Metronome, Comfort, Cabinet, Controller, Speed, Practice, Browser, GetSongs };
// Existing mode numbers are stored in Quest settings.
enum class Mode { Wrist, Dial, Arc, Point, Knob };
constexpr const char* ModeNames[] = {"Wrist", "Dial", "Arc", "Point", "Knob"};
constexpr int ModeCount = std::size(ModeNames);
static_assert(ModeCount == int(Mode::Knob)+1);
constexpr float reach = 0.155f;
inline float heightAt(float x) { return 0.12f*x*x; }
struct Settings
{
    int range = 30, deadZone = 2, offsetMs = 0, speed = 400, assist = 100;
    Mode mode = Mode::Dial;
    MenuLayout menu;
    const char* modeName() const { return ModeNames[int(mode)]; }
    const char* modeTip() const;
    bool relativeLasers() const { return mode == Mode::Dial || mode == Mode::Knob; }
    int best = 0, tilt = 0;
    bool arcade = true, rolls = true;
    int chainHeight = 0;
    static constexpr int MinScreenCm = 68, MaxScreenCm = 100;
    int screenCm = 76, deckCm = 37, deckHeightCm = 0;
    float elevation() const { return deckHeightCm*.01f; }
    float deckOffset() const { return (37-deckCm)*.01f; }
    bool fingerPresses = true;
    int refreshHz = 0; // Auto leaves the choice to OpenXR.
    int analogSensitivity = 100; // Hundredths of a normalized turn multiplier.
    int analogDeadZone = 0; // Thousandths of the signed axis range.
    std::string sensitivityLabel() const;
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
enum class Rating { None, Perfect, Good, Miss, Super };
// LONG and TSUMAMI ticks have no signed timing offset in USC.
struct Breakdown
{
    int longHit = 0, laserHit = 0, longError = 0, laserError = 0;
    int earlyCritical = 0, earlyNear = 0, earlyError = 0;
};

struct Score
{
    int perfect = 0, good = 0, miss = 0, combo = 0, maxCombo = 0;
    int points = 0, total = 0;
    // SUPER is a subset of USC perfects. Older logs have no separate count.
    int super = 0;
    Breakdown split;
    int chipSuper() const { return super-split.longHit-split.laserHit; }
    int chipError() const { return miss-split.longError-split.laserError; }
    int critical() const { return perfect-std::max(0,super); }
    float gauge = 0;
    bool clear = false;
    std::string grade;
    Rating last = Rating::None;
    float lastTime = -1, burstStart = -1;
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
    int rate = 100;
    std::string chartId = bundledChartId;
    bool legacySpeed = false;
    void write(std::ostream& out) const;
};

struct Effects
{
    int gate = 0, crush = 0;
    float laser = 0, beat = Beat;
};

class Session;
class Game
{
public:
    explicit Game(Chart song);
    ~Game();
    Chart chart;
    Settings settings;
    std::vector<int> refreshRates{0};
    int activeHz = 0;
    bool refreshRejected = false;
    void setRefreshRates(const std::vector<float>& supported);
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
    bool padButtons() const { return gamepad.active() && useButtons && !tutorial; }
    bool padLasers() const { return gamepad.hasKnobs() && useLasers && !tutorial; }
    bool usingPad() const { return padButtons() || padLasers(); }
    // Gameplay lanes exclude presses carried over from menu actions.
    std::array<bool, 6> buttons{};
    std::array<float, 6> keyTravel{};
    std::array<float, 2> dial{};
    float dialAngle(int h) const { return dial[h]*(trackingSettings().relativeLasers() ? 3.14159265f : 2.2f); }
    float roll = 0; // Playfield angle in radians. Never rotate the headset view.
    float time = 0;
    bool tutorial = false;
    bool practice = false;
    int practiceStart = 0, practiceRate = 100;
    unsigned runId = 0;
    static constexpr float SeekWidth = 1.44f;
    int lastStart() const { return std::max(0,int(std::ceil(chart.duration-CountInDuration))-1); }
    int countInStart() const { return practice ? practiceStart : 0; }
    float firstObjectTime() const { return practice ? practiceStart+CountInDuration : 0.f; }
    int playbackRate() const { return practice ? practiceRate : 100; }
    Settings trackingSettings() const
    {
        if (tutorial) return demo;
        auto result = settings;
        if (padLasers()) result.mode = Mode::Knob;
        return result;
    }
    const Chart& activeChart() const { return tutorial ? tutorialMap : chart; }
    std::array<LaneHit,6> hits{};
    std::vector<LocalScore> scores;
    int topPlay = 0, clears = 0;
    int previousBest = 0, scoreIndex = 0;
    static constexpr int ScoreRows = 4;
    int scorePage() const { return scoreIndex / ScoreRows * ScoreRows; }
    static constexpr float scoreRowY(int i) { return 0.242f-0.173f*i; }
    int hoveredScore() const;
    bool scrubbing = false;
    bool saveFailed = false;
    void loadScores(std::istream& in);
    TimingExercise timing;
    bool usesAudio() const { return page == Page::Playing || page == Page::Metronome; }
    const MenuLayout& menuLayout() const { return page == Page::Comfort ? preview : settings.menu; }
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
    void loadSettings(std::istream& in);
    void saveSettings(std::ostream& out) const;
    std::string controllerProfile() const;
    bool restoreController(std::istream& in);
    bool customSpeed() const { return mapSpeeds.count(activeChart().id); }
    int noteSpeed() const;
    // USC hi-speed is stored in hundredths. At 1x the highway spans eight beats.
    float ahead() const { return 800.f*activeChart().beatAt(time)/(page == Page::Speed ? previewSpeed : noteSpeed()); }
    static std::string speedLabel(int speed);
    static constexpr int ArcadeRow = 4, GetSongsRow = 5;
    std::vector<SongInfo> installed, included;
    std::string songRequest, songArgument, songStatus, loadingId;
    bool waiting = false;
    void chooseChart(Chart next);
    void scanComplete(std::vector<SongInfo> songs,int skipped);
    void songError(const std::string& description);
    enum ChartRow { PlayRow, FirstLaser, BackRow = FirstLaser+ModeCount, PracticeRow, ScoresRow, SearchRow };
    SongBrowser browser;
    std::set<std::string> favorites;
    const SkillRadar* hoveredRadar() const;
    std::string pendingRadar() const;
    void cacheRadar(const std::string& id, std::optional<SkillRadar> radar);
    static constexpr float HomeLogoX = -0.42f;
    bool arcadeVisible() const { return settings.arcade != (fadeRemaining > FadeHalf); }
    uint8_t blackout() const;
    std::vector<std::string> choices() const;
    float rowY(int index) const;
    float rowHalfHeight(int index) const;
    bool modeRow(int index) const { return !padLasers() && page == Page::Settings && index == 4; }
    static constexpr float ModeWidth = 1.60f / ModeCount, TileWidth = ModeWidth-0.012f;
    static constexpr float modeX(int i) { return (i-(ModeCount-1)*0.5f)*ModeWidth; }
    int pointedMode() const;
    int previewSpeed = 400;
    float speedFeedback = 0;
    bool paused() const { return page == Page::Paused || page == Page::Speed; }
    float rowX(int index = 0) const;
    float rowWidth(int index = 0) const;
    void update(const Input& next, float audioSeconds);
    void suspend();

private:
    static constexpr float FadeHalf = 0.26f;
    float fadeRemaining = 0;
    void toggleArcade();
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
    std::map<std::string,int> mapSpeeds;
    std::map<std::string,std::vector<LocalScore>> history;
    int bundledBest = 0;
    Page libraryReturn=Page::Home;
    LibraryPosition lastLibrary;
    Chart bundled;
    std::map<std::string,std::optional<SkillRadar>> radars;
    void request(const std::string& op,const std::string& arg={});
    void songSelect();
    void openLibrary();
    void openKeyboard();
    void closeBrowser();
    void updateFrame(const Input& next,float audioSeconds);
    Page speedReturn = Page::Playing;
    bool useButtons = false, useLasers = false, binding = false;
    Gamepad previousPad;
    void bindPad();
    void readGamepad();
    std::array<float,2> turns{};
    float speedTravel = 0, scrollTravel = 0;
    bool startPending = false, speedChanged = false;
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
    void seek();
    void activate(bool pointer);
    void chooseMode(Mode mode);
    void adjust(int setting, int direction);
    void start();
    void tick();
    void trace(int hand, float& knob);
    void releaseSession();
    std::unique_ptr<Session> session;
};
}

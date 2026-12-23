#pragma once
#include "Game.hpp"
#include <cstdint>
#include <string_view>
#include <unordered_map>

namespace vr
{
namespace palette
{
constexpr unsigned ice=0xeefdff, cyan=0x54ebff, pink=0xff659d, gold=0xffbc58;
constexpr unsigned ink=0x10191e, muted=0xbfcace, panel=0x25333a, activeFace=0x10424c;
}

// Matches the single-pass materials in Renderer.cpp.
enum class Finish : uint32_t { Flat, Alloy, Halo, Foil, Enamel, Sky, Deck, Moon, Hull, Blackout, MenuDepth, SplitGlyph,
                               Chip, FxChip, Hold, Beam, Speaker, DialSide, DialCap, Casing, LightGuide, KeyLens,
                               Grille, Socket, Fastener, ControlPlate, KeySkirt, Jacket, Prism };

struct Vertex
{
    Point position;
    uint8_t r, g, b, a;
    float u = -1, v = -1;
    Finish finish = Finish::Flat;
};

struct TrackLayout
{
    explicit TrackLayout(const Game& game);
    Point deck(float x, float seconds) const;
    Point arc(Point center, float x, float seconds) const;

private:
    float ahead, y, z = StrikeZ, dy, dz;
};

class Scene
{
public:
    std::vector<Vertex> vertices;
    static constexpr int Tile=256, Columns=4;
    std::unordered_map<std::string,int> jackets;
    static constexpr int AtlasSize=4096, AtlasCells=128*128;
    static constexpr int FontHeader=192+4*AtlasCells;
    struct ExtraGlyph { uint16_t slot; uint8_t advance; };
    std::unordered_map<uint32_t,ExtraGlyph> extraGlyphs;
    std::array<uint8_t,192> advance{};
    void loadFont(const uint8_t* bytes);
    void draw(const Game& game, Point head = {}, Rotation facing = {});
private:
    void quad(Point a, Point b, Point c, Point d, unsigned color, uint8_t alpha = 255);
    void ring(Point center, float radius, float width, unsigned color, uint8_t alpha, float aspect = 1.f);
    void modeIcon(Mode mode, float x, float y, unsigned color);
    void walls(float seconds);
    void deck(float radius);
    void chamber(float seconds);
    void booth(float seconds);
    void cabinetPanel(Point center,float w,float h,float cut,float rise,
                      unsigned color,Finish finish,bool horizontal);
    void cabinet(const Game& game);
    void controlDeck(const Game& game,float beat);
    void gloves(const Game& game, Point head);
    void controllers(const Game& game, Point head);
    void monitor(const Game& game);
    void fadeQuad(Point a, Point b, Point c, Point d, unsigned color, int start, int end);
    void halo(Point center, float rx, float ry, unsigned color, int opacity);
    void surface(size_t start, float x, float y, float width, float height, Finish finish);
    void judgments(const Game& game, Point strike, float scale);
    void impact(Point center, float radius, unsigned color, float phase, bool sustained, bool chromatic);
    void backdrop(const Game& game);
    void trails(const Game& game, const TrackLayout& layout, float now);
    void captureMark(Point target, float width, const Sweep& sweep, bool rightSide, Mode mode);
    void hands(const Game& game, Point head, Rotation facing);
    void rect(float x, float y, float w, float h, unsigned color);
    void text(float x, float y, float size, const std::string& line, unsigned color, float depth = PanelZ);
    void centerNotice(const Game& game, float y);
    void countIn(const Game& game);
    void tutorialCaption(const Game& game);
    void hud(const Game& game, bool counting);
    void finishQuad(Finish finish, float left=-1.f, float right=1.f);
    void trackFace(const TrackLayout& layout, float x, float width, float from, float to, unsigned color, Finish finish, uint8_t opacity=255);
    void strikeFrame(const TrackLayout& layout, float unit);
    void highway(const Game& game);
    void housing(float x, float y, float width, float height, float radius);
    void star(float x,float y,float radius,unsigned color,bool filled);
    void rounded(float x, float y, float width, float height, float radius, unsigned color);
    void plate(float x, float y, float w, float h, float cut, unsigned color);
    void bezel(float x, float y, float w, float h, float cut, unsigned fill, unsigned trim);
    void vents(float x, float y, int count, unsigned color);
    void cover(float cx, float cy, float width, const SongInfo& song);
    void medal(const Score& score, float x, float y, float radius, float age);
    void results(const Game& game);
    void marquee(float x, float y, float width, std::string_view label);
    void radar(const SkillRadar& values, float x, float y, float reveal, float radius=0.19f);
    void chain(const Game& game, const TrackLayout& layout);
    void modePicker(const Game& game, int row);
    void knobMeters(const Game& game, float y);
    void keycap(float x,float y,float w,float h,float radius,unsigned face,bool focus);
    void action(const Game& game, int row, std::string_view label, bool launch, bool back);
    void homeKey(const Game& game, int row, std::string_view label);
    void practiceMenu(const Game& game);
    void speedMenu(const Game& game);
    void readyMenu(const Game& game);
    void libraryMenu(const Game& game);
    void browserMenu(const Game& game);
    void menuText(float x, float y, float size, std::string_view line, unsigned color,
                  float width = 1.60f, float align = 0.5f);
    void pointer(const Input& input);
    void menu(const Game& game);
};
}

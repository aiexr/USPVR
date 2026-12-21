#pragma once
#include "Game.hpp"
#include <cstdint>
#include <string_view>

namespace vr
{
struct Vertex
{
    Point position;
    uint8_t r, g, b, a;
    float u = -1, v = -1;
};

struct TrackLayout
{
    explicit TrackLayout(const Game& game);
    Point deck(float x, float seconds) const;
    Point arc(Point center, float x, float seconds) const;

private:
    float ahead, y, z = StrikeZ;
};

class Scene
{
public:
    std::vector<Vertex> vertices;
    std::array<uint8_t,192> advance{};
    void draw(const Game& game, Point head = {}, Rotation facing = {});
private:
    void quad(Point a, Point b, Point c, Point d, unsigned color, uint8_t alpha = 255);
    void ring(Point center, float radius, float width, unsigned color, uint8_t alpha, float aspect = 1.f);
    void modeIcon(Mode mode, float x, float y, unsigned color);
    void walls(float seconds);
    void skyline(float seconds);
    void backdrop(const Game& game);
    void trails(const Game& game, const TrackLayout& layout);
    void captureMark(Point target, float width, const Sweep& sweep, bool rightSide, Mode mode);
    void hands(const Game& game, Point head, Rotation facing);
    void rect(float x, float y, float w, float h, unsigned color);
    void text(float x, float y, float size, const std::string& line, unsigned color, float depth = PanelZ);
    void centerNotice(const Game& game, float y);
    void rehearsal(const Game& game);
    void countIn(const Game& game);
    void hud(const Game& game, bool counting);
    void highway(const Game& game);
    void rounded(float x, float y, float width, float height, float radius, unsigned color);
    void plate(float x, float y, float w, float h, float cut, unsigned color);
    void bezel(float x, float y, float w, float h, float cut, unsigned fill, unsigned trim);
    void vents(float x, float y, int count, unsigned color);
    void cover(float cx, float cy, float width);
    void results(const Game& game);
    void marquee(float x, float y, float width, std::string_view label);
    void songMenu(const Game& game);
    void chain(const Game& game, const TrackLayout& layout);
    void modePicker(const Game& game, int row);
    void readyMenu(const Game& game);
    void menuText(float x, float y, float size, std::string_view line, unsigned color,
                  float width = 1.60f, float align = 0.5f);
    void pointer(const Input& input);
    void menu(const Game& game);
};
}

// Drawing on VISE's HUD table in the draft's own units: a 1600 x 900 stage, scaled to fit and centred.
#pragma once

#include <vise.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ace {

struct Color { float r, g, b, a; };
constexpr Color rgb(std::uint32_t hex, float a = 1.f)
{
    return {static_cast<float>(hex >> 16 & 255) / 255.f, static_cast<float>(hex >> 8 & 255) / 255.f, static_cast<float>(hex & 255) / 255.f, a};
}
constexpr Color mix(Color a, Color b, float t)
{
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}
namespace ink {
constexpr Color white = rgb(0xFFFFFF), soft = rgb(0xD8C9CA), quiet = rgb(0xA38C8F), bad = rgb(0xFF8B95);
constexpr Color panel = rgb(0x090304, .78f), edge = rgb(0xFF4854, .17f), hot = rgb(0xFF3040);
constexpr Color bar0 = rgb(0x8A0F1D), bar1 = rgb(0xFF3042), pill0 = rgb(0xA01020), pill1 = rgb(0xDC2234), track = rgb(0xFF4854, .13f);
}

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    float cx() const { return x + w * .5f; }
    float cy() const { return y + h * .5f; }
    bool has(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
    Rect grow(float by) const { return {x - by, y - by, w + 2 * by, h + 2 * by}; }
};
// How the screen is shared between the menu and the live character, in stage units. All of it is here, to turn it back in one place.
// Now she has 28.7 % of the width. In brackets the numbers from before, with 22.5 %.
namespace room {
constexpr float solid = 1040;                         // (1090) up to here the black is solid
constexpr float free = 1140;                          // (1240) from here on nothing covers her. The camera is placed by this one
constexpr float hill_row = 75;                        // (65)   letter row of the hill: a higher number is lower on the screen
constexpr float hill_from = 1040, hill_full = 1120;   // (1090, 1180) where the hill begins
constexpr float smoke_ends = 1110, smoke_full = 1020; // (1170, 1060) where the smoke ends
}
enum Weight : std::int32_t { regular = 0, semibold = 1, bold = 2 };
enum Align : std::int32_t { left = 0, centre = 1, right = 2 };

class Painter {
public:
    const vise_draw_api_v1* d = nullptr;
    float k = 1, ox = 0, oy = 0, vw = 0, vh = 0; // stage to screen

    // False when the host's draw table is too old or the screen size makes no sense.
    bool begin(const vise_draw_api_v1* draw);
    float sx(float x) const;
    float sy(float y) const;
    float stage_x(float px) const { return (px - ox) / k; }
    float stage_y(float py) const { return (py - oy) / k; }

    void fill(Rect r, Color c, float round = 0);
    void edge(Rect r, Color c, float round = 0, float thick = 1);
    void line(float x1, float y1, float x2, float y2, Color c, float thick);
    void gradient(Rect r, Color from, Color to, float round = 0);            // left to right
    void gradient_down(Rect r, Color from, Color to);
    void glow(Rect r, Color c, float round, float reach);
    void clip(Rect r);
    void unclip();

    // Text is placed by the middle of its line, as CSS does it. Sizes are the draft's CSS sizes.
    void text(float x, float cy, std::string_view s, float css, Weight w, Color c, Align align = left);
    float width(std::string_view s, float css, Weight w);
    const std::string& fit(std::string_view s, float css, Weight w, float room);                  // one line, "..." when cut
    const std::vector<std::string>& wrap(std::string_view s, float css, Weight w, float room, int lines, bool keep_end = false); // keep_end: a cut text keeps its last letters: "Shirt (worn... #12"
    // The texts of a card: the name in 13.5 on up to two lines, and what else to know in 12, `dot` further in. Three lines together at most.
    // reason: it says why the piece can't go on, and may take a fourth line when the row above the name is free
    struct CardText { const std::vector<std::string>*name, *more; };
    CardText card_text(std::string_view name, std::string_view more, float room, float dot, bool reason = false, bool above = false);

private:
    float size(float css) const;
    std::string shorten(std::string s, float css, Weight w, float room);
    std::unordered_map<std::string, std::vector<std::string>> wrapped_;
    int age_ = 0;
};

} // namespace ace

// VISE's HUD draw table without a graphics card. It follows core/src/dx12_imgui_overlay.cpp of VISE and Dear ImGui:
// text sizes are line heights, glyphs are baked at 12 sizes and stretched, gradients have square corners, canvases are
// filtered and have straight alpha. It is close, not identical: the real edges are anti-aliased a little differently.
#pragma once

#include <vise.h>

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

struct SoftDraw {
    int w = 0, h = 0;
    bool paint = false;           // false: only record and copy, for speed and for timing
    bool refuse_canvases = false; // frame_gen_compat = safe
    bool night = true;            // the picture behind the menu
    vise_draw_api_v1 table{};

    struct Text { std::string s; float x, y, w, h; float clip[4]; float px; float rgb[3]; };
    struct Canvas { int w = 0, h = 0; bool dirty = false; std::vector<std::uint8_t> staging, upload; };
    std::vector<Text> texts;      // of the current frame
    float ring[4]{};              // the last white outline of the frame: what has the keyboard
    std::map<std::uint32_t, Canvas> canvases;
    std::uint32_t next_canvas = 1;
    std::size_t max_canvases = 0, calls = 0, canvas_draws = 0, bytes = 0, clip_errors = 0;
    double flush_seconds = 0;     // the second copy, which VISE does after the callbacks

    SoftDraw();
    ~SoftDraw();
    void size(int width, int height);
    void begin();                 // a new frame: the game's picture
    void end();                   // what VISE does afterwards
    bool save(const std::filesystem::path& png) const;
    std::string all_text() const;

    // for the table
    struct Fonts;
    std::unique_ptr<Fonts> fonts;
    std::vector<float> pixels;    // r, g, b
    std::vector<std::array<float, 4>> clips;
    void blend(int x, int y, float r, float g, float b, float a);
};

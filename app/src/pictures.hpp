// Pictures made of letters, painted into plain pixel buffers. No VISE here and no threads: the art thread calls this.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ace {

struct Bitmap {
    int w = 0, h = 0;
    std::vector<std::uint8_t> rgba; // straight alpha, rows without gaps
    void reset(int width, int height)
    {
        w = width;
        h = height;
        rgba.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 0);
    }
};

// The five brightness steps of the art. Each has its own letters and its own ink, as in the draft.
inline constexpr std::string_view kRamp[5] = {".:_", "~=/7", "[]{}T", "YBQ$@", "ACEQ@"};
inline constexpr std::uint32_t kInk[5] = {0x34080D, 0x6A1420, 0xB51C2E, 0xFF3345, 0xFFFFFF};

// The draft's hash: 0 up to 1, the same for the same three numbers.
inline float hash01(std::uint32_t x, std::uint32_t y, std::uint32_t z)
{
    std::uint32_t h = x * 374761393u + y * 668265263u + z * 2147483647u;
    h = (h ^ h >> 13) * 1274126177u;
    return static_cast<float>(static_cast<double>(h ^ h >> 16) / 4294967296.0);
}

// The ramp's letters as small coverage pictures, drawn once by GDI with an installed monospace font.
class Glyphs {
public:
    void make(int cell_w, int cell_h, float em, int weight);
    int w() const { return w_; }
    int h() const { return h_; }
    // Writes one letter in its ink; the pixels around it stay transparent.
    void stamp(Bitmap& to, int x, int y, int level, int letter) const;

private:
    int w_ = 0, h_ = 0;
    std::vector<std::uint8_t> cover_[5];
};

// One item or person: `shape` is a name from kShapes, `cols` x `rows` letters.
void letter_picture(Bitmap& to, std::string_view shape, std::uint32_t seed, int cols, int rows, const Glyphs& glyphs);
Bitmap resize(const Bitmap& from, int w, int h);
void paste(Bitmap& to, const Bitmap& from, int x, int y);

// White text for the two very big words, which the overlay's own fonts are too small for. `top` is the top of the line.
// `same_width`: every character gets the room of a 0, so that a number does not jump when it changes.
void big_text(Bitmap& to, std::wstring_view text, float em, float x, float top, float spacing, bool same_width);

// Whether a point of a 100 x 100 box is inside a shape; used for the item pictures and for the spade.
struct Outline {
    struct Edge { float x1, y1, x2, y2; };
    std::vector<Edge> edges;
    bool has(float x, float y) const;
};
Outline outline(std::string_view path);
extern const char* const kSpade;

} // namespace ace

#include "pictures.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>

namespace ace {

// SVG path letters M L H V Q C Z, plus "E cx cy rx ry" for an ellipse. From the draft of the menu.
const char* const kSpade = "M50 3C57 22 95 38 95 62 95 80 77 86 64 78 60 75.5 57 72 54.5 68 55.5 83 61 91 71 97H29C39 91 44.5 83 45.5 68 43 72 40 75.5 36 78 23 86 5 80 5 62 5 38 43 22 50 3Z";

namespace {
constexpr struct { std::string_view name; const char* path; } kShapes[] = {
    {"tee", "M30 14 42 10Q50 17 58 10L70 14 86 30 75 41 68 35V88H32V35L25 41 14 30Z"},
    {"jacket", "M31 12 42 9 50 24 58 9 69 12 83 28 88 74 77 77 70 42V90H52V34L50 30 48 34V90H30V42L23 77 12 74 17 28Z"},
    {"pants", "M32 8H68L74 92H56L50 36 44 92H26Z"},
    {"shorts", "M28 22H72L80 72H55L50 46 45 72H20Z"},
    {"shoe", "M8 38Q20 45 30 34L38 32Q48 52 66 55 90 58 92 72V78H8Z"},
    {"cap", "M22 58Q22 24 52 24 78 24 79 54 94 56 98 66 80 62 60 62 40 60 22 66Z"},
    {"glasses", "M4 38H44Q50 34 56 38H96V48Q92 68 74 68 58 68 54 48 50 44 46 48 42 68 26 68 8 68 4 48Z"},
    {"mask", "M50 8Q78 8 78 44 78 78 50 92 22 78 22 44 22 8 50 8ZM32 40H45V48H32ZM55 40H68V48H55Z"},
    {"chain", "M20 10Q20 62 46 72L44 84 50 92 56 84 54 72Q80 62 80 10H73Q73 56 50 64 27 56 27 10Z"},
    {"watch", "M40 4H60L62 26Q76 34 76 50 76 66 62 74L60 96H40L38 74Q24 66 24 50 24 34 38 26ZE50 50 14 14"},
    {"hair", "M50 8Q82 8 82 46 82 62 76 70 78 42 62 34 44 42 26 38 22 50 24 70 18 62 18 46 18 8 50 8Z"},
    {"beard", "M20 30Q26 48 36 46 50 38 64 46 74 48 80 30 84 70 66 86 50 96 34 86 16 70 20 30ZM40 56H60V62H40Z"},
    {"ink", "M50 6 58 36 90 30 66 52 82 82 52 66 30 94 36 60 6 50 38 40Z"},
    {"person", "E50 25 17 19M36 48H64Q86 52 88 94H12Q14 52 36 48Z"},
    // not in the draft: the real lists have more kinds
    {"vest", "M28 10H40Q50 30 60 10H72Q70 34 82 44V90H18V44Q30 34 28 10Z"},
    {"dress", "M36 8H42Q50 20 58 8H64L68 28 62 44 82 92H18L38 44 32 28Z"},
    {"skirt", "M34 16H66L69 28 86 84H14L31 28Z"},
    {"sock", "M34 8H60V52L82 70Q90 88 74 91H60L34 68Z"},
    {"bag", "M32 36V28Q32 8 50 8 68 8 68 28V36H84L89 91H11L16 36ZM42 36H58V28Q58 18 50 18 42 18 42 28Z"},
    {"glove", "M34 92V64L14 46 22 36 36 46V16H45V42H48V9H57V42H60V13H69V46H72V24H80V62L70 92Z"},
    {"polish", "M41 6H59V42H41ZM30 48H70Q80 48 80 58V84Q80 92 72 92H28Q20 92 20 84V58Q20 48 30 48Z"},
    {"foot", "E24 24 10 14 E45 15 7 9 E60 17 6 8 E73 23 6 7 E84 33 5 6 M15 44Q40 28 85 44 92 58 74 66 68 80 66 94H34Q32 72 15 44Z"},
    {"ring", "E50 58 34 34 E50 58 21 21"},
    {"helmet", "M12 60Q12 12 52 12 90 12 90 56V88H64L56 62Z"},
    {"headphones", "M10 60Q10 10 50 10 90 10 90 60V88H68V54H78Q78 22 50 22 22 22 22 54H32V88H10Z"},
    {"bra", "M22 12H29L37 38Q50 50 63 38L71 12H78L88 52Q84 76 64 74 53 70 50 60 47 70 36 74 16 76 12 52Z"},
    {"briefs", "M10 28H90L85 50Q64 54 58 76H42Q36 54 15 50Z"},
    {"swimsuit", "M30 8H38Q40 32 50 34 60 32 62 8H70L74 36 66 54 78 76 58 93H42L22 76 34 54 26 36Z"},
    {"drop", "M50 6Q80 44 80 64 80 93 50 93 20 93 20 64 20 44 50 6Z"},
    {"eye", "M3 50Q50 4 97 50 50 96 3 50ZE50 50 17 17"},
    {"mouth", "M6 44Q28 22 50 34 72 22 94 44 78 82 50 82 22 82 6 44ZM22 46Q50 54 78 46 66 60 50 60 34 60 22 46Z"},
    {"brows", "M4 58Q20 28 46 40V54Q24 46 8 66ZM96 58Q80 28 54 40V54Q76 46 92 66Z"},
};

// Text drawn white on black by GDI; the brightness is the coverage.
class Ink {
public:
    Ink(int w, int h) : w_(w), h_(h), dc_(CreateCompatibleDC(nullptr))
    {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof info.bmiHeader;
        info.bmiHeader.biWidth = w;
        info.bmiHeader.biHeight = -h;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        bitmap_ = CreateDIBSection(dc_, &info, DIB_RGB_COLORS, &bits_, nullptr, 0);
        if (bitmap_)
            old_bitmap_ = SelectObject(dc_, bitmap_);
        SetBkMode(dc_, TRANSPARENT);
        SetTextColor(dc_, RGB(255, 255, 255));
    }
    ~Ink()
    {
        if (old_font_) SelectObject(dc_, old_font_);
        if (font_) DeleteObject(font_);
        if (old_bitmap_) SelectObject(dc_, old_bitmap_);
        if (bitmap_) DeleteObject(bitmap_);
        DeleteDC(dc_);
    }
    Ink(const Ink&) = delete;
    Ink& operator=(const Ink&) = delete;

    bool font(const wchar_t* face, float em, int weight)
    {
        const HFONT next = CreateFontW(-std::max(1, static_cast<int>(std::lround(em))), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, face);
        const HGDIOBJ previous = SelectObject(dc_, next);
        if (font_) DeleteObject(font_);
        else old_font_ = previous;
        font_ = next;
        wchar_t got[LF_FACESIZE]{};
        GetTextFaceW(dc_, LF_FACESIZE, got);
        return _wcsicmp(got, face) == 0;
    }
    HDC dc() const { return dc_; }
    std::uint8_t at(int x, int y) const { return bits_ ? static_cast<const std::uint8_t*>(bits_)[(y * w_ + x) * 4 + 1] : std::uint8_t{0}; }
    void wipe()
    {
        GdiFlush();
        if (bits_) std::fill_n(static_cast<std::uint32_t*>(bits_), static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_), 0u);
    }

private:
    int w_, h_;
    HDC dc_;
    HBITMAP bitmap_ = nullptr;
    HGDIOBJ old_bitmap_ = nullptr, old_font_ = nullptr;
    HFONT font_ = nullptr;
    void* bits_ = nullptr;
};
} // namespace

void Glyphs::make(int cell_w, int cell_h, float em, int weight)
{
    w_ = cell_w;
    h_ = cell_h;
    Ink ink(w_, h_);
    if (!ink.font(L"Cascadia Mono", em, weight) && !ink.font(L"Consolas", em, weight))
        ink.font(L"Courier New", em, weight); // every Windows has it
    TEXTMETRICW metrics{};
    GetTextMetricsW(ink.dc(), &metrics);
    SetTextAlign(ink.dc(), TA_CENTER | TA_TOP);
    for (int level = 0; level < 5; ++level) {
        cover_[level].clear();
        for (const char c : kRamp[level]) {
            ink.wipe();
            const wchar_t wide = static_cast<wchar_t>(c);
            TextOutW(ink.dc(), w_ / 2, (h_ - metrics.tmHeight) / 2, &wide, 1);
            GdiFlush();
            for (int y = 0; y < h_; ++y)
                for (int x = 0; x < w_; ++x)
                    cover_[level].push_back(ink.at(x, y));
        }
    }
}
void Glyphs::stamp(Bitmap& to, int x, int y, int level, int letter) const
{
    const std::uint8_t* cover = cover_[level].data() + static_cast<std::size_t>(letter) * static_cast<std::size_t>(w_ * h_);
    const std::uint32_t c = kInk[level], colour = (c >> 16 & 255) | (c & 0xFF00) | (c & 255) << 16;
    const int from_x = std::max(0, -x), to_x = std::min(w_, to.w - x);
    for (int j = std::max(0, -y); j < h_ && y + j < to.h; ++j) {
        auto* row = reinterpret_cast<std::uint32_t*>(to.rgba.data()) + static_cast<std::size_t>(y + j) * static_cast<std::size_t>(to.w) + x;
        const std::uint8_t* in = cover + j * w_;
        for (int i = from_x; i < to_x; ++i)
            row[i] = colour | static_cast<std::uint32_t>(in[i]) << 24;
    }
}

bool Outline::has(float x, float y) const
{
    bool in = false;
    for (const Edge& e : edges)
        if ((e.y1 > y) != (e.y2 > y) && x < e.x1 + (y - e.y1) * (e.x2 - e.x1) / (e.y2 - e.y1))
            in = !in;
    return in;
}
Outline outline(std::string_view path)
{
    Outline out;
    const std::string text(path);
    const char* p = text.c_str();
    float x = 0, y = 0, start_x = 0, start_y = 0;
    char command = 0;
    const auto to = [&](float nx, float ny) {
        out.edges.push_back({x, y, nx, ny});
        x = nx;
        y = ny;
    };
    const auto number = [&p] {
        char* end = nullptr;
        const float v = std::strtof(p, &end);
        p = end;
        return v;
    };
    while (true) {
        while (*p == ' ') ++p;
        if (!*p)
            return out;
        if (*p >= 'A' && *p <= 'Z') {
            command = *p++;
            if (command == 'Z') {
                to(start_x, start_y);
                continue;
            }
        }
        const char* const before = p;
        if (command == 'M') {
            x = start_x = number();
            y = start_y = number();
            command = 'L';
        } else if (command == 'L') {
            const float nx = number();
            to(nx, number());
        } else if (command == 'H') {
            to(number(), y);
        } else if (command == 'V') {
            to(x, number());
        } else if (command == 'Q' || command == 'C') {
            float c[6];
            const int n = command == 'Q' ? 4 : 6;
            for (int i = 0; i < n; ++i)
                c[i] = number();
            const float x0 = x, y0 = y;
            for (int i = 1; i <= 12; ++i) {
                const float t = static_cast<float>(i) / 12.f, u = 1 - t;
                if (n == 4)
                    to(u * u * x0 + 2 * u * t * c[0] + t * t * c[2], u * u * y0 + 2 * u * t * c[1] + t * t * c[3]);
                else
                    to(u * u * u * x0 + 3 * u * u * t * c[0] + 3 * u * t * t * c[2] + t * t * t * c[4],
                       u * u * u * y0 + 3 * u * u * t * c[1] + 3 * u * t * t * c[3] + t * t * t * c[5]);
            }
        } else if (command == 'E') {
            const float cx = number(), cy = number(), rx = number(), ry = number();
            x = cx + rx;
            y = cy;
            for (int i = 1; i <= 32; ++i)
                to(cx + rx * std::cos(static_cast<float>(i) * .19634954f), cy + ry * std::sin(static_cast<float>(i) * .19634954f));
        }
        if (p == before)
            return out; // not a path: stop instead of looping
    }
}

void letter_picture(Bitmap& to, std::string_view shape, std::uint32_t seed, int cols, int rows, const Glyphs& glyphs)
{
    const char* path = kShapes[0].path;
    for (const auto& s : kShapes)
        if (s.name == shape)
            path = s.path;
    static std::map<std::string, std::vector<float>> masks; // art thread only
    const float cw = static_cast<float>(glyphs.w()), ch = static_cast<float>(glyphs.h());
    std::vector<float>& mask = masks[std::string(path) + '/' + std::to_string(cols) + '/' + std::to_string(rows) + '/' + std::to_string(glyphs.w())];
    if (mask.empty()) {
        const Outline o = outline(path);
        const float scale = static_cast<float>(rows) * ch / 100.f, off = (static_cast<float>(cols) * cw - 100.f * scale) * .5f;
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < cols; ++c) {
                int in = 0;
                for (int s = 0; s < 16; ++s) {
                    const float px = (static_cast<float>(c) + (static_cast<float>(s % 4) + .5f) / 4.f) * cw;
                    const float py = (static_cast<float>(r) + (static_cast<float>(s / 4) + .5f) / 4.f) * ch;
                    in += o.has((px - off) / scale, py / scale);
                }
                mask.push_back(static_cast<float>(in) / 16.f);
            }
    }
    to.reset(cols * glyphs.w(), rows * glyphs.h());
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            const float a = mask[static_cast<std::size_t>(r * cols + c)];
            if (a < .25f)
                continue;
            const auto uc = static_cast<std::uint32_t>(c), ur = static_cast<std::uint32_t>(r);
            const float lit = a * (.95f - .6f * (static_cast<float>(c) / static_cast<float>(cols)) + .35f * (1 - static_cast<float>(r) / static_cast<float>(rows))) - .1f + .22f * hash01(uc, ur, seed);
            const int level = lit > .92f ? 4 : lit > .62f ? 3 : lit > .4f ? 2 : 1;
            glyphs.stamp(to, c * glyphs.w(), r * glyphs.h(), level, static_cast<int>(hash01(ur, uc, seed) * static_cast<float>(kRamp[level].size())));
        }
}

// Averages the source area under every target pixel, weighted by alpha.
Bitmap resize(const Bitmap& from, int w, int h)
{
    Bitmap out;
    out.reset(std::max(1, w), std::max(1, h));
    const float fx = static_cast<float>(from.w) / static_cast<float>(out.w), fy = static_cast<float>(from.h) / static_cast<float>(out.h);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            const float x0 = static_cast<float>(x) * fx, x1 = x0 + fx, y0 = static_cast<float>(y) * fy, y1 = y0 + fy;
            float sum[4]{}, area = 0;
            for (int j = static_cast<int>(y0); j < from.h && static_cast<float>(j) < y1; ++j)
                for (int i = static_cast<int>(x0); i < from.w && static_cast<float>(i) < x1; ++i) {
                    const float cover = (std::min(x1, static_cast<float>(i + 1)) - std::max(x0, static_cast<float>(i))) *
                                        (std::min(y1, static_cast<float>(j + 1)) - std::max(y0, static_cast<float>(j)));
                    const std::uint8_t* s = &from.rgba[static_cast<std::size_t>(j * from.w + i) * 4];
                    const float a = cover * static_cast<float>(s[3]);
                    for (int c = 0; c < 3; ++c)
                        sum[c] += a * static_cast<float>(s[c]);
                    sum[3] += a;
                    area += cover;
                }
            std::uint8_t* d = &out.rgba[static_cast<std::size_t>(y * out.w + x) * 4];
            if (sum[3] <= 0 || area <= 0)
                continue;
            for (int c = 0; c < 3; ++c)
                d[c] = static_cast<std::uint8_t>(std::clamp(sum[c] / sum[3] + .5f, 0.f, 255.f));
            d[3] = static_cast<std::uint8_t>(std::clamp(sum[3] / area + .5f, 0.f, 255.f));
        }
    return out;
}
void paste(Bitmap& to, const Bitmap& from, int x, int y)
{
    for (int j = std::max(0, -y); j < from.h && y + j < to.h; ++j)
        for (int i = std::max(0, -x); i < from.w && x + i < to.w; ++i)
            std::copy_n(&from.rgba[static_cast<std::size_t>(j * from.w + i) * 4], 4, &to.rgba[static_cast<std::size_t>((y + j) * to.w + x + i) * 4]);
}

void big_text(Bitmap& to, std::wstring_view text, float em, float x, float top, float spacing, bool same_width)
{
    Ink ink(to.w, to.h);
    if (!ink.font(L"Segoe UI Variable Display", em, FW_BOLD))
        ink.font(L"Segoe UI", em, FW_BOLD);
    ink.wipe();
    // letter by letter: GDI's own extra spacing is whole pixels only
    float at = x;
    SIZE zero{}, size{};
    GetTextExtentPoint32W(ink.dc(), L"0", 1, &zero);
    for (const wchar_t c : text) {
        GetTextExtentPoint32W(ink.dc(), &c, 1, &size);
        const float room = static_cast<float>(same_width ? zero.cx : size.cx);
        TextOutW(ink.dc(), static_cast<int>(std::lround(at + (room - static_cast<float>(size.cx)) * .5f)), static_cast<int>(std::lround(top)), &c, 1);
        at += room + spacing;
    }
    GdiFlush();
    for (int j = 0; j < to.h; ++j)
        for (int i = 0; i < to.w; ++i)
            if (const std::uint8_t a = ink.at(i, j)) {
                std::uint8_t* d = &to.rgba[static_cast<std::size_t>(j * to.w + i) * 4];
                d[0] = d[1] = d[2] = 255;
                d[3] = std::max(d[3], a);
            }
}

} // namespace ace

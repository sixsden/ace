#include <array>
#include "soft_draw.hpp"

#include <windows.h>
#include <wincodec.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace {
constexpr float kBaked[] = {11, 12, 13, 14, 15, 16, 18, 20, 24, 28, 32, 40};
SoftDraw& of(void* ctx) { return *static_cast<SoftDraw*>(ctx); }
std::vector<std::uint32_t> decode(const char* s, std::size_t n)
{
    std::vector<std::uint32_t> out;
    for (std::size_t i = 0; i < n;) {
        const auto c = static_cast<unsigned char>(s[i]);
        const int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        std::uint32_t v = more == 0 ? c : c & (0x3F >> more);
        for (int k = 1; k <= more && i + static_cast<std::size_t>(k) < n; ++k) v = v << 6 | (static_cast<unsigned char>(s[i + static_cast<std::size_t>(k)]) & 0x3F);
        out.push_back(v);
        i += static_cast<std::size_t>(more) + 1;
    }
    return out;
}
} // namespace

struct SoftDraw::Fonts {
    struct Glyph { int w = 0, h = 0; float ox = 0, oy = 0, advance = 0; std::vector<float> cover; };
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT font[3]{};
    std::map<std::uint64_t, Glyph> glyphs;
    Fonts()
    {
        const wchar_t* faces[3] = {L"Segoe UI", L"Segoe UI Semibold", L"Segoe UI"};
        for (int i = 0; i < 3; ++i)
            font[i] = CreateFontW(-2048, 0, 0, 0, i == 2 ? 700 : i == 1 ? 600 : 400, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, 0, ANTIALIASED_QUALITY, 0, faces[i]);
    }
    ~Fonts()
    {
        SelectObject(dc, GetStockObject(SYSTEM_FONT));
        for (const HFONT f : font) DeleteObject(f);
        DeleteDC(dc);
    }
    const Glyph& get(int weight, int size, std::uint32_t c)
    {
        const std::uint64_t key = static_cast<std::uint64_t>(weight) << 40 | static_cast<std::uint64_t>(size) << 32 | c;
        if (const auto it = glyphs.find(key); it != glyphs.end()) return it->second;
        Glyph g;
        SelectObject(dc, font[weight]);
        const float em = kBaked[size] / 1.33008f, scale = em / 2048.f;
        MAT2 same{{0, 1}, {0, 0}, {0, 0}, {0, 1}}, shrink = same;
        const auto fix = static_cast<LONG>(scale * 65536.f);
        std::memcpy(&shrink.eM11, &fix, 4);
        std::memcpy(&shrink.eM22, &fix, 4);
        GLYPHMETRICS m{};
        const wchar_t ch = static_cast<wchar_t>(c);
        GetGlyphOutlineW(dc, ch, GGO_METRICS | GGO_UNHINTED, &m, 0, nullptr, &same);
        g.advance = static_cast<float>(m.gmCellIncX) * scale;
        const DWORD need = GetGlyphOutlineW(dc, ch, GGO_GRAY8_BITMAP | GGO_UNHINTED, &m, 0, nullptr, &shrink);
        if (need != GDI_ERROR && need > 0) {
            std::vector<std::uint8_t> raw(need);
            GetGlyphOutlineW(dc, ch, GGO_GRAY8_BITMAP | GGO_UNHINTED, &m, need, raw.data(), &shrink);
            g.w = static_cast<int>(m.gmBlackBoxX);
            g.h = static_cast<int>(m.gmBlackBoxY);
            g.ox = static_cast<float>(m.gmptGlyphOrigin.x);
            g.oy = static_cast<float>(m.gmptGlyphOrigin.y);
            const std::size_t pitch = (static_cast<std::size_t>(g.w) + 3) & ~std::size_t{3};
            for (int y = 0; y < g.h; ++y)
                for (int x = 0; x < g.w; ++x)
                    g.cover.push_back(static_cast<float>(raw[static_cast<std::size_t>(y) * pitch + static_cast<std::size_t>(x)]) / 64.f);
        }
        return glyphs.emplace(key, std::move(g)).first->second;
    }
};

namespace {
int nearest(float px)
{
    int best = 0;
    float ratio = 1e9f;
    for (int i = 0; i < 12; ++i)
        if (const float r = kBaked[i] > px ? kBaked[i] / px : px / kBaked[i]; r < ratio) ratio = r, best = i;
    return best;
}
float text_width(SoftDraw& s, vise_str_view_t t, float px, int weight)
{
    const int size = nearest(px);
    float w = 0;
    for (const std::uint32_t c : decode(t.data, t.len)) w += s.fonts->get(weight, size, c).advance;
    return w * px / kBaked[size];
}
// Signed distance to a rounded box.
float box(float px, float py, float x0, float y0, float x1, float y1, float r)
{
    r = std::min({r, (x1 - x0) * .5f, (y1 - y0) * .5f});
    const float qx = std::fabs(px - (x0 + x1) * .5f) - (x1 - x0) * .5f + r, qy = std::fabs(py - (y0 + y1) * .5f) - (y1 - y0) * .5f + r;
    return std::hypot(std::max(qx, 0.f), std::max(qy, 0.f)) + std::min(std::max(qx, qy), 0.f) - r;
}
template <class F> void each(SoftDraw& s, float x0, float y0, float x1, float y1, F f)
{
    const auto& c = s.clips.back();
    const int ax = std::max(static_cast<int>(std::floor(std::max(x0, c[0]))), 0), ay = std::max(static_cast<int>(std::floor(std::max(y0, c[1]))), 0);
    const int bx = std::min(static_cast<int>(std::ceil(std::min(x1, c[2]))), s.w), by = std::min(static_cast<int>(std::ceil(std::min(y1, c[3]))), s.h);
    for (int y = ay; y < by; ++y)
        for (int x = ax; x < bx; ++x) f(x, y, static_cast<float>(x) + .5f, static_cast<float>(y) + .5f);
}
void VISE_CALL rect(void* ctx, float x, float y, float w, float h, float r, float g, float b, float a, float round)
{
    SoftDraw& s = of(ctx);
    ++s.calls;
    if (!s.paint) return;
    each(s, x - 1, y - 1, x + w + 1, y + h + 1, [&](int ix, int iy, float px, float py) {
        s.blend(ix, iy, r, g, b, a * std::clamp(.5f - box(px, py, x, y, x + w, y + h, round), 0.f, 1.f)); });
}
void VISE_CALL outline(void* ctx, float x, float y, float w, float h, float r, float g, float b, float a, float round, float thick)
{
    SoftDraw& s = of(ctx);
    ++s.calls;
    if (r > .95f && g > .95f && b > .95f) s.ring[0] = x, s.ring[1] = y, s.ring[2] = x + w, s.ring[3] = y + h;
    if (!s.paint) return;
    each(s, x - thick, y - thick, x + w + thick, y + h + thick, [&](int ix, int iy, float px, float py) {
        const float d = std::fabs(box(px, py, x + .5f, y + .5f, x + w - .5f, y + h - .5f, round)) - thick * .5f;
        s.blend(ix, iy, r, g, b, a * std::clamp(.5f - d, 0.f, 1.f)); });
}
void VISE_CALL line(void* ctx, float x1, float y1, float x2, float y2, float r, float g, float b, float a, float thick)
{
    SoftDraw& s = of(ctx);
    ++s.calls;
    if (!s.paint) return;
    x1 += .5f, y1 += .5f, x2 += .5f, y2 += .5f;
    const float dx = x2 - x1, dy = y2 - y1, len = std::max(dx * dx + dy * dy, 1e-6f);
    each(s, std::min(x1, x2) - thick, std::min(y1, y2) - thick, std::max(x1, x2) + thick, std::max(y1, y2) + thick, [&](int ix, int iy, float px, float py) {
        const float t = std::clamp(((px - x1) * dx + (py - y1) * dy) / len, 0.f, 1.f);
        const float d = std::hypot(px - x1 - t * dx, py - y1 - t * dy) - thick * .5f;
        s.blend(ix, iy, r, g, b, a * std::clamp(.5f - d, 0.f, 1.f)); });
}
void VISE_CALL gradient(void* ctx, float x, float y, float w, float h, float r0, float g0, float b0, float a0, float r1, float g1, float b1, float a1, std::int32_t direction)
{
    SoftDraw& s = of(ctx);
    ++s.calls;
    if (!s.paint || w <= 0 || h <= 0) return;
    each(s, x, y, x + w, y + h, [&](int ix, int iy, float px, float py) {
        if (px < x || py < y || px > x + w || py > y + h) return;
        const float t = direction == VISE_GRADIENT_VERTICAL ? (py - y) / h : (px - x) / w;
        s.blend(ix, iy, r0 + (r1 - r0) * t, g0 + (g1 - g0) * t, b0 + (b1 - b0) * t, a0 + (a1 - a0) * t); });
}
void VISE_CALL text(void* ctx, float x, float y, vise_str_view_t t, float px, std::int32_t weight, float r, float g, float b, float a, std::int32_t align)
{
    SoftDraw& s = of(ctx);
    ++s.calls;
    if (!t.data || !t.len || px <= 0) return;
    const float width = text_width(s, t, px, weight);
    if (align == VISE_TEXT_ALIGN_CENTER) x -= width * .5f;
    if (align == VISE_TEXT_ALIGN_RIGHT) x -= width;
    x = std::round(x), y = std::round(y);
    const auto& c = s.clips.back();
    s.texts.push_back({std::string(t.data, t.len), x, y, width, px, {c[0], c[1], c[2], c[3]}, px, {r, g, b}});
    if (!s.paint) return;
    const int size = nearest(px);
    const float scale = px / kBaked[size], ascent = kBaked[size] / 1.33008f * 1.0791f;
    for (const std::uint32_t code : decode(t.data, t.len)) {
        const auto& glyph = s.fonts->get(weight, size, code);
        const float gx = x + glyph.ox * scale, gy = y + (std::round(ascent) - glyph.oy) * scale;
        if (!glyph.cover.empty())
            each(s, gx - 1, gy - 1, gx + static_cast<float>(glyph.w) * scale + 1, gy + static_cast<float>(glyph.h) * scale + 1, [&](int ix, int iy, float cx, float cy) {
                const float u = (cx - gx) / scale - .5f, v = (cy - gy) / scale - .5f;
                const int i = static_cast<int>(std::floor(u)), j = static_cast<int>(std::floor(v));
                const auto at = [&](int p, int q) { return p < 0 || q < 0 || p >= glyph.w || q >= glyph.h ? 0.f : glyph.cover[static_cast<std::size_t>(q * glyph.w + p)]; };
                const float fu = u - static_cast<float>(i), fv = v - static_cast<float>(j);
                const float cover = (at(i, j) * (1 - fu) + at(i + 1, j) * fu) * (1 - fv) + (at(i, j + 1) * (1 - fu) + at(i + 1, j + 1) * fu) * fv;
                if (cover > 0) s.blend(ix, iy, r, g, b, a * cover); });
        x += glyph.advance * scale;
    }
}
void VISE_CALL measure(void* ctx, vise_str_view_t t, float px, std::int32_t weight, float* w, float* h)
{
    if (w) *w = t.data && t.len ? text_width(of(ctx), t, px, weight) : 0;
    if (h) *h = px;
}
void VISE_CALL push(void* ctx, float x, float y, float w, float h)
{
    SoftDraw& s = of(ctx);
    const auto c = s.clips.back();
    s.clips.push_back({std::max(c[0], x), std::max(c[1], y), std::min(c[2], x + w), std::min(c[3], y + h)});
}
void VISE_CALL pop(void* ctx)
{
    SoftDraw& s = of(ctx);
    if (s.clips.size() > 1) s.clips.pop_back();
    else ++s.clip_errors;
}
std::uint32_t VISE_CALL create(void* ctx, std::uint32_t w, std::uint32_t h)
{
    SoftDraw& s = of(ctx);
    if (s.refuse_canvases || !w || !h || w > 1024 || h > 1024 || s.canvases.size() >= 16) return 0;
    auto& c = s.canvases[s.next_canvas];
    c.w = static_cast<int>(w), c.h = static_cast<int>(h);
    c.staging.assign(static_cast<std::size_t>(w) * h * 4, 0);
    c.upload = c.staging;
    s.max_canvases = std::max(s.max_canvases, s.canvases.size());
    return s.next_canvas++;
}
std::int32_t VISE_CALL update(void* ctx, std::uint32_t id, const std::uint8_t* rgba, std::size_t len, std::uint32_t stride)
{
    SoftDraw& s = of(ctx);
    const auto it = s.canvases.find(id);
    if (it == s.canvases.end() || !rgba || stride != static_cast<std::uint32_t>(it->second.w) * 4 || len < it->second.staging.size()) return 0;
    std::memcpy(it->second.staging.data(), rgba, it->second.staging.size());
    it->second.dirty = true;
    s.bytes += it->second.staging.size();
    return 1;
}
std::int32_t VISE_CALL canvas(void* ctx, std::uint32_t id, float x, float y, float w, float h, float r, float g, float b, float a)
{
    SoftDraw& s = of(ctx);
    const auto it = s.canvases.find(id);
    if (it == s.canvases.end()) return 0;
    ++s.calls, ++s.canvas_draws;
    if (!s.paint) return 1;
    const auto& c = it->second;
    each(s, x, y, x + w, y + h, [&](int ix, int iy, float px, float py) {
        if (px < x || py < y || px > x + w || py > y + h) return;
        const float u = (px - x) / w * static_cast<float>(c.w) - .5f, v = (py - y) / h * static_cast<float>(c.h) - .5f;
        const int i = static_cast<int>(std::floor(u)), j = static_cast<int>(std::floor(v));
        const float fu = u - static_cast<float>(i), fv = v - static_cast<float>(j);
        float sum[4]{};
        for (int k = 0; k < 4; ++k) {
            const float weight = (k & 1 ? fu : 1 - fu) * (k & 2 ? fv : 1 - fv);
            const int p = std::clamp(i + (k & 1), 0, c.w - 1), q = std::clamp(j + (k >> 1), 0, c.h - 1);
            const std::uint8_t* at = &c.staging[static_cast<std::size_t>(q * c.w + p) * 4];
            for (int m = 0; m < 4; ++m) sum[m] += weight * static_cast<float>(at[m]) / 255.f;
        }
        s.blend(ix, iy, sum[0] * r, sum[1] * g, sum[2] * b, sum[3] * a); });
    return 1;
}
void VISE_CALL destroy(void* ctx, std::uint32_t id) { of(ctx).canvases.erase(id); }
} // namespace

SoftDraw::SoftDraw() : fonts(std::make_unique<Fonts>())
{
    table.size = sizeof table;
    table.ctx = this;
    table.draw_rect = rect;
    table.draw_rect_outline = outline;
    table.draw_line = line;
    table.draw_text_px = text;
    table.measure_text_px = measure;
    table.draw_rect_gradient = gradient;
    table.push_clip_rect = push;
    table.pop_clip_rect = pop;
    table.create_canvas = create;
    table.update_canvas = update;
    table.draw_canvas = canvas;
    table.destroy_canvas = destroy;
}
SoftDraw::~SoftDraw() = default;
void SoftDraw::size(int width, int height)
{
    w = width, h = height;
    table.viewport_width = static_cast<float>(w), table.viewport_height = static_cast<float>(h);
    pixels.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3, 0);
}
void SoftDraw::blend(int x, int y, float r, float g, float b, float a)
{
    if (a <= 0) return;
    a = std::min(a, 1.f);
    float* p = &pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 3];
    p[0] += (r - p[0]) * a, p[1] += (g - p[1]) * a, p[2] += (b - p[2]) * a;
}
void SoftDraw::begin()
{
    texts.clear();
    std::fill(std::begin(ring), std::end(ring), 0.f);
    calls = canvas_draws = 0;
    clips.assign(1, {0, 0, static_cast<float>(w), static_cast<float>(h)});
    if (!paint) return;
    // The game's picture: a stand-in street with a grey person in the right third, by day or by night.
    const auto fw = static_cast<float>(w), fh = static_cast<float>(h), k = std::min(fw / 1600, fh / 900), cx = fw * .5f + 552 * k, oy = (fh - 900 * k) * .5f;
    if (night) {
        gradient(this, 0, 0, fw, fh * .62f, .05f, .04f, .09f, 1, .20f, .08f, .12f, 1, 1);
        gradient(this, 0, fh * .62f, fw, fh * .38f, .10f, .08f, .09f, 1, .05f, .05f, .06f, 1, 1);
    } else {
        gradient(this, 0, 0, fw, fh * .62f, .36f, .62f, .90f, 1, .93f, .86f, .74f, 1, 1);
        gradient(this, 0, fh * .62f, fw, fh * .38f, .74f, .70f, .64f, 1, .55f, .53f, .50f, 1, 1);
        for (int i = 0; i < 9; ++i)
            rect(this, fw * static_cast<float>(i) / 9, fh * (.30f + .05f * static_cast<float>(i * 7 % 4)), fw / 10, fh * .34f, .85f, .80f - .03f * static_cast<float>(i % 3), .74f, 1, 0);
    }
    const auto part = [&](float x, float y, float pw, float ph, float r) { rect(this, cx + x * k, oy + y * k, pw * k, ph * k, .34f, .30f, .31f, 1, r * k); };
    part(-26, 170, 52, 66, 26), part(-10, 230, 20, 26, 4), part(-54, 250, 108, 210, 24), part(-82, 256, 30, 200, 14), part(52, 256, 30, 200, 14);
    part(-50, 440, 46, 370, 10), part(4, 440, 46, 370, 10), part(-62, 800, 56, 20, 8), part(4, 800, 56, 20, 8);
}
void SoftDraw::end()
{
    const auto start = std::chrono::steady_clock::now();
    for (auto& [id, c] : canvases)
        if (c.dirty) {
            std::memcpy(c.upload.data(), c.staging.data(), c.staging.size());
            c.dirty = false;
        }
    flush_seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    if (clips.size() != 1) ++clip_errors;
}
std::string SoftDraw::all_text() const
{
    std::string out;
    for (const Text& t : texts) out += t.s + '\n';
    return out;
}
bool SoftDraw::save(const std::filesystem::path& png) const
{
    std::vector<std::uint8_t> out;
    out.reserve(pixels.size());
    for (std::size_t i = 0; i < pixels.size(); i += 3)
        for (const int c : {2, 1, 0}) out.push_back(static_cast<std::uint8_t>(std::clamp(pixels[i + static_cast<std::size_t>(c)] * 255.f + .5f, 0.f, 255.f)));
    IWICImagingFactory* factory = nullptr;
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    bool ok = SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) && SUCCEEDED(factory->CreateStream(&stream)) &&
              SUCCEEDED(stream->InitializeFromFilename(png.c_str(), GENERIC_WRITE)) && SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
              SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache)) && SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
              SUCCEEDED(frame->SetSize(static_cast<UINT>(w), static_cast<UINT>(h))) && SUCCEEDED(frame->SetPixelFormat(&format)) &&
              SUCCEEDED(frame->WritePixels(static_cast<UINT>(h), static_cast<UINT>(w) * 3, static_cast<UINT>(out.size()), out.data())) && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
    if (frame) frame->Release();
    if (encoder) encoder->Release();
    if (stream) stream->Release();
    if (factory) factory->Release();
    return ok;
}

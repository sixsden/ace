#include "painter.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace ace {
namespace {
// VISE's sizes are the whole line, ascent to descent; a CSS size is the em. For Segoe UI the line is 1.33 em.
constexpr float kLine = 1.33f;
constexpr float kBaked[] = {11, 12, 13, 14, 15, 16, 18, 20, 24, 28, 32, 40}; // V/core/include/vise/overlay_asset_validation.hpp
vise_str_view_t view(std::string_view s) { return {s.data(), s.size()}; }
// The byte before `at` where a character starts.
std::size_t back(std::string_view s, std::size_t at)
{
    do --at; while (at > 0 && (static_cast<unsigned char>(s[at]) & 0xC0) == 0x80);
    return at;
}
} // namespace

bool Painter::begin(const vise_draw_api_v1* draw)
{
    if (!draw || draw->size < offsetof(vise_draw_api_v1, destroy_canvas) + sizeof(draw->destroy_canvas))
        return false;
    d = draw;
    vw = draw->viewport_width;
    vh = draw->viewport_height;
    if (!(vw >= 320.f) || !(vh >= 200.f) || vw > 32768.f || vh > 32768.f)
        return false;
    const float scale = std::min(vw / 1600.f, vh / 900.f);
    if (scale != k || ++age_ > 120) { // a weight is baked the first time it is used, so early widths can be wrong
        wrapped_.clear();
        age_ = 0;
    }
    k = scale;
    ox = std::round((vw - 1600.f * k) * .5f);
    oy = std::round((vh - 900.f * k) * .5f);
    return true;
}
float Painter::sx(float x) const { return std::round(ox + x * k); }
float Painter::sy(float y) const { return std::round(oy + y * k); }

void Painter::fill(Rect r, Color c, float round)
{
    const float x = sx(r.x), y = sy(r.y);
    d->draw_rect(d->ctx, x, y, std::max(1.f, sx(r.right()) - x), std::max(1.f, sy(r.bottom()) - y), c.r, c.g, c.b, c.a, round * k);
}
void Painter::edge(Rect r, Color c, float round, float thick)
{
    const float x = sx(r.x), y = sy(r.y);
    d->draw_rect_outline(d->ctx, x, y, sx(r.right()) - x, sy(r.bottom()) - y, c.r, c.g, c.b, c.a, round * k, std::max(1.f, std::round(thick * k)));
}
void Painter::line(float x1, float y1, float x2, float y2, Color c, float thick)
{
    d->draw_line(d->ctx, ox + x1 * k, oy + y1 * k, ox + x2 * k, oy + y2 * k, c.r, c.g, c.b, c.a, std::max(1.f, thick * k));
}
void Painter::gradient(Rect r, Color from, Color to, float round)
{
    const float x = sx(r.x), y = sy(r.y), w = sx(r.right()) - x, h = sy(r.bottom()) - y;
    if (w <= 0 || h <= 0)
        return;
    const float cap = std::min(std::ceil(round * k), std::floor(w * .5f));
    if (cap < 1.f) {
        d->draw_rect_gradient(d->ctx, x, y, w, h, from.r, from.g, from.b, from.a, to.r, to.g, to.b, to.a, VISE_GRADIENT_HORIZONTAL);
        return;
    }
    // The table's gradient has square corners: the two ends are plain rounded shapes, cut to their own strip.
    const Color a = mix(from, to, cap * .5f / w), b = mix(from, to, 1.f - cap * .5f / w);
    d->push_clip_rect(d->ctx, x, y, cap, h);
    d->draw_rect(d->ctx, x, y, w, h, a.r, a.g, a.b, a.a, round * k);
    d->pop_clip_rect(d->ctx);
    if (w > 2 * cap)
        d->draw_rect_gradient(d->ctx, x + cap, y, w - 2 * cap, h, a.r, a.g, a.b, a.a, b.r, b.g, b.b, b.a, VISE_GRADIENT_HORIZONTAL);
    d->push_clip_rect(d->ctx, x + w - cap, y, cap, h);
    d->draw_rect(d->ctx, x, y, w, h, b.r, b.g, b.b, b.a, round * k);
    d->pop_clip_rect(d->ctx);
}
void Painter::gradient_down(Rect r, Color from, Color to)
{
    const float x = sx(r.x), y = sy(r.y);
    d->draw_rect_gradient(d->ctx, x, y, sx(r.right()) - x, sy(r.bottom()) - y, from.r, from.g, from.b, from.a, to.r, to.g, to.b, to.a, VISE_GRADIENT_VERTICAL);
}
void Painter::glow(Rect r, Color c, float round, float reach)
{
    constexpr int n = 8;
    c.a /= 2.f * n;
    for (int i = n; i > 0; --i) {
        const float by = reach * static_cast<float>(i) / n;
        fill(r.grow(by), c, round + by);
    }
}
void Painter::clip(Rect r)
{
    const float x = sx(r.x), y = sy(r.y);
    d->push_clip_rect(d->ctx, x, y, std::max(0.f, sx(r.right()) - x), std::max(0.f, sy(r.bottom()) - y));
}
void Painter::unclip() { d->pop_clip_rect(d->ctx); }

float Painter::size(float css) const
{
    const float want = std::max(css * k * kLine, 12.f);
    float best = kBaked[0];
    for (const float b : kBaked)
        if (std::fabs(b - want) < std::fabs(best - want))
            best = b;
    return std::fabs(best - want) <= want * .06f ? best : want; // a baked size is sharp, a stretched one is not
}
void Painter::text(float x, float cy, std::string_view s, float css, Weight w, Color c, Align align)
{
    if (s.empty())
        return;
    const float px = size(css);
    d->draw_text_px(d->ctx, ox + x * k, oy + cy * k - px * .5f, view(s), px, w, c.r, c.g, c.b, c.a, align);
}
float Painter::width(std::string_view s, float css, Weight w)
{
    float width = 0, height = 0;
    if (!s.empty())
        d->measure_text_px(d->ctx, view(s), size(css), w, &width, &height);
    return width / k;
}
std::string Painter::shorten(std::string s, float css, Weight w, float room)
{
    while (!s.empty() && width(s + "...", css, w) > room) {
        // big steps first, so a very long text does not take a measurement for every letter
        const float over = width(s + "...", css, w) / std::max(room, 1.f);
        const std::size_t keep = over > 1.3f ? static_cast<std::size_t>(static_cast<float>(s.size()) / over * 1.1f) : s.size();
        s.resize(keep < s.size() ? back(s, keep + 1) : back(s, s.size()));
    }
    while (!s.empty() && s.back() == ' ')
        s.pop_back();
    return s + "...";
}
const std::string& Painter::fit(std::string_view s, float css, Weight w, float room) { return wrap(s, css, w, room, 1).front(); }
Painter::CardText Painter::card_text(std::string_view name, std::string_view more, float room, float dot, bool reason, bool above)
{
    const auto& lines = wrap(name, 13.5f, semibold, room, 2, true);
    return {&lines, &wrap(more, 12, regular, room - dot, lines.size() > 1 && (above || !reason) ? 1 : 2, !reason)};
}
const std::vector<std::string>& Painter::wrap(std::string_view s, float css, Weight w, float room, int lines, bool keep_end)
{
    std::string key(s);
    key += '\1' + std::to_string(css) + '/' + std::to_string(static_cast<int>(w)) + '/' + std::to_string(room) + '/' + std::to_string(lines) + (keep_end ? "e" : "");
    if (const auto it = wrapped_.find(key); it != wrapped_.end())
        return it->second;
    std::vector<std::string> out;
    std::string line;
    std::size_t at = 0;
    while (at < s.size()) {
        std::size_t end = s.find(' ', at);
        if (end == std::string_view::npos)
            end = s.size();
        const std::string word(s.substr(at, end - at));
        const std::string longer = line.empty() ? word : line + ' ' + word;
        if (static_cast<int>(out.size()) + 1 >= lines) { // the last line takes the rest and is cut
            line = line.empty() ? std::string(s.substr(at)) : line + ' ' + std::string(s.substr(at));
            break;
        }
        if (line.empty() || width(longer, css, w) <= room) {
            line = longer;
        } else {
            out.push_back(std::move(line));
            line.clear();
            continue; // the same word starts the next line
        }
        at = end + 1;
    }
    out.push_back(std::move(line));
    for (std::string& one : out)
        if (width(one, css, w) > room) {
            std::string end;
            if (keep_end && &one == &out.back()) {
                std::size_t from = one.size();
                while (from > 0 && width(std::string_view(one).substr(back(one, from)), css, w) < room * .5f)
                    from = back(one, from);
                end = one.substr(from);
                one.resize(from);
            }
            one = shorten(std::move(one), css, w, room - width(end, css, w)) + end;
        }
    return wrapped_.emplace(std::move(key), std::move(out)).first->second;
}

} // namespace ace

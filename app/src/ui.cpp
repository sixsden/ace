#include "ui.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ace {
namespace {
bool continues(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }
std::size_t before(const std::string& s, std::size_t at)
{
    if (at == 0) return 0;
    do --at; while (at > 0 && continues(s[at]));
    return at;
}
std::size_t after(const std::string& s, std::size_t at)
{
    if (at >= s.size()) return s.size();
    do ++at; while (at < s.size() && continues(s[at]));
    return at;
}
} // namespace

void TextField::set(std::string value)
{
    text = std::move(value);
    caret = text.size();
    all = false;
}
void TextField::insert(std::string_view value)
{
    if (all) {
        text.clear();
        caret = 0;
        all = false;
    }
    const std::string fits = one_line(value, limit - std::min(limit, text.size()));
    text.insert(caret, fits);
    caret += fits.size();
}
std::string one_line(std::string_view text, std::size_t limit)
{
    std::string out;
    for (const char c : text) {
        const auto u = static_cast<unsigned char>(c);
        if (u >= 0x20 && u != 0x7F)
            out += c;
        else if ((c == '\n' || c == '\t') && !out.empty())
            out += ' ';
    }
    if (out.size() > limit) {
        std::size_t cut = limit;
        while (cut > 0 && continues(out[cut]))
            --cut;
        out.resize(cut);
    }
    return out;
}

void Ui::begin(const std::vector<KeyEvent>& keys, bool fresh)
{
    keys_ = keys;
    if (fresh) {
        ring = false;
        dragging_ = 0;
        before_.clear();
    }
    if (mouse.clicked)
        ring = false;
    if (!mouse.down)
        dragging_ = 0;
    ++blink_;
}
bool Ui::key(std::uint32_t vk, std::uint32_t mods)
{
    const auto it = std::find_if(keys_.begin(), keys_.end(), [&](const KeyEvent& e) { return e.vk == vk && (e.mods & 7u) == mods; });
    if (it == keys_.end())
        return false;
    keys_.erase(it);
    ring = true;
    return true;
}
bool Ui::has_text() const
{
    return std::any_of(keys_.begin(), keys_.end(), [](const KeyEvent& e) { return !e.text.empty() && e.text != " "; });
}
std::string Ui::typed()
{
    std::string out;
    std::erase_if(keys_, [&](const KeyEvent& e) {
        out += e.text;
        return !e.text.empty();
    });
    return out;
}
bool Ui::stop(Id id, Rect r, float round)
{
    if (!allowed(r))
        return false;
    stops_.push_back({id, r, round});
    if (clicked(r)) {
        focus = id;
        return true;
    }
    return focus == id && (key(VK_RETURN) || key(VK_SPACE));
}
void Ui::end()
{
    const auto at = std::find_if(stops_.begin(), stops_.end(), [this](const Stop& s) { return s.id == focus; });
    if (stops_.empty()) {
        focus = 0;
    } else if (at == stops_.end()) {
        focus = std::any_of(stops_.begin(), stops_.end(), [this](const Stop& s) { return s.id == home_; }) ? home_ : stops_.front().id;
    } else {
        const auto n = static_cast<int>(stops_.size()), i = static_cast<int>(at - stops_.begin());
        const Rect from = at->r;
        if (key(VK_TAB)) {
            focus = stops_[static_cast<std::size_t>((i + 1) % n)].id;
        } else if (key(VK_TAB, VISE_KEY_MOD_SHIFT)) {
            focus = stops_[static_cast<std::size_t>((i + n - 1) % n)].id;
        } else {
            const int dx = key(VK_RIGHT) ? 1 : key(VK_LEFT) ? -1 : 0, dy = dx ? 0 : key(VK_DOWN) ? 1 : key(VK_UP) ? -1 : 0;
            if (dx || dy) { // the nearest stop on that side; being off to the side counts three times
                float best = 1e9f;
                for (const Stop& s : stops_) {
                    if (s.id == focus)
                        continue;
                    const float ahead = dx > 0 ? s.r.x - from.right() : dx < 0 ? from.x - s.r.right() : dy > 0 ? s.r.y - from.bottom() : from.y - s.r.bottom();
                    if (ahead < -2)
                        continue;
                    const float aside = dx ? std::max({0.f, s.r.y - from.bottom(), from.y - s.r.bottom()}) + .1f * std::fabs(s.r.cy() - from.cy())
                                           : std::max({0.f, s.r.x - from.right(), from.x - s.r.right()}) + .1f * std::fabs(s.r.cx() - from.cx());
                    if (const float cost = std::max(0.f, ahead) + 3 * aside; cost < best) {
                        best = cost;
                        focus = s.id;
                    }
                }
            }
        }
    }
    if (ring)
        for (const Stop& s : stops_)
            if (s.id == focus && s.round >= 0)
                p.edge(s.r.grow(4), ink::white, s.round + 4, 2);
    before_ = std::move(stops_);
    stops_.clear();
    keys_.clear();
}

bool Ui::big_button(Id id, Rect r, std::string_view label, bool red, bool enabled)
{
    const bool used = enabled && stop(id, r, 10), hover = enabled && over(r);
    if (red && enabled)
        p.gradient(r, hover ? rgb(0xB81327) : ink::pill0, hover ? rgb(0xF92A3E) : ink::pill1, 10);
    else if (red)
        p.fill(r, rgb(0xFF4854, .12f), 10);
    else
        p.edge(r, hover ? ink::hot : rgb(0xFF4854, .3f), 10);
    p.text(r.cx(), r.cy(), label, 16, bold, !enabled ? ink::quiet : ink::white, centre);
    return used;
}
bool Ui::pill(Id id, Rect r, std::string_view label, bool on)
{
    const bool used = stop(id, r, r.h * .5f), hover = over(r);
    if (on) {
        p.glow(r, rgb(0xFF283A, .38f), r.h * .5f, 20);
        p.gradient(r, ink::pill0, ink::pill1, r.h * .5f);
    } else if (hover) {
        p.fill(r, rgb(0xFF3042, .12f), r.h * .5f);
    }
    p.text(r.cx(), r.cy(), label, 15, semibold, on || hover ? ink::white : ink::soft, centre);
    return used;
}
bool Ui::small_button(Id id, Rect r, std::string_view label, bool enabled)
{
    const bool used = enabled && stop(id, r), hover = enabled && over(r);
    const float dim = enabled ? 1.f : .4f;
    Color line = hover ? ink::hot : ink::edge, words = hover ? ink::white : ink::soft;
    line.a *= dim;
    words.a *= dim;
    p.edge(r, line, 8);
    p.text(r.cx(), r.cy(), label, 14, regular, words, centre);
    return used;
}
bool Ui::chip(Id id, Rect r, std::string_view label, bool on)
{
    if (!on)
        return small_button(id, r, label);
    const bool used = stop(id, r);
    p.fill(r, rgb(0xC11A2C), 8);
    p.edge(r, ink::pill1, 8);
    p.text(r.cx(), r.cy(), label, 14, regular, ink::white, centre);
    return used;
}
bool Ui::check(Id id, Rect r, std::string_view label, bool& value, bool enabled)
{
    if (!enabled) { // an empty box that can't be ticked; the label says why
        Color line = ink::quiet;
        line.a = .4f;
        p.edge({r.x, r.cy() - 9, 18, 18}, line, 5);
        p.text(r.x + 28, r.cy(), p.fit(label, 15, regular, r.w - 28), 15, regular, ink::quiet);
        return false;
    }
    const bool used = stop(id, r, 6);
    if (used)
        value = !value;
    const Rect box{r.x, r.cy() - 9, 18, 18};
    p.fill(box, value ? rgb(0xC11A2C) : rgb(0x000000), 5);
    p.edge(box, value ? ink::pill1 : ink::quiet, 5);
    if (value) {
        p.line(box.x + 4.6f, box.y + 9.4f, box.x + 7.8f, box.y + 12.6f, ink::white, 2);
        p.line(box.x + 7.6f, box.y + 12.6f, box.x + 13.6f, box.y + 5.6f, ink::white, 2);
    }
    p.text(r.x + 28, r.cy(), p.fit(label, 15, regular, r.w - 28), 15, regular, value || over(r) ? ink::white : ink::soft);
    return used;
}

bool Ui::field(Id id, Rect r, TextField& f, std::string_view hint, float css, bool framed, bool& changed, bool& paste)
{
    const bool usable = allowed(r);
    if (usable)
        stops_.push_back({id, r, 10});
    if (clicked(r))
        focus = id;
    const bool active = usable && focus == id;
    bool entered = false;
    if (active) {
        const std::string old = f.text;
        const auto erase = [&f](std::size_t from, std::size_t to) {
            f.text.erase(from, to - from);
            f.caret = from;
        };
        // Editing keys keep their order: every waiting key is looked at once, oldest first.
        std::vector<KeyEvent> others;
        const bool had_ring = ring;
        for (const KeyEvent& e : std::exchange(keys_, {})) {
            const bool ctrl = (e.mods & 7u) == VISE_KEY_MOD_CTRL;
            if (!e.text.empty()) {
                f.insert(e.text);
            } else if (e.vk == VK_BACK || e.vk == VK_DELETE) {
                if (f.all)
                    f.set({});
                else if (e.vk == VK_DELETE)
                    erase(f.caret, after(f.text, f.caret));
                else if (ctrl) { // the word before the caret
                    std::size_t from = f.caret;
                    while (from > 0 && f.text[from - 1] == ' ') --from;
                    while (from > 0 && f.text[from - 1] != ' ') --from;
                    erase(from, f.caret);
                } else
                    erase(before(f.text, f.caret), f.caret);
            } else if (e.vk == VK_LEFT) {
                f.caret = f.all ? 0 : before(f.text, f.caret);
                f.all = false;
            } else if (e.vk == VK_RIGHT) {
                f.caret = f.all ? f.text.size() : after(f.text, f.caret);
                f.all = false;
            } else if (e.vk == VK_END) {
                f.caret = f.text.size();
                f.all = false;
            } else if (e.vk == 'A' && ctrl) {
                f.all = !f.text.empty();
            } else if ((e.vk == 'V' && ctrl) || (e.vk == VK_INSERT && (e.mods & 7u) == VISE_KEY_MOD_SHIFT)) {
                paste = true;
            } else if (e.vk == VK_RETURN) {
                entered = true;
            } else {
                others.push_back(e);
            }
        }
        keys_ = std::move(others);
        ring = had_ring;
        changed = changed || f.text != old;
    }
    if (framed)
        p.fill(r, rgb(0x000000, .55f), 10);
    if (framed || active)
        p.edge(r, active ? ink::hot : ink::edge, 10);
    const Rect inner{r.x + 13, r.y, r.w - 26, r.h};
    p.clip({inner.x - 1, r.y, inner.w + 2, r.h});
    if (f.text.empty()) {
        p.text(inner.x, r.cy(), hint, css, regular, ink::quiet);
    } else {
        // Only the part around the caret is drawn: a pasted code has thousands of letters.
        std::size_t from = f.caret > 200 ? f.caret - 200 : 0;
        while (from > 0 && continues(f.text[from])) --from;
        std::size_t to = std::min(f.text.size(), f.caret + 200);
        while (to < f.text.size() && continues(f.text[to])) ++to;
        const std::string_view part = std::string_view(f.text).substr(from, to - from);
        const float at = p.width(part.substr(0, f.caret - from), css, regular), shift = std::max(0.f, at - inner.w + 2);
        if (f.all && active)
            p.fill({inner.x - shift, r.cy() - css * .75f, std::min(p.width(part, css, regular), inner.w + shift), css * 1.5f}, rgb(0xDC2234, .55f), 3);
        p.text(inner.x - shift, r.cy(), part, css, regular, ink::white);
        if (active && blink_ % 60 < 36)
            p.fill({inner.x - shift + at, r.cy() - css * .62f, 1.5f, css * 1.24f}, ink::white);
    }
    if (active && f.text.empty() && blink_ % 60 < 36)
        p.fill({inner.x - 1, r.cy() - css * .62f, 1.5f, css * 1.24f}, ink::white);
    p.unclip();
    return entered;
}

std::optional<int> Ui::slider(Id id, Rect r, int step, int steps)
{
    if (allowed(r))
        stops_.push_back({id, r, 4});
    std::optional<int> moved;
    const int last = std::max(1, steps - 1);
    if (clicked(r)) {
        focus = id;
        dragging_ = id;
    }
    if (dragging_ == id) {
        const float part = std::clamp((p.stage_x(mouse.x) - r.x - 2) / (r.w - 4), 0.f, 1.f);
        if (const int to = static_cast<int>(std::lround(part * static_cast<float>(last))); to != step)
            moved = to;
    } else if (focus == id) {
        int to = std::max(0, step);
        while (key(VK_LEFT)) --to;
        while (key(VK_RIGHT)) ++to;
        to = std::clamp(to, 0, last);
        if (to != std::max(0, step))
            moved = to;
    }
    const int show = moved ? *moved : step;
    const Rect bar{r.x, r.cy() - 5, r.w, 10};
    p.fill(bar, ink::track, 2);
    if (show >= 0) {
        const float at = (r.w - 4) * static_cast<float>(std::min(show, last)) / static_cast<float>(last);
        if (at > 1)
            p.gradient({bar.x, bar.y, at, bar.h}, ink::bar0, ink::bar1, 2);
        p.fill({r.x + at, r.cy() - 10, 4, 20}, ink::white, 2);
    }
    return moved;
}

void Ui::pointer()
{
    // An arrow from rows of small rectangles: the draw table has no triangles.
    const float x = std::round(mouse.x), y = std::round(mouse.y), u = std::max(1.f, std::round(p.k));
    const auto row = [&](float left, float top, float w, Color c) { p.d->draw_rect(p.d->ctx, x + left * u, y + top * u, w * u, u, c.r, c.g, c.b, c.a, 0); };
    for (int i = 0; i <= 17; ++i) {
        const float w = i <= 12 ? static_cast<float>(i) + 2 : i == 13 ? 8.f : 5.f;
        row(i <= 13 ? -1.f : static_cast<float>(i) - 10.f, static_cast<float>(i) - 1, i <= 12 ? w + 1 : w + 1, rgb(0x000000));
    }
    for (int i = 0; i <= 16; ++i) {
        if (i <= 11)
            row(0, static_cast<float>(i), static_cast<float>(i) + 1, ink::white);
        else if (i <= 12)
            row(0, static_cast<float>(i), 3, ink::white), row(4, static_cast<float>(i), 3, ink::white);
        else
            row(static_cast<float>(i) - 8.f, static_cast<float>(i), 3, ink::white);
    }
}

} // namespace ace

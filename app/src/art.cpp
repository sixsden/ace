#include "art.hpp"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace ace {
namespace {
using Clock = std::chrono::steady_clock;
constexpr float kMaxPixels = 2.2e6f; // about one 1920 x 1080 screen: larger screens get the same art, scaled up
constexpr int kMaxSide = 1024;       // VISE's limit for one canvas
float ease(float a, float b, float v)
{
    v = std::clamp((v - a) / (b - a), 0.f, 1.f);
    return v * v * (3 - 2 * v);
}
int cells(float room, int cell) { return static_cast<int>(std::ceil(room / static_cast<float>(cell))); }
std::wstring widen(const std::string& s) { return std::wstring(s.begin(), s.end()); } // digits only
} // namespace

// ---- one canvas ----
bool Canvas::upload(const vise_draw_api_v1* d, const std::uint8_t* rgba, int w, int h, double now)
{
    if (id_ && (w != w_ || h != h_))
        destroy(d);
    if (!id_) {
        if (now < retry_)
            return false;
        id_ = d->create_canvas(d->ctx, static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h));
        w_ = w;
        h_ = h;
        if (!id_) {
            retry_ = now + 2;
            return false;
        }
    }
    const auto stride = static_cast<std::uint32_t>(w) * 4;
    if (d->update_canvas(d->ctx, id_, rgba, static_cast<std::size_t>(stride) * static_cast<std::size_t>(h), stride)) {
        lost_ = false;
        return true;
    }
    destroy(d);
    retry_ = now + 2;
    return false;
}
bool Canvas::draw(const vise_draw_api_v1* d, float x, float y, float w, float h, float alpha)
{
    if (!id_)
        return false;
    const bool ok = d->draw_canvas(d->ctx, id_, x, y, w, h, 1, 1, 1, alpha) != 0;
    lost_ = !ok; // an id the overlay forgot in a restart: the owner uploads again
    return ok;
}
void Canvas::destroy(const vise_draw_api_v1* d)
{
    if (id_)
        d->destroy_canvas(d->ctx, id_);
    id_ = 0;
    lost_ = false;
    retry_ = 0;
}

// ---- render thread ----
void Art::start(bool moving, float frames_a_second)
{
    moving_ = moving;
    rate_ = std::clamp(frames_a_second, 1.f, 30.f);
    // Normal priority on purpose: it works about 2 ms, 16 times a second. A lower one was measured to wait whole seconds
    // for a processor on a busy PC, and unloading waits for this thread.
    thread_ = std::thread([this] { run(); });
}
void Art::stop()
{
    if (!thread_.joinable())
        return;
    {
        std::lock_guard lock(mutex_);
        quit_ = true;
    }
    wake_.notify_all();
    thread_.join();
}
void Art::open()
{
    std::lock_guard lock(mutex_);
    open_ = true;
    screen_ = {};
    credit_ = 1;
}
void Art::close(const vise_draw_api_v1* d)
{
    for (Canvas& c : tiles_)
        c.destroy(d);
    tiles_.clear();
    tiles_layout_.reset();
    for (Slot& s : slots_) {
        s.canvas.destroy(d);
        s.shown_key.clear();
    }
    {
        std::lock_guard lock(mutex_);
        open_ = false;
        for (Slot& s : slots_)
            s.wanted = {};
    }
    wake_.notify_all();
}
void Art::begin(const Painter& p, double now, double dt)
{
    now_ = now;
    uploaded_ = false;
    if (p.vw != screen_.vw || p.vh != screen_.vh) { // only this thread writes screen_
        // Never wait for the worker here: it may be off the processor just now. The next frame tries again.
        if (std::unique_lock lock(mutex_, std::try_to_lock); lock) {
            screen_ = p;
            screen_.d = nullptr;
        }
        wake_.notify_all();
    }
    for (Slot& s : slots_) {
        if (s.canvas.lost())
            s.shown_key.clear();
        const std::unique_lock lock(mutex_, std::try_to_lock);
        if (!lock || uploaded_ || s.made_key.empty() || s.made_key == s.shown_key || s.made_key != s.wanted.key)
            continue;
        if (s.canvas.upload(p.d, s.made.rgba.data(), s.made.w, s.made.h, now)) {
            s.shown_key = s.made_key;
            uploaded_ = true;
        }
    }
    const std::uint32_t pending = pending_.load(std::memory_order_acquire);
    if (!moving_ || !pending)
        return;
    const Frame& frame = frames_buffer_[front_];
    if (tiles_layout_ != frame.layout) {
        for (std::size_t i = frame.tiles.size(); i < tiles_.size(); ++i)
            tiles_[i].destroy(p.d);
        tiles_.resize(frame.tiles.size());
        tiles_layout_ = frame.layout;
    }
    // Spread the copying: just enough tiles a frame to reach the wanted rate, never more than two.
    credit_ = std::min(credit_ + dt * rate_ * 1.6 * static_cast<double>(frame.tiles.size()), 2.0);
    std::uint32_t left = pending;
    for (std::size_t i = 0; i < frame.tiles.size() && credit_ >= 1 && !uploaded_; ++i) {
        if (!(left & 1u << i))
            continue;
        const Bitmap& b = frame.tiles[i];
        tiles_[i].upload(p.d, b.rgba.data(), b.w, b.h, now);
        left &= ~(1u << i);
        credit_ -= 1;
    }
    pending_.store(left, std::memory_order_release); // at 0 the worker may turn the buffers around
}
void Art::background(const Painter& p)
{
    if (!moving_ || !tiles_layout_ || tiles_layout_->vw != p.vw || tiles_layout_->vh != p.vh)
        return;
    const Layout& l = *tiles_layout_;
    for (std::size_t i = 0; i < tiles_.size(); ++i) {
        const Tile& t = l.tiles[i];
        const float w = static_cast<float>(l.cw) * l.zoom, h = static_cast<float>(l.ch) * l.zoom;
        tiles_[i].draw(p.d, static_cast<float>(t.col) * w, static_cast<float>(t.row) * h, static_cast<float>(t.cols) * w, static_cast<float>(t.rows) * h);
    }
}
void Art::want(PictureJob job)
{
    Slot& s = slots_[static_cast<int>(job.type)];
    if (job.key == s.shown_key)
        return;
    {
        const std::unique_lock lock(mutex_, std::try_to_lock);
        if (!lock || s.wanted.key == job.key) // asked again every frame
            return;
        s.wanted = std::move(job);
    }
    wake_.notify_all();
}
bool Art::picture(const Painter& p, PictureJob::Type type, const std::string& key, float x, float y, float w, float h, float alpha)
{
    Slot& s = slots_[static_cast<int>(type)];
    return s.shown_key == key && !key.empty() && s.canvas.draw(p.d, x, y, w, h, alpha);
}

// ---- worker ----
void Art::run()
{
    auto next = Clock::now();
    const auto step = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / rate_));
    const auto began = Clock::now();
    std::unique_lock lock(mutex_);
    while (!quit_) {
        int slot = -1;
        for (int i = 0; i < kPictures; ++i)
            if (!slots_[i].wanted.key.empty() && slots_[i].wanted.key != slots_[i].made_key)
                slot = i;
        if (slot >= 0) {
            const PictureJob job = slots_[slot].wanted;
            lock.unlock();
            paint_picture(slot, job);
            lock.lock();
            continue;
        }
        if (!open_) {
            for (Slot& s : slots_) {
                s.made = {};
                s.made_key.clear();
            }
            pending_ = 0; // the canvases are gone and the render thread does not read a frame while closed
            for (Frame& f : frames_buffer_)
                f = {};
            shown_.reset();
            wake_.wait(lock);
            next = Clock::now();
            continue;
        }
        if (!moving_ || screen_.vw <= 0) {
            wake_.wait(lock);
            continue;
        }
        if (const auto now = Clock::now(); now < next) {
            wake_.wait_until(lock, next);
            continue;
        }
        if (pending_.load(std::memory_order_acquire)) { // the last frame is still being copied
            wake_.wait_for(lock, std::chrono::milliseconds(4));
            continue;
        }
        const Painter screen = screen_;
        const int back = 1 - front_;
        lock.unlock();
        const auto start = Clock::now();
        if (!shown_ || shown_->vw != screen.vw || shown_->vh != screen.vh)
            shown_ = lay_out(screen);
        frames_buffer_[back].layout = shown_;
        paint_frame(frames_buffer_[back], 20.f + std::chrono::duration<float>(start - began).count());
        const auto end = Clock::now();
        paint_seconds_ = paint_seconds_ + std::chrono::duration<double>(end - start).count();
        ++frames_;
        next = std::max(next + step, end - step);
        lock.lock();
        if (open_ && !quit_) {
            front_ = back;
            pending_.store((1u << shown_->tiles.size()) - 1, std::memory_order_release);
        }
    }
}

std::shared_ptr<const Art::Layout> Art::lay_out(const Painter& p) const
{
    auto out = std::make_shared<Layout>();
    Layout& l = *out;
    l.vw = p.vw;
    l.vh = p.vh;
    l.k = p.k;
    l.ox = p.ox;
    l.oy = p.oy;
    l.zoom = std::max(1.f, std::sqrt(p.vw * p.vh / kMaxPixels));
    if (l.zoom < 1.05f)
        l.zoom = 1; // not worth the blur
    l.cw = std::max(6, static_cast<int>(std::lround(8.f * p.k / l.zoom)));
    l.ch = std::max(10, static_cast<int>(std::lround(13.f * p.k / l.zoom)));
    l.cols = cells(p.vw / l.zoom, l.cw);
    l.rows = cells(p.vh / l.zoom, l.ch);
    const int across = (l.cols * l.cw + kMaxSide - 1) / kMaxSide, down = (l.rows * l.ch + kMaxSide - 1) / kMaxSide;
    // cells a tile, rounded up, may pass the limit by one cell: then one more tile
    const auto tiles_for = [](int n, int cell, int tiles) { while ((n + tiles - 1) / tiles * cell > kMaxSide) ++tiles; return tiles; };
    const int nx = tiles_for(l.cols, l.cw, across), ny = tiles_for(l.rows, l.ch, down);
    const int tc = (l.cols + nx - 1) / nx, tr = (l.rows + ny - 1) / ny;
    for (int j = 0; j < l.rows; j += tr)
        for (int i = 0; i < l.cols; i += tc)
            l.tiles.push_back({i, j, std::min(tc, l.cols - i), std::min(tr, l.rows - j)});

    for (int c = 0; c < l.cols; ++c)
        l.x.push_back((static_cast<float>(c * l.cw) * l.zoom - p.ox) / p.k);
    for (int r = 0; r < l.rows; ++r)
        l.y.push_back((static_cast<float>(r * l.ch) * l.zoom - p.oy) / p.k);
    for (int r = 0; r < l.rows; ++r)
        for (int c = 0; c < l.cols; ++c) {
            const float x = l.x[static_cast<std::size_t>(c)], y = l.y[static_cast<std::size_t>(r)];
            const float words = ease(700, 430, x) * ease(300, 220, y);                                       // quiet behind the headline
            const float stage = std::exp(-std::pow((x - 800) / 190, 4.f) - std::pow((y - 140) / 190, 4.f)); // dark around the spade
            const float text = x > 40 && x < 1080 && y > 282 && y < 876 ? .7f : 1.f;                         // a little quieter behind the panels
            l.calm.push_back(text * (1 - .96f * words) * (1 - .97f * stage) * ease(room::smoke_ends, room::smoke_full, x));                 // no smoke over the live character
            // The hill, 5 rows lower than in the draft: there a drawing stood on it, here the real character does.
            const float u = x / 1600;
            const float top = room::hill_row - 9.5f * std::exp(-std::pow((u - .845f) / .075f, 2.f)) - 1.3f * std::sin(u * 31) - .8f * std::sin(u * 67 + 1);
            const float below = y / 13 - top;
            const float e = below > 0 ? ease(room::hill_from, room::hill_full, x) : 0;
            const float person = .5f * std::exp(-std::pow((x - 1352) / 75, 4.f)); // darker letters in front of the legs and shoes
            l.hill.push_back(e > 0 ? e * (1 - person) * (.36f + .25f * ease(4, 0, below)) : 0);
        }
    return out;
}

// A puffed solid: distance to the edge gives the height, the height gives points with normals.
void Art::make_spade()
{
    constexpr int S = 84;
    const Outline o = outline(kSpade);
    std::vector<float> d(S * S);
    const auto at = [&](int i, int j) -> float& { return d[static_cast<std::size_t>(j * S + i)]; };
    for (int j = 0; j < S; ++j)
        for (int i = 0; i < S; ++i)
            at(i, j) = o.has((static_cast<float>(i) + .5f) * 100 / S, (static_cast<float>(j) + .5f) * 100 / S) ? 1000.f : 0.f;
    const std::vector<float> inside = d;
    for (int pass = 0; pass < 2; ++pass) {
        for (int j = 1; j < S - 1; ++j)
            for (int i = 1; i < S - 1; ++i)
                at(i, j) = std::min({at(i, j), at(i - 1, j) + 1, at(i, j - 1) + 1, at(i - 1, j - 1) + 1.41f, at(i + 1, j - 1) + 1.41f});
        for (int j = S - 2; j > 0; --j)
            for (int i = S - 2; i > 0; --i)
                at(i, j) = std::min({at(i, j), at(i + 1, j) + 1, at(i, j + 1) + 1, at(i + 1, j + 1) + 1.41f, at(i - 1, j + 1) + 1.41f});
    }
    const auto height = [&](int i, int j) { return .085f * std::sqrt(std::max(0.f, at(i, j))); };
    for (int j = 1; j < S - 1; ++j)
        for (int i = 1; i < S - 1; ++i) {
            if (inside[static_cast<std::size_t>(j * S + i)] <= 0)
                continue;
            const float u = 2.7f / (S - 1), gx = (height(i + 1, j) - height(i - 1, j)) / (2 * u), gy = (height(i, j - 1) - height(i, j + 1)) / (2 * u);
            const float n = 1 / std::sqrt(gx * gx + gy * gy + 1);
            const float x = (static_cast<float>(i) / (S - 1) - .5f) * 2.7f, y = (.5f - static_cast<float>(j) / (S - 1)) * 2.7f, z = height(i, j);
            spade_.push_back({x, y, z, -gx * n, -gy * n, n});
            spade_.push_back({x, y, -z, -gx * n, -gy * n, -n});
        }
}

void Art::paint_frame(Frame& to, float t)
{
    const Layout& l = *to.layout;
    if (spade_.empty())
        make_spade();
    if (glyph_w_ != l.cw || glyph_h_ != l.ch) {
        glyph_w_ = l.cw;
        glyph_h_ = l.ch;
        glyphs_.make(l.cw, l.ch, static_cast<float>(l.ch) * .8077f, 600);
    }
    const std::size_t n = l.calm.size();
    light_.assign(n, 0);
    depth_.assign(n, -9);
    shine_.assign(n, 0);

    // drifting smoke, and the hill
    std::vector<float> across(l.x.size());
    for (std::size_t c = 0; c < l.x.size(); ++c)
        across[c] = 1.9f * std::sin(l.x[c] / 1600 * 1.78f * 2.2f + t * .12f);
    const auto flicker = static_cast<double>(t) * 1.6;
    for (int r = 0; r < l.rows; ++r) {
        const float y = l.y[static_cast<std::size_t>(r)] / 900, down = 1.7f * std::sin(y * 2.7f - t * .16f);
        for (int c = 0; c < l.cols; ++c) {
            const std::size_t i = static_cast<std::size_t>(r) * static_cast<std::size_t>(l.cols) + static_cast<std::size_t>(c);
            float s = 0;
            if (l.calm[i] > .02f) {
                const float x = l.x[static_cast<std::size_t>(c)] / 1600 * 1.78f;
                const float a = std::sin(x * 3.1f + t * .21f + down), b = std::sin(y * 4.3f - t * .19f + across[static_cast<std::size_t>(c)]);
                const float q = std::sin((x + y) * 5.2f + a * 1.6f - t * .23f), v = (a + b + q) / 3;
                const float ridge = 1 - std::fabs(std::sin(v * 7.5f + t * .18f)), ridge2 = ridge * ridge;
                s = (ease(.1f, .8f, v) * .4f + ridge2 * ridge2 * ridge2 * .24f) * l.calm[i];
            }
            if (l.hill[i] > 0) {
                const auto uc = static_cast<std::uint32_t>(c), ur = static_cast<std::uint32_t>(r);
                s = std::max(s, l.hill[i] + .4f * hash01(uc >> 1, ur, static_cast<std::uint32_t>(flicker + static_cast<double>(hash01(uc, ur, 3)))) * std::min(1.f, l.hill[i] / .36f));
            }
            light_[i] = s;
        }
    }

    // the turning spade
    const float angle = std::sin(t * .6f) * .75f, ca = std::cos(angle), sa = std::sin(angle);
    const float cell_w = static_cast<float>(l.cw) * l.zoom, cell_h = static_cast<float>(l.ch) * l.zoom;
    for (const Point& p : spade_) {
        const float x = p.x * ca + p.z * sa, z = -p.x * sa + p.z * ca, w = 4.6f / (4.6f - z);
        const int c = static_cast<int>(std::floor((l.ox + (800 + x * 88 * w) * l.k) / cell_w)), r = static_cast<int>(std::floor((l.oy + (141 - p.y * 88 * w) * l.k) / cell_h));
        if (c < 0 || r < 0 || c >= l.cols || r >= l.rows)
            continue;
        const std::size_t i = static_cast<std::size_t>(r) * static_cast<std::size_t>(l.cols) + static_cast<std::size_t>(c);
        if (z <= depth_[i])
            continue;
        depth_[i] = z;
        const float nx = p.nx * ca + p.nz * sa, nz = -p.nx * sa + p.nz * ca;
        const float lit = std::max(0.f, nx * -.5f + p.ny * .55f + nz * .67f), shine = std::pow(std::max(0.f, nz * .86f + p.ny * .32f - nx * .4f), 16.f);
        light_[i] = .34f + .6f * lit;
        shine_[i] = shine > .5f;
    }

    constexpr float lows[5] = {.07f, .22f, .4f, .62f, 0}, highs[5] = {.22f, .4f, .62f, 1, 1};
    const auto twinkle = static_cast<double>(t) * 2.2;
    to.tiles.resize(l.tiles.size());
    for (std::size_t k = 0; k < l.tiles.size(); ++k) {
        const Tile& tile = l.tiles[k];
        Bitmap& b = to.tiles[k];
        b.reset(tile.cols * l.cw, tile.rows * l.ch);
        for (int r = tile.row; r < tile.row + tile.rows; ++r)
            for (int c = tile.col; c < tile.col + tile.cols; ++c) {
                const std::size_t i = static_cast<std::size_t>(r) * static_cast<std::size_t>(l.cols) + static_cast<std::size_t>(c);
                const float s = light_[i];
                if (s < .07f)
                    continue;
                const int level = shine_[i] ? 4 : s < .22f ? 0 : s < .4f ? 1 : s < .62f ? 2 : 3;
                const auto uc = static_cast<std::uint32_t>(c), ur = static_cast<std::uint32_t>(r);
                const auto count = static_cast<float>(kRamp[level].size());
                const float pick = (s - lows[level]) / (highs[level] - lows[level]) * count * .7f +
                                   hash01(uc, ur, static_cast<std::uint32_t>(twinkle + static_cast<double>(hash01(ur, uc, 7)) * 4)) * count * .45f;
                glyphs_.stamp(b, (c - tile.col) * l.cw, (r - tile.row) * l.ch, level, std::clamp(static_cast<int>(pick), 0, static_cast<int>(count) - 1));
            }
    }
}

void Art::paint_picture(int slot, const PictureJob& job)
{
    Bitmap out;
    static Glyphs small, large; // worker only
    if (!small.w()) {
        small.make(5, 8, 8 * .92f, 700);
        large.make(7, 11, 11 * .92f, 700);
    }
    // Screens above 4K want more than VISE's limit: paint smaller there, drawing stretches it
    const float fit = std::min({1.f, static_cast<float>(kMaxSide) / static_cast<float>(std::max(1, job.w * job.across)), static_cast<float>(kMaxSide) / static_cast<float>(std::max(1, job.h * job.down))});
    const int w = static_cast<int>(static_cast<float>(job.w) * fit), h = static_cast<int>(static_cast<float>(job.h) * fit);
    switch (job.type) {
    case PictureJob::Type::big_words: { // the stage area (40, 20) to (380, 236)
        const float k = std::min(job.k, static_cast<float>(kMaxSide) / 340);
        out.reset(static_cast<int>(340 * k), static_cast<int>(216 * k));
        // CSS puts a 1.33 em line into a box of 1 em, so it starts .165 em above the box
        big_text(out, L"ace", 64 * k, 8 * k, (6 - 64 * .165f) * k, -.045f * 64 * k, false);
        big_text(out, widen(job.words), 112 * k, 4 * k, (106 - 112 * .165f) * k, -.055f * 112 * k, true);
        break;
    }
    case PictureJob::Type::cards: {
        out.reset(w * job.across, h * job.down);
        Bitmap one;
        for (std::size_t i = 0; i < job.shapes.size() && i < static_cast<std::size_t>(job.across * job.down); ++i) {
            if (job.shapes[i].first.empty())
                continue;
            letter_picture(one, job.shapes[i].first, job.shapes[i].second, 50, 15, small);
            paste(out, resize(one, w, h), static_cast<int>(i) % job.across * w, static_cast<int>(i) / job.across * h);
        }
        break;
    }
    case PictureJob::Type::one: {
        Bitmap one;
        letter_picture(one, job.shapes.empty() ? "" : job.shapes.front().first, job.shapes.empty() ? 0 : job.shapes.front().second, 92, 25, large);
        out = resize(one, w, h);
        break;
    }
    }
    std::lock_guard lock(mutex_);
    slots_[slot].made = std::move(out);
    slots_[slot].made_key = job.key;
}

} // namespace ace

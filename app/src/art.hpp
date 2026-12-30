// The moving background made of letters, and the letter pictures. A worker thread paints into buffers; the render
// thread only copies finished buffers into VISE canvases and draws them. Nothing exists while the menu is closed.
#pragma once

#include "painter.hpp"
#include "pictures.hpp"

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ace {

// One VISE canvas. Every call copes with canvases that are refused, or lost when the overlay restarts.
class Canvas {
public:
    bool upload(const vise_draw_api_v1* d, const std::uint8_t* rgba, int w, int h, double now);
    // False when nothing was drawn: draw a stand-in then. This is normal with frame_gen_compat = safe.
    bool draw(const vise_draw_api_v1* d, float x, float y, float w, float h, float alpha = 1);
    void destroy(const vise_draw_api_v1* d);
    bool lost() const { return lost_; }

private:
    std::uint32_t id_ = 0;
    int w_ = 0, h_ = 0;
    bool lost_ = false;
    double retry_ = 0;
};

// A picture the menu asks for by key. The newest request wins.
struct PictureJob {
    std::string key;                   // empty: nothing wanted
    enum class Type { big_words, cards, one } type = Type::one;
    std::string words;                 // big_words: the number
    float k = 1;                       // big_words: scale
    std::vector<std::pair<std::string, std::uint32_t>> shapes; // shape and seed
    int w = 0, h = 0;                  // size of one picture on the screen
    int across = 1, down = 1;          // cards: this many of them on one sheet
};

class Art {
public:
    static constexpr int kPictures = 3; // one slot for each PictureJob::Type
    ~Art() { stop(); }
    void start(bool moving, float frames_a_second);
    void stop();                       // joins the worker; canvases must be gone by then

    // Render thread. `now` in seconds.
    void open();
    void close(const vise_draw_api_v1* d); // destroys every canvas, lets the worker free its buffers
    void begin(const Painter& p, double now, double dt);
    void background(const Painter& p); // the moving letters
    void want(PictureJob job);
    // Draws slot `type` when the picture for `key` is ready. (x, y, w, h) is where the whole picture goes, on the screen.
    bool picture(const Painter& p, PictureJob::Type type, const std::string& key, float x, float y, float w, float h, float alpha = 1);

    // For the test and the log
    std::uint32_t frames() const { return frames_; }
    double paint_seconds() const { return paint_seconds_; }

private:
    struct Tile { int col = 0, row = 0, cols = 0, rows = 0; };
    struct Layout {
        float vw = 0, vh = 0, k = 1, ox = 0, oy = 0, zoom = 1; // zoom: screen pixels for one canvas pixel
        int cw = 8, ch = 13, cols = 0, rows = 0;
        std::vector<Tile> tiles;
        std::vector<float> x, y, calm, hill;                   // stage position of columns and rows; calm and hill for each cell
    };
    struct Frame {
        std::shared_ptr<const Layout> layout;
        std::vector<Bitmap> tiles;
    };
    struct Slot {
        PictureJob wanted;             // guarded by mutex_
        std::string made_key;          // guarded by mutex_: what `made` shows
        Bitmap made;                   // guarded by mutex_
        std::string shown_key;         // render thread: what the canvas shows
        Canvas canvas;
    };

    void run();
    void paint_picture(int slot, const PictureJob& job);
    void paint_frame(Frame& to, float t);
    std::shared_ptr<const Layout> lay_out(const Painter& p) const;
    void make_spade();

    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool quit_ = false, open_ = false, moving_ = true;
    float rate_ = 16;
    Painter screen_{};                 // guarded by mutex_: the size to paint for
    std::shared_ptr<const Layout> shown_;
    Frame frames_buffer_[2];
    int front_ = 0;                    // the worker changes it only while pending_ is 0
    std::atomic<std::uint32_t> pending_{0}; // tiles of the front frame that are not uploaded yet
    std::vector<Canvas> tiles_;
    std::shared_ptr<const Layout> tiles_layout_;
    Slot slots_[kPictures];
    double now_ = 0, credit_ = 0;
    bool uploaded_ = false;            // this HUD frame already copied a picture

    // worker only
    Glyphs glyphs_;
    int glyph_w_ = 0, glyph_h_ = 0;
    struct Point { float x, y, z, nx, ny, nz; };
    std::vector<Point> spade_;
    std::vector<float> light_, depth_;
    std::vector<std::uint8_t> shine_;
    std::atomic<std::uint32_t> frames_{0};
    std::atomic<double> paint_seconds_{0};
};

} // namespace ace

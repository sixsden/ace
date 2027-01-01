// A small immediate-mode widget layer. A widget is one call a frame; it draws itself and says whether it was used.
// Everything that can be clicked is also a stop for Tab and the arrow keys.
#pragma once

#include "input.hpp"
#include "painter.hpp"

#include <optional>

namespace ace {

using Id = int; // chosen by the menu, never 0

struct TextField {
    std::string text;
    std::size_t caret = 0;   // byte position, always at the start of a character
    bool all = false;        // Ctrl+A: the next key replaces everything
    std::size_t limit = 64;  // bytes
    void set(std::string value);
    void insert(std::string_view value);
};
// Makes pasted text fit for one line: no control characters, no broken UTF-8 at the cut.
std::string one_line(std::string_view text, std::size_t limit);

class Ui {
public:
    Painter p;
    Mouse mouse;
    Id focus = 0;
    bool ring = false;       // the keyboard was used last: show where it is
    std::optional<Rect> only; // a question is open: nothing outside of this can be used

    void begin(const std::vector<KeyEvent>& keys, bool fresh);
    void end();              // moves the focus with the keys nobody used
    void home(Id id) { home_ = id; } // where the focus goes when its widget disappears

    bool allowed(Rect r) const { return !only || (r.x >= only->x && r.y >= only->y && r.right() <= only->right() && r.bottom() <= only->bottom()); }
    bool over(Rect r) const { return allowed(r) && r.has(p.stage_x(mouse.x), p.stage_y(mouse.y)); }
    bool clicked(Rect r) const { return mouse.clicked && over(r); }
    // Takes the first waiting press of this key. `mods` has to match exactly (repeat is ignored).
    bool key(std::uint32_t vk, std::uint32_t mods = 0);
    std::string typed();     // takes all waiting text
    bool has_text() const;

    // Makes a rectangle a stop. Returns true when it was clicked, or Enter or Space was pressed on it.
    // round below 0: it shows by itself where the keyboard is.
    bool stop(Id id, Rect r, float round = 8);
    bool focused(Id id) const { return focus == id; }

    bool big_button(Id id, Rect r, std::string_view label, bool red, bool enabled = true); // red: the one that does it
    bool pill(Id id, Rect r, std::string_view label, bool on);
    bool small_button(Id id, Rect r, std::string_view label, bool enabled = true);
    bool chip(Id id, Rect r, std::string_view label, bool on); // a small button that stays red while it is chosen
    float small_width(std::string_view label) { return p.width(label, 14, regular) + 26; }
    bool check(Id id, Rect r, std::string_view label, bool& value, bool enabled = true);
    // Returns true when Enter was pressed in it. `changed` is set when the text is another one; `paste` when Ctrl+V was pressed.
    bool field(Id id, Rect r, TextField& f, std::string_view hint, float css, bool framed, bool& changed, bool& paste);
    // Moves in whole steps. Returns the new step when the player moved it. `step` below 0 means not known.
    std::optional<int> slider(Id id, Rect r, int step, int steps);

    void pointer(); // drawn last

private:
    struct Stop { Id id; Rect r; float round; };
    std::vector<KeyEvent> keys_;
    std::vector<Stop> stops_, before_;
    Id home_ = 0, dragging_ = 0;
    int blink_ = 0;
};

} // namespace ace

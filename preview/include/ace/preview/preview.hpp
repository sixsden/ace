// Films the played character beside Ace's menu with one script camera. Script tick only.
// It never makes, hides, moves, freezes or dresses anybody. There is no VISE in it, so it runs in a pretend game too.
// It has run in the real game.
#pragma once
#include "ace/live/natives.hpp"
#include "ace/swap/swap.hpp"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace ace::preview {

enum class View : std::uint8_t { whole, upper, legs, feet, face, hands, keep }; // keep: stay where it is
struct Shot {
    View view = View::whole;
    float turn = 0;                    // degrees: 0 from the front, 180 from behind, + from her left side. hands: below 0 is the right hand
    bool operator==(const Shot&) const = default;
};
// Which view fits a piece: `kind` is a kind of the catalog ("Shoes"), `name` its name ("Tattoo, left forearm - design 245")
Shot shot_for(std::string_view kind, std::string_view name);
const char* name_of(View view);

struct Now {
    std::int64_t ms = 0;               // the PC's own steady clock (QueryPerformanceCounter). Never VISE's time step added up: that one stands still in a pause
    bool show = false;                 // the menu is open, has the controls, and Ace isn't blocked. False is closing
    bool calm = false;                 // Live::calm()
    int loads = 0;                     // Live::loads()
    std::optional<swap::Who> who;      // Live::played()
    Shot shot;
    std::uint32_t about = 0;           // another number = the player looks at something else now (another page, another kind of piece): what he has turned and
                                       // zoomed by hand ends, also when the view is the same. While it stays the same his zoom stays
    float turn = 0, tilt = 0, zoom = 0; // by hand since the last tick: degrees, degrees, notches (+ is nearer)
    float free_from = .775f;           // where the free part of the screen begins, 0 to 1
    float free_down = .8f;             // how far down it goes in the views whole, legs and feet; 1 when nothing shades the bottom
    float aspect = 16.f / 9;           // width / height of the screen
    float lamps = 1'600;               // how strong the main lamp is, 0 = no lamps. The other one has 45 % of it
    float drift = 2;                   // the slow movement: degrees to each side, 0 = none
    bool through = false;              // cut away whatever stands between the camera and her, as VANTA does: no other side is looked for.
                                       // Whether the game still draws a room that is seen from outside has to be tried
    bool first_person = false;         // film her in first person view too. Only the test plugin asks for that
    bool unseen = false;               // film her although the game says that she is invisible. Only the test plugin asks for that
    bool far_cut = false;              // draw nothing that is more than 2.5 m behind her. Only the test plugin asks for that
    bool hold_idle = false;            // keep the game's idle camera away while she is filmed. Only the test plugin asks for that
};
struct Shown {
    bool on = false;                   // our camera has the picture
    float curtain = 0;                 // how dark the free part is to be drawn, 0 to 1. Take it away when it is not renewed for 0.5 s
    const char* line = "";             // for the player, empty = nothing to say. It can come with a picture too: "Too little room here ...", "No better view here ..."
    View view = View::whole;           // what is shown, while `on`
    bool as_wanted = true;             // false: the view that was asked for did not fit, `view` is another one
};

struct Options {
    std::function<void(const std::string&)> log;
    // One short text that outlives the plugin but not the game (an environment variable): it says that the camera is on
    std::function<std::string()> read_note;
    std::function<void(const std::string&)> write_note;
    std::function<double()> clock;     // microseconds. Without it the PC's own; a test brings its own, so that a busy PC changes nothing
    bool detail = false;               // a line of numbers every second while she is filmed. For the test plugin
};

// For the test plugin's window and log
struct Numbers {
    const char* state = "off";
    View view = View::whole;
    int camera = 0;
    double x = 0, y = 0, z = 0;        // where the camera is
    double distance = 0, lens = 0;     // metres, degrees
    double side = 0;                   // degrees round her, 0 = front
    bool tight = false;                // too little room: the edges of the view are cut off
    double near_cut = 0;               // nothing nearer than this is drawn, metres
    int seen = -1;                     // does the game say that she is visible: 1 yes, 0 no, -1 no answer
    double legs = 0, upright = 0, span = 0;
    double average_us = 0, worst_us = 0;
    int releases = 0;
};

class Preview {
public:
    Preview(live::Natives& natives, Options options);
    ~Preview();                        // calls no native: they don't answer any more by then
    Preview(const Preview&) = delete;
    Preview& operator=(const Preview&) = delete;

    Shown tick(const Now& now) noexcept; // every script tick, also with show = false
    void end_of_tick(std::int64_t ms) noexcept; // last in every script tick, with the same clock: if tick() was not called, that is closing
    // For the crash guard, in the order they are needed. All three are shown in plugin/main.cpp
    void give_back() noexcept;         // let go now, whatever is going on
    bool owes() const noexcept;        // after give_back(): somebody else has the picture and script cameras are still switched on. Somebody has to look again
    bool settle_after_crash(std::int64_t ms) noexcept; // every tick from then on, and nothing else. True: nothing is owed any more
    Numbers numbers() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> i_;
};

} // namespace ace::preview

// The script side. The menu posts requests from the render thread; they run here, on the script tick, one at a time.
// What the menu shows comes back as a View that is never changed after it was published.
#pragma once

#include "model.hpp"

#include <vise.hpp>
#include <vise_game.hpp>
#include <windows.h>

#include <atomic>
#include <deque>
#include <mutex>

namespace ace {

struct Request {
    enum class Op : std::uint8_t { put_on, take_off, swap, own_look, piercings_out, redraw, slider, undo, check_code, import_code, export_code, put_on_hash, take_off_hash, take_off_any, clothes_off, spare_off, give_back, match_body, pattern, skin_tone, eye_colour };
    Op op = Op::undo;
    Who who = Who::jason;
    ItemId item = 0;
    std::uint32_t version = 0;       // put_on
    SwapChoice choice;
    HashPick hash;                   // put_on_hash; take_off_hash, take_off_any and skin_tone use only hash.hash
    std::uint64_t picture = 0;       // eye_colour
    int slider = 0, step = 0;
    CodeKind code = CodeKind::outfit;
    std::string text;
    bool ticked = false;             // import_code; give_back: yes
    std::shared_ptr<const PatternOrder> order{}; // pattern
    CodeChoice npc{};                // import_code, for NPC codes
};
Feature feature_of(const Request& request);
int free_of(const Look& look); // storage places Ace may still use
const char* not_connected_text(Feature feature); // "Hair, clothes and tattoos aren't connected yet. Nothing was changed."

struct PlacesQuestion {
    Who who = Who::jason;
    ItemId item = 0;
    SwapChoice choice;
    HashPick hash;                   // a custom hash instead of an item
    std::vector<ItemId> cards;       // the pieces on the screen: can they go on?
    bool operator==(const PlacesQuestion&) const = default;
};

struct View {
    Status status;
    std::array<bool, kFeatures> connected{};
    bool read = false;               // status was filled at least once
    bool busy = false;               // an action is waiting or running
    bool stay = false;               // the character is being changed and that takes a moment: don't switch characters now
    std::uint32_t answers = 0;       // goes up with every reply
    Reply reply;                     // the newest reply, and what it answers
    Request asked;
    PlacesQuestion question;         // what `places` answers
    int places = -1;                 // more storage places needed, -1 not known
    std::vector<CanGo> can_go;       // about question.cards
    std::string toast;               // for the closed menu: how the last action ended, or what the game has saved
    std::uint64_t toast_until = 0;   // GetTickCount64
    std::uint64_t news_at = 0;       // GetTickCount64 of status.news_text, 0 when an action has ended since: then it is old
    bool can(Feature f) const { return connected[static_cast<std::size_t>(f)]; }
};

class Engine {
public:
    void start(vise::Host host, std::unique_ptr<Actions> actions);

    // Render thread
    std::shared_ptr<const View> view() const;
    void post(Request request);
    void ask_places(const PlacesQuestion& question);
    void answer(bool go_on);                     // to a reply that asks
    void watch(const FilmWish& wish);            // every frame while the menu is drawn
    Film film() const;
    PatternDesk* patterns() const { return patterns_; } // null: not connected
    // Whether the closed menu has something to show. Almost free: the render thread asks every frame
    bool has_notice() const { return notice_until_.load(std::memory_order_relaxed) > GetTickCount64(); }

    // Script thread. `open`: the menu is open. `block`: hold the game's input back.
    void tick(double seconds, bool open, bool block);
    Actions* actions() const { return actions_.get(); } // script thread only: for the end of the tick, and for a crash

    // After a crash: may the character be half changed, or was there a warning not to save? Needs no lock
    bool unsafe() const { return changing_ || warned_; }

#ifdef ACE_TEST
    void while_locked(void (*f)()) { std::lock_guard lock(mutex_); f(); }
#endif
    std::uint64_t last_tick() const { return last_tick_; } // GetTickCount64 of the last tick

private:
    Reply run(const Request& request);
    void finish(Reply reply, View& next);
    void hold_input();
    void publish(std::shared_ptr<View> next);

    vise::game::NativeInvoker natives_;
    std::unique_ptr<Actions> actions_;
    PatternDesk* patterns_ = nullptr; // set once, before the first frame
    std::array<bool, kFeatures> connected_{};

    mutable std::mutex mutex_;
    std::shared_ptr<const View> view_ = std::make_shared<View>();
    std::deque<Request> queue_;
    PlacesQuestion question_;
    std::optional<bool> answer_;
    FilmWish wish_;
    Film film_;
    std::atomic<std::uint64_t> notice_until_{0};
    std::atomic<std::uint64_t> last_tick_{0};
    std::atomic<bool> changing_{false}, warned_{false};

    // script thread only
    std::uint64_t changing_since_ = 0;
    bool running_ = false, was_open_ = false;
    int news_ = 0;
    Request current_;
    double since_read_ = 0;
    using Block = void (*)(std::uint32_t);
    Block block_polled_keys_ = nullptr;
};

} // namespace ace

// The game side of the page Patterns: the maker, the steps around it, the pattern list and the player's own list. Script tick, except where
// pattern_desk.hpp says "any thread". Everything that changes clothes goes through maker::Steps: see maker/README.md, "The calls the menu makes".
//
//   PatternWork w({natives, session, engine, table, index}, folder, bytes_of("ace-patterns.bin"), log);   // after the Session, destroyed before it
//   every script tick, after session.tick():   w.tick(ms);   and session.hold_still(w.dont_save()) while that is not empty
//   Put on, Take off, Undo:                    w.put_on, w.take_off, w.undo instead of the Session's own
//   the page's buttons:                        w.order(who, order)
//   until it has ended:                        while w.busy(): w.reply()
//   after any other change of the Session:     w.others_changed(who). Then w.settling() until it is false: places nobody needs are emptied
#pragma once

#include "pattern_desk.hpp"

#include "ace/actions/session.hpp"
#include "ace/maker/irises.hpp"
#include "ace/maker/menu.hpp"
#include "ace/maker/steps.hpp"

#include <atomic>
#include <chrono>
#include <mutex>

namespace ace {

class PatternWork final : public PatternDesk {
public:
    struct Parts { live::Natives& natives; actions::Session& session; maker::Engine& engine; const hash::Table& table; const items::Index& index; bool whole = false; }; // whole: complete_clothes is on
    PatternWork(const Parts& parts, std::filesystem::path folder, std::string list_bytes, std::function<void(const std::string&)> log);
    ~PatternWork() override; // on the script tick, before the Session goes. No tick any more: leak both
    PatternWork(const PatternWork&) = delete;
    PatternWork& operator=(const PatternWork&) = delete;

    void tick(std::int64_t ms);
    bool busy() const { return steps_.busy() || off_first_ != OffFirst::no; }
    actions::Reply reply() const;
    actions::Reply put_on(swap::Who who, std::vector<actions::Pick> picks);
    actions::Reply take_off(swap::Who who, std::uint32_t kit);
    actions::Reply undo(swap::Who who);
    actions::Reply order(Who who, const PatternOrder& order);
    // Another color for the eyes that are on: the same eyeball with another iris. 0: the pair it was made from
    struct Eyes { bool known = false; std::uint32_t kit = 0, original = 0; std::uint64_t picture = 0; int places = 0; std::string why_not; }; // known: a pair is on and Ace can tell its color. original: the game's own piece. picture 0: not one of irises.hpp. places: free ones another color needs for the change. why_not: why there is no other color, for the player. The way back to `original` needs a free place too
    Eyes eyes_on(swap::Who who);                                     // script tick. Cheap: read again when something has changed, and once a second
    actions::Reply eyes(swap::Who who, std::uint64_t picture);       // then busy() and reply(), as for order()
    void others_changed(swap::Who who) { tidy_ = who; }
    bool settling();
    std::string dont_save() const { return maker_.dont_save(); }

    // A pasted text. nullopt: it is not one of Ace's own codes
    std::optional<Reply> check_code(Who who, std::string_view pasted);
    std::optional<actions::Reply> import_code(Who who, std::string_view pasted);
    void name_made(std::uint32_t kit, Item& card) const;             // on the page Wearing: "Tactical vest, Purple & orange camo"
    bool kept(const NewLook& look) const { return list() && list_.kept(look.original, look.pattern, look.palette, look.numbers.data()); } // it was saved in the real game, and was there after a restart
    int with_originals(swap::State& state) const;                    // for a SaveGarage code, which only knows pieces of the game. How many had a pattern or a color: eyes go too, and are not counted

    const patterns::List* list() const override { return list_problem_.empty() ? &list_ : nullptr; }
    std::string problem() const override { return list_problem_; }
    std::string why_not(Who who, const NewLook& look) const override;
    std::string why_no_piece(Who who, std::uint32_t piece) const override;
    bool loads(std::uint32_t piece) const override { return pieces_.can_load(piece); }
    std::optional<NewLook> made(std::uint32_t id) const override;
    std::uint32_t id_of(const NewLook& look) const override;
    Item piece(Who who, std::uint32_t piece) const override;
    std::string look_name(const NewLook& look) const override;
    std::shared_ptr<const PatternState> state() const override;
    void ask(Who who, const NewLook& look) const override;

private:
    // The maker can't make anything from a piece that has a storage place itself: the game keeps no second copy of it. Taking it off empties the place.
    // So it comes off first and the new look goes on after that. If that fails, the piece goes on again
    enum class OffFirst : std::uint8_t { no, off, look, back };
    struct On { std::uint32_t kit = 0, version = 0; };
    bool own_place(swap::Who who, const NewLook& look) const;        // that is so, and it is on, so that it can come off
    maker::Count count_of(Who who, const NewLook& look);             // Steps::count, and knows about that
    void off_first_goes_on();
    Eyes read_eyes(swap::Who who, std::uint32_t& version);
    void eyes_go_on();
    On on_now(swap::Who who, std::uint32_t original) const;          // this piece, or one made from it. kit 0: neither is on
    maker::Options options(const Parts& parts, const std::filesystem::path& folder);
    std::uint32_t lender(std::uint32_t palette) const;
    actions::Reply no(std::string why) const;
    void remember(Who who, const NewLook& look, bool first);
    void read_mine();
    void write_mine();
    void publish();
    void count(std::int64_t ms);

    actions::Session& session_;
    const hash::Table& table_;
    const items::Index& index_;
    std::function<void(const std::string&)> log_;
    std::string bytes_;
    patterns::List list_;
    std::string list_problem_;
    actions::Pieces pieces_;
    mutable std::map<std::uint32_t, std::uint32_t> lenders_;         // by palette. Script tick
    maker::Maker maker_;
    maker::Steps steps_;
    std::filesystem::path file_;
    bool file_bad_ = false;                                          // it is there and can't be read: never written over
    std::vector<MyPattern> mine_;
    OffFirst off_first_ = OffFirst::no;
    std::uint32_t version_ = 0;                                      // of the piece that came off first
    actions::Reply said_;                                            // while off_first_ is not `no`, and how it ended
    bool said_counts_ = false;
    int off_loads_ = 0;
    struct Wish { swap::Who who; std::uint32_t original, version; int loads; };
    std::optional<Wish> eyes_wish_;                                  // another color is being made. If the original has it itself, that one goes on
    struct Seen { bool good = false; unsigned change = 0; std::int64_t at = 0; Eyes eyes; } eyes_seen_[2];
    std::int64_t now_ = 0;
    std::optional<std::pair<Who, NewLook>> doing_;                   // goes into "My patterns" when it is on
    std::optional<swap::Who> tidy_;
    int loads_ = -1;
    std::int64_t counted_at_ = -10'000;
    bool count_old_ = true;

    mutable std::mutex mutex_;
    std::shared_ptr<const PatternState> state_ = std::make_shared<PatternState>();
    mutable std::optional<std::pair<Who, NewLook>> asked_;
    mutable std::chrono::steady_clock::time_point asked_at_{};       // the page asks every frame. When it is closed, nothing is counted
    PatternCount counted_;                                           // script tick
};

// What the page gets before the lists are read. From then on it hands everything on
class LateDesk final : public PatternDesk {
public:
    std::atomic<const PatternWork*> to{nullptr}; // set once
    std::atomic<bool> never{false};              // it will not come: the start went wrong
    const patterns::List* list() const override { const auto* d = get(); return d ? d->list() : nullptr; }
    std::string problem() const override { const auto* d = get(); return d ? d->problem() : never ? "Ace could not start this page. ace.log says why." : "One moment. Ace is still reading its lists."; }
    std::string why_not(Who who, const NewLook& look) const override { const auto* d = get(); return d ? d->why_not(who, look) : problem(); }
    std::string why_no_piece(Who who, std::uint32_t piece) const override { const auto* d = get(); return d ? d->why_no_piece(who, piece) : problem(); }
    bool loads(std::uint32_t piece) const override { const auto* d = get(); return d && d->loads(piece); }
    std::optional<NewLook> made(std::uint32_t id) const override { const auto* d = get(); return d ? d->made(id) : std::nullopt; }
    std::uint32_t id_of(const NewLook& look) const override { const auto* d = get(); return d ? d->id_of(look) : 0; }
    Item piece(Who who, std::uint32_t id) const override { const auto* d = get(); return d ? d->piece(who, id) : Item{}; }
    std::string look_name(const NewLook& look) const override { const auto* d = get(); return d ? d->look_name(look) : std::string{}; }
    std::shared_ptr<const PatternState> state() const override { const auto* d = get(); return d ? d->state() : empty_; }
    void ask(Who who, const NewLook& look) const override { if (const auto* d = get()) d->ask(who, look); }

private:
    const PatternWork* get() const { return to.load(std::memory_order_acquire); }
    std::shared_ptr<const PatternState> empty_ = std::make_shared<PatternState>();
};

} // namespace ace

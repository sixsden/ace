// What Ace can do with a piece, worked out from the lists alone: whom it may ask the game for, which pieces that brings in,
// and as what a piece of the item list goes on. The menu's lists and the Session give the same answers, because they ask here.
// Never changes once it is made: any number of threads may read it.
#pragma once
#include "ace/hash/hash.hpp"
#include "items.hpp"
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace ace::actions {

struct Pick {
    hash::Entry entry;
    std::uint32_t version = swap::kBaseState; // what goes on, also where hash::Entry can't say it
    bool custom = false;                // typed as a hash by the player. Only decides where Status shows it
    std::string problem;                // not empty: it can't go on, and why
    const swap::Person* person = nullptr; // a head: it goes on as this person's face, with the eyes and teeth that belong to it
    bool ask_game = false;              // the lists don't know where it goes, the running game may: Session::pick asks it. It can't go on before that
    bool colour = false;                // of brows and beard: it only ever takes the place of a colour
    bool never = false;                 // with a problem: nothing for this character at all. Leave it out of the list
    bool ok() const { return problem.empty() && entry.kit; }
};

class Pieces {
public:
    // table has to be ready(). index may be nullptr. Both outlive this
    static constexpr std::uint32_t kCarriers = 400;     // so many wearers of a piece are looked at
    Pieces(const hash::Table& table, const items::Index* index);
    bool offered(const swap::Person& person) const;     // false: wears a piece that may be a child's. Never loaded, never listed
    const swap::Person* of_model(std::uint64_t model) const; // one person of each model Ace may ask for: no children in it. Also those who are on no page (swap::only_wearers)
    const swap::Person* to_ask(std::uint64_t model, const items::Item& piece) const; // the same, for this piece: nobody who is on no page is ever asked for a head
    // A head that somebody is known to have, and nobody on the People page: its people are held back, left out or only bring clothes. It never goes on:
    // not by its card, not by its hash, not in a code, not when the game has it ready
    bool off_limits(std::uint32_t kit) const;
    bool bare_body(swap::Who who, std::uint32_t kit) const; // a layer of the bare body: never, whoever wears it
    static constexpr std::string_view kOffLimits = "Only people who are not on the People page have this head. Ace never puts it on.";
    // The game has it ready by itself, or somebody Ace may ask for wears it (Item::access). What only the save has stored is not in
    // this: the running game knows better, so it is asked first (Loader, Session::here)
    bool can_load(std::uint32_t kit) const;
    Pick pick(swap::Who who, std::uint32_t item, std::uint32_t version = 0) const; // see Session::pick
    // A typed hash of the lists that hash/ takes for hair, a hair color, brows or a beard, but that the game keeps in a place of its own (an
    // eyelash color, a body hair color): how its card puts it on, or why not. As a hair color it would take the hair color away. Empty: it goes where it was typed for
    std::optional<Pick> own_place(swap::Who who, hash::Part part, std::uint32_t item, std::uint32_t version = 0) const;
    void place(swap::Who who, Pick& pick, hash::Layer layer) const; // a pick with ask_game, and what the game says
private:
    const hash::Table& table_;
    const items::Index* index_;
    std::vector<const swap::Person*> never_;
    std::vector<std::uint64_t> no_page_;                // models of swap::only_wearers, sorted
    std::vector<std::uint32_t> off_limits_;             // sorted
    std::map<std::uint64_t, const swap::Person*> by_model_;
    std::vector<std::uint32_t> worn_;                   // by the people of swap/ that can be asked for, sorted
    std::map<std::uint32_t, const swap::Person*> heads_[2];
    std::map<std::uint8_t, std::uint32_t> kind_slot_;   // the slot nearly all pieces of a kind take
};

} // namespace ace::actions

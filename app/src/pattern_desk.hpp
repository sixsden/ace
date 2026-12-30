// What the page Patterns (patterns_page.cpp, render thread) and the game side (pattern_work.cpp, script tick) tell each other.
// The page never sees the maker, the maker never sees the page.
#pragma once

#include "model.hpp"
#include "patterns.hpp"

namespace ace {

// A piece of clothing with another pattern, or, for a piece without a pattern, with another palette and its three numbers
struct NewLook {
    std::uint32_t original = 0;              // always a piece of the game, never one Ace has made
    std::uint32_t pattern = 0, palette = 0;  // one of the two
    std::array<std::uint8_t, 3> numbers{};
    bool any() const { return original && (pattern || palette); }
    bool operator==(const NewLook&) const = default;
};
struct PatternOrder {
    enum class Do : std::uint8_t { put_on, own_look, forget } what = Do::put_on; // own_look: the piece as the game has it. forget: only from the list "My patterns"
    NewLook look;
};
struct PatternCount {                        // about storage places. It changes nothing
    Who who = Who::jason;
    NewLook look;                            // what it was counted for. Another one than asked: wait
    bool ok = false;                         // it can be made, as far as can be said before the piece is loaded
    int more = 0;                            // places it takes
    std::string text;                        // "This uses 1 storage place. 5 are free.", or why not
};
struct MyPattern {
    Who who = Who::jason;
    NewLook look;
    std::uint32_t id = 0;                    // the number of the made piece
    bool operator==(const MyPattern&) const = default;
};
struct PatternState {
    std::vector<MyPattern> mine;             // the newest first
    PatternCount count;
};

class PatternDesk {
public:
    virtual ~PatternDesk() = default;
    // Any thread
    virtual const patterns::List* list() const = 0;                 // null: it can't be used, and problem() says why
    virtual std::string problem() const = 0;
    virtual std::string why_not(Who who, const NewLook& look) const = 0; // the rules of the lists, for a card, "My patterns" and a pasted code. Empty: it may be tried
    virtual std::string why_no_piece(Who who, std::uint32_t piece) const = 0; // no pattern and no color at all, and why. Empty: something can be chosen
    virtual bool loads(std::uint32_t piece) const = 0;               // Ace knows a way to get it. Else it only goes when it is on
    virtual std::optional<NewLook> made(std::uint32_t id) const = 0; // what a piece Ace has made was made from
    virtual std::uint32_t id_of(const NewLook& look) const = 0;
    virtual Item piece(Who who, std::uint32_t piece) const = 0;      // name, worn_by, shape, id. An empty name: not in the list
    virtual std::string look_name(const NewLook& look) const = 0;    // "Purple & orange camo, shirts"
    virtual std::shared_ptr<const PatternState> state() const = 0;   // never null
    virtual void ask(Who who, const NewLook& look) const = 0;        // count this one. Every frame
};

} // namespace ace

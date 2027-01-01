#pragma once
#include "history.hpp"
#include "under.hpp"
#include <algorithm>

namespace ace::actions {

constexpr const char* kLookCode = "NPC code"; // Op::what of all parts of one
constexpr std::uint32_t kHisLashes = 0x5d08bce5; // the game puts them into every look of Jason's. swap/ doesn't know them

struct Session::Op {
    enum class Kind : std::uint8_t { PutOn, TakeOff, Person, OwnLook, Piercings, Undo, Change, Remove } kind = Kind::PutOn;
    Who who = Who::Lucia;
    std::string what;                       // for Undo's label
    std::vector<Pick> picks;                // PutOn
    bool bare = false, looked = false;      // looked: what has to come off first has been found
    std::vector<std::uint32_t> off;         // TakeOff, Remove. Empty: TakeOff all of Ace's, Remove all clothes
    std::string person;                     // Person
    int parts = -1;
    bool keep_skin = false, no_sunburn = false;
    Planner planner;                        // Change
    bool may_be_nothing = false;            // one of several: nothing to do is fine
    std::vector<std::uint32_t> leave;       // Undo: only a storage place had these, and the game has not loaded them. They stay away
    bool keep_all = false;                  // Undo: a piece that would give its place away could not be held. Nothing in a saved outfit gives way then
    std::vector<std::uint32_t> later;       // of the same code: the parts after this one put these on, so they don't come off for good
    bool code = false;                      // one part of a look out of a code. When it is on already, the next part goes on
    bool skin = false;                      // PutOn: the body pieces that match the head. Found anew each time the outfits are read
    bool tone = false;                      // TakeOff, Remove: the skin tone goes, and the normal one is back or there is none. It is part of the body, and only this may take it off
};
struct Session::Prepared {
    enum class Can : std::uint8_t { Ready, Nothing, No } can = Can::No;
    std::string problem;
    bool by_hash = false;
    hash::Order order;
    swap::Request request;
    State before, after;                    // what request.before and .after point to: copied by swap::Job::start
    bool has_before = false, has_after = false;
    std::optional<KitList> body;            // for an exact Undo of what is on screen
    KitList load;                           // everything the game has to have loaded before anything is written
    KitList wish;                           // the hat, glasses or headphones that give way, or come back with Undo. Held if somebody brings them; else it goes on without
    std::vector<std::uint32_t> lost;        // gone after the next load
    std::vector<std::uint32_t> again;       // new hats, glasses and headphones: off after every load
    std::vector<std::uint32_t> losing;      // give their place to something else. If the write fails they have to go back into it, and
                                            // the game takes only what it knows: so they are held before anything starts
    int needed = 0;                         // places on top of those in use
    int free_after = 0;                     // and free when it is done
    std::vector<std::uint32_t> kept_only;   // of lost: on nobody then, only a saved outfit has it
    bool changed = false;                   // Undo: the player or the game has changed the look since, and Undo takes that back
    std::vector<std::uint32_t> off_too, back_too; // Undo: of that, what comes off with it, and what comes back on
    std::string question;                   // to ask before anything else
    std::vector<std::uint32_t> own_off;     // Person: the player's own tattoos, make-up and the like that go with the part. Part of the question
    bool undone = false;                    // Undo: the player has taken it back already, in the game
    std::vector<std::uint32_t> removed;     // Remove: what goes
    std::vector<std::string> lines;
    std::vector<Mine> mine;                 // on before this
    std::vector<Mine> planned;              // Change, Remove, Undo: what counts as Ace's afterwards
    State base;                             // the look without them
};
enum class Session::Sort : std::uint8_t { Garment, Accessory, Underwear, Hair, HairColour, Brows, Lashes, Beard, BodyHair, MakeUp, Piercing, Tattoo, ShopTattoo, Nails, Skin, Fixed, Unknown };
struct Session::Candidate { int step; const State* state; std::uint64_t print, other; bool saved; int of = 0; bool before = false, no_undo = false;
                            bool sure = false, open = false; int at = 0; }; // of: the step whose look this is, before or after it. 0: a mark. sure: a save really had it. open: but it was no finished look. at: which of two is the later one
struct Session::Match {
    enum class Is : std::uint8_t { Nothing, Exact, Incomplete, Loose } is = Is::Nothing;
    int step = 0;
    bool unsure = false;                    // several, with different pasts
    std::vector<int> all;
    std::optional<State> want;              // Incomplete: what it should look like
    std::vector<std::uint32_t> missing;
    std::size_t odd = 0;                    // so many of them can't have been lost by a load
    std::vector<std::uint32_t> extra;       // Incomplete: own brows, lashes or body shape that the load has put into the look
    bool near = false;                      // nothing fits yet, but one does if the game changes the outfit and the hair back
    bool no_undo = false;                   // that save was made when Ace could not tell what was there before
    std::uint64_t look = 0;                 // Exact, Incomplete: print of the look it is
    std::vector<std::pair<std::uint32_t, Kit>> maybe; // Incomplete, and more than one save fits: only some of them have these on, and all are still stored
    std::vector<std::uint32_t> older;       // Incomplete, and an older save fits as well: what was on in that one only
    std::vector<std::uint32_t> off;         // Exact, saved in the middle of something: what was on before or after it
};

inline bool holds_place(const State& s, std::uint32_t kit) { return std::find(s.places.begin(), s.places.end(), kit) != s.places.end(); }
inline bool is_worn(const State& s, std::uint32_t kit) { return kit && (s.places[0] == kit || s.places[1] == kit || s.places[22] == kit); } // the hat, glasses or headphones in the items menu
inline bool in_outfits(const State& s, std::uint32_t kit) { return std::any_of(s.records.begin(), s.records.end(), [&](const auto& r) { return holds(r.kits, kit); }); }
// the outfit that is shown: an empty saved one shows the outfit worn
inline const swap::Record* shown_outfit(const State& s) { const swap::Record* a = s.find(s.active); return a && a->readable && !a->kits.empty() ? a : s.find(swap::kWornRecord); }
inline void add(KitList& to, Kit k) { if (std::find(to.begin(), to.end(), k) == to.end()) to.push_back(k); }
inline void add(std::vector<std::uint32_t>& to, std::uint32_t k) { if (!holds(to, k)) to.push_back(k); }
inline KitList screen_lists(const State& s) // what the game draws from
{
    KitList l;
    for (const swap::Record* r : {s.find(swap::kBaseLook), shown_outfit(s)}) if (r) for (const Kit k : r->kits) if (!holds(l, k.id)) l.push_back(k);
    return l;
}
// a saved outfit stays as it is: what is on is copied first
inline void into_worn(State& s) { if (const swap::Record* r = shown_outfit(s); r && r->slot != swap::kWornRecord) if (swap::Record* worn = s.find(swap::kWornRecord)) { worn->kits = r->kits; s.active = s.last = swap::kWornRecord; } }
inline constexpr int kOrder[] = {11, 10, 9, 8, 7, 6, 5, 4, 21, 20, 19, 18, 17, 16, 15, 14, 13, 3, 2, 12}; // places Ace may use, as in swap/ and hash/
inline int free_place(const State& s) { for (const int i : kOrder) if (!s.places[static_cast<std::size_t>(i)]) return i; return -1; }
inline std::vector<std::uint32_t> look_and_worn(const State& s) { auto l = swap::look_records(s); l.push_back(swap::kWornRecord); return l; }
// none of them is in the look or in the outfit that is on: only saved outfits have them
inline bool only_kept(const State& s, const std::vector<std::uint32_t>& kits)
{
    auto l = look_and_worn(s);
    if (const swap::Record* r = shown_outfit(s)) l.push_back(r->slot);
    return std::all_of(kits.begin(), kits.end(), [&](std::uint32_t k) { return !is_worn(s, k) && in_outfits(s, k) && std::none_of(l.begin(), l.end(), [&](std::uint32_t slot) { const auto* r = s.find(slot); return r && holds(r->kits, k); }); });
}
inline bool shown(const State& s, std::uint32_t kit) // in the look or in the outfit that is on
{
    const swap::Record *base = s.find(swap::kBaseLook), *worn = shown_outfit(s);
    return (base && holds(base->kits, kit)) || (worn && holds(worn->kits, kit));
}
inline const char* name_of(Who w) { return w == Who::Lucia ? "Lucia" : "Jason"; }

} // namespace ace::actions

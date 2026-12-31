// Ace share codes, the thinking part: from a pasted code to what has to change on Lucia or Jason, and from what is worn
// to a code. Knows no natives, no files and no game. codes/ reads and writes the texts, hash/ and catalog/ know the pieces.
// Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage), GPL-3.0. See share/README.md and share/NOTICE.
//
//   const auto found = share::look_at(table, pasted);                      // any thread, no game needed
//   game.read_state(who, now);                                             // script tick, from here on
//   auto plan = share::plan_outfit({table, &index}, now, found.outfit, {.kept = kept_list});
//   if (plan.can != share::Can::Yes) show(plan.problem);                   // else show plan.preview and plan.lines
//   ... a request of ours holds every piece of plan.change.hold, every piece of plan.change.load is loaded(), the first
//   copy is kept. Then in ONE tick: read_state, plan again,
//   auto r = plan.change.request(); r.custom = hash::for_swap(table, kept_list);
//   swap_job.start(who, r, now_ms);                                        // and tick() until it is not busy
//   Done or NotSaved: kept_list = plan.kept, and read_body to see that all is on. The way back: plan.change.way_back()
//
// Nothing here throws, keeps state or waits. Texts are simple English for the player; string_views are fixed texts or
// belong to the lists, except where a std::string is given.
#pragma once
#include "ace/hash/live.hpp"
#include "body.hpp"
#include "cars.hpp"
#include "items.hpp"
#include "outfits.hpp"

namespace ace::share {

using swap::Kit;
using swap::KitList;
using swap::State;
using swap::Who;

struct Lists {                              // both have to live longer than the call
    const hash::Table& table;               // has to be ready()
    const items::Index* catalog = nullptr;  // nullptr: every piece counts as "not known if it stays"
};
constexpr codes::Character to_codes(Who who) noexcept { return who == Who::Lucia ? codes::Character::lucia : codes::Character::jason; }
constexpr Who from_codes(codes::Character c) noexcept { return c == codes::Character::lucia ? Who::Lucia : Who::Jason; }

// ---- which code is it? ------------------------------------------------------------------------------------------------
enum class Is : std::uint8_t {
    Nothing,        // empty, or no code and no hash
    Outfit,         // `outfit` is filled
    Body,           // `body` is filled
    Car,            // `car` is filled. Cars are not in Ace yet: only show it
    Hash,           // a hash or a line with hashes: hand the text to the Hash section
    Other,          // a Save Garage code Ace has no use for (a Studio preset)
    Broken,         // it looks like a code, but a part is missing or wrong
    Npc,            // `npcs` is filled: lines another tool keeps for its saved NPCs
};
// One line of Kerosene's saved NPCs: npc.22=MODEL|look:4,=PIECE:KIND,=PIECE:KIND... or npc.90=model_name|...,?PIECE,=PIECE:KIND...
// It names the pieces and not their versions, so each goes on in its normal one. The kind is the game's own and not needed. What "?" means
// is not known. In all codes seen, those pieces are in the "=" list too, so they are not read
struct NpcCode {
    std::string number;                     // "22". Empty: the line began without it
    std::string model;                      // "csc_mlm_dlvr2_f_00" or "0x08DF843E0D78A193". Only a hint: nothing is asked of the game by it
    std::vector<std::uint32_t> pieces;      // each once, in the order of the line
    int unreadable = 0;                     // pieces that are cut off or damaged. Left out, never guessed
};
inline constexpr std::size_t kMaxNpcCodes = 32, kMaxNpcPieces = 200;
std::vector<NpcCode> read_npcs(std::string_view pasted) noexcept; // empty: there is none in it. A code without any piece is in the list
struct Found {
    Is is = Is::Nothing;
    std::string sentence;                   // one, for the player. Empty only when there is no memory
    codes::Outfit outfit;
    codes::BodyShape body;
    codes::CarSummary car;
    std::vector<NpcCode> npcs;
    codes::Error error = codes::Error::none; // Broken: why, for the log
    bool usable() const noexcept { return is == Is::Outfit || is == Is::Body; }
};
Found look_at(const hash::Table& table, std::string_view pasted) noexcept;

// ---- a change to the outfit lists -------------------------------------------------------------------------------------
// hash::Job can only do single pieces, so a whole outfit and the sliders go through swap::Job, which writes any two states
// exactly: its Undo makes the lists equal to `Request::before`. Here that is the state that is wanted.
struct Change {
    State before, after;                    // the whole character: now, and as it will be
    std::vector<swap::PlannedRecord> records; // only the lists that differ
    std::vector<swap::Placed> store;        // was: 0, or a piece Ace itself had put there and nothing uses any more
    std::vector<swap::Freed> free;          // places Ace had filled and nothing uses any more
    int needed = 0, room = 0;               // places the pieces need (stored ones too), and can have
    std::vector<std::uint32_t> will_not_stay; // gone after the next load. Ask the player first
    KitList load;                           // new pieces: all have to be loaded() before the job starts
    KitList hold;                           // of these, the ones no place and no mark keeps in the game. Loaded is not enough:
                                            // the game takes such a piece off again within a second (seen in the game
                                            // 2026). Make a request of your own for each (request_wearer), also when it is
                                            // loaded, and keep it for as long as the piece is on. swap::Job itself only
                                            // finds people in its own list, and does not notice clothes that went missing
    KitList carry;                          // new hats, glasses and headphones: they go on the person only. The game itself keeps them, in
                                            // places 0, 1 and 22, and takes them off at every load. In `load` and `hold` too, never in `after`
    bool any() const noexcept { return !carry.empty() || !records.empty() || !store.empty() || !free.empty() || before.active != after.active || before.last != after.last; }
    // For swap::Job::start. They point into this object: it has to live, unmoved, until start() has returned.
    swap::Request request() const { swap::Request r; r.kind = swap::Request::Kind::Undo; r.before = &after; r.after = &before; r.carry = carry; return r; }
    swap::Request way_back() const { swap::Request r; r.kind = swap::Request::Kind::Undo; r.before = &before; r.after = &after; return r; }
};
enum class Can : std::uint8_t { Yes, Nothing, No }; // Nothing: it is like that already

// ---- an outfit code ---------------------------------------------------------------------------------------------------
enum class Why : std::uint8_t {
    None, Unknown,                          // Unknown: nobody knows this piece. It goes on only when the player says so
    Child, CarPart, OtherBody, NotClothes, VersionCode, BadVersion, SamePlace, HidesOutfit, Dropped, NotShown, BareBody,
};
enum class Fate : std::uint8_t { GoesOn, AskFirst, LeftOut };
struct Piece {
    hash::Entry entry;                      // part (always Piece), kit, slot, version (0 = base), anyway
    std::uint32_t state = 0;                // the version as the code has it
    Fate fate = Fate::LeftOut;
    Why why = Why::None;
    std::string_view name;                  // empty: no name known
    // for a piece that goes on
    std::string_view label;                 // hash::save_label: "Saves", "Should save", "Untested", "Can't be saved" ...
    bool uses_place = false;                // it has or gets one of the 23 places
    bool stays = true;                      // false: gone after the next load
    bool again = false;                     // a hat, glasses or headphones: off after every load, and put on again in the items menu
    bool new_here = false;                  // it is not on now
    bool operator==(const Piece&) const = default;
};
struct OutfitOptions {
    bool unknown_too = false;               // the player said yes to pieces nobody knows
    hash::Earlier kept = {};                // the kept list of this save and character
};
struct OutfitPlan {
    Can can = Can::No;
    std::string_view problem;               // why not Yes
    std::vector<Piece> pieces;              // all of the code, in its order
    int going = 0, asking = 0, left_out = 0;
    std::vector<swap::Kit> taken_off;       // clothes that come off
    Change change;
    std::vector<hash::Remembered> kept;     // the new kept list, once the job has changed the character
    std::string preview;                    // "Outfit for Lucia, 9 pieces. 7 should stay, 2 use a storage place."
    std::vector<std::string> lines;         // what is left out and why, and what else to know. A sentence each
};
// The code's clothes on, all other clothes off, everything else as it is. One saved outfit's worth of work: under a
// millisecond. Plan again in the tick that starts the job: a plan made earlier would undo what the player did since.
OutfitPlan plan_outfit(const Lists& lists, const State& now, const codes::Outfit& outfit, const OutfitOptions& options = {}) noexcept;
std::string why_sentence(Why why, int pieces, Who who) noexcept; // empty: no memory, or Why::None

// The name and the flag a code may keep in a saved outfit slot, SaveGarage's fit(). For later: Ace puts outfits on, it does
// not write them into a slot, and the outfit worn has neither.
struct Fitted { std::uint32_t label = 0, flag = 0; bool label_changed = false, flag_changed = false; };
inline constexpr std::uint32_t kPlainOutfit = 0xcbe62f7c;       // the game's "Outfit"
Fitted fit(const codes::Outfit& outfit, std::span<const std::uint32_t> labels_in_save, std::uint32_t slot_flag) noexcept;

// ---- what is worn, as a code ------------------------------------------------------------------------------------------
struct Export {
    bool done = false;
    std::string code;                       // for the clipboard
    std::string sentence;                   // what is in it, or why there is none
    int pieces = 0;
    std::vector<std::uint32_t> left_out;    // outfit: worn pieces that are no clothes, or that Ace does not know
};
// carried: the hat, glasses and headphones that are on the person and in no outfit. They belong into the code too
Export export_outfit(const Lists& lists, const State& now, hash::Earlier kept = {}, const KitList& carried = {}) noexcept;   // SG2, clothes only
Export export_body(const State& now) noexcept;                                                 // SGBODY1

// ---- body sliders -----------------------------------------------------------------------------------------------------
// The 35 sliders, their names and steps are codes::body_sliders(), the same for Lucia and Jason. Every slider number here
// is a place in that list. THE APP'S LIST (app/src/sliders.inc) HAS ANOTHER ORDER: go through the slider's id,
// codes::find_body_slider(id). The steps of a slider are the same in both, so a step number needs no change.
struct Sliders {
    bool known = false;                     // false: no look outfit could be read
    std::array<std::int8_t, codes::kBodySliders> step; // by codes' slider number: index into BodySlider::steps. Neutral: the 0.0 step, or -1 for the
                                                       // two sliders without one (Butt: shape, Belly: roundness)
    codes::BodyShape shape;                 // what really is in the list; kit 0 = neutral
    int unlisted = 0;                       // body kits on a slider that are none of its steps
    bool same_everywhere = true;            // every look outfit has the same sliders
    Sliders() noexcept { step.fill(-1); }
};
Sliders read_sliders(const State& now) noexcept;   // of the first look outfit, as SaveGarage shows them

struct BodyPlan {
    Can can = Can::No;
    std::string_view problem;
    Change change;                          // no kept list is needed: slider pieces are known by themselves
    KitList out, in;                        // pieces that go and come, each once
    std::string preview;                    // "Chest: volume to +1.0." or "Body with 12 sliders set."
    std::vector<std::string> lines;
};
inline constexpr int kNeutral = -1;
// one slider, by codes' number (not the app's, see above). step: index into BodySlider::steps, or kNeutral. The 0.0 step is neutral too: no piece at all
BodyPlan plan_slider(const Lists& lists, const State& now, std::size_t slider, int step) noexcept;
// exactly this body: a slider the code leaves out becomes neutral
BodyPlan plan_body(const Lists& lists, const State& now, const codes::BodyShape& body) noexcept;
inline BodyPlan plan_body_reset(const Lists& lists, const State& now) noexcept { return plan_body(lists, now, {}); }

} // namespace ace::share

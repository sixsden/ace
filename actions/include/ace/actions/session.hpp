// The menu's actions on Lucia and Jason: pieces, people, own look, piercings, undo, and the truth about saving.
// Draws nothing and knows no VISE: everything goes through live::Natives, so it runs against a pretend game too.
//
//   Session s(natives, table, &index, {.folder = folder, .build = "1.0.2.1", .log = log});
//   every script tick:         s.tick(now_ms);                          // also when the menu is closed. First of all
//   a button:                  Reply r = s.put_on(who, s.pick(who, item.id, version));
//   until it has ended:        r = s.reply();                           // Working, Asking, Done, Failed
//   r.how == How::Asking:      show r.text and two buttons, then s.answer(true or false)
//   about 4 times a second:    s.status()                               // with s.show(true) while the menu is open
//   menu closed:               s.show(false)                            // stops what has not written anything yet
//   plugin goes:               s.stop(), tick() until s.quiet(), then destroy it, all on the script tick.
//                              No script tick any more: s.end_disk() and leak it.
//
// One action at a time, and only on the character who is played. Script tick only, one thread. See actions/README.md.
#pragma once
#include "ace/actions/pieces.hpp"
#include "ace/hash/live.hpp"
#include "ace/live/live.hpp"
#include "items.hpp"
#include <span>

namespace ace::actions {

using swap::Kit; using swap::KitList; using swap::State; using swap::Who;

struct Options {
    std::filesystem::path folder;       // Ace's own folder. The history goes into <folder>/<files>-history
    std::string files = "ace";
    std::string build = "unknown";      // the game build
    bool hidden_people = false;         // off until a test in the real game has shown that it is safe. One switch in ace.ini
    bool disk_thread = true;            // false: files are written inside tick(), for tests
    std::function<void(const std::string&)> log;
};

enum class How : std::uint8_t { Done, Failed, Working, Asking };
struct Reply {
    How how = How::Failed;
    std::string text;                   // for the player. Failed: what is true now
    std::vector<std::string> lines;     // Done: what else to know, a sentence each. Asking: the names of the pieces
};

// ---- a change somebody else has planned (share/: outfit codes, sliders) ---------------------------------------------------
// From share::Change c: after = c.after, load = c.load, will_not_stay = c.will_not_stay. Session asks the player, loads and
// holds the pieces, keeps the files for Undo, and refuses child pieces, places 0, 1 and 22 and places something else needs.
struct Planned {
    bool ok = false;
    std::string problem;                // why not, for the player
    State after;                        // the whole character as it will be. `other_uses`, `carried` do not matter
    KitList load;                       // new pieces that have to be loaded first
    std::vector<std::uint32_t> will_not_stay;
    std::vector<hash::Remembered> kept; // the new kept list. Pieces of Ace's that stay on are kept without being named here
    std::vector<std::string> lines;     // shown with the reply
    KitList carry = {};                 // hats, glasses and headphones: on the person only. In `load` too, not in `after`
};
// Called on the script tick, once before the loading and once more in the tick that starts the job. Must change nothing.
using Planner = std::function<Planned(const State& now, hash::Earlier kept)>;

// ---- what the menu shows --------------------------------------------------------------------------------------------------
struct On {
    hash::Entry entry;                  // part, slot and "anyway" as it was put on
    std::uint32_t version = 0;          // the one it has now
    bool custom = false;
};
struct Look {
    bool known = false;                 // false: not read yet
    std::vector<On> on;                 // pieces Ace put on that are still on
    const swap::Person* person = nullptr; // whose face it is. nullptr: the own one, or one Ace can't name
    bool face_only = false;             // that person's face with other hair than theirs
    bool own_face = false;
    bool own_open = false;              // the own face is on, and own_look() still has something to do: the build is missing, or places can be given back
    bool sunburn = false;               // a layer of sunburn is on, own or of somebody else
    std::array<std::uint32_t, swap::kPlaces> places{}; // what is stored, 0 = empty
    int free_places = 0;                // places Ace may still use: never 0, 1 and 22
    std::string note;                   // not empty: show it. Ace can't say what it did in this save, or this character has to be
                                        // played for a moment so that Ace can put back what the load lost
    std::string offer;                  // not empty: a question with two buttons, then give_back(). Clothes that were on are not on after
                                        // the load, and still stored: only the player knows if that is right
};
// ---- everything a character has on, whoever put it there -------------------------------------------------------------------
enum class Area : std::uint8_t { Clothing, Face, Tattoos, Body, Unknown }; // Face: hair, brows, make-up and piercings too
enum class Keeps : std::uint8_t {       // what is known about it after a save and a load
    Yes, Place, Broken, No, NotKnown    // Place: from its storage place. Broken: from a place, but the game stored it without what it needs to show
};
struct Piece {
    Kit kit;
    Area area = Area::Unknown;
    enum class By : std::uint8_t { Other, Ace, Person, Own } by = By::Other; // Person: it belongs to the person whose face is on. Other: nobody Ace knows of
    Keeps keeps = Keeps::NotKnown;
    int place = -1;                     // where it is stored
    bool known = false;                 // false: Ace's lists don't know it. The name is its hash then
    bool shows = true;                  // false: in the outfit, but not on the character just now
    bool saved_outfit = false;          // a saved outfit holds it too: it comes back with that
    bool off = false;                   // remove() can take it off
    std::string why;                    // off is false: why not, and how to change it. Else empty
    bool again = false;                 // a hat, glasses or headphones: saved, but after a load it has to be put on again in the items menu (kAgain)
    bool gaps = false;                  // the stored copy lacks something small. With complete clothes on also hide masks and links
};
// Stored for this character, and in none of this one's outfits: the hats, glasses and headphones on the wheel mostly. Each piece once
struct Spare {
    Kit kit;
    int place = -1;
    bool wheel = false;                 // a hat, glasses or headphones
    bool off = false;                   // remove() can empty its place
    std::string why;                    // off is false: why not
};
struct Wearing {
    bool known = false;                 // false: can't be read right now
    bool screen = false;                // the person on screen was read too, not only the outfits
    unsigned change = 0;                // another number: something is different
    std::vector<Piece> pieces;          // by area, then as the game has them
    std::vector<Spare> spare;           // not on: by place
};
struct Status {
    bool ready = false;                 // something can be done with the character who is played
    std::string why_not;                // else: why, for the player
    std::optional<Who> playing;
    bool can_undo = false;              // for the character who is played
    std::string undo_what;              // "Biker jacket"
    std::string dont_save;              // not empty: show it large until it is empty again
    bool only_undo = false;             // and until then nothing starts but Undo. Not for damage that came with a save: another look is a way out
    std::string wait;                   // not empty: "Wait a moment before saving..."
    bool unsaved = false;               // something Ace did is on and no save of the game has been seen since
    int news = 0;                       // goes up when `news_text` is new: "Saved." and the like. It can come long after the action
    std::string news_text;
    Look look[2];                       // by swap::Who: Lucia, Jason
};
// Can this piece go on now? now is false: why. For everything on a page of cards, every frame (Session::can_go_on)
struct Can {
    bool now = false;
    bool on = false;                    // it is on already
    bool stays = true;                  // false: it needs a storage place and none is free, so a load would take it away
    std::string why;                    // for the player
    bool again = false;                 // a hat, glasses or headphones. It uses no storage place. Show kAgain with it
    std::uint32_t version = 0;          // the one that is on
};
constexpr std::string_view kAgain = "After loading, put it on again in the items menu."; // the game takes these off at every load, and keeps them there
inline constexpr const char* kMatchBody = "Match body to head";
inline constexpr const char* kSkinTone = "Skin tone"; // for Undo
// A look out of a code of another tool: only a list of pieces. What each one is for, and if Ace can put it on
struct CodePiece {
    enum class Part : std::uint8_t { Face, Hair, Body, Clothes } part = Part::Body;
    std::uint32_t kit = 0;
    std::string name;
    std::string why;                    // not empty: it can't go on, and why
    bool core = false;                  // the head, eyes, eye caps and teeth: only all together
    bool skin = false;                  // the upper and the lower body
    std::string_view label;             // hash::save_label
    bool place = false;                 // it needs a storage place, and has none yet
};
struct CodeLook {
    std::string problem;                // not empty: nothing of it can go on
    const swap::Person* person = nullptr; // whose head it is
    std::vector<CodePiece> pieces;
    int places = 0, free = 0;           // places all of it would need, and free now
};
struct Places { bool known = false; int more = 0, free = 0; std::string problem; }; // more: places it would use on top
// "Match body to head": the same body in the skin of the head. Only Ready has something to put on
struct SkinMatch {
    enum class Is : std::uint8_t { NotRead, Ready, Already, Unknown, NoVersion } is = Is::NotRead;
    std::vector<std::uint32_t> kits;    // Ready: the body pieces that take the place of the ones on now
    std::string says;                   // for the player. Ready: only when it doesn't fit exactly
    Places places;                      // only from body_match()
};
// The piece that colors the skin. normal: the one of the person whose look is on, or of the character's own look
struct SkinTone {
    bool known = false, normal_known = false;
    std::uint32_t on = 0, normal = 0;   // 0: none, as in Lucia's own look
};

class Session {
public:
    // table has to be ready(). index may be nullptr: then no piece has a name and none a known wearer. Both outlive the session
    Session(live::Natives& natives, const hash::Table& table, const items::Index* index, Options options);
    ~Session();                                         // on the script tick: lets go of everything it holds
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    void tick(std::int64_t now_ms);

    // ---- actions. Each returns at once: Working, or Failed with the reason. Then reply() until it is Done or Failed
    // A piece of the item list as it goes on. version: one of Item::states, 0 = the normal one
    Pick pick(Who who, std::uint32_t item, std::uint32_t version = 0) const;
    // A hash the player typed, as the hash page has checked it. version 0 or kBaseState = base
    Pick pick_hash(Who who, hash::Part part, std::uint32_t hash, std::uint32_t slot, std::uint32_t version, bool anyway) const;
    Reply put_on(Who who, const Pick& piece);
    Reply put_on(Who who, std::vector<Pick> pieces, bool bare = false); // 1 to 32 in one step, one per part or slot
    Reply take_off(Who who, std::uint32_t kit);         // a piece Ace put on. What was there before comes back
    Reply take_off(Who who, std::vector<std::uint32_t> kits); // empty: all of them
    // parts: swap::Parts, -1 = all this person has
    Reply become(Who who, const std::string& person_id, int parts = -1, bool keep_own_skin = false, bool no_sunburn = false); // no_sunburn: its layers go, also the ones on before
    // Only the skin of the body: it gets the tone of the head that is on, whatever body that is. Shape, sliders, clothes, tattoos and the rest stay
    Reply match_body(Who who);
    Reply become_and_match(Who who, const std::string& person_id, int parts, bool keep_own_skin = false, bool no_sunburn = false); // a face without the body, and then the skin. One step for Undo
    Reply skin_tone(Who who, std::uint32_t kit);        // a piece of the kind "Skin tones" in place of the one that is on. 0: the normal one
    Reply own_look(Who who);                            // takes every piece Ace put on off too
    Reply piercings_out(Who who);
    Reply change(Who who, Planner planner, std::string what); // what: "Outfit code", for Undo
    // The pieces of a look out of a code (code_look.cpp). One step for Undo, whatever is in it. The face, the hair and the body go on as those of a
    // person do, clothes that cover her or him take the place of all clothes (share/ plans that: `clothes`), and what is left goes on piece by piece
    CodeLook read_look(Who who, const std::vector<std::uint32_t>& pieces);
    Reply put_on_look(Who who, const std::vector<std::uint32_t>& pieces, const std::vector<std::uint32_t>& without, const std::function<Planner(const std::vector<std::uint32_t>&)>& clothes);
    // Any pieces that are on, whoever put them there. Where one was Ace's, what was there before comes back. Never the head, the
    // body, or underwear: where nothing else covers her or him, underwear goes on. Saved outfits are not touched
    Reply remove(Who who, std::vector<std::uint32_t> kits);
    Reply clothes_off(Who who);                         // everything of Area::Clothing that can go. Asks first
    Reply spare_off(Who who);                           // empties every place of Wearing::spare that can go. Asks first
    // Stored pieces the look before the last step had, and that are in no storage place now. Those Ace has made itself have to be made again
    // before undo(): nobody in the game wears them. Reads the places now: one may have been emptied a moment ago. Not every frame
    std::vector<std::uint32_t> undo_needs(Who who);
    // The last thing Ace did in this save, one step at a time. both: the last two in one go, when the last one was only made for this Undo
    // (maker/steps). After a "no" or a failure they are two steps again. What the player or the game changed since a step, also between the
    // two, is never taken back without a question that names it
    Reply undo(Who who, bool both = false);
    std::vector<std::uint32_t> wanted_back(Who who) const; // off after a load, and the question is open or Ace is still putting them back: nobody may empty their places
    Reply give_back(Who who, bool yes);                 // the answer to Look::offer. Done at once; the news say when they are on

    const Reply& reply() const { return reply_; }
    void answer(bool go_on);                            // after Asking
    void cancel();                                      // until the first write. Later it runs to its end
    bool busy() const { return stage_ != Stage::Idle; } // waiting for the save is not busy: the next action may come

    // ---- for the menu
    void show(bool menu_open);
    const Status& status();                             // reads one character at a time, at most four times a second
    const Status& notices();                            // the same without reading the outfits: for the closed menu. `look` is as it was
    const Wearing& wearing(Who who) const { return wearing_[static_cast<int>(who)]; } // as status() read it last
    const State* seen(Who who) const { return seen_ok_[static_cast<int>(who)] ? &seen_[static_cast<int>(who)] : nullptr; } // what status() read last
    Places places_needed(Who who, std::vector<Pick> pieces);
    Places places_needed(Who who, const std::string& person_id, int parts = -1, bool keep_own_skin = false, bool no_sunburn = false);
    Places places_with_skin(Who who, const std::string& person_id, int parts, bool keep_own_skin = false, bool no_sunburn = false);
    SkinTone tone(Who who) const;                       // from what status() has read last
    SkinMatch body_match(Who who);                      // for the button: what it would do now. From what status() has read last
    // The same answer as put_on(), without working the change out. What the lists say is worked out once for each piece
    Can can_go_on(Who who, std::uint32_t item);
    bool here(std::uint32_t kit) { return !table_.is_child(kit) && live_.loaded({kit}); } // the running game has it ready just now, whatever the lists say
    bool offered(const swap::Person& person) const;     // false: leave this person out of the list. become() refuses them too
    std::string name(Who who, std::uint32_t kit) const; // "Biker jacket", "hair colour", "0x12345678"

    // ---- for share/
    bool read(Who who, State& out) { return live_.read_state(who, out); } // now, everything. Not every frame
    std::vector<hash::Remembered> kept(Who who) const;  // the kept list of this save and character

    // Several actions for one click (maker/steps): called before the first one, and goes_on says if there is more to come. A save in between
    // is no look of the player's. Every single action calls it by itself
    void work_begins(Who who, std::function<bool()> goes_on = {});
    void others_done();                                 // goes_on is gone

    // Something else changes clothes too: Ace goes on looking, and writes nothing, no repair either. `why` is the answer to
    // every button. Empty: over. What has begun to write runs to its end
    void hold_still(std::string why);

    void stop();                                        // the plugin goes: cancels, starts nothing new, lets go of all it can
    bool quiet() const;                                 // nothing runs and nothing is held any more
    void end_disk();                                    // waits for the last file. No natives: may be called at any time

    live::Live& game() { return live_; }

private:
    enum class Stage : std::uint8_t { Idle, Prepare, Ask, Load, Job, After };
    struct Under;                                       // hash::Game on top of Live: people who wear a piece, and guards
    struct Loader;
    struct History;
    enum class Sort : std::uint8_t;
    struct Mine; struct Step; struct Candidate; struct Match; struct Op; struct Prepared;
    struct Here {                                       // where this character is in Ace's history
        int step = 0;                                   // 0: nothing of Ace's is on
        std::vector<Mine> mine;
        State base; bool has_base = false;              // the look without Ace's pieces
        bool undo = true;                               // false: more than one save could have brought this look
        std::string note;
        Here(); ~Here(); Here(const Here&); Here& operator=(const Here&);
    };
    struct SaveWatch { bool on = false, early = false; Who who = Who::Lucia; State want; int saves = 0; std::int64_t quiet = -1; };
    struct Loss { Who who; std::uint32_t kit; bool sure, had, ours; }; // sure: else nobody has tested it. had: it had a storage place. ours: or Ace put it on
    struct Danger { bool on = false, blocks = true, lost_rows = false, can_undo = false, checking = false; std::string text; Who who = Who::Lucia; int loads = 0; std::optional<State> bad;
                    bool unknown = false; std::int64_t since = 0;
                    std::vector<std::uint32_t> unseen; }; // the outfits have all of it, only the character does not show these: a save is whole then. // unknown: its file was damaged. It goes with the next save the player loads
    struct Arrival { bool on = false; std::int64_t start = 0, next = 0; bool gap = false; std::uint64_t print = 0; std::int64_t same_since = 0; }; // print: of both looks, and since when it is the same
    struct Repair { std::unique_ptr<swap::Keeper> keeper; std::optional<State> want; std::int64_t next = 0; std::size_t logged = 0;
                    std::vector<std::uint32_t> of;          // what it is about: everything that has to come back
                    std::vector<std::uint32_t> asked, fell; // asked: the player wants these back on, the load did not lose them. fell: clothes and the like that the load itself took off
                    std::vector<std::uint32_t> back;        // what the Keepers so far have found missing: the next one looks at the person for these
                    std::vector<std::uint32_t> placeless;   // the player wanted these too, but their place was empty by then
                    std::vector<std::uint32_t> gone;        // left out of the outfits: never stored and not loaded, and the game takes no outfit with one of these
                    std::vector<std::uint32_t> out;         // the load has put these own pieces into the look: they go out again
                    bool wrote = false, held_up = false; }; // one of them has written into the outfits. held_up: the character has not been free for too long
    struct Offer { State want; std::vector<std::uint32_t> kits; };
    std::optional<State> log_before_;       // the look when the running action began to work, for the log
    std::optional<KitList> log_body_;       // and what was on the person: a hat is in no outfit

    void say(const std::string& s) const { if (options_.log) options_.log(s); }
    Reply refuse(std::string why) const { return {How::Failed, std::move(why), {}}; }
    std::string why_not(Who who, bool undo) const;
    Reply begin(std::vector<Op> ops);
    void log_end();
    Reply put_head(Who who, const Pick& head);
    SkinMatch skin_match(const State& now) const;       // skin.cpp
    bool is_tone(std::uint32_t kit) const;     // tone.cpp
    SkinTone tone_of(const State& now, const swap::Person* person, bool own) const;
    struct FaceAndSkin { bool known = false, fits = false; SkinMatch match; Places places; }; // fits: the skin finds room after the face
    FaceAndSkin face_and_skin(const State& seen, const Op& face);
    static bool takes_skin(const swap::Person& person, int parts);
    std::vector<Pick> skin_picks(Who who, const SkinMatch& match) const;
    void finish(How how, std::string text, std::vector<std::string> lines = {});
    std::vector<std::uint32_t> reserved(const State& now) const;
    bool give_up_leftovers(State& s) const;
    std::vector<std::pair<std::uint32_t, Kit>> own_build(const State& now) const; // an outfit of the look, and the build that belongs into it
    static std::span<const std::uint32_t> seen_builds(Who who); // the builds the game gives this character
    bool of_a_look(Who who, std::uint32_t kit) const;
    std::vector<std::uint32_t> left_behind(const State& now, const State& then) const; // stored, and in no outfit of then: the own look gives these places back
    int room(const State& s) const;
    std::string with_names(Who who, std::string text) const;
    std::string no_place_now(Who who, const std::vector<std::uint32_t>& kits) const;
    std::string gone_now(Who who, const std::vector<std::uint32_t>& kits) const;
    Prepared plan(const Op& op, const State& now) const;
    void prepare(std::int64_t now);
    void ask(const std::vector<std::uint32_t>& lost, bool changed, const std::string& more = {});
    // wear.cpp
    items::Item item(std::uint32_t kit) const;
    Sort sort_of(Who who, std::uint32_t kit) const;
    Sort find_sort(Who who, std::uint32_t kit) const;
    static bool can_go(Sort sort);
    bool foreign_head(Who who, std::uint32_t kit) const;
    bool of_a_person(Who who, std::uint32_t kit) const;
    bool can_bring(Who who, std::uint32_t kit) const;   // Ace knows a way to have it loaded again
    std::string stays(Who who, std::uint32_t kit, bool mine) const; // why it can't be taken off. Empty: it can
    int covers(std::uint32_t kit, bool guess = false) const; // guess: a piece whose kind is only a guess counts too
    int may_go(Who who, std::uint32_t kit) const;     // what it covers, when nothing says that it is still there after a load
    bool is_covered(const State& want, const KitList* exact, const KitList& shown); // what the jobs ask before they write. Fills not_shown_
    bool cover_up(State& s, int bare) const;
    KitList cover_of(Who who, int bare) const;          // the underwear cover_up() puts on
    int bare(const State& before, const State& after, const std::vector<Mine>* mine) const;
    swap::Plan plan_look(const State& now, const Op& op, swap::Request& request, bool& covered, bool& under_later) const; // a person, or the own look
    std::vector<std::uint32_t> gone_later(const State& now, const State& want, const swap::Plan& plan) const;
    std::vector<std::uint32_t> pushed_out(const State& now, const State& want, const KitList& carry) const;
    int bare_later(const State& now, State want, const std::vector<std::uint32_t>& lost) const;
    bool no_way_to_cover(const State& now, const State& want, const std::vector<std::uint32_t>& lost) const;
    bool cover_what_is_left(const State& now, State& want, const std::vector<std::uint32_t>& lost) const;
    bool came_with_a_person(const State& now, std::uint32_t kit) const;
    std::vector<std::uint32_t> own_that_go(const State& now, const State& after, const std::vector<Mine>& mine) const; // what a new person takes off that the player had put on
    std::string two_of_a_kind(const State& before, const State& after, const Op& op) const; // empty: nobody gets a second head
    std::string plan_remove(const Op& op, const State& now, Prepared& p, State& want) const;
    Keeps keeps(const State& s, std::uint32_t kit) const;
    Keeps without_place(Who who, std::uint32_t kit) const;  // the same for a piece that is stored nowhere
    bool needs_no_place(Who who, std::uint32_t kit) const;
    bool on_other(Who who, std::uint32_t kit) const;    // the other character has it in a storage place
    bool is_spare(const State& s, int place) const;     // stored, and in none of this character's outfits
    std::string spare_stays(const State& s, const State& base, std::uint32_t kit) const; // why its place can't be emptied. base: under Ace's pieces
    State under_mine(const State& s) const;             // the look as it would be without Ace's pieces
    bool may_need(const State& s) const;                // one of the outfits can't be read, and was not empty before
    std::string why_on(const State& s, std::uint32_t kit, bool mine) const; // stays(), but underwear may go where something else covers
    bool only_worn(const State& s, std::uint32_t kit) const; // a hat, glasses or headphones: on the person, and in no outfit
    std::vector<std::uint32_t> only_freed(const Step& s) const; // what a step has stored no longer, when it did nothing else
    bool other_needs(Who who, std::uint32_t kit) const; // and this place of who's may be all that keeps it on the other one
    bool by_ace(Who who, std::uint32_t kit) const;
    void saw_places(const State& s);
    void saw_on(const State& s);
    std::vector<Loss> losses(const State& s) const;
    std::string not_saved(const std::vector<Loss>& lost, const std::vector<Loss>& weak, const State (&s)[2]) const; // s: Lucia, Jason
    std::uint32_t head_again(const State& now, const std::vector<Loss>& lost) const;
    void look_at_all(Who who);
    bool no_eyes(const State& s);
    bool no_eyes(const State& s, const KitList& body) const;
    void launch(std::int64_t now);
    void step_job(std::int64_t now);
    bool keep_step();                                   // everything Undo needs, on disk before the first write
    void job_written();
    void job_stopped(bool broken);
    void keep_offer(const Op& op, const State& was, const State& is);
    std::string why_blind(const State& s) const;
    void say_done(const Op& done, const State& s, const std::vector<std::uint32_t>& only_on);
    bool only_slipped(const State& was, const State& is); // fills slipped_
    bool only_own_back(const State& was, const State& is, std::vector<std::uint32_t>* which = nullptr) const; // the game has put the character's own brows or lashes back into the look, and nothing else is different
    void let_go_of_unused();
    void to_step_before(Who who, int step);
    void step_save(std::int64_t now);
    void step_load(std::int64_t now);
    void arrive(const State (&now)[2], std::int64_t at);
    Match match(const State& now, const State& other, bool waited) const;
    static std::vector<Mine> in_order(std::vector<Mine> l);
    void step_repair(std::int64_t now);
    bool load_took_them(Who who, const State& now, const State& want, const std::vector<std::uint32_t>& off, bool core) const; // off: not a choice of the player
    std::string still_off(Who who, const std::vector<std::uint32_t>& kits, bool not_complete) const; // calm: nothing is damaged
    bool aim_again(Who who, const State& now);          // the look is another one than the repair was planned for. false: nothing of it is missing now
    bool repair_goes_on(const Op& op);                  // after an action while a repair goes on trying. false: it is over
    void with_missing(State& s, KitList* body, const Repair& r) const; // s as it is when the repair is done
    bool same_spot(Who who, std::uint32_t a, std::uint32_t b) const; // only one of the two can be on: two haircuts, two pairs of eyes
    bool out_of_place() const;                          // a repair has pieces out of their storage places right now
    bool by_hand(Who who, std::uint32_t kit) const;     // clothes and the like: the player can take them off in the game
    bool no_damage(Who who, std::uint32_t kit) const;   // without it the look is whole: clothes, tattoos, make-up, lashes. Not the head, eyes, hair, body, or what nobody knows
    void alarm(std::string text, Who who, bool lost_rows);
    void judge(const State& now);
    bool half(const Step& step, const State& now) const;
    void good_save();
    // remember.cpp: what is known of a save
    void see_save(std::int64_t now);
    void step_work();
    bool open_look(const State& s, std::vector<std::pair<std::uint32_t, Kit>>* waiting, bool* asked = nullptr) const;
    void remember(const State& look, const State& other, bool said = false);
    void news(std::string text);
    std::vector<Mine> mine_on(const Here& here, const State& now) const;
    State without(const State& now, const std::vector<Mine>& mine, const State* base) const;
    const swap::Person* person_of(Who who, const State& s, bool& own) const;
    void fill(Look& look, Who who, const State& s) const;
    std::vector<std::uint32_t> not_whole(const State& s, bool& unsure);
    bool surely_lost(Who who, std::uint32_t kit) const;  // without a place. False: nobody has tested it
    bool finger_polish(std::uint32_t kit) const; // from the salon. One stayed after a restart without a storage place
    std::string names(Who who, const std::vector<std::uint32_t>& kits, std::size_t most = 4) const;
    hash::Layer layer_in_game(std::uint32_t kit) const; // only when it is loaded
    void ask_game(Who who, Pick& pick) const;

    Options options_;
    const hash::Table& table_;
    const items::Index* index_;
    std::map<std::uint32_t, std::vector<const swap::Person*>> heads_[2];
    mutable live::Live live_;                           // asking whether a piece is loaded changes nothing
    mutable live::StoredPieces reader_;                 // only to read what the game says about a piece
    std::unique_ptr<Under> under_;
    std::unique_ptr<History> history_;
    std::unique_ptr<Loader> loader_;
    swap::Job swap_;
    hash::Job hash_;

    std::int64_t now_ = 0;
    Stage stage_ = Stage::Idle;
    Reply reply_;
    std::vector<Op> ops_;                               // what is left to do. The first one is running
    std::unique_ptr<Prepared> prepared_;
    std::vector<std::uint32_t> agreed_;
    bool agreed_change_ = false, agreed_more_ = false, by_hash_ = false, stop_job_ = false, stopping_ = false, all_gone_ = false, open_ = true, cancel_ = false, started_late_ = false, again_ = false, first_load_ = true;
    swap::Job::Phase phase_ = swap::Job::Phase::Idle;
    std::size_t logged_ = 0;
    struct Slip { std::uint32_t outfit, kit; };
    std::vector<Slip> slipped_;                         // the game took these out of one copy of the look while Ace worked. Not empty: this is the one quiet new try
    int own_back_ = 0;                                  // so often that was seen in this action: two quiet new tries, no more. The second one leaves them in
    std::vector<std::uint32_t> came_back_;              // those own brows and lashes. A save with two of a kind keeps the own ones on the next load, so they go out again
    std::optional<State> wrote_last_;                   // what the last job of this action has written: between two jobs the game can put them back too
    bool without_came_back(State& want) const;          // takes them out of the look, where it has others of the kind
    std::vector<std::uint32_t> not_shown_;              // clothes that should have covered, and were not on the person when this action tried them on
    std::vector<std::uint32_t> doubtful_;               // clothes that cover, and nobody was found who keeps them loaded: underwear goes on with them
    std::size_t told_not_shown_ = 0;                    // so many of them had a new try already
    int planned_again_ = 0;                             // the game took a place while Ace worked: so many new plans
    int step_ = 0, ticket_ = 0, merge_ = 0, action_loads_ = 0;
    bool no_disk_ = false;
    std::string hold_;
    std::int64_t disk_since_ = -1;
    std::chrono::steady_clock::time_point disk_clock_{};
    Who who_ = Who::Lucia; // of the action that runs, or ran last
    std::vector<std::string> notes_;
    Here here_[2];
    std::unique_ptr<Step> top_;                         // the last step as it was, while Undo goes back further in one go
    SaveWatch save_;
    std::set<std::uint32_t> had_place_[2];              // stored at some time since the game started, or taken off by a load: without a place they are not safe
    std::set<std::uint32_t> on_since_[2];               // in an outfit at the last load, or before an action since
    std::vector<std::uint32_t> needs_none_[2];          // came through the first load since the game started without a place
    std::set<std::uint32_t> lent_[2];                   // the same, but the other character had it stored: that can be what kept it
    std::vector<std::uint32_t> told_[2];                // what the player knows about pieces that won't stay
    Danger danger_;
    int undo_tried_ = 0;                    // the step whose Undo could not load a stored piece. The second time it goes on without
    Arrival arrival_;
    Repair repair_[2];
    std::optional<Offer> offer_[2];
    int loads_ = 0, last_saves_ = -1;
    struct Work { bool on = false; Who who = Who::Lucia; bool read = false; State before; std::vector<int> marks; }; // one click, from its first action to its last. marks: the saves in the middle of it
    Work work_;
    std::function<bool()> others_work_;
    State picture_[2];                                  // what the last save held, until the game has counted it
    std::int64_t picture_at_ = -1, missed_since_ = -1;
    bool was_saving_ = false, noted_ = false;
    bool release_due_ = false;
    Status status_;
    State seen_[2]; bool seen_ok_[2]{}; std::int64_t unread_since_[2]{}; // 0: the last reading worked
    std::int64_t read_at_ = -1'000'000; int read_who_ = 0;
    Wearing wearing_[2];
    std::int64_t blind_since_ = -1;                     // -2: has been said
    KitList body_; std::optional<Who> body_who_;        // on screen, as it was read last
    std::uint64_t wearing_print_[2]{};
    struct Kept { std::uint32_t kit = 0, state = 0; swap::Stored is = swap::Stored::Unknown; std::int64_t at = 0; };
    std::array<Kept, swap::kPlaces> kept_well_[2]{};    // the stored copies, looked at a few at a time
    mutable std::map<std::pair<Who, std::uint32_t>, bool> of_a_person_;
    mutable std::map<std::pair<Who, std::uint32_t>, Sort> sort_of_;
    struct Known { bool made = false, loads = false, need = false, must = false, again = false; std::string problem, says; Pick pick; std::int64_t asked = -10'000; bool is_here = false; };
    std::map<std::uint32_t, Known> can_[2];
    std::int64_t free_at_[2]{-1, -1}; int free_[2]{};   // places a new piece could have, for can_go_on
    std::vector<std::uint32_t> held_for_undo_;          // just taken off: they stay loaded, so that Undo can bring them back
};

} // namespace ace::actions

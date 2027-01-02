// What the menu needs from the rest of Ace. The menu knows nothing about hashes, natives or files: it talks to one
// Catalog and one Actions object, made by the two connect_ functions at the end.
//
// The real ones are src/connect_lists.cpp and src/connect_actions.cpp. src/connect_none.cpp is a build that can only look.
// A feature that is not connected is refused by the engine before it reaches Actions.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct vise_host_api_v1;

namespace ace {

class PatternDesk;   // pattern_desk.hpp: the page Patterns
struct PatternOrder;

enum class Who : std::uint8_t { jason, lucia };
enum class Page : std::uint8_t { clothing, hair, tattoos, body, nails, other, people, wearing, patterns, cars }; // the first six are the tabs of catalog/
// The one switch for cars: true brings back the tab "Cars" and the button "Copy car code". The code for car codes is ready in codes/, the page is not built
inline constexpr bool kCarsReady = false;
inline constexpr std::size_t kAllPages = static_cast<std::size_t>(Page::cars) + 1;
inline constexpr std::size_t kPages = kCarsReady ? kAllPages : kAllPages - 1; // the pages that have a tab. Cars has to stay the last one
inline constexpr std::size_t kPiecePages = 6;
// The tabs from left to right. The order of Page stays the one of catalog/
inline constexpr Page kTabOrder[] = {Page::clothing, Page::patterns, Page::hair, Page::tattoos, Page::nails, Page::body, Page::other, Page::people, Page::wearing, Page::cars};
static_assert(std::size(kTabOrder) == kAllPages);
constexpr bool has_pieces(Page p) { return p <= Page::other; }
inline constexpr std::size_t kPlaces = 23;  // storage places of one character
inline constexpr std::size_t kSliders = 35; // body sliders, in the order of src/sliders.inc

// A label is a promise to the player: give the one that a test in the game has shown, not a guess.
// should: pieces like it stayed in every check, but nobody tested this one.
// again: a hat, glasses or headphones. The save has it, but the game takes it off at every load: the player puts it on again in the items menu
// no_way: Ace can't put it on, so it promises nothing about saving. What the save does with one that is on already stands in the text
enum class Saves : std::uint8_t { itself, should, uses_place, untested, cannot, again, no_way };

// The catalog's own number for an item or a person, never 0. Actions gets the same number. src/lists.hpp turns it back
// into the character and the piece or the person.
using ItemId = std::uint64_t;

struct Choice {                  // one of several: a version of a piece, or a clothing slot
    std::uint32_t id = 0;
    std::string name;            // may be empty: the menu then shows only "2 of 5"
};
struct SwapChoice {
    bool face = true, hair = true, body = true, clothes = true;
    bool keep_own_skin = false;
    bool match_body = false;     // the body gets the skin of the new head. Only without `body`, which brings a skin of its own
    bool no_sunburn = false;     // the layers of sunburn go, theirs and those on before
    bool any() const { return face || hair || body || clothes; }
    bool operator==(const SwapChoice&) const = default;
};

enum class ByHash : std::uint8_t { custom, search, no }; // who takes a hash: the page Custom hash; only the search, for eyes, teeth and body shapes; neither
struct Item {
    ItemId id = 0;
    std::string name;            // UTF-8. No two in one list are the same
    std::string shape;           // which letter picture: see kShapes in src/pictures.cpp. Unknown names show a shirt
    Saves saves = Saves::untested;
    std::string note;            // replaces the label's standard sentence when not empty
    bool offers_redraw = false;  // people: show "Redraw hair and body" while this look is on (the Vicki look)
    std::vector<Choice> versions{}; // the first is the normal one. With more than one the menu shows Back and Next
    SwapChoice has{.keep_own_skin = true}; // people: the ticks that do something with this look
    std::string note_placed{};   // instead of note once the piece has its storage place: what was seen of it, or what can go wrong all the same. Empty: nothing more is known
    std::string note_shirt{};    // added to the note while Status::complete_clothes is off or the stored copy has gaps. Empty: nothing like that is known
    std::string note_here{};     // instead of note when the running game has it ready. Empty: the same
    std::optional<Saves> saves_here{}; // and instead of the label no_way, also when it is on already
    std::string why{};           // it can't go on as far as the lists know, and why. Empty: it can. The running game knows better: CanGo
    std::string worn_by{};       // "Worn by Vicki and 2 others"
    std::string guess{};         // "Probably shoes": what it is, is only a guess. Or "Shoes", when the name doesn't say it
    std::string asks{};          // not empty: only the running game knows where it goes
    std::string colour{};        // "Red". Empty: not known
    std::uint32_t rgb = 0;       // for the dot beside it. kManyColours: more than one
    std::string mark{};          // "3" of "Red 3": stands in its dot, where one card has several reds
    std::uint32_t hash = 0;      // the game's own number for it, to share: "Copy hash". Of a person the head's. 0: none, or no single one
    ByHash by_hash = ByHash::custom;
    std::string version{};       // Wearing only: it is on in a version that the hash alone does not bring: "version 2 of 3"
};
inline constexpr std::uint32_t kManyColours = ~0u;
inline std::string about(const Item& item) // the second line of a card: "Shoes, red, worn by Vicki"
{
    std::string out;
    for (const std::string* part : {&item.guess, &item.colour, &item.worn_by, &item.asks})
        if (!part->empty())
            out += out.empty() ? *part : ", " + std::string(1, static_cast<char>((*part)[0] | 32)) + part->substr(1);
    return out;
}

struct Kind {
    std::string name;            // short, as on the filter row: "Jackets"
    std::uint32_t count = 0;     // only for Found::tabs
};
struct Colour {                  // to filter by
    int number = 0;              // for Only::colour
    std::string name;
    std::uint32_t rgb = 0, count = 0; // count: how many cards there are with it
};
struct Only {                    // the filters
    int colour = 0;              // 0: all
    bool can_go = false;         // only what Ace can put on by itself
    bool saved = false;          // only what was seen staying in a save
    bool pattern = false;        // only what the page Patterns can change. That page asks for it, no button does
    bool any() const { return colour || can_go || saved; }
    bool operator==(const Only&) const = default;
};

struct Query {
    Page page = Page::clothing;
    Who who = Who::jason;
    int kind = -1;               // index into kinds(), -1 for all
    std::string words;           // as typed; every word has to be found. An id typed as hex works too. On a page with pieces and without a kind
                                 // the words are looked for on all five of them
    int tab = -1;                // then only this one
    Only only{};
    bool operator==(const Query&) const = default;
};

struct Found {
    std::vector<ItemId> items;   // in the order to show. Of pieces with one shape only one is here: Catalog::family has the others
    std::size_t pieces = 0;      // with all the others
    std::uint32_t on_other = 0;  // how many the same words would find on the other character
    std::size_t last_from = ~std::size_t{0}; // from here on Item::why always says why it can't go on
    bool closest = false;        // nothing has every word: these have the last ones
    std::uint32_t people = 0;    // pieces only: how many people have a name with these words
    std::vector<Kind> tabs;      // words on all pages: how many on each of the five
    std::vector<Colour> colours; // what there is to pick from, with the other filters as they are
    std::array<std::size_t, 4> without{}; // nothing found: how many there would be without the colour, can_go, saved, and the kind or tab
};

// ---- custom hashes: any one piece, typed as a hash. The rules are those of hash/ ----
enum class HashPart : std::uint8_t { face, hair, hair_colour, brows, beard, make_up, skin, tattoo, clothing, none };

struct HashPick {                // a hash as it goes on
    std::uint32_t hash = 0;
    HashPart part = HashPart::none;
    std::uint32_t slot = 0;      // clothing only. 0: no slot, beside the clothes
    std::uint32_t version = 0;   // Choice::id, 0 when it has none
    bool anyway = false;         // unknown hash: the player ticked "anyway"
    bool operator==(const HashPick&) const = default;
};
struct HashQuestion {
    Who who = Who::jason;
    std::string typed;
    HashPart part = HashPart::none;
    std::uint32_t slot = 0;
    bool choose = true;          // Ace picks part and slot where it knows them; part and slot above are only a wish, and only what the player has picked himself
    bool operator==(const HashQuestion&) const = default;
};
struct HashAnswer {
    HashQuestion of;
    std::uint32_t hash = 0;      // 0: that was no hash
    bool good = false;           // it can go on
    bool needs_anyway = false;   // it can go on after the player ticked "anyway" and picked a part
    bool listed = false;         // good because Ace's own list says so: the menu asks for it as "anyway", for which nobody has to tick anything
    std::string name, shape;     // as in Item
    std::string says;            // what Ace knows about it, a few plain sentences
    Saves saves = Saves::untested;
    std::string note;            // as in Item
    std::string note_placed{};   // as in Item
    HashPart part = HashPart::none;
    std::uint32_t slot = 0;
    bool slot_fixed = false;     // the game decides the slot of this piece
    std::vector<Choice> versions{}; // as in Item: the first is the one the hash alone starts with
    std::size_t version = 0;     // the one to start with: a pasted line can name one
};
struct HashPage {
    bool connected = false;      // hashes can be checked
    std::string problem;         // why not, for the player
    std::vector<Choice> slots;   // the first is "no slot"
};

// Called from Ace's loader thread only, one call at a time. May take a while: the menu keeps drawing.
class Catalog {
public:
    virtual ~Catalog() = default;
    virtual bool connected(Page page) const = 0;
    virtual std::vector<Kind> kinds(Page page, Who who) = 0;
    virtual Found search(const Query& query) = 0;
    virtual std::optional<Item> item(ItemId id) = 0;
    virtual std::vector<ItemId> family(const Query&, ItemId) { return {}; } // the pieces with the same shape that the filters let through, this one too. Empty: it is alone
    virtual std::string problem(Page) const { return {}; } // not empty: the list can't be shown, and why
    virtual HashPage hash_page() { return {}; }
    virtual HashAnswer check_hash(const HashQuestion& question) { return {.of = question}; } // changes nothing
    virtual std::vector<Item> skin_tones(Who) { return {}; } // the 44 of the mode Colors, lightest first, with their color in rgb. One for the other body is here too, with why
    virtual Saves sliders_label() const { return Saves::untested; }
};

enum class Feature : std::uint8_t { put_on, swap, sliders, undo, import_code, export_outfit, export_car, export_body, places, hashes, wearing };
inline constexpr std::size_t kFeatures = 11;
enum class CodeKind : std::uint8_t { outfit, car, body };

// A look out of an NPC code, for the player to choose from
struct CodePart {                               // one line with a tick: a piece, or some that only go on together
    int group = 0;                              // 0 face, 1 hair, 2 body, 3 clothes
    std::string name;
    std::vector<std::uint32_t> pieces;
    Saves saves = Saves::untested;
    int places = 0;                             // storage places it needs
    std::string why;                            // not empty: it can't go on
};
struct CodeNpc {
    std::string name;                           // "JOH Hostess (look 4)", or "NPC code 22"
    std::string problem;                        // not empty: nothing of it can go on
    std::vector<CodePart> parts;
    int free = 0;                               // storage places
};
struct CodeChoice { int which = 0; std::vector<std::uint32_t> without; }; // which of the codes, and the pieces the player does not want

struct Reply {
    enum class How : std::uint8_t {
        done,          // it happened and was read back
        failed,        // it did not happen; the text says what is true now
        working,       // more ticks are needed: go_on() is called every tick until something else comes back
        asking,        // the player has to say yes or no: text and lines are shown with two buttons, then answer() is called.
                       // go_on() goes on being called and returns the same until then
        not_connected, // used by the engine
    };
    How how = How::failed;
    std::string text; // one plain sentence for the player, about 80 characters
    std::string code; // export only: goes to the clipboard, then the text is shown
    std::vector<std::string> lines; // what else to know, a sentence each
    std::string tick; // check_code only: a box the player may tick before the code goes on
    std::vector<CodeNpc> npcs{}; // check_code only: NPC codes, each with its pieces
};

struct CanGo {                                  // what the running game says about one piece
    ItemId item = 0;                            // 0: nothing is known
    bool now = false, on = false;
    std::string why;                            // neither: why not
    std::uint32_t version = 0;                  // on: which one, Choice::id
};
struct Worn {
    ItemId item = 0;
    std::uint32_t version = 0;                  // Choice::id
};
struct HashOn {
    HashPick pick;
    std::string name;                           // with its version: "Body piercings, both nipples"
};
// One thing the character has on, whoever put it there: a piece, or a body slider that is not at its normal step
enum class WearGroup : std::uint8_t { clothing, face, tattoos, body, unknown };
inline constexpr std::size_t kWearGroups = 5;
struct WornPiece {
    Item item;                                  // as a card. id: of this list only. note: who put it on, and what else to know
    std::uint32_t hash = 0;                     // 0 for a slider
    std::uint32_t made_from = 0;                // Ace made it from this piece of the game, with another pattern or color
    int slider = -1;
    WearGroup group = WearGroup::unknown;
    std::string label;                          // beside the dot: "Saves, has its place"
    bool by_ace = false;
    bool shows = true;                          // false: in the outfit, but not on the screen just now
    std::uint32_t version = 0;                  // Choice::id
    bool off = false;                           // it can be taken off
    std::string why;                            // it can't: why not, and how to change it
    bool gaps = false;                          // its stored copy lacks something small
};
// Stored, and in no outfit: a hat on the wheel. It is not on, so it is in none of the groups
struct SparePiece {
    WornPiece piece;                            // off: its place can be freed
    bool wheel = false;                         // a hat, glasses or headphones
};
struct Wearing {
    bool screen = false;                        // the character on screen was read too, not only the outfits
    std::vector<WornPiece> pieces;              // in the order to show
    std::vector<SparePiece> spare;              // by place
};
struct MatchBody {               // the button "Match body to head"
    bool known = false;                         // false: not read
    bool matches = false;                       // the body has the skin of the head already
    int places = 0;                             // how many more storage places it would use
    std::string says;                           // for the player: why not, or what will not be exact
};
struct Colours {                 // for the mode Colors of the page Body
    bool known = false;                         // the outfits were read. False: nothing here counts
    std::uint32_t tone = 0;                     // the skin tone that is on, also one that is not on the page. 0: none
    std::uint32_t normal_tone = 0;              // of the person whose look is on, or of the character. 0: none, if normal_known
    bool normal_known = false;
    bool eyes_known = false, normal_eyes = true; // normal: the pair that belongs to the face
    std::uint64_t iris = 0;                     // the picture in the eyes. 0: none of the page
    int eye_places = 0;                         // how many more storage places another color would use
    std::string why_eyes;                       // not empty: the eyes can't get another color, and why
};
struct Look {
    bool known = false;                         // false: the menu shows "not read yet" instead of numbers
    std::vector<Worn> worn;                     // items to mark "On"
    std::vector<HashOn> hashes;                 // custom hashes that are on, up to 32
    std::optional<ItemId> person;               // whose look is on; empty means the character's own
    std::string person_name;
    bool face_only = false;                     // of that person: the hair is not theirs
    bool sunburn = false;                       // a layer of sunburn is on
    bool own_face = true;                       // no person: is the face the character's own, or one Ace can't name?
    bool own_open = false;                      // the own face is on, but "Put back the own look" still has something to do
    std::array<bool, kPlaces> places{};         // which storage places are in use
    int free_places = -1;                       // how many Ace may still use, -1: every empty one
    std::vector<ItemId> stored;                 // pieces that have a storage place already. Not the hat, glasses and headphones: the game fills those places itself
    std::vector<std::uint32_t> stored_hashes;   // the same, as hashes
    std::string note;                           // not empty: something about this character the player should know
    std::string offer;                          // not empty: a yes or no question that can wait. The answer goes to give_back()
    std::shared_ptr<const Wearing> wearing;     // everything that is on. Null: can't be read right now. A new one when it has changed
    MatchBody match_body;                       // only of the character who is played
    Colours colours;                            // the same
    std::array<std::int8_t, kSliders> sliders;  // step of each slider, -1 when not known
    Look() { sliders.fill(-1); }
};

struct Status {
    bool ready = false;                         // a save is loaded and a character is being played
    std::string why_not;                        // not empty: nothing can be changed just now, and why
    bool blocked = false;                       // why_not is there to stay: another plugin changes clothes too
    std::optional<Who> playing;
    bool can_undo = false;
    std::string undo_what;                      // "Biker jacket", may be empty
    std::string dont_save;                      // not empty: shown large and red, also while the menu is closed
    bool only_undo = false;                     // while it is, nothing but Undo can start
    std::string wait;                           // not empty: wait before saving, and why. Shown on the closed menu too
    bool unsaved = false;                       // something is on that no save of the game has yet
    int news = 0;                               // goes up when news_text is new: "Saved." comes long after the button
    std::string news_text;
    std::array<Look, 2> look;                   // by Who
    bool complete_clothes = false;              // the setting is on and works
};

// The live picture beside the menu. The menu says every frame what it would like, and gets back what to draw over the free part
struct FilmWish {
    ItemId item = 0;                 // the piece to look at, 0: the whole body
    bool face = false;               // no piece, but the face: eyes
    int page = 0;                    // another number = another page: what was turned and zoomed by hand ends
    bool stay = false;               // nothing new to look at: the camera stays where it is
    bool working = false;            // an action is running. The engine fills this in
    float turn = 0, tilt = 0, zoom = 0; // by mouse since the last frame: degrees, degrees, notches
    float free_from = .7125f, aspect = 16.f / 9; // where the free part begins, 0 to 1; width / height of the screen
};
struct Film {
    bool on = false;                 // the character is in the picture: turning and zooming do something
    float dark = 0;                  // over the free part, 0 to 1
    const char* line = "";           // lives for ever
    std::uint64_t at = 0;            // GetTickCount64. Older than 0.5 s: draw nothing of it
};

// Called from the script tick only: the one place where natives are allowed. Keep every call under a millisecond and
// return `working` for anything that has to wait. Ace sends one action at a time.
class Actions {
public:
    virtual ~Actions() = default;
    virtual bool connected(Feature feature) const = 0;
    virtual void tick(double, bool) {}          // every script tick, first of all, with the menu open or closed (the bool)
    virtual void read(Status& status) = 0;      // about 4 times a second while the menu is open, and after each action
    virtual void read_closed(Status&) {}        // about 4 times a second while it is closed: all but `look`. Has to be cheap

    // How many MORE storage places this would use, with what is stored now. -1 when that is not known.
    // The menu shows it before the player presses the button. It blocks nothing: with too few the action itself asks or refuses,
    // because a stored piece that no outfit uses may make room.
    virtual int places_needed(Who who, ItemId item, const SwapChoice& choice) = 0;
    virtual int places_needed(Who who, const HashPick& pick) = 0;

    virtual CanGo can_go(Who, ItemId) { return {}; } // for every card on the screen, about 4 times a second

    virtual Reply put_on(Who who, ItemId item, std::uint32_t version) = 0; // version: Choice::id, 0 when it has none
    virtual Reply take_off(Who who, ItemId item) = 0;
    virtual Reply swap(Who who, ItemId person, const SwapChoice& choice) = 0;
    virtual Reply put_on_hash(Who who, const HashPick& pick) = 0; // takes the place of what is on the same part or slot
    virtual Reply take_off_hash(Who who, std::uint32_t hash) = 0;
    virtual Reply take_off_any(Who who, std::uint32_t hash) = 0; // a WornPiece, whoever put it on
    virtual Reply clothes_off(Who who) = 0;     // all clothes that can go. Asks first
    virtual Reply spare_off(Who who) = 0;       // every place of Wearing::spare that can be freed. Asks first
    virtual Reply own_look(Who who) = 0;        // takes custom hashes off too
    virtual Reply piercings_out(Who who) = 0;
    virtual Reply redraw(Who who) = 0;
    virtual Reply match_body(Who) { return {}; } // only the skin of the body: it gets the tone of the head that is on
    virtual Reply skin_tone(Who, std::uint32_t) { return {}; } // the piece, 0: the normal one
    virtual Reply eye_colour(Who, std::uint64_t) { return {}; } // the picture of the iris, 0: the pair that belongs to the face
    virtual Reply set_slider(Who who, int slider, int step) = 0;
    virtual Reply undo() = 0;
    virtual Reply give_back(Who, bool) { return {}; } // the answer to Look::offer: yes puts the clothes back on

    virtual Reply check_code(Who who, std::string_view pasted) = 0;  // says what the code holds; changes nothing
    virtual Reply import_code(Who who, std::string_view pasted, bool ticked, const CodeChoice& choice) = 0; // after check_code said done for the same text
    virtual Reply export_code(Who who, CodeKind kind) = 0;

    virtual PatternDesk* patterns() { return nullptr; } // for the page Patterns. The same one from the start to the end; null: not connected
    virtual Reply pattern(Who, const PatternOrder&) { return {}; }

    virtual Reply go_on(double seconds) = 0;
    virtual void answer(bool) {}                // to `asking`. go_on() comes right after it

    // The live picture. All on the script tick; the last three are for a crash, in this order
    virtual Film film(const FilmWish&, bool) { return {}; } // every tick after tick(). The bool: the menu is open and has the controls
    virtual void film_end_of_tick() {}          // the very last thing in every tick
    virtual void film_give_back() noexcept {}
    virtual bool film_owes() const noexcept { return false; }
    virtual void film_settle() noexcept {}
};
// From ace.ini and the plugin, for connect_actions
struct ActionOptions {
    bool preview = true;                        // the live picture beside the menu
    bool hidden_people = false;                 // off: a face no listed outfit brings is not loaded
    bool complete_clothes = false;              // on: clothes are stored with all lists of their templates (maker/whole.hpp), new looks too
    std::filesystem::path files;                // the one folder Ace writes its own files into
    std::function<void(const std::string&)> log; // any thread
};

// Each of these is linked into a plugin exactly once. `folder` is where ace.asi is.
std::unique_ptr<Catalog> connect_catalog(const std::filesystem::path& folder);
std::unique_ptr<Actions> connect_actions(const vise_host_api_v1* host, const std::filesystem::path& folder, const ActionOptions& options);
extern const bool kDemo; // true shows "DEMO" in the menu

} // namespace ace

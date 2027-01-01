// A pretend game for the pattern maker. The pieces, the list of loaded pieces with its id table and its counts of users, the
// storage places, the lock and the pattern table are in real memory with the real layout, so the plugin's own guarded reads and
// writes work on it. Storing, the add step, emptying, saving and loading behave the way the program file says (engine.hpp,
// what was read there). It proves Ace's own logic, not the game. What Ace must never do is written into `mistakes`.
#pragma once
#include "ace/live/live.hpp"
#include "ace/maker/engine.hpp"
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <set>

namespace pretend {
using namespace ace::swap;
using ace::live::Call; using ace::live::Handle;
using ace::maker::Added; using ace::maker::Addresses;
namespace n = ace::live::n;

struct Tag { uint32_t key = 0; std::vector<uint32_t> values; bool operator==(const Tag&) const = default; };
// an extra file: 1 one value, 2 a list, 3 a kind Ace doesn't know. The objects are exactly as big as in the game: whoever reads more is refused
struct Extra { uint32_t key = 0; uint8_t kind = 0, byte = 0; std::vector<uint64_t> values; bool operator==(const Extra&) const = default; };
struct Mask { uint32_t key = 0; std::array<uint32_t, 8> data{}; bool operator==(const Mask&) const = default; }; // a hide mask (35ff19d7), 0x24 bytes
// the first byte of a small list: the game looks things up by halves in it. A list has to keep it wherever it goes
enum Marks : uint8_t { kExtrasSorted = 1, kMasksSorted = 2, kTagsSorted = 4 };
constexpr uint64_t kOneValue = 0x14655B780, kAList = 0x14655B820, kOdd = 0x14655B7C0;
struct Ver { uint32_t id = 0, color = 0; uint64_t shape = 0, tex_a = 0, tex_b = 0, material = 0; uint32_t layer = 0; std::vector<uint32_t> links; uint32_t own = 0; std::vector<Tag> tags; std::vector<Extra> extras{}; std::vector<Mask> masks{}; uint8_t marks = 0; bool operator==(const Ver&) const = default; };
struct Def { uint32_t id = 0, link = 0, category = 0, palette = 0, pattern = 0; std::array<uint8_t, 4> tints{}; std::vector<Tag> tags; std::vector<Ver> vers; bool operator==(const Def&) const = default; };

class Memory { // blocks that can be read; everything else is refused
public:
    uint64_t take(std::size_t bytes);
    void give(uint64_t at) { if (at) blocks_.erase(at); }
    bool has(uint64_t at, std::size_t bytes) const;
    template <class T> static T get(uint64_t at) { T v; std::memcpy(&v, reinterpret_cast<const void*>(static_cast<uintptr_t>(at)), sizeof v); return v; }
    template <class T> static void put(uint64_t at, T v) { std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(at)), &v, sizeof v); }
    void write(uint64_t at, const Def& d);   // into 0x58 bytes that exist; its lists get memory of their own
    Def read(uint64_t at) const;
    void empty(uint64_t at);                 // gives that memory back
private:
    struct Block { std::unique_ptr<uint64_t[]> data; std::size_t bytes; };
    std::map<uint64_t, Block> blocks_;
};

struct Character { std::map<uint32_t, KitList> records; uint32_t active = kWornRecord, last = kWornRecord; };
struct Saved { Character chars[2]; std::array<Def, 30> places[2]; };

extern const std::vector<Def> kRealEyes, kRealEyesTemplates;
constexpr uint32_t kVest = 0xf8bb65be, kGloves = 0xeabe0032;
constexpr uint32_t kPants = 0x1d4c528a, kShorts = 0x917311a8, kCoveralls = 0xac82ad6b;
constexpr uint32_t kSaveShorts = 0xa7a8387d, kMyShirt = 0x5fef5160, kMyShoes = 0xcbc56621, kMySocks = 0x1cd3f55f, kMyHead = 0x2cdc163f, kSavedOutfit = 0xe251a9c6;

class World final : public ace::live::Natives, public ace::maker::Engine {
public:
    World();
    ~World() override;
    // natives
    bool call(Call& c) override;
    int outfits(uint64_t model, uint32_t* out, int limit) override;
    ace::live::Memory memory(ace::live::PlacesAt& out) override;
    uint64_t definition(uint32_t kit) override;
    bool read_memory(uint64_t at, void* to, uint32_t bytes) override;
    bool write_memory(uint64_t at, const void* from, uint32_t bytes) override;
    // engine
    const Addresses& addresses() const override { return where; }
    bool ready() override { return engine_ok && !engine_off; }
    Added add(uint64_t piece) override;
    const std::string& why() const override { return why_; }
    bool game_add(uint64_t piece);                     // what the game's step itself does

    // the two saves of the test
    void round_a_save();                               // f743d19b in place 18, no free place
    int wrong_store = -1;                              // the game's own store native leaves this value of the copy wrong: 0 byte 23, 1 pattern, 2 a tag, 3 a file of a version
    bool anybody = false;                              // the Session asks for people of its own: they do not come, and that is fine
    uint32_t eyes[2]{};
    KitList she_wears;                                 // instead of what is written there for her
    uint32_t heads[2]{kMyHead, kMyHead};                // of Lucia and Jason in the second save
    void round_b_save();                               // nine free places, a saved outfit is worn
    void real_eyes(bool ready = false);                // eyes as they are in the real game, with their templates (make_real_eyes.py). ready: loaded without anybody who wears them. Then load
    void as_in_the_scan();                             // the pants of the tests as they really are: hardly anything of their own, the rest in templates that others share. Then load
    struct Makes { uint32_t from = 0, id = 0, pattern = 0, palette = 0; std::array<uint8_t, 3> numbers{}; bool average = false; uint32_t color = 0; uint64_t picture = 0; }; // pattern and palette 0: as the original has it. picture: the iris of eyes
    void may_make(const Makes& m);                     // this one, and nothing else about it
    Def made_from(const Makes& m) const;               // what has to stand in the place and in the list
    Def made_whole(const Makes& m) const;              // the same with everything its templates have: put together by Ace
    std::map<uint32_t, Makes> makes;
    void step(int64_t ms);
    void load(const Saved& s, bool new_process);       // after a start the game loads twice
    Saved save();
    void start_save() { ++saves; saving_until = now + 500; made_saves.push_back(save()); }

    Def listed(uint32_t id) const;                     // id 0: not in the list
    uint32_t users(uint32_t id) const;
    uint32_t count() const;
    Def place(Who w, int i) const { return mem.read(place_address(w, i)); }
    uint32_t in_place(Who w, int i) const { return Memory::get<uint32_t>(place_address(w, i)); }
    uint64_t place_address(Who w, int i) const;
    void set_place(Who w, int i, const Def& d);        // as if it had been there all along
    void game_empties(Who w, int i);                   // the game does it by itself
    void let_go(uint32_t id) { list_let_go(id); }
    void list_moves();                                 // everything gets another address
    void grow_list(uint32_t capacity);
    std::string snapshot() const;                      // everything a save or the player could notice, and the list of pieces
    const KitList& body() const { return bodies[static_cast<int>(who)]; }
    KitList& body() { return bodies[static_cast<int>(who)]; }
    uint32_t pattern_on_legs() const;                  // what the game draws now
    Def worn(uint32_t category) const;                 // id 0: nothing of that kind
    int open_things() const;                           // lists and requests of the plugin
    std::vector<uint32_t> all_patterns() const { return pattern_numbers; }

    // how this game behaves
    std::map<uint32_t, Def> files;                     // what the game's data has
    std::set<uint32_t> resident;                       // always loaded
    std::map<uint64_t, std::vector<std::pair<uint32_t, std::vector<uint32_t>>>> models; // model -> outfits with their pieces
    bool engine_ok = true, memory_ok = true, loading = false, cutscene = false, vehicle = false, never_loads = false, refuse_apply = false, add_lies = false, add_tagged_quietly = true;
    bool counts_twice_after_start = true;              // the load after a start leaves one user too many
    bool own_memory = false;                           // the add step is given pieces from Ace's own memory
    bool whole_store = false;                          // complete_clothes: ace::live may store through a helper piece (whole.hpp), also from Ace's own memory
    bool goes_back_after_error = false;                // after an error in the add step the Session still ends what it had begun
    Def not_known;                                     // the last piece the add step got that is no complete copy of anything
    std::map<uint32_t, uint32_t> helpers;              // helper number -> the piece it stands for
    Def seen(uint32_t id, bool full = true) const;     // what the game finds for this piece along its templates. full: every version, no template left. Otherwise as it belongs into the place
    Def saved_today(uint32_t id) const;                // what the save has when the game alone stored it
    bool live_fills = false;                           // ace::live stores pieces too, and fills in templates
    int outfit_ms = 150, look_ms = 200;
    uint32_t drops = 0, brings = 0, other_version = 0;  // dressing loses this piece, adds this one, changes the version of this one
    std::set<uint32_t> allowed;                        // what may be stored, written and emptied
    bool quiet_let_go = false;                         // a test empties a place in the middle: the game then lets go of a number it does not know
    std::map<uint32_t, uint32_t> made_pattern; // a new number must never stand beside another pattern
    enum class Fault : uint8_t { None, Crash, SayNo, NotAdded, WrongCopy } add_fault = Fault::None;
    int wrong_field = 0;                               // what is wrong in it: 0 pattern, 1 palette, 2 template, 3 a number, 4 an average color
    bool fault_keeps_lock = false;                     // the error happens while the step holds the game's lock
    // one failure: the n-th step of this kind, counted from arm()
    enum class Kind : uint8_t { Native, Read, Write, Lookup, Any };
    void arm(Kind k, int at, int many = 1, bool silent = false) { armed = k; fail_at = at; fail_many = many; fail_silent = silent; steps = 0; }
    void disarm() { fail_at = -1; steps = 0; }
    std::function<void(Kind, uint64_t)> watch;         // before every step: the kind, and the native, address or piece

    int64_t now = 0;
    Who who = Who::Jason;
    int64_t saving_until = -1;
    uint64_t saves = 0;
    std::vector<Saved> made_saves;
    int steps = 0, memory_writes = 0, adds = 0;
    std::map<uint64_t, int> called;
    std::vector<std::string> mistakes;
    struct Emptied { int who; uint32_t id; std::string what; };
    std::vector<Emptied> emptied;                      // in this tick: a mistake, unless the piece is in another place before the tick ends (Undo gives stored pieces their old places back)
    void oops(std::string s) { if (mistakes.size() < 30) mistakes.push_back(std::move(s)); }
    Character chars[2];
    uint64_t lock_at = 0;
    void hold_lock(bool on) { Memory::put(lock_at, on ? uint64_t{77} << 32 : 0xFFFF'FFFF'0000'0000ull); }
    int release_lock_after = 0;                        // another thread holds it for so many steps
    void set_patterns(std::vector<uint32_t> numbers, int32_t say_more = 0); // say_more: how wrong the number of entries is
    Memory mem;
    KitList bodies[2];
private:
    bool fails(Kind k, uint64_t what);
    bool filling(uint64_t place, uint64_t a, const void* from, uint32_t bytes, bool only_templates = false) const; // live/ writes into an empty field what the templates have there
    bool may(uint32_t id) const { return allowed.contains(id) || helpers.contains(id); }
    std::string half(const Def& d) const;              // empty: whole. Otherwise what does not belong to this number
    bool answer(Call& c);
    void list_add(uint64_t def);                       // the step 03E4A090
    void list_let_go(uint32_t id);                     // the step 03E4A410
    void let_go_of(uint64_t def);                      // the step 03E4AF40
    uint64_t list_entry(uint32_t id) const;            // in the id table
    void index_put(uint32_t id, uint32_t place, uint16_t users);
    uint32_t link_of(uint32_t id) const;
    void make_list(uint32_t capacity, uint32_t groups);
    void load_places(const Saved& s);
    void check();                                      // after every change: is there a mix in a place, does he wear pants
    struct Request { std::vector<uint32_t> pieces; int64_t at; bool in = false; };
    void let_in(Request& r);
    Addresses where;
    std::string why_ = "taken away by the test";
    bool engine_off = false;
    uint64_t list_at = 0, table = 0, table_pointer = 0, count_at = 0, patterns_at = 0;
    std::vector<uint32_t> pattern_numbers;
    std::map<int32_t, KitList> lists;
    std::map<uint64_t, Request> requests;
    std::map<uint64_t, std::pair<int32_t, int64_t>> looks; // appearance handle -> list, and when it is ready
    std::set<uint32_t> known_to_files;
    int32_t next_list = 3;
    uint64_t next_request = 500;
    int64_t loading_until = -1, dress_at = -1, reload_at = -1;
    Who dressing = Who::Jason; // whoever was asked for when the clothes were put on, not who is played when they arrive
    KitList dress;
    Saved reload;
    Kind armed = Kind::Any;
    int fail_at = -1, fail_many = 1;
    bool fail_silent = false;
};
} // namespace pretend

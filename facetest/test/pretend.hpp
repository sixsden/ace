// A pretend game under the table of natives. It behaves the way the real one was seen to behave:
// it drops pieces it has not loaded and still says yes, reads the outfits before
// the stored pieces when it loads, takes lists over, only lets the right script thread touch a made person.
// It proves Ace's own logic, not the game. Everything Ace must never do is written down in `mistakes`.
#pragma once
#include "ace/live/live.hpp"
#include "pretend_defs.hpp"
#include <functional>
#include <map>
#include <random>
#include <set>

namespace pretend {
using namespace ace::swap;
using ace::live::Call; using ace::live::Handle;
namespace n = ace::live::n;

enum class Bad { None, Silent, Zero, One, Junk }; // does not answer; answers without doing anything: 0, 1, nonsense
struct Fault { uint64_t hash = 0; Bad how = Bad::None; int from = 0, count = 0; }; // from the n-th call on, count times (0 = for good)

struct Character {
    std::map<uint32_t, int32_t> records;    // slot -> list, -1 = none
    std::array<uint32_t, kPlaces> places{};
    uint32_t active = kWornRecord, last = kWornRecord;
};
struct Row { uint64_t guid; uint32_t item, slot; std::vector<Row> kids; };
struct Saved { std::map<uint32_t, KitList> records[2]; std::set<uint32_t> none[2]; std::array<uint32_t, kPlaces> places[2]; uint32_t active[2], last[2]; Row root;
    std::array<Def, kPlaces> defs[2]; }; // the stored pieces themselves, as the game writes them: without their templates (only with World::templates)

class World final : public ace::live::Natives {
public:
    World();
    bool call(Call& c) override;
    int outfits(uint64_t model, uint32_t* out, int limit) override;
    ace::live::Memory memory(ace::live::PlacesAt& out) override;
    uint64_t definition(uint32_t kit) override;
    bool read_memory(uint64_t at, void* to, uint32_t bytes) override;
    bool write_memory(uint64_t at, const void* from, uint32_t bytes) override;

    // Pieces have templates, and a save drops what comes from them, as in the real game. Off: every piece is complete and
    // there is no memory to look into (for tests that are about something else)
    bool templates = false;
    void real_pieces() { templates = true; sync_places(); last_save = save(); }
    Def stored_def(Who w, int place);             // what is in the game's memory now
    void set_stored_def(Who w, int place, const Def& d);
    uint64_t place_address(Who w, int place);
    bool draws(uint32_t kit);                     // has the game something to draw for it
    static Kin kin(uint32_t kit);
    std::function<void(char, uint64_t, uint32_t)> memory_watch; // before each access: 'r', 'w' or 'l' (look-up), address or piece, bytes
    int fail_read = -1, fail_write = -1, fail_lookup = -1; // this one from now on is refused, once
    std::map<uint32_t, int> wrote_into;           // stored piece -> how many values were filled in
    int reads = 0, memory_writes = 0, lookups = 0;
    int empty_soon = -1;                          // the game empties this place itself, right after the next write
    bool memory_off = false;                      // another game build
    bool catalogue_moves = false;                 // every look-up finds the piece somewhere else
    std::set<uint32_t> stores_nowhere;            // the game says yes to storing one of these, and does nothing
    std::set<uint32_t> template_gone;             // templates the game has not loaded
    std::set<uint32_t> more_outfits;              // real numbers of outfits this game takes too
    std::set<uint32_t> undrawn;                   // goes into every list, and never onto the person
    std::set<uint32_t> pinned;                    // somebody else in the game holds these for good
    std::map<uint32_t, Def> odd_defs;             // pieces that differ from what from_files() gives
    // Every load counts the stored pieces once more, and the end of a session gives none of that back (read in the program:
    // stored-definitions.md section 11). After a start the game loads twice, so no emptying of a place can make it forget
    // the copy from the save. true: the other possibility, it forgets.
    // TRUE IS THE KIND VERSION and only the default because actions/test uses this file and still expects a repair in the same
    // session. The tests here set it to false. Whoever changes actions/test next: set it to false there too
    bool gives_back = true;
    void templates_come_back() { filled_in.clear(); } // a template left and was loaded again, without what was filled in
    void lose_lists();                            // outfits with nothing in them have no list at all. Never seen in the real logs

    void step(int64_t ms);                        // time goes on
    void load(const Saved& s, bool new_process);  // with a loading screen
    Saved save();                                 // what a save would hold now
    void start_save(int64_t ms = 500) { ++saves; saving_until = now + ms; last_save = save(); saves_made.push_back(last_save); }
    void play(Who w, bool told = true) { who = w; if (told) switching_until = now + 1'500; }

    State state(Who w) const;                     // the truth
    const KitList& body() const { return bodies[static_cast<int>(who)]; }
    KitList& body() { return bodies[static_cast<int>(who)]; }
    KitList& record(Who w, uint32_t slot);        // makes a list if there is none
    void wear_outfit(Who w, uint32_t slot) { chars[static_cast<int>(w)].active = slot; }
    std::vector<uint32_t> hair_rows(Who w) const;
    Row& hair_row(Who w);
    void more_rows(uint32_t n);                   // a wardrobe as big as in real saves, for both
    bool known(uint32_t kit) const;
    int script_lists() const, open_requests() const;
    int people_there() const { return static_cast<int>(people.size() + making.size()); }
    void break_native(uint64_t hash, Bad how, int from = 0, int count = 0) { fault = {hash, how, from, count}; fault_calls = 0; }
    void mend() { fault = {}; }

    // how this game behaves
    enum class Heads { InOutfits, OnlyOnPeople, Nowhere } heads = Heads::InOutfits;
    bool never_loads = false, list_unreadable = false, vise_off = false, always_same_person = false;
    int outfit_ms = 150, delete_tries = 1, outfit_count = 16;
    bool loading = false, cutscene = false, mission = false, vehicle = false, dead = false, can_make_people = true;
    std::vector<int32_t> threads{41, 29, 41, 41, 35}; // whose turn it is, tick by tick; only 41 can make people

    int64_t now = 0;
    Who who = Who::Lucia;
    int64_t saving_until = -1, switching_until = -1;
    uint64_t saves = 0;
    Saved last_save;
    std::vector<Saved> saves_made;
    int writes = 0, calls = 0, made = 0, deleted = 0;
    std::map<uint64_t, int> called;
    std::vector<std::string> mistakes;
    std::function<void(uint64_t)> watch;          // told about every call before it is answered
    bool eats_row = false;                        // removing the barber row takes another row along

    int64_t reread_at = -1;                       // after a start the game loads the same save a second time
    // The second load takes borrowed eyes out of the look, whatever is stored. The real game did that with eyes that were
    // stored without their textures (face test 3); complete ones stayed (face test 5). So by default only what can't be drawn gets lost.
    // true: also complete ones, to test that Ace puts back what a load has lost
    bool eyes_fall = false;
private:
    void sync_places();                           // the table in memory follows chars[].places
    void forget();                                // broken copies nobody holds any more leave the game
    Def catalogue_def(uint32_t kit);              // with its link, and with what was filled in. id 0: not loaded
    Def from_the_files(uint32_t kit);             // the same without what was filled in
    bool may_fill(uint64_t at, uint64_t value, uint32_t bytes, uint32_t& into); // a zero in a template of a stored piece, with what is found further along
    void notice(uint32_t kit);                    // the real plugin file writes straight into the memory: look what it did there
    std::map<uint32_t, Def> put_there;            // what the game itself wrote into the block of in_catalogue
    std::map<uint32_t, Def> filled_in;            // templates Ace has filled something into: like that until nobody needs them
    Def written(Who w, int place);                // what the save writer makes of a place
    Memory mem;
    uint64_t table = 0, table_pointer = 0, count_at = 0;
    std::set<uint32_t> counted;                   // stored pieces of a session that is over: still counted as held
    void session_over();
    std::map<uint32_t, Def> from_save;            // the first copy the game got to know came out of a save: it stays
    std::map<uint32_t, uint64_t> in_catalogue;    // where a piece was put for the last look-up
    std::vector<uint64_t> old_blocks;
    struct List { KitList kits; bool game = false, held = false; int64_t held_at = 0; };
    struct Request { std::set<uint32_t> kits; int users = 0; int64_t at = 0; };
    struct Made { KitList kits; int32_t thread; int deletes = 0; bool going = false; bool hidden = false; };
    std::set<uint64_t> freed;                     // people who are gone: the game still finds their old memory (VISE changelog)
    std::map<uint32_t, uint64_t> finished;        // spawn number -> person, until it is let go of. A load does not clear it
    struct Making { uint64_t model; int32_t thread; int64_t at; };
    void oops(std::string s) { if (mistakes.size() < 50) mistakes.push_back(std::move(s)); }
    bool answer(Call& c);
    List* list(int32_t c) { const auto i = lists.find(c); return i == lists.end() ? nullptr : &i->second; }
    int32_t make_list(bool game);
    bool insert(KitList& l, Kit k);
    bool kept(uint32_t kit) const;
    bool ready(const Request& r) const { return !never_loads && now - r.at >= outfit_ms; }
    Row* row(uint64_t guid, Row** parent = nullptr);
    void fill_row(const Row& r, uint64_t parent, void* out);
    int32_t thread() const { return threads[static_cast<std::size_t>(ticks) % threads.size()]; }
    bool plain(uint32_t kit) const;

    Character chars[2];
    KitList bodies[2];
    std::map<int32_t, List> lists;
    std::map<uint64_t, Request> requests;         // by lo
    std::map<uint32_t, Making> making;
    std::map<uint64_t, Made> people;
    std::set<uint32_t> resident;
    std::map<uint32_t, int64_t> lingering;        // let go of a while ago: lists still take it, but nobody can keep it on
    std::set<uint64_t> odd;                       // nonsense handles that were given out: letting go of them is fine
    std::set<int32_t> old_lists;                  // from before a load
    std::set<uint64_t> old_requests;
    std::set<uint64_t> models_asked;              // everybody whose clothes were ever asked for
    Row root;
    uint32_t next_slot = 3, next_spawn = 1;
    uint64_t next_person = 100, next_guid = 5000;
    int64_t ticks = 0, loading_until = -1, dress_at = -1, unknown_since[2]{-1, -1};
    int32_t dress_list = -1;
    Who dress_who = Who::Lucia;
    Saved reread;

    Fault fault;
    int fault_calls = 0;
    std::mt19937_64 random{7};
};

bool same(const State& a, const State& b);        // records (order counts), places, active outfit; not the hair rows
bool is_write(uint64_t hash);                     // changes the character or the save
bool same_set(KitList a, KitList b);

} // namespace pretend

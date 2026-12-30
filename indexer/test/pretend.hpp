// A pretend game that keeps wardrobes, pieces, outfits and models in memory the way the real one does (README.md, "The tables"):
// hash tables in groups of 16, lists that grow and move, the last piece moved into a hole, wardrobes loaded and dropped later.
// A request is only what was asked for, as in the game (00C3C670): giving one back takes away the first equal one, whoever asked.
#pragma once
#include "data.hpp"
#include "tables.hpp"
#include <functional>
#include <map>
#include <random>
#include <set>
#include <string>

namespace pretend {
using namespace ace::index;

struct Home { uint32_t id = 0; std::vector<uint32_t> pieces; std::vector<Outfit> outfits; bool resident = false; };
struct Person { uint64_t key = 0; uint32_t home = 0; Use use = Use::Ask; uint32_t body = kMainBody; bool person = true; std::string name; };
enum class Bad : uint8_t { Fine, Silent, No }; // Silent: no answer. No: answers with nothing

class World final : public Game {
public:
    World();
    ~World() override;
    World(const World&) = delete;
    // what there is. build() puts it into memory
    std::map<uint32_t, Piece> pieces;
    std::map<uint32_t, Home> homes;
    std::vector<Person> people;
    std::vector<uint32_t> kids;             // the ids the plugin knows as pieces of children
    std::vector<uint32_t> blank;            // those of them it knows as empty
    void build();
    Data data();                            // what the plugin would know about this world
    void random(uint32_t seed, int homes_wanted, int pieces_each); // people, homes, children, templates, everything
    // Game
    const Tables& tables() const override { return tables_; }
    bool read(uint64_t at, void* to, uint32_t bytes) override;
    uint64_t outfit_list(uint64_t model) override;
    double now_us() override;
    bool native(Call& c) { return call(c); }
    // time and trouble
    void step(int64_t ms);
    int64_t now = 0;
    std::map<uint64_t, Bad> bad;
    std::map<uint64_t, bool> flags;         // cutscene, mission...
    std::set<uint32_t> refuse, never_ready, never_gone; // wardrobes
    int64_t load_ms = 120, gone_ms = 60;
    std::function<void(World&)> on_read;    // now and then in the middle of a read
    std::function<void()> settle;           // the other thread is done before the game itself goes on
    std::function<void(World&, uint32_t)> on_ask; // a wardrobe was asked for
    int read_every = 0;
    bool real_clock = false;
    // the world loads and drops wardrobes by itself: the lists grow, move and shrink
    void ambient(uint32_t home, bool in);
    void poke(uint64_t at, uint32_t value); // changes the game's memory, as another thread would
    uint32_t peek(uint64_t at);
    uint64_t list_of(int catalogue) const;  // the object of a list of pieces
    void freeze(bool on);                   // no write possible at all
    // the game stops in the middle of taking a piece away: the last piece is half in its new place, the lock is held (03E4A410)
    bool begin_move(uint32_t id);           // false: nothing would move
    void end_move();
    void add_back(uint32_t id);
    void come_late(const Piece& p);         // one of a loaded wardrobe's pieces reaches the list only now
    std::vector<uint32_t> in_list() const;  // the ids in the list of pieces, in their order
    void load_a_save();                     // 027A3FA0: every request is thrown away, and the player is another one
    void street(uint64_t request);          // a passer-by wears the same outfit
    int street_has(uint64_t request) const { const auto i = others_.find(request); return i == others_.end() ? 0 : i->second; }
    std::vector<uint64_t> open() const;     // the plugin's requests
    // what was done
    std::vector<std::string> mistakes;
    std::map<uint32_t, int> asked;          // wardrobe -> requests
    int requests = 0, released = 0, most_at_once = 0, thrown_away = 0;
    uint64_t reads = 0, calls = 0;
    int open_requests() const;
    std::set<uint32_t> forbidden() const;   // wardrobes a child or a held person uses, or of another body
    uint32_t loaded_pieces() const;
protected:
    bool call(Call& c) override;
private:
    struct State { int refs = 0; bool entry = false, ready = false; int64_t ready_at = -1, gone_at = -1; };
    struct List { uint64_t object = 0; uint32_t item = 0; std::map<uint32_t, uint32_t> refs; };
    uint64_t make(uint64_t bytes, uint64_t align = 8);
    template <class T> void put(uint64_t at, T v);
    template <class T> T get(uint64_t at) const;
    uint64_t numbers(const std::vector<uint32_t>& v);
    uint64_t tags(const std::vector<Tag>& t);
    std::vector<uint8_t> item_of(const Piece& p);
    std::vector<uint8_t> item_of(const Outfit& o);
    void add(List& l, uint32_t id, const std::vector<uint8_t>& item);
    void drop(List& l, uint32_t id);
    void index(List& l, uint32_t id, uint32_t place);
    void rebuild(List& l, uint32_t groups);
    uint64_t slot(uint64_t groups_at, uint32_t groups, uint32_t stride, uint32_t entry, uint32_t id, bool to_add);
    void install(uint32_t home);
    void remove(uint32_t home);
    void reuse(const std::vector<uint8_t>& item);
    void residents_rebuild(uint32_t groups);
    uint8_t* arena_ = nullptr;
    uint64_t used_ = 0;
    bool frozen_ = false, in_hook_ = false;
    Tables tables_;
    List lists_[2], outfits_[2];
    std::map<uint32_t, State> state_;
    std::map<uint32_t, uint64_t> entries_;
    std::map<uint32_t, std::vector<uint8_t>> made_;  // the items, once built
    std::map<uint64_t, uint64_t> list_entry_;        // model -> its list
    std::map<uint64_t, int> mine_, others_;          // requests of the plugin, and of everybody else
    uint64_t player_ = 77;
    struct { uint32_t id = 0, place = 0; uint64_t mark = 0, other = 0; uint8_t was = 0; std::vector<uint8_t> item; } move_;
    double clock_ = 0;
    std::vector<ModelRow> rows_;
    std::vector<uint32_t> known_, kids_sorted_;
    std::vector<NamedRow> named_;
    std::vector<QuickRow> quick_;
};
} // namespace pretend

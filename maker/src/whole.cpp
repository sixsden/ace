#include "ace/maker/whole.hpp"
#include "copier.hpp"
#include "last_look.hpp"
#include "own_copy.hpp"
#include "piece_id.hpp"
#include "text.hpp"
#include <algorithm>
#include <cstring>

namespace ace::maker {
namespace {
constexpr uint32_t kPlaceBytes = 0x58, kCharacterBytes = 0x948, kFirstPlace = 0x68, kHead = 0x18;
constexpr std::size_t kMostTemplates = 16;
constexpr uint32_t kExtrasAt = 0x28, kMasksAt = 0x58, kMoreAt = 0x88, kTagsAt = 0xA0; // where a list begins in a version: its first byte says that it is sorted

const Version* version(const Piece& p, uint32_t id) { for (auto& v : p.versions) if (v.id == id) return &v; return nullptr; }
bool odd(const std::vector<Extra>& l) { return std::any_of(l.begin(), l.end(), [](const Extra& e) { return e.kind == 255; }); }
template <class T> bool sorted(const std::vector<T>& l) { return std::is_sorted(l.begin(), l.end(), [](const T& a, const T& b) { return a.key < b.key; }); } // the game looks things up by halves (03E49210)
template <class T> bool empty_entry(const std::vector<T>& l) { return std::any_of(l.begin(), l.end(), [](const T& e) { return !e.key; }); }

struct Gain { int masks = 0, links = 0, other = 0, left_out = 0; bool any() const { return masks || links || other; } }; // versions that got something

struct Whole {
    Piece piece;              // as it is in the game's list
    std::vector<Piece> up;    // its templates, the nearest first
    Piece want;               // what the place shall hold, still under the helper number
    Gain added;
    bool rest = false;        // live/whole.hpp
    int lost = 0;             // versions of the templates that lose a list, and can't be brought along
};

// everything that counts, for the helper number: the same content has the same number, on every PC
void put(std::string& s, uint64_t v) { s += hex(v, 1); s += ','; }
void put(std::string& s, const std::vector<Tag>& l) { s += '['; for (auto& t : l) { put(s, t.key); for (uint32_t v : t.values) put(s, v); s += ';'; } }
template <std::size_t N> void put(std::string& s, const std::vector<Row<N>>& l) { s += '['; for (auto& r : l) { put(s, r.key); for (uint32_t v : r.data) put(s, v); } }
std::string content(const Piece& p)
{
    std::string s;
    for (uint64_t v : {p.link, p.category, p.palette, p.pattern}) put(s, v);
    for (uint8_t b : p.bytes) put(s, b);
    put(s, p.tags); put(s, p.second);
    for (auto& v : p.versions) {
        s += '|';
        for (uint64_t x : {v.id, v.color, v.layer}) put(s, x);
        for (uint64_t f : v.files) put(s, f);
        for (auto& e : v.extras) { put(s, e.key); put(s, e.kind); put(s, e.byte); for (uint64_t x : e.values) put(s, x); }
        s += '['; for (uint32_t l : v.links) put(s, l);
        put(s, v.masks); put(s, v.more); put(s, v.tags);
    }
    return s;
}
uint32_t helper_number(const Piece& p)
{
    const auto d = sha256("ace-whole-1|" + hex(p.id) + "|" + content(p));
    uint32_t id = 0;
    std::memcpy(&id, d.data(), 4);
    return id;
}

// What the game finds for one version when it asks the pieces from[at], from[at + 1]... false: a list is not in the order the game needs
bool complete(Version& v, const std::vector<Piece>& from, std::size_t at, bool own, Gain& added)
{
    const Version was = v;
    std::vector<Tag> tags = v.tags;
    bool extras_done = !v.extras.empty();
    for (std::size_t i = at; i < from.size(); ++i) if (const Version* x = version(from[i], v.id)) {
        const auto take = [&](auto& to, const auto& list, uint32_t where) { if (to.empty() && !list.empty()) { to = list; if (where) std::memcpy(v.raw.bytes.data() + where, x->raw.bytes.data() + where, 8); } };
        for (std::size_t f = 0; f < 4; ++f) if (!v.files[f]) v.files[f] = x->files[f];
        if (!v.layer) v.layer = x->layer;
        if (own && !was.color && x->color) v.color = x->color; // of these the farthest one counts, and today's way does the same
        if (!extras_done && !x->extras.empty()) { // the first list that is not empty, whatever is in it
            extras_done = true;
            if (odd(x->extras)) ++added.left_out; else take(v.extras, x->extras, kExtrasAt);
        }
        take(v.links, x->links, 0);
        take(v.masks, x->masks, kMasksAt);
        take(v.more, x->more, kMoreAt);
        if (tags.empty() && !x->tags.empty()) std::memcpy(v.raw.bytes.data() + kTagsAt, x->raw.bytes.data() + kTagsAt, 8);
        for (auto& t : x->tags) if (std::find(tags.begin(), tags.end(), t) == tags.end()) tags.push_back(t);
    }
    if (!sorted(was.tags)) return false;
    std::stable_sort(tags.begin(), tags.end(), [](const Tag& a, const Tag& b) { return a.key < b.key; }); // of two with one key the nearer one stays first
    v.tags = std::move(tags);
    added.masks += v.masks != was.masks;
    added.links += v.links != was.links;
    added.other += v.extras != was.extras || v.more != was.more || v.tags != was.tags;
    return sorted(v.extras) && sorted(v.masks) && sorted(v.more) && !empty_entry(v.masks) && !empty_entry(v.tags);
}
} // namespace

struct WholeCopies::Work {
    Work(live::Natives& natives, Engine& e, Options o) : n(natives), engine(e), tables(natives, e), options(std::move(o)) {}
    using End = live::WholeStore::End;

    LastLook n; // looks once more, directly before the game stores or empties a place
    Engine& engine;
    Tables tables;
    Options options;
    std::string why;
    uint32_t helper_stored = 0; // from the moment the helper piece may be in the place

    void say(const std::string& s) const { if (options.log) options.log("complete clothes: " + s); }
    bool no(std::string s) { why = std::move(s); return false; }
    template <class F> Got tries(F&& f) { Got g = Got::Moved; for (int i = 0; i < 4 && (g == Got::Moved || g == Got::Bad); ++i) g = f(); return g; }
    Got listed(uint32_t id, Piece& out) { return tries([&] { return tables.piece(id, out); }); }
    uint32_t users(uint32_t id) { uint32_t u = 0; return tries([&] { return tables.users(id, u); }) == Got::Yes ? u : 0; }
    bool saving() { return n.ask<bool>(live::n::kSaving).value_or(true) || n.ask<bool>(live::n::kAutosaveQueued).value_or(true); } // no answer: as if it were

    uint64_t place_at(Who who, int place) // as in live/src/stored.cpp. 0: not found
    {
        live::PlacesAt at;
        if (n.memory(at) != live::Memory::Ready) return 0;
        const auto good = [](uint64_t a) { return a >= 0x10000 && a < 0x7FFF'0000'0000 && a % 8 == 0; };
        uint64_t table = 0, again = 0, found = 0;
        uint16_t count = 0, count_again = 0;
        if (!n.read_memory(at.table, &table, 8) || !n.read_memory(at.count, &count, 2) || !good(table) || !count || count > 1024) return 0;
        for (uint32_t i = 0; i < count; ++i) {
            const uint64_t entry = table + uint64_t{i} * kCharacterBytes;
            uint32_t key = 0;
            if (!n.read_memory(entry, &key, 4)) return 0;
            if (key == live::hash_of(who)) found = entry + kFirstPlace + static_cast<uint64_t>(place) * kPlaceBytes;
        }
        return n.read_memory(at.table, &again, 8) && n.read_memory(at.count, &count_again, 2) && again == table && count_again == count ? found : 0;
    }
    std::optional<uint32_t> stored(Who who, int place) { return n.ask<uint32_t>(live::n::kGetStored, live::hash_of(who), place); }

    // NotNeeded and NotDone: why says it. Done: worked out. Reads only
    End plan(uint32_t kit, Whole& p)
    {
        const auto not_done = [&](std::string s) { why = std::move(s); return End::NotDone; };
        const auto unread = [&](uint32_t id, Got g) { return not_done(hex(id) + (g == Got::No ? " is not loaded" : " can't be read: " + tables.why())); };
        if (const Got g = listed(kit, p.piece); g != Got::Yes) return unread(kit, g);
        const Piece& x = p.piece;
        if (!x.link) return why = "it has no template", End::NotNeeded;
        for (uint32_t link = x.link; link;) {
            if (p.up.size() == kMostTemplates || link == x.id || std::any_of(p.up.begin(), p.up.end(), [&](const Piece& t) { return t.id == link; })) return not_done("the templates go round in a circle");
            Piece t;
            if (const Got g = listed(link, t); g != Got::Yes) return unread(link, g);
            link = t.link;
            p.up.push_back(std::move(t));
        }
        Piece& w = p.want = x;
        for (auto& t : p.up) { // each value from the nearest one that has it. A palette brings its three numbers
            if (!w.category) w.category = t.category;
            if (!w.pattern) w.pattern = t.pattern;
            if (!w.bytes[3]) w.bytes[3] = t.bytes[3];
            if (!w.palette && t.palette) { w.palette = t.palette; std::copy_n(t.bytes.begin(), 3, w.bytes.begin()); }
        }
        for (auto& v : w.versions) if (!complete(v, p.up, 0, true, p.added)) return not_done("a list in " + hex(v.id) + " is in an odd order");
        // A version only a template has goes into the save as the nearest one holds it, without Ace. Only what that one lacks itself is a reason to bring it
        for (std::size_t i = 0; i < p.up.size(); ++i) for (auto& v : p.up[i].versions) {
            if (version(w, v.id) || std::any_of(p.up.begin(), p.up.begin() + static_cast<std::ptrdiff_t>(i), [&](const Piece& t) { return version(t, v.id) != nullptr; })) continue;
            Version all = v;
            Gain more;
            if (!complete(all, p.up, i + 1, false, more)) return not_done("a list in " + hex(v.id) + " is in an odd order");
            if (all == v) { p.added.left_out += more.left_out; continue; }
            if (odd(v.extras)) { // Ace can't copy it, the game can. But then it also needs the values the normal way fills in there
                p.rest = p.rest || all.files != v.files || all.layer != v.layer;
                ++p.added.left_out;
                p.lost += more.any();
                continue;
            }
            all.own.clear();
            p.added.masks += more.masks; p.added.links += more.links; p.added.other += more.other; p.added.left_out += more.left_out;
            w.versions.push_back(std::move(all));
        }
        if (!p.added.any()) return p.lost ? not_done("only versions with extra textures of a kind Ace doesn't know would lose something, and those can't be copied") : (why = "nothing would be lost", End::NotNeeded);
        if (marked(x)) return not_done("the game keeps no copy of pieces like this one (a752f342)");
        if (for_a_child(x)) return not_done("it belongs to a child");
        if (std::any_of(x.versions.begin(), x.versions.end(), [](const Version& v) { return !v.own.empty(); })) return not_done("it holds data the game makes while it runs");
        if (odd_extras(x)) return not_done("it has extra textures of a kind Ace doesn't know");
        w.id = 0;
        w.id = helper_number(w);
        if (!w.id || w.id == kit || !options.of_the_game || options.of_the_game(w.id)) return not_done("its helper number belongs to another piece");
        return End::Done;
    }

    bool room()
    {
        Room r;
        if (tries([&] { return tables.room(r); }) != Got::Yes) return no("the game's list can't be read: " + tables.why());
        return r.enough(kRoom) || no("the game's list is almost full: " + std::to_string(r.count) + " of " + std::to_string(r.capacity));
    }
    // One call of the add step with a piece in Ace's own memory. false and `fault`: an error inside the game
    bool add(const Piece& p, const char* what, bool& fault)
    {
        const OwnCopy mine(p, engine.addresses());
        say("calling the add step for " + hex(p.id) + ", " + what); // the last line in the log if the game dies in there
        const Added r = engine.add(mine.at());
        fault = r == Added::Fault;
        return r == Added::Yes || no(r == Added::No ? "the add step said no" : engine.why());
    }
    bool same_in_list(const Piece& want, const char* what)
    {
        Piece is;
        if (const Got g = listed(want.id, is); g != Got::Yes) return no(std::string(what) + (g == Got::No ? " is not in the game's list" : " can't be read: " + tables.why()));
        if (odd_extras(want) && is == want) return true; // a template may have some: they are not copied, and nobody says what is in them
        const std::string d = difference(is, want);
        return d.empty() || no(std::string(what) + " differs in the game's list: " + d);
    }

    // By the game's memory, not by its native. When it can't be read the native's word has to do
    bool holds(Who who, int place)
    {
        const uint64_t at = place_at(who, place);
        uint32_t id = 0;
        return at && n.read_memory(at, &id, 4) && id;
    }
    // The helper number is in the place. Empty again: true
    bool take_out(Who who, int place, uint32_t helper, uint32_t kit)
    {
        for (int i = 0; i < 4; ++i) {
            const auto is = stored(who, place);
            if (!is) continue;
            if (!*is && !holds(who, place)) return true;
            if (!*is) continue;
            if (*is != helper && *is != kit) return false; // somebody else's
            if (*is == kit) { // the last read went wrong, not the write. The place has the use of step 3, so the game can empty it like any other
                n.mine(kit, kit);
            } else n.mine(helper, helper);
            n.tell(live::n::kClearStored, live::hash_of(who), place);
        }
        return stored(who, place) == 0u && !holds(who, place);
    }

    live::WholeStore::Result store(Who who, int place, uint32_t kit, std::string& dont_save)
    {
        const auto not_done = [&](const std::string& s) { return Result{End::NotDone, s}; };
        why.clear();
        helper_stored = 0;
        if (!options.wanted || !options.wanted(kit)) return {End::NotNeeded, "not one of the clothes this is for"};
        Whole p;
        if (!engine.ready()) return not_done(engine.why());
        if (const End e = plan(kit, p); e != End::Done) return {e, why};
        if (place < 2 || place > 21) return not_done("the game uses place " + std::to_string(place) + " by itself");
        for (int i = 0; i < swap::kPlaces; ++i) {
            const auto is = stored(who, i);
            if (!is) return not_done("the places can't be read");
            if (*is == kit || (i == place && *is)) return not_done(*is == kit ? "it is in place " + std::to_string(i) + " already" : "the place is not empty");
        }
        if (saving()) return not_done("the game is saving");
        if (!room()) return not_done(why);
        const uint32_t helper = p.want.id;
        Piece there;
        const Got known = listed(helper, there);
        if (known != Got::Yes && known != Got::No) return not_done("the game's list can't be read: " + tables.why());
        if (known == Got::Yes && !difference(there, p.want).empty()) return not_done("the game knows another piece under the helper number " + hex(helper));

        // ---- the game's list. No place is touched yet ----
        bool fault = false;
        const auto broken = [&](const std::string& s) {
            uint64_t lock = 0; // the upper half is the thread that holds it, all ones: nobody
            const bool can_tell = n.read_memory(engine.addresses().lock, &lock, 8), free = can_tell && lock >> 32 == 0xFFFF'FFFF;
            dont_save = "An error happened inside the game." + std::string(free ? "" : " The game may freeze now. Then close it with the Task Manager.") + kDontSave;
            return Result{End::Broken, s + ". The game's lock " + (free ? "is free" : !can_tell ? "can't be read" : "IS STILL TAKEN: " + hex(lock, 16))};
        };
        const uint32_t before = users(kit);
        if (known == Got::No) {
            if (!add(p.want, "the complete piece under a helper number", fault)) return fault ? broken("ERROR INSIDE THE ADD STEP") : not_done(why);
            if (!same_in_list(p.want, "the helper piece")) return not_done(why);
        }
        if (!same_in_list(p.piece, "the piece")) return not_done(why);
        if (!add(p.piece, "one more user", fault)) return fault ? broken("ERROR INSIDE THE ADD STEP") : not_done(why);
        if (!same_in_list(p.piece, "the piece")) return not_done(why);
        for (auto& t : p.up) if (!same_in_list(t, "a template")) return not_done(why);

        // ---- the place ----
        const auto back = [&](const std::string& s) {
            if (take_out(who, place, helper, kit)) return Result{End::NotDone, s};
            dont_save = std::string("A storage place could not be emptied.") + kDontSave;
            return Result{End::Broken, s + ", and the place could not be emptied"};
        };
        n.mine(helper, kit);
        helper_stored = helper;
        const bool yes = n.ask<bool>(live::n::kStore, live::hash_of(who), helper, place).value_or(false);
        if (!yes && n.refused() != LastLook::No::None) return not_done(n.refused() == LastLook::No::Saving ? "the game is saving" : "the place is not empty any more");
        if (!yes || stored(who, place) != helper) return back("the game did not store the helper piece");
        const uint64_t at = place_at(who, place);
        Piece copy;
        if (!at || tries([&] { return tables.piece_at(at, helper, copy); }) != Got::Yes) return back("the place can't be read: " + tables.why());
        if (const std::string d = difference(copy, p.want); !d.empty()) return back("the copy in the place differs: " + d);
        // The game can empty a place by itself (02F1F6C0): looked at once more, directly before the only write
        std::array<uint8_t, kHead> head{};
        uint32_t is = 0;
        if (place_at(who, place) != at || !n.read_memory(at, head.data(), kHead) || !std::equal(head.begin(), head.end(), copy.raw.bytes.begin())) return back("the place changed");
        const bool written = n.write_memory(at, &kit, 4);
        if (!n.read_memory(at, &is, 4) || (is != kit && is != helper)) { // nobody can say what is in there
            dont_save = std::string("A storage place can't be read.") + kDontSave;
            return {End::Broken, "the number can't be read back"};
        }
        if (!written || is != kit) return back("the number could not be written");
        p.want.id = kit;
        if (tries([&] { return tables.piece_at(at, kit, copy); }) != Got::Yes) return back("the place can't be read any more: " + tables.why());
        if (const std::string d = difference(copy, p.want); !d.empty() || stored(who, place) != kit) return back("the place is not what it should be: " + d);
        if (saving()) say("the game began to save in the middle of this. Save once more");

        const auto states = [](int n_) { return std::to_string(n_) + (n_ == 1 ? " state" : " states"); };
        std::string t = "added hide masks in " + states(p.added.masks) + ", links in " + states(p.added.links) + ", other lists in " + states(p.added.other);
        if (p.lost) t += ", STILL LOST: lists in " + states(p.lost) + " that can't be copied";
        if (p.added.left_out) t += ", left out extra textures of an unknown kind in " + states(p.added.left_out);
        t += ", from";
        for (std::size_t i = 0; i < p.up.size(); ++i) t += (i ? ", " : " ") + hex(p.up[i].id);
        return {End::Done, t + ". Helper number " + hex(helper) + (known == Got::Yes ? ", used before" : "") + ", users of the piece " + std::to_string(before) + " -> " + std::to_string(users(kit)), p.rest};
    }
};

WholeCopies::WholeCopies(live::Natives& natives, Engine& engine, Options options) : work_(std::make_unique<Work>(natives, engine, std::move(options))) {}
WholeCopies::~WholeCopies() = default;
WholeCopies::Result WholeCopies::store(Who who, int place, uint32_t kit)
{
    if (!dont_save_.empty()) return {End::NotDone, "something went wrong before: off until the game is started again"};
    try { return work_->store(who, place, kit, dont_save_); } catch (...) {} // no memory
    bool empty = !work_->helper_stored;
    if (!empty) try { empty = work_->take_out(who, place, work_->helper_stored, kit); } catch (...) {}
    if (empty) return {End::NotDone, "out of memory"};
    dont_save_ = std::string("The computer has no memory left.") + kDontSave;
    return {End::Broken, "out of memory"};
}
} // namespace ace::maker

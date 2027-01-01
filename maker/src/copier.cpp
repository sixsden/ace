#include "copier.hpp"
#include "ace/maker/irises.hpp"
#include "complete.hpp"
#include "own_copy.hpp"
#include "text.hpp"
#include <algorithm>
#include <cstring>

namespace ace::maker {
using namespace ace::swap;
namespace {
constexpr uint32_t kPlaceBytes = 0x58, kCharacterBytes = 0x948, kFirstPlace = 0x68, kHead = 0x18, kVersionBytes = 0xB8;
constexpr uint32_t kCategory = 0x18, kPalette = 0x1C, kNumbers = 0x20, kPattern = 0x24, kColor = 0x04, kFiles = 0x08, kLayer = 0x40;
constexpr std::size_t kMostTemplates = 16;
// the game's own layers of what it moves between places by itself (hash::worn_place), and of masks
constexpr uint32_t kHats[]{0x9925c067, 0xb8f8d0ae}, kGlasses[]{0xd49a5421, 0xaa762282, 0x7a4cdfc3}, kHeadphones = 0xbcc9a791, kMasks[]{0xbf718b3a, 0x7505ef42};
template <class L> bool among(const L& l, uint32_t k) { return std::find(std::begin(l), std::end(l), k) != std::end(l); }
bool in(const State& s, uint32_t id) { return std::any_of(s.records.begin(), s.records.end(), [&](const Record& r) { return std::any_of(r.kits.begin(), r.kits.end(), [&](Kit k) { return k.id == id; }); }); }
uint32_t word(const std::array<uint8_t, 4>& b) { uint32_t w; std::memcpy(&w, b.data(), 4); return w; } // the three numbers and the byte behind them
int place_of(const State& s, uint32_t id) { const auto i = std::find(s.places.begin(), s.places.end(), id); return i == s.places.end() ? -1 : static_cast<int>(i - s.places.begin()); }
int free_place(const State& s) { for (int i = 2; i < 22; ++i) if (!s.places[static_cast<std::size_t>(i)]) return i; return -1; } // never 0, 1 or 22: the game puts hats, glasses and headphones there itself
} // namespace

struct Copier::Job {
    struct Write { uint64_t at; uint32_t bytes; uint64_t was, now; const char* what; };
    Who who = Who::Jason;
    int place = -1;
    uint64_t at = 0;
    std::array<uint8_t, kHead> head{};  // number, template, versions: what has to stay while Ace writes
    uint32_t was = 0, id = 0;           // the number of the original, and the new one. The same: the game itself stored the new piece
    std::vector<Write> writes;          // the number of the piece is the last one
    bool stored = false, touched = false, whole = true;     // whole: the number in the place and everything else belong together
    bool tried = false, added = false, known = false;       // tried: the add step was called and said yes. known: it may stay in the game's list
    bool out = false, told = false, saving = false;         // out: taking it out is what was asked for
    std::string text;                                       // what went wrong
};

Copier::Copier(LastLook& n, live::Live& live, Engine& engine, bool whole, Log log) : n_(n), live_(live), engine_(engine), tables_(n, engine), whole_(whole), log_(std::move(log)) {}
Copier::~Copier() = default;
void Copier::forget() { job_.reset(); }
bool Copier::half() const { return job_ && !job_->out; } // what is only taken out was finished before, and stays whole until the place is empty

// ---- reading ---------------------------------------------------------------------------------------------------------
Got Copier::piece(uint32_t id, Piece& out)
{
    Got g = Got::Moved;
    for (int i = 0; i < 4 && (g == Got::Moved || g == Got::Bad); ++i) g = tables_.piece(id, out);
    return g;
}
Got Copier::piece_at(uint64_t at, uint32_t id, Piece& out)
{
    Got g = Got::Moved;
    for (int i = 0; i < 4 && (g == Got::Moved || g == Got::Bad); ++i) g = tables_.piece_at(at, id, out);
    return g;
}
bool Copier::stored_piece(Who who, int place, uint32_t id, Piece& out) { const uint64_t at = place_at(who, place); return at && piece_at(at, id, out) == Got::Yes; }
// What is in the place. The game's native and its memory have to say the same
std::optional<uint32_t> Copier::stored(Who who, int place)
{
    for (int i = 0; i < 4; ++i) {
        const auto k = n_.ask<uint32_t>(live::n::kGetStored, live::hash_of(who), place);
        const uint64_t at = place_at(who, place);
        uint32_t is = 0;
        if (k && at && n_.read_memory(at, &is, 4) && is == *k) return is;
    }
    return std::nullopt;
}
uint64_t Copier::place_at(Who who, int place) // as in live/src/stored.cpp. 0: not found
{
    live::PlacesAt at;
    if (place < 0 || place >= kPlaces || n_.memory(at) != live::Memory::Ready) return 0;
    const auto good = [](uint64_t a) { return a >= 0x10000 && a < 0x7FFF'0000'0000 && a % 8 == 0; };
    for (int tries = 0; tries < 3; ++tries) {
        uint64_t table = 0, again = 0, found = 0;
        uint16_t count = 0, count_again = 0;
        if (!n_.read_memory(at.table, &table, 8) || !n_.read_memory(at.count, &count, 2) || !good(table) || !count || count > 1024) continue;
        bool read = true;
        for (uint32_t i = 0; i < count && read; ++i) {
            const uint64_t entry = table + uint64_t{i} * kCharacterBytes;
            uint32_t key = 0;
            read = n_.read_memory(entry, &key, 4);
            if (key == live::hash_of(who)) found = entry + kFirstPlace + static_cast<uint64_t>(place) * kPlaceBytes;
        }
        if (read && n_.read_memory(at.table, &again, 8) && n_.read_memory(at.count, &count_again, 2) && again == table && count_again == count) return found;
    }
    return 0;
}

// ---- working it out --------------------------------------------------------------------------------------------------
std::string Copier::plan(const Choice& c, uint32_t id, Plan& out)
{
    const auto unread = [&] { why_ = tables_.why(); return std::string("The game's list of pieces can't be read right now. Try again."); };
    Piece& o = out.original;
    const Got got = piece(c.original, o);
    if (got == Got::No) return "The piece to start from is not loaded.";
    if (got != Got::Yes) return unread();
    if (marked(o)) return "The game never keeps copies of this piece, so it can't get a new look.";
    if (for_a_child(o)) return "This piece belongs to a child. Ace never uses those.";
    if (std::any_of(o.versions.begin(), o.versions.end(), [](const Version& v) { return !v.own.empty(); })) return "This piece holds data the game makes while it runs. Ace can't copy that.";
    if (odd_extras(o)) return "This piece has extra files of a kind Ace doesn't know yet.";
    if (o.versions.empty() && !o.link) return "This piece has nothing to show.";
    out.up.clear();
    for (uint32_t link = o.link; link;) {
        Piece t;
        if (out.up.size() == kMostTemplates || link == o.id || std::any_of(out.up.begin(), out.up.end(), [&](const Piece& p) { return p.id == link; })) return why_ = "the templates go round in a circle", "This piece is put together in an odd way.";
        const Got g = piece(link, t);
        if (g == Got::No) return why_ = "template " + hex(link) + " is not loaded", "A part of this piece is not loaded.";
        if (g != Got::Yes) return unread();
        link = t.link;
        out.up.push_back(std::move(t));
    }
    // what the game finds: the piece first, then its templates, each value on its own
    Piece want = o;
    for (auto& t : out.up) {
        if (!want.category) want.category = t.category;
        if (!want.pattern) want.pattern = t.pattern;
        if (!want.bytes[3]) want.bytes[3] = t.bytes[3];
        if (!want.palette && t.palette) { want.palette = t.palette; std::copy_n(t.bytes.begin(), 3, want.bytes.begin()); } // a palette brings its numbers
    }
    if (among(kHats, want.category)) return "Hats can't get a new look: the game moves a hat between storage places by itself.";
    if (among(kGlasses, want.category)) return "Glasses can't get a new look: the game moves them between storage places by itself.";
    if (want.category == kHeadphones) return "Headphones can't get a new look: the game moves them between storage places by itself.";
    if (among(kMasks, want.category)) return "Masks can't get a new look: the game handles them by itself.";
    for (auto& v : want.versions) {
        v.color = 0; // the average belongs to the old look. Without one the game works it out
        for (auto& t : out.up) if (const Version* x = version(t, v.id)) {
            for (std::size_t i = 0; i < 4; ++i) if (!v.files[i]) v.files[i] = x->files[i];
            if (!v.layer) v.layer = x->layer;
        }
    }
    // Versions only a template has are saved as the nearest one has them. Ace writes nothing into a template, so what stands there is what a save gets
    std::vector<Version> more;
    std::string farther;
    out.lost.clear();
    out.not_whole.clear();
    const auto note = [&](const std::string& s) { out.lost += (out.lost.empty() ? "" : ", ") + s; };
    for (std::size_t i = 0; i < out.up.size(); ++i) for (auto& v : out.up[i].versions) {
        if (version(want, v.id) || std::any_of(more.begin(), more.end(), [&](const Version& x) { return x.id == v.id; })) continue;
        Version all = v;
        for (std::size_t k = i + 1; k < out.up.size(); ++k) if (const Version* x = version(out.up[k], v.id)) {
            for (std::size_t f = 0; f < 4; ++f) if (!all.files[f]) all.files[f] = x->files[f];
            if (!all.layer) all.layer = x->layer;
        }
        if (all.files != v.files) farther = hex(v.id);
        if (all.layer != v.layer) note("layer in " + hex(v.id));
        more.push_back(std::move(all));
    }
    want.id = id;
    out.eyes = c.picture != 0;
    if (c.picture) { // eyes: the iris in every version, also in those only a template has. A save writes them all into the piece
        const auto base = std::find_if(more.begin(), more.end(), [](const Version& v) { return v.id == kEyesBase; });
        const Version* now = version(want, kEyesBase);
        if (!now && base != more.end()) now = &*base;
        if (!now || !now->files[1]) return why_ = "no picture in " + hex(kEyesBase), "Ace can't read the color of these eyes.";
        if (now->files[1] == c.picture) return kSameEyes;
        for (auto* l : {&want.versions, &more}) for (auto& v : *l) if (v.files[1]) v.files[1] = c.picture;
    } else if (c.pattern) {
        Got has = Got::Moved;
        for (int i = 0; i < 4 && (has == Got::Moved || has == Got::Bad); ++i) has = tables_.pattern(c.pattern);
        if (has == Got::No) return "The game doesn't have this pattern.";
        if (has != Got::Yes) return why_ = tables_.why(), "The pattern table can't be read right now. Try again.";
        if (want.pattern == c.pattern) return "This piece has this pattern already.";
        want.pattern = c.pattern;
    } else {
        if (want.pattern) return "This piece has a pattern, and then colors do nothing on it. Pick another pattern instead.";
        Piece lender;
        const Got l = piece(c.lender, lender);
        if (l == Got::No) return "The piece that shows Ace these colors is not loaded.";
        if (l != Got::Yes) return unread();
        if (lender.palette != c.palette) return why_ = hex(c.lender) + " has palette " + hex(lender.palette), "Ace can't tell if the game has these colors.";
        if (want.palette == c.palette && std::equal(c.numbers.begin(), c.numbers.end(), want.bytes.begin())) return "This piece has these colors already.";
        want.palette = c.palette;
        std::copy(c.numbers.begin(), c.numbers.end(), want.bytes.begin());
    }
    // Everything in the piece itself. The lists come together as for normal clothes (complete.hpp), and the link to the template stays as there
    out.full = want;
    // Extra textures of a kind Ace doesn't know stay out, and everything else comes along
    std::string left;
    const auto cant = [&](const std::string& s) { if (out.not_whole.empty()) out.not_whole = s; };
    const auto leave = [&](const std::string& s) { left += (left.empty() ? "" : ", ") + s; };
    out.stays.clear();
    const auto lists = [&](Version& v, std::size_t from) {
        Gain got;
        if (!complete(v, out.up, from, false, got)) cant("a list in " + hex(v.id) + " is in an odd order");
        if (got.left_out) leave("extra textures in " + hex(v.id));
        if (got.any()) note("lists in " + hex(v.id));
        return got.any();
    };
    for (auto& v : out.full.versions) lists(v, 0);
    for (auto& v : more) {
        std::size_t from = 0;
        while (from < out.up.size() && !version(out.up[from], v.id)) ++from;
        const bool more_lists = lists(v, from + 1);
        v.own.clear();
        v.color = 0;
        if (const Version& t = *version(out.up[from], v.id); odd(t.extras)) { // the save writer brings it, as it is there
            if (v.files != t.files) cant("extra textures of a kind Ace doesn't know in " + hex(v.id));
            if (more_lists) leave("lists in " + hex(v.id));
            if (v.layer != t.layer) leave("layer in " + hex(v.id));
            out.stays.push_back(v);
        } else out.full.versions.push_back(v);
    }
    if (!whole_) out.not_whole = "that is switched off";
    // the way from before leaves the templates alone, and a template can have an iris too
    if (c.picture && !out.whole()) return why_ = out.not_whole, whole_ ? "Ace can't make a whole copy of these eyes, so they keep their color." : "Another eye color needs \"complete_clothes = on\" in the file ace.ini.";
    if (out.whole()) out.lost = left;
    else if (!farther.empty()) return why_ = "version " + farther + " takes its pictures from a farther template, and not put together by Ace: " + out.not_whole, "This piece would not show any more after loading a save.";
    out.want = std::move(want);
    return {};
}
// Fresh, it has the versions of its original, or those of all templates too, and the same template. A save writes the versions of all templates into it and drops the link
bool Copier::fits(const Piece& p, const Plan& plan) const
{
    const Piece& f = plan.full;
    if (p.pattern != f.pattern || p.palette != f.palette || !std::equal(p.bytes.begin(), p.bytes.begin() + (p.palette ? 3 : 0), f.bytes.begin())) return false;
    // The original can have lost its template since: loaded from a save. The one made before that still has it, and the game may still know it
    const bool all = p.versions.size() == f.versions.size() + (p.link ? 0 : plan.stays.size()); // from a save: those too
    if (p.link && plan.original.link ? p.link != plan.original.link || (!all && p.versions.size() != plan.original.versions.size()) : !all) return false;
    return std::all_of(p.versions.begin(), p.versions.end(), [&](const Version& v) {
        const Version* w = version(f, v.id);
        for (auto& s : plan.stays) if (s.id == v.id) w = &s;
        if (!w || !plan.eyes) return w && w->files == v.files;
        // An original that comes out of a save can lack what only a farther template had, and the one made before that has it. It is the same pair
        for (std::size_t i = 0; i < 4; ++i) if (w->files[i] != v.files[i] && w->files[i] && v.files[i]) return false;
        return v.id != kEyesBase || (w->files[0] == v.files[0] && w->files[1] == v.files[1]);
    });
}
std::string Copier::room(const char* when)
{
    Room r;
    Got g = Got::Moved;
    for (int i = 0; i < 4 && (g == Got::Moved || g == Got::Bad); ++i) g = tables_.room(r);
    if (g != Got::Yes) return why_ = tables_.why() + when, "The game's list of pieces can't be read right now. Try again.";
    if (!r.enough(kRoom)) return why_ = std::to_string(r.count) + " of " + std::to_string(r.capacity) + ", " + std::to_string(r.used) + " of " + std::to_string(r.most) + when, "The game's list of pieces is almost full. Close the game, start it again, then try again.";
    return {};
}
std::string Copier::can(const Choice& c, uint32_t id, const State& mine)
{
    why_.clear();
    if (blocked_) return "An error happened inside the game before. Close the game and start it again.";
    if (!engine_.ready()) return why_ = engine_.why(), "Ace can't use the game's own step for new pieces here.";
    live::PlacesAt places;
    if (n_.memory(places) != live::Memory::Ready) return "Ace can't read the storage places here.";
    if (place_of(mine, id) >= 0) return {};
    if (in(mine, id)) return "An outfit asks for this new piece, but its storage place is gone. Take it off first.";
    Plan p;
    if (std::string no = plan(c, id, p); !no.empty()) return no;
    Piece there;
    const Got known = piece(id, there);
    if (known != Got::Yes && known != Got::No) return why_ = tables_.why(), "The game's list of pieces can't be read right now. Try again.";
    if (known == Got::Yes) return fits(there, p) ? "" : (why_ = hex(id) + " differs in: " + difference(there, p.want), "The game already knows another piece under this number. Pick another pattern or color.");
    if (!p.whole() && place_of(mine, c.original) >= 0) return "The piece itself is in a storage place, and the game keeps no second copy. Take it off and free its place first.";
    return room("");
}

// ---- the proven way: write into the game's fresh copy ----------------------------------------------------------------------
// The game can empty a place by itself (02F1F6C0). Then its memory is somebody else's: looked at before every single write
bool Copier::still_there(const Job& j, uint32_t id)
{
    std::array<uint8_t, kHead> now{}, want = j.head;
    std::memcpy(want.data(), &id, 4);
    return place_at(j.who, j.place) == j.at && n_.read_memory(j.at, now.data(), kHead) && now == want;
}
bool Copier::put(Job& j, std::size_t i)
{
    const Job::Write& w = j.writes[i];
    const auto no = [&](const char* why) { why_ = std::string(w.what) + " " + why; return false; };
    uint64_t is = 0;
    if (!n_.read_memory(w.at, &is, w.bytes)) return no("can't be read");
    if (is != w.was) return no("is not what it was");
    if (!still_there(j, j.was)) return no("not written: the place has changed"); // last: numbers that were 0 look the same in an emptied place
    j.touched = true;
    if (!n_.write_memory(w.at, &w.now, w.bytes)) return no("can't be written");
    is = 0;
    if (!n_.read_memory(w.at, &is, w.bytes) || is != w.now) return no("read back wrong");
    return true;
}
bool Copier::list_writes(Job& j, const Piece& copy)
{
    std::memcpy(j.head.data(), copy.raw.bytes.data(), kHead);
    uint64_t versions = 0;
    std::memcpy(&versions, copy.raw.bytes.data() + 0x10, 8);
    return versions || copy.versions.empty();
}
// The number of the piece last: a save made in between holds the original, never the new piece half done
bool Copier::write_all(Job& j)
{
    j.whole = false;
    for (std::size_t i = 0; i < j.writes.size(); ++i) if (!put(j, i)) return false;
    return j.whole = true;
}
// Only plain reads and writes, also when the game's lock is taken. True: they are back
bool Copier::old_values(const Job& j)
{
    for (int tries = 0; tries < 3; ++tries) {
        uint32_t id = 0;
        if (place_at(j.who, j.place) != j.at || !n_.read_memory(j.at, &id, 4)) continue;
        if ((id != j.id && id != j.was) || !still_there(j, id)) return false; // not ours any more
        if (id != j.was && !n_.write_memory(j.at, &j.was, 4)) continue; // first of all: the rest only when that is done
        if (!n_.read_memory(j.at, &id, 4) || id != j.was) continue;
        bool good = true;
        for (std::size_t i = j.writes.size() - 1; i-- > 0 && good;) {
            const Job::Write& w = j.writes[i];
            uint64_t is = 0;
            good = still_there(j, j.was) && n_.write_memory(w.at, &w.was, w.bytes) && n_.read_memory(w.at, &is, w.bytes) && is == w.was;
        }
        if (good) return true;
    }
    return false;
}
// Done: the place is empty again, or the game has put something of its own there
Copier::Back Copier::take_back(Job& j)
{
    if (!j.stored) return Back::Done;
    if (j.tried && !j.added) { Piece p; j.added = j.known || piece(j.id, p) != Got::No; }
    for (int i = 0; i < 4; ++i) {
        const auto id = stored(j.who, j.place);
        if (!id) continue;
        if (!*id || (*id != j.id && *id != j.was)) break;
        if (live_.saving()) { // a whole piece may stay there that long. A half one may not
            if (j.touched && !j.whole) j.whole = old_values(j);
            return Back::Later;
        }
        // Emptying a place lets go of the piece whose number stands in it. If the new one never got into the list, the old number has to be there
        if (!j.added && j.touched) {
            j.whole = old_values(j);
            if (const auto now = stored(j.who, j.place); !now || (*now && *now != j.was)) continue;
        }
        n_.mine(j.was, j.id);
        n_.tell(live::n::kClearStored, live::hash_of(j.who), j.place);
        if (n_.refused() == LastLook::No::Saving) return Back::Later;
    }
    const auto left = stored(j.who, j.place);
    if (!left || *left == j.id || *left == j.was) return why_ += "; the place could not be emptied", Back::Failed;
    if (j.known) return Back::Done;
    Piece gone;
    if (const Got g = piece(j.id, gone); g != Got::No) say("maker: the place is empty, " + std::string(g == Got::Yes ? "and the game keeps the new piece in its list until it is closed. No save has it" : "but the game's list can't be read: " + tables_.why()));
    return Back::Done;
}
Outcome Copier::undone(Job& j, const std::string& text)
{
    say("maker: " + text + " (" + why_ + "). Taking it back");
    j.out = false;
    j.text = text;
    return settle(j);
}
Outcome Copier::settle(Job& j)
{
    const Back b = take_back(j);
    if (b == Back::Later) {
        if (!j.told) say("maker: the game is saving. The rest is done right after that");
        j.told = true;
        return {End::Later, "The game is saving. Ace goes on right after that."};
    }
    if (b == Back::Failed && j.out) return {End::NotStarted, "The game did not empty the storage place."}; // it is in there as before, whole
    if (b == Back::Failed) {
        say("maker: NOT everything is as before" + why_);
        return {End::Broken, (j.text.empty() ? "" : j.text + " ") + "A storage place could not be emptied." + kDontSave};
    }
    if (j.out) return {End::Done, "The storage place is empty again.", j.place};
    return {End::TakenBack, j.text, -1, j.saving};
}
Outcome Copier::go_on(bool last)
{
    if (!job_) return {End::NotStarted, "There is nothing left to do."};
    Outcome o{End::Broken, std::string("The computer has no memory left.") + kDontSave};
    try { o = settle(*job_); } catch (...) {}
    if (o.end == End::Later) {
        if (!last) return o;
        say("maker: the game does not stop saving");
        if (!half()) { job_.reset(); return {End::NotStarted, "The game does not stop saving."}; }
        o = {End::Broken, std::string("The game does not stop saving, so Ace could not empty a storage place.") + kDontSave};
    }
    job_.reset();
    return o;
}

// ---- making it -------------------------------------------------------------------------------------------------------
Outcome Copier::make(Who who, const Choice& c, uint32_t id)
{
    if (job_) return {End::NotStarted, "Ace has to finish something else first."};
    Outcome o;
    try {
        job_ = std::make_unique<Job>();
        job_->who = who; job_->id = id; job_->was = c.original;
        o = run(*job_, c);
    } catch (...) { // no memory
        why_ = "out of memory";
        if (!job_ || !job_->stored) o = {End::NotStarted, "The computer has no memory left."};
        else {
            o = {End::Broken, std::string("The computer has no memory left.") + kDontSave};
            try { o = undone(*job_, "The computer has no memory left."); } catch (...) {}
        }
    }
    if (o.end != End::Later) job_.reset();
    return o;
}
bool Copier::store(Job& j, uint32_t kit)
{
    n_.mine(j.was, j.id);
    j.stored = true; // also when the answer gets lost
    if (n_.ask<bool>(live::n::kStore, live::hash_of(j.who), kit, j.place).value_or(false)) return true;
    why_ = "the game said no";
    if (n_.refused() == LastLook::No::None) return false;
    const auto is = stored(j.who, j.place);
    if (is && *is != kit) j.stored = false; // LastLook did not call
    j.saving = n_.refused() == LastLook::No::Saving;
    why_ = j.saving ? "a save has begun" : "the place is not empty any more";
    return false;
}
// The game's list has the new piece: its own native copies it into the place. Nothing is written
std::optional<Outcome> Copier::store_known(Job& j)
{
    j.was = j.id;
    j.added = j.known = true;
    if (!store(j, j.id)) return j.stored ? undone(j, "The game did not store the piece.") : Outcome{End::NotStarted, j.saving ? "The game is saving." : "The storage places have just changed. Try again.", -1, j.saving};
    j.at = place_at(j.who, j.place);
    Piece listed, copy;
    if (piece(j.id, listed) != Got::Yes || !j.at || piece_at(j.at, j.id, copy) != Got::Yes) { why_ = tables_.why(); return undone(j, "The stored piece can't be read."); }
    // After a load it can have extra textures of a kind Ace doesn't know, from a template. The game copies them itself
    if (const std::string d = difference(copy, listed); !d.empty() && !(odd_extras(listed) && copy == listed)) { why_ = "differs in: " + d; return undone(j, "The stored piece is not a true copy."); }
    say("maker: stored " + hex(j.id) + " in place " + std::to_string(j.place));
    return {};
}
// Hands a whole piece to the game's add step and looks for it in the list
std::optional<Outcome> Copier::add(Job& j, uint64_t at, const Piece& want)
{
    if (const std::string no = room(" before the add step"); !no.empty()) return undone(j, no);
    if (live_.saving()) { why_ = "a save has begun"; j.saving = true; return undone(j, "The game is saving."); }
    say("maker: calling the add step for " + hex(j.id)); // the last line in the log if the game dies in there
    const Added r = engine_.add(at);
    if (r == Added::Fault) {
        blocked_ = true;
        const bool back = !j.stored || old_values(j);
        uint64_t lock = 0; // the upper half is the thread that holds it, all ones: nobody
        const bool can_tell = n_.read_memory(engine_.addresses().lock, &lock, 8), free = can_tell && lock >> 32 == 0xFFFF'FFFF;
        say("maker: ERROR INSIDE THE ADD STEP. Nothing is changed any more. " + engine_.why() + ". " + (j.stored ? "The old values are " + std::string(back ? "back" : "NOT back") + " in place " + std::to_string(j.place) + ". " : "No place was touched. ")
            + "The game's lock " + (free ? "is free" : !can_tell ? "can't be read" : "IS STILL TAKEN: " + hex(lock, 16)));
        return Outcome{End::Broken, std::string("An error happened inside the game. Ace makes no new pieces until the game is started again.") + (free ? "" : " The game may freeze now. Then close it with the Task Manager.") + kDontSave};
    }
    if (r != Added::Yes) { why_ = r == Added::Refused ? engine_.why() : "it said no"; return undone(j, "The game did not take the new piece."); }
    j.tried = true;
    Piece listed;
    const Got in_list = piece(j.id, listed);
    if (in_list == Got::No) { why_ = "not in the list after the add step"; return undone(j, "The game did not take the new piece."); }
    if (in_list != Got::Yes) { why_ = tables_.why(); return undone(j, "The game's list can't be read after the add step."); }
    if (const std::string x = difference(listed, want); !x.empty()) { why_ = "differs in: " + x; return undone(j, "The game's copy of the new piece is wrong."); }
    return {};
}
Outcome Copier::run(Job& j, const Choice& c)
{
    const auto no = [&](const std::string& text) { say("maker: not started: " + text + (why_.empty() ? "" : " (" + why_ + ")")); return Outcome{End::NotStarted, text}; };
    why_.clear();
    if (!live_.ready(j.who)) return no(live_.why_not(j.who));
    if (live_.saving()) return {End::NotStarted, "The game is saving.", -1, true};
    State mine;
    if (!live_.look_at(j.who, mine)) return why_ = live_.trouble(), no("The outfits can't be read. Wait a moment, then try again.");
    if (std::count(mine.places.begin(), mine.places.end(), 0u) == kPlaces && mine.records.empty()) return no("The storage places look empty, all of them. Wait a moment, then try again.");
    if (const int there = place_of(mine, j.id); there >= 0) {
        if (const std::string other = other_inside(j.who, there, j.id, c); !other.empty()) return no(other);
        return {End::Done, "It is stored already.", there};
    }
    if (const std::string text = can(c, j.id, mine); !text.empty()) return no(text);
    j.place = free_place(mine);
    if (j.place < 0) return no("There is no free storage place.");
    if (stored(j.who, j.place) != 0u) return no("The storage places can't be read right now. Try again.");
    Plan p;
    if (const std::string text = plan(c, j.id, p); !text.empty()) return no(text);
    Piece there;
    const Got known = piece(j.id, there); // can() has compared it
    if (known != Got::Yes && known != Got::No) return why_ = tables_.why(), no("The game's list of pieces can't be read right now. Try again.");
    const std::string differs = known == Got::Yes && p.whole() ? difference(there, p.full) : std::string();
    say("maker: " + hex(c.original) + " with " + (c.picture ? "iris " + hex(c.picture, 16) : c.pattern ? "pattern " + hex(c.pattern) + " instead of " + hex(p.original.pattern) : "palette " + hex(c.palette) + " " + std::to_string(c.numbers[0]) + " " + std::to_string(c.numbers[1]) + " " + std::to_string(c.numbers[2]))
        + " becomes " + hex(j.id) + " in place " + std::to_string(j.place) + (known == Got::Yes ? ", known to the game already" + (differs.empty() ? "" : ", which keeps it as it is. It differs in: " + differs) : p.whole() ? ", put together by Ace" : whole_ ? ", the old way: " + p.not_whole : "") + (p.lost.empty() ? "" : ". A save will lack: " + p.lost));

    // ---- from here on something is changed ----
    if (known == Got::Yes) { if (auto o = store_known(j)) return *o; }
    else if (p.whole()) {
        const OwnCopy mine_own(p.full, engine_.addresses());
        if (auto o = add(j, mine_own.at(), p.full)) return *o;
        if (auto o = store_known(j)) return *o;
    } else {
        if (!store(j, c.original)) return j.stored ? undone(j, "The game did not store the piece.") : Outcome{End::NotStarted, j.saving ? "The game is saving." : "The storage places have just changed. Try again.", -1, j.saving};
        j.at = place_at(j.who, j.place);
        Piece copy;
        if (!j.at || piece_at(j.at, c.original, copy) != Got::Yes) { why_ = j.at ? tables_.why() : "the place was not found"; return undone(j, "The stored piece can't be read."); }
        std::string d = difference(copy, p.original);
        if (!list_writes(j, copy)) d = "head";
        if (!d.empty()) { why_ = "differs in: " + d; return undone(j, "The stored piece is not a true copy."); }
        uint64_t versions = 0;
        std::memcpy(&versions, j.head.data() + 0x10, 8);
        const auto write = [&](uint64_t at, auto was, auto now, const char* what) { if (was != now) j.writes.push_back({at, static_cast<uint32_t>(sizeof was), was, now, what}); };
        for (std::size_t i = 0; i < copy.versions.size(); ++i) {
            const Version &a = copy.versions[i], &b = p.want.versions[i];
            const uint64_t at = versions + i * kVersionBytes;
            for (std::size_t f = 0; f < 4; ++f) write(at + kFiles + 8 * f, a.files[f], b.files[f], "a file");
            write(at + kLayer, a.layer, b.layer, "a layer");
            write(at + kColor, a.color, b.color, "an average color");
        }
        write(j.at + kCategory, copy.category, p.want.category, "the category");
        write(j.at + kPattern, copy.pattern, p.want.pattern, "the pattern");
        write(j.at + kNumbers, word(copy.bytes), word(p.want.bytes), "the three numbers"); // before the palette: without one they mean nothing
        write(j.at + kPalette, copy.palette, p.want.palette, "the palette");
        write(j.at, copy.id, p.want.id, "the number of the piece");
        if (live_.saving()) { why_ = "a save has begun"; j.saving = true; return undone(j, "The game is saving."); }
        if (!write_all(j)) return undone(j, "Writing went wrong.");
        Piece now;
        if (piece_at(j.at, j.id, now) != Got::Yes) { why_ = tables_.why(); return undone(j, "The new piece can't be read back."); }
        if (const std::string x = difference(now, p.want); !x.empty()) { why_ = "differs in: " + x; return undone(j, "A value read back wrong."); }
        if (!still_there(j, j.id)) { why_ = "the place changed before the add step"; return undone(j, "The storage place changed."); }
        if (auto o = add(j, j.at, p.want)) return *o;
    }
    if (stored(j.who, j.place) != j.id) { why_ = "the place has changed at the end"; return undone(j, "The storage place changed."); }
    say("maker: " + hex(j.id) + " is in place " + std::to_string(j.place) + " and in the game's list, the same in everything");
    return {End::Done, "The new piece is made.", j.place, false, true};
}

bool Copier::gone(Who who, int place, uint32_t id) { const auto is = stored(who, place); return is && *is != id; }
Outcome Copier::take_out(Who who, int place, uint32_t id)
{
    if (job_) return {End::NotStarted, "Ace has to finish something else first."};
    if (blocked_) return {End::NotStarted, "An error happened inside the game before. Close the game without saving."};
    if (!live_.ready(who)) return {End::NotStarted, live_.why_not(who)};
    if (live_.saving()) return {End::NotStarted, "The game is saving.", -1, true};
    const auto there = place < 2 || place > 21 ? std::optional(0u) : stored(who, place);
    if (!there) return {End::NotStarted, "This storage place can't be read right now. Try again."};
    if (*there != id) return {End::NotStarted, "The piece is not in that storage place any more."};
    why_.clear();
    job_ = std::make_unique<Job>();
    Job& j = *job_;
    j.who = who; j.place = place; j.was = j.id = id;
    j.stored = j.added = j.known = j.out = true; // the game may go on holding it: it counts a stored piece twice after a start
    j.at = place_at(who, place);
    Outcome o = settle(j);
    if (o.end != End::Later) job_.reset();
    return o;
}

std::string Copier::wrong_with(Who who, int place, uint32_t id, const Choice& c)
{
    Piece in_place, listed;
    if (stored(who, place) != id) return "it is not in place " + std::to_string(place);
    if (!stored_piece(who, place, id, in_place)) return "the place can't be read";
    if (c.pattern && in_place.pattern != c.pattern) return "the pattern is " + hex(in_place.pattern);
    if (c.palette && (in_place.palette != c.palette || !std::equal(c.numbers.begin(), c.numbers.end(), in_place.bytes.begin()))) return "the colors are others";
    const auto other_iris = [&](const Piece& p) { const Version* v = c.picture ? version(p, kEyesBase) : nullptr; return v && v->files[1] != c.picture; };
    if (c.picture && (!version(in_place, kEyesBase) || other_iris(in_place))) return "the iris is another one";
    if (const Got g = piece(id, listed); g != Got::Yes) return g == Got::No ? "the game's list does not have it" : "the game's list can't be read";
    if (listed.pattern != in_place.pattern || listed.palette != in_place.palette || listed.bytes != in_place.bytes || other_iris(listed)) return "the game's list has another one";
    const auto is = live_.stored_piece(who, place, {id});
    return is == Stored::WontShow || is == Stored::Unreadable ? "a part of it is missing" : "";
}
std::string Copier::other_inside(Who who, int place, uint32_t id, const Choice& c)
{
    Piece in_place, listed;
    if (stored(who, place) != id || !stored_piece(who, place, id, in_place)) return why_ = tables_.why(), "This storage place can't be read right now. Try again.";
    if (const Got g = piece(id, listed); g != Got::Yes && g != Got::No) return why_ = tables_.why(), "The game's list of pieces can't be read right now. Try again.";
    std::string bad = wrong_with(who, place, id, c);
    Plan p;
    if (bad.empty() && live_.loaded({c.original}) && (!c.lender || live_.loaded({c.lender})) && plan(c, id, p).empty())
        for (auto& v : in_place.versions) {
            const Version* w = version(p.full, v.id);
            for (auto& s : p.stays) if (s.id == v.id) w = &s;
            if (w && w->files[0] && v.files[0] && w->files[0] != v.files[0]) bad = "version " + hex(v.id) + " has another shape";
            else if (w && c.picture && w->files[1] && v.files[1] && w->files[1] != v.files[1]) bad = "version " + hex(v.id) + " has another iris";
        }
    if (bad.empty()) return {};
    why_ = hex(id) + " in place " + std::to_string(place) + ": " + bad;
    return "What is stored under the number of this new piece is something else, or not whole. Pick another pattern or color.";
}
} // namespace ace::maker

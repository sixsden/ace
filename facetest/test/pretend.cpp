#include "pretend.hpp"
#include <algorithm>
#include <bit>
#include <cstring>

namespace pretend {
namespace {
constexpr uint32_t kCharacter = 0x4F31C2D3, kWardrobe = 0x350BCC77, kWardrobeSlot = 0x3DABBFA7;
constexpr uint64_t kPed[2]{0x2A, 0x2B}, kPedHigh = 7, kAppearanceBit = uint64_t{1} << 48;
int at(Who w) { return static_cast<int>(w); }
int who_of(uint64_t hash) { return hash == 0xD058819F ? 0 : hash == 0x072B3FF4 ? 1 : -1; }
const std::vector<const Person*>& of_model(uint64_t model)
{
    static const auto all = [] { std::map<uint64_t, std::vector<const Person*>> m; for (auto& p : ace::swap::people()) if (p.model_key) m[p.model_key].push_back(&p); for (auto& p : ace::swap::only_wearers()) m[p.model_key].push_back(&p); return m; }();
    static const std::vector<const Person*> none;
    const auto i = all.find(model);
    return i == all.end() ? none : i->second;
}
void add_all(std::set<uint32_t>& to, const KitList& l) { for (Kit k : l) to.insert(k.id); }
bool allowed_while_loading(uint64_t h) { return h == n::kPlayerCharacter || h == n::kPlayerPed || h == n::kLoadingScreen || h == n::kFadedOut || h == n::kFadingOut || h == n::kReleaseList || h == n::kReleaseRequest || h == n::kRecordHandle; }
bool of_a_person(uint64_t h) { return h == n::kExists || h == n::kCopyPed || h == n::kFreeze || h == n::kVisible || h == n::kNoCollision || h == n::kInvincible || h == n::kDeleteLater || h == n::kCoords || h == n::kInventoryOf || h == n::kApply; }
bool of_vise(uint64_t h) { return h == n::kListItem || h == n::kLoadList || h == n::kModelOutfit; }
} // namespace

bool is_write(uint64_t h) { return h == n::kStore || h == n::kClearStored || h == n::kCopyToRecord || h == n::kSetActive || h == n::kApply || h == n::kWardrobeAdd || h == n::kRemoveRow || h == n::kTakeOut; }
bool same_set(KitList a, KitList b)
{
    auto less = [](Kit x, Kit y) { return x.id != y.id ? x.id < y.id : x.state < y.state; };
    std::sort(a.begin(), a.end(), less); std::sort(b.begin(), b.end(), less);
    return a == b;
}
bool same(const State& a, const State& b)
{
    if (a.places != b.places || a.active != b.active || a.last != b.last || a.records.size() != b.records.size()) return false;
    for (auto& r : a.records) { const Record* o = b.find(r.slot); if (!o || o->kits != r.kits) return false; }
    return true;
}

World::World()
{
    for (Who w : {Who::Lucia, Who::Jason}) {
        Character& c = chars[at(w)];
        for (uint32_t slot : ace::live::record_slots()) { c.records[slot] = -1; record(w, slot); } // all there, as in every log of the real game
        const Person& own = own_look(w);
        KitList look = kits(own.face);
        for (auto* l : {&own.hair, &own.body}) for (Kit k : kits(*l)) look.push_back(k);
        for (uint32_t slot : {0x2750d0b2u, kBaseLook, 0xa714bf1au}) record(w, slot) = look;
        record(w, kWornRecord) = {{0x11111111}, {0x22222222, 0x1e2f0834}, {0x33333333}};
        record(w, 0xfefd631d) = {{0x44444444}, {0x55555555}};
        c.places[1] = 0x66666666;       // glasses being worn
        c.places[12] = w == Who::Lucia ? 0x77777777 : 0x88888888; // a hat on the wheel
        bodies[at(w)] = look;
        for (Kit k : record(w, kWornRecord)) bodies[at(w)].push_back(k);
    }
    // the wardrobe: both characters under one root
    uint64_t g = 1000;
    root = {g++, 0x48C58E62, 1, {}};
    for (Who w : {Who::Jason, Who::Lucia}) {
        Row person{g++, kCharacter, w == Who::Jason ? 0xD07C7F8Du : 0xDEA71BFAu, {}};
        person.kids.push_back({g++, 0x7A2BBA25, 5, {{g++, 0x111, 6, {}}}});
        Row box{g++, kWardrobe, kWardrobeSlot, {}};
        box.kids.push_back({g++, w == Who::Jason ? 0x28B9713Fu : 0xF31883A7u, 9, {}});
        for (uint32_t i = 0; i < 40; ++i) box.kids.push_back({g++, 0x9000 + i, 0x700 + i % 5, i == 7 ? std::vector<Row>{{g++, 0x222, 8, {}}} : std::vector<Row>{}});
        box.kids.push_back({g++, w == Who::Jason ? 0x02b84ee8u : 0x02b84ee7u, kHairRowSlot, {}});
        box.kids.push_back({g++, 0x9999, 0x1EEEB258, {}});
        person.kids.push_back(std::move(box));
        root.kids.push_back(std::move(person));
    }
    last_save = save();
}

void World::lose_lists()
{
    for (auto& c : chars) for (auto& [slot, h] : c.records) if (h != -1 && slot != 0x13cbed55 && lists.at(h).kits.empty()) { lists.erase(h); h = -1; }
    last_save = save();
}
void World::session_over() { if (!gives_back) for (auto& c : chars) for (uint32_t k : c.places) if (k) counted.insert(k); }

// ---- the pieces themselves -------------------------------------------------------------------------------------------
namespace {
constexpr uint32_t kKeys[]{0x00000007, 0x072B3FF4, 0x5E5E5E5E, 0xD058819F, 0xFFFFFFFE}; // sorted; two of them are ours
constexpr uint32_t kEntry = 0x948;
int entry_of(int w) { return w == 0 ? 3 : 1; }
}
Kin World::kin(uint32_t k)
{
    for (Who w : {Who::Lucia, Who::Jason}) switch (role_of(w, k)) {
    case Role::Eyes: case Role::Teeth: return Kin::Eyes;
    case Role::Head: case Role::Lashes: case Role::Brows: return Kin::Skin;
    case Role::Hair: return Kin::Whole;
    case Role::HairColour: case Role::Overlay: case Role::Complexion: case Role::Decal: case Role::Tattoo: case Role::BodyDecal: case Role::SkinSet: return Kin::Flat;
    default: break;
    }
    return k % 2 ? Kin::Skin : Kin::Whole;
}
void World::notice(uint32_t k)
{
    const auto b = in_catalogue.find(k);
    const auto p = put_there.find(k);
    if (b == in_catalogue.end() || !b->second || p == put_there.end()) return;
    const Def there = mem.read(b->second), was = p->second;
    if (there == was) return;
    p->second = there;
    filled_in[k] = there;
    Def same = there; // only versions may differ, only where there was nothing, only by what is found further along
    same.vers = was.vers;
    bool good = same == was && there.vers.size() == was.vers.size();
    for (std::size_t i = 0; good && i < was.vers.size(); ++i) {
        const Ver &a = was.vers[i], &n = there.vers[i];
        Ver far;
        std::set<uint32_t> seen{k};
        for (uint32_t up = was.link; up && seen.insert(up).second;) {
            const Def x = catalogue_def(up);
            if (const Ver* v = x.find(a.id)) {
                if (!far.shape) far.shape = v->shape;
                if (!far.tex_a) far.tex_a = v->tex_a;
                if (!far.tex_b) far.tex_b = v->tex_b;
                if (!far.material) far.material = v->material;
                if (!far.layer) far.layer = v->layer;
            }
            up = x.link;
        }
        const auto fine = [](uint64_t before, uint64_t now, uint64_t found) { return now == before || (!before && now == found); };
        good = a.id == n.id && a.links == n.links && a.masks == n.masks && fine(a.shape, n.shape, far.shape) && fine(a.tex_a, n.tex_a, far.tex_a) && fine(a.tex_b, n.tex_b, far.tex_b) && fine(a.material, n.material, far.material)
            && fine(a.layer, n.layer, far.layer) && a.flags == n.flags;
    }
    if (!good) oops("changed what the game finds for a piece of somebody else");
}
Def World::catalogue_def(uint32_t k)
{
    notice(k);
    const Def d = from_the_files(k);
    if (const auto f = filled_in.find(k); d.id && f != filled_in.end()) return f->second;
    return d;
}
Def World::from_the_files(uint32_t k)
{
    if (template_gone.contains(k)) return {};
    if (const auto o = odd_defs.find(k); o != odd_defs.end()) return o->second;
    if (known(k)) {
        if (const auto f = from_save.find(k); f != from_save.end()) return f->second;
        return from_files(k, kin(k));
    }
    // a template is there as long as a piece that needs it
    const auto needs = [&](uint32_t piece) { std::vector<Def> t; if (!known(piece) || from_save.contains(piece)) return Def{}; from_files(piece, kin(piece), &t); for (auto& d : t) if (d.id == k) return d; return Def{}; };
    for (uint32_t piece : {0x39c2df7au, k ^ 0x5A5A5A5A, k ^ 0xA5A5A5A5}) if (Def d = needs(piece); d.id == k) return d;
    return {};
}
void World::sync_places()
{
    if (!templates) return;
    if (!table) {
        table_pointer = mem.take(8); count_at = mem.take(8);
        table = mem.take(kEntry * std::size(kKeys));
        Memory::put(table_pointer, table); Memory::put(count_at, static_cast<uint16_t>(std::size(kKeys)));
        for (uint32_t i = 0; i < std::size(kKeys); ++i) Memory::put(table + uint64_t{i} * kEntry, kKeys[i]);
    }
    for (int w = 0; w < 2; ++w) for (int i = 0; i < kPlaces; ++i) {
        const uint64_t at = table + static_cast<uint64_t>(entry_of(w)) * kEntry + 0x68 + static_cast<uint64_t>(i) * 0x58;
        const uint32_t want = chars[w].places[static_cast<std::size_t>(i)];
        if (Memory::get<uint32_t>(at) == want) continue;
        if (!want) { mem.empty(at); continue; }
        Def d = from_files(want, kin(want)); // set by a test, or by the game itself long ago: whole
        d.link = 0;
        if (d.vers.empty() || (d.vers[0].shape && !d.vers[0].tex_a)) d = from_files(want, Kin::Whole);
        mem.write(at, d);
    }
}
uint64_t World::place_address(Who w, int place) { sync_places(); return table + static_cast<uint64_t>(entry_of(at(w))) * kEntry + 0x68 + static_cast<uint64_t>(place) * 0x58; }
Def World::stored_def(Who w, int place) { return mem.read(place_address(w, place)); }
void World::set_stored_def(Who w, int place, const Def& d) { chars[at(w)].places[static_cast<std::size_t>(place)] = d.id; mem.write(place_address(w, place), d); }
// The save writer: a copy of the place, whole versions it lacks from the templates as they stand there, and no link.
Def World::written(Who w, int place)
{
    Def d = stored_def(w, place);
    std::set<uint32_t> once{d.id};
    for (uint32_t link = d.link; link && once.insert(link).second;) {
        const Def t = catalogue_def(link);
        for (auto& v : t.vers) if (!d.find(v.id)) d.vers.push_back(v);
        link = t.link;
    }
    d.link = 0;
    return d;
}
bool World::draws(uint32_t k)
{
    if (undrawn.contains(k)) return false;
    if (!templates || !from_save.contains(k)) return true;
    const Def& d = from_save.at(k);
    const Ver* v = d.find(kBase);
    return !v || !v->shape || v->tex_a || v->tex_b || v->material;
}
void World::forget() { std::erase_if(from_save, [&](auto& f) { return !known(f.first); }); std::erase_if(filled_in, [&](auto& f) { return !from_the_files(f.first).id; }); }

ace::live::Memory World::memory(ace::live::PlacesAt& to)
{
    if (!templates) return ace::live::Memory::None;
    sync_places();
    to = {table_pointer, count_at};
    return memory_off ? ace::live::Memory::Refused : ace::live::Memory::Ready;
}
uint64_t World::definition(uint32_t kit)
{
    if (memory_watch) memory_watch('l', kit, 0);
    ++lookups;
    if (memory_off) { oops("looked a piece up in another game build"); return 0; }
    if (loading) oops("looked a piece up while loading");
    if (fail_lookup >= 0 && fail_lookup-- == 0) return 0;
    const Def d = catalogue_def(kit);
    uint64_t& now_at = in_catalogue[kit];
    if (d.id && now_at && !catalogue_moves && mem.read(now_at) == d) return now_at;
    if (now_at) { old_blocks.push_back(now_at); now_at = 0; put_there.erase(kit); }
    if (old_blocks.size() > 8) { mem.empty(old_blocks.front()); mem.give(old_blocks.front()); old_blocks.erase(old_blocks.begin()); }
    if (!d.id) return 0;
    now_at = mem.take(0x58);
    mem.write(now_at, d);
    put_there[kit] = d;
    return now_at;
}
bool World::read_memory(uint64_t a, void* to, uint32_t bytes)
{
    if (memory_watch) memory_watch('r', a, bytes);
    ++reads;
    if (memory_off) { oops("read memory in another game build"); return false; }
    if (loading) oops("read memory while loading");
    if (fail_read >= 0 && fail_read-- == 0) return false;
    if (!mem.has(a, bytes)) { oops("read memory that is not there"); return false; }
    std::memcpy(to, reinterpret_cast<const void*>(static_cast<uintptr_t>(a)), bytes);
    return true;
}
// The game's list belongs to everybody. The one thing allowed there: a zero of a version that the save will take, in a template
// of a piece in one of her places, gets the value that everybody finds further along anyway
bool World::may_fill(uint64_t a, uint64_t value, uint32_t bytes, uint32_t& into)
{
    for (int i = 0; i < kPlaces; ++i) {
        const Def stored = stored_def(who, i);
        std::set<uint32_t> nearer;
        for (auto& v : stored.vers) nearer.insert(v.id);
        std::set<uint32_t> once{stored.id};
        for (uint32_t id = stored.link; stored.id && id && once.insert(id).second;) {
            const Def t = catalogue_def(id);
            const uint64_t block = in_catalogue[id], vers = block ? Memory::get<uint64_t>(block + 0x10) : 0;
            if (vers && a >= vers && a < vers + uint64_t{mem.versions(block, vers)} * 0xB8) {
                const uint64_t o = (a - vers) % 0xB8;
                const uint32_t version = Memory::get<uint32_t>(a - o);
                if (nearer.contains(version)) { oops("filled in a version that no save takes from there"); return false; }
                uint64_t found = 0;
                std::set<uint32_t> seen{id};
                for (uint32_t up = t.link; up && seen.insert(up).second;) {
                    const Def x = catalogue_def(up);
                    if (const Ver* v = x.find(version)) {
                        const uint64_t there = o == 0x04 ? v->flags : o == 0x08 ? v->shape : o == 0x10 ? v->tex_a : o == 0x18 ? v->tex_b : o == 0x20 ? v->material : o == 0x40 ? v->layer : 0;
                        if (!found) found = there;
                    }
                    up = x.link;
                }
                if (o == 0x04) { oops("wrote flags into a template"); return false; }
                const bool size = o == 0x40 ? bytes == 4 : bytes == 8;
                if (!size || !found || found != value) { oops("changed what the game finds for a piece of somebody else"); return false; }
                into = id;
                return true;
            }
            for (auto& v : t.vers) nearer.insert(v.id);
            id = t.link;
        }
    }
    return false;
}
bool World::write_memory(uint64_t a, const void* from, uint32_t bytes)
{
    if (memory_watch) memory_watch('w', a, bytes);
    ++memory_writes;
    if (memory_off) { oops("wrote memory in another game build"); return false; }
    if (now < saving_until) oops("wrote memory while the game was saving");
    if ((bytes != 1 && bytes != 4 && bytes != 8) || a % bytes) oops("wrote memory with an odd size");
    // only empty values inside the stored pieces of the person who is played, and never what holds them together
    bool fine = false;
    uint32_t into = 0;
    uint64_t old = 0;
    if (mem.has(a, bytes)) std::memcpy(&old, reinterpret_cast<const void*>(static_cast<uintptr_t>(a)), bytes);
    for (int i = 0; i < kPlaces && mem.has(a, bytes); ++i) {
        const uint64_t place = place_address(who, i), vers = Memory::get<uint64_t>(place + 0x10);
        const uint32_t n = mem.versions(place, vers);
        if ((a >= place && a < place + 0x58) || (vers && a >= vers && a < vers + uint64_t{n} * 0xB8)) into = Memory::get<uint32_t>(place);
        if (a >= place + 0x18 && a + bytes <= place + 0x28) fine = true;
        if (vers && a >= vers && a < vers + uint64_t{n} * 0xB8) { const uint64_t o = (a - vers) % 0xB8; fine = (o == 0x04 && bytes == 4) || ((o == 0x08 || o == 0x10 || o == 0x18 || o == 0x20) && bytes == 8) || (o == 0x40 && bytes == 4); }
    }
    uint64_t wanted = 0;
    std::memcpy(&wanted, from, bytes);
    uint32_t in_template = 0;
    if (!fine && may_fill(a, wanted, bytes, in_template)) { fine = true; into = in_template; }
    if (!fine) { oops("wrote memory it may not write"); return false; }
    const auto colour_of_nothing = [&] { // the one thing that may be overwritten: colours without a palette
        for (int i = 0; i < kPlaces; ++i) if (const uint64_t place = place_address(who, i); a >= place + 0x20 && a + bytes <= place + 0x23) return !Memory::get<uint32_t>(place + 0x1C);
        return false;
    };
    if (old && !colour_of_nothing()) oops("overwrote a value that was there");
    if (fail_write >= 0 && fail_write-- == 0) return false;
    ++wrote_into[into];
    std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(a)), from, bytes);
    if (in_template) notice(in_template);
    if (empty_soon >= 0) { chars[at(who)].places[static_cast<std::size_t>(empty_soon)] = 0; empty_soon = -1; sync_places(); }
    return true;
}

bool World::plain(uint32_t k) const
{
    if ((k & 0xffff) == k >> 16) return true; // the test's own clothes, 11111111
    thread_local std::map<uint32_t, bool> always; // the parts of the test run side by side
    const auto [i, fresh] = always.try_emplace(k);
    if (fresh) {
        bool in_data = false, person = false, free = true;
        for (Who w : {Who::Lucia, Who::Jason}) {
            if (is_own(w, k)) in_data = true;
            if (!people_with_kit(w, k).empty()) { person = true; free = free && !needs_place(w, k); }
        }
        // the character's own pieces, and what the item list knows
        i->second = in_data || (person && free);
    }
    return i->second;
}
bool World::known(uint32_t k) const
{
    if (lingering.contains(k)) return true;
    return kept(k);
}
// Seen in the real game: a piece whose outfit was let go of still goes into a list, and is gone from the
// person a second later, although the list is still held
bool World::kept(uint32_t k) const
{
    if (plain(k) || resident.contains(k) || pinned.contains(k) || counted.contains(k)) return true;
    for (auto& c : chars) if (std::find(c.places.begin(), c.places.end(), k) != c.places.end()) return true;
    for (auto& [id, r] : requests) if (ready(r) && r.kits.contains(k)) return true;
    if (!lingering.contains(k)) for (auto& [id, l] : lists) if (l.held) for (Kit x : l.kits) if (x.id == k) return true;
    for (auto& [id, p] : people) for (Kit x : p.kits) if (x.id == k) return true;
    return false;
}

int32_t World::make_list(bool game)
{
    // number in the low half, generation in the high half: often negative, as in the game
    const int32_t id = static_cast<int32_t>((0x8000u + next_slot * 3 % 0x7000) << 16 | (next_slot % 0xFFF0));
    ++next_slot;
    lists[id].game = game;
    return id;
}
KitList& World::record(Who w, uint32_t slot)
{
    int32_t& h = chars[at(w)].records.at(slot);
    if (h == -1) h = make_list(true);
    return lists.at(h).kits;
}
State World::state(Who w) const
{
    State s;
    s.who = w;
    const Character& c = chars[at(w)];
    for (uint32_t slot : ace::live::record_slots()) { const int32_t h = c.records.at(slot); s.records.push_back({slot, h == -1 ? KitList{} : lists.at(h).kits, h != -1}); }
    s.places = c.places; s.active = c.active; s.last = c.last;
    s.hair_rows = hair_rows(w);
    return s;
}
std::vector<uint32_t> World::hair_rows(Who w) const
{
    std::vector<uint32_t> r;
    for (auto& person : root.kids) for (auto& box : person.kids) if (box.item == kWardrobe && box.kids.front().item == (w == Who::Lucia ? 0xF31883A7u : 0x28B9713Fu))
        for (auto& x : box.kids) if (x.slot == kHairRowSlot) r.push_back(x.item);
    return r;
}
void World::more_rows(uint32_t n)
{
    for (auto& person : root.kids) for (auto& box : person.kids) if (box.item == kWardrobe) {
        std::vector<Row> more;
        for (uint32_t i = 0; i < n; ++i) more.push_back({next_guid++, 0xA000 + i, 0x700 + i % 5, {}});
        box.kids.insert(box.kids.end() - 2, more.begin(), more.end());
    }
    last_save = save();
}
Row& World::hair_row(Who w)
{
    for (auto& person : root.kids) for (auto& box : person.kids) if (box.item == kWardrobe && box.kids.front().item == (w == Who::Lucia ? 0xF31883A7u : 0x28B9713Fu))
        for (auto& x : box.kids) if (x.slot == kHairRowSlot) return x;
    std::abort();
}
int World::script_lists() const { return static_cast<int>(std::count_if(lists.begin(), lists.end(), [](auto& l) { return !l.second.game; })); }
int World::open_requests() const { int c = 0; for (auto& [id, r] : requests) c += r.users; return c; }

Saved World::save()
{
    Saved s;
    for (int w = 0; w < 2; ++w) {
        for (auto& [slot, h] : chars[w].records) if (h == -1) s.none[w].insert(slot); else s.records[w][slot] = lists.at(h).kits;
        s.places[w] = chars[w].places; s.active[w] = chars[w].active; s.last[w] = chars[w].last;
    }
    s.root = root;
    if (templates) for (int w = 0; w < 2; ++w) for (int i = 0; i < kPlaces; ++i) if (chars[w].places[static_cast<std::size_t>(i)]) s.defs[w][static_cast<std::size_t>(i)] = written(static_cast<Who>(w), i);
    return s;
}

static bool on_body(const KitList& body, Kit k) { return std::any_of(body.begin(), body.end(), [&](Kit x) { return x.id == k.id; }); } // in two outfits, and still worn once
void World::load(const Saved& s, bool new_process)
{
    // what the scripts had: a new process starts with nothing, in the same one the old numbers mean nothing any more
    for (auto& [id, l] : lists) if (!l.game) old_lists.insert(id);
    for (auto& [id, r] : requests) old_requests.insert(id);
    std::erase_if(lists, [](auto&) { return true; });
    for (auto& [id, p] : people) freed.insert(id);
    requests.clear(); people.clear(); making.clear(); resident.clear(); lingering.clear();
    session_over();
    if (new_process) { filled_in.clear(); counted.clear(); freed.clear(); finished.clear(); old_lists.clear(); old_requests.clear(); saves = 0; from_save.clear(); for (auto& c : chars) c.places = {}; }
    dress_at = -1;
    for (int w = 0; w < 2; ++w) {
        Character& c = chars[w];
        for (uint32_t slot : ace::live::record_slots()) c.records[slot] = -1;
        c.active = s.active[w]; c.last = s.last[w];
        for (auto& [slot, l] : s.records[w]) { // outfits first: what is not known yet falls out without a word
            KitList& to = record(static_cast<Who>(w), slot);
            for (Kit k : l) if (known(k.id)) to.push_back(k);
        }
    }
    std::set<uint32_t> here; // the game had them before it read the stored ones: those copies stay
    for (auto& d : s.places) for (uint32_t k : d) if (k && known(k)) here.insert(k);
    for (int w = 0; w < 2; ++w) chars[w].places = s.places[w];
    if (templates) {
        for (int w = 0; w < 2; ++w) for (int i = 0; i < kPlaces; ++i) if (const Def& d = s.defs[w][static_cast<std::size_t>(i)]; d.id && d.id == s.places[w][static_cast<std::size_t>(i)]) {
            set_stored_def(static_cast<Who>(w), i, d);
            if (!here.contains(d.id)) from_save.try_emplace(d.id, d);
        }
        forget();
    }
    for (int w = 0; w < 2; ++w) { bodies[w] = record(static_cast<Who>(w), kBaseLook); for (Kit k : record(static_cast<Who>(w), chars[w].active)) if (!on_body(bodies[w], k)) bodies[w].push_back(k); std::erase_if(bodies[w], [&](Kit k) { return !draws(k.id); }); }
    root = s.root;
    reread = s;
    loading = true;
    loading_until = now + 3'000;
    reread_at = now + 10'000; // seen in the real game: after a start it loads the same save a second time
}

void World::step(int64_t ms)
{
    now += ms;
    ++ticks;
    if (loading_until >= 0 && now >= loading_until) { loading = false; loading_until = -1; }
    if (reread_at >= 0 && now >= reread_at) {
        reread_at = -1;
        session_over();
        loading = true;
        loading_until = now + 1'000;
        for (int w = 0; w < 2; ++w) {
            bool changed = false;
            for (auto& [slot, l] : reread.records[w]) {
                KitList& to = record(static_cast<Who>(w), slot);
                KitList full;
                for (Kit k : l) if (known(k.id) && !((eyes_fall || !draws(k.id)) && slot == kBaseLook && role_of(static_cast<Who>(w), k.id) == Role::Eyes && !is_own(static_cast<Who>(w), k.id))) full.push_back(k);
                if (to.size() < full.size()) { to = full; changed = true; }
            }
            if (changed) { // the worn outfit still has the eyes, but the person on screen does not show them (seen in the real game)
                bodies[w] = record(static_cast<Who>(w), kBaseLook);
                for (Kit k : record(static_cast<Who>(w), chars[w].active)) if ((!eyes_fall || role_of(static_cast<Who>(w), k.id) != Role::Eyes) && !on_body(bodies[w], k)) bodies[w].push_back(k);
                std::erase_if(bodies[w], [&](Kit k) { return !draws(k.id); });
            }
        }
    }
    for (auto i = making.begin(); i != making.end();) {
        if (now - i->second.at < 400) { ++i; continue; }
        const auto& who_can = of_model(i->second.model);
        Made m{{}, i->second.thread};
        const Person& p = *who_can[always_same_person ? 0 : random() % who_can.size()];
        for (auto* l : {&p.face, &p.hair, &p.body, &p.outfit}) for (Kit k : kits(*l)) if (heads != Heads::Nowhere || role_of(p.who, k.id) != Role::Head) m.kits.push_back(k);
        finished[i->first] = (uint64_t{i->first} << 32) | next_person;
        people[(uint64_t{i->first} << 32) | next_person++] = std::move(m);
        ++made;
        i = making.erase(i);
    }
    std::erase_if(people, [&](auto& p) { if (p.second.going) ++deleted; return p.second.going; });
    if (dress_at >= 0 && now >= dress_at) {
        dress_at = -1;
        if (const List* l = list(dress_list)) { bodies[at(dress_who)] = l->kits; std::erase_if(bodies[at(dress_who)], [&](Kit k) { return !draws(k.id); }); } // let go too early: stays as it was
    }
    for (int w = 0; w < 2; ++w) { // a person whose pieces nobody holds any more loses them after a second
        const bool all = std::all_of(bodies[w].begin(), bodies[w].end(), [&](Kit k) { return kept(k.id); });
        if (all) unknown_since[w] = -1;
        else if (unknown_since[w] < 0) unknown_since[w] = now;
        else if (now - unknown_since[w] > 700) std::erase_if(bodies[w], [&](Kit k) { return !kept(k.id); });
    }
    std::erase_if(lingering, [&](auto& l) { return now - l.second > 60'000; });
    forget();
}

bool World::insert(KitList& l, Kit k)
{
    if (!known(k.id)) return false;
    for (Kit& x : l) if (x.id == k.id) { if (x.state == k.state) return false; x.state = k.state; return true; } // there already: "false"
    l.push_back(k);
    return true;
}

int World::outfits(uint64_t model, uint32_t* out, int limit)
{
    if (list_unreadable) return -1;
    if (of_model(model).empty()) { oops("outfits of a model Ace does not know"); return 0; }
    const int count = std::min(limit, outfit_count);
    for (int i = 0; i < count; ++i) out[i] = 0xA000 + static_cast<uint32_t>(i);
    return count;
}

Row* World::row(uint64_t guid, Row** parent)
{
    if (guid == root.guid) return &root;
    std::vector<Row*> todo{&root};
    while (!todo.empty()) {
        Row* r = todo.back(); todo.pop_back();
        for (auto& k : r->kids) { if (k.guid == guid) { if (parent) *parent = r; return &k; } if (!k.kids.empty()) todo.push_back(&k); }
    }
    return nullptr;
}
void World::fill_row(const Row& r, uint64_t parent, void* out)
{
    if (reinterpret_cast<uintptr_t>(out) % 16) { oops("a wardrobe buffer is not aligned"); return; }
    auto* b = static_cast<uint8_t*>(out);
    const uint64_t guid[2]{r.guid, 0xABCD}, up[2]{parent, parent ? 0xABCDull : 0};
    const uint32_t kids = static_cast<uint32_t>(r.kids.size()), one = 1;
    std::memcpy(b, guid, 16); std::memcpy(b + 0x10, &r.item, 4); std::memcpy(b + 0x14, up, 16);
    std::memcpy(b + 0x24, &r.slot, 4); std::memcpy(b + 0x30, &one, 4); std::memcpy(b + 0x38, &kids, 4);
}

bool World::call(Call& c)
{
    ++calls;
    if (watch) watch(c.hash);
    ++called[c.hash];
    if (loading && !allowed_while_loading(c.hash)) { char b[64]; std::snprintf(b, sizeof b, "called %016llx while loading", static_cast<unsigned long long>(c.hash)); oops(b); }
    if (of_a_person(c.hash) && freed.contains(c.args[0])) { char b[80]; std::snprintf(b, sizeof b, "called %016llx on a person who is already gone", static_cast<unsigned long long>(c.hash)); oops(b); }
    if (is_write(c.hash)) { ++writes; if (now < saving_until) oops("wrote while the game was saving"); }
    if (c.hash == fault.hash && fault.how != Bad::None) {
        const int i = fault_calls++;
        if (i >= fault.from && (!fault.count || i < fault.from + fault.count)) switch (fault.how) {
        case Bad::Silent: return false;
        case Bad::Zero: case Bad::One: case Bad::Junk:
            for (auto& r : c.returns) r = fault.how == Bad::Junk ? random() : 0;
            if (fault.how == Bad::One) c.returns[0] = 1;
            if (c.hash == n::kNewList) odd.insert(static_cast<uint32_t>(c.returns[0]));
            if (c.hash == n::kModelOutfit) odd.insert(c.returns[0]);
            if (c.hash == n::kSpawn) odd.insert(static_cast<uint32_t>(c.returns[0]));
            return true;
        case Bad::None: break;
        }
    }
    if (vise_off && of_vise(c.hash)) return false;
    return answer(c);
}

bool World::answer(Call& c)
{
    const auto u = [&](int i) { return static_cast<uint32_t>(c.args[i]); };
    const auto i32 = [&](int i) { return static_cast<int32_t>(u(i)); };
    const auto yes = [&](bool b) { c.returns[0] = b; return true; };
    const auto handle = [&](uint64_t lo, uint64_t hi) { c.returns[0] = lo; c.returns[1] = hi; return true; };
    const auto kit = [&](int i) { return Kit{u(i), static_cast<uint32_t>(c.args[i] >> 32)}; };
    const auto expect = [&](uint32_t count) { if (c.count != count) { char b[80]; std::snprintf(b, sizeof b, "%016llx called with %u cells instead of %u", static_cast<unsigned long long>(c.hash), c.count, count); oops(b); } };
    const bool me = c.count >= 2 && c.args[0] == kPed[at(who)] && c.args[1] == kPedHigh;
    const auto somebody = [&]() -> Made* { // a made person; only its own thread may touch it
        const auto i = people.find(c.args[0]);
        if (i == people.end() || i->second.going) return nullptr;
        if (thread() != i->second.thread) { oops("touched a hidden person from another script thread"); return nullptr; }
        return &i->second;
    };
    switch (c.hash) {
    // ---- what is going on
    case n::kPlayerCharacter: expect(1); c.returns[0] = who == Who::Lucia ? 0xD058819F : 0x072B3FF4; return true;
    case n::kPlayerPed: expect(0); return handle(kPed[at(who)], kPedHigh);
    case n::kSaving: expect(0); return yes(now < saving_until);
    case n::kAutosaveQueued: expect(0); return yes(false);
    case n::kSaveCount: expect(0); c.returns[0] = saves; return true;
    case n::kLoadingScreen: expect(0); return yes(loading);
    case n::kFadedOut: case n::kFadingOut: expect(0); return yes(false);
    case n::kCutscene: expect(0); return yes(cutscene);
    case n::kSwitching: expect(0); return yes(now < switching_until);
    case n::kMission: expect(0); return yes(mission);
    case n::kInVehicle: expect(5); return yes(me && vehicle);
    case n::kDead: expect(3); return yes(me && dead);
    case n::kThread: expect(0); c.returns[0] = static_cast<uint32_t>(thread()); return true;
    case n::kCoords: expect(3); c.returns[0] = std::bit_cast<uint32_t>(100.f) | uint64_t{std::bit_cast<uint32_t>(200.f)} << 32; c.returns[1] = std::bit_cast<uint32_t>(30.f); return true;
    // ---- lists
    case n::kNewList: expect(0); c.returns[0] = static_cast<uint32_t>(make_list(false)); return true;
    case n::kReleaseList: {
        expect(1);
        const List* l = list(i32(0));
        if (odd.contains(u(0)) || old_lists.erase(i32(0))) return true;
        if (!l) oops("let go of a list twice, or of one that never was");
        else if (l->game) oops("let go of a list that belongs to an outfit of the game");
        else lists.erase(i32(0));
        return true;
    }
    case n::kInsert: {
        expect(2);
        List* l = list(i32(0));
        if (l && l->game) { oops("wrote into the game's own list"); return yes(false); }
        return yes(l && insert(l->kits, kit(1)));
    }
    case n::kTakeOut: { expect(2); List* l = list(i32(0)); return yes(l && std::erase_if(l->kits, [&](Kit k) { return k.id == u(1); })); }
    case n::kListItem: {
        expect(2);
        const List* l = list(i32(0));
        const int32_t i = i32(1);
        const bool in = l && i >= 0 && i < static_cast<int32_t>(l->kits.size());
        c.returns[0] = in ? uint64_t{l->kits[static_cast<std::size_t>(i)].state} << 32 | l->kits[static_cast<std::size_t>(i)].id : 0;
        return true;
    }
    case n::kCopyPed: {
        expect(3);
        List* l = list(i32(2));
        if (!l || l->game) return yes(false);
        if (me) l->kits = bodies[at(who)];
        else if (const Made* p = somebody()) l->kits = p->kits;
        else return yes(false);
        return yes(true);
    }
    case n::kLoadList: { expect(1); List* l = list(i32(0)); if (!l) return yes(false); if (!l->held) { l->held = true; l->held_at = now; } return yes(true); }
    case n::kAppearance: { expect(1); const List* l = list(i32(0)); return l && l->held ? handle(kAppearanceBit | u(0), 0) : handle(0, 0); }
    case n::kModelOutfit: {
        expect(2);
        const auto& who_can = of_model(c.args[0]);
        models_asked.insert(c.args[0]);
        const int i = static_cast<int>(u(1)) - 0xA000;
        if (who_can.empty()) oops("asked for a model Ace does not know");
        if (who_can.empty() || ((i < 0 || i >= outfit_count || i == 1) && !more_outfits.contains(u(1)))) return handle(0, 0); // the second one is always refused
        const uint64_t id = (c.args[0] ^ (uint64_t{u(1)} << 20)) | 1;
        Request& r = requests[id & ~kAppearanceBit];
        if (!r.users++) {
            r.at = now;
            for (std::size_t p = 0; p < who_can.size(); ++p) {
                const Person& x = *who_can[p];
                for (auto* l : {&x.hair, &x.body, &x.outfit, &x.pieces}) add_all(r.kits, kits(*l));
                for (auto& set : clothes_of(x)) add_all(r.kits, set.kits);
                // a face comes with one outfit only: number 3 for the first face, 4 for the second...
                if (heads == Heads::InOutfits && static_cast<std::size_t>(i) == 3 + p % 12) add_all(r.kits, kits(x.face));
            }
            // and no face by accident with the rest
            for (const Person* x : who_can) for (Kit k : kits(x->face)) if (role_of(x->who, k.id) == Role::Head && !(heads == Heads::InOutfits && [&] { for (std::size_t p = 0; p < who_can.size(); ++p) if (static_cast<std::size_t>(i) == 3 + p % 12) for (Kit f : kits(who_can[p]->face)) if (f == k) return true; return false; }())) r.kits.erase(k.id);
        }
        return handle(id & ~kAppearanceBit, u(1));
    }
    case n::kRequestLoaded: {
        expect(2);
        if (c.args[0] & kAppearanceBit) { const List* l = list(i32(0)); return yes(l && l->held && !never_loads && now - l->held_at >= 100); }
        const auto i = requests.find(c.args[0]);
        return yes(i != requests.end() && ready(i->second));
    }
    case n::kReleaseRequest: {
        expect(2);
        const auto i = requests.find(c.args[0]);
        if (i == requests.end()) { if (!odd.contains(c.args[0]) && !old_requests.erase(c.args[0])) oops("let go of a request twice, or of one that never was"); }
        else if (!--i->second.users) { if (ready(i->second)) for (uint32_t k : i->second.kits) lingering[k] = now; requests.erase(i); }
        return true;
    }
    case n::kApply: {
        expect(5);
        if (!me) oops("dressed somebody else than the person who is played");
        const List* l = c.args[2] & kAppearanceBit ? list(static_cast<int32_t>(u(2))) : nullptr;
        if (!me || !l || !l->held) return yes(false);
        dress_list = static_cast<int32_t>(u(2)); dress_at = now + 200; dress_who = who;
        return yes(true);
    }
    // ---- records and places
    case n::kGetActive: { expect(2); const int w = who_of(c.args[0]); c.returns[0] = w < 0 ? 0 : u(1) ? chars[w].last : chars[w].active; return true; }
    case n::kSetActive: { expect(3); const int w = who_of(c.args[0]); if (w >= 0) (u(2) ? chars[w].last : chars[w].active) = u(1); return true; }
    case n::kRecordHandle: { expect(2); const int w = who_of(c.args[0]); const auto i = w < 0 ? chars[0].records.end() : chars[w].records.find(u(1)); c.returns[0] = static_cast<uint32_t>(w < 0 || i == chars[w].records.end() ? -1 : i->second); return true; }
    case n::kCopyToRecord: {
        expect(3);
        const int w = who_of(c.args[0]);
        List* from = list(i32(1));
        if (w != at(who)) oops("wrote to the character who is not played");
        if (w < 0 || !from || !chars[w].records.contains(u(2))) return yes(false);
        if (from->game) oops("copied from the game's own list");
        if (from->kits.empty()) return yes(false);              // nothing to copy: does nothing
        int32_t& h = chars[w].records.at(u(2));
        if (h == -1) { h = i32(1); from->game = true; return yes(false); } // takes the list over and still says no
        KitList kept;
        for (Kit k : from->kits) if (known(k.id)) kept.push_back(k); // refusals are silent
        lists.at(h).kits = kept;
        return yes(true);
    }
    case n::kGetStored: { expect(2); const int w = who_of(c.args[0]); c.returns[0] = w < 0 || u(1) >= kPlaces ? 0 : chars[w].places[u(1)]; return true; }
    case n::kStore: {
        expect(3);
        const int w = who_of(c.args[0]);
        const uint32_t k = u(1), place = u(2);
        if (w != at(who)) oops("stored for the character who is not played");
        if (w < 0 || place >= kPlaces || !known(k)) return yes(false);
        // needs no place: says yes and does nothing. Lucia's own hair color is always there for Lucia. A man who wears it on Jason needs a place for it,
        // so Save Garage and the item list say (before this game said yes there too and stored nothing: 114 people never went on)
        const Who me_is = static_cast<Who>(w), other = me_is == Who::Lucia ? Who::Jason : Who::Lucia;
        if (stores_nowhere.contains(k)) return yes(true);
        if (plain(k) && k >> 16 != (k & 0xffff) && !(is_own(other, k) && !is_own(me_is, k) && needs_place(me_is, k))) return yes(true);
        for (uint32_t i = 0; i < kPlaces; ++i) if ((templates || i != place) && chars[w].places[i] == k) return yes(false); // the real one refuses the same place too
        chars[w].places[place] = k;
        if (templates) set_stored_def(static_cast<Who>(w), static_cast<int>(place), catalogue_def(k));
        return yes(true);
    }
    case n::kClearStored: { expect(2); const int w = who_of(c.args[0]); if (w != at(who)) oops("cleared a place of the character who is not played"); if (w >= 0 && u(1) < kPlaces) { chars[w].places[u(1)] = 0; sync_places(); forget(); } return true; }
    // ---- wardrobe
    case n::kInventoryOf: expect(2); c.returns[0] = me ? 0xC0000002u + static_cast<uint32_t>(at(who)) : 0xFFFFFFFFu; return true;
    case n::kGuidOfItem: {
        expect(5);
        if (u(2) != kWardrobe || u(3) != kWardrobeSlot) return yes(false);
        const uint64_t g[2]{root.kids.front().kids.back().guid, 0xABCD}; // any of the two
        if (c.args[4] % 16) { oops("a wardrobe buffer is not aligned"); return yes(false); }
        std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(c.args[4])), g, 16);
        return yes(true);
    }
    case n::kGetRow: {
        expect(4);
        Row* parent = nullptr;
        const Row* r = row(*reinterpret_cast<const uint64_t*>(static_cast<uintptr_t>(c.args[1])), &parent);
        if (r) fill_row(*r, parent ? parent->guid : 0, reinterpret_cast<void*>(static_cast<uintptr_t>(c.args[2])));
        return yes(r != nullptr);
    }
    case n::kGetChild: {
        expect(4);
        const Row* r = row(*reinterpret_cast<const uint64_t*>(static_cast<uintptr_t>(c.args[1])));
        if (!r || u(2) >= r->kids.size()) return yes(false);
        fill_row(r->kids[u(2)], r->guid, reinterpret_cast<void*>(static_cast<uintptr_t>(c.args[3])));
        return yes(true);
    }
    case n::kRemoveRow: {
        expect(2);
        Row* parent = nullptr;
        const uint64_t guid = *reinterpret_cast<const uint64_t*>(static_cast<uintptr_t>(c.args[1]));
        const Row* r = row(guid, &parent);
        if (!r || !parent) return yes(false);
        if (r->slot != kHairRowSlot) oops("removed a row that is no barber row");
        if (!r->kids.empty()) oops("removed a row with rows under it");
        std::erase_if(parent->kids, [&](const Row& x) { return x.guid == guid || (eats_row && x.item == 0x9003); });
        return yes(true);
    }
    case n::kWardrobeAdd: {
        expect(4);
        if (!me) return yes(false);
        for (auto& person : root.kids) for (auto& box : person.kids) if (box.item == kWardrobe && box.kids.front().item == (who == Who::Lucia ? 0xF31883A7u : 0x28B9713Fu)) box.kids.push_back({next_guid++, u(2), u(3), {}});
        return yes(true);
    }
    // ---- hidden people
    case n::kSpawn: {
        expect(4);
        if (of_model(c.args[0]).empty()) oops("made a person Ace does not know");
        if (!people.empty() || !making.empty()) oops("made a second hidden person while the first was there");
        if (thread() != 41 || !can_make_people || of_model(c.args[0]).empty()) { c.returns[0] = 0; return true; }
        making[next_spawn] = {c.args[0], thread(), now};
        c.returns[0] = next_spawn++;
        return true;
    }
    case n::kSpawnResult: {
        expect(1);
        c.returns[0] = making.contains(u(0)) ? 1 : 0;
        if (const auto f = finished.find(u(0)); f != finished.end()) { c.returns[0] = 2; c.returns[1] = f->second; c.returns[2] = 9; }
        return true;
    }
    case n::kSpawnRelease: expect(1); if (making.contains(u(0))) oops("let go of a person who was still being made"); finished.erase(u(0)); return yes(true);
    case n::kExists: expect(2); return yes(me || people.contains(c.args[0]));
    case n::kFreeze: case n::kVisible: case n::kInvincible: case n::kNoCollision: {
        expect(c.hash == n::kNoCollision ? 4 : 3);
        if (me) oops("did something meant for hidden people to the player");
        else if (Made* p = somebody()) p->hidden = p->hidden || (c.hash == n::kVisible && !u(2));
        return true;
    }
    case n::kDeletePed: {
        expect(1);
        if (c.args[0] % 16) { oops("the handle to delete is not aligned"); return true; }
        auto* h = reinterpret_cast<uint64_t*>(static_cast<uintptr_t>(c.args[0]));
        const auto i = people.find(h[0]);
        if (h[0] == kPed[0] || h[0] == kPed[1]) oops("tried to delete the player");
        if (freed.contains(h[0])) oops("deleted a person who is already gone");
        if (i != people.end()) {
            if (thread() != i->second.thread) oops("deleted a hidden person from another script thread");
            else if (++i->second.deletes < delete_tries) return true; // refused: the only time the handle stays as it was (game code 01a232e0)
            else { i->second.going = true; freed.insert(i->first); }
        }
        h[0] = h[1] = 0;
        return true;
    }
    case n::kDeleteLater: { expect(2); if (me) oops("tried to delete the player"); const auto i = people.find(c.args[0]); if (i != people.end() && ++i->second.deletes >= delete_tries) { i->second.going = true; freed.insert(i->first); } return true; }
    default: { char b[64]; std::snprintf(b, sizeof b, "a native nobody expected: %016llx", static_cast<unsigned long long>(c.hash)); oops(b); return false; }
    }
}

} // namespace pretend

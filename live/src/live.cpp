#include "ace/live/live.hpp"
#include "words.hpp"
#include <algorithm>
#include <cstring>
#include <ctime>
#include <fstream>
#include <set>

namespace ace::live {
using namespace ace::swap;

std::span<const uint32_t> record_slots()
{
    // the 31 records of every save, in its order (ref/save-garage/engine/outfitdata.py)
    static constexpr uint32_t slots[] = {0x1116fccb, 0x13cbed55, 0x1d58649e, 0x2750d0b2, 0x3db5f65a, 0x41e5e6b6, 0x44a72b72, 0x548503aa, 0x563e915a, 0x5ced8cf1, 0x5f255430,
        0x687cb981, 0x6d89bedc, 0x765d2dbe, 0x85cfe63f, 0x880274e1, 0x89db5aec, 0x9c0b9d3b, 0x9d26590d, 0x9dc7a0b3, 0xa1205245, 0xa714bf1a, 0xb8a05664, 0xca6379ea,
        0xd7dcbfc1, 0xe251a9c6, 0xe2c176d8, 0xebb951c3, 0xfad4d047, 0xfd375f91, 0xfefd631d};
    static_assert(std::size(slots) == 31);
    return slots;
}

Live::Live(Natives& natives, Options options) : n_(natives), options_(std::move(options)) { read_known(); }

// ---- what is going on ------------------------------------------------------------------------------------------------
// A question the game does not answer once keeps its last answer for a second. After that nobody knows: not ready.
bool Live::flag(Flag& f, uint64_t hash, const char* name)
{
    std::optional<bool> v;
    if (hash == n::kInVehicle) v = n_.ask<bool>(hash, ped_, false, false, false);
    else if (hash == n::kDead) v = n_.ask<bool>(hash, ped_, false);
    else v = n_.ask<bool>(hash);
    if (v) f = {*v, now_};
    if (f.at >= 0 && now_ - f.at <= 1'000) return true;
    return fail(std::string("no answer: ") + name);
}

void Live::look_around()
{
    auto both = [&](const std::string& s) { why_[0] = why_[1] = s; };
    const auto who = n_.ask<uint32_t>(n::kPlayerCharacter, uint32_t{0});
    ped_ = n_.ask<Handle>(n::kPlayerPed).value_or(Handle{});
    played_.reset();
    if (ped_.valid() && who) for (Who w : {Who::Lucia, Who::Jason}) if (*who == hash_of(w)) played_ = w;

    const bool known = flag(screen_, n::kLoadingScreen, "loading screen") & flag(out_, n::kFadedOut, "black screen") & flag(fading_, n::kFadingOut, "fading");
    black_ = screen_.value || out_.value || fading_.value;
    saw_screen_ = saw_screen_ || screen_.value;
    if (black_ || !known) black_at_ = now_;
    if (!known) return both("The game doesn't answer. Try again, or restart the game.");
    if (black_) return both("The game is loading.");
    if (!played_) { black_at_ = now_; return both("Load a save first, and play as Lucia or Jason."); }
    if (saw_screen_) { saw_screen_ = false; ++loads_; alarm_.clear(); told_.clear(); odd_.clear(); kept_.clear(); removal_.reset(); }
    if (black_at_ >= 0 && now_ - black_at_ < 1'000) return both("The game has just loaded. Wait a moment.");

    if (!(flag(cutscene_, n::kCutscene, "cutscene") & flag(switching_, n::kSwitching, "character switch") & flag(mission_, n::kMission, "mission") &
          flag(vehicle_, n::kInVehicle, "vehicle") & flag(dead_, n::kDead, "alive")))
        return both("The game doesn't answer. Try again, or restart the game.");
    if (cutscene_.value) return both("Not during a cutscene.");
    if (switching_.value) return both("Not while switching characters.");
    if (mission_.value) return both("Not during a mission.");
    if (vehicle_.value) return both("Get out of the vehicle first.");
    if (dead_.value) return both("Wait until you are back on your feet.");
    // VISE switches its outfit calls off after a fault, until the game is started again
    if (!n_.ask<uint64_t>(n::kListItem, int32_t{-1}, int32_t{0})) { fail("VISE's outfit calls are off"); return both("VISE has switched a part of itself off. Restart the game."); }
    for (Who w : {Who::Lucia, Who::Jason}) why_[static_cast<int>(w)] = w == *played_ ? "" : w == Who::Lucia ? "You are not playing as Lucia." : "You are not playing as Jason.";
}

void Live::tick(int64_t now)
{
    now_ = now;
    adds_ = 0;
    look_around();
    // what did not work the last time
    while (!later_lists_.empty() && n_.tell(n::kReleaseList, later_lists_.back())) later_lists_.pop_back();
    while (!later_requests_.empty() && n_.tell(n::kReleaseRequest, later_requests_.back())) later_requests_.pop_back();
    auto unsure = std::exchange(unsure_, {});
    for (auto& u : unsure) {
        const auto h = record(u.who, u.slot);
        if (h && *h != u.list) drop_list(u.list);
        else if (!h) unsure_.push_back(u);
    }
    step_hidden();
    keep_complete();
}

void Live::keep_complete()
{
    if (kept_.empty() || now_ < keep_at_ || !calm()) return;
    keep_at_ = now_ + 1'000;
    if (saving()) return;
    for (auto& [where, kit] : kept_) {
        const auto [who, place] = where;
        const std::string what = hex(kit) + " in place " + std::to_string(place);
        bool good = false;
        std::string why = "out of memory";
        try { good = pieces_.keep(hash_of(who), place, kit); why = pieces_.why(); } catch (...) {}
        if (good && pieces_.filled()) say("filled in " + std::to_string(pieces_.filled()) + " values of " + what + " once more: a template had come back without them");
        std::string& last = kept_trouble_[where];
        if (!good && last != why) say("can't see if " + what + " is still complete: " + why);
        last = good ? std::string() : why;
    }
}

bool Live::saving()
{
    const auto a = n_.ask<bool>(n::kSaving), b = n_.ask<bool>(n::kAutosaveQueued);
    return a.value_or(true) || b.value_or(true); // no answer: better wait than write into a save
}
int Live::save_count()
{
    if (const auto c = n_.ask<uint64_t>(n::kSaveCount)) count_ = static_cast<int>(*c);
    return count_;
}

// ---- lists -----------------------------------------------------------------------------------------------------------
int32_t Live::new_list()
{
    const int32_t c = n_.ask<int32_t>(n::kNewList).value_or(-1);
    if (!valid(c)) return -1;
    // a new list is empty. If this one is not, something is wrong: don't use it, and let go of it only if no outfit owns it
    const auto first = n_.ask<uint64_t>(n::kListItem, c, int32_t{0});
    if (!first || !*first) return c;
    bool ours = true;
    for (Who w : {Who::Lucia, Who::Jason}) for (uint32_t slot : record_slots()) if (const auto h = record(w, slot); !h || *h == c) ours = false;
    int32_t odd = c;
    if (ours) drop_list(odd);
    fail("a new list was not empty");
    return -1;
}
void Live::drop_list(int32_t& c)
{
    if (valid(c) && !n_.tell(n::kReleaseList, c)) later_lists_.push_back(c);
    c = -1;
}
void Live::drop_request(Handle h) { if (h.valid() && !n_.tell(n::kReleaseRequest, h)) later_requests_.push_back(h); }

std::optional<KitList> Live::list(int32_t c)
{
    KitList out;
    for (int32_t i = 0; i < 255; ++i) { // more than that is no outfit
        const auto p = n_.ask<uint64_t>(n::kListItem, c, i);
        if (!p) { fail("a list did not answer"); return std::nullopt; }
        if (!*p) return out;
        const Kit k{static_cast<uint32_t>(*p), static_cast<uint32_t>(*p >> 32)};
        if (!k.id) { fail("a list holds something that is no piece"); return std::nullopt; }
        out.push_back(k);
    }
    fail("a list does not end");
    return std::nullopt;
}
bool Live::fill(int32_t c, const KitList& kits)
{
    if (kits.size() >= 255) return fail("too many pieces for one list");
    for (std::size_t i = 0; i < kits.size(); ++i) {
        if (std::find(kits.begin(), kits.begin() + static_cast<std::ptrdiff_t>(i), kits[i]) != kits.begin() + static_cast<std::ptrdiff_t>(i)) continue; // twice the same: the game says no to that
        if (!insert(c, kits[i])) return fail("the game refused " + hex(kits[i].id) + ":" + hex(kits[i].state));
    }
    return true;
}
std::optional<KitList> Live::worn_by(Handle ped)
{
    int32_t c = new_list();
    if (!valid(c)) { fail("no new list"); return std::nullopt; }
    std::optional<KitList> out;
    if (n_.ask<bool>(n::kCopyPed, ped, c).value_or(false)) out = list(c);
    else fail("the person's clothes can't be read");
    drop_list(c);
    if (out && out->empty()) { fail("the person wears nothing at all"); return std::nullopt; }
    return out;
}
bool Live::loaded(Kit kit)
{
    // there only as long as a hidden person is there: does not count until our own list keeps it
    if (person_ && std::find(person_->lacked.begin(), person_->lacked.end(), kit.id) != person_->lacked.end()) return false;
    int32_t c = new_list();
    const bool in = valid(c) && insert(c, kit);
    drop_list(c);
    return in;
}

// ---- reading ---------------------------------------------------------------------------------------------------------
bool Live::look_at(Who who, State& out)
{
    State s;
    s.who = who;
    const auto active = n_.ask<uint32_t>(n::kGetActive, hash_of(who), false), last = n_.ask<uint32_t>(n::kGetActive, hash_of(who), true);
    if (!active || !last) return fail("the active outfit did not answer");
    s.active = *active; s.last = *last;
    for (uint32_t slot : record_slots()) {
        const auto h = record(who, slot); // the game's own: never let go of it
        if (!h) return fail("outfit " + hex(slot) + " did not answer");
        Record r{slot, {}, valid(*h)};    // no list behind it: that is not the same as an empty one
        if (r.readable) {
            auto l = list(*h);
            if (!l) return false;
            r.kits = std::move(*l);
        }
        s.records.push_back(std::move(r));
    }
    for (int i = 0; i < kPlaces; ++i) {
        const auto k = n_.ask<uint32_t>(n::kGetStored, hash_of(who), i);
        if (!k) return fail("the stored pieces did not answer");
        s.places[static_cast<std::size_t>(i)] = *k;
    }
    // no piece is ever in two places: the same thing everywhere is no answer
    if (s.places[0] && std::all_of(s.places.begin(), s.places.end(), [&](uint32_t k) { return k == s.places[0]; })) return fail("the stored pieces make no sense");
    out = std::move(s);
    return true;
}

bool Live::read_state(Who who, State& out)
{
    const Who other = who == Who::Lucia ? Who::Jason : Who::Lucia;
    State s, o;
    if (!look_at(who, s) || !look_at(other, o)) return false;
    for (const State* x : {&s, &o}) for (uint32_t slot : {kBaseLook, x->active}) {
        const Record* r = x->find(slot);
        if (!r || !r->readable || r->kits.empty()) return fail(std::string(name_of(x->who)) + "'s outfit " + hex(slot) + " is not there yet");
    }
    std::set<uint32_t> others, all;
    for (auto& r : o.records) for (Kit k : r.kits) others.insert(k.id);
    all = others;
    for (auto& r : s.records) for (Kit k : r.kits) all.insert(k.id);
    s.other_uses.assign(others.begin(), others.end());
    // No native lists the hats, glasses and headphones on the wheel. But the game keeps a definition of each of them in
    // a place, so: what is stored, is in no outfit and is not a piece of somebody's face, hair or body may be carried.
    // The same for everything the other character has stored.
    std::set<uint32_t> carried;
    for (int i = 0; i < kPlaces; ++i) {
        const uint32_t mine = s.places[static_cast<std::size_t>(i)], theirs = o.places[static_cast<std::size_t>(i)];
        if (theirs) carried.insert(theirs);
        if (!mine) continue;
        const Group g = group_of(who, mine);
        if (i <= 1 || i == 22 || (!all.contains(mine) && (g == Group::None || g == Group::Clothes))) carried.insert(mine);
    }
    s.carried.assign(carried.begin(), carried.end());
    auto rows = hair_rows(who);
    if (!rows) return false;
    s.hair_rows = std::move(*rows);
    out = std::move(s);
    return true;
}

bool Live::read_body(KitList& out)
{
    const auto ped = n_.ask<Handle>(n::kPlayerPed);
    if (!ped || !ped->valid()) return fail("no person to read");
    auto l = worn_by(*ped);
    if (!l) return false;
    out = std::move(*l);
    return true;
}

// ---- loading people --------------------------------------------------------------------------------------------------
std::vector<uint32_t> Live::unloaded(const Person& p)
{
    std::vector<uint32_t> r;
    for (auto* l : {&p.face, &p.hair}) for (Kit k : kits(*l)) if (!loaded(k)) r.push_back(k.id);
    return r;
}
int Live::listed(const Person& p)
{
    uint32_t out[512];
    return p.model_key ? n_.outfits(p.model_key, out, 512) : 0;
}
static bool one_of(std::span<const Person> all, const Person& p) { return !all.empty() && &p >= all.data() && &p < all.data() + all.size(); }
std::vector<Live::Way> Live::ways(const Person& p)
{
    std::vector<Way> r;
    const bool may_hide = !one_of(swap::only_wearers(), p); // who only brings clothes is never put into the world, not even unseen
    auto add = [&](Way w) { if (std::find(r.begin(), r.end(), w) == r.end()) r.push_back(w); };
    auto hidden = [&] { for (int i = 0; may_hide && hidden_allowed() && (!hidden_only_ || hidden_only_ == &p) && i < options_.hidden_tries; ++i) r.push_back({0, true}); };
    if (!p.model_key) return r;
    bool known_hidden = false;
    const auto known = [&](const Person& x) { if (const auto k = known_.find(x.id); k != known_.end()) for (Way w : k->second) { if (w.hidden) known_hidden = known_hidden || &x == &p; else add(w); } };
    known(p);
    // the same model has other faces and hairstyles in Ace's list: what brought this very head there brings it here
    const auto heads = swap::head_ids(p);
    for (const Person& x : people()) if (&x != &p && x.model_key == p.model_key && x.who == p.who && !heads.empty() && swap::head_ids(x) == heads) known(x);
    if (known_hidden) hidden();
    uint32_t out[512];
    const int count = n_.outfits(p.model_key, out, 512);
    if (count < 0) say(std::string(p.id) + ": the outfits of this model can't be read");
    for (int i = 0; i < count; ++i) add({out[i], false});
    if (!known_hidden) hidden();
    return r;
}

int Live::ask(const Person& p, Way way)
{
    // only people from Ace's own list (no children in it): nobody else is ever asked for
    const bool only_clothes = one_of(swap::only_wearers(), p);
    if ((!only_clothes && !one_of(people(), p)) || !p.model_key || (only_clothes && way.hidden)) return 0;
    Request r{&p, way, {}, {}, {}, now_};
    r.lacked = unloaded(p); // before asking, or nobody can tell what it brought
    if (way.hidden) {
        if (!hidden_allowed()) return 0;
    } else {
        const std::pair key{p.model_key, way.outfit};
        auto s = shared_.find(key);
        if (s == shared_.end()) {
            const auto h = n_.ask<Handle>(n::kModelOutfit, p.model_key, way.outfit);
            if (!h || !h->valid()) return 0;
            s = shared_.emplace(key, Shared{*h, 0}).first;
        }
        ++s->second.users;
        r.handle = s->second.handle;
    }
    requests_.emplace(next_, std::move(r));
    return next_++;
}
int Live::request(const Person& from, int attempt)
{
    auto& [list, at] = cursor_[&from];
    if (attempt == 0) { list = ways(from); at = 0; }
    int refused = 0, id = 0;
    while (at < list.size() && !(id = ask(from, list[at++]))) ++refused; // refused is not the end
    if (refused) say(std::string(from.id) + ": the game refused " + std::to_string(refused) + " outfits");
    return id;
}
void Live::note_brought(Request& r, const char* how)
{
    if (r.told) return;
    r.told = true;
    std::string words;
    bool head = false, face = false;
    for (Kit k : [&] { KitList l = kits(r.person->face); for (Kit h : kits(r.person->hair)) l.push_back(h); return l; }())
        if (std::find(r.lacked.begin(), r.lacked.end(), k.id) != r.lacked.end() && loaded(k)) {
            r.brought.push_back(k.id);
            words += std::string(" ") + kit_word(r.person->who, k.id) + " " + hex(k.id) + ",";
            head = head || role_of(r.person->who, k.id) == Role::Head;
            face = face || role_of(r.person->who, k.id) == Role::Head || role_of(r.person->who, k.id) == Role::Eyes;
        }
    came(r, r.brought);
    if (!words.empty()) words.pop_back();
    say(std::string(r.person->id) + ": " + how + " after " + std::to_string(now_ - r.since) + " ms, brought" + (words.empty() ? " nothing new" : words));
    // eyes or teeth, and the head was there already or came with somebody else at the same moment: a face comes with one outfit, so this is most likely the one
    if (head || (face && !known_.contains(r.person->id))) remember(*r.person, r.way);
}
void Live::came(const Request& r, const std::vector<uint32_t>& kits)
{
    if (r.way.hidden) return;
    for (uint32_t k : kits) {
        auto& l = bringers_[k];
        std::erase_if(l, [&](auto& b) { return b.first->model_key == r.person->model_key && b.second == r.way; });
        l.insert(l.begin(), {r.person, r.way});
        if (l.size() > 4) l.resize(4);
    }
}
void Live::came_with(int request, const std::vector<uint32_t>& kits) { if (const auto i = requests_.find(request); i != requests_.end()) came(i->second, kits); }
int Live::ask_bringer(uint32_t kit, int n)
{
    const auto i = bringers_.find(kit);
    if (i == bringers_.end() || n < 0 || n >= static_cast<int>(i->second.size())) return 0;
    const auto [p, way] = i->second[static_cast<std::size_t>(n)];
    return ask(*p, way);
}
Poll Live::poll(int id)
{
    const auto i = requests_.find(id);
    if (i == requests_.end()) return Poll::Failed;
    Request& r = i->second;
    if (r.way.hidden) {
        if (r.below == Below::Ready) note_brought(r, "a hidden person");
        return r.below == Below::Ready ? Poll::Ready : r.below == Below::Failed ? Poll::Failed : Poll::Waiting;
    }
    const auto in = n_.ask<bool>(n::kRequestLoaded, r.handle);
    if (!in) return Poll::Failed;
    if (!*in) return Poll::Waiting;
    note_brought(r, ("outfit " + hex(r.way.outfit)).c_str());
    return Poll::Ready;
}
void Live::release(int id)
{
    const auto i = requests_.find(id);
    if (i == requests_.end()) return;
    Request r = std::move(i->second);
    requests_.erase(i);
    if (r.way.hidden) { drop_list(r.list); return; } // its person, if there is one, is removed by step_hidden
    const auto s = shared_.find({r.person->model_key, r.way.outfit});
    if (s != shared_.end() && --s->second.users == 0) { drop_request(s->second.handle); shared_.erase(s); }
}
std::vector<uint32_t> Live::brought(int id) const { const auto i = requests_.find(id); return i == requests_.end() ? std::vector<uint32_t>{} : i->second.brought; }
KitList Live::seen(int id) const { const auto i = requests_.find(id); return i == requests_.end() ? KitList{} : i->second.seen; }

// ---- dressing (the order of calls is the one proven in the real game) ----------------------------------------------------
int Live::prepare_body(const KitList& kits)
{
    int32_t c = new_list();
    if (!valid(c)) return 0;
    if (kits.empty() || !fill(c, kits) || !n_.ask<bool>(n::kLoadList, c).value_or(false)) {
        say("dressing refused: " + trouble_);
        drop_list(c);
        return 0;
    }
    bodies_[next_] = {c, {}};
    return next_++;
}
Poll Live::poll_body(int id)
{
    const auto i = bodies_.find(id);
    if (i == bodies_.end()) return Poll::Failed;
    if (!i->second.request.valid()) {
        const auto h = n_.ask<Handle>(n::kAppearance, i->second.list); // belongs to the list: goes with it
        if (!h) return Poll::Failed;
        i->second.request = *h;
        if (!h->valid()) return Poll::Waiting;
    }
    const auto in = n_.ask<bool>(n::kRequestLoaded, i->second.request);
    return !in ? Poll::Failed : *in ? Poll::Ready : Poll::Waiting;
}
bool Live::put_on(int id)
{
    const auto i = bodies_.find(id);
    const auto ped = n_.ask<Handle>(n::kPlayerPed); // now, not the one from when the loading began
    if (i == bodies_.end() || !i->second.request.valid() || !ped || !ped->valid()) return false;
    if (n_.ask<Handle>(n::kPlayerPed) != ped || !worn_by(*ped)) return false; // a wrong answer must not dress a stranger
    return n_.ask<bool>(n::kApply, *ped, i->second.request, false).value_or(false);
}
void Live::drop_body(int id)
{
    const auto i = bodies_.find(id);
    if (i == bodies_.end()) return;
    drop_list(i->second.list);
    bodies_.erase(i);
}

// ---- writing ---------------------------------------------------------------------------------------------------------
bool Live::store(Who who, int place, uint32_t kit)
{
    if (place < 0 || place >= kPlaces) return false;
    PlacesAt at;
    if (n_.memory(at) == Memory::None) return n_.ask<bool>(n::kStore, hash_of(who), kit, place).value_or(false);
    const std::string what = hex(kit) + " in place " + std::to_string(place);
    if (whole_) {
        const auto r = whole_->store(who, place, kit);
        if (r.end == WholeStore::End::Done) {
            odd_.erase({who, place}); kept_.erase({who, place}); kept_trouble_.erase({who, place});
            say("stored " + what + " with all its lists: " + r.text);
            if (r.rest) {
                bool good = false;
                std::string why = "out of memory";
                for (int again = 0; again < 3 && !good; ++again) try { good = pieces_.keep(hash_of(who), place, kit); why = pieces_.why(); } catch (...) {} // another thread may have moved the game's list
                if (good && pieces_.filled_above()) kept_[{who, place}] = kit;
                if (!good) { // as below
                    clear(who, place);
                    say("  and took it out again: " + why);
                    return false;
                }
                say("  the normal way filled in " + std::to_string(pieces_.filled()) + " more values, " + std::to_string(pieces_.filled_above()) + " of them in a template");
            }
            if (const std::string f = pieces_.fields(hash_of(who), place); !f.empty()) say("  place " + std::to_string(place) + ": " + f);
            return true;
        }
        if (r.end == WholeStore::End::Broken) { say("NOT stored " + what + ": " + r.text); return false; }
        say((r.end == WholeStore::End::NotDone ? "NOT stored with all its lists: " : "stored the normal way: ") + what + ": " + r.text);
    }
    StoredPieces::Chain chain = pieces_.before(kit);
    for (int again = 0; again < 2 && !chain.ok; ++again) chain = pieces_.before(kit); // another thread may have moved the game's list
    const std::string odd = chain.ok ? std::string() : pieces_.why();
    if (!n_.ask<bool>(n::kStore, hash_of(who), kit, place).value_or(false)) return false;
    odd_.erase({who, place}); kept_.erase({who, place}); kept_trouble_.erase({who, place});
    bool good = false;
    std::string why = "out of memory";
    try { good = pieces_.complete(hash_of(who), place, kit, chain); why = pieces_.why(); } catch (...) {}
    if (!good) { // half filled in is worse than not stored: out again, and the caller puts the rest back
        clear(who, place);
        say("stored " + what + " and took it out again: " + why);
        return false;
    }
    if (pieces_.filled_above()) kept_[{who, place}] = kit;
    std::string from;
    for (std::size_t i = 1; i < chain.all.size(); ++i) { uint32_t id = 0; std::memcpy(&id, chain.all[i].raw.data(), 4); from += (from.empty() ? " from " : ", ") + hex(id); }
    if (odd.empty() && !why.empty()) odd_.insert({who, place}); // what the game stored is not the copy it should be
    if (!odd.empty() || !why.empty()) say("stored " + what + ", nothing filled in: " + (odd.empty() ? why : odd));
    else say("stored " + what + ", filled in " + std::to_string(pieces_.filled()) + " values" + (pieces_.filled_above() ? " (" + std::to_string(pieces_.filled_above()) + " of them in a template)" : std::string()) + from);
    if (odd.empty() && why.empty() && !pieces_.note().empty()) say("  " + pieces_.note());
    if (chain.all.size() > 1) say("  before: " + StoredPieces::templates(chain));
    if (const std::string f = pieces_.fields(hash_of(who), place); !f.empty()) say("  place " + std::to_string(place) + ": " + f);
    return true;
}
swap::Stored Live::stored_piece(Who who, int place, Kit piece)
{
    swap::Stored is = pieces_.look(hash_of(who), place, piece);
    if (is == swap::Stored::Unknown) return is;
    if (odd_.contains({who, place})) is = swap::Stored::Unreadable;
    static constexpr const char* words[] = {"", "complete", "small gaps", "NOT COMPLETE, would not show after a restart", "can't be checked"};
    std::string t = hex(piece.id) + ": " + words[static_cast<int>(is)] + (pieces_.why().empty() ? "" : " (" + pieces_.why() + ")");
    if (whole_) if (const std::string lists = pieces_.masks_and_links(hash_of(who), place); !lists.empty()) {
        t += ". " + lists;
        if (is == swap::Stored::Whole && lists.find("NOT COMPLETE") != std::string::npos) is = swap::Stored::Gaps; // it came out of a save without them, and has no template any more
    }
    if (std::string& last = told_[{who, place}]; last != t) { say(std::string(name_of(who)) + " place " + std::to_string(place) + ", " + t); last = std::move(t); }
    return is;
}
void Live::clear(Who who, int place) { odd_.erase({who, place}); kept_.erase({who, place}); kept_trouble_.erase({who, place}); if (place >= 0 && place < kPlaces) n_.tell(n::kClearStored, hash_of(who), place); }

bool Live::write_record(Who who, uint32_t slot, const KitList& kits)
{
    if (kits.empty()) { // copying an empty list does nothing: take the pieces out of the record itself
        const auto h = record(who, slot);
        if (!h) return fail("the outfit did not answer");
        if (!valid(*h)) return true;
        const auto now = list(*h);
        if (!now) return false;
        for (Kit k : *now) n_.tell(n::kTakeOut, *h, k.id);
        const auto left = list(*h);
        return left && left->empty();
    }
    int32_t c = new_list();
    if (!valid(c)) return fail("no new list");
    if (!fill(c, kits)) { // the copy would leave the refused piece out without a word: better not write at all
        say("outfit " + hex(slot) + " not written: " + trouble_);
        drop_list(c);
        return false;
    }
    const bool yes = n_.ask<bool>(n::kCopyToRecord, hash_of(who), c, slot).value_or(false);
    // The record can have taken our list over, and then it still says no. That list is the game's now.
    const auto h = record(who, slot);
    if (!h) { unsure_.push_back({who, slot, c}); return yes; }
    if (*h == c) return true;
    drop_list(c);
    return yes;
}
void Live::set_active(Who who, uint32_t active, uint32_t last)
{
    if (n_.ask<uint32_t>(n::kGetActive, hash_of(who), false) != active) n_.tell(n::kSetActive, hash_of(who), active, false);
    if (n_.ask<uint32_t>(n::kGetActive, hash_of(who), true) != last) n_.tell(n::kSetActive, hash_of(who), last, true);
}

// ---- files -----------------------------------------------------------------------------------------------------------
std::filesystem::path Live::file(const std::string& what) const { return options_.folder / (options_.files + "-" + what + ".txt"); }
std::filesystem::path Live::file(Who who, const std::string& what) const { return file((who == Who::Lucia ? "lucia-" : "jason-") + what); }
bool Live::has_before(Who who) const { std::error_code e; return std::filesystem::exists(file(who, "before"), e); }
bool Live::keep_copy(const State& state, const KitList& body)
{
    if (has_before(state.who)) return before(state.who).has_value(); // the first one stays: that is the look before Ace
    return save_look(file(state.who, "before"), {state, body});
}
void Live::drop_after(Who who) { std::error_code e; std::filesystem::remove(file(who, "after"), e); }
std::string Live::new_name(Who who) const
{
    std::error_code e;
    const auto stamp = std::to_string(std::time(nullptr));
    std::string name = stamp; // the same for both, or nobody could tell later that they belong together
    for (int i = 2; std::filesystem::exists(file(who, "before-old-" + name), e) || std::filesystem::exists(file(who, "after-old-" + name), e); ++i) name = stamp + "-" + std::to_string(i);
    return name;
}
bool Live::keep_pair(Who who)
{
    const auto b = before(who), a = after(who);
    if (!b || !a) return true;
    const auto same = [](const std::optional<LookCopy>& x, const LookCopy& y) { return x && x->state == y.state && x->body == y.body; };
    for (auto& name : old_copies(who)) if (same(old_before(who, name), *b) && same(old_after(who, name), *a)) return true;
    const std::string name = new_name(who);
    std::error_code e;
    if (!std::filesystem::copy_file(file(who, "before"), file(who, "before-old-" + name), e) || e) return false;
    return std::filesystem::copy_file(file(who, "after"), file(who, "after-old-" + name), e) && !e;
}
bool Live::put_away(Who who)
{
    bool all = true;
    std::error_code e;
    const std::string name = new_name(who);
    for (const std::string what : {"before", "after"}) {
        if (!std::filesystem::exists(file(who, what), e)) continue;
        std::filesystem::rename(file(who, what), file(who, what + "-old-" + name), e);
        all = all && !e;
    }
    return all;
}
std::vector<std::string> Live::old_copies(Who who) const
{
    std::vector<std::pair<std::pair<long long, long long>, std::string>> all; // time, number, name
    const std::string start = file(who, "before-old-").stem().string();
    std::error_code e;
    for (std::filesystem::directory_iterator i(options_.folder, e), end; !e && i != end; i.increment(e)) {
        if (i->path().extension() != ".txt") continue;
        const std::string name = i->path().stem().string();
        if (!name.starts_with(start) || name.size() == start.size() || name.find_first_not_of("0123456789-", start.size()) != std::string::npos) continue;
        const std::string rest = name.substr(start.size());
        char* after = nullptr;
        const long long time = std::strtoll(rest.c_str(), &after, 10), number = *after == '-' ? std::strtoll(after + 1, nullptr, 10) : 1;
        if (std::filesystem::exists(file(who, "after-old-" + rest), e)) all.push_back({{time, number}, rest});
        e.clear();
    }
    std::sort(all.rbegin(), all.rend());
    std::vector<std::string> r;
    for (auto& a : all) r.push_back(std::move(a.second));
    return r;
}
bool Live::bring_back(Who who, const std::string& name)
{
    std::error_code e;
    if (!put_away(who)) return false;
    std::filesystem::rename(file(who, "after-old-" + name), file(who, "after"), e);
    if (e) return false;
    std::filesystem::rename(file(who, "before-old-" + name), file(who, "before"), e);
    if (!e) return true;
    std::error_code again;
    std::filesystem::rename(file(who, "after"), file(who, "after-old-" + name), again);
    return false;
}
void Live::journal(const char* line)
{
    std::ofstream out(file("journal"), std::ios::app);
    out << (played_ ? name_of(*played_) : "nobody") << " " << line << std::endl;
    say(std::string("journal: ") + line);
}
std::string Live::last_journal_line() const
{
    std::ifstream in(file("journal"));
    std::string line, last;
    while (std::getline(in, line)) if (!line.empty()) last = line;
    return last;
}

void Live::remember(const Person& p, Way way)
{
    auto& l = known_[p.id];
    if (!l.empty() && l.front() == way) return;
    std::erase(l, way);
    l.insert(l.begin(), way);
    if (l.size() > 4) l.resize(4);
    write_known();
}
void Live::read_known()
{
    std::ifstream in(file("known-outfits"));
    std::string line, id, word;
    if (!std::getline(in, line) || line != "ace-outfits 1 " + options_.build) return; // another build: find them again
    while (in >> id >> word) {
        if (word == "hidden") known_[id].push_back({0, true});
        else if (word.size() == 8 && word.find_first_not_of("0123456789abcdef") == std::string::npos) known_[id].push_back({static_cast<uint32_t>(std::stoul(word, nullptr, 16)), false});
    }
}
void Live::write_known() const
{
    std::ofstream out(file("known-outfits"), std::ios::trunc);
    out << "ace-outfits 1 " << options_.build << "\n";
    for (auto& [id, l] : known_) for (Way w : l) out << id << " " << (w.hidden ? "hidden" : hex(w.outfit)) << "\n";
}

} // namespace ace::live

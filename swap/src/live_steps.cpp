#include "ace/swap/live_steps.hpp"
#include "tables.hpp"
#include <algorithm>
#include <set>

namespace ace::swap {
using namespace detail;
namespace {
std::set<uint32_t> ids(const KitList& l) { std::set<uint32_t> s; for (Kit k : l) s.insert(k.id); return s; }
bool same_pieces(KitList a, KitList b)
{
    auto less = [](Kit x, Kit y) { return x.id != y.id ? x.id < y.id : x.state < y.state; };
    std::sort(a.begin(), a.end(), less); std::sort(b.begin(), b.end(), less);
    return a == b;
}
std::string hex(uint32_t v) { char b[12]; std::snprintf(b, sizeof b, "%08x", v); return b; }
bool stored_in(const State& s, uint32_t k) { return std::find(s.places.begin(), s.places.end(), k) != s.places.end(); }
Kit as_listed(const State& s, uint32_t id) // in the version the lists use
{
    for (auto& r : s.records) for (Kit k : r.kits) if (k.id == id) return k;
    return Kit{id};
}
bool many(const std::string& what) { return what.ends_with('s') || what.ends_with("teeth") || what.ends_with("feet") || what.find(',') != std::string::npos; }
std::string words_for(Who who, const std::vector<uint32_t>& list)
{
    std::string t;
    std::set<std::string> once;
    for (uint32_t k : list) if (const std::string w = kit_word(who, k); once.insert(w).second) t += (t.empty() ? "" : ", ") + w;
    return t;
}
std::vector<uint32_t> sorted(std::vector<uint32_t> v) { std::sort(v.begin(), v.end()); v.erase(std::unique(v.begin(), v.end()), v.end()); return v; }
// an empty saved outfit: the game shows the worn one
const Record* shown_outfit(const State& s) { const Record* r = s.find(s.active); return r && !(r->readable && r->kits.empty()) ? r : s.find(kWornRecord); }
constexpr const char* kChanged = "Something changed in the meantime. Try again.";
constexpr const char* kOldOnScreen = " The clothes or the look are others now, and the old ones are still on the screen. Change clothes once to see the new ones.";
} // namespace

// the parts of a state a job can change, hair rows left out: they arrive a few ticks later
bool states_match(const State& a, const State& b)
{
    if (a.places != b.places || a.active != b.active || a.last != b.last || a.records.size() != b.records.size()) return false;
    for (auto& r : a.records) { const Record* o = b.find(r.slot); if (!o || !same_pieces(r.kits, o->kits)) return false; }
    return true;
}
State but_carried(State s, const State& from)
{
    for (std::size_t i = 0; i < s.places.size(); ++i) if (carried_place(static_cast<int>(i))) s.places[i] = from.places[i];
    return s;
}
std::string what_differs(const State& was, const State& is)
{
    std::string t;
    int n = 0;
    const auto add = [&](const std::string& s) { if (++n <= 8) t += (t.empty() ? "" : "; ") + s; };
    const auto lists = [&](const std::string& name, const std::vector<std::string>& a, const std::vector<std::string>& b) {
        std::string d;
        int more = 0, some = 0;
        const auto put = [&](const char* sign, const std::string& k) { if (++some <= 6) d += std::string(" ") + sign + k; else ++more; };
        for (auto& k : a) if (std::find(b.begin(), b.end(), k) == b.end()) put("-", k);
        for (auto& k : b) if (std::find(a.begin(), a.end(), k) == a.end()) put("+", k);
        if (more) d += " and " + std::to_string(more) + " more";
        if (!d.empty()) add(name + ":" + d);
        else if (a.size() != b.size()) add(name + ": " + std::to_string(a.size()) + " -> " + std::to_string(b.size()) + " pieces");
    };
    const auto kits = [](const KitList& l) { std::vector<std::string> v; for (Kit k : l) v.push_back(hex(k.id) + "/" + hex(k.state)); return v; };
    const auto plain = [](const std::vector<uint32_t>& l) { std::vector<std::string> v; for (uint32_t k : l) v.push_back(hex(k)); return v; };
    for (std::size_t i = 0; i < was.places.size(); ++i) if (was.places[i] != is.places[i]) add("place " + std::to_string(i) + ": " + hex(was.places[i]) + " -> " + hex(is.places[i]));
    if (was.active != is.active) add("active: " + hex(was.active) + " -> " + hex(is.active));
    if (was.last != is.last) add("last: " + hex(was.last) + " -> " + hex(is.last));
    for (auto& r : was.records) {
        const Record* o = is.find(r.slot);
        if (!o) add("outfit " + hex(r.slot) + ": gone");
        else if (o->readable != r.readable) add("outfit " + hex(r.slot) + (o->readable ? ": can be read now" : ": can't be read"));
        else lists("outfit " + hex(r.slot), kits(r.kits), kits(o->kits));
    }
    for (auto& r : is.records) if (!was.find(r.slot)) add("outfit " + hex(r.slot) + ": new");
    lists("hair list", plain(was.hair_rows), plain(is.hair_rows));
    lists("other character", plain(sorted(was.other_uses)), plain(sorted(is.other_uses)));
    lists("carried", plain(was.carried), plain(is.carried));
    if (n > 8) t += "; and " + std::to_string(n - 8) + " more";
    return t.empty() ? "only the order of a list" : t;
}
bool shows_the_same(const State& was, const State& is)
{
    const auto of = [](const Record* r) { return r ? ids(r->kits) : std::set<uint32_t>{}; };
    return of(was.find(kBaseLook)) == of(is.find(kBaseLook)) && of(shown_outfit(was)) == of(shown_outfit(is));
}
bool only_the_game(const State& was, const State& is, const KitList& tried)
{
    if (was.who != is.who || was.records.size() != is.records.size()) return false;
    const auto of = [](const Record* r) { return r ? ids(r->kits) : std::set<uint32_t>{}; };
    if (!shows_the_same(was, is)) return false; // other clothes, another person, another save
    const auto looks = look_records(was);
    const auto base = of(is.find(kBaseLook));
    for (auto& r : is.records) {
        const Record* o = was.find(r.slot);
        if (!o || o->readable != r.readable) return false;
        const auto had = ids(o->kits);
        const bool look = std::find(looks.begin(), looks.end(), r.slot) != looks.end();
        // other clothes in a list that is not on just now are somebody's choice too: only what is on, the clothes or the look, may be copied there
        if (const auto is_now = ids(r.kits); !look && is_now != had && is_now != of(shown_outfit(was)) && is_now != base) return false;
        for (Kit k : r.kits) if (!had.contains(k.id) && (has(tried, k.id) || (look && !base.contains(k.id)))) return false; // a copy the game makes of the look has nothing else in it
        if (look && std::none_of(r.kits.begin(), r.kits.end(), [&](Kit k) { return is_head(is.who, k.id); })) return false;
    }
    // a piece an outfit needs has lost its place
    for (std::size_t i = 0; i < was.places.size(); ++i) if (const uint32_t k = was.places[i]; k && !carried_place(static_cast<int>(i)) && !stored_in(is, k) && !nothing_needs(is, k)) return false;
    return true;
}
KitList with_carry(KitList body, const Plan& plan, const std::function<int(uint32_t)>& worn_place)
{
    std::erase_if(body, [&](Kit k) { return std::find(plan.carry_off.begin(), plan.carry_off.end(), k.id) != plan.carry_off.end(); });
    for (Kit c : plan.carry) {
        const int place = worn_place(c.id);
        std::erase_if(body, [&](Kit k) { return k.id == c.id || (place >= 0 && worn_place(k.id) == place); });
        body.push_back(c);
    }
    return body;
}
std::vector<std::string> carry_words(const Plan& plan, const State& is, const std::function<bool(uint32_t)>& fresh)
{
    std::vector<std::string> l;
    const auto there = [&](uint32_t k) { for (int i = 0; i < kPlaces; ++i) if (carried_place(i) && is.places[static_cast<std::size_t>(i)] == k) return true; return false; };
    for (Kit k : plan.carry) {
        if (!there(k.id)) l.push_back("0x" + hex(k.id) + (fresh(k.id) ? " is not in the items menu. It will be gone after the next load." : " is not back in the items menu. Pick it there."));
        else if (fresh(k.id)) l.push_back("After loading, put 0x" + hex(k.id) + " on again in the items menu.");
    }
    for (uint32_t k : plan.carry_off) if (there(k)) l.push_back("0x" + hex(k) + " is still in the items menu. Take it off there.");
    return l;
}
KitList not_back(const State& was, const State& is)
{
    KitList l;
    for (std::size_t i = 0; i < was.places.size(); ++i) if (carried_place(static_cast<int>(i)) && was.places[i] && was.places[i] != is.places[i]) l.push_back(as_listed(was, was.places[i]));
    return l;
}
std::string not_back_words(const State& was, const State& is)
{
    std::string t;
    for (std::size_t i = 0; i < was.places.size(); ++i) if (carried_place(static_cast<int>(i)) && was.places[i] != is.places[i])
        t += was.places[i] && std::any_of(was.records.begin(), was.records.end(), [&](const Record& r) { return has(r.kits, was.places[i]); }) // no hat: outfits need it, and the game had it stored there
                ? " 0x" + hex(was.places[i]) + " has lost its storage place. It will be gone after the next load."
           : was.places[i] ? std::string(i == 0 ? " Your hat is" : i == 1 ? " Your glasses are" : " Your headphones are") + " not back yet. Put 0x" + hex(was.places[i]) + " on in the items menu."
                           : " 0x" + hex(is.places[i]) + " is still in the items menu. Take it off there.";
    return t;
}

bool nothing_needs(const State& s, uint32_t kit)
{
    const auto in = [&](const std::vector<uint32_t>& l) { return std::find(l.begin(), l.end(), kit) != l.end(); };
    return !in(s.other_uses) && !in(s.carried) && std::none_of(s.records.begin(), s.records.end(), [&](const Record& r) { return !r.readable || has(r.kits, kit); });
}
bool only_a_twin_gone(const State& now, const State& was)
{
    State s = now;
    for (std::size_t i = 0; i < s.places.size(); ++i) if (!s.places[i] && was.places[i] && (stored_in(now, was.places[i]) || nothing_needs(was, was.places[i]))) s.places[i] = was.places[i];
    return states_match(s, was);
}
// stored pieces that are in no place any more: how many of them an outfit uses, and how many none does
static std::pair<int, int> without_place(const State& now, const State& was)
{
    std::pair<int, int> n;
    for (std::size_t i = 0; i < was.places.size(); ++i) if (const uint32_t k = was.places[i]; k && !carried_place(static_cast<int>(i)) && !stored_in(now, k)) ++(nothing_needs(was, k) ? n.second : n.first);
    return n;
}
std::string spare_gone(const State& now, const State& was)
{
    const auto [used, spare] = without_place(now, was);
    std::string t;
    if (spare) t += spare == 1 ? " One stored piece that no outfit uses is gone." : " " + std::to_string(spare) + " stored pieces that no outfit uses are gone.";
    if (used) t += used == 1 ? " One piece has no storage place any more. The game says it needs none." : " " + std::to_string(used) + " pieces have no storage place any more. The game says they need none.";
    return t;
}
std::string stored_word(Who who, uint32_t kit) { return std::string("the ") + kit_word(who, kit); }
bool is_core(Who who, uint32_t kit)
{
    const Role r = role_of(who, kit);
    return r == Role::Head || r == Role::Eyes || r == Role::Hair || is_head(who, kit) || kind(who, kit) == Kind::Style;
}
std::vector<uint32_t> broken_core(Game& game, const State& now)
{
    std::vector<uint32_t> r;
    for (int i = 0; i < kPlaces; ++i) if (const uint32_t k = now.places[static_cast<std::size_t>(i)]; k && !carried_place(i) && is_core(now.who, k) && game.stored_piece(now.who, i, as_listed(now, k)) == Stored::WontShow) r.push_back(k);
    return r;
}
std::string store_sentence(Stored is, const std::string& what)
{
    if (is == Stored::Unreadable) return "Ace can't check in this game version if " + what + (many(what) ? " are" : " is") + " stored completely. Nothing was changed.";
    return "Ace could not store " + what + " completely. " + (many(what) ? "They" : "It") + " would be gone after a restart. Nothing was changed.";
}

KitList planned_body(const State& now, const Plan& plan, const KitList& body)
{
    // what was drawn: the base look and the outfit that was on. What will be: the same two after the change
    const Record* worn_now = shown_outfit(now);
    KitList was, will;
    auto add = [](KitList& to, const KitList& l) { to.insert(to.end(), l.begin(), l.end()); };
    if (const Record* r = now.find(kBaseLook)) add(was, r->kits);
    if (worn_now) add(was, worn_now->kits);
    const State after = after_plan(now, plan);
    if (const Record* r = after.find(kBaseLook)) add(will, r->kits);
    if (const Record* r = shown_outfit(after)) add(will, r->kits);
    const auto old_ids = ids(was), new_ids = ids(will);
    const bool new_head = std::any_of(will.begin(), will.end(), [&](Kit k) { return is_head(now.who, k.id); });
    const bool new_style = std::any_of(will.begin(), will.end(), [&](Kit k) { return kind(now.who, k.id) == Kind::Style; });
    KitList out;
    for (Kit k : body) {
        if (!new_ids.contains(k.id) && (old_ids.contains(k.id) || (new_head && is_head(now.who, k.id)) || (new_style && kind(now.who, k.id) == Kind::Style))) continue;
        out.push_back(k);
    }
    for (Kit k : will) {
        const auto i = std::find_if(out.begin(), out.end(), [&](Kit o) { return o.id == k.id; });
        // listed and not on the body: something hides it, so leave it. But never a head or eyes of the person asked for: those
        // can have fallen off after a load, and she would stay without them while everything says "done"
        const Role role = role_of(now.who, k.id);
        const bool face = plan.person && (plan.parts & kFace) && (role == Role::Head || role == Role::Eyes);
        if (i == out.end()) { if (face || !old_ids.contains(k.id)) out.push_back(k); }
        else i->state = k.state;
    }
    return out;
}

Job::~Job()
{
    drop_body();
    for (auto& l : loading_) game_.release(l.request);
    let_go(held_); let_go(older_);
}
void Job::let_go(std::vector<Held>& held) { for (auto& x : held) game_.release(x.request); held.clear(); }
void Job::release_all() { if (!busy()) { let_go(held_); let_go(older_); } }
void Job::drop_body() { if (dressing_) game_.drop_body(dressing_); dressing_ = 0; worn_at_ = -1; }

void Job::let_go_of_older()
{
    std::set<uint32_t> on = ids(target_);
    for (auto& r : want_.records) for (Kit k : r.kits) on.insert(k.id);
    auto needed = [&](const Person& p) {
        if (p.who != who_) return true; // the other character still wears that
        auto any = [&](const KitList& l) { return std::any_of(l.begin(), l.end(), [&](Kit k) { return !is_own(who_, k.id) && on.contains(k.id); }); };
        for (auto* l : {&p.face, &p.hair, &p.body, &p.outfit, &p.worn, &p.pieces}) if (any(kits(*l))) return true;
        for (auto& c : clothes_of(p)) if (any(c.kits)) return true;
        return false;
    };
    for (auto& x : older_) if (x.sure ? x.who != who_ || on.contains(x.sure) : needed(*x.from)) held_.push_back(x); else game_.release(x.request);
    older_.clear();
}

void Job::stop(Phase phase, std::string message)
{
    phase_ = phase; // first: whatever goes wrong below, the job has ended
    drop_body();
    if (phase == Phase::Stopped || phase == Phase::Broken) {
        for (auto& l : loading_) game_.release(l.request);
        loading_.clear();
        // the look from before is on again, or still: only this job's requests go. If the new one is still on, all stay
        if (phase == Phase::Stopped && !body_changed_) let_go(held_);
        held_.insert(held_.end(), older_.begin(), older_.end());
        older_.clear();
        game_.journal(phase == Phase::Broken ? "broken" : uneven_ ? "done: put back, but the hat, glasses or headphones are others" : "done: nothing changed");
    }
    log_.push_back(message);
    message_ = std::move(message);
}

void Job::fail(std::string message)
{
    log_.push_back("failed: " + message);
    if (worn_at_ < 0) drop_body(); // else the person may still be dressing: put_back() waits for that first
    message_ = std::move(message);
    if (!body_changed_) return stop(Phase::Stopped, message_);
    phase_ = Phase::PutBack;
    since_ = -1;
}

void Job::start(Who who, const Request& request, int64_t now_ms, const KitList* old_body)
{
    if (busy()) return;
    older_.insert(older_.end(), held_.begin(), held_.end()); // the look that is on needs them until the next one is
    held_.clear();
    who_ = who; request_ = request;
    has_before_ = request.before != nullptr; has_last_ = request.after != nullptr; has_old_body_ = old_body != nullptr;
    if (has_before_) before_ = *request.before;
    if (has_last_) last_ = *request.after;
    if (has_old_body_) old_body_ = *old_body;
    request_.before = has_before_ ? &before_ : nullptr;
    request_.after = has_last_ ? &last_ : nullptr;
    plan_ = {}; message_.clear(); store_problem_.clear(); warnings_.clear(); log_.clear(); sources_.clear(); target_.clear();
    body_changed_ = cancel_ = rows_sent_ = early_save_ = uneven_ = for_a_moment_ = false;
    agreed_.clear(); left_out_.clear(); seen_on_.clear();
    steady_ = 0; follows_ = hat_tries_ = 0;
    started_ = since_ = now_ms;
    phase_ = Phase::Check;
}
void Job::answer(bool go_on)
{
    if (phase_ != Phase::Ask) return;
    if (!go_on) return stop(Phase::Stopped, "Nothing was changed.");
    for (auto& k : plan_.will_not_stay) agreed_.push_back(k.kit);
    phase_ = Phase::Check; // the player may have thought for a while: read everything again
}
void Job::cancel() { if (phase_ < Phase::Write) cancel_ = true; }

void Job::tick(int64_t now)
{
    if (!busy() || phase_ == Phase::Ask) { if (phase_ == Phase::Ask && cancel_) stop(Phase::Stopped, "Nothing was changed."); return; }
    if (cancel_ && phase_ < Phase::Write) { cancel_ = false; return fail("Cancelled. Nothing was changed."); }
    if (phase_ < Phase::Hair && !game_.ready(who_)) return fail("This can't be done right now. Try again when you are on foot and nothing is loading.");
    switch (phase_) {
    case Phase::Check: check(now); break;
    case Phase::Load: load(now); break;
    case Phase::Dress: case Phase::Settle: dress(now); break;
    case Phase::Write: write(now); break;
    case Phase::Hair: hair(now); break;
    case Phase::PutBack: put_back(now); break;
    case Phase::WaitSave: {
        State s;
        const bool saving = game_.saving();
        if (early_save_) { // it may hold only a part of the change: wait for the next one
            saves_ = game_.save_count();
            early_save_ = saving;
        } else if (saving) {
            since_ = -1; // the count goes up when a save starts, so it must have been quiet for a while
        } else if (game_.save_count() != saves_) {
            if (since_ < 0) since_ = now;
            if (now - since_ < limits_.settle) break;
            if (!game_.read_state(who_, s) || (!states_match(s, want_) && !only_the_game(want_, s, {}))) return stop(Phase::NotSaved, "The game has saved, but something else has changed too. Look at the character before you go on.");
            game_.journal("done: saved");
            if (!plan_.will_not_stay.empty()) return stop(Phase::Done, "The game has saved. The pieces that can't be kept will be gone after the next load.");
            return stop(Phase::Done, "The game has saved. If that was its autosave, save in your own slot too. After loading, wait a few seconds until the look is complete.");
        }
        if (now - started_ > limits_.saved) {
            if (!game_.read_state(who_, s) || (!states_match(s, want_) && !only_the_game(want_, s, {}))) return stop(Phase::NotSaved, "Something has changed since. Look at the character before you save.");
            return stop(Phase::NotSaved, "Not saved yet. Save the game to keep the look.");
        }
        break;
    }
    default: break;
    }
}

KitList Job::tried() const
{
    KitList l;
    for (Kit k : target_) if (!has(body_, k.id)) l.push_back(k);
    return l;
}
// The game answers when somebody is dressed anew: it makes its own copy of the look again, writes a hat into its place, or fills a list
// (seen in the game). That is no reason to stop. Ace reads it, plans again on it, and goes on when the same look comes out.
Job::Seen Job::look_again(int64_t now)
{
    State s;
    if (!game_.read_state(who_, s)) { log_.push_back("the outfits could not be read again"); return Seen::Other; }
    if (states_match(s, now_) && s.hair_rows == now_.hair_rows) return now < steady_ ? Seen::Wait : Seen::Same;
    const KitList mine = body_changed_ ? tried() : KitList{};
    const auto other = [&](const std::string& why) { log_.push_back("stops: " + why); return Seen::Other; };
    log_.push_back(std::string("changed ") + (body_changed_ ? "after" : "before") + " putting it on: " + what_differs(now_, s));
    if (!only_the_game(now_, s, mine)) return other("not the game's own answer");
    if (++follows_ > limits_.follow) return other("it does not stop changing");
    if (undoing()) { // neither the old look nor what the player did since
        const auto rows = [](const State& a, const State& b) { return sorted(a.hair_rows) == sorted(b.hair_rows); };
        // a list the game has made as a copy of another one goes back to what that one had before
        const auto copied = [&](const Record& r) -> const Record* {
            const auto is = ids(r.kits);
            const auto from = [&](const Record* q) { return q && q->slot != r.slot && ids(q->kits) == is; };
            for (const Record* q : std::initializer_list<const Record*>{now_.find(kBaseLook), shown_outfit(now_)}) if (from(q)) return q;
            for (auto& q : now_.records) if (from(&q)) return &q;
            return nullptr;
        };
        for (State* x : {&before_, &last_}) {
            const State from = *x;
            for (auto& r : s.records) if (Record *to = x->find(r.slot); to) if (const Record* o = now_.find(r.slot); o && !same_pieces(o->kits, r.kits) && same_pieces(to->kits, o->kits)) {
                const Record* q = x == &before_ && ids(o->kits) != ids(r.kits) ? copied(r) : nullptr;
                const Record* old = q ? from.find(q->slot) : nullptr;
                to->kits = old ? old->kits : r.kits;
            }
            std::vector<uint32_t> homeless;
            for (std::size_t i = 0; i < s.places.size(); ++i) if (!carried_place(static_cast<int>(i)) && x->places[i] == now_.places[i]) {
                if (const uint32_t k = x->places[i]; x == &before_ && k && !stored_in(s, k) && !nothing_needs(from, k)) homeless.push_back(k);
                x->places[i] = s.places[i];
            }
            for (const uint32_t k : homeless) { // the look that comes back needs it, and the game has taken its place just now: another one, or Undo starts anew
                std::size_t to = 0;
                for (std::size_t i = 2; i < s.places.size(); ++i) if (!carried_place(static_cast<int>(i)) && !s.places[i] && !x->places[i]) to = i;
                if (!to) return other("no room any more for " + hex(k));
                x->places[to] = k;
            }
            if (x->active == now_.active) x->active = s.active;
            if (x->last == now_.last) x->last = s.last;
            if (rows(*x, now_)) x->hair_rows = s.hair_rows;
        }
    }
    if (!body_changed_) return Seen::Again;

    KitList found;
    if (!game_.read_body(found)) return other("the person can't be read");
    for (Kit k : mine) if (has(seen_on_, k.id) && !has(found, k.id)) return other("the new look is off again: " + hex(k.id));
    const State old = now_;
    const Plan old_plan = plan_;
    const auto shows = ids(body_for_plan());
    if (!undoing() || !has_old_body_) for (std::size_t i = 0; i < s.places.size(); ++i) // the game keeps this one itself: then it needs no outfit and no place of Ace's. Undo stays exact
        if (const uint32_t k = s.places[i]; carried_place(static_cast<int>(i)) && k != old.places[i] && has(mine, k) && !has(plan_.carry, k)) request_.game_keeps.push_back(k);
    Plan fresh = make_plan(s, request_);
    if (undoing()) {
        for (Kit k : old_plan.carry) if (!has(fresh.carry, k.id)) fresh.carry.push_back(k); // the game may have it by now
        fresh.carry_off = old_plan.carry_off;
        if (fresh.status == Status::NothingToDo && !fresh.carry.empty()) fresh.status = Status::Ready;
    }
    now_ = s;
    plan_ = std::move(fresh);
    warnings_ = plan_.warnings;
    want_ = after_plan(now_, plan_);
    if (!left_out_.empty()) leave_out(std::vector<uint32_t>(left_out_));
    const bool more = std::any_of(plan_.will_not_stay.begin(), plan_.will_not_stay.end(), [&](const NotKept& k) { return std::find(agreed_.begin(), agreed_.end(), k.kit) == agreed_.end(); });
    const auto shows_now = ids(body_for_plan());
    std::string why;
    if (plan_.status != Status::Ready) why = plan_.problem.empty() ? "nothing to do" : plan_.problem;
    else if (more) why = "more would be gone after a load";
    else if (shows_now != shows) { for (uint32_t k : shows) if (!shows_now.contains(k)) why += " -" + hex(k); for (uint32_t k : shows_now) if (!shows.contains(k)) why += " +" + hex(k); why = "another look:" + why; }
    else if (const auto l = missing(true); !l.empty()) why = "not loaded: " + hex(l[0]);
    if (!why.empty()) {
        now_ = old;
        plan_ = old_plan;
        want_ = after_plan(now_, plan_);
        return other("the same look does not fit any more, " + why);
    }
    for (Kit& k : target_) if (!has(mine, k.id)) for (Kit f : found) if (f.id == k.id) k.state = f.state; // the version of the own pieces is the game's business
    if (!wrong_on(found).empty()) return other("another face or hair is on");
    { const auto rows = was_.hair_rows; was_ = but_carried(now_, was_); was_.hair_rows = rows; } // what Undo goes back to: the game's own copies too, but the hat from before
    steady_ = now + limits_.settle;
    log_.push_back("the game's own answer: planned again");
    return Seen::Wait;
}

void Job::check(int64_t now)
{
    if (!game_.read_state(who_, now_)) return stop(Phase::Stopped, "The outfits can't be read. Nothing was changed.");
    was_ = now_;
    const bool body_read = game_.read_body(body_);
    if (!body_read || std::none_of(body_.begin(), body_.end(), [&](Kit k) { return is_head(who_, k.id); })) {
        // No head: not there yet, or one that can't show because it was stored without its textures. The way back from that
        // must not be closed, so Undo only waits a while
        const bool undo = request_.kind == Request::Kind::Undo || request_.kind == Request::Kind::UndoAnyway;
        if (undo && body_read && !body_.empty() && now - started_ < 5'000) return;
        if (!undo || !body_read || body_.empty())
            return stop(Phase::Stopped, "The character has not finished loading. Try again.");
        log_.push_back("no head on the character: Undo goes on without it");
    }
    plan_ = make_plan(now_, request_);
    if (request_.kind == Request::Kind::Person) { // a piece that is stored already is not stored again: putting the same person on does not mend it
        std::set<uint32_t> wanted;
        for (auto* id : {&request_.person, &request_.face_from, &request_.hair_from}) if (const Person* p = id->empty() ? nullptr : find_person(who_, *id)) for (auto* l : {&p->face, &p->hair}) for (Kit k : kits(*l)) wanted.insert(k.id);
        std::vector<uint32_t> bad = broken_core(game_, now_);
        std::erase_if(bad, [&](uint32_t k) { return !wanted.contains(k); });
        if (!bad.empty()) {
            const std::string what = words_for(who_, bad);
            return stop(Phase::Stopped, "The " + what + " in this save " + (many(what) ? "are" : "is") + " not complete. Press Undo and save. Close the game and start it again. Then put the look on.");
        }
    }
    if (plan_.status == Status::NothingToDo) {
        // the outfits are right. But the game can still draw a broken copy from before
        if (const Record* base = now_.find(kBaseLook); base && request_.kind == Request::Kind::Person && std::any_of(base->kits.begin(), base->kits.end(), [&](Kit k) { return role_of(who_, k.id) == Role::Eyes; })
            && std::none_of(body_.begin(), body_.end(), [&](Kit k) { return role_of(who_, k.id) == Role::Eyes; }))
            return stop(Phase::Stopped, "This look is already on, but the eyes are not on screen. If you have saved, close the game and start it again.");
        return stop(Phase::Stopped, "This look is already on.");
    }
    if (plan_.status != Status::Ready) return stop(Phase::Stopped, plan_.problem);
    if (after_plan(now_, plan_) == now_ && std::all_of(plan_.carry.begin(), plan_.carry.end(), [&](Kit k) { return stored_in(now_, k.id) && std::find(body_.begin(), body_.end(), k) != body_.end(); })
        && plan_.carry_off.empty()) return stop(Phase::Stopped, "This look is already on.");
    warnings_ = plan_.warnings;
    // ask again when something else would be lost than what the player agreed to
    if (std::any_of(plan_.will_not_stay.begin(), plan_.will_not_stay.end(), [&](const NotKept& k) { return std::find(agreed_.begin(), agreed_.end(), k.kit) == agreed_.end(); })) {
        message_ = "Some pieces will be gone after the next load. Go on?";
        phase_ = Phase::Ask;
        return;
    }
    const bool undo = request_.kind == Request::Kind::Undo || request_.kind == Request::Kind::UndoAnyway;
    if (!undo && !has_before_ && !game_.keep_copy(now_, body_)) return stop(Phase::Stopped, "The copy for Undo could not be written. Nothing was changed.");
    log_.push_back("places needed " + std::to_string(plan_.needed) + ", room " + std::to_string(plan_.room));
    want_ = after_plan(now_, plan_);
    for (uint32_t k : unloaded_now()) // rarely more than the new pieces: something let go of a piece that is in a list
        if (std::find(plan_.must_load.begin(), plan_.must_load.end(), k) == plan_.must_load.end() && std::find(plan_.may_load.begin(), plan_.may_load.end(), k) == plan_.may_load.end()) plan_.must_load.push_back(k);
    begin_load(now);
}

// The game leaves out silently what it has not loaded, also when the old lists are put back.
std::vector<uint32_t> Job::unloaded_now() const
{
    std::vector<uint32_t> r;
    std::set<std::pair<uint32_t, uint32_t>> once;
    for (auto& rec : plan_.records) for (auto* l : {&rec.after, &rec.before}) for (Kit k : *l) if (once.insert({k.id, k.state}).second && !game_.loaded(k)) r.push_back(k.id);
    return r;
}

std::vector<uint32_t> Job::missing(bool must) const
{
    std::vector<uint32_t> r;
    for (uint32_t id : must ? plan_.must_load : plan_.may_load) {
        Kit kit{id};
        for (auto& rec : plan_.records) for (auto* l : {&rec.before, &rec.after}) for (Kit k : *l) if (k.id == id) kit = k;
        for (Kit k : plan_.carry) if (k.id == id) kit = k;
        if (!game_.loaded(kit)) r.push_back(id);
    }
    return r;
}

// Loaded is not enough. The game can still have a piece whose outfit was let go of, or that somebody in the street wears.
// It takes the piece into a list and then takes it off the character within a second (seen in the game:
// hair on, head and eyes gone). So every new piece that is not always there needs a request of our own.
std::vector<uint32_t> Job::not_held(const std::vector<uint32_t>& of) const
{
    std::vector<uint32_t> r;
    for (uint32_t id : of) {
        if (is_own(who_, id) || !needs_place(who_, id)) continue;
        if (std::find(now_.places.begin(), now_.places.end(), id) != now_.places.end()) continue; // stored: the game keeps it
        const bool known = known_from_.contains(id);
        auto brings = [&](const Held& h) {
            if (h.sure || known) return h.sure == id;
            if (h.from->who != who_) return false;
            for (auto* l : {&h.from->face, &h.from->hair, &h.from->body, &h.from->outfit, &h.from->worn, &h.from->pieces})
                for (Kit k : kits(*l)) if (k.id == id) return true;
            for (auto& c : clothes_of(*h.from)) for (Kit k : c.kits) if (k.id == id) return true;
            return false;
        };
        if (std::none_of(held_.begin(), held_.end(), brings) && std::none_of(older_.begin(), older_.end(), brings)) r.push_back(id);
    }
    return r;
}

// Who to ask: the person first, then for each piece still missing somebody else who has the same piece.
void Job::begin_load(int64_t now)
{
    std::set<const Person*> once;
    auto add = [&](const Person* p) { if (p && p->model_key && once.insert(p).second) sources_.push_back({p, 0}); };
    if (request_.kind == Request::Kind::Person)
        for (auto* id : {&request_.person, &request_.face_from, &request_.hair_from}) if (!id->empty()) add(find_person(who_, *id));
    // A head can have come with somebody else's outfit. When it is only still there, it goes off the person within a second, and
    // no outfit asked for now shows that it lacks it. So the outfits that are known to have brought it come first
    known_from_.clear();
    for (const auto& l : {not_held(plan_.must_load), not_held(plan_.may_load)}) for (uint32_t k : l) for (int n = 0; n < 4; ++n)
        if (const int r = game_.request_bringer(k, n)) loading_.push_back({r, now, {nullptr, 0, k}, {}});
    for (auto& l : loading_) known_from_.insert(l.source.kit);
    std::vector<uint32_t> wanted = missing(true);
    for (auto& l : {not_held(plan_.must_load), missing(false), not_held(plan_.may_load)}) for (uint32_t k : l) if (std::find(wanted.begin(), wanted.end(), k) == wanted.end()) wanted.push_back(k);
    for (uint32_t kit : wanted) {
        int n = 0;
        for (const Person* p : people_with_kit(who_, kit)) { add(p); if (++n == 3) break; }
    }
    since_ = now;
    phase_ = Phase::Load;
    load(now);
}

void Job::load(int64_t now)
{
    auto must = missing(true), may = missing(false), loose = not_held(plan_.must_load);
    auto look_again = [&] { must = missing(true); may = missing(false); loose = not_held(plan_.must_load); for (uint32_t k : not_held(plan_.may_load)) loose.push_back(k); };
    look_again();
    auto all_there = [&] { return must.empty() && may.empty() && loose.empty(); };
    const bool late = now - since_ > limits_.all_requests;
    for (std::size_t i = 0; i < loading_.size();) { // finished requests
        Loading l = loading_[i];
        Poll p = game_.poll(l.request);
        if (l.source.kit) {
            if (p == Poll::Waiting && now - l.since <= limits_.request && !late) { ++i; continue; }
            loading_.erase(loading_.begin() + static_cast<std::ptrdiff_t>(i));
            if (p == Poll::Ready) held_.push_back({l.request, nullptr, l.source.kit, who_});
            else { // when none of them comes, the people who have the piece are asked as ever
                game_.release(l.request);
                if (std::none_of(loading_.begin(), loading_.end(), [&](const Loading& x) { return x.source.kit == l.source.kit; }) && std::none_of(held_.begin(), held_.end(), [&](const Held& x) { return x.sure == l.source.kit; })) known_from_.erase(l.source.kit);
            }
            look_again();
            continue;
        }
        const auto here = [&](uint32_t k) { return std::find(must.begin(), must.end(), k) == must.end() && std::find(may.begin(), may.end(), k) == may.end(); };
        // it still says "waiting", but all that was missing has come: that is the one, keep it
        if (p == Poll::Waiting && !l.lacked.empty() && std::all_of(l.lacked.begin(), l.lacked.end(), here)) p = Poll::Ready;
        if (p == Poll::Waiting && now - l.since <= limits_.request && !late && !all_there()) { ++i; continue; }
        loading_.erase(loading_.begin() + static_cast<std::ptrdiff_t>(i));
        // keep only what may have brought something: a model can have more than a hundred outfits
        const std::size_t open = loose.size();
        if (p == Poll::Ready) held_.push_back({l.request, l.source.from});
        look_again();
        auto still = [&](uint32_t k) { return std::find(must.begin(), must.end(), k) != must.end() || std::find(may.begin(), may.end(), k) != may.end(); };
        if (p == Poll::Ready) { std::vector<uint32_t> came; for (uint32_t k : l.lacked) if (!still(k)) came.push_back(k); if (!came.empty()) game_.came_with(l.request, came); }
        // one that brought nothing only counts as holding when nothing is missing: the piece may come with another outfit
        if (p == Poll::Ready && std::all_of(l.lacked.begin(), l.lacked.end(), still) && (loose.size() == open || !(must.empty() && may.empty()))) { held_.pop_back(); game_.release(l.request); look_again(); }
        else if (p != Poll::Ready) { game_.release(l.request); look_again(); }
        // the same person may bring the rest with another outfit. For pieces that are there and only want holding, a few tries do
        if (!all_there() && l.source.attempt + 1 < (must.empty() && may.empty() ? 3 : limits_.attempts)) sources_.push_back({l.source.from, l.source.attempt + 1});
    }
    if (all_there()) {
        for (auto& l : loading_) held_.push_back({l.request, l.source.from, l.source.kit, who_});
        loading_.clear();
    } else if (!late) {
        std::vector<uint32_t> lacked = must;
        lacked.insert(lacked.end(), may.begin(), may.end());
        while (static_cast<int>(loading_.size()) < limits_.at_once && !sources_.empty()) {
            const Source s = sources_.front(); sources_.pop_front();
            if (const int r = game_.request(*s.from, s.attempt)) loading_.push_back({r, now, s, lacked});
        }
        if (!loading_.empty()) return;
    }
    if (!must.empty()) {
        for (uint32_t k : must) log_.push_back(std::string("not loaded: ") + kit_word(who_, k) + " " + hex(k));
        for (auto& r : now_.records) for (Kit k : r.kits) if (std::find(must.begin(), must.end(), k.id) != must.end())
            return stop(Phase::Stopped, "A piece of the look that is on now is not loaded any more. Load your last save, then try again.");
        return stop(Phase::Stopped, not_loaded()); // never "no face"
    }
    // nobody could be asked to hold these: go on, the look at the character afterwards decides
    for (uint32_t k : loose) if (std::find(may.begin(), may.end(), k) == may.end()) log_.push_back(std::string("not held: ") + kit_word(who_, k) + " " + hex(k));
    if (!may.empty() && !leave_out(may)) return stop(Phase::Stopped, not_loaded());
    // now that everything is there: dress
    phase_ = Phase::Dress;
    since_ = now;
    target_ = request_.kind == Request::Kind::Undo && has_old_body_ ? old_body_ : body_for_plan();
    if (request_.kind == Request::Kind::Undo && has_old_body_) for (Kit& c : plan_.carry) {
        if (const auto b = std::find_if(old_body_.begin(), old_body_.end(), [&](Kit k) { return k.id == c.id; }); b != old_body_.end()) c = *b;
        else for_a_moment_ = true; // it was in the items menu, and not worn
    }
    if (for_a_moment_) target_ = with_carry(std::move(target_));
    if (request_.kind == Request::Kind::Person) { // it would not show, and trying it on would only say "another face"
        std::vector<uint32_t> bad;
        for (Kit k : target_) if (is_core(who_, k.id) && game_.drawn_piece(k) == Stored::WontShow) { bad.push_back(k.id); log_.push_back("the game still has the broken copy: " + hex(k.id)); }
        if (!bad.empty()) return fail("The game still has the incomplete " + words_for(who_, bad) + " from a save you loaded. Nothing was changed. If you pressed Undo, save now. Then close the game, start it again and put the look on.");
    }
    dressing_ = game_.prepare_body(target_);
    if (!dressing_) return fail("The game refused a piece of this look. Nothing was changed.");
}

std::string Job::not_loaded() const { return undoing() ? "Couldn't load the old look. Nothing was changed. Try again." : "Couldn't load this person. Try again."; }

KitList Job::body_for_plan() const { return with_carry(planned_body(now_, plan_, body_)); }
// a new hat takes the place of the one that is worn
KitList Job::with_carry(KitList body) const { return swap::with_carry(std::move(body), plan_, [&](uint32_t k) { return game_.worn_place(k); }); }

// small things that did not load (a make-up detail, a tattoo): go on without them and say so
bool Job::leave_out(const std::vector<uint32_t>& kits)
{
    if (request_.kind == Request::Kind::Undo) { // the way back is exact or not at all. Only an old hat must not close it
        if (!std::all_of(kits.begin(), kits.end(), [&](uint32_t id) { return has(plan_.carry, id) && !has(request_.carry, id) && std::none_of(plan_.records.begin(), plan_.records.end(), [&](auto& r) { return has(r.after, id); }); })) return false;
        for (uint32_t id : kits) {
            std::erase_if(plan_.carry, [&](Kit k) { return k.id == id; });
            std::erase_if(old_body_, [&](Kit k) { return k.id == id; });
            warnings_.push_back("0x" + hex(id) + " is not back in the items menu. Pick it there.");
            log_.push_back("left out: " + hex(id));
        }
        left_out_ = kits;
        want_ = after_plan(now_, plan_);
        return true;
    }
    left_out_ = kits;
    std::string words;
    for (uint32_t id : kits) {
        for (auto& r : plan_.records) std::erase_if(r.after, [&](Kit k) { return k.id == id; });
        std::erase_if(plan_.carry, [&](Kit k) { return k.id == id; });
        for (auto i = plan_.store.begin(); i != plan_.store.end();) {
            if (i->kit != id) { ++i; continue; }
            plan_.places[i->place] = 0; // the place stays empty
            if (i->was) plan_.free.push_back({i->place, i->was});
            i = plan_.store.erase(i);
        }
        const std::string w = kit_word(who_, id);
        if (words.find(w) == std::string::npos) words += (words.empty() ? "" : ", ") + w;
        log_.push_back("left out: " + w + " " + hex(id));
    }
    warnings_.push_back("Left out because it did not load: " + words + ".");
    want_ = after_plan(now_, plan_);
    return true;
}

void Job::dress(int64_t now)
{
    if (phase_ == Phase::Dress) {
        const Poll p = game_.poll_body(dressing_);
        if (p == Poll::Failed || (p == Poll::Waiting && now - since_ > limits_.body)) return fail(not_loaded());
        if (p == Poll::Waiting) return;
        if (game_.saving()) { // try nothing on while the game is writing
            if (now - since_ > limits_.body + limits_.wait_for_save) fail("The game is saving. Try again in a moment.");
            return;
        }
        switch (look_again(now)) {
        case Seen::Same: break;
        case Seen::Wait: return;
        case Seen::Again: drop_body(); sources_.clear(); for_a_moment_ = false; phase_ = Phase::Check; return; // nothing was tried on yet
        case Seen::Other: return fail(kChanged);
        }
        body_changed_ = true; // also when it says no: only the read back counts
        worn_at_ = now;
        game_.put_on(dressing_); // it is let go after the wait: letting go drops the request, and the person may still be dressing
        phase_ = Phase::Settle;
        since_ = now;
        return;
    }
    if (now - since_ < limits_.look) return; // long enough for the game to take off what nobody holds
    drop_body();
    KitList found;
    if (!game_.read_body(found)) return fail("The character can't be read. Try again.");
    if (std::string wrong = wrong_on(found); !wrong.empty()) return fail(std::move(wrong));
    if (!game_.covered(want_, undoing() && has_old_body_ ? &target_ : nullptr, found)) return fail(undoing() ? "The old look did not come on right. Nothing was changed. Try again." : "The game did not show some of the clothes. The old look is back.");
    seen_on_ = std::move(found);
    phase_ = Phase::Write;
    since_ = now;
}

std::string Job::wrong_on(const KitList& found)
{
    // head, eyes and hairstyle on screen must be exactly the ones that were asked for
    auto pick = [&](const KitList& l) {
        std::set<uint32_t> s;
        for (Kit k : l) if (is_head(who_, k.id) || kind(who_, k.id) == Kind::Style || role_of(who_, k.id) == Role::Hair) s.insert(k.id);
        return s;
    };
    const auto want = pick(target_), got = pick(found);
    if (want != got) {
        for (uint32_t k : want) if (!got.contains(k)) log_.push_back(std::string("wanted ") + kit_word(who_, k) + " " + hex(k));
        for (uint32_t k : got) if (!want.contains(k)) log_.push_back(std::string("found ") + kit_word(who_, k) + " " + hex(k));
        std::string all, gone;
        for (Kit k : found) all += " " + hex(k.id);
        for (Kit k : target_) if (std::none_of(found.begin(), found.end(), [&](Kit f) { return f.id == k.id; })) gone += " " + hex(k.id) + (game_.loaded(k) ? "" : "(not loaded)");
        log_.push_back("asked for " + std::to_string(target_.size()) + ", on the body (" + std::to_string(found.size()) + "):" + all);
        log_.push_back("asked for and not there:" + (gone.empty() ? std::string(" nothing") : gone) + "; requests held: " + std::to_string(held_.size() + older_.size()));
        return undoing() ? "The old look did not come on right. Nothing was changed. Try again." : "The game showed another face or hair than the one picked. The old look is back.";
    }
    for (uint32_t k : plan_.carry_off) if (has(found, k) && !has(target_, k)) {
        log_.push_back("still on: " + hex(k));
        return "The game did not take off 0x" + hex(k) + ". Nothing was changed. Try again.";
    }
    for (const CustomHash& c : request_.custom) if (has(found, c.kit) && !has(target_, c.kit)) {
        log_.push_back("custom hash still on: " + hex(c.kit));
        return "A custom hash did not come off. The old look is back.";
    }
    if (plan_.person && (plan_.parts & kFace)) {
        const FaceCheck c = check_face(*plan_.person, found, {}, kFace, request_.keep_own_skin);
        for (uint32_t k : c.missing) if (std::any_of(target_.begin(), target_.end(), [&](Kit t) { return t.id == k; })) {
            log_.push_back(std::string("missing ") + kit_word(who_, k) + " " + hex(k));
            return "A part of the face did not show up. The old look is back.";
        }
    }
    return {};
}

void Job::write(int64_t now)
{
    if (game_.saving()) { // never write into a running save
        if (now - since_ > limits_.wait_for_save) fail("The game is saving. Try again in a moment.");
        return;
    }
    if (const Seen seen = look_again(now); seen == Seen::Wait) return;
    else if (seen != Seen::Same) return fail(kChanged);
    const auto carried = [&](Kit c) { for (int i = 0; i < kPlaces; ++i) if (carried_place(i) && now_.places[i] == c.id) return true; return false; };
    if (now - since_ < limits_.look && !std::all_of(plan_.carry.begin(), plan_.carry.end(), carried)) return; // the game writes that place itself, when it is ready to
    if (for_a_moment_) { // the game has it: off again
        for_a_moment_ = false;
        target_ = old_body_;
        dressing_ = game_.prepare_body(target_);
        if (!dressing_) return fail("The game refused a piece of this look.");
        phase_ = Phase::Dress;
        since_ = now;
        return;
    }
    if (!unloaded_now().empty()) return fail("A piece is not loaded any more. Try again. If it stays like this, load your last save.");
    game_.journal("started");
    saves_ = game_.save_count();
    if (!write_all()) {
        log_.push_back("writing failed, putting everything back");
        const State had = now_;
        if (!restore_all()) return stop(Phase::Broken, "Something went wrong. Don't save. Load your last save.");
        return fail((store_problem_.empty() ? "The look could not be stored. The old look is back." : store_problem_) + spare_gone(now_, had));
    }
    carried_words();
    rows_sent_ = false;
    since_ = now;
    phase_ = Phase::Hair;
    hair(now); // in the same tick: a save between the two would bring the barber's haircut back over the new look
}

void Job::carried_words()
{
    const auto fresh = [&](uint32_t k) { return has(request_.carry, k) || std::find(request_.game_keeps.begin(), request_.game_keeps.end(), k) != request_.game_keeps.end(); };
    Plan p = plan_;
    std::erase_if(p.carry_off, [&](uint32_t k) { return std::find(request_.take_off.begin(), request_.take_off.end(), k) != request_.take_off.end(); }); // it was in the items menu before that too
    for (auto& w : carry_words(p, now_, fresh)) warnings_.push_back(std::move(w));
}
// Somebody took a hat for the game's own: it says so, and never "nothing was changed"
std::string Job::ending(std::string why)
{
    State s;
    const bool same_save = game_.ready(who_) && game_.read_state(who_, s) && only_the_game(but_carried(now_, s), s, {});
    const bool tried_one = std::any_of(plan_.carry.begin(), plan_.carry.end(), [&](Kit k) { return has(target_, k.id); });
    const std::string left = same_save ? not_back_words(was_, s) : tried_one ? " Your hat, glasses or headphones may be others now. Look in the items menu." : ""; // another save, or it can't be read
    if (left.empty()) return why;
    uneven_ = true;
    for (const std::string_view no : {" Nothing was changed.", " Nothing was stored.", " The old look is back."}) if (const auto at = why.find(no); at != std::string::npos) why.erase(at, no.size());
    return why + left;
}

// Everything below runs in one tick. Places first, because a list only takes pieces the game knows. What the old look has
// stored goes last: once cleared, the game may not know the piece any more, and then it could not be put back.
bool Job::stored_well(int place, uint32_t kit)
{
    const Stored is = game_.stored_piece(who_, place, as_listed(want_, kit));
    if (is == Stored::Unknown || is == Stored::Whole) return true;
    const std::string what = stored_word(who_, kit);
    log_.push_back(std::string(is == Stored::Gaps ? "small gaps in " : is == Stored::WontShow ? "would not show after a restart: " : "can't be checked: ") + what + " " + hex(kit));
    if (is == Stored::Gaps) return true;
    // the way back must stay open, also to a look that had this fault before Ace came
    const bool undo = request_.kind == Request::Kind::Undo || request_.kind == Request::Kind::UndoAnyway;
    if (!undo && is_core(who_, kit)) { store_problem_ = store_sentence(is, what); return false; }
    std::string w = is == Stored::WontShow ? "Not stored completely: " + std::string(kit_word(who_, kit)) + ". It may be gone after a restart." : std::string("Ace can't check in this game version if everything is stored completely.");
    if (std::find(warnings_.begin(), warnings_.end(), w) == warnings_.end()) warnings_.push_back(std::move(w));
    return true;
}

bool Job::write_all()
{
    auto now_at = [&](uint32_t kit) { const auto i = std::find(now_.places.begin(), now_.places.end(), kit); return i == now_.places.end() ? -1 : static_cast<int>(i - now_.places.begin()); };
    auto late = [&](const Placed& x) { return x.was || now_at(x.kit) >= 0; };
    auto wrong = [&](const char* what) { log_.push_back(std::string("wrong after: ") + what); return false; };
    State wanted = want_;
    wanted.other_uses.insert(wanted.other_uses.end(), now_.other_uses.begin(), now_.other_uses.end());
    std::set<uint32_t> said_yes;
    // The way back must not fail for a stored piece that nothing uses, or that needs no place: its place stays empty then
    auto without_it = [&](const Placed& x) {
        if (!undoing() || !(nothing_needs(wanted, x.kit) || (said_yes.contains(x.kit) && needs_none(x.kit)))) return false;
        log_.push_back("not stored again, and nothing needs that: " + hex(x.kit));
        want_.places[x.place] = 0;
        return true;
    };
    State s;
    for (auto& x : plan_.store) if (!late(x) && game_.store(who_, x.place, x.kit)) said_yes.insert(x.kit);
    if (!game_.read_state(who_, s)) return wrong("storing");
    if (undoing()) { // a second try, before "it needs none" is believed
        bool again = false;
        for (auto& x : plan_.store) if (!late(x) && !s.places[x.place]) { game_.store(who_, x.place, x.kit); again = true; }
        if (again && !game_.read_state(who_, s)) return wrong("storing");
    }
    for (auto& x : plan_.store) if (!late(x) && s.places[x.place] != x.kit && (s.places[x.place] || !without_it(x))) return wrong(("storing " + std::string(kit_word(who_, x.kit)) + " " + hex(x.kit) + (said_yes.contains(x.kit) ? ", the game said yes" : ", refused")).c_str());
    for (auto& x : plan_.store) if (!late(x) && s.places[x.place] == x.kit && !stored_well(x.place, x.kit)) return wrong("storing in full");

    for (auto& r : plan_.records) game_.write_record(who_, r.slot, r.after);
    if (s.active != plan_.active || s.last != plan_.last) game_.set_active(who_, plan_.active, plan_.last);
    if (!game_.read_state(who_, s) || s.active != plan_.active || s.last != plan_.last) return wrong("the outfits");
    for (auto& r : now_.records) {
        const Record *got = s.find(r.slot), *want = want_.find(r.slot);
        if (!got || !same_pieces(got->kits, want->kits)) { log_.push_back("outfit " + hex(r.slot)); return wrong("the outfits"); }
        if (got->kits != want->kits) log_.push_back("the game keeps another order in " + hex(r.slot));
    }
    // very little room: a new piece takes the place of an old one. One at a time, so at most one can go wrong
    for (auto& x : plan_.store) if (late(x)) {
        if (x.was) game_.clear(who_, x.place);
        if (const int from = now_at(x.kit); from >= 0 && from != x.place) game_.clear(who_, from);
        bool there = false; // the old piece may be gone for good now, so this is worth a second try
        for (int i = 0; i < 2 && !there; ++i) { if (game_.store(who_, x.place, x.kit)) said_yes.insert(x.kit); there = game_.read_state(who_, s) && s.places[x.place] == x.kit; }
        if (!there && !s.places[x.place] && without_it(x)) continue;
        if (!there) return wrong("taking over a place");
        if (!stored_well(x.place, x.kit)) return wrong("storing in full");
    }
    // everything is right. An old piece that stays stored only wastes a place: the next swap tries again
    for (auto& f : plan_.free) if (s.places[f.place] == f.kit) game_.clear(who_, f.place);
    if (game_.read_state(who_, s)) for (auto& f : plan_.free) if (s.places[f.place] == f.kit) { want_.places[f.place] = f.kit; log_.push_back("still stored: " + hex(f.kit)); }
    if (undoing() && has_before_) {
        const auto [used, spare] = without_place(want_, before_);
        if (spare) warnings_.push_back(spare == 1 ? "One stored piece could not go back into its place. No outfit uses it." : std::to_string(spare) + " stored pieces could not go back into their places. No outfit uses them.");
        if (const int n = used - static_cast<int>(plan_.will_not_stay.size()); n > 0) warnings_.push_back(n == 1 ? "One piece did not get its storage place back. It should need none." : std::to_string(n) + " pieces did not get their storage places back. They should need none.");
    }
    return true;
}
// The game said yes and stored nothing: that is its answer for a piece it always has. Never believed for a face or hair, nor the first time
bool Job::needs_none(uint32_t kit) const { return !is_core(who_, kit) && game_.loaded(as_listed(now_, kit)); }

bool Job::restore_all()
{
    std::set<uint32_t> said_yes;
    const auto store = [&](int i) { const uint32_t k = now_.places[i]; if (game_.store(who_, i, k)) said_yes.insert(k); };
    for (int attempt = 0; attempt < 2; ++attempt) {
        State s;
        if (!game_.read_state(who_, s)) continue;
        // old pieces back into their places first, then the lists that need them, then what this job stored goes
        s = but_carried(std::move(s), now_); // never Ace's to write
        for (int i = 0; i < kPlaces; ++i) if (s.places[i] != now_.places[i] && now_.places[i]) { if (s.places[i]) game_.clear(who_, i); }
        for (int i = 0; i < kPlaces; ++i) if (s.places[i] != now_.places[i] && now_.places[i]) store(i);
        for (auto& r : now_.records) if (const Record* x = s.find(r.slot); x && x->kits != r.kits) game_.write_record(who_, r.slot, r.kits);
        for (int i = 0; i < kPlaces; ++i) if (!now_.places[i] && s.places[i]) game_.clear(who_, i);
        // a piece that sat in one of those places can only go home now
        if (!game_.read_state(who_, s)) continue;
        s = but_carried(std::move(s), now_);
        for (int i = 0; i < kPlaces; ++i) if (now_.places[i] && s.places[i] != now_.places[i]) store(i);
        if (s.active != now_.active || s.last != now_.last) game_.set_active(who_, now_.active, now_.last);
        if (!game_.read_state(who_, s)) continue;
        State as_was = s = but_carried(std::move(s), now_);
        if (attempt) for (int i = 0; i < kPlaces; ++i) if (const uint32_t k = now_.places[i]; k && !s.places[i] && said_yes.contains(k) && needs_none(k)) as_was.places[i] = k;
        if (only_a_twin_gone(as_was, now_)) { now_.places = s.places; return true; }
    }
    return false;
}

// The look is right already. A barber row that will not go is a warning, not a reason to take the look off.
void Job::hair(int64_t now)
{
    const bool rows = !plan_.hair_rows_out.empty() || !plan_.hair_rows_in.empty();
    bool send = false;
    if (rows && !rows_sent_) { // only with the right character: the wardrobe is found through the person who is played
        if (!game_.ready(who_) || game_.saving()) {
            if (now - since_ < limits_.hair) return;
        } else {
            rows_sent_ = send = true;
            since_ = now;
        }
    }
    if (send) {
        for (uint32_t r : plan_.hair_rows_out) game_.remove_hair_row(who_, r);
        for (uint32_t r : plan_.hair_rows_in) game_.add_hair_row(who_, r);
    }
    State s;
    const bool read = game_.read_state(who_, s);
    auto sorted = [](std::vector<uint32_t> v) { std::sort(v.begin(), v.end()); return v; };
    const bool right = read && sorted(s.hair_rows) == sorted(want_.hair_rows);
    if (!right && now - since_ < limits_.hair) return;
    if (!right) {
        for (uint32_t r : now_.hair_rows) if (read && rows_sent_ && game_.ready(who_) && std::find(want_.hair_rows.begin(), want_.hair_rows.end(), r) != want_.hair_rows.end()
            && std::find(s.hair_rows.begin(), s.hair_rows.end(), r) == s.hair_rows.end())
            return stop(Phase::Broken, "Another haircut is gone from the wardrobe. Don't save. Load your last save.");
        std::erase(warnings_, kHaircutOff); // it did not come off, so Undo has nothing of that to bring back
        warnings_.push_back(plan_.hair_rows_in.empty() ? "The game may put the barber's haircut back over this hair. If it does, pick another cut at the barber." : "The barber's haircut could not be put back. Pick it again at the barber.");
        if (read) want_.hair_rows = s.hair_rows;
    }
    game_.journal("written");
    message_ = "Done. Now save the game.";
    saves_ = game_.save_count(); // a save that began before this moment does not count
    early_save_ = game_.saving();
    let_go_of_older();
    phase_ = Phase::WaitSave;
    started_ = now;
    since_ = -1;
}

void Job::put_back(int64_t now)
{
    if (since_ < 0) { since_ = now; tries_ = 0; }
    const std::string why = message_;
    auto give_up = [&] { stop(Phase::Stopped, ending(why) + " If the character looks wrong, change clothes once or load your save." + (uneven_ ? "" : " Nothing was stored.")); };
    if (now - since_ > limits_.put_back) return give_up();
    if (!game_.ready(who_)) return drop_body(); // afterwards it can be another save: look again before doing anything
    if (worn_at_ >= 0) {
        if (now - worn_at_ < limits_.settle) return;
        drop_body();
    }
    if (!dressing_) {
        const auto old = ids(body_);
        std::set<uint32_t> tried; // on the person only because of this job
        for (Kit k : target_) if (!old.contains(k.id)) tried.insert(k.id);
        State s;
        const bool read = game_.read_state(who_, s);
        // the game writes a hat that is worn into its place by itself: that is no other save
        const auto stored = [](const State& x, uint32_t k) { for (int i = 0; i < kPlaces; ++i) if (!carried_place(i) && x.places[i] == k) return true; return false; };
        // nothing is stored before the write: a tried piece in a new place comes from a save loaded since
        const bool other_save = read && std::any_of(tried.begin(), tried.end(), [&](uint32_t k) { return stored(s, k) && !stored(now_, k); });
        if (read && !other_save) for (auto& r : s.records) {
            const Record* was = now_.find(r.slot);
            for (Kit k : r.kits) if (tried.contains(k.id) && !(was && has(was->kits, k.id)))
                return stop(Phase::Broken, "The game has written down the look that was only being tried on. Don't save. Load your last save.");
        }
        KitList hats = read && !other_save && hat_tries_ < 2 ? not_back(was_, s) : KitList{};
        std::erase_if(hats, [&](Kit h) { return game_.worn_place(h.id) < 0 && std::any_of(was_.records.begin(), was_.records.end(), [&](const Record& r) { return has(r.kits, h.id); }); }); // no hat: worn or not, the game doesn't store it there
        KitList shown;
        if (game_.read_body(shown)) {
            const bool ours = std::any_of(shown.begin(), shown.end(), [&](Kit k) { return tried.contains(k.id); });
            const bool other_lists = other_save || (read && !states_match(but_carried(s, now_), now_));
            auto face = [&](const KitList& l) { std::set<uint32_t> f; for (Kit k : l) if (is_head(who_, k.id)) f.insert(k.id); return f; };
            // back, or the game has dressed the person anew after a load: from other lists, or from the old ones with the old face
            const bool lent = std::any_of(shown.begin(), shown.end(), [&](Kit k) { for (int i = 0; i < kPlaces; ++i) if (carried_place(i) && was_.places[static_cast<std::size_t>(i)] == k.id) return !has(body_, k.id); return false; }); // the old hat, on for a moment
            const bool anew = !tried.empty() && (other_save || (!ours && !lent)) && !face(shown).empty() && (other_lists || face(shown) == face(body_));
            if ((same_pieces(shown, body_) && hats.empty()) || anew) {
                body_changed_ = false;
                return stop(Phase::Stopped, ending(why + (same_pieces(shown, body_) && read && !shows_the_same(now_, s) ? kOldOnScreen : "")));
            }
            if (other_lists && !ours) return give_up(); // the old body may belong to another save
        }
        KitList back = body_;
        for (Kit h : hats) if (!has(body_, h.id) && game_.loaded(h)) { // worn for a moment, so that the game has it in its place again
            const int place = game_.worn_place(h.id);
            std::erase_if(back, [&](Kit k) { return place >= 0 && game_.worn_place(k.id) == place; });
            back.push_back(h);
        }
        if (hats.empty()) { if (++tries_ > 3) return give_up(); } else ++hat_tries_;
        dressing_ = game_.prepare_body(back);
        if (!dressing_) return give_up();
        tried_at_ = now;
    }
    const Poll p = game_.poll_body(dressing_);
    if (p == Poll::Ready) {
        if (now - since_ <= limits_.wait_for_save && game_.saving()) return; // better not while the game is writing
        worn_at_ = now;
        game_.put_on(dressing_);
    }
    else if (p == Poll::Failed || now - tried_at_ > limits_.body) drop_body(); // and again
}

Keeper::~Keeper()
{
    drop();
    if (request_) game_.release(request_);
    for (int r : held_) game_.release(r);
}
void Keeper::drop()
{
    if (dressing_) game_.drop_body(dressing_);
    dressing_ = 0;
    on_ = wearing_ = false;
}

// The lists are right again, but the person on screen was dressed from the broken ones
bool Keeper::trying_on(int64_t at, int64_t rest)
{
    if (!dressing_) return false;
    if (on_) { if (at - dress_at_ < rest) return true; drop(); return false; }  // time to take effect; then look at the person
    const Poll p = game_.poll_body(dressing_);
    if (p == Poll::Ready) { game_.put_on(dressing_); on_ = true; dress_at_ = at; return true; }
    if (p == Poll::Waiting && at - dress_at_ < 10'000) return true;
    drop();
    return false;
}
KitList Keeper::not_on(uint32_t active, const State& lists, const KitList& body, const std::vector<uint32_t>& of) const
{
    const Record* outfit = lists.find(active);
    if (!outfit || outfit->kits.empty()) outfit = lists.find(kWornRecord);
    KitList want;
    for (const Record* r : {lists.find(kBaseLook), outfit}) if (r) for (Kit k : r->kits)
        if (std::find(of.begin(), of.end(), k.id) != of.end() && !has(want, k.id) && !has(body, k.id)) want.push_back(k);
    return want;
}
void Keeper::start_dressing(KitList body, const KitList& more, int64_t at)
{
    for (Kit k : more) { // never two heads or two pairs of eyes
        const Role r = role_of(expected_.who, k.id);
        if (r == Role::Head || r == Role::Eyes) std::erase_if(body, [&](Kit b) { return role_of(expected_.who, b.id) == r; });
    }
    body.insert(body.end(), more.begin(), more.end());
    dressing_ = game_.prepare_body(body);
    dress_at_ = at;
}
bool Keeper::wear(const State& now, int64_t at)
{
    KitList body;
    if (!game_.read_body(body)) return true;                   // nobody to look at: only the lists are left
    KitList want = not_on(now.active, expected_, body, lost_); // also what the lists have again: the head does not wait for a tattoo
    std::erase_if(want, [&](Kit k) { return !game_.loaded(k) || (stored_in(expected_, k.id) && !stored_in(now, k.id)); });
    if (want.empty()) return !on_ || at - dress_at_ >= 1'000;  // what put them on is held until the lists have them: dress() lets go of it
    if (trying_on(at, 3'000)) return false;
    if (worn_ >= 2) return true;
    ++worn_;
    std::string line = "goes on first:";
    for (Kit k : want) line += " " + hex(k.id);
    log_.push_back(std::move(line));
    start_dressing(std::move(body), want, at);
    wearing_ = true;
    return false;
}
void Keeper::paused(int64_t ms)
{
    start_ += ms; load_since_ += ms; request_at_ += ms;
    for (auto& [k, since] : unloaded_) since += ms;
    whole_since_ = -1;
    if (!dressing_) return;
    int& tries = wearing_ ? worn_ : dressed_; // this one may not have been seen by anybody
    if (tries > 0) --tries;
    drop();
}
bool Keeper::dress(const State& now, int64_t at)
{
    if (trying_on(at, 2'000)) return false;
    KitList body;
    if (!game_.read_body(body)) { shows_ = false; return dressed_ >= 3; }
    const KitList want = not_on(now.active, now, body, lost_);
    shows_ = want.empty();
    unseen_.clear();
    for (Kit k : want) unseen_.push_back(k.id);
    const bool once_more = shows_ && !replaced_.empty() && !dressed_; // stored anew: the person may still wear the old copy
    if ((shows_ && !once_more) || dressed_ >= 3) return true;
    ++dressed_;
    start_dressing(std::move(body), want, at);
    return false;
}

Keeper::Result Keeper::end(Result r, Why why)
{
    drop();
    why_ = why;
    return result_ = r;
}
Keeper::Result Keeper::give_up(const std::vector<uint32_t>& kits, Why why)
{
    put_broken_back();
    if (!kits.empty()) missing_ = kits;
    return end(Result::StillMissing, why);
}

// The game counts who holds a piece and forgets its copy at once when nobody does (03E4A410). So right after taking it out
// it is clear if a better copy can be loaded. If not, the piece goes back before this tick ends: no save can find the place
// empty, and waiting would not help.
void Keeper::take_out(int64_t at)
{
    std::vector<uint32_t> all;
    for (auto& b : broken_) { all.push_back(b.kit); if (!b.was_empty) game_.clear(expected_.who, b.place); }
    std::vector<Broken> kept;
    for (auto& b : broken_) if (game_.loaded(as_listed(expected_, b.kit))) kept.push_back(b);
    if (kept.size() == broken_.size()) {
        if (store_again(at)) return; // the game's own copy was a full one
        put_broken_back();
        if (fails_ >= kFails) give_up(all, Why::NotComplete); else looked_ = false; // maybe it lets go in a moment
        return;
    }
    for (auto& b : kept) { // others have to be loaded, these can't be
        std::erase_if(broken_, [&](const Broken& x) { return x.place == b.place; });
        const Stored is = game_.store(expected_.who, b.place, b.kit) ? game_.stored_piece(expected_.who, b.place, as_listed(expected_, b.kit)) : Stored::Unknown;
        if (is == Stored::Whole || is == Stored::Gaps) { log_.push_back(hex(b.kit) + " is stored again, complete"); replaced_.push_back(b.kit); if (std::find(lost_.begin(), lost_.end(), b.kit) == lost_.end()) lost_.push_back(b.kit); continue; }
        stuck_.push_back(b.kit);
        if (b.was_empty) game_.clear(expected_.who, b.place);
        else if (is != Stored::WontShow) { State s; unsaved_ = unsaved_ || !game_.read_lists(expected_.who, s) || s.places[static_cast<std::size_t>(b.place)] != b.kit; }
        log_.push_back(hex(b.kit) + ": the game keeps the broken copy");
    }
    step_ = Step::Load;
    load_since_ = at;
    next_ = at + 200;
}

// What was taken out goes back as it was: hidden, but known to the save. If the game has it no more, only loading helps.
void Keeper::put_broken_back()
{
    for (auto& b : broken_) {
        if (b.was_empty) continue; // there was nothing to put back
        const bool back = game_.loaded(as_listed(expected_, b.kit)) && game_.store(expected_.who, b.place, b.kit);
        State s;
        const bool there = back && game_.read_lists(expected_.who, s) && s.places[static_cast<std::size_t>(b.place)] == b.kit;
        log_.push_back(hex(b.kit) + (there ? " is back in place " : " could not go back into place ") + std::to_string(b.place));
        unsaved_ = unsaved_ || !there;
    }
    broken_.clear();
}

// true: all of them are in their places again, and complete
bool Keeper::store_again(int64_t at)
{
    for (auto& b : broken_) {
        const Kit k = as_listed(expected_, b.kit);
        Stored is = Stored::WontShow;
        if (game_.store(expected_.who, b.place, b.kit)) is = game_.stored_piece(expected_.who, b.place, k);
        if (is == Stored::Whole || is == Stored::Gaps) continue;
        for (auto& x : broken_) { game_.clear(expected_.who, x.place); if (x.place == b.place) break; } // out again: it may still come in full
        log_.push_back(hex(b.kit) + " is still not complete");
        ++fails_;
        return false;
    }
    State s;
    if (!game_.read_lists(expected_.who, s) || std::any_of(broken_.begin(), broken_.end(), [&](const Broken& b) { return s.places[static_cast<std::size_t>(b.place)] != b.kit; })) {
        for (auto& x : broken_) game_.clear(expected_.who, x.place);
        ++fails_;
        return false;
    }
    for (auto& b : broken_) {
        log_.push_back(hex(b.kit) + " is stored again, complete");
        replaced_.push_back(b.kit);
        if (std::find(lost_.begin(), lost_.end(), b.kit) == lost_.end()) lost_.push_back(b.kit);
    }
    broken_.clear();
    // the lists get the new piece too. All in this tick
    for (auto& want : expected_.records) {
        const Record* got = s.find(want.slot);
        if (!got || std::none_of(want.kits.begin(), want.kits.end(), [&](Kit k) { return std::find(replaced_.begin(), replaced_.end(), k.id) != replaced_.end(); })) continue;
        const auto have = ids(got->kits), should = ids(want.kits);
        const bool ours = std::all_of(have.begin(), have.end(), [&](uint32_t k) { return should.contains(k); });
        const bool all = std::all_of(want.kits.begin(), want.kits.end(), [&](Kit k) { return game_.loaded(k) && (!stored_in(expected_, k.id) || stored_in(s, k.id)); });
        if (ours && all) game_.write_record(expected_.who, want.slot, want.kits);
    }
    wrote_ = true;
    start_ = at; // the rest gets its own time
    step_ = Step::Lists;
    return true;
}

// The game keeps the first copy of a piece it gets to know. After a load that is the broken one from the save, so it has to
// be out of the game altogether before somebody who wears the piece is loaded.
void Keeper::replace(const State& now, int64_t at)
{
    constexpr int64_t kAll = 60'000, kOne = 10'000;
    std::vector<uint32_t> kits;
    for (auto& b : broken_) kits.push_back(b.kit);
    if (std::any_of(broken_.begin(), broken_.end(), [&](const Broken& b) { return now.places[static_cast<std::size_t>(b.place)] != 0; })) { // a save was loaded meanwhile, or the game did not empty them
        log_.push_back("the places are not empty: from the start");
        // the same pieces are there: what did get emptied goes back. After another load an empty place belongs to that save
        const bool same = std::all_of(broken_.begin(), broken_.end(), [&](const Broken& b) { const uint32_t k = now.places[static_cast<std::size_t>(b.place)]; return !k || k == b.kit; });
        std::erase_if(broken_, [&](const Broken& b) { return !same || now.places[static_cast<std::size_t>(b.place)] != 0; });
        put_broken_back();
        if (++restarts_ >= 3) { give_up(kits, Why::NotComplete); return; }
        if (request_) game_.release(std::exchange(request_, 0));
        looked_ = false; step_ = Step::Look;
        return;
    }
    const bool late = at - load_since_ > kAll;
    const auto all_loaded = [&] { return std::all_of(broken_.begin(), broken_.end(), [&](const Broken& b) { return game_.loaded(as_listed(expected_, b.kit)); }); };
    if (request_) {
        const Poll p = game_.poll(request_);
        if (p == Poll::Ready && all_loaded() && store_again(at)) { held_.push_back(std::exchange(request_, 0)); if (!stuck_.empty()) give_up(stuck_, Why::NotComplete); return; }
        if (fails_ >= kFails) { give_up(kits, Why::NotComplete); return; }
        if (p == Poll::Waiting && at - request_at_ <= kOne && !late) return;
        const bool brought = p == Poll::Ready && broken_.size() > 1 && std::any_of(broken_.begin(), broken_.end(), [&](const Broken& b) { return game_.loaded(as_listed(expected_, b.kit)); });
        if (brought && held_.size() < 4) held_.push_back(request_); else game_.release(request_); // one of several pieces: hold it for the others
        request_ = 0;
    } else if (all_loaded()) {
        if (store_again(at)) { if (!stuck_.empty()) give_up(stuck_, Why::NotComplete); return; } // somebody else brought it
        if (fails_ >= kFails) { give_up(kits, Why::NotComplete); return; }
        next_ = at + 1'000; // maybe it lets go in a moment
        return;
    }
    while (!late && !request_ && !sources_.empty()) {
        const Source s = sources_.front(); sources_.pop_front();
        if (s.attempt >= 200) continue;
        request_ = game_.request(*s.from, s.attempt);
        if (request_) { request_at_ = at; sources_.push_front({s.from, s.attempt + 1}); } // the same person's next outfit after this one
    }
    if (!request_) { log_.push_back(late ? "it took too long" : "nobody brought a full copy"); give_up(kits, Why::NotComplete); }
}

// The game refuses a piece it has not loaded, and an outfit is written as a whole or not at all
Keeper::Listed Keeper::listed(Kit k, const State& now, int64_t at)
{
    if (game_.loaded(k)) { unloaded_.erase(k.id); return Listed::Goes; }
    const int64_t since = unloaded_.try_emplace(k.id, at).first->second;
    return stored_in(now, k.id) || is_core(expected_.who, k.id) || at - since < 2'500 ? Listed::Wait : Listed::Out; // one bad answer proves nothing
}
bool Keeper::leave_out(Record& fits, const std::set<uint32_t>& have, const State& now, int64_t at)
{
    std::vector<uint32_t> out;
    bool wait = false;
    for (const Kit k : fits.kits) if (have.contains(k.id)) {
        const Listed is = listed(k, now, at);
        wait = wait || is == Listed::Wait;
        if (is == Listed::Out) out.push_back(k.id);
    }
    if (wait) return false;
    for (const uint32_t k : out) {
        std::erase_if(fits.kits, [&](Kit x) { return x.id == k; });
        // one that had a place stays expected: it is missing from now on, and that is said
        if (stored_in(expected_, k) || std::find(gone_.begin(), gone_.end(), k) != gone_.end()) continue;
        gone_.push_back(k);
        log_.push_back("still listed, but not loaded and never stored, so it can't be written: " + hex(k));
    }
    return true;
}

// A load takes a stored piece out of every outfit that has it, also out of the saved ones nobody wears now. Nobody is dressed for these
bool Keeper::others(const State& now, const std::vector<uint32_t>& done, int64_t at)
{
    left_out_.clear();
    std::vector<Record> can;
    for (const Record& want : expected_.records) {
        const Record* got = now.find(want.slot);
        if (!got || !want.readable || std::find(done.begin(), done.end(), want.slot) != done.end()) continue;
        const auto have = ids(got->kits), should = ids(want.kits);
        if (std::any_of(have.begin(), have.end(), [&](uint32_t k) { return !should.contains(k); })) continue; // the player has saved other clothes there
        Record fits = want;
        std::erase_if(fits.kits, [&](Kit k) {
            if (have.contains(k.id)) return false;
            if (std::find(left_out_.begin(), left_out_.end(), k.id) == left_out_.end()) left_out_.push_back(k.id);
            return !game_.loaded(k) || (stored_in(expected_, k.id) && !stored_in(now, k.id)); // as for the outfit that is on
        });
        if (fits.kits.size() > have.size() && leave_out(fits, have, now, at)) can.push_back(std::move(fits));
    }
    if (left_out_.empty()) return false;
    if (can.empty()) return at - start_ <= limit_;
    if (other_writes_ >= 3) return false;
    ++other_writes_;
    int took = 0;
    for (const Record& r : can) took += game_.write_record(expected_.who, r.slot, r.kits);
    wrote_ = true;
    whole_since_ = -1;
    log_.push_back("written into " + std::to_string(can.size()) + " outfits that are not on, the game said yes to " + std::to_string(took) + ":" + [&] { std::string t; for (uint32_t k : left_out_) t += " " + hex(k); return t; }());
    return true;
}

std::string Keeper::message(Why why, const std::vector<uint32_t>& kits) const
{
    const Who who = expected_.who;
    const std::string gone = words_for(who, kits), full = words_for(who, replaced_);
    const bool more = many(gone);
    if (result_ == Result::Repaired) {
        if (replaced_.empty() && lost_.empty()) return {}; // only outfits that are not on
        if (replaced_.empty()) return "Missing after the load: " + words_for(who, lost_) + ". Ace put it back.";
        std::vector<uint32_t> rest = lost_;
        std::erase_if(rest, [&](uint32_t k) { return std::find(replaced_.begin(), replaced_.end(), k) != replaced_.end(); });
        return "The " + full + " in this save " + (many(full) ? "were" : "was") + " not complete. Ace has stored " + (many(full) ? "them" : "it") + " again in full. " + (rest.empty() ? "" : "Also put back: " + words_for(who, rest) + ". ") + "Save the game to keep this.";
    }
    if (result_ != Result::StillMissing) return {};
    if (why == Why::NotComplete) return "The " + gone + " in this save " + (more ? "are" : "is") + " not complete, so " + (more ? "they" : "it") + " can't show. " + (unsaved_ ? "Don't save. Load this save again. Then press Undo and save. Close the game and start it again. Then put the look on." : "Press Undo and save. Close the game and start it again. Then put the look on.");
    if (why == Why::NotShown) return gone.empty() ? "The outfits are right again, but Ace can't see the character. Don't save now. Load this save again." : "The " + gone + (more ? " are" : " is") + " in the outfit again, but not on the character. Don't save now. Press Undo and save. Close the game and start it again. Then put the look on.";
    return "Still missing: " + gone + ". Ace could not put it back. Don't save now.";
}

Keeper::Result Keeper::tick(int64_t now)
{
    if (result_ != Result::Busy || now < next_) return result_;
    next_ = now + (step_ == Step::Load ? 200 : 1'000);
    // It looks once a second. A longer time between two looks: a cutscene, the other character, another plugin
    const int64_t away = ticked_at_ < 0 ? 0 : now - ticked_at_;
    ticked_at_ = now;
    State s;
    if (!game_.ready(expected_.who) || game_.saving() || !game_.read_lists(expected_.who, s)) {
        paused(away);
        if (stuck_since_ < 0) stuck_since_ = now;
        if (now - stuck_since_ > limit_ + (step_ == Step::Load ? 90'000 : 15'000)) {
            cut_short_ = true;
            unsaved_ = unsaved_ || std::any_of(broken_.begin(), broken_.end(), [](const Broken& b) { return !b.was_empty; }); // nothing can be written now
            for (auto& b : broken_) missing_.push_back(b.kit);
            const Why why = broken_.empty() ? shows_ ? Why::Missing : Why::NotShown : Why::NotComplete;
            broken_.clear();
            return end(Result::StillMissing, why);
        }
        return result_;
    }
    stuck_since_ = -1;
    if (away > 2'500) paused(away - 1'000);
    if (step_ == Step::Load) { replace(s, now); return result_; }
    missing_.clear();
    std::vector<uint32_t> touched = look_records(expected_);
    touched.push_back(kWornRecord);
    // a saved outfit can be the one that is on: what it has lost has to be on the person too
    if (const Record* on = expected_.find(s.active); on && !on->kits.empty() && std::find(touched.begin(), touched.end(), s.active) == touched.end()) touched.push_back(s.active);
    std::vector<Record> broken; // with what can go in now
    bool wait = false;          // something could go in, but not beside what the outfit still lists
    for (Record& r : expected_.records) if (const Record* got = s.find(r.slot); got && !gone_.empty()) // left out: nothing to wait for
        std::erase_if(r.kits, [&](Kit k) { return std::find(gone_.begin(), gone_.end(), k.id) != gone_.end() && !has(got->kits, k.id); });
    std::set<uint32_t> in_use;
    for (uint32_t slot : touched) {
        const Record *want = expected_.find(slot), *got = s.find(slot);
        if (!want || !got) continue;
        const auto have = ids(got->kits), should = ids(want->kits);
        // a piece that was never there means the player changed something: leave that outfit alone
        if (std::any_of(have.begin(), have.end(), [&](uint32_t k) { return !should.contains(k) && std::find(out_.begin(), out_.end(), k) == out_.end(); })) { if (slot != kWornRecord && slot != s.active) return end(Result::PlayerChangedIt); continue; }
        in_use.insert(should.begin(), should.end());
        // a piece that has lost its place would be gone again after the next load: that is not a repair. The others don't wait for a
        // tattoo that can't go in. Without a head, eyes or hair it is no look, so nothing is written then
        bool some = false, core = false;
        Record fits = *want;
        for (Kit k : want->kits) if (!have.contains(k.id)) {
            if (std::find(missing_.begin(), missing_.end(), k.id) == missing_.end()) missing_.push_back(k.id);
            if (game_.loaded(k) && (!stored_in(expected_, k.id) || stored_in(s, k.id))) { some = true; continue; }
            core = core || is_core(expected_.who, k.id);
            std::erase_if(fits.kits, [&](Kit x) { return x.id == k.id; });
        }
        if (!some || core) continue;
        if (leave_out(fits, have, s, now)) broken.push_back(std::move(fits)); else wait = true;
    }
    if (!looked_) { // once: which stored pieces of this look can't show?
        looked_ = true;
        std::vector<uint32_t> nobody, all;
        bool some_stored = false;
        for (int i = 0; i < kPlaces; ++i) if (const uint32_t k = s.places[static_cast<std::size_t>(i)]; k && !carried_place(i) && in_use.contains(k) && k == expected_.places[static_cast<std::size_t>(i)]) some_stored = true;
        for (int i = 0; i < kPlaces; ++i) {
            uint32_t k = s.places[static_cast<std::size_t>(i)];
            // empty: saved while Ace was replacing the piece, or the game emptied it. Not when nothing of this look is stored:
            // then it can be another save
            const bool was_empty = !k && some_stored;
            if (was_empty) k = expected_.places[static_cast<std::size_t>(i)];
            if (!k || carried_place(i) || !stored_in(expected_, k) || !in_use.contains(k)) continue;
            if (was_empty ? stored_in(s, k) || people_with_kit(expected_.who, k).empty() : game_.stored_piece(expected_.who, i, as_listed(expected_, k)) != Stored::WontShow) continue;
            const std::string line = std::string(was_empty ? "not stored in this save: " : "not complete in this save: ") + kit_word(expected_.who, k) + " " + hex(k) + " in place " + std::to_string(i);
            if (std::find(log_.begin(), log_.end(), line) == log_.end()) log_.push_back(line); // it looks more than once
            broken_.push_back({k, i, was_empty});
            all.push_back(k);
            std::size_t n = 0;
            for (const Person* p : people_with_kit(expected_.who, k)) if (p->model_key) {
                if (std::none_of(sources_.begin(), sources_.end(), [&](const Source& x) { return x.from == p; })) sources_.push_back({p, 0});
                if (++n == 3) break;
            }
            if (!n) nobody.push_back(k);
        }
        if (!nobody.empty()) { broken_.clear(); return give_up(all, Why::NotComplete); } // nothing was touched
        if (!broken_.empty()) {
            drop();
            // missing from a list as well: it comes back together with the stored piece, and must be seen on the person too
            for (uint32_t k : missing_) if (std::find(lost_.begin(), lost_.end(), k) == lost_.end()) lost_.push_back(k);
            take_out(now);
            return result_;
        }
    }
    const bool more = others(s, touched, now);
    if (missing_.empty()) {
        if (!wrote_ && !look_too_) return more ? result_ : end(Result::Right);
        if (whole_since_ < 0) whole_since_ = now;
        const bool finished = (lost_.empty() || dress(s, now)) && !more;
        if (finished && now - whole_since_ >= 5'000 && shows_) return end(Result::Repaired); // it stays
        // or the lists are right, but the person was never seen with it
        if ((finished && now - whole_since_ >= 5'000) || now - start_ > limit_ + 15'000) { missing_ = unseen_; return end(Result::StillMissing, Why::NotShown); }
        return result_;
    }
    whole_since_ = -1;
    for (uint32_t k : missing_) if (std::find(lost_.begin(), lost_.end(), k) == lost_.end()) lost_.push_back(k);
    if (!broken.empty() && writes_ < 8) {
        const bool first = std::any_of(missing_.begin(), missing_.end(), [&](uint32_t k) { return std::find(on_first_.begin(), on_first_.end(), k) != on_first_.end(); });
        if ((!first && writes_ < 2) || wear(s, now)) {
            int took = 0;
            for (const Record& r : broken) { took += game_.write_record(expected_.who, r.slot, r.kits); wrote_ = true; }
            ++writes_;
            log_.push_back("written into " + std::to_string(broken.size()) + " outfits, the game said yes to " + std::to_string(took) + ":" + [&] { std::string t; for (uint32_t k : missing_) t += " " + hex(k); return t; }());
        }
    } else if (broken.empty() && !told_why_ && (!wait || now - start_ > 10'000)) { // why nothing is written. The log could not answer that
        told_why_ = true;
        for (uint32_t k : missing_) log_.push_back("can't go into the outfits yet: " + hex(k) + (game_.loaded(as_listed(expected_, k)) ? "" : ", not loaded") + (stored_in(expected_, k) && !stored_in(s, k) ? ", its place is empty" : ""));
        for (const auto& [k, since] : unloaded_) log_.push_back("still listed and not loaded: " + hex(k));
    }
    if (now - start_ <= limit_) return result_;
    // What did go back is in the lists, and it has to be on the person too: a tattoo that does not hold must not cost the head
    if (!dress(s, now) && now - start_ <= limit_ + 15'000) return result_;
    return end(Result::StillMissing, Why::Missing);
}

} // namespace ace::swap

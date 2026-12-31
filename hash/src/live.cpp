#include "ace/hash/live.hpp"
#include <algorithm>

namespace ace::hash {
namespace {
using swap::Poll;
using swap::State;
using swap::states_match;

bool holds(const KitList& l, std::uint32_t kit) { return std::any_of(l.begin(), l.end(), [&](Kit k) { return k.id == kit; }); }
bool holds(const std::vector<std::uint32_t>& l, std::uint32_t kit) { return std::find(l.begin(), l.end(), kit) != l.end(); }
bool same_pieces(KitList a, KitList b)
{
    const auto less = [](Kit x, Kit y) { return x.id != y.id ? x.id < y.id : x.state < y.state; };
    std::sort(a.begin(), a.end(), less); std::sort(b.begin(), b.end(), less);
    return a == b;
}
using swap::but_carried;
constexpr const char* kChanged = "Something changed in the meantime. Try again.";
} // namespace

Job::~Job()
{
    drop_body();
    for (const auto& l : loading_) release(l.request);
    let_go(held_); let_go(older_);
}
void Job::release(int request) noexcept { try { game_.release(request); } catch (...) {} } // one that fails must not keep the others
void Job::let_go(std::vector<Held>& held) noexcept { for (const auto& h : held) release(h.request); held.clear(); }
void Job::release_all() noexcept { if (!busy()) { let_go(held_); let_go(older_); } }
void Job::drop_body() noexcept
{
    const int d = dressing_;
    dressing_ = 0; worn_at_ = -1;
    if (d) try { game_.drop_body(d); } catch (...) {}
}

// the new look is on: what only the one before needed
void Job::let_go_of_older()
{
    const auto on = [&](std::uint32_t k) { return holds(target_, k) || std::any_of(want_.records.begin(), want_.records.end(), [&](auto& r) { return holds(r.kits, k); }); };
    held_.reserve(held_.size() + older_.size());
    while (!older_.empty()) {
        Held& h = older_.back();
        if (h.who != who_ || std::any_of(h.pieces.begin(), h.pieces.end(), on)) held_.push_back(std::move(h)); // the other character still wears his
        else release(h.request);
        older_.pop_back();
    }
}

void Job::say(std::string message) { log_.push_back(message); message_ = std::move(message); }

void Job::stop(Phase phase, std::string message)
{
    phase_ = phase; // first, so that whatever goes wrong below the job has ended
    drop_body();
    if (phase == Phase::Stopped || phase == Phase::Broken) {
        for (const auto& l : loading_) release(l.request);
        loading_.clear();
        // what was on before is on again, or still: only this job's requests go. If the new look may still be on, all stay
        if (phase == Phase::Stopped && !body_changed_) let_go(held_);
    }
    say(std::move(message));
    if (phase == Phase::Stopped || phase == Phase::Broken) game_.journal(phase == Phase::Broken ? "broken" : uneven_ ? "done: put back, but the hat, glasses or headphones are others" : "done: nothing changed");
}
void Job::fail(std::string message)
{
    if (!body_changed_) return stop(Phase::Stopped, std::move(message));
    phase_ = Phase::PutBack;
    since_ = -1;
    if (worn_at_ < 0) drop_body(); // else the person may still be dressing: put_back() waits for that first
    say(std::move(message));
}

void Job::start(Who who, const Order& order, std::int64_t now) noexcept
{
    if (busy()) return;
    try {
        older_.reserve(older_.size() + held_.size()); // what is on needs them until the next look is on
        for (auto& h : held_) older_.push_back(std::move(h));
        held_.clear();
        who_ = who;
        order_ = order;
        if (order.original) original_ = *order.original;
        order_.original = order.original ? &original_ : nullptr;
        plan_ = {}; message_.clear(); store_problem_.clear(); warnings_.clear(); log_.clear(); sources_.clear(); target_.clear(); agreed_.clear();
        body_changed_ = cancel_ = writing_ = written_ = slow_ = early_save_ = not_stored_ = uneven_ = false;
        seen_on_.clear(); follows_ = hat_tries_ = 0; steady_ = 0;
        started_ = since_ = now;
        phase_ = Phase::Check;
    } catch (...) { phase_ = Phase::Stopped; }
}
void Job::answer(bool go_on) noexcept
{
    if (phase_ != Phase::Ask) return;
    if (!go_on) { cancel_ = true; return; }
    try { for (const auto& k : plan_.lists.will_not_stay) agreed_.push_back(k.kit); } catch (...) { cancel_ = true; return; }
    phase_ = Phase::Check; // the player may have thought for a while: read everything again
}
void Job::cancel() noexcept { if (phase_ < Phase::Write) cancel_ = true; }

void Job::tick(std::int64_t now) noexcept
{
    try { step(now); }
    catch (...) { // out of memory, or the plugin's own code: leave the game as it was
        if (phase_ == Phase::PutBack) return; // it tries again until its time is up
        try {
            if (writing_) {
                const bool back = restore_all();
                writing_ = false;
                if (!back) return stop(Phase::Broken, "Something went wrong. Don't save. Load your last save.");
            }
            if (phase_ == Phase::WaitSave) return stop(Phase::NotSaved, "Ace can't tell if this is saved. Save the game once more.");
            if (busy()) fail("Something went wrong. Nothing was stored.");
        } catch (...) {
            if (writing_) { writing_ = false; phase_ = Phase::Broken; try { message_ = "Something went wrong. Don't save. Load your last save."; } catch (...) {} }
            else if (busy()) phase_ = body_changed_ ? Phase::PutBack : Phase::Stopped;
        }
    }
}

void Job::step(std::int64_t now)
{
    if (!busy()) return;
    if (cancel_ && phase_ < Phase::Write) { cancel_ = false; return fail("Cancelled. Nothing was stored."); }
    if (phase_ == Phase::Ask) return;
    if (phase_ <= Phase::Write && !game_.ready(who_)) return fail("This can't be done right now. Try again when you are on foot and nothing is loading.");
    switch (phase_) {
    case Phase::Check: return check(now);
    case Phase::Load: return load(now);
    case Phase::Dress: case Phase::Settle: return dress(now);
    case Phase::Write: return write(now);
    case Phase::WaitSave: return wait_save(now);
    case Phase::PutBack: return put_back(now);
    default: return;
    }
}

KitList Job::tried() const
{
    KitList l;
    for (const Kit k : target_) if (!holds(body_, k.id)) l.push_back(k);
    return l;
}
KitList Job::target() const
{
    State shown = now_; // an active outfit with nothing in it: the game shows the worn one
    if (const swap::Record* a = shown.find(shown.active); !a || (a->readable && a->kits.empty())) shown.active = swap::kWornRecord;
    return swap::with_carry(swap::planned_body(shown, plan_.lists, body_), plan_.lists, [&](std::uint32_t k) { return worn_place(catalog_, table_, k); });
}
// The game answers when somebody is dressed anew: it makes its own copy of the look again, writes a hat into its place, or fills a list
// (seen in the game). That is no reason to stop. Ace reads it, plans again on it, and goes on when the same look comes out.
Job::Seen Job::look_again(std::int64_t now)
{
    State s;
    if (!game_.read_state(who_, s)) { log_.push_back("the outfits could not be read again"); return Seen::Other; }
    // the other character's pieces and the carried ones too: they decide which places may be given back
    if (states_match(s, now_) && s.hair_rows == now_.hair_rows && s.other_uses == now_.other_uses && s.carried == now_.carried) return now < steady_ ? Seen::Wait : Seen::Same;
    const KitList mine = body_changed_ ? tried() : KitList{};
    const auto other = [&](const std::string& why) { log_.push_back("stops: " + why); return Seen::Other; };
    log_.push_back(std::string("changed ") + (body_changed_ ? "after" : "before") + " putting it on: " + swap::what_differs(now_, s));
    if (!swap::only_the_game(now_, s, mine)) return other("not the game's own answer");
    if (++follows_ > limits_.follow) return other("it does not stop changing");
    if (!body_changed_) return Seen::Again;

    KitList found;
    if (!game_.read_body(found)) return other("the person can't be read");
    for (const Kit k : mine) if (holds(seen_on_, k.id) && !holds(found, k.id)) return other("the new look is off again: " + hex(k.id));
    for (std::size_t i = 0; i < s.places.size(); ++i) // the game keeps this one itself: then it needs no outfit and no place of Ace's
        if (const std::uint32_t k = s.places[i]; swap::carried_place(static_cast<int>(i)) && k != now_.places[i] && holds(mine, k) && !holds(plan_.lists.carry, k)) order_.game_keeps.push_back(k);
    const auto ids = [](const KitList& l) { std::vector<std::uint32_t> v; for (const Kit k : l) v.push_back(k.id); std::sort(v.begin(), v.end()); v.erase(std::unique(v.begin(), v.end()), v.end()); return v; };
    const auto shows = ids(target_);
    Plan fresh = make_plan(table_, catalog_, s, order_);
    if (!fresh.ready() || std::any_of(fresh.lists.will_not_stay.begin(), fresh.lists.will_not_stay.end(), [&](const auto& k) { return !holds(agreed_, k.kit); })) return other("the plan does not fit any more: " + fresh.lists.problem);
    const State old = std::exchange(now_, s);
    std::swap(plan_, fresh);
    if (ids(target()) != shows || !missing().empty()) {
        now_ = old;
        std::swap(plan_, fresh);
        return other("the same look does not fit any more");
    }
    warnings_ = plan_.lists.warnings;
    want_ = swap::after_plan(now_, plan_.lists);
    for (Kit& k : target_) if (!holds(mine, k.id)) for (const Kit f : found) if (f.id == k.id) k.state = f.state; // the version of the own pieces is the game's business
    if (!body_right(found)) return other("something else is on");
    const auto rows = was_.hair_rows;
    was_ = but_carried(now_, was_); // what Undo goes back to: the game's own copies too, but the hat from before
    was_.hair_rows = rows;
    steady_ = now + limits_.settle;
    log_.push_back("the game's own answer: planned again");
    return Seen::Wait;
}

void Job::check(std::int64_t now)
{
    if (!game_.read_state(who_, now_)) return stop(Phase::Stopped, "The outfits can't be read. Nothing was changed.");
    was_ = now_;
    if (!game_.read_body(body_) || !face_ok(table_, who_, body_)) return stop(Phase::Stopped, "The character has not finished loading. Try again.");
    plan_ = make_plan(table_, catalog_, now_, order_);
    warnings_ = plan_.lists.warnings;
    if (!plan_.ready()) return stop(Phase::Stopped, plan_.lists.problem.empty() ? "Not enough memory. Nothing was changed." : plan_.lists.problem);
    if (const auto& c = plan_.lists.carry; !c.empty() && swap::after_plan(now_, plan_.lists) == now_ && std::all_of(c.begin(), c.end(), [&](Kit k) { return std::find(now_.places.begin(), now_.places.end(), k.id) != now_.places.end() && std::find(body_.begin(), body_.end(), k) != body_.end(); }))
        return stop(Phase::Stopped, "This is already on.");
    // ask again when something else would be lost than what the player agreed to
    if (std::any_of(plan_.lists.will_not_stay.begin(), plan_.lists.will_not_stay.end(), [&](const auto& k) { return !holds(agreed_, k.kit); })) {
        phase_ = Phase::Ask;
        return say(order_.kind == Order::Kind::PutOn ? "Can't be saved: it will be gone after the next load. Put it on anyway?"
                                                     : "A piece that comes back can't be saved: it will be gone after the next load. Go on?");
    }
    if (order_.kind == Order::Kind::PutOn && !game_.keep_copy(now_, body_)) return stop(Phase::Stopped, "The copy for Undo could not be written. Nothing was changed.");
    // a piece that is stored already is not stored again: putting it on once more does not mend it
    if (order_.kind == Order::Kind::PutOn) for (std::size_t i = 0; i < now_.places.size(); ++i) if (std::any_of(plan_.custom.begin(), plan_.custom.end(), [&](const Entry& e) { return e.kit == now_.places[i]; })
        && game_.stored_piece(who_, static_cast<int>(i), planned(now_.places[i])) == swap::Stored::WontShow)
        return stop(Phase::Stopped, hex(now_.places[i]) + " in this save is not complete. Take it off or press Undo, and save. Close the game and start it again. Then put it on.");
    want_ = swap::after_plan(now_, plan_.lists);
    phase_ = Phase::Load;
    since_ = now;
    // the new pieces that are there already may be there only because of an older request: that one has to stay then
    for (auto& h : older_) if (h.who == who_) for (const std::uint32_t k : plan_.lists.must_load) if (!holds(h.pieces, k) && game_.loaded(planned(k))) h.pieces.push_back(k);
    for (const Kit k : unloaded_now()) // rarely more than the new pieces: something let go of a piece that is in a list
        if (!holds(plan_.lists.must_load, k.id)) plan_.lists.must_load.push_back(k.id);
    for (const Kit k : missing()) sources_.push_back({k, 0});
    for (const Kit k : not_held()) if (std::none_of(sources_.begin(), sources_.end(), [&](const Source& s) { return s.piece == k; })) sources_.push_back({k, 0});
    load(now);
}

Kit Job::planned(std::uint32_t id) const
{
    Kit kit{id};
    for (const auto& r : plan_.lists.records) for (const auto* l : {&r.before, &r.after}) for (const Kit k : *l) if (k.id == id) kit = k;
    for (const Kit k : plan_.lists.carry) if (k.id == id) kit = k;
    return kit;
}
std::vector<Kit> Job::missing()
{
    std::vector<Kit> r;
    for (const std::uint32_t id : plan_.lists.must_load) if (const Kit kit = planned(id); !game_.loaded(kit)) r.push_back(kit);
    return r;
}
// Loaded is not enough: the game can still have a piece whose outfit was let go of, or that somebody in the street wears.
// It takes such a piece off the character again within a second (seen in the game).
std::vector<Kit> Job::not_held() const
{
    std::vector<Kit> r;
    for (const std::uint32_t id : plan_.lists.must_load) {
        if (place_need(catalog_, table_, who_, id) == Need::No || std::find(now_.places.begin(), now_.places.end(), id) != now_.places.end()) continue; // always there, or stored
        const auto brings = [&](const Held& h) { return h.who == who_ && holds(h.pieces, id); };
        if (std::none_of(held_.begin(), held_.end(), brings) && std::none_of(older_.begin(), older_.end(), brings)) r.push_back(planned(id));
    }
    return r;
}
// The game leaves out silently what it has not loaded, also when the old lists are put back.
std::vector<Kit> Job::unloaded_now()
{
    KitList once, r;
    for (const auto& rec : plan_.lists.records) for (const auto* l : {&rec.before, &rec.after}) for (const Kit k : *l) {
        if (std::find(once.begin(), once.end(), k) != once.end()) continue;
        once.push_back(k);
        if (!game_.loaded(k)) r.push_back(k);
    }
    return r;
}

// A piece the game has not loaded can't be drawn, and an outfit list drops it silently. So somebody who wears it is loaded first.
void Job::load(std::int64_t now)
{
    auto need = missing(), loose = not_held(); // loose: there, but maybe not for long
    const auto open = [&] { return !need.empty() || !loose.empty(); };
    const auto ids = [&] { std::vector<std::uint32_t> v; for (const Kit k : need) v.push_back(k.id); return v; };
    const bool late = now - since_ > limits_.all_requests;
    for (std::size_t i = 0; i < loading_.size() && open();) { // all there: keep even a request that still says "waiting"
        Poll p = game_.poll(loading_[i].request);
        // it still says "waiting", but the piece that was missing has come: that is the one, keep it
        if (p == Poll::Waiting && holds(loading_[i].lacked, loading_[i].source.piece.id) && !holds(missing(), loading_[i].source.piece.id)) p = Poll::Ready;
        if (p == Poll::Waiting && now - loading_[i].since <= limits_.request && !late) { ++i; continue; }
        need = missing();
        // keep only what brought something: a model can have more than a hundred outfits, and the game's pool is small
        Held h{loading_[i].request, who_, {}};
        for (const std::uint32_t k : loading_[i].lacked) if (!holds(need, k)) h.pieces.push_back(k);
        const Source source = loading_[i].source;
        // it was asked for somebody who wears this piece: with the piece there, this is the request that holds it
        if (!holds(need, source.piece.id) && !holds(h.pieces, source.piece.id)) h.pieces.push_back(source.piece.id);
        const bool keep = p == Poll::Ready && !h.pieces.empty();
        if (keep) held_.push_back(std::move(h));
        loading_.erase(loading_.begin() + static_cast<std::ptrdiff_t>(i));
        if (p != Poll::Ready) slow_ = true;
        if (!keep) { release(h.request); need = missing(); }
        loose = not_held();
        if (source.attempt + 1 < (holds(need, source.piece.id) ? limits_.attempts : holds(loose, source.piece.id) ? 3 : 0)) sources_.push_back({source.piece, source.attempt + 1});
    }
    if (open() && !late) {
        while (static_cast<int>(loading_.size()) < limits_.at_once && !sources_.empty()) {
            const Source s = sources_.front(); sources_.pop_front();
            if (!holds(need, s.piece.id) && !holds(loose, s.piece.id)) continue;
            Loading l{0, now, s, ids()};
            loading_.reserve(loading_.size() + 1);
            l.request = game_.request_wearer(who_, s.piece, s.attempt);
            if (l.request) loading_.push_back(std::move(l));
        }
        if (!loading_.empty()) return;
    }
    if (!need.empty()) {
        for (Kit k : need) log_.push_back("not loaded: " + hex(k.id) + " " + hex(k.state));
        for (const Kit k : need) if (std::any_of(now_.records.begin(), now_.records.end(), [&](auto& r) { return holds(r.kits, k.id); }))
            return fail("A piece of the outfit that is on now is not loaded any more. Load your last save, then try again.");
        if (order_.kind == Order::Kind::TakeOff) return fail("Couldn't load the old piece. Try again.");
        return fail(late || slow_ ? "Couldn't load " + hex(need[0].id) + ". Try again." : "The game doesn't have " + hex(need[0].id) + " loaded, and Ace found nobody who brings it. Nothing was changed.");
    }
    for (const Kit k : loose) log_.push_back("not held: " + hex(k.id)); // nobody could be asked: the look afterwards decides
    held_.reserve(held_.size() + loading_.size());
    while (!loading_.empty()) {
        held_.push_back({loading_.back().request, who_, std::move(loading_.back().lacked)});
        loading_.pop_back();
    }
    phase_ = Phase::Dress;
    since_ = now;
    target_ = target();
    // a copy without its textures, out of a save that was loaded: it would not show until the game is started again
    if (order_.kind == Order::Kind::PutOn) for (const Entry& e : plan_.custom) if (holds(target_, e.kit) && game_.drawn_piece(planned(e.kit)) == swap::Stored::WontShow)
        return fail("The game still has an incomplete " + hex(e.kit) + " from a save you loaded. Nothing was changed. If you took it off or pressed Undo, save now. Then close the game, start it again and put it on.");
    dressing_ = game_.prepare_body(target_);
    if (!dressing_) return fail("The game refused this piece. Nothing was changed.");
}

// the face, the hair and the custom pieces on screen are exactly the ones that were asked for
bool Job::body_right(const KitList& found)
{
    bool ok = true;
    const auto differs = [&](const char* what, Kit k) { log_.push_back(std::string(what) + hex(k.id) + " " + hex(k.state)); ok = false; };
    const auto counts = [&](std::uint32_t k) { return table_.is_head(who_, k) || table_.fits(who_, k, Part::Hair); };
    const auto in = [](const KitList& l, Kit k) { return std::find(l.begin(), l.end(), k) != l.end(); };
    for (Kit k : target_) if ((counts(k.id) || std::any_of(plan_.custom.begin(), plan_.custom.end(), [&](const Entry& e) { return e.kit == k.id; })) && !in(found, k)) differs("not on the character: ", k);
    for (Kit k : found) if (!holds(target_, k.id) && (counts(k.id) || holds(body_, k.id))) differs("still on the character: ", k);
    return ok;
}

void Job::dress(std::int64_t now)
{
    if (phase_ == Phase::Dress) {
        const Poll p = game_.poll_body(dressing_);
        if (p == Poll::Failed || (p == Poll::Waiting && now - since_ > limits_.body)) return fail("Couldn't load this piece. Try again.");
        if (p == Poll::Waiting) return;
        if (game_.saving()) { // try nothing on while the game is writing
            if (now - since_ > limits_.body + limits_.wait_for_save) fail("The game is saving. Try again in a moment.");
            return;
        }
        switch (look_again(now)) {
        case Seen::Same: break;
        case Seen::Wait: return;
        case Seen::Again: drop_body(); sources_.clear(); phase_ = Phase::Check; return; // nothing was tried on yet
        case Seen::Other: return fail(kChanged);
        }
        body_changed_ = true; // also when it says no: only the read back counts
        worn_at_ = since_ = now;
        game_.put_on(dressing_); // it is let go after the wait: letting go drops the request, and the person may still be dressing
        phase_ = Phase::Settle;
        return;
    }
    if (now - since_ < limits_.look) return; // long enough for the game to take off what nobody holds
    drop_body();
    KitList found;
    if (!game_.read_body(found)) return fail("The character can't be read. Try again.");
    if (!body_right(found)) {
        std::string gone;
        for (const Kit k : target_) if (!holds(found, k.id)) gone += " " + hex(k.id) + (game_.loaded(k) ? "" : "(not loaded)");
        log_.push_back("asked for and not there:" + (gone.empty() ? std::string(" nothing") : gone) + "; requests held: " + std::to_string(held_.size() + older_.size()));
        return fail("The game didn't show it.");
    }
    if (!game_.covered(want_, nullptr, found)) return fail("The game didn't show some of the clothes.");
    seen_on_ = std::move(found);
    phase_ = Phase::Write;
    since_ = now;
}

void Job::write(std::int64_t now)
{
    if (game_.saving()) { // never write into a running save
        if (now - since_ > limits_.wait_for_save) fail("The game is saving. Try again in a moment.");
        return;
    }
    if (const Seen seen = look_again(now); seen == Seen::Wait) return;
    else if (seen != Seen::Same) return fail(kChanged);
    const auto& carry = plan_.lists.carry;
    if (now - since_ < limits_.look && !std::all_of(carry.begin(), carry.end(), [&](Kit k) { return std::find(now_.places.begin(), now_.places.end(), k.id) != now_.places.end(); })) return; // the game writes that place itself, when it is ready to
    if (!unloaded_now().empty()) return fail("A piece is not loaded any more. Try again. If it stays like this, load your last save.");
    game_.journal("started");
    writing_ = true;
    if (!write_all()) {
        log_.push_back("writing failed, putting everything back");
        const State had = now_;
        const bool back = restore_all();
        writing_ = false;
        if (!back) return stop(Phase::Broken, "Something went wrong. Don't save. Load your last save.");
        return fail((store_problem_.empty() ? "This could not be stored." : store_problem_) + swap::spare_gone(now_, had));
    }
    writing_ = false;
    written_ = true;
    for (auto& w : swap::carry_words(plan_.lists, now_, [](std::uint32_t) { return true; })) warnings_.push_back(std::move(w));
    free_places();
    phase_ = Phase::WaitSave;
    started_ = now;
    since_ = -1;
    early_save_ = true;          // until the game says it is not saving: a save that began before this moment may hold only a part
    saves_ = game_.save_count();
    early_save_ = game_.saving();
    let_go_of_older();
    game_.journal("written");
    say("Done. Now save the game.");
}

bool Job::stored_well(int place, std::uint32_t kit)
{
    const swap::Stored is = game_.stored_piece(who_, place, planned(kit));
    if (is == swap::Stored::Unknown || is == swap::Stored::Whole) return true;
    log_.push_back(std::string(is == swap::Stored::Gaps ? "small gaps in " : is == swap::Stored::WontShow ? "would not show after a restart: " : "can't be checked: ") + hex(kit));
    if (is == swap::Stored::Gaps) return true;
    const auto e = std::find_if(plan_.custom.begin(), plan_.custom.end(), [&](const Entry& c) { return c.kit == kit; });
    const bool chosen = e != plan_.custom.end(), face = swap::is_core(who_, kit) || (chosen && must_stay(*e));
    // Taking something off must always work, also when what comes back had this fault before
    if (order_.kind == Order::Kind::PutOn && (face || (chosen && is == swap::Stored::WontShow))) {
        store_problem_ = swap::store_sentence(is, chosen ? hex(kit) : swap::stored_word(who_, kit));
        return false;
    }
    std::string w = is == swap::Stored::WontShow ? "Not stored completely: " + hex(kit) + ". It may be gone after a restart." : std::string("Ace can't check in this game version if everything is stored completely.");
    if (std::find(warnings_.begin(), warnings_.end(), w) == warnings_.end()) warnings_.push_back(std::move(w));
    return true;
}

// Runs in one tick. Places first, because a list only takes pieces the game knows. Only empty places are used, so until
// everything has been read back nothing of the old look is lost.
bool Job::write_all()
{
    const auto wrong = [&](const std::string& what) { log_.push_back("wrong after: " + what); return false; };
    const auto& l = plan_.lists;
    State s;
    std::vector<std::uint32_t> said_yes;
    for (const auto& x : l.store) if (game_.store(who_, x.place, x.kit)) said_yes.push_back(x.kit);
    if (!game_.read_state(who_, s)) return wrong("storing");
    for (const auto& x : l.store) if (s.places[static_cast<std::size_t>(x.place)] != x.kit) {
        // The game answers yes and stores nothing when a piece needs no place. That is only believed for a piece the item
        // list is not sure about, and never for a face or hair.
        const auto e = std::find_if(plan_.custom.begin(), plan_.custom.end(), [&](const Entry& c) { return c.kit == x.kit; });
        const bool core = e == plan_.custom.end() || must_stay(*e);
        if (core || !holds(plan_.unsure, x.kit) || !holds(said_yes, x.kit) || s.places[static_cast<std::size_t>(x.place)] != now_.places[static_cast<std::size_t>(x.place)]) return wrong("storing " + hex(x.kit));
        want_.places[static_cast<std::size_t>(x.place)] = now_.places[static_cast<std::size_t>(x.place)];
        warnings_.push_back("The game didn't store " + hex(x.kit) + ". It may be gone after the next load.");
        not_stored_ = true;
    } else if (!stored_well(x.place, x.kit)) return wrong("storing in full");
    for (const auto& r : l.records) game_.write_record(who_, r.slot, r.after);
    if (s.active != l.active || s.last != l.last) game_.set_active(who_, l.active, l.last);
    if (!game_.read_state(who_, s) || s.active != l.active || s.last != l.last) return wrong("the outfits");
    for (const auto& r : want_.records) {
        const swap::Record* got = s.find(r.slot);
        if (!got || !same_pieces(got->kits, r.kits)) return wrong("outfit " + hex(r.slot));
        if (got->kits != r.kits) log_.push_back("the game keeps another order in " + hex(r.slot));
    }
    for (const auto& x : l.store) if (s.places[static_cast<std::size_t>(x.place)] != want_.places[static_cast<std::size_t>(x.place)]) return wrong("storing " + hex(x.kit));
    return true;
}

// Everything is right already. A piece that stays stored only wastes a place, so nothing here can undo the change.
void Job::free_places() noexcept
{
    const auto& free = plan_.lists.free;
    for (const auto& f : free) try { game_.clear(who_, f.place); } catch (...) {}
    for (int attempt = 0; attempt < 2 && !free.empty(); ++attempt) try {
        State s;
        if (!game_.read_state(who_, s)) continue;
        for (const auto& f : free) if (s.places[static_cast<std::size_t>(f.place)] == f.kit) want_.places[static_cast<std::size_t>(f.place)] = f.kit;
        return;
    } catch (...) {}
}

bool Job::restore_all()
{
    for (int attempt = 0; attempt < 2; ++attempt) {
        State s;
        if (!game_.read_state(who_, s)) continue;
        s = but_carried(std::move(s), now_); // never Ace's to write
        for (std::size_t i = 0; i < now_.places.size(); ++i) if (now_.places[i] && s.places[i] != now_.places[i]) {
            if (s.places[i]) game_.clear(who_, static_cast<int>(i));
            game_.store(who_, static_cast<int>(i), now_.places[i]);
        }
        for (const auto& r : now_.records) if (const swap::Record* x = s.find(r.slot); x && x->kits != r.kits) game_.write_record(who_, r.slot, r.kits);
        if (s.active != now_.active || s.last != now_.last) game_.set_active(who_, now_.active, now_.last);
        for (std::size_t i = 0; i < now_.places.size(); ++i) if (!now_.places[i] && s.places[i]) game_.clear(who_, static_cast<int>(i));
        if (game_.read_state(who_, s) && swap::only_a_twin_gone(s = but_carried(std::move(s), now_), now_)) { now_.places = s.places; return true; }
    }
    return false;
}

void Job::wait_save(std::int64_t now)
{
    State s;
    const bool saving = game_.saving();
    if (early_save_) { // it may hold only a part of the change: wait for the next one
        saves_ = game_.save_count();
        early_save_ = saving;
    } else if (saving) {
        since_ = -1; // the count goes up when a save starts, so it must have been quiet for a while
    } else if (game_.save_count() != saves_) {
        if (since_ < 0) since_ = now;
        if (now - since_ < limits_.settle) return;
        if (!game_.read_state(who_, s) || (!states_match(s, want_) && !swap::only_the_game(want_, s, {}))) return stop(Phase::NotSaved, "The game has saved, but something else has changed too. Look at the character before you go on.");
        game_.journal("done: saved");
        if (!plan_.lists.will_not_stay.empty()) return stop(Phase::Done, "The game has saved, but a piece can't be kept. It will be gone after the next load.");
        if (not_stored_) return stop(Phase::Done, "The game has saved, but it did not store a piece. It may be gone after the next load.");
        return stop(Phase::Done, "The game has saved. If that was its autosave, save in your own slot too. After loading, wait a few seconds until the look is complete.");
    }
    if (now - started_ > limits_.saved) {
        if (!game_.read_state(who_, s) || (!states_match(s, want_) && !swap::only_the_game(want_, s, {}))) return stop(Phase::NotSaved, "Something has changed since. Look at the character before you save.");
        stop(Phase::NotSaved, "Not saved yet. Save the game to keep this.");
    }
}

// Somebody took a hat for the game's own: it says so, and never "nothing was changed"
std::string Job::ending(std::string why)
try {
    State s;
    const bool same_save = game_.ready(who_) && game_.read_state(who_, s) && swap::only_the_game(but_carried(now_, s), s, {});
    const auto& carry = plan_.lists.carry;
    const bool tried_one = std::any_of(carry.begin(), carry.end(), [&](Kit k) { return holds(target_, k.id); });
    const std::string left = same_save ? swap::not_back_words(was_, s) : tried_one ? " Your hat, glasses or headphones may be others now. Look in the items menu." : ""; // another save, or it can't be read
    if (left.empty()) return why;
    uneven_ = true;
    for (const std::string_view no : {" Nothing was changed.", " Nothing was stored.", " The old look is on."}) if (const auto at = why.find(no); at != std::string::npos) why.erase(at, no.size());
    return why + left;
} catch (...) { return why; } // it must end, whatever the game does

void Job::put_back(std::int64_t now)
{
    if (since_ < 0) { since_ = now; tries_ = 0; }
    const std::string why = message_;
    const auto give_up = [&] { stop(Phase::Stopped, ending(why) + " If the character looks wrong, change clothes once or load your save." + (uneven_ ? "" : " Nothing was stored.")); };
    if (now - since_ > limits_.put_back) return give_up();
    if (!game_.ready(who_)) return drop_body(); // afterwards it can be another save: look again before doing anything
    if (worn_at_ >= 0) {
        if (now - worn_at_ < limits_.settle) return;
        drop_body();
    }
    if (!dressing_) {
        const KitList tried = this->tried();
        State s;
        const bool read = game_.read_state(who_, s);
        bool other_save = false; // nothing is stored before the write: a tried piece in a place comes from a save loaded since
        // the game writes a hat that is worn into its place by itself: that is no other save
        const auto stored = [](const State& x, std::uint32_t k) { for (int i = 0; i < swap::kPlaces; ++i) if (!swap::carried_place(i) && x.places[static_cast<std::size_t>(i)] == k) return true; return false; };
        if (read) for (const Kit k : tried) other_save = other_save || (stored(s, k.id) && !stored(now_, k.id));
        if (read && !other_save) for (const auto& r : s.records) {
            const swap::Record* was = now_.find(r.slot);
            for (const Kit k : r.kits) if (holds(tried, k.id) && !(was && holds(was->kits, k.id)))
                return stop(Phase::Broken, "The game has written down the look that was only being tried on. Don't save. Load your last save.");
        }
        KitList hats = read && !other_save && hat_tries_ < 2 ? swap::not_back(was_, s) : KitList{};
        std::erase_if(hats, [&](Kit h) { return worn_place(catalog_, table_, h.id) < 0 && std::any_of(was_.records.begin(), was_.records.end(), [&](const auto& r) { return holds(r.kits, h.id); }); }); // no hat: worn or not, the game doesn't store it there
        KitList shown;
        if (game_.read_body(shown)) {
            const bool ours = std::any_of(shown.begin(), shown.end(), [&](Kit k) { return holds(tried, k.id); });
            const bool back = same_pieces(shown, body_), other_lists = other_save || (read && !states_match(but_carried(s, now_), now_));
            // back, or the game has dressed the person anew, from lists that are not the old ones any more
            if ((back && hats.empty()) || (other_lists && !tried.empty() && (other_save || !ours) && face_ok(table_, who_, shown))) {
                body_changed_ = false;
                return stop(Phase::Stopped, ending(!back ? why : why + (read && !swap::shows_the_same(now_, s) ? " The clothes or the look are others now, and the old ones are still on the screen. Change clothes once to see the new ones." : " The old look is on.")));
            }
            if (other_lists && !ours) return give_up(); // the old body may belong to another save
        }
        KitList back = body_;
        for (const Kit h : hats) if (!holds(body_, h.id) && game_.loaded(h)) { // worn for a moment, so that the game has it in its place again
            const int place = worn_place(catalog_, table_, h.id);
            std::erase_if(back, [&](Kit k) { return place >= 0 && worn_place(catalog_, table_, k.id) == place; });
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
    } else if (p == Poll::Failed || now - tried_at_ > limits_.body) drop_body(); // and again
}

} // namespace ace::hash

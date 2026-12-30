#include "session.hpp"
#include "text.hpp"
#include <algorithm>
#include <set>

namespace ace::facetest {
using namespace ace::swap;
using Phase = Job::Phase;

namespace {
constexpr int64_t kWatch = 30'000;
Limits job_limits()
{
    Limits l;
    l.all_requests = 180'000; // a dancer can need many outfits, or many hidden people
    l.saved = 20'000;         // this window goes on watching for the save by itself
    return l;
}
const char* name_of(Who w) { return w == Who::Lucia ? "Lucia" : "Jason"; }
std::set<uint32_t> heads(Who who, const State& s)
{
    std::set<uint32_t> r;
    for (uint32_t slot : look_records(s)) for (Kit k : s.find(slot)->kits) if (role_of(who, k.id) == Role::Head) r.insert(k.id);
    return r;
}
std::string warning(const std::string& w) { return w.substr(0, w.find(" \"Put it back anyway\"")); } // that choice is not in this test
bool same_pieces(KitList a, KitList b)
{
    auto less = [](Kit x, Kit y) { return x.id != y.id ? x.id < y.id : x.state < y.state; };
    std::sort(a.begin(), a.end(), less); std::sort(b.begin(), b.end(), less);
    return a == b;
}
bool same_faces(const State& a, const State& b) // the look outfits only: clothes may have changed
{
    const auto x = look_records(a), y = look_records(b);
    return x == y && !x.empty() && std::all_of(x.begin(), x.end(), [&](uint32_t s) { return same_pieces(a.find(s)->kits, b.find(s)->kits); });
}
std::set<uint32_t> eyes(Who who, const State& s)
{
    std::set<uint32_t> r;
    for (uint32_t slot : look_records(s)) for (Kit k : s.find(slot)->kits) if (role_of(who, k.id) == Role::Eyes) r.insert(k.id);
    return r;
}
std::set<uint32_t> pieces(const State& s)
{
    std::set<uint32_t> r;
    for (auto& x : s.records) for (Kit k : x.kits) r.insert(k.id);
    for (uint32_t k : s.places) if (k) r.insert(k);
    return r;
}
bool within(const KitList& a, const KitList& b) { return std::all_of(a.begin(), a.end(), [&](Kit k) { return std::any_of(b.begin(), b.end(), [&](Kit x) { return x.id == k.id; }); }); }
// Is this save the one these two copies are about? -1: no. Else: how many outfits are the same. Two saves can hold the
// same person, and Undo with the wrong pair would write one save's outfits into the other. So this is strict
int belongs(const State& s, const State& old, const State& last)
{
    if (s.who != old.who || s.who != last.who) return -1;
    const auto looks = look_records(last);
    if (looks.empty() || heads(s.who, s) != heads(s.who, last)) return -1;
    for (uint32_t slot : looks) if (const Record* n = s.find(slot); !n || n->kits.empty() || !within(n->kits, last.find(slot)->kits)) return -1;
    bool stored = false;
    for (std::size_t i = 0; i < s.places.size(); ++i) if (last.places[i] && last.places[i] != old.places[i] && s.places[i]) {
        if (s.places[i] != last.places[i]) return -1;
        stored = true;
    }
    int same = 0, other = 0; // the outfits Ace did not touch
    for (auto& r : last.records) {
        const Record *n = s.find(r.slot), *o = old.find(r.slot);
        if (!n || !o || !same_pieces(o->kits, r.kits) || (r.kits.empty() && n->kits.empty())) continue;
        ++(same_pieces(n->kits, r.kits) ? same : other);
    }
    return stored && same >= other ? same : -1;
}
} // namespace

bool same_look(const State& a, const State& b)
{
    if (a.places != b.places || a.active != b.active || a.last != b.last || a.records.size() != b.records.size()) return false;
    return std::all_of(a.records.begin(), a.records.end(), [&](const Record& r) { const Record* o = b.find(r.slot); return o && same_pieces(r.kits, o->kits); });
}

Session::Session(live::Natives& natives, live::Options options, CheckLimits check)
    : log_(options.log), live_(natives, [&] {
          options.log = [this](const std::string& t) {
              say(t);
              if (t == "journal: started" || t == "journal: written") say("  saves counted " + std::to_string(live_.save_count()) + ", saving " + (live_.saving() ? "yes" : "no"));
          };
          return std::move(options);
      }()), job_(live_, job_limits()), check_(live_, log_, check)
{
    if (stopped_in_the_middle()) {
        say("the journal ends with: " + live_.last_journal_line());
        lines_.push_back({"The last test stopped in the middle. If she looks wrong, don't save: load an older save, or press Undo.", 2});
    }
    show();
}

void Session::status(std::string s, std::vector<Line> lines)
{
    say("status: " + s);
    for (auto& l : lines) say("  " + l.text);
    status_ = std::move(s);
    lines_ = std::move(lines);
}

void Session::log_list(const char* head, const KitList& l)
{
    std::string s;
    for (Kit k : l) s += " " + hex(k.id) + (k.state == kBaseState ? "" : ":" + hex(k.state));
    say(std::string(head) + " (" + std::to_string(l.size()) + "):" + s);
}
void Session::log_state(const State& s)
{
    say(std::string(name_of(s.who)) + ": active " + hex(s.active) + ", last " + hex(s.last));
    std::string none, empty;
    for (auto& r : s.records) {
        if (!r.readable) none += " " + hex(r.slot);
        else if (r.kits.empty()) empty += " " + hex(r.slot);
        else log_list(("  outfit " + hex(r.slot)).c_str(), r.kits);
    }
    if (!empty.empty()) say("  empty:" + empty);
    if (!none.empty()) say("  no list:" + none);
    std::string places;
    for (int i = 0; i < kPlaces; ++i) if (s.places[static_cast<std::size_t>(i)]) places += " " + std::to_string(i) + "=" + hex(s.places[static_cast<std::size_t>(i)]);
    say("  places:" + (places.empty() ? " all empty" : places));
}

Session::StoredNow Session::stored_now(const State& s, const char* when, bool always)
{
    StoredNow n;
    std::string all;
    for (int i = 0; i < kPlaces; ++i) if (const uint32_t k = s.places[static_cast<std::size_t>(i)]) {
        Kit piece{k};
        for (auto& r : s.records) for (Kit x : r.kits) if (x.id == k) piece = x;
        const Stored is = live_.stored_piece(s.who, i, piece);
        ++n.pieces;
        n.gaps += is == Stored::Gaps; n.unread += is == Stored::Unreadable; n.unknown += is == Stored::Unknown;
        if (is == Stored::WontShow) n.broken.push_back(k);
        static constexpr const char* words[] = {"nobody can say", "complete", "small gaps", "NOT COMPLETE", "can't be checked"};
        all += "\n    place " + std::to_string(i) + " " + kit_word(s.who, k) + ", " + words[static_cast<int>(is)] + ": " + live_.stored_fields(s.who, i);
    }
    std::string& last = stored_logged_[static_cast<int>(s.who)];
    if (!always && last == all) return n;
    last = all;
    say(std::string("  stored pieces of ") + name_of(s.who) + ", " + when + ": " + std::to_string(n.pieces) + ", not complete " + std::to_string(n.broken.size()) + ", with small gaps " + std::to_string(n.gaps) + ", not checked " + std::to_string(n.unread + n.unknown));
    for (std::size_t at = 0; at < all.size();) { const std::size_t end = std::min(all.find('\n', at + 1), all.size()); say(all.substr(at + 1, end - at - 1)); at = end; }
    return n;
}
Line Session::stored_line(Who who, const StoredNow& n)
{
    if (!n.broken.empty()) {
        std::string what;
        std::set<std::string> once;
        for (uint32_t k : n.broken) if (const std::string w = kit_word(who, k); once.insert(w).second) what += (what.empty() ? "" : ", ") + w;
        return {"Not complete in this save: " + what + ". You would not see it after a restart.", 2};
    }
    if (n.unread || n.unknown) return {"Ace can't check in this game version if the stored pieces are complete.", 2};
    if (!n.pieces) return {"No stored pieces.", 0};
    return {"Every stored piece is complete enough to show." + std::string(n.gaps ? " Small gaps are in the log." : ""), 1};
}

// pieces of the look outfits and the worn one that should be there and are not
std::vector<uint32_t> Session::missing_of(const State& now, const State& want) const
{
    std::vector<uint32_t> r, slots = look_records(want);
    slots.push_back(kWornRecord);
    for (uint32_t slot : slots) {
        const Record *w = want.find(slot), *n = now.find(slot);
        if (w) for (Kit k : w->kits) if ((!n || std::none_of(n->kits.begin(), n->kits.end(), [&](Kit x) { return x.id == k.id; })) && std::find(r.begin(), r.end(), k.id) == r.end()) r.push_back(k.id);
    }
    return r;
}
std::string Session::words(Who who, const std::vector<uint32_t>& kits) const
{
    std::string s;
    std::set<std::string> once;
    for (uint32_t k : kits) if (const std::string w = kit_word(who, k); once.insert(w).second) s += (s.empty() ? "" : ", ") + w;
    return s;
}

// ---- "Don't save" ----------------------------------------------------------------------------------------------------
// It goes only when a save without the damage is loaded. A loading screen alone proves nothing: the game may show one
// for other reasons, and an autosave may have caught the half look.
void Session::alarm(std::string text)
{
    banner_ = std::move(text);
    banner_loads_ = live_.loads();
    lost_rows_ = banner_.find("wardrobe") != std::string::npos;
    can_undo_ = false;
    bad_.reset();
}
bool Session::stopped_in_the_middle() const
{
    const std::string last = live_.last_journal_line();
    return last.ends_with(" started") || last.ends_with(" broken");
}
bool Session::half_changed(const State& s) const
{
    const auto old = live_.before(s.who), last = live_.after(s.who);
    const bool is_old = old && same_look(s, old->state), is_new = last && same_look(s, last->state);
    if (bad_ && bad_->who == s.who && same_look(s, *bad_) && !is_old && (!is_new || lost_rows_)) return true;
    if (is_old || is_new || !old || !last) return false;
    // outfit by outfit: only pieces of the old look, only pieces of the new one, or neither
    int olds = 0, news = 0, odd = 0;
    bool gone = false, faceless = false;
    for (uint32_t slot : look_records(last->state)) {
        const Record *n = s.find(slot), *o = old->state.find(slot), *l = last->state.find(slot);
        if (!n || !o || same_pieces(o->kits, l->kits)) continue;
        if (n->kits.empty() && !o->kits.empty()) continue; // not there yet, as in saves from early in the story: Ace never leaves one empty
        const auto has = [&](const Record* r, Role role) { return std::any_of(r->kits.begin(), r->kits.end(), [&](Kit k) { return role_of(s.who, k.id) == role; }); };
        for (Role role : {Role::Head, Role::Eyes}) faceless = faceless || (has(o, role) && !has(n, role));
        const bool in_old = within(n->kits, o->kits), in_new = within(n->kits, l->kits);
        ++(in_old == in_new ? odd : in_old ? olds : news);
        gone = gone || (in_new && !within(l->kits, n->kits)) || (in_old && !within(o->kits, n->kits));
    }
    if (!(news && (olds || odd)) && !gone) return false;
    // Another save of hers can have fewer pieces too. So something that only came with Ace's look has to be in it, or Ace was
    // stopped in the middle and a face is not whole
    return aces_in(s) || (faceless && stopped_in_the_middle());
}
bool Session::aces_in(const State& s) const
{
    const auto old = live_.before(s.who), last = live_.after(s.who);
    if (!last) return false;
    const auto was = old ? pieces(old->state) : std::set<uint32_t>{}, left = pieces(last->state), now = pieces(s);
    return std::any_of(now.begin(), now.end(), [&](uint32_t k) { return left.contains(k) && !was.contains(k) && !is_own(s.who, k); });
}
bool Session::undoable(const State& s) const
{
    const auto old = live_.before(s.who), last = live_.after(s.who);
    const auto on = heads(s.who, s);
    if (!old || on.empty()) return false;
    if (can_undo_) return true;
    if (same_faces(s, old->state)) return false;
    // the same head alone is not enough: another save can have the same person with somebody else's eyes
    const auto theirs = last ? eyes(s.who, last->state) : std::set<uint32_t>{}, now_on = eyes(s.who, s);
    return (last && heads(s.who, last->state) == on && std::includes(theirs.begin(), theirs.end(), now_on.begin(), now_on.end())) || half_changed(s);
}
void Session::choose_copies(Who who, const State& s)
{
    const auto old = live_.before(who), last = live_.after(who);
    if (old && (same_faces(s, old->state) || (last && belongs(s, old->state, last->state) >= 0))) return;
    std::string best;
    int most = -1;
    for (auto& name : live_.old_copies(who)) if (const auto o = live_.old_before(who, name), l = live_.old_after(who, name); o && l)
        if (const int n = belongs(s, o->state, l->state); n > most) { most = n; best = name; }
    if (best.empty()) return;
    say("this save fits the older copies " + best + (live_.bring_back(who, best) ? ": they are the current ones again" : ", but they could not be used"));
}
// every list is right, and the person on screen has no eyes all the same
void Session::eyes_not_on_screen(const State& s, const KitList& body, std::vector<Line>& lines)
{
    const auto want = eyes(s.who, s);
    if (body.empty() || want.empty() || std::any_of(body.begin(), body.end(), [&](Kit k) { return want.contains(k.id); })) return;
    lines.push_back({"The eyes are in the look, but not on screen. If you have saved, close the game and start it again.", 0});
}
void Session::still_drawn_broken(const State& s, const std::vector<uint32_t>& broken, std::vector<Line>& lines)
{
    std::vector<uint32_t> bad;
    std::set<uint32_t> once;
    for (uint32_t slot : look_records(s)) for (Kit k : s.find(slot)->kits)
        if (once.insert(k.id).second && is_core(s.who, k.id) && std::find(broken.begin(), broken.end(), k.id) == broken.end() && live_.drawn_piece(k) == Stored::WontShow) bad.push_back(k.id);
    if (!bad.empty()) lines.push_back({"This save is fine, but the game still uses the broken " + words(s.who, bad) + " from a save you loaded before. Close the game and start it again.", 0});
}
Session::Look Session::which(const State& s) const
{
    const auto old = live_.before(s.who), last = live_.after(s.who);
    if (!last) return Look::NoCopy;
    if (old && same_faces(s, old->state)) return Look::Before;
    const auto on = heads(s.who, s);
    return on.empty() || on == heads(s.who, last->state) || half_changed(s) ? Look::Ace : Look::Other;
}
void Session::after_load(int64_t now)
{
    State s;
    if (!live_.look_at(job_who_, s) || (heads(job_who_, s).empty() && now - watch_.start < 60'000)) return; // not there yet: again in a second
    deciding_ = false;
    if (half_changed(s)) {
        say("the loaded save has the half changed look in it");
        can_undo_ = !lost_rows_ && live_.before(job_who_).has_value();
        banner_ = std::string("The look in this save is broken. Don't save. Load an older save") + (can_undo_ ? ", or press Undo." : ".");
        bad_ = std::move(s);
        return;
    }
    say("the loaded save is good");
    if (stopped_in_the_middle()) live_.journal("done: a good save was loaded");
    banner_.clear();
    bad_.reset();
    lost_rows_ = can_undo_ = false;
}

// ---- the choices -----------------------------------------------------------------------------------------------------
void Session::act(Action a, int64_t now)
{
    if (a == Action::None || a == Action::Close) return;
    if (a == Action::Stop) {
        next_ = Action::None;
        if (check_.running()) { check_.stop(); return status("Stopped. Nothing was changed."); }
        if (job_.phase() != Phase::Ask) return job_.cancel();
        job_.answer(false); // that ends it at once, not in the next tick
        phase_ = job_.phase();
        return after_job();
    }
    if (a == Action::Yes) return job_.answer(true);
    if (check_.running() || watch_.on) return; // the menu says so already
    if (job_.busy()) {
        if (job_.phase() == Phase::WaitSave) next_ = a; // done already, it only waits for the save
        return;
    }
    if (a == Action::Read) return read();
    if (!blocked_.empty()) return status(blocked_);
    if (!banner_.empty() && !(a == Action::Undo && can_undo_)) return status("Load your last save first.");
    const auto who = live_.played();
    if (!who) return status("Load a save first, and play as Lucia or Jason.");
    if (!live_.ready(*who)) return status(live_.why_not(*who));
    save_.on = false;
    switch (a) {
    case Action::Check: check_.start(now); return status("Checking faces. Stand still. You can stop at any time.");
    case Action::Nine: return put_on("s_f_y_aa_dancernine1nine_00_face5", "Nine1Nine dancer 5", now);
    case Action::Strip: return put_on("s_f_x_pg_stripclubdancers_00_face10", "Strip club dancer 10", now);
    case Action::Undo: return undo(now);
    default: return;
    }
}

void Session::put_on(const char* id, const char* name, int64_t now)
{
    const Who who = *live_.played();
    if (!find_person(who, id)) return status(std::string(name) + " only fits " + name_of(who == Who::Lucia ? Who::Jason : Who::Lucia) + ". Switch characters first.");
    State state;
    if (!live_.read_state(who, state)) { say("not read: " + live_.trouble()); return status("The outfits can't be read. Wait a moment, then try again."); }
    // The copy for Undo is the look before Ace. Is the one on disk still about this save?
    choose_copies(who, state);
    Request r;
    r.person = id;
    r.parts = kFace | kHair;
    auto old = live_.before(who);
    const auto last = live_.after(who);
    if (live_.has_before(who) && !(old && last && same_faces(state, last->state) && !same_faces(state, old->state))) {
        if (heads(who, state).empty()) return status("The face isn't there yet. Wait half a minute, then try again.");
        if (undoable(state)) return status("This look is not the one Ace left. Press Undo first.");
        if (!old && last && heads(who, state) == heads(who, last->state)) return status("The copy for Undo is damaged. Load your spare save instead.");
        // the look from before, or a save the copies are not about. They keep: Undo finds them again when their save is loaded
        say("the copy on disk is not about this look: put away");
        if (!live_.put_away(who)) return status("The old copy for Undo can't be put away. Nothing was changed.");
        old.reset();
    }
    if (old) r.before = &old->state;
    if (old && last) { // somebody else over the one that is on: a save with that one can still be loaded, and needs its copies
        std::set<uint32_t> h;
        for (Kit k : kits(find_person(who, id)->face)) if (role_of(who, k.id) == Role::Head) h.insert(k.id);
        if (h != heads(who, last->state) && !live_.keep_pair(who)) return status("The old copy for Undo can't be put away. Nothing was changed.");
    }
    const auto on = heads(who, state);
    over_other_ = !old && std::any_of(on.begin(), on.end(), [&](uint32_t k) { return !is_own(who, k); });
    say(std::string("---- put on: ") + id + " on " + name_of(who) + (old ? ", Undo keeps the first look" : "") + " ----");
    log_state(state);
    what_ = name;
    undoing_ = after_kept_ = no_copy_ = false;
    old_after_ = last;
    job_who_ = who;
    logged_ = 0;
    live_.hidden_only(find_person(who, id)); // the others only share small pieces with her
    phase_ = Phase::Check;
    job_loads_ = live_.loads();
    job_.start(who, r, now);
    status("Loading " + what_ + "...");
}

void Session::undo(int64_t now)
{
    const Who who = *live_.played();
    State state;
    const bool read = live_.read_state(who, state);
    if (read) choose_copies(who, state); else say("not read: " + live_.trouble());
    const auto old = live_.before(who), last = live_.after(who);
    if (!old) return status(live_.has_before(who) ? "The copy for Undo is damaged. Load your spare save instead." : "There is nothing to undo.");
    if (!read) return status("The outfits can't be read. Wait a moment, then try again.");
    if (heads(who, state).empty()) return status("The face isn't there yet. Wait half a minute, then try again.");
    if (same_faces(state, old->state) && !can_undo_) return status("The look from before the test is on already. There is nothing to undo.");
    if (!undoable(state)) return status("This save doesn't have the look Ace put on. There is nothing to undo.");
    Request r;
    r.kind = Request::Kind::Undo;
    r.before = &old->state;
    if (last) r.after = &last->state;
    say(std::string("---- undo on ") + name_of(who) + " ----");
    log_state(state);
    what_ = "the old look";
    undoing_ = true;
    after_kept_ = no_copy_ = over_other_ = false;
    old_after_ = last;
    job_who_ = who;
    logged_ = 0;
    live_.hidden_only(nullptr);
    phase_ = Phase::Check;
    job_loads_ = live_.loads();
    job_.start(who, r, now, &old->body);
    status("Putting the old look back...");
}

void Session::read()
{
    const auto who = live_.played();
    if (!who || !live_.calm()) return status("Load a save first.");
    say("---- read the look ----");
    std::vector<Line> lines;
    State mine;
    bool all = true;
    for (Who w : {Who::Lucia, Who::Jason}) {
        State s;
        if (!live_.look_at(w, s)) { all = false; say(std::string(name_of(w)) + " can't be read: " + live_.trouble()); continue; }
        log_state(s);
        const StoredNow n = stored_now(s, "read", true);
        if (w == *who) { mine = s; lines.push_back(stored_line(w, n)); }
    }
    KitList body;
    if (live_.read_body(body)) log_list("on the body", body); else { all = false; say("the body can't be read: " + live_.trouble()); }
    State full;
    if (live_.read_state(*who, full)) {
        std::string rows;
        for (uint32_t r : full.hair_rows) rows += " " + hex(r);
        say("barber rows:" + (rows.empty() ? " none" : rows));
    } else { all = false; say("not everything can be read: " + live_.trouble()); }
    const Look look = mine.records.empty() ? Look::NoCopy : which(mine);
    if (look == Look::Before) lines.push_back({"This is the look from before the test.", 1});
    if (look == Look::Other) lines.push_back({"This save doesn't have the look Ace put on.", 0});
    if (const auto last = live_.after(*who); last && look == Look::Ace) {
        const auto gone = missing_of(mine, last->state);
        std::string ids;
        for (uint32_t k : gone) ids += " " + hex(k);
        say("compared with what Ace left: missing" + (ids.empty() ? " nothing" : ids));
        const std::size_t said = lines.size();
        const auto broken = stored_now(mine, "read", false).broken;
        if (gone.empty()) still_drawn_broken(mine, broken, lines);
        if (gone.empty() && broken.empty() && lines.size() == said) eyes_not_on_screen(mine, body, lines);
        if (!gone.empty()) lines.push_back({"Missing from the look Ace put on: " + words(*who, gone), 2});
        else if (broken.empty() && lines.size() == said) lines.push_back({"The look Ace put on is complete.", 1});
        for (uint32_t k : heads(*who, last->state)) if (std::none_of(body.begin(), body.end(), [&](Kit b) { return b.id == k; })) { lines.push_back({"The head on screen is another one.", 2}); say("head " + hex(k) + " is not on the body"); }
    }
    status(all ? "Read. Everything is in the log. Nothing was changed." : "Some of it could not be read. See the log. Nothing was changed.", std::move(lines));
}

// ---- the job ---------------------------------------------------------------------------------------------------------
void Session::trace(int64_t now)
{
    if (!trace_end_ || now < trace_at_) return;
    if (now > trace_end_ || !live_.calm()) { trace_end_ = 0; traced_.reset(); return; }
    trace_at_ = now + 200;
    KitList l;
    if (!live_.read_body(l)) return;
    if (traced_ && *traced_ == l) return;
    std::string s = "body after " + std::to_string(now - trace_from_) + " ms: " + std::to_string(l.size()) + " pieces";
    if (traced_) {
        auto difference = [&](const char* word, const KitList& a, const KitList& b) { for (Kit k : a) if (std::find(b.begin(), b.end(), k) == b.end()) s += std::string(word) + hex(k.id) + " " + swap::kit_word(job_who_, k.id); };
        difference("; gone ", *traced_, l);
        difference("; new ", l, *traced_);
    }
    say(s);
    traced_ = std::move(l);
}

void Session::step_job(int64_t now)
{
    const bool was_busy = job_.busy();
    if (!was_busy) return;
    if (!live_.calm() && (job_.phase() == Phase::Hair || job_.phase() == Phase::WaitSave)) return; // nothing while loading
    job_.tick(now);
    for (; logged_ < job_.log().size(); ++logged_) say("job: " + job_.log()[logged_]);
    const Phase p = job_.phase();
    if (p == phase_) return;
    phase_ = p;
    if (p == Phase::Dress) { traced_.reset(); trace_from_ = trace_at_ = now; trace_end_ = now + 25'000; }
    // On disk before anything is changed: Undo needs it after a restart. Not for Undo itself: until its result is saved,
    // the save still has the look Ace put on
    if (p == Phase::Dress && !undoing_) {
        after_kept_ = live_.save_after(job_who_, {job_.after(), {}});
        if (!after_kept_) { say("what Ace will leave behind could not be put on disk"); no_copy_ = true; job_.cancel(); }
    }
    switch (p) {
    case Phase::Ask: {
        std::vector<Line> l;
        for (auto& k : job_.plan().will_not_stay) l.push_back({"Will be gone: " + k.what, 2});
        return status(job_.message(), l);
    }
    case Phase::Dress: return status("Trying it on...");
    case Phase::Write: return status("Storing...");
    case Phase::PutBack: return status("Putting the old look back...");
    case Phase::WaitSave: {
        written_saves_ = live_.save_count();
        written_early_ = live_.saving();
        if (!undoing_) live_.save_after(job_who_, {job_.after(), {}});
        else if (can_undo_) { banner_.clear(); bad_.reset(); can_undo_ = false; } // every list was read back
        std::vector<Line> l;
        if (State s; live_.look_at(job_who_, s)) l.push_back(stored_line(job_who_, stored_now(s, "right after storing", true)));
        for (auto& w : job_.warnings()) l.push_back({warning(w), 0});
        if (over_other_) l.push_back({"Another face was on before this. Undo goes back to that one.", 0});
        return status(job_.message(), l);
    }
    default: break;
    }
    if (!job_.busy()) after_job();
}

void Session::after_job()
{
    const Phase p = job_.phase();
    std::vector<Line> l;
    if (State s; (p == Phase::Done || p == Phase::NotSaved) && live_.calm() && live_.look_at(job_who_, s)) l.push_back(stored_line(job_who_, stored_now(s, p == Phase::Done ? "after the save" : "before the save", true)));
    if (p == Phase::Done || p == Phase::NotSaved) for (auto& w : job_.warnings()) l.push_back({warning(w), 0}); // they are about a look that is on
    if ((p == Phase::Done || p == Phase::NotSaved) && over_other_) l.push_back({"Another face was on before this. Undo goes back to that one.", 0});
    say(std::string("job ended: ") + (p == Phase::Done ? "done" : p == Phase::NotSaved ? "not saved yet" : p == Phase::Stopped ? "stopped" : "BROKEN"));
    if (p == Phase::NotSaved && job_loads_ != live_.loads()) return say(job_.message()); // a save was loaded instead
    if (p == Phase::NotSaved) save_ = {true, written_early_, undoing_, job_.after(), written_saves_, -1};
    if (p == Phase::Stopped && after_kept_) { if (old_after_) live_.save_after(job_who_, *old_after_); else live_.drop_after(job_who_); }
    if (p == Phase::Broken) alarm(job_.message());
    status(no_copy_ && p == Phase::Stopped ? "The files for Undo can't be written. Is the disk full? Nothing was changed." : job_.message(), std::move(l));
    State s;
    KitList body;
    if (live_.calm() && live_.look_at(job_who_, s)) log_state(s);
    if (live_.calm() && live_.played() == job_who_ && live_.read_body(body)) log_list("on the body", body);
}

// The job gives up waiting early so that the next choice works. A later save is still noticed here.
void Session::step_save(int64_t now)
{
    if (live_.calm()) { // whatever saves, and whoever asked for it: the log has what is stored at that moment
        const bool is = live_.saving();
        if (is && !was_saving_) for (Who w : {Who::Lucia, Who::Jason}) if (State s; live_.look_at(w, s)) stored_now(s, "a save is starting", w == live_.played());
        was_saving_ = is;
    }
    if (!save_.on || !live_.calm()) return;
    const bool saving = live_.saving();
    if (save_.early) { save_.saves = live_.save_count(); save_.early = saving; return; }
    if (saving) { save_.quiet = -1; return; }
    if (live_.save_count() == save_.saves) return;
    if (save_.quiet < 0) save_.quiet = now;
    if (now - save_.quiet < 1'000) return;
    save_.on = false;
    State s;
    if (!live_.look_at(save_.want.who, s) || !same_look(s, save_.want)) return status("The game has saved, but something else has changed too. Look at the character before you go on.");
    live_.journal("done: saved");
    status("The game has saved. If that was its autosave, save in your own slot too.");
}

// ---- after a load: write down everything once a second, change nothing -----------------------------------------------
void Session::step_repair(int64_t now)
{
    if (!watch_.keeper) return;
    const auto r = watch_.keeper->tick(now);
    for (; logged_repair_ < watch_.keeper->log().size(); ++logged_repair_) say("repair: " + watch_.keeper->log()[logged_repair_]);
    if (r == swap::Keeper::Result::Busy) return;
    if (r == swap::Keeper::Result::Repaired || r == swap::Keeper::Result::StillMissing) watch_.repaired = {watch_.keeper->message(), r == swap::Keeper::Result::Repaired ? 1 : 2};
    if (!watch_.repaired.text.empty()) say(watch_.repaired.text); else say("repair: nothing to do, or the look was changed");
    watch_.keeper.reset();
    watch_.first = true; // look at everything once more
}

void Session::step_watch(int64_t now)
{
    step_repair(now);
    if (live_.loads() != loads_) {
        loads_ = live_.loads();
        if (!job_.busy() && ((!banner_.empty() && loads_ != banner_loads_) || (banner_.empty() && stopped_in_the_middle()))) {
            deciding_ = true;
            can_undo_ = false;
            banner_ = "Ace looks at the save you loaded. Don't save until it has finished.";
        }
        save_.on = false;
        next_ = Action::None;
        if (check_.running()) return; // it waits by itself, and its log would be hard to read
        watch_ = {};
        watch_.on = true;
        watch_.start = watch_.next = now;
        stored_logged_[0].clear(); stored_logged_[1].clear();
        say("---- a save was loaded: watching for 30 seconds, then putting back what is missing ----");
        status("A save was loaded. Don't save yet: Ace watches for 30 seconds. Look at the face.");
    }
    if (!watch_.on || now < watch_.next || !live_.calm()) return;
    watch_.next = now + 1'000;
    const int second = static_cast<int>((now - watch_.start) / 1'000);
    for (Who w : {Who::Lucia, Who::Jason}) {
        State s;
        const std::string at = "second " + std::to_string(second) + ", " + name_of(w);
        if (!live_.look_at(w, s)) { say(at + ": can't be read: " + live_.trouble()); continue; }
        State& before = watch_.seen[static_cast<int>(w)];
        if (!watch_.first && s == before) say(at + ": the same");
        else { say(at + ":"); log_state(s); }
        before = s;
        const StoredNow stored = stored_now(s, at.c_str(), false);
        if (live_.played() != w) continue;
        if (!watch_.keeper) watch_.broken = stored.broken; // in the middle of a repair a place can be empty
        if (now - watch_.start >= 9'000 && !watch_.chosen && !watch_.keeper && !job_.busy() && blocked_.empty() && !heads(w, s).empty()) { watch_.chosen = true; choose_copies(w, s); }
        const Look look = which(s);
        watch_.look_is_aces = look == Look::Ace;
        watch_.before = look == Look::Before;
        watch_.compared = look == Look::Ace;
        if (const auto last = live_.after(w); last && look == Look::Ace) {
            watch_.missing = missing_of(s, last->state);
            std::string ids;
            for (uint32_t k : watch_.missing) ids += " " + hex(k);
            if (!ids.empty()) { watch_.missing_until = second; say("  missing from what Ace left:" + ids); }
            // the game loads twice after a start, about 7 seconds apart: first see what it does by itself
            for (uint32_t k : watch_.broken) ids += " " + hex(k) + " (not complete)";
            if (!ids.empty() && now - watch_.start >= 9'000 && !watch_.tried && banner_.empty() && !deciding_ && blocked_.empty() && aces_in(s)) { // nothing of Ace's in it: then it is another save
                watch_.tried = true;
                watch_.keeper = std::make_unique<swap::Keeper>(live_, last->state, now, 20'000);
                logged_repair_ = 0;
                traced_.reset(); trace_from_ = trace_at_ = now; trace_end_ = now + 40'000;
                say("---- putting back:" + ids + " ----");
            }
        }
        KitList body;
        if (!live_.read_body(body)) say("  the body can't be read: " + live_.trouble());
        else if (body == watch_.body) say("  on the body: the same");
        else log_list("  on the body", watch_.body = body);
    }
    watch_.first = false;
    if (now - watch_.start < kWatch || watch_.keeper) return;
    watch_.on = false;
    std::vector<Line> l;
    if (!watch_.repaired.text.empty() && (watch_.repaired.mood == 2 || (watch_.missing.empty() && watch_.broken.empty()))) l.push_back(watch_.repaired);
    else if (watch_.before) l.push_back({"This is the look from before the test.", 1});
    else if (watch_.compared && !watch_.missing.empty()) l.push_back({"Still missing: " + words(live_.played().value_or(Who::Lucia), watch_.missing) + ". Don't save now.", 2});
    else if (watch_.compared && watch_.missing_until >= 0 && watch_.broken.empty()) l.push_back({"Pieces were missing until second " + std::to_string(watch_.missing_until) + ". Now all are there.", 0});
    if (!watch_.broken.empty() && watch_.repaired.mood != 2) // not Ace's look, or nothing was allowed: only say it
        l.push_back({"Not complete in this save: " + words(live_.played().value_or(Who::Lucia), watch_.broken) + ". It can't show. " + (watch_.look_is_aces ? "Press Undo and save. Close the game and start it again. Then put the look on." : "Load an older save."), 2});
    if (State s; watch_.compared && watch_.missing.empty() && live_.look_at(live_.played().value_or(Who::Lucia), s)) {
        const std::size_t said = l.size();
        still_drawn_broken(s, watch_.broken, l);
        if (watch_.broken.empty() && l.size() == said) eyes_not_on_screen(s, watch_.body, l);
        if (l.empty()) l.push_back({"The look Ace left was complete from the start.", 1});
    }
    for (auto& x : l) say(x.text);
    status("Finished watching. You can choose now.", std::move(l));
    const Who mine = live_.played().value_or(Who::Lucia);
    if (!deciding_ && banner_.empty() && watch_.compared && std::any_of(watch_.missing.begin(), watch_.missing.end(), [&](uint32_t k) { return role_of(mine, k) == Role::Head || role_of(mine, k) == Role::Eyes; })) {
        deciding_ = true; // saved like this, the face would be gone for good
        job_who_ = mine;
        banner_ = "The face is not complete. Don't save. Wait a minute.";
    }
    if (deciding_) after_load(now);
}

// ---- every tick ------------------------------------------------------------------------------------------------------
void Session::tick(int64_t now)
{
    live_.tick(now);
    if (!live_.alarm().empty() && banner_.empty()) alarm(live_.alarm());
    if (now >= decide_at_ && live_.calm()) {
        decide_at_ = now + 1'000;
        if (deciding_ && !watch_.on && live_.loads() == loads_) after_load(now);
        State s;
        if (!banner_.empty() && !deciding_ && !bad_ && live_.loads() == banner_loads_ && live_.look_at(job_who_, s)) bad_ = std::move(s);
    }
    step_watch(now);
    act(pressed_.exchange(Action::None), now);
    step_job(now);
    trace(now);
    if (next_ != Action::None && !job_.busy()) act(std::exchange(next_, Action::None), now);
    if (check_.running()) {
        check_.tick(now);
        if (!check_.running()) {
            std::vector<Line> l;
            for (auto& r : check_.results()) if (r.main) l.push_back({r.text, r.what == Checker::Result::No || r.what == Checker::Result::Part ? 2 : 1});
            for (auto& r : check_.results()) if (!r.main && r.what == Checker::Result::No && l.size() < 6) l.push_back({r.text, 2});
            status(check_.summary(), std::move(l));
        }
    }
    step_save(now);
    show();
}

void Session::show()
{
    View v;
    const auto who = live_.played();
    if (who) v.who = name_of(*who);
    v.status = status_;
    v.banner = banner_;
    v.lines = lines_;
    const Phase p = job_.phase();
    const bool waiting = p == Phase::WaitSave, busy = check_.running() || watch_.on || (job_.busy() && !waiting);
    if (check_.running()) {
        v.progress = check_.doing();
        v.lines.clear();
        const auto& r = check_.results();
        for (std::size_t i = 0; i < r.size(); ++i) if (r[i].main || i + 4 >= r.size())
            v.lines.push_back({r[i].text, r[i].what == Checker::Result::No || r[i].what == Checker::Result::Part ? 2 : 1});
    } else if (watch_.on) v.progress = "Don't press anything yet.";
    else if (next_ != Action::None) v.progress = "One moment: the next step starts by itself.";
    else if (waiting || save_.on) v.progress = "Press Home to close this window, then save from the pause menu.";
    else if (p == Phase::Load) v.progress = "This can take up to three minutes.";
    if (!blocked_.empty()) v.progress = blocked_; // the choices are grey: say why
    if (p == Phase::Ask) v.menu = {{Action::Yes, "Go on", true}, {Action::Stop, "Stop, change nothing", true}};
    else {
        const bool may = !busy && banner_.empty() && blocked_.empty();
        v.menu = {{Action::Check, "1  Check faces (changes nothing)", may},
                  {Action::Nine, "2  Put on Nine1Nine dancer 5 (face and hair)", may},
                  {Action::Strip, "3  Put on strip club dancer 10 (face and hair)", may},
                  {Action::Undo, "4  Undo", may || (can_undo_ && !busy && blocked_.empty())},
                  {Action::Read, "5  Read the look (changes nothing)", !busy},
                  busy && !watch_.on && (check_.running() || p < Phase::Write) ? Entry{Action::Stop, "Stop", true} : Entry{Action::Close, "Close", true}};
    }
    std::lock_guard lock(mutex_);
    view_ = std::move(v);
}

} // namespace ace::facetest

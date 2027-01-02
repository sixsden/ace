#include "ops.hpp"
#include <algorithm>
#include <charconv>
#include <set>

namespace ace::actions {
using Phase = swap::Job::Phase;

namespace {
// After a load. Seen in the real game: after a start the same save is loaded a second time, about 7 seconds later. Each load starts the
// clock again. 10.3 to 13 seconds after it the game changes from the outfit of the night to the real one and writes the base look anew:
// lashes and brows come only then. So a gap counts when that is over and the look has stood still for a while
constexpr std::int64_t kDisk = 30'000; // so long an action waits for its files. One file alone is tried for 7 seconds
constexpr std::int64_t kSettle = 20'000, kSettleKnown = 30'000, kSettleStored = 15'000, kStill = 3'000;
constexpr const char* kOldSave = "Don't save. Load your last save.";
swap::Limits limits()
{
    swap::Limits l;
    l.all_requests = 180'000;   // a person can need many outfits
    l.saved = 0;                // Session watches for the save itself, so that the next action can start
    return l;
}
bool waits(Phase p) { return p == Phase::Hair || p == Phase::WaitSave; }
constexpr const char* kAgainShort = "after loading, put it on again in the items menu";
constexpr const char* kStartAgain = "If you have saved, close the game and start it again.";
// A face without eyes, or none at all
bool eyes_gone(const State& s)
{
    const swap::Record* r = s.find(swap::kBaseLook);
    const auto has = [&](swap::Role role) { return r && std::any_of(r->kits.begin(), r->kits.end(), [&](Kit k) { return swap::role_of(s.who, k.id) == role; }); };
    return !has(swap::Role::Head) || !has(swap::Role::Eyes);
}
const swap::Person& nobody() { static const swap::Person p{}; return p; }
} // namespace

Session::Here::Here() = default;
Session::Here::~Here() = default;
Session::Here::Here(const Here&) = default;
Session::Here& Session::Here::operator=(const Here&) = default;

Session::Session(live::Natives& natives, const hash::Table& table, const items::Index* index, Options options)
    : options_(std::move(options)), table_(table), index_(index),
      live_(natives, {.folder = options_.folder, .files = options_.files, .build = options_.build, .hidden_people = options_.hidden_people, .log = [this](const std::string& s) { say(s); }}),
      reader_(natives), under_(std::make_unique<Under>(live_, table, index, [this](const std::string& s) { say(s); })),
      history_(std::make_unique<History>(options_.folder / (options_.files + "-history"), options_.disk_thread, [this](const std::string& s) { say(s); })),
      loader_(std::make_unique<Loader>(*under_)), swap_(*under_, limits()), hash_(*under_, table, index, limits())
{
    under_->is_covered = [this](const State& want, const KitList* exact, const KitList& shown) { return is_covered(want, exact, shown); };
    (void)swap::people_with_kit(Who::Lucia, 0); // its list is made now, on the thread that makes the Session, and not in a tick
    for (const swap::Person& p : swap::people()) for (const std::uint32_t h : swap::head_ids(p)) heads_[static_cast<int>(p.who)][h].push_back(&p);
}
Session::~Session() { end_disk(); if (loader_) loader_->release_all(); }

void Session::end_disk() { history_->end(); history_->done(0); }
void Session::news(std::string text) { say("news: " + text); ++status_.news; status_.news_text = std::move(text); }

// ---- starting -----------------------------------------------------------------------------------------------------------
std::string Session::why_not(Who who, bool undo) const
{
    if (stopping_) return "Ace is closing.";
    if (!hold_.empty()) return hold_;
    if (busy()) return "One moment. Ace is still busy with the last thing.";
    if (!live_.why_not(who).empty()) return live_.why_not(who);
    if (arrival_.on || loads_ != live_.loads()) return "Wait a moment. The game is still loading the outfits.";
    if (danger_.on && danger_.blocks && !(undo && danger_.can_undo && danger_.who == who)) return danger_.text;
    if (const Repair& r = repair_[static_cast<int>(who)]; r.want && (!(danger_.on && !danger_.blocks) || (r.keeper && r.keeper->out()))) return "Wait a moment. Ace is putting back what the load lost.";
    return {};
}
// ---- the log ------------------------------------------------------------------------------------------------------------
// Enough to understand a fault in the real game: what was asked, the places before and after, and every field that is another one now
namespace {
std::string hex8(std::uint32_t v) { return hash::hex(v).substr(2); }
std::string places_text(const State& s)
{
    std::string all;
    int free = 0;
    for (std::size_t i = 0; i < s.places.size(); ++i) {
        if (s.places[i]) all += " " + std::to_string(i) + "=" + hex8(s.places[i]);
        else free += !worn_place(static_cast<int>(i));
    }
    return "places" + (all.empty() ? " all empty" : all) + "; " + std::to_string(free) + " free";
}
std::string outfit_text(const State& s)
{
    const swap::Record* r = shown_outfit(s);
    std::string all = "outfit " + hex8(s.active) + ", last " + hex8(s.last);
    if (!r || !r->readable) return all + ": can't be read";
    all += ", shows " + hex8(r->slot) + " with " + std::to_string(r->kits.size()) + ":";
    for (const Kit k : r->kits) all += " " + hex8(k.id);
    return all;
}
} // namespace
void Session::log_end()
{
    if (!log_before_) return;
    const State was = *std::exchange(log_before_, std::nullopt);
    const auto wore = std::exchange(log_body_, std::nullopt);
    State is;
    if (!live_.calm() || action_loads_ != live_.loads()) return say("after: the outfits can't be read now");
    // The same full reading as before. look_at() leaves the hair list, the other character and the carried pieces empty: they would all look lost
    if (!under_->read_state(was.who, is)) {
        if (!live_.look_at(was.who, is)) return say("after: the outfits can't be read now");
        is.hair_rows = was.hair_rows; is.other_uses = was.other_uses; is.carried = was.carried;
        say("after: only places and outfits can be read now (" + live_.trouble() + ")");
    }
    const std::string what = states_match(was, is) && was.hair_rows == is.hair_rows && was.other_uses == is.other_uses && was.carried == is.carried ? "" : swap::what_differs(was, is);
    say("changed: " + (what.empty() ? "no place, outfit or list" : what));
    if (KitList wears; wore && live_.read_body(wears)) {
        std::string d;
        for (const Kit k : *wore) if (!holds(wears, k.id)) d += " -" + hex8(k.id);
        for (const Kit k : wears) if (!holds(*wore, k.id)) d += " +" + hex8(k.id);
        say("on the person:" + (d.empty() ? " the same as before" : d));
    } else say("on the person: can't be read now");
    say("after: " + places_text(is));
    say("after: " + outfit_text(is));
}

Reply Session::begin(std::vector<Op> ops)
{
    const Who who = ops.front().who;
    const std::string why = why_not(who, ops.front().kind == Op::Kind::Undo);
    if (!why.empty()) return refuse(why);
    work_begins(who);
    ops_ = std::move(ops);
    who_ = who;
    disk_since_ = -1;
    agreed_.clear(); notes_.clear();
    agreed_change_ = agreed_more_ = cancel_ = started_late_ = again_ = false;
    planned_again_ = 0;
    slipped_.clear();
    own_back_ = 0; came_back_.clear(); wrote_last_.reset();
    not_shown_.clear(); doubtful_.clear(); told_not_shown_ = 0;
    step_ = ticket_ = merge_ = 0;
    action_loads_ = live_.loads();
    stage_ = Stage::Prepare;
    log_before_.reset(), log_body_.reset();
    say("---- " + ops_.front().what + " on " + name_of(who) + " ----");
    for (const Op& op : ops_) {
        std::string t;
        for (const Pick& p : op.picks) t += " " + hex8(p.entry.kit) + " version " + hex8(p.entry.state) + " part " + std::to_string(static_cast<int>(p.entry.part)) + " slot " + hex8(p.entry.slot) + (p.custom ? " custom" : "") + (p.entry.anyway ? " anyway" : "") + ";";
        for (const std::uint32_t k : op.off) t += " off " + hex8(k);
        if (!op.person.empty()) t += " person " + op.person + (op.keep_skin ? ", own skin stays" : "") + (op.no_sunburn ? ", no sunburn" : "");
        if (op.parts >= 0) t += " parts " + std::to_string(op.parts);
        if (!t.empty()) say("asked:" + t);
    }
    return reply_ = {How::Working, "One moment...", {}};
}
Reply Session::put_on(Who who, const Pick& piece) { return put_on(who, std::vector<Pick>{piece}, piece.entry.part == hash::Part::Piece && !piece.entry.slot && !piece.custom); }
Reply Session::put_on(Who who, std::vector<Pick> pieces, bool bare)
{
    if (pieces.empty()) return refuse("There is nothing to put on.");
    for (Pick& p : pieces) ask_game(who, p); // a pick made on the page did not have the game to ask
    if (std::any_of(pieces.begin(), pieces.end(), [](const Pick& p) { return p.ok() && p.person; })) {
        if (pieces.size() > 1) return refuse("Put the head on by itself first.");
        return put_head(who, pieces[0]);
    }
    std::vector<hash::Entry> list;
    std::vector<std::uint32_t> ids;
    for (const Pick& p : pieces) {
        if (!p.ok() || p.ask_game) return refuse(p.problem.empty() ? "This can't go on." : p.problem);
        if (under_->pieces.off_limits(p.entry.kit)) return refuse(std::string(Pieces::kOffLimits)); // whoever made this pick
        list.push_back(p.entry);
        ids.push_back(p.entry.kit);
    }
    std::uint32_t which = 0;
    if (const auto e = hash::check_entries(table_, who, list, &which); e != hash::Error::None) {
        const bool together = e == hash::Error::BadRequest && pieces.size() > 1 && std::none_of(pieces.begin(), pieces.end(), [](const Pick& p) { return p.custom; });
        return refuse(together ? name(who, which) + " can't go on together with another piece you picked. Use one piece for each part of the body." : with_names(who, hash::sentence(table_, who, e, which)));
    }
    const bool eyes = ids.size() == 1 && table_.is_made(ids[0]) && swap::is_core(who, ids[0]); // only their color is new
    Op op{.kind = Op::Kind::PutOn, .who = who, .what = eyes ? "Eye color" : names(who, ids, 2), .picks = std::move(pieces), .bare = bare};
    std::vector<Op> ops;
    ops.push_back(std::move(op));
    return begin(std::move(ops));
}
// A head goes on as the face of somebody who has it, own hair, body and clothes stay. The own head brings the own face back
Reply Session::put_head(Who who, const Pick& head)
{
    if (head.person->who != who) return refuse(hash::sentence(table_, who, hash::Error::OtherBody));
    if (head.person->kind != swap::PersonKind::Own) return become(who, head.person->id, swap::kFace);
    std::vector<Op> ops;
    ops.push_back({.kind = Op::Kind::OwnLook, .who = who, .what = "Own face", .parts = swap::kFace});
    return begin(std::move(ops));
}
Reply Session::take_off(Who who, std::uint32_t kit) { return take_off(who, std::vector<std::uint32_t>{kit}); }
Reply Session::take_off(Who who, std::vector<std::uint32_t> kits)
{
    const int w = static_cast<int>(who);
    if (!kits.empty() && seen_ok_[w] && std::all_of(kits.begin(), kits.end(), [&](std::uint32_t k) { return only_worn(seen_[w], k) && is_worn(seen_[w], k); })) return remove(who, std::move(kits)); // the game's own by now
    std::vector<Op> ops;
    ops.push_back({.kind = Op::Kind::TakeOff, .who = who, .what = kits.empty() ? "Take all off" : "Take off " + names(who, kits, 2), .off = std::move(kits)});
    return begin(std::move(ops));
}
Reply Session::become(Who who, const std::string& id, int parts, bool keep_own_skin, bool no_sunburn)
{
    const swap::Person* p = swap::find_person(who, id);
    if (!p) return refuse(swap::find_person(who == Who::Lucia ? Who::Jason : Who::Lucia, id) ? std::string("This person only fits ") + name_of(who == Who::Lucia ? Who::Jason : Who::Lucia) + "." : "This person is not in Ace's list.");
    if (!offered(*p)) return refuse("Ace doesn't offer this person: one of the pieces may be a child's.");
    std::vector<Op> ops;
    ops.push_back({.kind = Op::Kind::Person, .who = who, .what = p->name, .person = id, .parts = parts, .keep_skin = keep_own_skin, .no_sunburn = no_sunburn});
    return begin(std::move(ops));
}
bool Session::offered(const swap::Person& person) const { return under_->pieces.offered(person); }
Reply Session::own_look(Who who)
{
    // Ace's pieces first, so that what they replaced comes back. swap/ alone would leave a hole where a jacket was
    std::vector<Op> ops;
    ops.push_back({.kind = Op::Kind::TakeOff, .who = who, .what = "Own look", .may_be_nothing = true});
    ops.push_back({.kind = Op::Kind::OwnLook, .who = who, .what = "Own look", .may_be_nothing = true});
    return begin(std::move(ops));
}
Reply Session::piercings_out(Who who)
{
    std::vector<Op> ops;
    ops.push_back({.kind = Op::Kind::Piercings, .who = who, .what = "Piercings out"});
    return begin(std::move(ops));
}
Reply Session::change(Who who, Planner planner, std::string what)
{
    if (!planner) return refuse("There is nothing to put on.");
    std::vector<Op> ops;
    ops.push_back({.kind = Op::Kind::Change, .who = who, .what = std::move(what), .planner = std::move(planner)});
    return begin(std::move(ops));
}
std::vector<std::uint32_t> Session::undo_needs(Who who)
{
    std::vector<std::uint32_t> out;
    State now;
    const Step* s = history_->step(here_[static_cast<int>(who)].step);
    if (!s || !why_not(who, true).empty() || !read(who, now)) return out; // not while the game is loading
    const auto wanted = [&](std::uint32_t k) { // not when only saved outfits had it that are gone since
        bool any = false;
        for (const auto& r : s->before.state.records) if (holds(r.kits, k)) { if (now.find(r.slot) || r.slot == s->before.state.active) return true; any = true; }
        return !any;
    };
    for (const std::uint32_t k : s->before.state.places) if (k && !holds_place(now, k) && wanted(k)) out.push_back(k);
    // Places are short: the head, eyes and hair of the look before come first. What Ace had made itself stays off then, or it would take the
    // last place, and nothing but its place holds it
    if (!under_->read_state(who, now)) return out; // with what holds a place in other ways
    for (const std::uint32_t k : reserved(now)) if (!holds(now.other_uses, k)) now.other_uses.push_back(k);
    // Eyes with another color are made too, but nobody goes without eyes: they come before the clothes, and are never left out
    const auto small = [&](std::uint32_t k) { return table_.is_made(k) && !swap::is_core(who, k); };
    std::stable_partition(out.begin(), out.end(), [&](std::uint32_t k) { return !small(k); });
    while (std::any_of(out.begin(), out.end(), small)) {
        State then = now;
        for (const std::uint32_t k : out) if (const int i = free_place(then); i >= 0 && table_.is_made(k)) then.places[static_cast<std::size_t>(i)] = k;
        const Prepared p = plan({.kind = Op::Kind::Undo, .who = who}, then);
        if (std::none_of(p.lost.begin(), p.lost.end(), [&](std::uint32_t k) { return swap::is_core(who, k); })) break;
        std::erase(out, *std::find_if(out.rbegin(), out.rend(), small));
    }
    return out;
}
Reply Session::undo(Who who, bool both)
{
    if (const std::string why = why_not(who, true); !why.empty()) return refuse(why);
    const Here& h = here_[static_cast<int>(who)];
    if (!history_->step(h.step)) return refuse(!h.note.empty() ? h.note : "There is nothing to undo.");
    if (!h.undo) return refuse("Ace can't tell which look was there before. Take pieces off, or put the own look back.");
    // A stored piece that can't show makes every look with it fail. Then Undo goes back in one go to before it was put on
    const Step* top = history_->step(h.step);
    const Step* deep = top;
    if (both) {
        const Step* first = history_->step(top->parent);
        if (!first || first->who != who || top->is != Step::Is::Done) return refuse("There is nothing to undo.");
        deep = first;
    }
    const Step* const asked = deep;
    if (danger_.on && danger_.who == who && seen_ok_[static_cast<int>(who)]) {
        const State& now = seen_[static_cast<int>(who)];
        for (std::size_t i = 0; i < now.places.size(); ++i) {
            const std::uint32_t k = now.places[i];
            if (!k || worn_place(static_cast<int>(i)) || !holds_place(top->after.state, k)) continue;
            Kit kit{k};
            for (const auto& rec : top->after.state.records) for (const Kit x : rec.kits) if (x.id == k) kit = x;
            if (under_->stored_piece(who, static_cast<int>(i), kit) != swap::Stored::WontShow) continue;
            const Step* s = deep;
            while (s && holds_place(s->before.state, k)) s = history_->step(s->parent);
            if (s) deep = s;
        }
    }
    const bool further = deep != top;
    if (further) {
        top_ = std::make_unique<Step>(*top);
        Step whole = *top; // written to disk by keep_step(), before anything is changed
        for (const Step* x = top; x != deep;) { x = history_->step(x->parent); whole.take_in(*x); }
        if (both) whole.what = asked->what;
        if (deep != asked) say("undo goes back to before step " + std::to_string(deep->id) + ": a piece from then can't show");
        history_->steps[whole.id] = std::move(whole);
    }
    std::vector<Op> ops;
    ops.push_back({.kind = Op::Kind::Undo, .who = who, .what = "Undo"});
    const Reply r = begin(std::move(ops));
    if (deep != asked && r.how == How::Working) notes_.push_back("What you put on after that is off too.");
    return r;
}

void Session::answer(bool go_on)
{
    if (stage_ != Stage::Ask) return;
    if (!go_on) return finish(How::Failed, "Nothing was changed.");
    for (const std::uint32_t k : prepared_->lost) if (!holds(agreed_, k)) agreed_.push_back(k);
    agreed_change_ = agreed_more_ = true;
    reply_ = {How::Working, "One moment...", {}};
    stage_ = Stage::Prepare; // the player may have thought for a while: read everything again
}
void Session::cancel()
{
    if (stage_ == Stage::Idle) return;
    cancel_ = true;
    if (stage_ == Stage::Ask) return answer(false);
    swap_.cancel(); hash_.cancel(); // no effect after the write has begun
}
void Session::show(bool open)
{
    if (open_ && !open) cancel();
    if (!open_ && open) read_at_ = -1'000'000;
    open_ = open;
}
void Session::hold_still(std::string why)
{
    if (hold_ == why) return;
    say(why.empty() ? "may change things again" : "changes nothing from now on: " + why);
    hold_ = std::move(why);
    if (!hold_.empty()) cancel();
}
void Session::stop() { stopping_ = true; cancel(); }
bool Session::quiet() const { return (!stopping_ || all_gone_) && stage_ == Stage::Idle && !swap_.busy() && !hash_.busy() && loader_->empty() && !live_.busy_below(); }

// The libraries speak of hashes. The player picked a name.
std::string Session::with_names(Who who, std::string text) const
{
    for (std::size_t at = 0; (at = text.find("0x", at)) != std::string::npos;) {
        std::uint32_t kit = 0;
        const char* from = text.data() + at + 2;
        const auto r = std::from_chars(from, text.data() + text.size(), kit, 16);
        if (r.ptr - from != 8) { at += 2; continue; }
        const std::string n = name(who, kit);
        text.replace(at, 10, n);
        at += n.size();
    }
    return text;
}

Reply Session::give_back(Who who, bool yes)
{
    const int w = static_cast<int>(who);
    if (!offer_[w]) return refuse("There is nothing to put back.");
    State s, other;
    if (yes) if (const std::string why = why_not(who, false); !why.empty()) return refuse(why);
    if (!live_.calm() || !live_.look_at(who, s)) return refuse("The outfits can't be read. Try again.");
    Offer o = *std::exchange(offer_[w], std::nullopt);
    status_.look[w].offer.clear();
    if (!yes) { // the next load of this save doesn't ask again
        // While something else is being put back, the look with that is the one to know again: these pieces are not in it
        if (live_.look_at(who == Who::Lucia ? Who::Jason : Who::Lucia, other)) remember(repair_[w].want ? *repair_[w].want : s, other, true);
        return {How::Done, "It stays off.", {}};
    }
    std::vector<std::uint32_t> placeless; // a place can have been emptied since the question. Without one nothing would hold the piece
    for (const std::uint32_t k : o.kits) if (!holds_place(s, k)) add(placeless, k);
    std::erase_if(o.kits, [&](std::uint32_t k) { return holds(placeless, k); });
    if (o.kits.empty()) return refuse(no_place_now(who, placeless));
    if (Repair& r = repair_[w]; r.want) { // the eyes are missing too, and Ace goes on trying: that must not end here
        for (const auto& rec : o.want.records) for (const Kit k : rec.kits) if (swap::Record* to = r.want->find(rec.slot); to && holds(o.kits, k.id) && holds_place(s, k.id) && !holds(to->kits, k.id)) to->kits.push_back(k);
        for (const std::uint32_t k : o.kits) { add(r.of, k); add(r.asked, k); add(r.back, k); }
        for (const std::uint32_t k : placeless) add(r.placeless, k);
        say("puts back on too what the player asked for: " + names(who, o.kits, 20));
        r.keeper.reset();
        r.logged = 0;
        r.next = now_;
        return {How::Done, "One moment...", {}};
    }
    for (const auto& r : o.want.records) for (const Kit k : r.kits) if (swap::Record* to = s.find(r.slot); to && holds(o.kits, k.id) && holds_place(s, k.id) && !holds(to->kits, k.id)) to->kits.push_back(k);
    say("puts back on what the player asked for: " + names(who, o.kits, 20));
    repair_[w] = {};
    repair_[w].want = std::move(s);
    repair_[w].of = repair_[w].asked = repair_[w].back = o.kits;
    repair_[w].placeless = std::move(placeless);
    return {How::Done, "One moment...", {}};
}
std::string Session::no_place_now(Who who, const std::vector<std::uint32_t>& kits) const
{
    const bool one = kits.size() == 1;
    return names(who, kits) + (one ? " has" : " have") + " lost " + (one ? "its" : "their") + " storage place since, so " + (one ? "it stays" : "they stay") + " off. Put " + (one ? "it" : "them") + " on again by hand.";
}
std::string Session::gone_now(Who who, const std::vector<std::uint32_t>& kits) const { return "Gone after the load, because it could not be saved: " + names(who, kits) + "."; }
std::vector<std::uint32_t> Session::wanted_back(Who who) const
{
    const int w = static_cast<int>(who);
    std::vector<std::uint32_t> l;
    if (offer_[w]) l = offer_[w]->kits;
    if (repair_[w].want) for (const std::uint32_t k : repair_[w].of) add(l, k);
    return l;
}
bool Session::by_hand(Who who, std::uint32_t kit) const
{
    const swap::Group g = swap::group_of(who, kit);
    if (g == swap::Group::Face || g == swap::Group::Hair || g == swap::Group::Body || swap::is_core(who, kit)) return false;
    return can_go(sort_of(who, kit));
}
bool Session::no_damage(Who who, std::uint32_t kit) const
{
    const Sort t = sort_of(who, kit);
    return !swap::is_core(who, kit) && t != Sort::Fixed && t != Sort::Hair && t != Sort::HairColour && t != Sort::Unknown;
}
bool Session::out_of_place() const { return std::any_of(std::begin(repair_), std::end(repair_), [](const Repair& r) { return r.keeper && r.keeper->out(); }); }

void Session::finish(How how, std::string text, std::vector<std::string> lines)
{
    loader_->stop();
    text = with_names(who_, std::move(text));
    for (auto& l : lines) l = with_names(who_, std::move(l));
    if (how == How::Failed && merge_ && action_loads_ == live_.loads()) { // the first of two steps is done
        if (const auto at = text.find("Nothing was changed."); at != std::string::npos) text.erase(at);
        if (const auto at = text.find("The old look is back."); at != std::string::npos) text.erase(at, std::string_view("The old look is back.").size()); // only that of this step
        const bool skin = !ops_.empty() && ops_.front().skin, code = !ops_.empty() && ops_.front().what == kLookCode;
        text = (code ? "Only a part of the NPC code is on. Undo takes it off again. " : skin ? "Only the face is on. The body keeps its skin. Undo takes the face off. " : "Only half of this is done: what Ace had put on is off. Undo brings it back. ") + text;
        while (text.ends_with(' ')) text.pop_back();
    }
    // Undo did not go back: the steps are again as they were
    if (const auto top = std::exchange(top_, nullptr); top && how == How::Failed) if (const Step* s = history_->step(top->id); s && s->is == Step::Is::Done) history_->keep(*top);
    log_end();
    say((how == How::Done ? "done: " : "failed: ") + text);
    for (const auto& l : lines) say("  " + l);
    reply_ = {how, std::move(text), std::move(lines)};
    stage_ = Stage::Idle;
    ops_.clear(); prepared_.reset();
    not_shown_.clear(); doubtful_.clear(); told_not_shown_ = 0; // the next action tries them again: somebody may bring them then
    step_ = ticket_ = merge_ = 0;
    read_at_ = -1'000'000;
}

// ---- before the job -------------------------------------------------------------------------------------------------------
bool Session::surely_lost(Who who, std::uint32_t kit) const { return hash::place_need(index_, table_, who, kit) == hash::Need::Yes || hash::save_label(index_, table_, who, kit, 1) == "Can't be saved"; }
static bool is_part(Who who, std::uint32_t kit, std::string_view word) // "head", "eyes" or "hair", of those a look can't be without
{
    const swap::Role r = swap::role_of(who, kit);
    return swap::is_core(who, kit) && (word == "head" ? r == swap::Role::Head : word == "eyes" ? r == swap::Role::Eyes : r != swap::Role::Head && r != swap::Role::Eyes);
}
constexpr std::size_t kLongQuestion = 280; // about four lines of the card. The names of what may go also stand in the list below it
void Session::ask(const std::vector<std::uint32_t>& lost, bool changed, const std::string& more)
{
    const Who who = ops_.front().who;
    std::vector<std::string> lines;
    const auto tell = [&](bool with_names) {
        std::string text = more;
        if (const std::string all = prepared_ ? names(who, prepared_->own_off) : ""; !with_names && prepared_ && prepared_->own_off.size() > 1)
            if (const auto at = text.find(all); at != std::string::npos) text.replace(at, all.size(), std::to_string(prepared_->own_off.size()) + " pieces");
        lines.clear();
        // first of all lines: the card shows about ten and then "and 10 more"
        if (prepared_ && prepared_->own_off.size() > 1) for (const std::uint32_t k : prepared_->own_off) lines.push_back(name(who, k) + ": comes off");
        if (!lost.empty()) {
            std::vector<std::uint32_t> sure, maybe; // the same rule as on the Wearing page: there the second ones are "Untested"
            for (const std::uint32_t k : lost) (surely_lost(who, k) ? sure : maybe).push_back(k);
            for (auto* l : {&sure, &maybe}) std::stable_partition(l->begin(), l->end(), [&](std::uint32_t k) { return swap::is_core(who, k); });
            for (const auto& [l, how] : {std::pair{&sure, "will"}, {&maybe, "may"}}) {
                if (l->empty()) continue;
                const bool one = l->size() == 1;
                // the head, eyes and hair always stand in the question itself: nobody may agree to that without having read it
                std::string core;
                for (const char* const word : {"head", "eyes", "hair"}) if (std::any_of(l->begin(), l->end(), [&](std::uint32_t k) { return is_part(who, k, word); })) core += (core.empty() ? "the " : " and the ") + std::string(word);
                if (!core.empty()) core = (std::all_of(l->begin(), l->end(), [&](std::uint32_t k) { return swap::is_core(who, k); }) ? ": " : ", among them ") + core;
                text += std::string(text.empty() ? "" : " ") + (one ? "One piece " : with_names && l->size() == lost.size() ? "Some pieces " : std::to_string(l->size()) + " pieces ") + how + " not stay" + (with_names ? (l->size() <= 4 ? "" : core.starts_with(",") ? core : std::string()) + ": " + names(who, *l) : core) + (one ? ". It " : ". They ") + how + " be gone after the next load.";
                for (const std::uint32_t k : *l) if (std::string n = name(who, k) + (prepared_ && holds(prepared_->kept_only, k) ? ", in a saved outfit" : "") + (sure.empty() || maybe.empty() ? "" : l == &sure ? ": will be gone" : ": may be gone"); std::find(lines.begin(), lines.end(), n) == lines.end()) lines.push_back(std::move(n));
            }
            const auto& places = seen_[static_cast<int>(who)].places;
            int free = 0;
            for (std::size_t i = 0; i < places.size(); ++i) free += !places[i] && !worn_place(static_cast<int>(i));
            // not when this very action gives places back: then that is not why
            if (!free && seen_ok_[static_cast<int>(who)] && !(prepared_ && prepared_->free_after)) text += " No storage place is free: your outfits or another tool use them.";
        }
        // no question of its own: nothing is lost, and the sentence at the end says it too
        for (const std::uint32_t k : prepared_ ? prepared_->again : std::vector<std::uint32_t>{}) if (!holds(lost, k)) lines.push_back(name(who, k) + ": " + kAgainShort);
        if (changed) {
            static const std::vector<std::uint32_t> none;
            const auto &off = prepared_ ? prepared_->off_too : none, &back = prepared_ ? prepared_->back_too : none;
            const auto some = [&](const std::vector<std::uint32_t>& l) { return with_names || l.size() == 1 ? names(who, l) : std::to_string(l.size()) + " pieces"; };
            text += std::string(text.empty() ? "" : " ") + "The look was changed since. Undo takes that back too";
            if (!off.empty()) text += ": " + some(off) + (off.size() == 1 ? " comes off" : " come off");
            if (!back.empty()) text += std::string(off.empty() ? ": " : ", ") + some(back) + (back.size() == 1 ? " comes back" : " come back");
            text += ".";
            for (const auto& [l, how] : {std::pair{&off, ": comes off"}, {&back, ": comes back"}}) if (off.size() + back.size() > 1) for (const std::uint32_t k : *l) lines.push_back(name(who, k) + how);
        }
        return text + " Go on?";
    };
    std::string text = tell(true);
    if (text.size() > kLongQuestion) text = tell(false); // the card has room for so much. The list below the question has every name
    say("asks: " + text);
    reply_ = {How::Asking, std::move(text), std::move(lines)};
    stage_ = Stage::Ask;
}

bool Session::no_eyes(const State& s) // the outfits have some, the person on screen has none
{
    KitList body;
    if (live_.played() != s.who || !live_.read_body(body) || body.empty()) return false;
    return no_eyes(s, body);
}
bool Session::no_eyes(const State& s, const KitList& body) const
{
    const swap::Record* look = s.find(swap::kBaseLook);
    const auto eyes = [&](Kit k) { return swap::role_of(s.who, k.id) == swap::Role::Eyes; };
    return look && std::any_of(look->kits.begin(), look->kits.end(), eyes) && std::none_of(body.begin(), body.end(), eyes);
}

void Session::prepare(std::int64_t now)
{
    Op& op = ops_.front();
    State s;
    const Here& here = here_[static_cast<int>(op.who)];
    auto& empty = under_->never_made[static_cast<int>(op.who)];
    empty.clear();
    if (here.has_base) for (const auto& r : here.base.records) if (!r.readable || r.kits.empty()) empty.push_back(r.slot);
    auto& keep = under_->reserved[static_cast<int>(op.who)];
    keep.clear();
    if (!under_->read_state(op.who, s)) { say("not read: " + live_.trouble()); return finish(How::Failed, "The outfits can't be read. Nothing was changed. Try again."); }
    keep = reserved(s);
    if (wrote_last_ && own_back_ < 2) (void)only_own_back(*wrote_last_, s, &came_back_);
    for (const std::uint32_t k : keep) if (!holds(s.other_uses, k)) s.other_uses.push_back(k);
    if (op.kind == Op::Kind::PutOn && !op.looked) {
        // Pieces without a slot never push each other out (a dress over a dress): take the old one off first
        op.looked = true;
        const auto kind = [&](std::uint32_t kit) { const auto row = index_ && index_->ready() ? index_->find(kit) : -1; return row < 0 ? items::Item{} : index_->at(static_cast<std::uint32_t>(row)); };
        std::vector<std::uint32_t> off;
        for (const Pick& p : op.picks) if (p.entry.part == hash::Part::Piece && !p.entry.slot && !p.custom) if (const items::Item a = kind(p.entry.kit); a.id)
            for (const Mine& m : mine_on(here_[static_cast<int>(op.who)], s)) if (m.r.part == hash::Part::Piece && !m.r.slot && !m.custom && m.r.kit != p.entry.kit)
                if (const items::Item b = kind(m.r.kit); b.id && b.kind == a.kind && b.slot == a.slot) off.push_back(m.r.kit);
        // piercings from the shop sit side by side. Only the same one in another metal gives way: "Nose Ring - Gold", "Nose Ring - Silver"
        const auto spot = [&](std::uint32_t kit) { const std::string_view n = kind(kit).name; return n.substr(0, n.find(" - ")); };
        for (const Pick& p : op.picks) if (hash::is_layer(p.entry.part) && !p.entry.slot)
            for (const Mine& m : mine_on(here_[static_cast<int>(op.who)], s)) if (hash::is_layer(m.r.part) && !m.r.slot && m.r.kit != p.entry.kit && !spot(m.r.kit).empty() && spot(m.r.kit) == spot(p.entry.kit)) off.push_back(m.r.kit);
        if (!off.empty()) {
            Op first{.kind = Op::Kind::TakeOff, .who = op.who, .what = op.what, .off = std::move(off), .may_be_nothing = true};
            ops_.insert(ops_.begin(), std::move(first));
            return; // next tick
        }
    }
    if (op.skin) {
        const SkinMatch m = skin_match(s);
        if (m.is != SkinMatch::Is::Ready) return finish(How::Failed, m.says + " Nothing was changed.");
        op.picks = skin_picks(op.who, m);
        for (const Pick& k : op.picks) if (!k.ok() || k.ask_game) return finish(How::Failed, (k.problem.empty() ? "This can't go on." : k.problem) + " Nothing was changed.");
        if (!m.says.empty() && std::find(notes_.begin(), notes_.end(), m.says) == notes_.end()) notes_.push_back(m.says);
    }
    prepared_ = std::make_unique<Prepared>(plan(op, s));
    Prepared& p = *prepared_;
    // The piece Ace had put over it came off for this, and the one that was picked is what the player had on under it
    if (p.can == Prepared::Can::Nothing && op.kind == Op::Kind::PutOn && !op.skin && merge_ && action_loads_ == live_.loads() && !no_eyes(s)) {
        const Op done = std::move(ops_.front());
        ops_.erase(ops_.begin());
        return say_done(done, s, {});
    }
    if (p.can == Prepared::Can::Nothing && op.code && (ops_.size() > 1 || merge_) && !no_eyes(s)) {
        const Op done = std::move(ops_.front());
        ops_.erase(ops_.begin());
        if (ops_.empty()) say_done(done, s, {});
        return;
    }
    if (p.can == Prepared::Can::Nothing && op.may_be_nothing) {
        if (ops_.size() > 1) { ops_.erase(ops_.begin()); return; }
        if (merge_) return finish(How::Done, std::string(name_of(op.who)) + "'s own look is back. Save the game to keep it.", std::move(notes_));
    }
    const auto still_on = [&](const Step& x) { // read from the person: the lists alone could have been read wrongly
        KitList body;
        return !live_.read_body(body) || std::any_of(x.after.body.begin(), x.after.body.end(), [&](Kit k) { return !holds(x.before.body, k.id) && holds(body, k.id); });
    };
    if (const Step* x = history_->step(here.step); p.undone && x && !still_on(*x)) { // the player took it off in the game. Undo has to get past it, or the steps before it are out of reach
        const std::string was = x->what;
        const std::vector<std::uint32_t> freed = only_freed(*x);
        to_step_before(op.who, here.step);
        const Step* next = history_->step(here_[static_cast<int>(op.who)].step);
        std::vector<std::uint32_t> missing;
        for (const std::uint32_t k : freed) if (!holds_place(s, k)) missing.push_back(k);
        if (!missing.empty()) return finish(How::Done, (holds(op.leave, missing[0]) ? "Ace couldn't load " : "No storage place is free for ") + names(op.who, missing) + ", so Undo left " + (missing.size() == 1 ? "it" : "them") + " out. " + (next ? "The step before that is next: " + next->what + "." : "There is nothing more to undo."));
        return finish(How::Done, "The look from before " + was + " is on already. " + (next ? "Press Undo again to take back the step before that: " + next->what + "." : "There is nothing more to undo."));
    }
    if (p.can == Prepared::Can::Nothing && no_eyes(s)) return finish(How::Failed, std::string("This look is already on, but the eyes are not on screen. ") + kStartAgain);
    if (p.can != Prepared::Can::Ready) return finish(How::Failed, not_shown_.empty() ? p.problem : "The game doesn't show " + names(op.who, not_shown_) + " right now. Nothing was changed.");
    const bool more = std::any_of(p.lost.begin(), p.lost.end(), [&](std::uint32_t k) { return !holds(agreed_, k); });
    const bool question = !p.question.empty() && !agreed_more_;
    if (more || question || (p.changed && !agreed_change_)) return ask(p.lost, p.changed, question ? p.question : std::string());
    KitList want = p.load;
    if (p.body) for (const Kit k : *p.body) if (std::find(want.begin(), want.end(), k) == want.end()) want.push_back(k);
    std::vector<std::uint32_t> losing = p.losing;
    for (const Kit k : p.wish) { losing.push_back(k.id); if (!holds(want, k.id)) want.push_back(k); }
    loader_->start(op.who, want, s, losing, now);
    const swap::Person* person = op.kind == Op::Kind::Person ? swap::find_person(op.who, op.person) : nullptr;
    if (person && swap::is_guest(*person)) { // a look out of a code: whose head it is. Nobody else is ever made for it
        const auto heads = swap::head_ids(*person);
        const auto h = heads.empty() ? heads_[static_cast<int>(op.who)].end() : heads_[static_cast<int>(op.who)].find(heads[0]);
        person = h == heads_[static_cast<int>(op.who)].end() ? nullptr : h->second.front();
    }
    for (const Pick& k : op.picks) if (const auto h = heads_[static_cast<int>(op.who)].find(k.entry.kit); h != heads_[static_cast<int>(op.who)].end()) person = h->second.front();
    live_.hidden_only(person ? person : &nobody()); // hidden people are only made for a face
    reply_ = {How::Working, "Loading...", {}};
    stage_ = Stage::Load;
}

void Session::launch(std::int64_t now)
{
    const Op& op = ops_.front();
    const Loader::Is is = loader_->tick(now);
    if (is == Loader::Is::Busy) return;
    if (is == Loader::Is::Failed) {
        std::vector<std::uint32_t> gone;
        for (const Kit k : loader_->missing) gone.push_back(k.id);
        const bool only_body = prepared_->body && std::none_of(gone.begin(), gone.end(), [&](std::uint32_t k) { return holds(prepared_->load, k); });
        const bool face = std::any_of(gone.begin(), gone.end(), [&](std::uint32_t k) { return swap::role_of(op.who, k) == swap::Role::Head; });
        if (!only_body && op.kind == Op::Kind::Person && face) return finish(How::Failed, "Couldn't load the face of " + op.what + ". No outfit Ace asked the game for brought it. Nothing was changed. You can try again.");
        if (op.kind == Op::Kind::Undo && prepared_->has_before && !gone.empty()) { // only a storage place had it, no outfit: Undo goes on without it
            auto& leave = ops_.front().leave;
            const std::size_t known = leave.size();
            for (const std::uint32_t k : gone) if (holds(prepared_->back_too, k) && !swap::is_core(op.who, k)) add(leave, k); // somebody else took it off: it stays off then
            for (const std::uint32_t k : gone) if (!in_outfits(prepared_->before, k) && holds_place(prepared_->before, k) && !holds(prepared_->request.carry, k) && !holds(prepared_->wish, k) && !holds(leave, k)) leave.push_back(k);
            if (leave.size() > known) {
                const int step = here_[static_cast<int>(op.who)].step;
                if (const Step* x = history_->step(step); x && undo_tried_ != step && !only_freed(*x).empty()) { // it can work a moment later
                    undo_tried_ = step;
                    return finish(How::Failed, "Couldn't load " + names(op.who, gone) + ". Nothing was changed. Try Undo again. If it still can't be loaded, Undo goes on without it.");
                }
                stage_ = Stage::Prepare;
                return;
            }
        }
        std::erase_if(gone, [&](std::uint32_t k) { return holds(prepared_->wish, k) && !holds(prepared_->load, k); }); // an old hat: it goes on without, and says so
        if (!only_body && !gone.empty()) return finish(How::Failed, "Couldn't load " + names(op.who, gone) + ". Nothing was changed.");
        if (!gone.empty()) prepared_->body.reset(); // it was only on screen, never in an outfit
    }
    if (op.kind != Op::Kind::Undo) { // what Ace made itself is nowhere but in its storage place: nobody else brings it, so it can't be held
        std::vector<std::uint32_t> stuck;
        for (const std::uint32_t k : prepared_->losing) if (holds(loader_->not_held, k)) add(stuck, k);
        const bool eyes = !stuck.empty() && std::all_of(stuck.begin(), stuck.end(), [&](std::uint32_t k) { return table_.is_made(k) && swap::role_of(op.who, k) == swap::Role::Eyes; });
        if (eyes) return finish(How::Failed, "There is too little room for this while another eye color is on. Set Eye color to Normal first (Body, Colors), then try again. Nothing was changed.");
        if (!stuck.empty()) return finish(How::Failed, "There is too little room for this: " + names(op.who, stuck, 2) + " can't give up " + (stuck.size() == 1 ? "its storage place" : "their storage places") + " safely. Take " + (stuck.size() == 1 ? "it" : "them") + " off first, then try again. Nothing was changed.");
    }
    // the same for Undo: a piece of a saved outfit gives its place away only when it is held until all is written
    if (Op& undo = ops_.front(); undo.kind == Op::Kind::Undo && !undo.keep_all && std::any_of(prepared_->losing.begin(), prepared_->losing.end(), [&](std::uint32_t k) { return holds(prepared_->request.gives_way, k) && holds(loader_->not_held, k); })) {
        undo.keep_all = true;
        stage_ = Stage::Prepare;
        return;
    }
    // Clothes out of a code that cover, are there right now, and nobody brings them: the game may drop them any moment. Underwear goes on with them
    // from the start. A piece picked alone has its own look at the person (hash::Job), and leaves no underwear nobody asked for
    if (op.kind == Op::Kind::Change) {
        const std::size_t known = doubtful_.size();
        for (const Kit k : prepared_->load) if (holds(loader_->not_held, k.id) && covers(k.id)) add(doubtful_, k.id);
        if (doubtful_.size() > known) { stage_ = Stage::Prepare; return; }
    }
    // Read and plan again in the tick that starts the job: loading can take a while, and the player goes on playing
    State s;
    if (!under_->read_state(op.who, s)) { say("not read: " + live_.trouble()); return finish(How::Failed, "The outfits can't be read. Nothing was changed. Try again."); }
    Prepared fresh = plan(op, s);
    if (fresh.can != Prepared::Can::Ready) return finish(How::Failed, fresh.problem);
    if (!prepared_->body) fresh.body.reset();
    if (fresh.body) std::erase_if(*fresh.body, [&](Kit k) { return holds(fresh.wish, k.id) && !under_->loaded(k); });
    if (std::any_of(fresh.load.begin(), fresh.load.end(), [&](Kit k) { return !under_->loaded(k); }) || std::any_of(fresh.losing.begin(), fresh.losing.end(), [&](std::uint32_t k) { return !holds(prepared_->losing, k); }) || std::any_of(fresh.lost.begin(), fresh.lost.end(), [&](std::uint32_t k) { return !holds(agreed_, k); }) || (fresh.changed && !agreed_change_) || (!fresh.question.empty() && !agreed_more_)) {
        if (std::exchange(started_late_, true)) return finish(How::Failed, "Something changed in the meantime. Nothing was changed by Ace. Try again.");
        stage_ = Stage::Prepare;
        return;
    }
    if (!log_before_) {
        log_before_ = s;
        if (KitList on; live_.read_body(on)) log_body_ = std::move(on);
        say("before: " + places_text(s));
        say("before: " + outfit_text(s));
    }
    *prepared_ = std::move(fresh);
    Prepared& p = *prepared_;
    p.request.before = p.has_before ? &p.before : nullptr;
    p.request.after = p.has_after ? &p.after : nullptr;
    p.order.original = &p.base;
    by_hash_ = p.by_hash;
    phase_ = Phase::Check;
    logged_ = 0;
    step_ = ticket_ = 0;
    stop_job_ = no_disk_ = false;
    if (by_hash_) hash_.start(op.who, p.order, now);
    else swap_.start(op.who, p.request, now, p.body ? &*p.body : nullptr);
    stage_ = Stage::Job;
}

// ---- the job --------------------------------------------------------------------------------------------------------------
// Everything Undo needs goes on disk before the first write. The job stands still until it is there.
bool Session::keep_step()
{
    const Op& op = ops_.front();
    const Prepared& p = *prepared_;
    Here& here = here_[static_cast<int>(op.who)];
    if (op.kind == Op::Kind::Undo) {
        const Step* s = history_->step(here.step);
        if (!s) return false;
        Step copy = *s;
        copy.is = Step::Is::Undoing;
        step_ = copy.id;
        ticket_ = history_->keep(std::move(copy));
        return true;
    }
    Step s;
    const Step* first = history_->step(merge_); // the second half of one action: Undo takes both back
    s.id = step_ ? step_ : history_->next();
    s.who = op.who;
    s.parent = here.undo ? here.step : 0; // else nobody knows what was there before that one: Undo ends here
    s.what = op.what;
    s.before = live::LookCopy{by_hash_ ? hash_.before() : swap_.before(), by_hash_ ? hash_.body_before() : swap_.body_before()};
    s.mine_before = p.mine;
    s.looked = true;
    for (const auto* some : {&had_place_[static_cast<int>(op.who)], &lent_[static_cast<int>(op.who)]})
        for (const std::uint32_t k : *some) if (in_outfits(s.before.state, k) && !holds_place(s.before.state, k)) add(s.doubt, k);
    for (const std::uint32_t k : needs_none_[static_cast<int>(op.who)]) if (!holds(s.doubt, k) && in_outfits(s.before.state, k) && !holds_place(s.before.state, k)) add(s.safe, k);
    s.after = {by_hash_ ? hash_.after() : swap_.after(), by_hash_ ? hash_.plan().lists.carry : swap_.plan().carry}; // of the person only what this step puts on without writing it anywhere: hats, glasses, headphones
    const State& after = s.after.state;
    const auto version = [&](std::uint32_t kit) { for (const auto& r : after.records) for (const Kit k : r.kits) if (k.id == kit) return k.state; return 0u; };
    if (op.kind == Op::Kind::Change || op.kind == Op::Kind::Remove) s.mine = p.planned;
    else {
        std::vector<Mine> all = p.mine;
        for (const Pick& k : op.picks) {
            std::erase_if(all, [&](const Mine& m) { return m.r.kit == k.entry.kit; });
            all.push_back({{k.entry.kit, k.entry.part, hash::has_slot(k.entry.part) ? k.entry.slot : 0, op.bare && k.entry.part == hash::Part::Piece}, 0, k.entry.anyway, k.custom});
        }
        if (op.kind == Op::Kind::TakeOff) std::erase_if(all, [&](const Mine& m) { return op.off.empty() || holds(op.off, m.r.kit); });
        s.mine = std::move(all);
    }
    std::erase_if(s.mine, [&](const Mine& m) { return !version(m.r.kit); });
    for (Mine& m : s.mine) m.version = version(m.r.kit);
    // Own shoes, other shoes, the own ones again: exactly what is there without Ace is the player's own, not Ace's
    std::erase_if(s.mine, [&](const Mine& m) {
        const auto in = [&](const State& x, std::uint32_t slot) { const swap::Record* r = slot == swap::kWornRecord ? shown_outfit(x) : x.find(slot); if (r) for (const Kit k : r->kits) if (k.id == m.r.kit) return k.state; return 0u; };
        bool any = false;
        for (const std::uint32_t slot : look_and_worn(after)) { const std::uint32_t v = in(after, slot); if (v != in(p.base, slot)) return false; any = any || v; }
        return any;
    });
    s.base = without(after, s.mine, &p.base);
    s.other = print_of(live_.look_at(op.who == Who::Lucia ? Who::Jason : Who::Lucia, seen_[op.who == Who::Lucia ? 1 : 0]) ? seen_[op.who == Who::Lucia ? 1 : 0] : State{});
    if (first) s.take_in(*first);
    step_ = s.id;
    ticket_ = history_->keep(std::move(s));
    return true;
}

void Session::step_job(std::int64_t now)
{
    if (ticket_ && phase_ == Phase::Dress && !stop_job_) {
        // The files are written on their own thread. So its time counts too, and not only that of the game
        const auto clock = std::chrono::steady_clock::now();
        if (disk_since_ < 0) { disk_since_ = now; disk_clock_ = clock; }
        const bool late = now - disk_since_ > kDisk && clock - disk_clock_ > std::chrono::milliseconds(kDisk);
        const int on_disk = late ? -1 : history_->done(ticket_);
        if (!on_disk && !cancel_) return;
        disk_since_ = -1;
        ticket_ = 0;
        if (!on_disk) stop_job_ = true; // stopped by the player while waiting: the job hears it below
        if (on_disk < 0) { say("the step could not be written"); no_disk_ = stop_job_ = true; swap_.cancel(); hash_.cancel(); }
    }
    const Phase before = by_hash_ ? hash_.phase() : swap_.phase();
    if (!live_.calm() && waits(before)) return; // nothing while the game loads
    if (cancel_ && before < Phase::Write) { swap_.cancel(); hash_.cancel(); }
    if (by_hash_) hash_.tick(now); else swap_.tick(now);
    const auto& log = by_hash_ ? hash_.log() : swap_.log();
    for (; logged_ < log.size(); ++logged_) say("job: " + log[logged_]);
    const Phase p = by_hash_ ? hash_.phase() : swap_.phase();
    if (p == phase_) return;
    phase_ = p;
    if (p == Phase::Dress && !keep_step()) { no_disk_ = true; swap_.cancel(); hash_.cancel(); }
    if (p == Phase::Ask) {
        std::vector<std::uint32_t> lost;
        for (const auto& k : by_hash_ ? hash_.plan().lists.will_not_stay : swap_.plan().will_not_stay) lost.push_back(k.kit);
        // The plan has asked for these. Another one: the game took a place in the meantime. Then the whole plan is made again, or
        // nobody would look if the person is bare when that piece is gone
        const auto stays_anyway = [&](std::uint32_t k) { return !ops_.empty() && ops_.front().kind == Op::Kind::Undo && needs_no_place(ops_.front().who, k); }; // left out of the question in plan() too
        const bool agreed = std::all_of(lost.begin(), lost.end(), [&](std::uint32_t k) { return holds(prepared_->lost, k) || stays_anyway(k); });
        again_ = !agreed;
        swap_.answer(agreed); hash_.answer(agreed);
        return;
    }
    if (p == Phase::Dress) reply_.text = "Trying it on...";
    if (p == Phase::PutBack) reply_.text = "Putting the old look back...";
    if (p == Phase::WaitSave) return job_written();
    if (p >= Phase::Done) job_stopped(p == Phase::Broken);
}

void Session::to_step_before(Who who, int step)
{
    const Step* s = history_->step(step);
    if (!s) return;
    Here h;
    h.step = history_->step(s->parent) ? s->parent : 0;
    h.mine = s->mine_before;
    if (const Step* old = history_->step(h.step)) { h.base = old->base; h.has_base = true; }
    here_[static_cast<int>(who)] = std::move(h);
}
void Session::job_written()
{
    const Op& op = ops_.front();
    const int w = static_cast<int>(op.who);
    const bool same_save = action_loads_ == live_.loads();
    if (op.kind == Op::Kind::Undo) {
        if (same_save) to_step_before(op.who, step_);
        history_->set(step_, Step::Is::Done);
        // every list was read back. But what the load lost and Ace still tries to put back is no part of that
        if (danger_.on && (danger_.can_undo || !danger_.blocks) && danger_.who == op.who && !(same_save && !danger_.blocks && repair_[w].want)) good_save();
    } else if (same_save) {
        keep_step(); // the last word: the game can have left a place empty or kept a barber row
        history_->set(step_, Step::Is::Done);
        ticket_ = 0;
        const Step& s = *history_->step(step_);
        Here h;
        h.step = s.id; h.mine = s.mine; h.base = s.base; h.has_base = true;
        here_[w] = std::move(h);
        if (merge_ && merge_ != step_) history_->drop(merge_);
        merge_ = step_;
    }
    keep_offer(op, by_hash_ ? hash_.before() : swap_.before(), by_hash_ ? hash_.after() : swap_.after());
    held_for_undo_ = op.kind == Op::Kind::Remove && same_save ? prepared_->removed : std::vector<std::uint32_t>{};
    if (op.kind != Op::Kind::Undo && same_save) for (const Kit k : prepared_->wish) held_for_undo_.push_back(k.id);
    if (same_save) {
        save_ = {true, live_.saving(), op.who, by_hash_ ? hash_.after() : swap_.after(), live_.save_count(), -1};
        const State& was = by_hash_ ? hash_.before() : swap_.before();
        saw_places(was); saw_places(save_.want);
        saw_on(was);
        // Undo can bring back what had lost its place already when the step was made, also before the last start. The step knows it.
        // One from an older version of Ace doesn't: then what this start has not shown yet is in doubt
        if (const Step* s = op.kind == Op::Kind::Undo ? history_->step(step_) : nullptr)
            for (const auto& r : save_.want.records) for (const Kit k : r.kits) if (!holds_place(save_.want, k.id) && (s->looked ? holds(s->doubt, k.id) : !on_since_[w].contains(k.id))) had_place_[w].insert(k.id);
        status_.unsaved = true;
        if (repair_[w].want && !repair_goes_on(op)) {
            repair_[w] = {};
            if (danger_.on && !danger_.blocks && !danger_.unknown && danger_.who == op.who && !eyes_gone(save_.want)) { say("the new look has all of it"); danger_ = {}; }
        }
    }
    if (op.skin) std::erase_if(notes_, [](const std::string& x) { return x.starts_with("Only the head changes.") || x.starts_with("Don't pick up hats"); }); // of the face before: the skin has changed too, and the other is said again below
    // A code lists the hats that have to be put on again after a load, and the job names each one too: once is enough. When the game
    // has not taken one, the job knows better than the list
    const auto& told = by_hash_ ? hash_.warnings() : swap_.warnings();
    const auto in_list = std::find_if(prepared_->lines.begin(), prepared_->lines.end(), [](const std::string& x) { return x.find(" on again in the items menu: ") != std::string::npos; });
    const bool not_taken = std::any_of(told.begin(), told.end(), [](const std::string& x) { return x.find(" is not in the items menu.") != std::string::npos; });
    const std::string list = in_list == prepared_->lines.end() || not_taken ? std::string() : *in_list;
    const auto twice = [&](const std::string& x) { constexpr std::string_view from = "After loading, put ", to = " on again in the items menu."; return !list.empty() && x.starts_with(from) && x.ends_with(to) && list.find(with_names(op.who, x.substr(from.size(), x.size() - from.size() - to.size()))) != std::string::npos; };
    for (const auto& x : told) if (const std::string line = x.substr(0, x.find(" \"Put it back anyway\"")); !twice(line) && !line.starts_with("You changed the look since") && !line.starts_with("The game has used a place since") /* the question and the answer name the pieces */ && std::find(notes_.begin(), notes_.end(), line) == notes_.end()) notes_.push_back(line);
    for (const auto& x : prepared_->lines) if (!(not_taken && in_list != prepared_->lines.end() && x == *in_list) && std::find(notes_.begin(), notes_.end(), x) == notes_.end()) notes_.push_back(x);
    if (op.kind == Op::Kind::PutOn && !by_hash_) { // swap::Job looks at the face and hair on screen only
        KitList body;
        if (live_.read_body(body)) for (const Pick& k : op.picks) if (!holds(body, k.entry.kit)) { notes_.push_back("It doesn't show on the character yet. Change clothes once to see it."); break; }
    }
}

// The question "Put them back on?" stays open after another action, as long as the pieces still go with the look. Without it nothing would
// hold a made piece in its place, and a save now would be one the player has never been asked about
void Session::keep_offer(const Op& op, const State& was, const State& is)
{
    auto& o = offer_[static_cast<int>(op.who)];
    if (!o) return;
    const Step* s = op.kind == Op::Kind::Undo ? history_->step(step_) : nullptr;
    const bool all_off = op.kind == Op::Kind::OwnLook || ((op.kind == Op::Kind::TakeOff || op.kind == Op::Kind::Remove) && op.off.empty());
    std::vector<std::uint32_t> fresh; // clothes that came on with it
    for (const auto& r : is.records) for (const Kit k : r.kits) if (by_hand(op.who, k.id) && !in_outfits(was, k.id)) add(fresh, k.id);
    const auto kind = [&](std::uint32_t kit) { const auto row = index_ && index_->ready() ? index_->find(kit) : -1; return row < 0 ? items::Item{} : index_->at(static_cast<std::uint32_t>(row)); };
    std::vector<hash::Entry> picked;
    if (op.kind == Op::Kind::PutOn) for (const Pick& p : op.picks) picked.push_back(p.entry);
    std::erase_if(o->kits, [&](std::uint32_t k) {
        if (all_off || in_outfits(is, k) || !holds_place(is, k) || holds(op.off, k)) return true;
        if (op.kind == Op::Kind::Undo) return !s || (in_outfits(s->after.state, k) && !in_outfits(s->before.state, k)); // what this step had put on
        if (op.kind != Op::Kind::PutOn) return !fresh.empty();
        KitList left; // the new piece goes where this one was
        if (!hash::worn(table_, op.who, {Kit{k}}, picked, {}, op.bare, left) || !holds(left, k)) return true;
        const items::Item is_a = kind(k);
        return is_a.id && std::any_of(fresh.begin(), fresh.end(), [&](std::uint32_t f) { const items::Item b = kind(f); return b.id && b.kind == is_a.kind && b.slot == is_a.slot; });
    });
    if (o->kits.empty()) o.reset();
}

// Seen in the real game: right after a repair, while Undo tried the old look on, the game took the make-up out of the base
// look. It was still on her, in its place and in the other copy of the look. Nobody has chosen that, and nothing is lost by it
bool Session::only_slipped(const State& was, const State& is)
{
    slipped_.clear();
    if (was.who != is.who || was.active != is.active || was.records.size() != is.records.size()) return false;
    for (std::size_t i = 0; i < was.places.size(); ++i) if (!worn_place(static_cast<int>(i)) && was.places[i] != is.places[i]) return false;
    const auto looks = swap::look_records(was);
    KitList body;
    if (live_.played() == was.who) (void)live_.read_body(body);
    std::vector<Slip> l;
    for (const auto& r : was.records) {
        const swap::Record* n = is.find(r.slot);
        if (!n || n->readable != r.readable) return false;
        if (print_of(n->kits) == print_of(r.kits)) continue;
        if (std::find(looks.begin(), looks.end(), r.slot) == looks.end()) return false;
        for (const Kit k : n->kits) if (!holds(r.kits, k.id)) return false;
        for (const Kit k : r.kits) if (!holds(n->kits, k.id)) {
            const bool safe = holds_place(is, k.id) || hash::place_need(index_, table_, was.who, k.id) == hash::Need::No;
            if (!safe || !no_damage(was.who, k.id) || (!in_outfits(is, k.id) && !holds(body, k.id))) return false;
            l.push_back({r.slot, k.id});
        }
    }
    slipped_ = std::move(l);
    return !slipped_.empty();
}

// Seen in the real game: somebody else's look was on, and while the next piece went on, the game put Lucia's own brows and lashes back into
// the base look. It does that to every look without them. Ace stopped, and the same click once more worked: so it does that by itself, once
bool Session::only_own_back(const State& was, const State& is, std::vector<std::uint32_t>* which) const
{
    if (was.who != is.who || was.active != is.active || was.records.size() != is.records.size()) return false;
    for (std::size_t i = 0; i < was.places.size(); ++i) if (!worn_place(static_cast<int>(i)) && was.places[i] != is.places[i]) return false;
    const auto looks = swap::look_records(was);
    bool any = false;
    for (const auto& r : was.records) {
        const swap::Record* n = is.find(r.slot);
        if (!n || n->readable != r.readable) return false;
        if (print_of(n->kits) == print_of(r.kits)) continue;
        if (std::find(looks.begin(), looks.end(), r.slot) == looks.end()) return false;
        for (const Kit k : r.kits) if (!holds(n->kits, k.id)) return false;
        for (const Kit k : n->kits) if (!holds(r.kits, k.id)) {
            const swap::Role role = swap::role_of(was.who, k.id);
            if (!(was.who == Who::Jason && k.id == kHisLashes) && (!swap::is_own(was.who, k.id) || (role != swap::Role::Brows && role != swap::Role::Lashes))) return false;
            any = true;
            if (which) add(*which, k.id);
        }
    }
    return any;
}
bool Session::without_came_back(State& want) const
{
    bool any = false;
    const auto role = [&](std::uint32_t k) { return want.who == Who::Jason && k == kHisLashes ? swap::Role::Lashes : swap::role_of(want.who, k); };
    for (const std::uint32_t slot : swap::look_records(want)) if (swap::Record* r = want.find(slot)) for (const std::uint32_t k : came_back_)
        if (holds(r->kits, k) && std::any_of(r->kits.begin(), r->kits.end(), [&](Kit x) { return !holds(came_back_, x.id) && role(x.id) == role(k); })) any = std::erase_if(r->kits, [&](Kit x) { return x.id == k; }) || any;
    return any;
}

bool Session::finger_polish(std::uint32_t kit) const { const items::Item i = item(kit); return i.reason == "salon_polish" && i.kind_name == "Fingernails"; }
// The last sentence of an action. only_on: on the person and in no list
void Session::say_done(const Op& done, const State& s, const std::vector<std::uint32_t>& only_on)
{
    if (done.kind == Op::Kind::Remove && log_before_ && !done.off.empty() && std::none_of(done.off.begin(), done.off.end(), [&](std::uint32_t k) { return in_outfits(*log_before_, k) || is_worn(*log_before_, k) || !holds_place(*log_before_, k); })) { // only stored
        int n = 0;
        for (std::size_t i = 0; i < s.places.size(); ++i) n += !worn_place(static_cast<int>(i)) && holds(done.off, log_before_->places[i]) && s.places[i] != log_before_->places[i];
        std::vector<std::uint32_t> still, lost;
        for (const std::uint32_t k : done.off) if (holds_place(s, k)) still.push_back(k);
        for (const Loss& x : losses(s)) add(lost, x.kit);
        if (!still.empty() && n) notes_.push_back("The game did not let go of " + names(done.who, still) + ".");
        if (!lost.empty()) notes_.push_back("This was so before: " + names(done.who, lost, 3) + (lost.size() == 1 ? " has" : " have") + " no storage place, and may be gone after the next load.");
        return n ? finish(How::Done, (n == 1 ? std::string("1 storage place is") : std::to_string(n) + " storage places are") + " free now. Save the game to keep it that way.", std::move(notes_))
                 : finish(How::Failed, "The game did not let go of " + names(done.who, still) + ". Nothing was changed.", std::move(notes_));
    }
    // what the player agreed to, as far as it is really on now, and whatever else has no place: also from an earlier step
    std::vector<std::uint32_t> lost;
    for (const std::uint32_t k : only_on) add(lost, k);
    for (const std::uint32_t k : agreed_) if (in_outfits(s, k) && !holds_place(s, k)) add(lost, k);
    for (const Loss& x : losses(s)) add(lost, x.kit);
    const char* off = done.tone ? "The normal skin tone is back. Save the game to keep it." : "Off. Save the game to keep it that way.";
    const std::string what = done.kind == Op::Kind::Undo ? "Undone" : done.tone ? "The normal skin tone is back" : done.kind == Op::Kind::Remove || (done.kind == Op::Kind::TakeOff && !done.may_be_nothing) ? "Off" : "On";
    if (!lost.empty() && std::all_of(lost.begin(), lost.end(), [&](std::uint32_t k) { return !holds(only_on, k) && finger_polish(k); }))
        return finish(How::Done, what + ". Save the game to keep it. One nail polish stayed after a restart in our test, so check this after loading: " + names(done.who, lost, 3) + ".", std::move(notes_));
    if (!lost.empty()) {
        auto sure = lost;
        std::erase_if(sure, [&](std::uint32_t k) { return !holds(only_on, k) && !surely_lost(done.who, k); });
        const std::size_t maybe = lost.size() - sure.size();
        return finish(How::Done, what + (sure.empty() ? ", but nobody has tested if it all saves. It may be gone after the next load: " + names(done.who, lost, 3) + "."
                      : ", but it can't all be saved. Gone after the next load: " + names(done.who, sure, 3) + "." + (maybe ? " " + std::to_string(maybe) + (maybe == 1 ? " other" : " others") + " may be gone too." : "")), std::move(notes_));
    }
    switch (done.kind) {
    case Op::Kind::Undo: return finish(How::Done, "Undone. Save the game to keep it.", std::move(notes_));
    case Op::Kind::Remove: return finish(How::Done, off, std::move(notes_));
    case Op::Kind::TakeOff: if (!done.may_be_nothing) return finish(How::Done, off, std::move(notes_)); [[fallthrough]];
    case Op::Kind::OwnLook: return finish(How::Done, std::string(name_of(done.who)) + (done.parts == swap::kFace ? "'s own face" : "'s own look") + " is back. Save the game to keep it.", std::move(notes_));
    case Op::Kind::Piercings: return finish(How::Done, "The piercings are out. Save the game to keep it that way.", std::move(notes_));
    default: return finish(How::Done, "On. Save the game to keep it.", std::move(notes_));
    }
}

void Session::job_stopped(bool broken)
{
    const std::string message = by_hash_ ? hash_.message() : swap_.message();
    const Op& op = ops_.front();
    const bool undo = op.kind == Op::Kind::Undo, same_save = action_loads_ == live_.loads();
    if (phase_ == Phase::Done || phase_ == Phase::NotSaved) { // it is on
        if (!same_save) return finish(How::Failed, "A save was loaded. Look at the character before you go on.");
        const Op done = std::move(ops_.front());
        ops_.erase(ops_.begin());
        if (std::vector<std::uint32_t> gone; done.kind != Op::Kind::Undo && !slipped_.empty()) { // Undo has put them back itself
            const State& s = by_hash_ ? hash_.after() : swap_.after();
            std::vector<std::uint32_t> out; // of every outfit. What this action took off itself is not on the person any more either
            KitList body;
            const bool seen = live_.played() == done.who && live_.read_body(body);
            for (const Slip& x : std::exchange(slipped_, {})) if (const auto* r = s.find(x.outfit); r && !holds(r->kits, x.kit)) { if (in_outfits(s, x.kit)) add(gone, x.kit); else if (!seen || holds(body, x.kit)) add(out, x.kit); }
            if (const bool one = out.size() == 1; !out.empty()) {
                say("out of every outfit now: " + names(done.who, out, 20));
                notes_.insert(notes_.begin(), "The game took " + names(done.who, out) + " out of the look by itself. " + (one ? "It" : "They") + " will be gone after the next load. Put " + (one ? "it" : "them") + " on again, then save.");
            }
            if (!gone.empty()) notes_.push_back("The game took " + names(done.who, gone) + " out of a part of the look by itself. If you miss " + (gone.size() == 1 ? "it" : "them") + " later, put " + (gone.size() == 1 ? "it" : "them") + " on again.");
        }
        if (done.kind != Op::Kind::Undo) { // a real test beats the storage place: "On" alone would promise too much
            std::vector<std::uint32_t> fell;
            const State& s = by_hash_ ? hash_.after() : swap_.after();
            for (const Pick& k : done.picks) if (item(k.entry.kit).reason == "off_after_load" && in_outfits(s, k.entry.kit)) add(fell, k.entry.kit);
            if (!fell.empty()) notes_.insert(notes_.begin(), names(done.who, fell) + (fell.size() == 1 ? " was" : " were") + " off after a restart in our test. If that happens, put " + (fell.size() == 1 ? "it" : "them") + " on again.");
        }
        if (!ops_.empty()) { wrote_last_ = by_hash_ ? hash_.after() : swap_.after(); stage_ = Stage::Prepare; return; }
        const State s = by_hash_ ? hash_.after() : swap_.after();
        std::vector<std::uint32_t> only_on;
        if (done.kind != Op::Kind::Undo) for (const Kit k : by_hash_ ? hash_.plan().lists.carry : swap_.plan().carry) if (!is_worn(s, k.id)) only_on.push_back(k.id); // a hat the game did not take into the items menu
        return say_done(done, s, only_on);
    }
    if (!same_save) return finish(How::Failed, broken ? "A save was loaded. Look at the character before you go on." : "A save was loaded. Nothing was changed.");
    if (broken) {
        history_->set(step_, Step::Is::Broken);
        alarm(message.find("Don't save") == std::string::npos ? message + " " + kOldSave : message, op.who, message.find("wardrobe") != std::string::npos);
        return finish(How::Failed, message);
    }
    if (undo) history_->set(step_, Step::Is::Done);
    else if (step_ && step_ != merge_) history_->drop(step_); // nothing of it is in the outfits
    if (!undo && !cancel_ && !stopping_ && hold_.empty() && not_shown_.size() > told_not_shown_) { // nothing is written yet: once more without counting on them, so that underwear goes on
        const std::vector<std::uint32_t> now(not_shown_.begin() + static_cast<std::ptrdiff_t>(told_not_shown_), not_shown_.end());
        told_not_shown_ = not_shown_.size();
        if (op.kind == Op::Kind::PutOn) { // the piece itself: without it nothing of this may be left, and the clothes it would have replaced stay
            auto& picks = ops_.front().picks;
            const bool had = !picks.empty();
            std::erase_if(picks, [&](const Pick& k) { return holds(now, k.entry.kit); });
            if (had && picks.empty() && !(op.code && (ops_.size() > 1 || merge_))) return finish(How::Failed, "The game doesn't show " + names(op.who, now) + " right now. Nothing was changed.");
            if (had && picks.empty()) {
                notes_.push_back("The game doesn't show " + names(op.who, now) + " right now.");
                const Op done = std::move(ops_.front());
                ops_.erase(ops_.begin());
                if (!ops_.empty()) { stage_ = Stage::Prepare; return; }
                State s;
                if (!under_->read_state(done.who, s)) return finish(How::Failed, "The outfits can't be read. Look at the character before you go on.");
                return say_done(done, s, {});
            }
        }
        notes_.push_back("The game doesn't show " + names(op.who, now) + " right now.");
        reply_ = {How::Working, "One moment...", {}};
        stage_ = Stage::Prepare;
        return;
    }
    if (std::exchange(again_, false) && !cancel_ && ++planned_again_ < 4) { stage_ = Stage::Prepare; return; }
    if (State s; slipped_.empty() && !cancel_ && !stopping_ && hold_.empty() && message.starts_with("Something changed in the meantime") && under_->read_state(op.who, s) && only_slipped(by_hash_ ? hash_.before() : swap_.before(), s)) {
        for (const Slip& x : slipped_) say("the game took " + hex8(x.kit) + " out of outfit " + hex8(x.outfit) + ": once more, without a word");
        reply_ = {How::Working, "One moment...", {}};
        stage_ = Stage::Prepare;
        return;
    }
    if (State s; own_back_ < 2 && slipped_.empty() && !undo && !cancel_ && !stopping_ && hold_.empty() && message.starts_with("Something changed in the meantime") && under_->read_state(op.who, s) && only_own_back(by_hash_ ? hash_.before() : swap_.before(), s, &came_back_)) {
        say("the game put own brows or lashes back into the look: once more, without a word");
        if (++own_back_ == 2) came_back_.clear(); // it insists: they stay beside the others, and the next load is looked after by the repair
        reply_ = {How::Working, "One moment...", {}};
        stage_ = Stage::Prepare;
        return;
    }
    std::error_code unknown;
    const auto disk = no_disk_ ? std::filesystem::space(options_.folder, unknown) : std::filesystem::space_info{};
    std::string text = !no_disk_ ? message : !unknown && disk.available < 1'000'000 ? "The disk is full, so the files for Undo can't be written. Nothing was changed."
                                           : "The files for Undo can't be written right now. Nothing was changed. Try again. If it stays like this, check if the disk is full.";
    if (const auto at = text.find("The old look is back."); undo && !no_disk_ && at != std::string::npos) // the job means the one before Undo
        text = "Undo did not work. The look you had before Undo is still on. Try \"Put back own look\"." + text.substr(at + std::string_view("The old look is back.").size());
    if (!no_disk_ && op.kind == Op::Kind::Person && text.starts_with("Couldn't load this person")) { // say who, and that it was the face
        const auto& log = swap_.log();
        const bool face = std::any_of(log.begin(), log.end(), [](const std::string& l) { return l.find("not loaded: head") != std::string::npos; });
        text = (face ? "Couldn't load the face of " + op.what + ". No outfit Ace asked the game for brought it." : "Couldn't load " + op.what + ".") + " Nothing was changed. You can try again.";
    }
    finish(How::Failed, std::move(text));
}

// The jobs let go of a piece only when they know nobody needs it. The same here, for what was loaded for them.
void Session::let_go_of_unused()
{
    State s;
    KitList body;
    const auto who = live_.played();
    if (!who || !live_.calm() || !live_.read_state(*who, s) || !live_.read_body(body)) return; // later
    std::set<std::uint32_t> on(s.other_uses.begin(), s.other_uses.end());
    for (const auto& r : s.records) for (const Kit k : r.kits) on.insert(k.id);
    for (const Kit k : body) on.insert(k.id);
    on.insert(held_for_undo_.begin(), held_for_undo_.end());
    loader_->trim(on);
    if (!here_[0].step && !here_[1].step && history_->ready()) { swap_.release_all(); hash_.release_all(); }
    release_due_ = false;
}

// ---- the save ---------------------------------------------------------------------------------------------------------------
void Session::step_save(std::int64_t now)
{
    if (!live_.calm() || arrival_.on || loads_ != live_.loads()) return;
    const int count = live_.save_count();
    const bool saving = live_.saving();
    // Every save is looked at, also one long after the last change
    if (save_.early) { save_.saves = count; save_.early = saving; return; } // it began before everything was written
    if (saving) { save_.quiet = -1; return; }
    if (count == save_.saves) return;
    if (save_.quiet < 0) save_.quiet = now;
    if (now - save_.quiet < 1'000) return;
    if (busy() || out_of_place()) { save_.quiet = now; return; }
    State now_is[2];
    if (!live_.look_at(Who::Lucia, now_is[0]) || !live_.look_at(Who::Jason, now_is[1])) return;
    save_.saves = count;
    seen_[0] = now_is[0]; seen_[1] = now_is[1]; // losses() looks at both
    seen_ok_[0] = seen_ok_[1] = true;
    const bool after_ace = std::exchange(save_.on, false);
    if (after_ace) status_.unsaved = false;
    else if (danger_.on) return;
    // What is still in the outfits looks right until the next load. After something Ace did all of that is named, whoever it is on and
    // whoever put it there. After any other save only what is new
    bool unsure = false;
    std::vector<Loss> lost, weak;
    for (int w = 0; w < 2; ++w) {
        saw_places(now_is[w]);
        std::vector<std::uint32_t> all;
        const auto tell = [&](const Loss& x, std::vector<Loss>& to) { all.push_back(x.kit); if (after_ace || (x.ours && !holds(told_[w], x.kit))) to.push_back(x); };
        for (const Loss& x : losses(now_is[w])) tell(x, lost);
        // "Saved" is a promise: only when the game's own copies of the pieces are complete. They are read back now
        for (const std::uint32_t k : not_whole(now_is[w], unsure)) tell({static_cast<Who>(w), k, true, true, true}, weak);
        told_[w] = std::move(all);
    }
    if (!lost.empty() || !weak.empty()) return news(not_saved(lost, weak, now_is));
    if (!after_ace) return;
    if (danger_.on) {
        const State& d = now_is[static_cast<int>(danger_.who)];
        const bool whole = !danger_.blocks && !danger_.unseen.empty() && std::all_of(danger_.unseen.begin(), danger_.unseen.end(), [&](std::uint32_t k) { return in_outfits(d, k) && (holds_place(d, k) || !surely_lost(danger_.who, k)); });
        if (whole) return news("The game has saved. " + names(danger_.who, danger_.unseen) + (danger_.unseen.size() == 1 ? " is" : " are") + " in that save, but not on " + name_of(danger_.who) + " yet. Keep an older save too.");
        return news(std::string("The game has saved, but ") + name_of(danger_.who) + "'s look is not complete in that save. Keep an older save too.");
    }
    const State& s = now_is[static_cast<int>(save_.who)];
    const auto mine_there = [&] { // other clothes are fine, and so is another version of the hair: is what Ace did still there?
        const Step* step = history_->step(here_[static_cast<int>(save_.who)].step); // none after Undo of everything: then only the look counts
        if (same_look(s, save_.want)) return true;
        const auto has_it = [](const State& x, const Mine& m) { return std::any_of(x.records.begin(), x.records.end(), [&](const auto& r) { return std::find(r.kits.begin(), r.kits.end(), Kit{m.r.kit, m.version}) != r.kits.end(); }); };
        if (step) for (const Mine& m : step->mine) if (!in_outfits(s, m.r.kit) || (has_it(save_.want, m) && !has_it(s, m))) return false;
        const auto same_pieces = [](const KitList& a, const KitList& b) { return a.size() == b.size() && std::all_of(a.begin(), a.end(), [&](Kit k) { return holds(b, k.id); }); };
        if (step) for (const std::size_t i : {0, 1, 22}) if (step->after.state.places[i] != step->before.state.places[i] && step->after.state.places[i] && s.places[i] != save_.want.places[i]) return false; // the hat Ace put on
        // the game makes its own copies of the look anew (seen in the real game): then they are as the base look
        const swap::Record* base = s.find(swap::kBaseLook);
        for (const std::uint32_t slot : swap::look_records(save_.want)) if (const auto *a = s.find(slot), *b = save_.want.find(slot); !a || (!same_pieces(a->kits, b->kits) && (slot == swap::kBaseLook || !base || !same_pieces(a->kits, base->kits)))) return false;
        return true;
    };
    if (!mine_there()) return news("The game has saved, but the look has changed since. Look at the character before you go on.");
    news(unsure ? "The game has saved. Ace can't check in this game version if every piece is stored completely." : "Saved. If that was the autosave, save in your own slot too.");
}
// No place is free. A face that goes on may still take the places of pieces it replaces: the lost head, when putting it on again stores all that is lost
std::uint32_t Session::head_again(const State& now, const std::vector<Loss>& lost) const
{
    for (const Loss& x : lost) if (x.who == now.who && swap::role_of(x.who, x.kit) == swap::Role::Head) {
        const Pick head = under_->pieces.pick(x.who, x.kit);
        if (!head.ok() || !head.person || head.person->kind == swap::PersonKind::Own) return 0;
        State s = now;
        if (const int o = 1 - static_cast<int>(now.who); seen_ok_[o]) for (const auto& r : seen_[o].records) for (const Kit k : r.kits) s.other_uses.push_back(k.id);
        for (const std::uint32_t k : reserved(s)) s.other_uses.push_back(k);
        swap::Request q;
        bool covered = false, later = false;
        const swap::Plan p = plan_look(s, {.kind = Op::Kind::Person, .who = now.who, .person = std::string(head.person->id), .parts = swap::kFace}, q, covered, later);
        if (p.status != swap::Status::Ready) return 0;
        const State then = swap::after_plan(s, p);
        return std::all_of(lost.begin(), lost.end(), [&](const Loss& y) { return y.who != now.who || holds_place(then, y.kit); }) ? x.kit : 0;
    }
    return 0;
}
// What to do comes first: the box over the closed menu has two lines, and some names are long
std::string Session::not_saved(const std::vector<Loss>& lost, const std::vector<Loss>& weak, const State (&s)[2]) const
{
    const auto list = [&](const std::vector<Loss>& l) {
        std::vector<std::string> all;
        for (const Loss& x : l) if (std::string n = name(x.who, x.kit) + (x.who == live_.played() ? "" : std::string(" (") + name_of(x.who) + ")"); std::find(all.begin(), all.end(), n) == all.end()) all.push_back(std::move(n));
        return all[0] + (all.size() == 2 ? " and " + all[1] : all.size() > 2 ? ", " + all[1] + " and " + std::to_string(all.size() - 2) + " more" : "");
    };
    const auto some = [&](bool had) { std::vector<Loss> l; for (const Loss& x : lost) if (x.had == had) l.push_back(x); return l; };
    const auto fate = [&](const std::vector<Loss>& l) { return std::string(std::all_of(l.begin(), l.end(), [](const Loss& x) { return x.sure; }) ? " will" : " may") + " be gone after the next load."; };
    auto again = some(true); // had a place: put on once more, it gets another one
    const auto never = some(false);
    std::string t;
    if (!again.empty()) {
        t = "Not everything is saved";
        bool stuck = false, first_off = false; // stuck: nothing the player does in Ace helps. first_off: something else has to come off
        for (const State& now : s) {
            const auto need = std::count_if(again.begin(), again.end(), [&](const Loss& x) { return x.who == now.who; });
            const int free = need ? room(now) : 0;
            if (free >= need) continue;
            // only what Ace itself has stored gives its place back when it comes off
            const bool ours = std::any_of(now.places.begin(), now.places.end(), [&](std::uint32_t k) { return k && can_bring(now.who, k) && std::any_of(history_->steps.begin(), history_->steps.end(), [&](const auto& x) {
                return x.second.who == now.who && holds_place(x.second.after.state, k) && !holds_place(x.second.before.state, k); }); });
            t += std::string(t.ends_with("saved") ? ": " : ", and ") + name_of(now.who) + (free ? " has too few free storage places" : " has no free storage place");
            const std::uint32_t head = free || ours ? 0 : head_again(now, again);
            if (head) std::erase_if(again, [&](const Loss& x) { return x.who == now.who && x.kit != head; }); // it brings the others
            stuck = stuck || (!free && !ours && !head);
            first_off = first_off || ours;
        }
        t += stuck ? ", and Ace can't free one. " : first_off ? ". First take off something else you put on with Ace. Then " : ". ";
        if (stuck) t += (again.size() == 1 ? "This" : "These") + fate(again).substr(0, fate(again).size() - 1) + ": " + list(again) + '.';
        else {
            // The card of a piece of Ace's says "Take off", of any other one "Put on". What Ace can't load has to stay on: only the page Custom hash has "Put on" for it
            std::vector<Loss> of[3];
            for (const Loss& x : again) {
                const auto mine = mine_on(here_[static_cast<int>(x.who)], s[static_cast<int>(x.who)]);
                of[std::none_of(mine.begin(), mine.end(), [&](const Mine& m) { return m.r.kit == x.kit; }) ? 1 : can_bring(x.who, x.kit) ? 0 : 2].push_back(x);
            }
            bool first = true;
            for (int how = 0; how < 3; ++how) if (const auto& l = of[how]; !l.empty()) {
                const bool one = l.size() == 1;
                std::string what = how ? std::string("put ") + (one ? "this" : "these") + " on again" + (how == 2 ? " with Custom hash" : "") : std::string("take ") + (one ? "this off, put it" : "these off, put them") + " on again";
                if (!first || !first_off) what[0] = static_cast<char>(what[0] - 32);
                t += (first ? "" : ". ") + what + (first ? " and save once more: " : " too: ") + list(l);
                first = false;
            }
        }
        if (!stuck) t += (again.size() == 1 ? ". It" : ". They") + fate(again);
    }
    if (!never.empty()) t += (t.empty() ? "Saved, except " + list(never) : " No storage place either: " + list(never)) + (never.size() == 1 ? ". It" : ". They") + (t.empty() ? never.size() == 1 ? " has no storage place" : " have no storage place" : "") +
        (t.empty() && std::all_of(never.begin(), never.end(), [&](const Loss& x) { return finger_polish(x.kit); }) ? ". One nail polish stayed without one in our test, so check after loading." : (t.empty() ? " and" : "") + fate(never));
    if (!weak.empty()) t += (t.empty() ? "The game has saved, but this is not stored completely: " : " Not stored completely: ") + list(weak) + (weak.size() == 1 ? ". It" : ". They") + " may not show after a restart.";
    return t;
}
// Stored pieces that would not show after a restart: the game can have stored one itself in the meantime. Those of Ace's are read now,
// of the others what the Wearing page knows.
// unsure: some could not be looked at
std::vector<std::uint32_t> Session::not_whole(const State& s, bool& unsure)
{
    std::vector<std::uint32_t> weak;
    for (std::size_t i = 0; i < s.places.size(); ++i) {
        const std::uint32_t k = s.places[i];
        if (!k || worn_place(static_cast<int>(i))) continue;
        if (!by_ace(s.who, k)) {
            if (in_outfits(s, k) && keeps(s, k) == Keeps::Broken) weak.push_back(k);
            continue;
        }
        Kit kit{k};
        for (const auto& r : s.records) for (const Kit x : r.kits) if (x.id == k) kit = x;
        const auto is = under_->stored_piece(s.who, static_cast<int>(i), kit);
        if (is == swap::Stored::WontShow) weak.push_back(k);
        unsure = unsure || is == swap::Stored::Unreadable;
    }
    return weak;
}

// ---- after a load -------------------------------------------------------------------------------------------------------------
// Which piece Ace put on first makes no other look
std::vector<Session::Mine> Session::in_order(std::vector<Mine> l)
{
    std::sort(l.begin(), l.end(), [](const Mine& a, const Mine& b) { return a.r.kit < b.r.kit; });
    return l;
}
// Which of the saves Ace has seen is this? No native says so. All 31 outfits, the 23 places and the outfit worn are compared.
Session::Match Session::match(const State& now, const State& other, bool waited) const
{
    std::vector<Candidate> all;
    std::deque<State> without; // the look before a step, before the maker filled the place of the new piece for it: that is how a save from then has it
    for (const auto& [id, s] : history_->steps) if (s.who == now.who) {
        const State &was = s.before.state, &is = s.after.state;
        const auto filled = [&](std::size_t i) { const std::uint32_t k = was.places[i]; return k && !worn_place(static_cast<int>(i)) && table_.is_made(k) && !in_outfits(was, k) && in_outfits(is, k); };
        bool any = false;
        for (std::size_t i = 0; i < was.places.size(); ++i) any = any || filled(i);
        // A save that Ace saw has a mark. From before there were marks: the look after it, when it was saved and no other look of that step is known.
        // And what was there before Ace did anything came with a load
        const bool marked = std::any_of(history_->marks.begin(), history_->marks.end(), [&](const auto& m) { return m.who == s.who && m.step == id; });
        const bool first = !history_->step(s.parent);
        all.push_back({id, &s.after.state, s.print_after, s.other, s.saved, id, false, false, s.saved && !marked, false, id});
        all.push_back({first ? 0 : s.parent, &s.before.state, s.print_before, s.other, true, id, true, false, first && !any, false, id});
        if (!any) continue;
        without.push_back(was);
        for (std::size_t i = 0; i < was.places.size(); ++i) if (filled(i)) without.back().places[i] = 0;
        all.push_back({history_->step(s.parent) ? s.parent : 0, &without.back(), print_of(without.back()), s.other, true, 0, true, false, first, false, id});
    }
    for (const auto& m : history_->marks) if (m.who == now.who && (!m.step || history_->step(m.step))) { const bool open = m.open && !m.asked; all.push_back({m.step, &m.seen, m.print, m.other, !open, 0, false, m.no_undo, true, open, m.id}); }
    // The look from before a step that was undone again is the same look: what is known of one is known of all
    for (Candidate& c : all) if (!c.sure || c.open) for (const Candidate& o : all) if (o.sure && o.print == c.print && (!c.sure || !o.open || o.at > c.at)) { c.sure = true; c.open = o.open; c.at = std::max(c.at, o.at); }
    const std::uint64_t print = print_of(now), others = print_of(other);
    const auto key = [&](int step) { const Step* s = history_->step(step); return s ? s->key : 0; };
    const auto one_past = [&](const std::vector<Candidate>& l) { return std::all_of(l.begin(), l.end(), [&](const Candidate& c) { return key(c.step) == key(l.front().step); }); };
    const auto comes_from = [&](int step, int old) { for (int n = 0; n < 1'000; ++n) { if (step == old) return true; const Step* s = history_->step(step); if (!s || !step) return false; step = history_->step(s->parent) ? s->parent : 0; } return false; };
    Match r;
    const auto settle = [&](std::vector<Candidate> l, Match::Is is) {
        // the other character, then whether the game ever saved with it on
        if (!one_past(l)) if (auto few = l; std::erase_if(few, [&](const Candidate& c) { return c.other != others; }) && !few.empty()) l = std::move(few);
        if (!one_past(l)) if (auto few = l; std::erase_if(few, [](const Candidate& c) { return !c.saved; }) && !few.empty()) l = std::move(few);
        r.is = is;
        if (!one_past(l)) {
            // Put on and taken off again: the same look twice on one way. The earlier one is right for both, and Undo from
            // there takes back the last thing that made a difference.
            const auto mine = [&](int step) { const Step* s = history_->step(step); return s ? in_order(s->mine) : std::vector<Mine>{}; };
            for (const Candidate& c : l) if (std::all_of(l.begin(), l.end(), [&](const Candidate& o) { return comes_from(o.step, c.step) && mine(o.step) == mine(c.step); })) { const Candidate first = c; l = {first}; break; }
        }
        r.step = std::max_element(l.begin(), l.end(), [](const Candidate& a, const Candidate& b) { return a.step < b.step; })->step;
        r.unsure = !one_past(l);
        r.no_undo = std::all_of(l.begin(), l.end(), [](const Candidate& c) { return c.no_undo; });
        r.look = is == Match::Is::Exact ? print : 0;
        r.all.clear();
        for (const Candidate& c : l) if (std::find(r.all.begin(), r.all.end(), c.step) == r.all.end()) r.all.push_back(c.step);
    };

    std::vector<Candidate> exact;
    struct Part { Candidate c; std::vector<std::uint32_t> missing; std::size_t odd; std::vector<std::uint32_t> extra; };
    std::vector<Part> part, own_too; // own_too: the load has put own pieces into the look as well. Only when nothing else fits
    std::vector<Candidate> close; // the same but for the outfit that is on and the version of a piece
    std::vector<Candidate> with_own; // nothing is missing, only own pieces are there too
    const auto looks_now = swap::look_records(now);
    const bool face = !looks_now.empty();
    const auto comes_by_load = [&](int step, std::uint32_t slot, std::uint32_t k) { // what the look had before Ace: brows, lashes and body shape, nothing bigger
        const swap::Role role = swap::role_of(now.who, k);
        if ((role == swap::Role::Brows || role == swap::Role::Lashes) && swap::is_own(now.who, k)) return true;
        if ((role != swap::Role::Shape && role != swap::Role::Brows && role != swap::Role::Lashes) && !(now.who == Who::Jason && k == kHisLashes)) return false;
        for (int n = 0; n < 1'000; ++n) {
            const Step* s = step ? history_->step(step) : nullptr;
            if (!s) return false;
            if (const swap::Record* was = s->before.state.find(slot); was && holds(was->kits, k)) return true;
            step = s->parent;
        }
        return false;
    };
    for (const Candidate& c : all) {
        if (c.print == print) { exact.push_back(c); continue; }
        // the same with pieces missing: outfits are read before the stored pieces
        const State& w = *c.state;
        if (w.records.size() != now.records.size()) continue;
        bool within = true;
        for (std::size_t i = 0; within && i < w.places.size(); ++i) within = now.places[i] == w.places[i] || !now.places[i];
        // Seen in the real game: for 10 to 13 seconds after a load Lucia has the outfit of the night on, and her hair in another version
        if (within && face) {
            bool like = true, all_there = true;
            for (const auto& n : now.records) {
                const swap::Record* o = w.find(n.slot);
                like = o && std::all_of(n.kits.begin(), n.kits.end(), [&](Kit k) { return holds(o->kits, k.id); });
                if (!like) break;
                all_there = all_there && n.kits.size() == o->kits.size();
            }
            r.near = r.near || like;
            if (like && all_there) close.push_back(c);
        }
        if (w.active != now.active) continue;
        Part p{c, {}, 0, {}};
        for (const auto& n : now.records) {
            if (!within) break;
            const swap::Record* o = w.find(n.slot);
            // a saved outfit with nothing in it that would have pieces the game has loaded: no load does that. This save never had that outfit
            if (o && n.kits.empty() && n.slot != swap::kWornRecord && swap::wardrobe_outfit(n.slot) && std::any_of(o->kits.begin(), o->kits.end(), [&](Kit k) { return in_outfits(now, k.id); })) { within = false; break; }
            // Seen in the real game: a save had two sets of brows and lashes, and after the load the look had only the own ones, and the own body shape again
            const bool look = std::find(looks_now.begin(), looks_now.end(), n.slot) != looks_now.end();
            std::size_t extra = 0;
            within = o && std::all_of(n.kits.begin(), n.kits.end(), [&](Kit k) {
                if (std::find(o->kits.begin(), o->kits.end(), k) != o->kits.end()) return true;
                if (!look || holds(o->kits, k.id) || !comes_by_load(c.step, n.slot, k.id)) return false;
                add(p.extra, k.id);
                return ++extra > 0;
            }) && n.kits.size() - extra <= o->kits.size();
            if (within && n.kits.size() - extra < o->kits.size()) for (const Kit k : o->kits) if (!holds(n.kits, k.id) && !holds(p.missing, k.id)) p.missing.push_back(k.id);
        }
        if (!within || p.missing.empty()) { if (within && !p.extra.empty()) with_own.push_back(c); continue; }
        // A load loses what was never stored, or what is stored and not back in the lists yet. Anything else fits badly:
        // a place that is empty now, or a piece the game always has and that needs no place
        for (const std::uint32_t k : p.missing) p.odd += holds_place(w, k) ? !holds_place(now, k) : hash::place_need(index_, table_, now.who, k) == hash::Need::No;
        (p.extra.empty() ? part : own_too).push_back(std::move(p));
    }
    if (exact.empty() && part.empty() && close.empty()) { part = std::move(own_too); if (part.empty()) close = std::move(with_own); }
    // A place that was filled for a step and is used by nobody in the look on one side of it: that look was hardly ever in a save. The maker
    // fills the place of a new piece before the step, and empties the one of an old piece after it. When the look on the other side fits
    // but for this piece, the load has lost it: the outfits are read before the stored pieces. A mark is a look a save really had
    const auto doubtful = [&](const Candidate& c) {
        const Step* s = c.of ? history_->step(c.of) : nullptr;
        if (!s) return false;
        const State &here = *c.state, &there = c.before ? s->after.state : s->before.state;
        for (std::size_t i = 0; i < here.places.size(); ++i) {
            const std::uint32_t k = here.places[i];
            if (!k || worn_place(static_cast<int>(i)) || now.places[i] != k || in_outfits(here, k) || !in_outfits(there, k)) continue;
            // saved with this step on, and with the place still filled: then it was like that
            if (!c.before && s->saved && std::none_of(history_->marks.begin(), history_->marks.end(), [&](const auto& m) { return m.who == now.who && m.step == s->id && !holds_place(m.seen, k); })) continue;
            if (std::any_of(part.begin(), part.end(), [&](const Part& p) { return p.c.print != c.print && !p.odd && holds(p.missing, k); })) return true;
        }
        return false;
    };
    {
        auto sure = exact;
        std::erase_if(sure, doubtful);
        std::vector<Part> rest;
        for (const Part& p : part) if (!doubtful(p.c)) rest.push_back(p);
        if (!sure.empty() || !rest.empty()) { exact = std::move(sure); part = std::move(rest); }
    }
    // A look that a finished save had goes before everything else, then a save from the middle of something, then steps nobody saved
    const auto kind = [](const Candidate& c) { return !c.sure ? 2 : c.open ? 1 : 0; };
    const auto lost_only = [&](const Part& p) { return !p.odd && std::any_of(p.missing.begin(), p.missing.end(), [&](std::uint32_t k) { return !in_outfits(now, k) && holds_place(now, k); }); };
    const auto stored_all = [&](const Part& p) { return !p.odd && std::all_of(p.missing.begin(), p.missing.end(), [&](std::uint32_t k) { return holds_place(now, k); }); };
    if (!exact.empty() && (waited || part.empty())) {
        const int best = kind(*std::min_element(exact.begin(), exact.end(), [&](const auto& a, const auto& b) { return kind(a) < kind(b); }));
        std::erase_if(exact, [&](const Candidate& c) { return kind(c) != best; });
        // The same look can also be a finished save whose stored pieces the load has left off. That is meant when it is the later one, or when
        // this look itself never stood still. Pieces that another outfit still has were not lost by a load: an older save that needs one of them on
        // is not meant, the player has taken it off since
        const int at = std::max_element(exact.begin(), exact.end(), [](const auto& a, const auto& b) { return a.at < b.at; })->at;
        const bool with_other = std::any_of(exact.begin(), exact.end(), [&](const Candidate& c) { return c.other == others; }); // the other character is as in that save too
        std::vector<Part> lost;
        for (const int from : {0, 2}) if (lost.empty() && (best == 2 || !from)) for (const Part& p : part) if (kind(p.c) == from && (lost_only(p) || (best == 2 && !from && stored_all(p))) && (best ? best == 2 || p.c.at > at || std::none_of(p.missing.begin(), p.missing.end(), [&](std::uint32_t k) { return in_outfits(now, k); }) : p.c.at > at && (!with_other || p.c.other == others))) lost.push_back(p);
        if (lost.empty()) {
            if (best == 1) if (const auto* m = history_->last_mark(now.who, print)) r.off = m->off;
            settle(std::move(exact), Match::Is::Exact);
            return r;
        }
        part = std::move(lost);
    }
    if (!part.empty()) {
        // The look before a step can fit too when only clothes are missing that this step took off. They must not come back: the later one is it.
        // What of them is still stored is named all the same (arrive)
        const auto old = part;
        std::erase_if(part, [&](const Part& p) {
            return std::all_of(p.missing.begin(), p.missing.end(), [&](std::uint32_t k) { return by_hand(now.who, k); })
                && std::any_of(old.begin(), old.end(), [&](const Part& q) { return kind(q.c) <= kind(p.c) && (!p.c.sure || !q.c.sure || q.c.at > p.c.at) && q.c.print != p.c.print && q.c.step != p.c.step && comes_from(q.c.step, p.c.step); });
        });
        if (part.empty()) part = old;
        // Without a real save of its own a look counts only when none fits
        const bool fits = std::any_of(part.begin(), part.end(), [](const Part& p) { return !p.odd; });
        if (fits) std::erase_if(part, [](const Part& p) { return p.odd != 0; });
        const int best_kind = kind(std::min_element(part.begin(), part.end(), [&](const Part& a, const Part& b) { return kind(a.c) < kind(b.c); })->c);
        if (fits) std::erase_if(part, [&](const Part& p) { return kind(p.c) != best_kind; });
        // Two saves: what is missing and still stored says nothing against either. Then the other character, then the later one
        if (best_kind < 2 && fits) {
            const auto gone = [&](const Part& p) { return std::count_if(p.missing.begin(), p.missing.end(), [&](std::uint32_t k) { return !holds_place(now, k); }); };
            const auto few = gone(*std::min_element(part.begin(), part.end(), [&](const Part& a, const Part& b) { return gone(a) < gone(b); }));
            std::erase_if(part, [&](const Part& p) { return gone(p) != few; });
            const auto both = part;
            if (std::any_of(part.begin(), part.end(), [&](const Part& p) { return p.c.other == others; })) std::erase_if(part, [&](const Part& p) { return p.c.other != others; });
            const Candidate last = std::max_element(part.begin(), part.end(), [](const Part& a, const Part& b) { return a.c.at < b.c.at; })->c;
            std::erase_if(part, [&](const Part& p) { return p.c.print != last.print; });
            for (const Part& p : both) for (const std::uint32_t k : p.missing) if (shown(*p.c.state, k) && !shown(*last.state, k) && !shown(now, k)) add(r.older, k);
        }
        const auto rank = [](const Part& p) { return std::pair(p.odd, p.missing.size()); };
        const auto best = rank(*std::min_element(part.begin(), part.end(), [&](const Part& a, const Part& b) { return rank(a) < rank(b); }));
        std::erase_if(part, [&](const Part& p) { return rank(p) != best; });
        std::vector<Candidate> l;
        for (const Part& p : part) l.push_back(p.c);
        settle(std::move(l), Match::Is::Incomplete);
        // what is put back is only what all that still fit have in common
        std::erase_if(part, [&](const Part& p) { return std::find(r.all.begin(), r.all.end(), p.c.step) == r.all.end(); });
        r.want = *part.front().c.state;
        r.look = part.front().c.print;
        r.missing = part.front().missing;
        r.odd = part.front().odd;
        r.extra = part.front().extra;
        for (const Part& p : part) if (p.c.print != part.front().c.print) {
            for (auto& rec : r.want->records) { const swap::Record* o = p.c.state->find(rec.slot); std::erase_if(rec.kits, [&](Kit k) { return !o || std::find(o->kits.begin(), o->kits.end(), k) == o->kits.end(); }); }
            std::erase_if(r.missing, [&](std::uint32_t k) { return !holds(p.missing, k); });
        }
        // where they differ nobody can know: Ace asks. Clothes that lie in no outfit, or only in a saved one
        for (const Part& p : part) for (const auto& rec : p.c.state->records) for (const Kit k : rec.kits)
            if (const auto *to = r.want->find(rec.slot), *is = now.find(rec.slot); to && is && !holds(to->kits, k.id) && !holds(is->kits, k.id) && holds_place(now, k.id) && by_hand(now.who, k.id) && shown(*p.c.state, k.id) && !shown(*r.want, k.id)
                && std::find(r.maybe.begin(), r.maybe.end(), std::pair{rec.slot, k}) == r.maybe.end()) r.maybe.push_back({rec.slot, k});
        return r;
    }
    if (!waited) return r;
    if (!close.empty()) { settle(std::move(close), Match::Is::Loose); return r; }

    // The faces are the same and the player has changed clothes since, without Ace. Which of Ace's pieces are on decides.
    std::vector<Candidate> loose;
    const auto looks = swap::look_records(now);
    for (const Candidate& c : all) {
        if (looks.empty() || swap::look_records(*c.state) != looks) continue;
        int same = 0, count = 0;
        bool faces = true;
        for (const auto& n : now.records) {
            const swap::Record* o = c.state->find(n.slot);
            const bool equal = o && print_of(o->kits) == print_of(n.kits);
            if (std::find(looks.begin(), looks.end(), n.slot) != looks.end()) faces = faces && equal;
            else if (n.slot != swap::kWornRecord && (!n.kits.empty() || (o && !o->kits.empty()))) { ++count; same += equal; }
        }
        if (faces && same * 2 >= count) loose.push_back(c);
    }
    const auto on = [&](int step) { const Step* s = history_->step(step); Here h; if (s) h.mine = s->mine; return mine_on(h, now).size(); };
    const auto off = [&](int step) { const Step* s = history_->step(step); return s ? s->mine.size() - on(step) : 0; };
    std::size_t most = 0, fewest = ~std::size_t{0};
    for (const Candidate& c : loose) most = std::max(most, on(c.step));
    std::erase_if(loose, [&](const Candidate& c) { return on(c.step) != most; });
    for (const Candidate& c : loose) fewest = std::min(fewest, off(c.step));
    std::erase_if(loose, [&](const Candidate& c) { return off(c.step) != fewest; });
    if (!loose.empty()) settle(std::move(loose), Match::Is::Loose);
    return r;
}

void Session::step_load(std::int64_t now)
{
    if (live_.loads() != loads_) {
        loads_ = live_.loads();
        arrival_ = {.on = true, .start = now, .next = now, .gap = true, .same_since = now};
        release_due_ = true;
        save_ = {};
        last_saves_ = -1;
        work_ = {};
        for (int w = 0; w < 2; ++w) { told_[w].clear(); on_since_[w].clear(); } // had_place_ stays: in the same run of the game a piece can come through a load only because the game still has it from before
        for (auto& r : repair_) r = {};
        for (auto& h : here_) h = {};
        for (auto& o : offer_) o.reset();
        held_for_undo_.clear();
        for (auto& k : kept_well_) k = {};
        seen_ok_[0] = seen_ok_[1] = false;
        status_.unsaved = false;
        if (!status_.news_text.empty()) { ++status_.news; status_.news_text.clear(); } // "Saved." was about the look before
        danger_.checking = danger_.on;
        read_at_ = -1'000'000;
        say("---- a save was loaded ----");
    }
    if (!arrival_.on || now < arrival_.next || !live_.calm() || busy() || swap_.busy() || hash_.busy() || !history_->ready()) return;
    if (release_due_) { // what was loaded for the save before means nothing any more
        loader_->release_all(); swap_.release_all(); hash_.release_all();
        release_due_ = false;
    }
    if (!danger_.on && history_->danger) { danger_ = *std::exchange(history_->danger, std::nullopt); danger_.checking = true; danger_.loads = 0; danger_.since = now; } // from before a restart
    arrival_.next = now + 1'000;
    const std::int64_t since = now - arrival_.start;
    State s[2];
    if (!live_.look_at(Who::Lucia, s[0]) || !live_.look_at(Who::Jason, s[1])) { say("not read: " + live_.trouble()); return; }
    for (const State& x : s) saw_places(x);
    if (const std::uint64_t print = print_of(s[0]) * 31 + print_of(s[1]); print != arrival_.print) { arrival_.print = print; arrival_.same_since = now; }
    arrival_.gap = false;
    bool known = false, stored = true; // known: only pieces of a look Ace knows are missing. stored: and the game has them all again
    for (int w = 0; w < 2; ++w) {
        const Match m = match(s[w], s[1 - w], false);
        known = known || m.is == Match::Is::Incomplete;
        if (m.is == Match::Is::Exact) continue;
        if (m.is == Match::Is::Incomplete) for (const std::uint32_t k : m.missing) stored = stored && (std::find(s[w].places.begin(), s[w].places.end(), k) != s[w].places.end() || std::find(m.want->places.begin(), m.want->places.end(), k) == m.want->places.end());
        // a stored piece in no outfit: a hat on the wheel, or an outfit that has not got it back yet
        // or an outfit of the story is on: the game changes that back soon
        bool waiting = m.is == Match::Is::Incomplete || m.near || swap::look_records(s[w]).empty() || !swap::wardrobe_outfit(s[w].active);
        for (std::size_t i = 0; i < s[w].places.size() && !waiting; ++i) {
            const std::uint32_t k = s[w].places[i];
            waiting = k && !worn_place(static_cast<int>(i)) && std::none_of(std::begin(s), std::end(s), [&](const State& x) { return std::any_of(x.records.begin(), x.records.end(), [&](const auto& r) { return holds(r.kits, k); }); });
        }
        arrival_.gap = arrival_.gap || waiting;
    }
    if (arrival_.gap && since < kSettleKnown && (since < (known ? stored ? kSettleStored : kSettleKnown : kSettle) || now - arrival_.same_since < kStill)) return;
    arrival_.on = false;
    arrive(s, now);
}

void Session::arrive(const State (&s)[2], std::int64_t now)
{
    std::vector<std::uint32_t> lost[2]; // by this load
    std::string words_for[2];           // the last word about each of them
    for (int w = 0; w < 2; ++w) {
        const Who who = static_cast<Who>(w);
        Match m = match(s[w], s[1 - w], true);
        lost[w] = m.missing;
        // An older look with the same outfits can fit as well, and have a piece in a place that Undo left empty since. When it needs none and
        // is still on, nothing is wrong with it: nobody has to store it again
        if (m.want) for (std::size_t i = 0; i < s[w].places.size(); ++i) if (std::uint32_t& k = m.want->places[i]; k && !s[w].places[i] && in_outfits(s[w], k) && hash::place_need(index_, table_, who, k) == hash::Need::No) k = 0;
        static constexpr const char* words[] = {"nothing of Ace's", "exactly", "with pieces missing", "with other clothes"};
        say(std::string(name_of(who)) + ": " + words[static_cast<int>(m.is)] + ", step " + std::to_string(m.step) + (m.unsure ? ", but others fit too" : ""));
        Here h;
        const auto take = [&](int id) { if (const Step* x = history_->step(id)) { h.step = id; h.mine = x->mine; h.base = x->base; h.has_base = true; } };
        // The step that belongs to this save may be one whose file is damaged, or that a crash kept from the disk. Then an older one
        // fits badly: a piece is missing and its place is empty too. No load does that. A save from the middle of a repair does, but
        // nobody goes without a head, eyes or hair, so those are a loss all the same
        bool guess = false;
        if (m.is == Match::Is::Incomplete && m.odd) for (const std::uint32_t k : m.missing)
            guess = guess || (holds_place(*m.want, k) && !holds_place(s[w], k) && !swap::is_core(who, k) && (history_->damaged || !by_hand(who, k)));
        if (history_->failed) h.note = "Ace could not read its own files, so it doesn't know what it did in this save. It leaves what is on alone.";
        else if (guess) h.note = "This save doesn't fit what Ace remembers of it. It leaves what is on alone.";
        else if (!m.unsure) take(m.step);
        else {
            // what they have in common may be used. When they differ in that too, nothing is guessed
            const auto mine = [&](int id) { const Step* x = history_->step(id); return x ? in_order(x->mine) : std::vector<Mine>{}; };
            const auto base = [&](int id) { const Step* x = history_->step(id); return x ? print_of(x->base) : 0; };
            const bool alike = std::all_of(m.all.begin(), m.all.end(), [&](int id) { return mine(id) == mine(m.step); });
            if (alike && mine(m.step).empty()) h.undo = false;
            else if (alike && std::all_of(m.all.begin(), m.all.end(), [&](int id) { return base(id) == base(m.step); })) { take(m.step); h.undo = false; }
            else if (std::all_of(m.all.begin(), m.all.end(), [&](int id) { Here x; x.mine = mine(id); return mine_on(x, s[w]).empty(); })) h.undo = false; // nothing of Ace's is on: nothing to tell
            else h.note = "Ace knows more than one save that looks like this, and can't tell which one it is. It leaves what is on alone.";
        }
        // Clothes of that look are off and their place is empty too. The player can have taken them off, or it is a save from before Ace put them
        // on: then this look had never been there, and Undo would put on what this save never had
        if (m.is == Match::Is::Incomplete && m.want && h.note.empty()) for (const std::uint32_t k : m.missing)
            if (holds_place(*m.want, k) && !holds_place(s[w], k) && !swap::is_core(who, k)) h.undo = false;
        if (m.no_undo) h.undo = false; // nobody knew it when that save was made
        if (history_->locked && !h.step && h.note.empty()) h.note = "Another program is using some of Ace's files, so Undo may be missing here. Close that program and start the game again.";
        here_[w] = std::move(h);
        const auto tell = [&](std::string text) { words_for[w] = std::move(text); };
        // The save was made while Ace was asking. It asks again: the answer was never given
        std::vector<std::pair<std::uint32_t, Kit>> waiting;
        if (const auto* last = m.look && !guess ? history_->last_mark(who, m.look) : nullptr) for (const auto& [slot, k] : last->waiting) if (s[w].find(slot) && !in_outfits(s[w], k.id) && holds_place(s[w], k.id)) waiting.push_back({slot, k});
        for (const auto& x : m.maybe) if (std::find(waiting.begin(), waiting.end(), x) == waiting.end()) waiting.push_back(x);
        // The save came while Ace was putting back a head, eyes or the like. Nobody takes those off by hand: they go on without a question
        std::vector<std::pair<std::uint32_t, Kit>> goes_on;
        for (const auto& x : waiting) if (!by_hand(who, x.second.id)) goes_on.push_back(x);
        std::erase_if(waiting, [&](const auto& x) { return !by_hand(who, x.second.id); });
        const auto ask = [&](const State& want, const std::vector<std::uint32_t>& kits) {
            offer_[w] = Offer{want, kits};
            for (const auto& [slot, k] : waiting) if (swap::Record* to = offer_[w]->want.find(slot); to && !holds(to->kits, k.id)) { to->kits.push_back(k); add(offer_[w]->kits, k.id); }
            waiting.clear();
            const auto& l = offer_[w]->kits;
            if (only_kept(offer_[w]->want, l)) tell(names(who, l) + (l.size() == 1 ? " is" : " are") + " missing from a saved outfit after this load, but still stored. Ace can put " + (l.size() == 1 ? "it" : "them") + " back in: look in the menu.");
            else tell(names(who, l) + (l.size() == 1 ? " is not on after this load, but still stored. Ace can put it back on: look in the menu." : " are not on after this load, but still stored. Ace can put them back on: look in the menu."));
        };
        if (m.is == Match::Is::Incomplete && !guess) {
            std::vector<std::uint32_t> stay, gone, off, theirs; // theirs: the player has taken it off, or the load lost it
            for (const std::uint32_t k : m.missing) {
                // missing in one outfit and there in another: the piece itself is not lost
                const bool stored = holds_place(*m.want, k);
                bool here_still = in_outfits(s[w], k);
                // still listed in another outfit, but never stored and not loaded: only its name is left
                if (here_still && !stored && !holds_place(s[w], k) && !swap::is_core(who, k)) for (const auto& r : s[w].records) for (const Kit x : r.kits) if (x.id == k && !under_->loaded(x)) here_still = false;
                // Clothes: Ace can't tell which. Without their place they were taken off, and what the game has loaded by itself needs none
                if (by_hand(who, k) && !here_still && (stored || hash::place_need(index_, table_, who, k) == hash::Need::No)) { off.push_back(k); if (stored && holds_place(s[w], k)) theirs.push_back(k); continue; }
                (here_still || stored ? stay : gone).push_back(k);
            }
            if (!off.empty()) say("not on any more: " + names(who, off, 20));
            const bool core = std::any_of(stay.begin(), stay.end(), [&](std::uint32_t k) { return !by_hand(who, k) && holds_place(s[w], k); });
            if (!m.unsure && load_took_them(who, s[w], *m.want, theirs, core)) {
                say("the load took them off, all are stored: they go back on");
                repair_[w].fell = theirs;
                for (const std::uint32_t k : theirs) { std::erase(off, k); stay.push_back(k); }
                theirs.clear();
            }
            std::erase_if(waiting, [&](const auto& x) { return holds(stay, x.second.id); });
            if (!theirs.empty() || !waiting.empty()) ask(*m.want, theirs);
            if (!gone.empty()) tell(gone_now(who, gone));
            if (!stay.empty()) {
                State want = *m.want; // what was never stored is gone for good: nothing to wait for
                for (auto& r : want.records) std::erase_if(r.kits, [&](Kit k) { return (holds(gone, k.id) || holds(off, k.id)) && !(s[w].find(r.slot) && holds(s[w].find(r.slot)->kits, k.id)); });
                // Own brows or lashes that the game had put beside the others already before the save: the next load would take the others off again
                std::vector<std::uint32_t> out = m.extra;
                if (const Step* x = history_->step(m.step)) for (const std::uint32_t slot : swap::look_records(want)) if (swap::Record* r = want.find(slot)) if (const swap::Record* did = x->own_end().find(slot))
                    for (const Kit k : KitList(r->kits)) if (const swap::Role role = swap::role_of(who, k.id); (role == swap::Role::Brows || role == swap::Role::Lashes) && swap::is_own(who, k.id) && !holds(did->kits, k.id)
                        && std::any_of(r->kits.begin(), r->kits.end(), [&](Kit y) { return holds(did->kits, y.id) && swap::role_of(who, y.id) == role; })) { std::erase_if(r->kits, [&](Kit y) { return y.id == k.id; }); add(out, k.id); }
                if (!out.empty()) say("the load or the game has put own pieces into the look, they go out again: " + names(who, out, 20));
                repair_[w].out = std::move(out);
                repair_[w].want = std::move(want);
                repair_[w].of = stay;
                say("still missing: " + names(who, stay, 20));
            }
        }
        if (!waiting.empty()) ask(s[w], {});
        for (const auto& [slot, k] : goes_on) {
            if (!repair_[w].want) repair_[w].want = s[w];
            if (swap::Record* to = repair_[w].want->find(slot); to && !holds(to->kits, k.id)) to->kits.push_back(k);
            add(repair_[w].of, k.id);
        }
        // What was on in the save this look is taken for, is not on now and is still stored: named. Anything else that is stored and in no outfit is
        // no loss: hats and glasses of the items menu, a place Ace has left filled until it needs it, what the player has taken off. Only the log has that
        std::vector<std::uint32_t> lies, was_on;
        for (std::size_t i = 0; i < s[w].places.size(); ++i) if (const std::uint32_t k = s[w].places[i]; k && !worn_place(static_cast<int>(i)) && !in_outfits(s[w], k) && !holds(s[w].other_uses, k)
            && !(offer_[w] && holds(offer_[w]->kits, k)) && !(repair_[w].want && holds(repair_[w].of, k))) add(lies, k);
        std::erase_if(lies, [&](std::uint32_t k) { const bool leave = !m.want || !shown(*m.want, k); if (leave) say("stored, in no outfit, and nothing this save had on: " + name(who, k)); return leave; });
        for (const std::uint32_t k : m.off) if (!shown(s[w], k) && !holds(lies, k) && !(offer_[w] && holds(offer_[w]->kits, k))) add(was_on, k);
        std::vector<std::uint32_t> older;
        for (const std::uint32_t k : m.older) if (!holds(lies, k) && !(offer_[w] && shown(offer_[w]->want, k))) add(older, k);
        const auto tell_too = [&](const std::string& text) { words_for[w] += (words_for[w].empty() ? "" : " ") + text; };
        // A look without a head or eyes, and there are some in the places: the load has left them off, whatever Ace knows of this save. The next load brings them
        if (const swap::Record* base = std::as_const(s[w]).find(swap::kBaseLook); base && base->readable && !base->kits.empty() && !repair_[w].want) {
            const auto lies_off = [&](swap::Role role) {
                const auto is = [&](std::uint32_t k) { return k && swap::role_of(who, k) == role; };
                return std::none_of(base->kits.begin(), base->kits.end(), [&](Kit k) { return is(k.id); }) && std::any_of(s[w].places.begin(), s[w].places.end(), is);
            };
            std::vector<std::string> what;
            if (lies_off(swap::Role::Head)) what.push_back("head");
            if (lies_off(swap::Role::Eyes)) what.push_back("eyes");
            if (!what.empty() && lies_off(swap::Role::Hair)) what.push_back("hair"); // alone it says nothing: a place can keep hair the player no longer wears
            if (!what.empty()) { // before everything else: a save now would keep it like this
                const std::string is = what.size() == 1 && what[0] == "head" ? " of this look is" : " of this look are";
                words_for[w] = "The " + what[0] + (what.size() == 3 ? ", " + what[1] : "") + (what.size() > 1 ? " and " + what.back() : "") + is + " stored, but not on. Don't save. Load this save again." + (words_for[w].empty() ? "" : " " + words_for[w]);
            }
        }
        if (!older.empty()) tell_too("This looks like your last save. An older one had " + names(who, older) + " on too.");
        if (!was_on.empty()) tell_too("The game saved this in the middle of a change. Not on in this save: " + names(who, was_on) + ".");
        if (!lies.empty()) {
            const std::size_t all = lies.size(), unnamed = std::erase_if(lies, [&](std::uint32_t k) { return name(who, k).starts_with("0x"); });
            const std::string rest = !unnamed ? "" : lies.empty() ? unnamed == 1 ? "1 piece without a name" : std::to_string(unnamed) + " pieces without a name" : " and " + std::to_string(unnamed) + " without a name";
            tell_too(names(who, lies) + rest + (all == 1 ? " is stored, but in no outfit." : " are stored, but in no outfit."));
        }
        // All there, but saved without what it needs to be drawn: Keeper stores it again
        if (m.is == Match::Is::Exact && !m.unsure && m.step) for (std::size_t i = 0; i < s[w].places.size() && !repair_[w].want; ++i) {
            const std::uint32_t k = s[w].places[i];
            Kit kit{0};
            if (k && !worn_place(static_cast<int>(i))) for (const auto& r : s[w].records) for (const Kit x : r.kits) if (x.id == k) kit = x;
            if (kit.id && under_->stored_piece(who, static_cast<int>(i), kit) == swap::Stored::WontShow) { say("saved without what it needs to show: " + name(who, k)); repair_[w].want = s[w]; repair_[w].of = {k}; }
        }
        // A good save after one with broken copies, without a new start of the game: it goes on drawing the broken ones
        if (std::vector<std::uint32_t> bad; m.is != Match::Is::Incomplete && !repair_[w].want && !swap::look_records(s[w]).empty()) {
            for (const Kit k : s[w].find(swap::look_records(s[w]).front())->kits)
                if (const auto r = swap::role_of(who, k.id); (r == swap::Role::Head || r == swap::Role::Eyes || r == swap::Role::Hair) && live_.drawn_piece(k) == swap::Stored::WontShow) bad.push_back(k.id);
            if (!bad.empty()) tell("This save is fine, but the game still uses the broken " + std::string(swap::kit_word(who, bad.front())) + " from a save you loaded before. Close the game and start it again.");
        }
        // The load itself lost them, and they can be put back. Without their places they are gone from the save too
        const bool cut_off = std::any_of(history_->steps.begin(), history_->steps.end(), [&](const auto& x) { return x.second.who == who && x.second.is != Step::Is::Done; });
        bool homeless = false;
        if (repair_[w].want && cut_off) for (const std::uint32_t k : m.missing) homeless = homeless || (holds_place(*repair_[w].want, k) && !holds_place(s[w], k));
        if (homeless) repair_[w] = {};
        const bool gap_only = repair_[w].want.has_value();
        // A step that was cut off in the middle, and the save may have caught half of it
        for (auto i = history_->steps.begin(); i != history_->steps.end();) {
            const Step& x = (i++)->second;
            if (x.who != who || x.is == Step::Is::Done) continue;
            const bool bad = m.is != Match::Is::Exact && !gap_only && (homeless || half(x, s[w]));
            say("step " + std::to_string(x.id) + " was cut off: " + (bad ? "this save has half of it" : "nothing of that in this save"));
            if (bad && !danger_.on) { Danger d; d.on = d.checking = true; d.who = who; d.text = kOldSave; danger_ = std::move(d); }
            if (homeless && danger_.on && danger_.who == who) danger_.bad = s[w];
            if (!bad && !(danger_.on && danger_.who == who)) history_->set(x.id, Step::Is::Done);
        }
    }
    { // in one message: a second one would take the place of the first. The name only for the one who is not played
        const auto played = live_.played();
        std::string text;
        for (const int w : {played == Who::Jason ? 1 : 0, played == Who::Jason ? 0 : 1}) if (!words_for[w].empty())
            text += (text.empty() ? "" : " ") + (played && static_cast<int>(*played) != w ? std::string(name_of(static_cast<Who>(w))) + ": " : std::string()) + words_for[w];
        if (!text.empty()) news(std::move(text));
    }
    if (danger_.on && danger_.checking) judge(s[static_cast<int>(danger_.who)]);
    last_saves_ = save_.saves = live_.save_count();
    seen_[0] = s[0]; seen_[1] = s[1];
    seen_ok_[0] = seen_ok_[1] = true;
    for (int w = 0; w < 2; ++w) {
        // What came through a load without a place needs none, whatever the lists say. Only the first load after a start proves that:
        // at a later one the game can have had the piece from before. Not what the load has lost, also when another outfit still has it:
        // Ace puts that back itself. Of Ace's own pieces only those nobody has tested: where the lists say it needs a place, the warning stays.
        // A place of the other character may have kept it: then it stays only as long as that one is there
        if (first_load_) for (const auto& r : s[w].records) for (const Kit k : r.kits) {
            if (holds_place(s[w], k.id) || had_place_[w].contains(k.id) || holds(lost[w], k.id) || holds(needs_none_[w], k.id)) continue;
            if (!by_ace(static_cast<Who>(w), k.id) || keeps(s[w], k.id) == Keeps::NotKnown) { if (holds_place(s[1 - w], k.id)) lent_[w].insert(k.id); else needs_none_[w].push_back(k.id); }
        }
        // An earlier start of the game has shown it for what was on before a step: Undo brings that back
        for (const Step* x = history_->step(here_[w].step); x; x = history_->step(x->parent)) for (const std::uint32_t k : x->safe)
            if (!had_place_[w].contains(k) && !holds(lost[w], k) && !holds(needs_none_[w], k)) needs_none_[w].push_back(k);
        saw_places(s[w]);
        saw_on(s[w]);
        for (const std::uint32_t k : lost[w]) had_place_[w].insert(k); // one load has taken it off already: when Undo brings it back without a place, the next one does too
        for (const Loss& x : losses(s[w])) told_[w].push_back(x.kit);
    }
    first_load_ = false;
    unread_since_[0] = unread_since_[1] = 0;
    read_at_ = now;
}

// The first load after a start of the game reads the outfits before the stored pieces, so all of them are off, until the save is loaded a
// second time: the face and the body too. A player who takes something off leaves other traces: a single piece, clothes only, or something
// stored is still on, the face of a person as well.
// Then Ace asks. What was off when the game saved with Ace there is known, and never comes here
bool Session::load_took_them(Who who, const State& now, const State& want, const std::vector<std::uint32_t>& off, bool core) const
{
    if (off.empty() || (!core && (off.size() < 2 || !first_load_))) return false;
    if (!core && std::all_of(off.begin(), off.end(), [&](std::uint32_t k) { const Sort t = sort_of(who, k); return t == Sort::Garment || t == Sort::Accessory || t == Sort::Underwear; })) return false;
    for (std::size_t i = 0; i < now.places.size(); ++i) {
        const std::uint32_t k = now.places[i];
        if (!k || worn_place(static_cast<int>(i)) || !in_outfits(want, k)) continue;
        if (!holds(off, k)) { if ((by_hand(who, k) || !core) && in_outfits(now, k)) return false; continue; }
        Kit kit{k};
        for (const auto& r : want.records) for (const Kit x : r.kits) if (x.id == k) kit = x;
        if (const swap::Stored is = under_->stored_piece(who, static_cast<int>(i), kit); is != swap::Stored::Whole && is != swap::Stored::Gaps) { say("not known to be complete, so nothing goes back by itself: " + name(who, k)); return false; }
    }
    return true;
}
// Nothing is said without looking: a piece can be on all the same, and only one copy of the look does not keep it
std::string Session::still_off(Who who, const std::vector<std::uint32_t>& kits, bool not_complete) const
{
    const auto it = [](const std::vector<std::uint32_t>& l) { return std::string(l.size() == 1 ? "it" : "them"); };
    const auto off_too = [&](const std::vector<std::uint32_t>& l) { return std::all_of(l.begin(), l.end(), [&](std::uint32_t k) { return can_go(sort_of(who, k)); }) ? ", or take " + it(l) + " off." : "."; }; // brows and lashes can't
    if (not_complete) return names(who, kits) + (kits.size() == 1 ? " can't show: its" : " can't show: their") + " stored copy in this save is not complete. Put " + it(kits) + " on again after the next start of the game" + off_too(kits);
    State s;
    KitList body;
    const bool read = live_.look_at(who, s), seen = live_.played() == who && live_.read_body(body);
    std::vector<std::uint32_t> partly, loose, hidden, off, unknown;
    for (const std::uint32_t k : kits) {
        const bool listed = read && in_outfits(s, k);
        (!read || !seen ? unknown : holds(body, k) ? listed ? partly : loose : listed ? hidden : off).push_back(k);
    }
    std::string t;
    const auto tell = [&](const std::vector<std::uint32_t>& l, const std::string& text) { if (!l.empty()) t += (t.empty() ? "" : " ") + text; };
    const auto stored = [&](const std::vector<std::uint32_t>& l) { return read && std::all_of(l.begin(), l.end(), [&](std::uint32_t k) { return holds_place(s, k); }); };
    tell(off, "Ace could not put " + names(who, off) + " back on. " + (off.size() == 1 ? "It is" : "They are") + " off" + (stored(off) ? ", but still stored. " : ". ") + "Put " + it(off) + " on by hand, or leave " + it(off) + " off."); // "Take off" has nothing to take off here
    tell(hidden, names(who, hidden) + (hidden.size() == 1 ? " is" : " are") + " in the outfit, but not on the character. Put " + it(hidden) + " on by hand" + off_too(hidden));
    tell(loose, names(who, loose) + (loose.size() == 1 ? " is" : " are") + " on, but not in the outfit. " + (loose.size() == 1 ? "It" : "They") + " may be off after the next load. Put " + it(loose) + " on again by hand.");
    tell(partly, names(who, partly) + (partly.size() == 1 ? " is" : " are") + " on, but the game keeps " + it(partly) + " out of a part of the look. If you miss " + it(partly) + " later, put " + it(partly) + " on again.");
    tell(unknown, "Ace could not see if " + names(who, unknown) + (unknown.size() == 1 ? " is" : " are") + " on again. Look at the character. If you miss " + it(unknown) + ", put " + it(unknown) + " on by hand.");
    return t;
}

bool Session::same_spot(Who who, std::uint32_t a, std::uint32_t b) const
{
    using swap::Role;
    const Role r = swap::role_of(who, a);
    if (r == swap::role_of(who, b)) for (const Role one : {Role::Head, Role::Eyes, Role::EyeCaps, Role::Teeth, Role::Brows, Role::Lashes, Role::Hair, Role::HairColour}) if (r == one) return true;
    const hash::Layer x = table_.layer(a), y = table_.layer(b);
    return x.id && x.id == y.id && !x.many && !y.many;
}
void Session::with_missing(State& s, KitList* body, const Repair& r) const
{
    const auto put = [&](KitList& to, Kit k) { if (!holds(to, k.id) && std::none_of(to.begin(), to.end(), [&](Kit x) { return same_spot(s.who, x.id, k.id); })) to.push_back(k); };
    for (const auto& w : r.want->records) for (const Kit k : w.kits) if (holds(r.of, k.id)) {
        if (swap::Record* to = s.find(w.slot); to && to->readable) put(to->kits, k);
        if (body && w.slot == swap::kBaseLook) put(*body, k);
    }
}
// The barber, the game or an action of Ace's has changed the look. What came new stays, and what the load lost goes into that look, but
// for what the new pieces stand in for: no second haircut, and no face under another head
bool Session::aim_again(Who who, const State& now)
{
    Repair& r = repair_[static_cast<int>(who)];
    const State old = std::move(*r.want);
    State want = now;
    auto looks = swap::look_records(old); // a look that has lost its head is one too
    for (const std::uint32_t slot : swap::look_records(now)) add(looks, slot);
    std::set<std::uint32_t> stay;
    bool missing = false;
    KitList fresh;
    for (const std::uint32_t slot : looks) if (const auto *n = now.find(slot), *o = old.find(slot); n && o) for (const Kit k : n->kits) if (!holds(o->kits, k.id)) add(fresh, k);
    const bool head = std::any_of(fresh.begin(), fresh.end(), [&](Kit k) { return swap::role_of(who, k.id) == swap::Role::Head; });
    for (const auto& o : old.records) {
        swap::Record* to = want.find(o.slot);
        if (!to || !to->readable) continue;
        const bool look = std::find(looks.begin(), looks.end(), o.slot) != looks.end();
        if (!look && std::any_of(to->kits.begin(), to->kits.end(), [&](Kit k) { return !holds(o.kits, k.id); })) continue; // other clothes: they stay as they are
        for (const Kit k : o.kits) if (holds(r.of, k.id)) {
            if (holds(to->kits, k.id)) { stay.insert(k.id); continue; }
            if ((head && swap::group_of(who, k.id) == swap::Group::Face) || std::any_of(fresh.begin(), fresh.end(), [&](Kit x) { return same_spot(who, x.id, k.id); })) continue;
            if (holds_place(old, k.id) && !holds_place(want, k.id)) { // its place was given to something else, or is empty
                const auto was = static_cast<std::size_t>(std::find(old.places.begin(), old.places.end(), k.id) - old.places.begin());
                const int at = !want.places[was] && !worn_place(static_cast<int>(was)) ? static_cast<int>(was) : free_place(want);
                if (at < 0) continue;
                want.places[static_cast<std::size_t>(at)] = k.id;
            }
            to->kits.push_back(k);
            stay.insert(k.id);
            missing = true;
        }
    }
    for (auto* l : {&r.of, &r.asked, &r.fell, &r.back}) std::erase_if(*l, [&](std::uint32_t k) { return !stay.contains(k); });
    // The outfits can have all of it while the character does not: they had just been written, and she was not dressed yet
    if (KitList body; !missing && live_.played() == who && live_.read_body(body)) {
        const swap::Record *base = want.find(swap::kBaseLook), *worn = shown_outfit(want);
        for (const auto* o : {base, worn}) if (o) for (const Kit k : o->kits) missing = missing || (holds(r.of, k.id) && under_->worn_place(k.id) < 0 && !holds(body, k.id));
    }
    for (const std::uint32_t k : r.of) add(r.back, k);
    r.want = std::move(want);
    r.keeper.reset();
    r.logged = 0;
    r.next = now_ + 1'000;
    return missing;
}
bool Session::repair_goes_on(const Op& op)
{
    const Who who = op.who;
    Repair& r = repair_[static_cast<int>(who)];
    if (op.kind == Op::Kind::Undo) { // only what the look from before had
        if (const Step* s = history_->step(step_)) std::erase_if(r.of, [&](std::uint32_t k) { return !in_outfits(s->before.state, k); });
    } else if (op.kind == Op::Kind::Person || op.kind == Op::Kind::OwnLook) {
        const swap::Person* p = op.kind == Op::Kind::OwnLook ? &swap::own_look(who) : swap::find_person(who, op.person);
        const int parts = op.parts < 0 ? p ? swap::default_parts(*p) : swap::kAllParts : op.parts;
        std::erase_if(r.of, [&](std::uint32_t k) { const auto g = static_cast<int>(swap::group_of(who, k)); return !swap::is_core(who, k) || !g || (parts & 1 << (g - 1)); });
    } else // what the player has just taken off does not come back
        std::erase_if(r.of, [&](std::uint32_t k) { return holds(op.off, k) || (op.kind == Op::Kind::Remove && holds(prepared_->removed, k)); });
    if (!aim_again(who, save_.want)) return false;
    say("goes on putting back: " + names(who, r.of, 20));
    if (op.kind == Op::Kind::Undo) return true;
    // This step is kept as it has to be, or Undo and the next load would take the look without the eyes for the right one
    if (const Step* s = history_->step(step_)) {
        Step x = *s;
        with_missing(x.before.state, &x.before.body, r);
        with_missing(x.after.state, nullptr, r);
        if (x.left) with_missing(*x.left, nullptr, r);
        with_missing(x.base, nullptr, r);
        x.prints();
        here_[static_cast<int>(who)].base = x.base;
        history_->keep(std::move(x));
    }
    return true;
}

void Session::step_repair(std::int64_t now)
{
    for (int w = 0; w < 2; ++w) {
        Repair& r = repair_[w];
        const Who who = static_cast<Who>(w);
        // Once a piece is out of its place, a save would lose it: that runs to its end, whatever else happens. The Keeper itself
        // knows when it has to wait
        const bool out = r.keeper && r.keeper->out();
        if (!r.want || arrival_.on || (!out && (stopping_ || !hold_.empty() || live_.played() != who || !live_.calm() || busy()))) continue;
        if (!r.keeper) {
            if (now < r.next || (danger_.on && danger_.blocks)) continue;
            r.keeper = std::make_unique<swap::Keeper>(*under_, *r.want, now, 30'000, r.asked, r.back);
            r.keeper->goes_out(r.out);
        }
        const auto result = r.keeper->tick(now);
        if (live_.ready(who)) r.held_up = false;
        for (const auto& log = r.keeper->log(); r.logged < log.size(); ++r.logged) say("keeper: " + log[r.logged]);
        for (const std::uint32_t k : r.keeper->gone()) { // the next Keeper must not wait for them either
            for (auto& rec : r.want->records) if (const swap::Record* is = r.keeper->expected().find(rec.slot); is && !holds(is->kits, k) && std::erase_if(rec.kits, [&](Kit x) { return x.id == k; })) add(r.gone, k);
        }
        if (result == swap::Keeper::Result::Busy) continue;
        using Why = swap::Keeper::Why;
        const Why why = r.keeper->why();
        std::vector<std::uint32_t> missing = r.keeper->missing(), unseen = why == Why::Missing ? r.keeper->unseen() : std::vector<std::uint32_t>{}, hidden = unseen;
        std::string message = r.keeper->message();
        const bool cut_short = r.keeper->cut_short(), lost_place = r.keeper->lost_place();
        const std::vector<std::uint32_t> left_out = r.keeper->left_out(); // a save now would keep these saved outfits without them
        const std::string advice = left_out.empty() ? " Save the game to keep it." : " A saved outfit still lacks " + names(who, left_out) + ". Load this save once more before you save.";
        // The lists lack only a tattoo or the like, but the head they have again is not on the person: that is the worse of the two
        std::erase_if(hidden, [&](std::uint32_t k) { return no_damage(who, k); });
        const bool only_hidden = !lost_place && !hidden.empty() && std::all_of(missing.begin(), missing.end(), [&](std::uint32_t k) { return no_damage(who, k); });
        if (only_hidden) message = r.keeper->message(Why::NotShown, hidden);
        const std::vector<std::uint32_t> only_unseen = lost_place ? std::vector<std::uint32_t>{} : only_hidden ? hidden : why == Why::NotShown ? missing : std::vector<std::uint32_t>{};
        r.wrote = r.wrote || r.keeper->dressed_again_needed();
        for (const std::uint32_t k : r.keeper->put_back()) add(r.back, k);
        if (const auto& back = r.back; back.size() > 1 || (back.size() == 1 && std::string_view(swap::kit_word(who, back[0])).ends_with('s')))
            if (const auto at = message.find("Ace put it back"); at != std::string::npos) message.replace(at, 15, "Ace put them back");
        if (!here_[w].undo || !history_->step(here_[w].step)) // no advice that can't work: there is nothing to undo
            if (const auto at = message.find("Press Undo and save."), then = message.find(" Load this save again. Then press Undo and save."); then != std::string::npos) message = message.substr(0, then) + " Load an older save.";
            else if (at != std::string::npos) message = message.substr(0, at) + (why == Why::NotShown || only_hidden ? "Close the game, start it again and load this save." : "Load an older save.");
        r.keeper.reset();
        r.logged = 0;
        const bool red = danger_.on && !danger_.blocks && !danger_.unknown && danger_.who == who; // from an earlier try of this repair
        if (result == swap::Keeper::Result::PlayerChangedIt) { // no success and no failure: the barber was at work, or the game
            State s;
            if (!live_.look_at(who, s)) { r.next = now + 1'000; continue; }
            const auto asked = r.asked;
            (void)aim_again(who, s);
            say(std::string("the look of ") + name_of(who) + " is another one now. Still to look after: " + (r.of.empty() ? "nothing" : names(who, r.of, 20)));
            if (!r.of.empty()) continue;
            r = {};
            if (red && !eyes_gone(s)) danger_ = {};
            if (!asked.empty()) news("The look has changed in the meantime, so " + names(who, asked) + (asked.size() == 1 ? " was" : " were") + " not put back on.");
            read_at_ = -1'000'000;
            continue;
        }
        say(std::string("repair of ") + name_of(who) + " has ended: " + message);
        if (result == swap::Keeper::Result::StillMissing) {
            // The character was not free for too long. Nobody knows yet if it works: once more, and until then "Wait a moment before saving"
            if (cut_short && !lost_place) {
                r.held_up = true;
                r.keeper = std::make_unique<swap::Keeper>(*under_, *r.want, now, 30'000, r.asked, r.back);
                r.keeper->goes_out(r.out);
                continue;
            }
            for (const std::uint32_t k : unseen) if (no_damage(who, k)) add(missing, k); // in the outfit, and not on the person either
            // what the player asked for and is on, whatever else is wrong
            std::string on;
            if (State s; !r.asked.empty() && live_.look_at(who, s)) if (KitList body; live_.read_body(body)) {
                std::vector<std::uint32_t> good;
                for (const std::uint32_t k : r.asked) if (!holds(missing, k) && in_outfits(s, k) && holds(body, k)) good.push_back(k);
                for (const std::uint32_t k : good) std::erase(r.asked, k);
                if (!good.empty()) on = "Back on: " + names(who, good) + ".";
            }
            // Clothes, tattoos and make-up that did not go back on: a pity, and no damage. The save is as good as before
            if (missing.empty() && hidden.empty()) missing = r.asked;
            const bool calm = !lost_place && !missing.empty() && std::all_of(missing.begin(), missing.end(), [&](std::uint32_t k) { return no_damage(who, k); });
            if (calm) {
                std::string text = still_off(who, missing, why == Why::NotComplete);
                const bool others = !only_hidden && r.wrote && why == Why::Missing && std::any_of(r.back.begin(), r.back.end(), [&](std::uint32_t k) { return !holds(missing, k); });
                if (!on.empty()) text = on + " " + text;
                else if (others) text += " The rest of what the load lost is on again." + advice;
                else if (!left_out.empty()) text += advice;
                if (!r.placeless.empty()) text += " " + no_place_now(who, r.placeless);
                if (!r.gone.empty()) text += " " + gone_now(who, r.gone);
                news(std::move(text));
                read_at_ = -1'000'000;
                if (!only_hidden) {
                    r = {};
                    if (red) danger_ = {};
                    continue;
                }
            } else if (!on.empty()) news(on);
            std::erase_if(missing, [&](std::uint32_t k) { return !lost_place && no_damage(who, k); }); // the red text names what is really wrong
            const bool again = why == Why::Missing && !only_hidden;
            if (again || cut_short) r.next = now + 10'000; // it goes on looking, or could not do it: the character was not free
            else r = {};                      // a second try would do the same
            if (!danger_.on || red) {
                Danger d;
                d.on = true; d.blocks = false; d.who = who; d.loads = live_.loads(); d.unseen = only_unseen;
                d.text = again ? "Don't save yet. " + (missing.empty() ? name_of(who) + std::string("'s look is not complete.") : "Missing from " + std::string(name_of(who)) + "'s look: " + names(who, missing) + ".") + " Load this save again."
                               : (message.find("Don't save") == std::string::npos ? "Don't save yet. " : "") + message;
                if (d.text != danger_.text) say(d.text);
                danger_ = std::move(d);
            }
            continue;
        }
        // Right or Repaired: the lists were read just now, and the person was looked at for everything that was missing before
        if (save_.on && save_.who == who) with_missing(save_.want, nullptr, r); // something was put on meanwhile, and the save after it has this too
        const Repair done = std::exchange(r, {});
        if (red) danger_ = {};
        std::vector<std::uint32_t> on = done.asked, in; // in: only a saved outfit has these
        std::erase_if(on, [&](std::uint32_t k) { if (!only_kept(*done.want, {k})) return false; if (!holds(left_out, k)) in.push_back(k); return true; });
        std::string text;
        if (const auto at = message.find(" Save the game to keep this."); !left_out.empty() && at != std::string::npos) message.resize(at);
        if (!on.empty()) text = "Back on: " + names(who, on) + ".";
        if (!in.empty()) text += (text.empty() ? "" : " ") + std::string("Back in the saved outfit: ") + names(who, in) + ".";
        std::vector<std::uint32_t> fell = done.fell; // and what was missing of the face, the hair or the body
        for (const std::uint32_t k : done.back) add(fell, k);
        if (done.asked.empty() && done.wrote && !done.fell.empty()) text = fell.size() == 1 ? "This load had left 1 stored piece off. Ace has put it back on." : "This load had left " + std::to_string(fell.size()) + " stored pieces off. Ace has put them back on.";
        else if (done.asked.empty() && done.wrote) {
            constexpr std::string_view head = "Missing after the load: ";
            // the Keeper only knows "clothes", also for a tattoo or a watch
            if (const auto end = message.find(". Ace put "); message.starts_with(head) && end != std::string::npos && !done.back.empty()) {
                std::string what; // the parts of a face by their plain word: "eyes", not "Eyes (worn by Mandy)"
                std::vector<std::uint32_t> other;
                for (const std::uint32_t k : done.back) if (swap::group_of(who, k) != swap::Group::Face && !swap::is_core(who, k)) other.push_back(k);
                    else if (const std::string word = swap::kit_word(who, k); (", " + what + ",").find(", " + word + ",") == std::string::npos) what += (what.empty() ? "" : ", ") + word;
                if (!other.empty()) what += (what.empty() ? "" : ", ") + names(who, other);
                message.replace(head.size(), end - head.size(), what);
            }
            text = message.empty() ? "Ace has put back what the load lost." : message;
        }
        if (!text.empty() && (text != message || !left_out.empty())) text += advice;
        else if (text.empty() && !left_out.empty()) text = advice.substr(1);
        if (!done.placeless.empty()) text += (text.empty() ? "" : " ") + no_place_now(who, done.placeless);
        if (!done.gone.empty()) text += (text.empty() ? "" : " ") + gone_now(who, done.gone);
        if (!text.empty()) news(std::move(text));
        read_at_ = -1'000'000;
    }
}

// ---- "Don't save" ---------------------------------------------------------------------------------------------------------------
// It goes only when a save without the damage has been loaded. A loading screen alone proves nothing: an autosave may have
// caught the half look. It is on disk too, so a restart does not forget it.
void Session::alarm(std::string text, Who who, bool lost_rows)
{
    say("DON'T SAVE: " + text);
    danger_ = {};
    danger_.on = true;
    danger_.text = std::move(text);
    danger_.who = who;
    danger_.lost_rows = lost_rows;
    danger_.loads = live_.loads();
    if (State s; live_.calm() && live_.look_at(who, s)) danger_.bad = std::move(s);
    save_ = {};
    save_.saves = live_.save_count();
    history_->keep_danger(&danger_);
}
void Session::good_save()
{
    say("the damage is gone");
    for (auto i = history_->steps.begin(); i != history_->steps.end();) if (const Step& s = (i++)->second; s.who == danger_.who && s.is != Step::Is::Done) history_->set(s.id, Step::Is::Done);
    danger_ = {};
    history_->keep_danger(nullptr);
}
bool Session::half(const Step& step, const State& s) const
{
    const State &old = step.before.state, &want = step.after.state;
    if (same_look(s, old) || same_look(s, want)) return false;
    // outfit by outfit: only pieces of the old look, only pieces of the new one, or neither
    const auto within = [](const KitList& a, const KitList& b) { return std::all_of(a.begin(), a.end(), [&](Kit k) { return holds(b, k.id); }); };
    int olds = 0, news = 0, odd = 0;
    bool gone = false;
    const auto looks = swap::look_records(want);
    for (const auto& r : want.records) {
        const swap::Record *n = s.find(r.slot), *o = old.find(r.slot);
        if (!n || !o || print_of(o->kits) == print_of(r.kits)) continue;
        if (std::find(looks.begin(), looks.end(), r.slot) == looks.end() && print_of(n->kits) != print_of(o->kits) && print_of(n->kits) != print_of(r.kits)) continue; // the player has other clothes on
        // a piece that was only added: the old list is a part of the new one, and still nothing but the old one
        if (print_of(n->kits) == print_of(o->kits)) { ++olds; continue; }
        if (print_of(n->kits) == print_of(r.kits)) { ++news; continue; }
        const bool in_old = within(n->kits, o->kits), in_new = within(n->kits, r.kits);
        ++(in_old == in_new ? odd : in_old ? olds : news);
        gone = gone || (in_new && !within(r.kits, n->kits)) || (in_old && !in_new && !within(o->kits, n->kits));
    }
    // new pieces are in the outfits, and one that needs a place has none
    bool homeless = false;
    if (news) for (std::size_t i = 0; i < want.places.size(); ++i) if (const std::uint32_t k = want.places[i]; k && k != old.places[i] && std::find(s.places.begin(), s.places.end(), k) == s.places.end())
        homeless = homeless || std::any_of(s.records.begin(), s.records.end(), [&](const auto& r) { return holds(r.kits, k); });
    return (news && (olds || odd)) || gone || homeless;
}
void Session::judge(const State& s)
{
    danger_.checking = false;
    // Nobody knows which save it was. After a start the game loads the same save twice: only a load after that is another one
    if (danger_.unknown) { if (now_ - danger_.since > 45'000) good_save(); return; }
    const Step* cut = nullptr;
    bool old = false, now_on = false, bad = false;
    const std::uint64_t print = print_of(s);
    for (const auto& [id, x] : history_->steps) if (x.who == s.who) {
        old = old || x.print_before == print;
        now_on = now_on || x.print_after == print;
        if (x.is != Step::Is::Done) { bad = bad || (!repair_[static_cast<int>(s.who)].want && half(x, s)); cut = &x; }
    }
    if (danger_.bad && same_look(s, *danger_.bad) && !old && (!now_on || danger_.lost_rows)) bad = true;
    if (!bad) return good_save();
    const auto looks = swap::look_records(s); // without a face on the character no change can be tried on
    danger_.can_undo = cut && !danger_.lost_rows && std::find(looks.begin(), looks.end(), swap::kBaseLook) != looks.end();
    if (danger_.can_undo) {
        Here h;
        h.step = cut->id; h.mine = cut->mine; h.base = cut->base; h.has_base = true;
        here_[static_cast<int>(s.who)] = std::move(h);
    }
    danger_.text = std::string("The look in this save is broken. Don't save. Load an older save") + (danger_.can_undo ? ", or press Undo." : ".");
    danger_.bad = s;
    say("DON'T SAVE: " + danger_.text);
    history_->keep_danger(&danger_);
}

// ---- every tick -------------------------------------------------------------------------------------------------------------------
void Session::tick(std::int64_t now)
{
    now_ = now;
    live_.tick(now);
    if (!options_.disk_thread) history_->done(0);
    if (!live_.alarm().empty() && !(danger_.on && danger_.lost_rows)) alarm(live_.alarm(), live_.played().value_or(ops_.empty() ? Who::Lucia : ops_.front().who), true);
    if (danger_.on && danger_.blocks && !danger_.bad && !danger_.checking && danger_.loads == live_.loads() && now >= read_at_ + 1'000 && live_.calm())
        if (State s; live_.look_at(danger_.who, s)) { danger_.bad = std::move(s); history_->keep_danger(&danger_); }
    step_load(now);
    step_work();
    see_save(now); // before anything is written in this tick

    const bool idle = stage_ == Stage::Idle;
    if (stage_ == Stage::Prepare || stage_ == Stage::Ask || stage_ == Stage::Load) {
        const Who who = ops_.front().who;
        if (cancel_) finish(How::Failed, "Stopped. Nothing was changed.");
        else if (!live_.ready(who) || action_loads_ != live_.loads()) finish(How::Failed, (live_.why_not(who).empty() ? "A save was loaded." : live_.why_not(who)) + " Nothing was changed.");
    }
    if (stage_ == Stage::Prepare) prepare(now);
    else if (stage_ == Stage::Load) launch(now);
    else if (stage_ == Stage::Job) step_job(now);
    if (!idle && stage_ == Stage::Idle) release_due_ = true;

    step_save(now);
    step_repair(now);
    if (stage_ == Stage::Idle && !arrival_.on && release_due_) let_go_of_unused();
    if (stopping_ && stage_ == Stage::Idle && !swap_.busy() && !hash_.busy() && !out_of_place()) { loader_->release_all(); swap_.release_all(); hash_.release_all(); for (auto& r : repair_) r = {}; all_gone_ = true; }
}

// ---- for the menu ------------------------------------------------------------------------------------------------------------------
const swap::Person* Session::person_of(Who who, const State& s, bool& own) const
{
    own = false;
    const swap::Record* r = s.find(swap::kBaseLook);
    if (!r) return nullptr;
    KitList on = r->kits; // eyes with another color are still the eyes of that person
    for (Kit& k : on) if (const std::uint32_t from = index_ ? index_->made_from(k.id) : 0) k.id = from;
    const swap::Person* best = nullptr;
    int good = -1;
    const auto put_on = [&](const swap::Person& p) { // more than 0: Ace has put this one on, and the more the later
        int more = 2'000;
        for (const Step* x = history_->step(here_[static_cast<int>(who)].step); x; x = x->parent < x->id ? history_->step(x->parent) : nullptr, --more) if (x->what == p.name) return more;
        return 0;
    };
    // a story look that was put on without its sunburn, or has another skin tone now, is still that look
    KitList kits = on;
    const bool burnt = std::any_of(kits.begin(), kits.end(), [](Kit k) { return swap::is_sunburn(k.id); }), toned = std::erase_if(kits, [&](Kit k) { return is_tone(k.id); }) > 0;
    const auto whole = [&](const swap::Person& p) {
        const auto f = swap::check_face(p, kits);
        return f.ok() || (f.right_person && std::all_of(f.missing.begin(), f.missing.end(), [&](std::uint32_t k) { return swap::is_sunburn(k) ? !burnt : toned && is_tone(k); }));
    };
    const swap::Person& plain = swap::own_look(who);
    KitList own_kits = swap::kits(plain.face);
    for (const Kit k : swap::kits(plain.hair)) own_kits.push_back(k);
    for (const Kit k : on) {
        const auto h = heads_[static_cast<int>(who)].find(k.id);
        if (swap::role_of(who, k.id) == swap::Role::Head && swap::is_own(who, k.id)) own = true;
        if (h == heads_[static_cast<int>(who)].end()) continue;
        // The head says who it is: own hair, other brows or make-up change nothing about that. One head can belong to several variants: the
        // one Ace has put on, else the one with the most of its face and hair there
        for (const swap::Person* p : h->second) {
            const auto heads = swap::head_ids(*p);
            if (std::any_of(heads.begin(), heads.end(), [&](std::uint32_t x) { return !holds(on, x); })
                || std::any_of(on.begin(), on.end(), [&](Kit x) { return swap::role_of(who, x.id) == swap::Role::Head && !holds(heads, x.id); })) continue;
            const auto f = swap::check_face(*p, on, {}, swap::kFace);
            int score = put_on(*p) + (f.ok() ? 1'000 : 0);
            for (const Kit x : swap::kits(p->face)) score += 10 * holds(on, x.id);
            for (const Kit x : swap::kits(p->hair)) score += holds(on, x.id);
            // a story look of the character themselves: only when it is all there, and more than the plain own look
            if (own && (!whole(*p) || swap::check_face(*p, own_kits).ok())) continue;
            if (score > good) { good = score; best = p; }
        }
    }
    return best;
}
void Session::fill(Look& look, Who who, const State& s) const
{
    look = {};
    look.known = true;
    look.places = s.places;
    for (std::size_t i = 0; i < s.places.size(); ++i) look.free_places += !s.places[i] && !worn_place(static_cast<int>(i));
    look.person = person_of(who, s, look.own_face);
    if (look.own_face && !look.person) {
        for (const auto& [slot, k] : own_build(s)) look.own_open = look.own_open || !holds(s.find(slot)->kits, k.id);
        State with = s; // what the other character has on counts as used
        if (const int o = 1 - static_cast<int>(who); seen_ok_[o]) for (const auto& r : seen_[o].records) for (const Kit k : r.kits) with.other_uses.push_back(k.id);
        look.own_open = look.own_open || !left_behind(with, with).empty();
    }
    const auto burnt = [&](std::uint32_t slot) { const swap::Record* r = s.find(slot); return r && std::any_of(r->kits.begin(), r->kits.end(), [](Kit k) { return swap::is_sunburn(k.id); }); };
    const auto looks = swap::look_records(s);
    look.sunburn = burnt(swap::kWornRecord) || burnt(s.active) || std::any_of(looks.begin(), looks.end(), burnt);
    if (const swap::Record* base = s.find(swap::kBaseLook); look.person && base) { // by the hairstyle: many share a hair color
        KitList hair = swap::kits(look.person->hair);
        std::erase_if(hair, [&](Kit k) { return swap::role_of(who, k.id) != swap::Role::Hair; });
        const auto theirs = [&](Kit k) { return holds(base->kits, k.id); };
        const auto style = [&](Kit k) { return swap::role_of(who, k.id) == swap::Role::Hair; };
        look.face_only = hair.empty() ? std::any_of(base->kits.begin(), base->kits.end(), style) : std::none_of(hair.begin(), hair.end(), theirs); // some people have none
    }
    const Here& h = here_[static_cast<int>(who)];
    look.note = h.note;
    if (const swap::Record* base = s.find(swap::kBaseLook); look.note.empty() && base && base->readable && !base->kits.empty() && !repair_[static_cast<int>(who)].want) {
        const auto has = [&](swap::Role role) { return std::any_of(base->kits.begin(), base->kits.end(), [&](Kit k) { return swap::role_of(who, k.id) == role; }); };
        const bool head = has(swap::Role::Head), eyes = has(swap::Role::Eyes);
        if (head != eyes) look.note = std::string(head ? "The eyes of this look are" : "The face of this look is") + " missing from the save. Pick a person in People, or put " + (who == Who::Lucia ? "her" : "his") + " own look back.";
    }
    if (const auto& o = offer_[static_cast<int>(who)]) { // the game can still bring them by itself, or the player puts them on
        std::vector<std::uint32_t> off;
        for (const std::uint32_t k : o->kits) if (!in_outfits(s, k) && holds_place(s, k)) off.push_back(k);
        if (!off.empty() && only_kept(o->want, off)) look.offer = names(who, off) + (off.size() == 1 ? " was in a saved outfit when Ace saw it last. It is still stored. Put it back in?" : " were in a saved outfit when Ace saw it last. They are still stored. Put them back in?");
        else if (!off.empty()) look.offer = names(who, off) + (off.size() == 1 ? " was on when Ace saw this look last. It is still stored. Put it back on?" : " were on when Ace saw this look last. They are still stored. Put them back on?");
    }
    auto shown = swap::look_records(s);
    const swap::Record* a = s.find(s.active);
    shown.push_back(a && a->readable && !a->kits.empty() ? s.active : swap::kWornRecord); // an empty saved outfit: the game shows the worn one
    for (const Mine& m : h.mine) {
        std::uint32_t version = 0;
        for (const std::uint32_t slot : shown) if (const auto* r = s.find(slot)) for (const Kit k : r->kits) if (k.id == m.r.kit) version = k.state;
        if (version) look.on.push_back({{m.r.part, m.r.kit, m.r.slot, version == swap::kBaseState ? 0 : version, m.anyway}, version, m.custom});
    }
}
const Status& Session::status()
{
    if (!live_.calm()) {
        seen_ok_[0] = seen_ok_[1] = false;
        unread_since_[0] = unread_since_[1] = 0;
        body_who_.reset();
        look_at_all(Who::Lucia); look_at_all(Who::Jason); // only says that nothing is known
    } else if (!arrival_.on && now_ - read_at_ >= 125) { // one character at a time, then the person on screen
        const bool jump = read_at_ < 0 || now_ - read_at_ > 100'000; // right after an action, or for the first time
        read_at_ = now_;
        const auto first_time = [&](int w) { return !seen_ok_[w] && !unread_since_[w]; }; // one that can't be read waits for its turn
        if (first_time(0) || first_time(1)) read_who_ = first_time(0) ? 0 : 1;
        else if (jump) read_who_ = live_.played().value_or(Who::Lucia) == Who::Lucia ? 0 : 1;
        if (read_who_ == 2) {
            if (const auto who = live_.played(); who && live_.read_body(body_)) body_who_ = who; else body_who_.reset();
            read_who_ = live_.played() == Who::Jason ? 0 : 1;
            if (body_who_) look_at_all(*body_who_);
            // Every list can be right and she has no eyes all the same. Said once, when it stays like that
            const bool blind = body_who_ && !busy() && !danger_.on && !repair_[static_cast<int>(*body_who_)].want && seen_ok_[static_cast<int>(*body_who_)] && no_eyes(seen_[static_cast<int>(*body_who_)], body_);
            if (!blind) blind_since_ = -1;
            else if (blind_since_ == -1) blind_since_ = now_;
            else if (blind_since_ >= 0 && now_ - blind_since_ > 10'000) { blind_since_ = -2; news(why_blind(seen_[static_cast<int>(*body_who_)])); }
            return notices();
        }
        if (State s; live_.look_at(static_cast<Who>(read_who_), s)) { seen_[read_who_] = std::move(s); seen_ok_[read_who_] = true; unread_since_[read_who_] = 0; fill(status_.look[read_who_], static_cast<Who>(read_who_), seen_[read_who_]); }
        else if (!unread_since_[read_who_]) unread_since_[read_who_] = std::max<std::int64_t>(now_, 1);
        else if (now_ - unread_since_[read_who_] > 3'000) seen_ok_[read_who_] = false; // what was read long ago is no answer
        if (body_who_ != live_.played()) body_who_.reset(); // somebody else is played now
        look_at_all(static_cast<Who>(read_who_));
        read_who_ = live_.played() == static_cast<Who>(read_who_) ? 2 : 1 - read_who_;
    }
    return notices();
}
// Eyes without a storage place are gone after every load: a new start of the game brings nothing back then
std::string Session::why_blind(const State& s) const
{
    if (const swap::Record* base = s.find(swap::kBaseLook)) for (const Kit k : base->kits)
        if (swap::role_of(s.who, k.id) == swap::Role::Eyes && !holds_place(s, k.id) && !needs_no_place(s.who, k.id))
            return std::string("The eyes are in the look, but not on screen, and they have no storage place. Pick a person in People, or put ") + (s.who == Who::Lucia ? "her" : "his") + " own look back. Then save the game.";
    return std::string("The eyes are in the look, but not on screen. ") + kStartAgain;
}
const Status& Session::notices()
{
    const auto who = live_.played();
    status_.playing = live_.calm() ? who : std::nullopt;
    if (!live_.calm()) seen_ok_[0] = seen_ok_[1] = false;
    for (int w = 0; w < 2; ++w) if (!seen_ok_[w]) status_.look[w] = {};
    status_.why_not = who ? why_not(*who, false) : live_.why_not(Who::Lucia);
    status_.ready = status_.why_not.empty();
    status_.can_undo = false;
    status_.undo_what.clear();
    if (who) if (const Here& h = here_[static_cast<int>(*who)]; h.undo && why_not(*who, true).empty()) if (const Step* s = history_->step(h.step)) { status_.can_undo = true; status_.undo_what = s->what; }
    const bool waits_for_more = arrival_.on && arrival_.gap;
    status_.only_undo = danger_.on && danger_.blocks;
    status_.dont_save = danger_.on ? danger_.checking ? "Ace is looking at the save you loaded. Don't save until it has finished." : danger_.text : "";
    for (int w = 0; w < 2; ++w) if (repair_[w].want && who && static_cast<int>(*who) != w && seen_ok_[w]) // only the one who is played can be changed
        status_.look[w].note = std::string("The load lost some of ") + name_of(static_cast<Who>(w)) + "'s pieces. Play as " + name_of(static_cast<Who>(w)) + " and Ace puts them back.";
    status_.wait = waits_for_more ? "Wait a moment before saving. The game is still loading some pieces." : repair_[0].keeper || repair_[1].keeper ? "Wait a moment before saving. Ace is putting back what the load lost." : "";
    if (!waits_for_more) for (int w = 0; w < 2; ++w) if (const Repair& r = repair_[w]; r.keeper && r.held_up && std::any_of(r.of.begin(), r.of.end(), [&](std::uint32_t k) { return !no_damage(static_cast<Who>(w), k); }))
        status_.wait = std::string("Don't save yet. The load lost some of ") + name_of(static_cast<Who>(w)) + "'s pieces, and Ace can't check them just now.";
    for (int w = 0; w < 2; ++w) if (repair_[w].keeper && repair_[w].keeper->out() && !waits_for_more) {
        const std::string name = name_of(static_cast<Who>(w));
        status_.wait = who && static_cast<int>(*who) != w ? "Don't save yet. Play as " + name + " again: Ace is not done putting back what " + name + " lost." : "Don't save yet. Ace is putting back what the load lost.";
        return status_;
    }
    if (!hold_.empty() && !waits_for_more && (repair_[0].want || repair_[1].want)) status_.wait = "Don't save yet. The load lost some pieces, and Ace may not put them back while another plugin is running.";
    return status_;
}

Places Session::places_needed(Who who, std::vector<Pick> pieces)
{
    Places r;
    if (pieces.empty() || !seen_ok_[static_cast<int>(who)] || arrival_.on) return r;
    for (Pick& p : pieces) if (ask_game(who, p); !p.ok()) { r.problem = p.problem; return r; }
    if (pieces[0].person) return places_needed(who, pieces[0].person->id, swap::kFace);
    Op op{.kind = Op::Kind::PutOn, .who = who, .picks = pieces, .bare = pieces.size() == 1 && pieces[0].entry.part == hash::Part::Piece && !pieces[0].entry.slot && !pieces[0].custom};
    State s = seen_[static_cast<int>(who)];
    if (seen_ok_[1 - static_cast<int>(who)]) for (const auto& x : seen_[1 - static_cast<int>(who)].records) for (const Kit k : x.kits) s.other_uses.push_back(k.id);
    for (const std::uint32_t k : reserved(s)) s.other_uses.push_back(k);
    const Prepared p = plan(op, s);
    for (std::size_t i = 0; i < s.places.size(); ++i) r.free += !s.places[i] && !worn_place(static_cast<int>(i));
    r.known = p.can != Prepared::Can::No;
    r.problem = p.can == Prepared::Can::No ? p.problem : "";
    r.more = p.needed;
    for (const std::uint32_t k : p.lost) if (std::find(s.places.begin(), s.places.end(), k) == s.places.end() && hash::place_need(index_, table_, who, k) != hash::Need::No && r.more >= r.free) ++r.more; // no room for it
    return r;
}
Places Session::places_needed(Who who, const std::string& id, int parts, bool keep_own_skin, bool no_sunburn)
{
    Places r;
    if (!seen_ok_[static_cast<int>(who)] || arrival_.on) return r;
    State s = seen_[static_cast<int>(who)];
    if (seen_ok_[1 - static_cast<int>(who)]) for (const auto& x : seen_[1 - static_cast<int>(who)].records) for (const Kit k : x.kits) s.other_uses.push_back(k.id);
    for (const std::uint32_t k : reserved(s)) s.other_uses.push_back(k);
    swap::Request q;
    bool covered = false, later = false;
    const swap::Plan p = plan_look(s, {.kind = Op::Kind::Person, .who = who, .person = id, .parts = parts, .keep_skin = keep_own_skin, .no_sunburn = no_sunburn}, q, covered, later);
    for (std::size_t i = 0; i < s.places.size(); ++i) r.free += !s.places[i] && !worn_place(static_cast<int>(i));
    r.known = p.status == swap::Status::Ready || p.status == swap::Status::NothingToDo || p.status == swap::Status::NotEnoughRoom;
    if (p.status != swap::Status::Ready && p.status != swap::Status::NothingToDo) r.problem = p.problem;
    for (const auto& x : p.store) r.more += !x.was; // the others take the place of a piece that goes
    r.more += static_cast<int>(p.will_not_stay.size());
    return r;
}
int Session::room(const State& s) const // storage places that new pieces could have
{
    const int o = 1 - static_cast<int>(s.who);
    State roomy = s;
    if (seen_ok_[o]) for (const auto& x : seen_[o].records) for (const Kit y : x.kits) roomy.other_uses.push_back(y.id);
    for (const std::uint32_t y : reserved(s)) roomy.other_uses.push_back(y);
    (void)give_up_leftovers(roomy);
    int n = 0;
    for (std::size_t i = 0; i < roomy.places.size(); ++i) n += !roomy.places[i] && !worn_place(static_cast<int>(i));
    return n;
}
Can Session::can_go_on(Who who, std::uint32_t id)
{
    const int w = static_cast<int>(who);
    const auto no = [](std::string why) { return Can{false, false, true, std::move(why)}; };
    Known& k = can_[w][id];
    if (!k.made) {
        k.made = true;
        k.pick = under_->pieces.pick(who, id);
        k.problem = k.pick.problem;
        k.loads = can_bring(who, id);
        k.again = under_->worn_place(id) >= 0;
        k.need = !k.again && hash::place_need(index_, table_, who, id) != hash::Need::No;
        k.must = hash::must_stay(k.pick.entry);
    }
    if (!seen_ok_[w] || arrival_.on) return no(!k.problem.empty() ? k.problem : why_not(who, false).empty() ? "Wait a moment. Ace is reading the outfits." : why_not(who, false));
    const State& s = seen_[w];
    Can c;
    for (const std::uint32_t slot : look_and_worn(s)) if (const swap::Record* r = slot == swap::kWornRecord ? shown_outfit(s) : s.find(slot)) if (const auto on = std::find_if(r->kits.begin(), r->kits.end(), [&](Kit x) { return x.id == id; }); on != r->kits.end() && !c.on) { c.on = true; c.version = on->state; }
    if (!k.problem.empty()) { // his or her own head: it can't go on by itself, and it is on
        if (!c.on) return no(k.problem);
        c.why = "This is on.";
        return c;
    }
    if (!k.loads || k.pick.ask_game) { // only the running game can say, and not every frame
        if (now_ - k.asked > 2'000) {
            k.asked = now_;
            k.is_here = c.on || here(id);
            if (k.pick.ask_game && k.is_here) {
                Pick now = k.pick;
                under_->pieces.place(who, now, layer_in_game(id));
                k.says = now.problem;
                if (now.ok()) k.pick = std::move(now); // else it is asked again: a reading can fail
            }
        }
        if (!k.loads && !k.is_here) return no("Ace can't put this on. It knows no way to load it.");
        if (k.pick.ask_game) return no(k.says.empty() ? "The game has not loaded this, so Ace can't tell where it goes." : k.says);
        k.must = hash::must_stay(k.pick.entry);
    }
    if (!c.on && is_worn(s, id) && body_who_ == who && holds(body_, id)) { c.on = c.again = true; c.version = std::find_if(body_.begin(), body_.end(), [&](Kit x) { return x.id == id; })->state; }
    if (c.on) { c.why = "This is on."; return c; }
    c.again = k.again;
    if (k.need && !holds_place(s, id)) {
        if (free_at_[w] != now_) { free_at_[w] = now_; free_[w] = room(s); }
        c.stays = free_[w] > 0;
        if (!c.stays && (k.must || k.pick.person)) return no("No storage place is free. Without one it would be gone after the next load.");
    }
    if (std::string why = why_not(who, false); !why.empty()) return no(std::move(why));
    c.now = true;
    return c;
}
std::vector<hash::Remembered> Session::kept(Who who) const
{
    std::vector<hash::Remembered> l;
    const int w = static_cast<int>(who);
    if (seen_ok_[w]) for (const Mine& m : mine_on(here_[w], seen_[w])) l.push_back(m.r);
    else for (const Mine& m : here_[w].mine) l.push_back(m.r);
    return l;
}

} // namespace ace::actions

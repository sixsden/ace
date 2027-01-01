#include "ace/maker/steps.hpp"
#include <algorithm>
#include <utility>

namespace ace::maker {
using actions::Pick; using swap::KitList; using swap::State;
namespace {
bool holds(const KitList& l, uint32_t id) { return std::any_of(l.begin(), l.end(), [&](swap::Kit k) { return k.id == id; }); }
bool bare(const std::vector<Pick>& l) { return l.size() == 1 && l[0].entry.part == hash::Part::Piece && !l[0].entry.slot && !l[0].custom; } // as Session::put_on with one piece
// why a look can't be made for Undo. "My patterns" could not do it either as long as the piece keeps its place
std::string cant_undo(const Count& n)
{
    if (n.text.find("no second copy") != std::string::npos) return "Undo can't bring your own look back. The piece itself keeps its storage place: another outfit uses it, or it was there before.";
    return "Undo can't make the piece from before again. " + n.text;
}
actions::Reply working() { return {actions::How::Working, "One moment...", {}}; }
} // namespace

// Made pieces that `by` takes off. places: how many of them no other outfit uses, so that their places can be used again
std::vector<uint32_t> Steps::replaced(Who who, const std::vector<hash::Entry>& by, bool bare, int& places)
{
    std::vector<uint32_t> out;
    places = 0;
    State s;
    if (by.empty() || !session_.read(who, s)) return out;
    const swap::Record* worn = s.find(s.active);
    if (!worn || (worn->readable && worn->kits.empty())) worn = s.find(swap::kWornRecord);
    KitList after;
    const auto kept = session_.kept(who);
    if (!worn || !worn->readable || !hash::worn(table_, who, worn->kits, by, kept, bare, after)) return out;
    // Pieces without a slot of their own push each other out only by kind (Session: "take the old one off first")
    const auto item = [&](uint32_t id) { const auto n = index_.find(id); return n < 0 ? items::Item{} : index_.at(static_cast<uint32_t>(n)); };
    const auto same_kind = [&](uint32_t id) {
        return std::any_of(kept.begin(), kept.end(), [&](const hash::Remembered& r) { return r.kit == id && r.part == hash::Part::Piece && !r.slot; })
            && std::any_of(by.begin(), by.end(), [&](const hash::Entry& e) { const items::Item a = item(e.kit), b = item(id); return e.part == hash::Part::Piece && !e.slot && a.id && b.id && a.kind == b.kind && a.slot == b.slot; });
    };
    for (const Made& m : maker_.made(who)) if (!swap::is_core(who, m.id) /* nobody goes without eyes in between */ && holds(worn->kits, m.id) && (!holds(after, m.id) || same_kind(m.id))) {
        out.push_back(m.id);
        places += std::all_of(s.records.begin(), s.records.end(), [&](const swap::Record& r) { return r.readable && (r.slot == worn->slot || r.slot == swap::kWornRecord || !holds(r.kits, m.id)); });
    }
    return out;
}
actions::Reply Steps::start(Who who)
{
    if (busy() || maker_.busy()) return no("One moment. Ace is still busy with the last thing.");
    session_.work_begins(who, [this] { return busy(); }); // a save from now on until the end is no look of the player's
    told_ = true;
    who_ = who; choices_.clear(); picks_.clear(); off_.clear(); off_done_ = own_off_ = false; version_ = 0;
    loads_ = session_.game().loads();
    had_.clear();
    for (const Made& m : maker_.made(who)) had_.push_back(m.id);
    return working();
}
Count Steps::count(Who who, const std::vector<Choice>& choices)
{
    std::vector<uint32_t> off;
    return count(who, choices, off);
}
Count Steps::count(Who who, const std::vector<Choice>& choices, std::vector<uint32_t>& off)
{
    Count n = maker_.count(who, choices);
    off.clear();
    if (n.ok || n.needed <= n.free || std::any_of(n.lines.begin(), n.lines.end(), [](const Line& l) { return !l.why.empty(); })) return n;
    // only the places are short: the look that is on now can give its own
    std::vector<hash::Entry> by;
    for (const Choice& c : choices) if (const Pick p = session_.pick(who, c.original); p.ok()) by.push_back(p.entry);
    int places = 0;
    off = replaced(who, by, by.size() == 1, places); // as put_on() will do it
    if (n.needed > n.free + places) {
        off.clear();
        if (std::any_of(choices.begin(), choices.end(), [](const Choice& c) { return c.picture; })) n.text += " The eyes that are on keep their place until the new ones are on.";
        return n;
    }
    n.ok = true;
    n.text = n.needed == 1 ? "This uses the storage place of the look that is on now." : "This uses " + std::to_string(n.needed) + " storage places, also those of the looks that are on now.";
    return n;
}
actions::Reply Steps::look(Who who, std::vector<Choice> choices, uint32_t version)
{
    if (const actions::Reply r = start(who); r.how == actions::How::Failed) return r;
    if (session_.busy()) return no("One moment. Ace is still busy with the last thing.");
    if (const Count n = count(who, choices, off_); !n.ok) return no(n.text + " Nothing was changed.");
    choices_ = std::move(choices);
    version_ = version;
    go(off_.empty() ? Stage::Make : Stage::Off);
    return reply_;
}
actions::Reply Steps::put_on(Who who, std::vector<Pick> picks)
{
    if (const actions::Reply r = start(who); r.how == actions::How::Failed) return r;
    // The Session does not know that a made piece gives its place back. Only when places are short it has to be done before, and is a step of its own
    if (const actions::Places p = session_.places_needed(who, picks); p.more > p.free) {
        std::vector<hash::Entry> by;
        for (const Pick& k : picks) by.push_back(k.entry);
        int places = 0;
        off_ = replaced(who, by, bare(picks), places);
        if (!places) off_.clear();
    }
    picks_ = std::move(picks);
    go(off_.empty() ? Stage::On : Stage::Off);
    return reply_;
}
actions::Reply Steps::take_off(Who who, std::vector<uint32_t> kits)
{
    if (const actions::Reply r = start(who); r.how == actions::How::Failed) return r;
    reply_ = session_.take_off(who, std::move(kits));
    if (reply_.how != actions::How::Failed) stage_ = Stage::On;
    return reply_;
}
// Nobody in the game wears a made piece, so what the look before had is made again first
actions::Reply Steps::undo(Who who)
{
    if (const actions::Reply r = start(who); r.how == actions::How::Failed) return r;
    for (const uint32_t k : session_.undo_needs(who)) if (const auto c = maker_.choice_of(k)) choices_.push_back(*c);
    if (!choices_.empty()) if (const Count n = maker_.count(who, choices_); !n.ok) {
        // "Own look" or an outfit code has put the piece itself on, with a storage place. It gives that back when it comes off
        off_ = in_its_place(who);
        if (off_.empty()) return no(cant_undo(n) + " Nothing was changed.");
        go(Stage::Own);
        return reply_;
    }
    go(Stage::Undo);
    return reply_;
}
std::vector<uint32_t> Steps::in_its_place(Who who) const
{
    std::vector<uint32_t> out;
    const auto wearing = session_.wearing(who);
    for (const Choice& c : choices_) for (const actions::Piece& p : wearing.pieces) if (!swap::is_core(who, p.kit.id) && p.kit.id == c.original && p.place >= 0 && std::find(out.begin(), out.end(), c.original) == out.end()) out.push_back(c.original);
    return out;
}
void Steps::go(Stage stage)
{
    stage_ = stage;
    reply_ = working();
    actions::Reply r = reply_;
    const auto make = [&] { const auto m = maker_.make(who_, choices_); r.how = m.how == maker::How::Failed ? actions::How::Failed : actions::How::Working; r.text = m.text; };
    switch (stage) {
    case Stage::Off: case Stage::Own: r = session_.take_off(who_, off_); break;
    case Stage::Make: make(); break;
    case Stage::Undo: case Stage::Back: if (!choices_.empty()) make(); else r = session_.undo(who_, own_off_); break; // own_off_: that was only for this, one Undo takes back both
    case Stage::On: r = session_.put_on(who_, picks_, bare(picks_)); break;
    default: return;
    }
    if (r.how == actions::How::Failed) failed(std::move(r.text));
}
std::vector<uint32_t> Steps::idle(Who who)
{
    auto l = maker_.unused(who);
    const auto wanted = session_.wanted_back(who);
    std::erase_if(l, [&](uint32_t k) { return std::find(wanted.begin(), wanted.end(), k) != wanted.end(); });
    return l;
}
// Empties the places of made pieces that nobody uses any more
void Steps::clean(bool all)
{
    auto l = idle(who_);
    if (!all) std::erase_if(l, [&](uint32_t k) { return std::find(had_.begin(), had_.end(), k) != had_.end(); });
    if (!l.empty()) (void)maker_.remove(who_, l);
}
void Steps::done(actions::Reply r)
{
    reply_ = std::move(r);
    stage_ = Stage::Clean;
    clean(reply_.how == actions::How::Done);
}
void Steps::failed(std::string why)
{
    if (stage_ == Stage::Back) return done({actions::How::Failed, reply_.text + " What was on before could not be put back: " + why, {}});
    if (own_off_) off_done_ = true; // the piece itself goes on again
    own_off_ = false;
    if (!off_done_) return done({actions::How::Failed, std::move(why), {}});
    // what came off for this goes on again
    off_done_ = false;
    clean(false);
    choices_.clear();
    picks_.clear();
    reply_ = {actions::How::Working, std::move(why), {}};
    stage_ = Stage::Back;
}
void Steps::tick()
{
    if (!busy() || session_.busy() || maker_.busy()) return;
    if (session_.game().loads() != loads_) {
        stage_ = Stage::Idle;
        reply_ = {actions::How::Failed, "A save was loaded in between, so Ace stopped.", {}};
        return;
    }
    const actions::Reply s = session_.reply();
    const auto& m = maker_.reply();
    switch (stage_) {
    case Stage::Off:
        if (s.how != actions::How::Done) return failed(s.text);
        off_done_ = true;
        clean();
        stage_ = Stage::Free;
        return;
    case Stage::Free: return go(choices_.empty() ? Stage::On : Stage::Make);
    case Stage::Own:
        if (s.how != actions::How::Done) return failed(s.text);
        own_off_ = true;
        stage_ = Stage::OwnFree;
        return;
    case Stage::OwnFree: // a saved outfit can need the place as well
        if (const Count n = maker_.count(who_, choices_); !n.ok) return failed(cant_undo(n) + " What was on is on again.");
        return go(Stage::Undo);
    case Stage::Make:
        if (m.how != maker::How::Done) return failed(m.text);
        for (const uint32_t id : m.ids) picks_.push_back(session_.pick(who_, id, version_));
        return go(Stage::On);
    case Stage::On:
        if (s.how != actions::How::Done) return failed(s.text);
        return done(s);
    case Stage::Undo:
        if (!choices_.empty()) { // that was the making
            if (m.how != maker::How::Done) return failed(m.text);
            choices_.clear();
            return go(Stage::Undo);
        }
        if (s.how != actions::How::Done) return failed(s.text); // also a "no": then what came off for this goes on again
        return done(s);
    case Stage::Back: {
        const std::string why = reply_.text;
        // the first time here nothing of this has begun
        if (picks_.empty() && choices_.empty()) {
            for (const uint32_t k : session_.undo_needs(who_)) if (const auto c = maker_.choice_of(k)) choices_.push_back(*c);
            picks_.push_back({}); // begun
            go(Stage::Back);
            if (stage_ == Stage::Back) reply_.text = why;
            return;
        }
        if (!choices_.empty()) {
            if (m.how != maker::How::Done) return failed(m.text);
            choices_.clear();
            go(Stage::Back);
            if (stage_ == Stage::Back) reply_.text = why;
            return;
        }
        if (s.how != actions::How::Done) return failed(s.text);
        return done({actions::How::Failed, why, {}});
    }
    case Stage::Clean: stage_ = Stage::Idle; return;
    default: return;
    }
}
} // namespace ace::maker

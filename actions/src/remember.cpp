// What Ace remembers of a save: the one place where a look is written down.
//
// Every save is noted as it was, for both characters. It counts as a finished look only when it stood still: no work was going on, or it is
// the look from before that work or the one after it. Anything else is an open note, with the pieces that were on their way. An open note never
// decides by itself after a load (Session::match): a damaged load of a good save can look exactly the same.
// `asked` is the one in between: nothing was going on, only Ace's question "Put them back on?" had no answer. What was off then was off, so after a
// load that look counts like a finished one, and the question comes again.
#include "ops.hpp"

namespace ace::actions {

// Someone (maker/steps) does several actions for one click. The look before the first and after the last are the player's, the ones between are not
void Session::work_begins(Who who, std::function<bool()> goes_on)
{
    if (goes_on) others_work_ = std::move(goes_on);
    if (work_.on) return;
    work_ = {.on = true, .who = who};
    work_.read = live_.calm() && live_.look_at(who, work_.before);
}
void Session::others_done() { others_work_ = {}; }

// After the work: which of the saves in the middle of it have the look that is on now?
void Session::step_work()
{
    if (!work_.on || busy() || (others_work_ && others_work_())) return;
    State now, other;
    if (!work_.marks.empty()) {
        if (!live_.calm() || !live_.look_at(work_.who, now) || !live_.look_at(work_.who == Who::Lucia ? Who::Jason : Who::Lucia, other)) return; // in a moment
        const std::vector<int> ids = std::exchange(work_.marks, {});
        const auto alike = [](const State& a, const State& b) { return print_of(screen_lists(a)) == print_of(screen_lists(b)); }; // a new piece that only has its place yet changes nothing for the eye
        bool half = false;
        work_.on = false;
        const int step = here_[static_cast<int>(work_.who)].step;
        for (const int id : ids) if (const auto* m = history_->mark(id)) {
            if (same_look(m->seen, now) && !open_look(now, nullptr)) { history_->drop_mark(id); remember(now, other); continue; }
            half = half || (work_.read && !alike(m->seen, work_.before) && !alike(m->seen, now));
            History::Mark x = *m;
            for (const std::uint32_t slot : {swap::kBaseLook, shown_outfit(now) ? shown_outfit(now)->slot : swap::kWornRecord}) if (const auto* r = now.find(slot)) for (const Kit k : r->kits) if (!shown(x.seen, k.id)) add(x.off, k.id);
            if (x.step && !history_->step(x.step)) x.step = step; // two steps have become one
            if (x.off != m->off || x.step != m->step) history_->keep_mark(std::move(x), id);
        }
        if (half) news("The game saved in the middle of this change. Save once more.");
    }
    work_ = {};
}

// Something is missing in this look that is meant to be there, or in the middle of an action a made piece lies in a place and nobody wears it: Ace
// has just made it, or is about to empty its place. When nothing is going on the same is a finished look: the player has taken that piece off, and
// its place stays filled until it is needed. `waiting`: what is stored and not on, with the outfit it belongs into. `asked`: only a question is open
bool Session::open_look(const State& s, std::vector<std::pair<std::uint32_t, Kit>>* waiting, bool* asked) const
{
    const int w = static_cast<int>(s.who);
    bool open = false;
    const auto lacks = [&](const State& want, const std::vector<std::uint32_t>& kits) {
        for (const auto& r : want.records) for (const Kit k : r.kits) if (const auto* is = s.find(r.slot); is && holds(kits, k.id) && !holds(is->kits, k.id)) {
            open = true;
            if (waiting && holds_place(s, k.id) && !in_outfits(s, k.id) && std::find(waiting->begin(), waiting->end(), std::pair{r.slot, k}) == waiting->end()) waiting->push_back({r.slot, k});
        }
    };
    if (const auto& o = offer_[w]) {
        std::vector<std::uint32_t> still; // the question is open: nobody has said that these stay off
        for (const std::uint32_t k : o->kits) if (!in_outfits(s, k) && holds_place(s, k)) still.push_back(k);
        lacks(o->want, still);
    }
    const bool question = std::exchange(open, false);
    if (const Repair& r = repair_[w]; r.want) {
        lacks(*r.want, r.of);
        for (std::size_t i = 0; i < s.places.size(); ++i) open = open || (r.want->places[i] && holds(r.of, r.want->places[i]) && !holds_place(s, r.want->places[i]));
    }
    if (work_.on && work_.who == s.who) for (std::size_t i = 0; i < s.places.size(); ++i) if (const std::uint32_t k = s.places[i]; k && !worn_place(static_cast<int>(i)) && table_.is_made(k) && !in_outfits(s, k)) open = true;
    if (asked) *asked = question && !open;
    return open || question;
}

void Session::remember(const State& s, const State& other, bool said)
{
    const int w = static_cast<int>(s.who);
    const Here& h = here_[w];
    if (!h.note.empty() || (danger_.on && danger_.blocks)) return; // Ace does not know this look, or it is a broken one
    // also when Ace has done nothing yet: later that save must not be taken for a look of Ace's with the clothes off.
    // And when there is nothing to undo here: a later load of this save can lose something all the same
    History::Mark m{0, h.step, s.who, print_of(other), 0, s, !h.undo, {}};
    m.open = open_look(s, &m.waiting, &m.asked) && !said; // said: the player has just answered that it is right like this
    const bool between = !said && work_.on && work_.who == s.who && !(work_.read && same_look(work_.before, s));
    m.asked = m.asked && m.open && !between;
    if (between) {
        m.open = true;
        if (const swap::Record* was = work_.read ? shown_outfit(work_.before) : nullptr) for (const swap::Record* r : {std::as_const(work_.before).find(swap::kBaseLook), was}) if (r) for (const Kit k : r->kits) if (!shown(s, k.id)) add(m.off, k.id);
    }
    if (const Step* x = history_->step(h.step); x && h.undo && !m.open) history_->set(x->id, x->is, true);
    say(std::string("a save with ") + name_of(s.who) + (!m.open ? ": noted" : between ? ": in the middle of something" : m.asked ? ": noted, with a question open" : ": not whole yet"));
    const int id = history_->keep_mark(std::move(m));
    if (between) work_.marks.push_back(id);
}

// A picture of every save, for both. First of all in the tick: Ace writes nothing while the game is saving, so what is there now is what the
// save holds. The number of saves can go up a moment after the save has ended: then it is what was there at the end of it
void Session::see_save(std::int64_t now)
{
    if (!live_.calm() || arrival_.on || loads_ != live_.loads()) { was_saving_ = false; picture_at_ = -1; return; }
    const int count = live_.save_count();
    const bool saving = live_.saving();
    if (last_saves_ < 0 || count < last_saves_) last_saves_ = count;
    const auto read = [&] { return live_.look_at(Who::Lucia, picture_[0]) && live_.look_at(Who::Jason, picture_[1]); };
    if (count != last_saves_) {
        const bool from_then = !saving && !was_saving_ && picture_at_ >= 0 && now - picture_at_ < 5'000;
        if (!from_then && !read()) { if (now - missed_since_ < 5'000 || missed_since_ < 0) { if (missed_since_ < 0) missed_since_ = now; return; } say("a save was not seen: " + live_.trouble()); }
        else { remember(picture_[0], picture_[1]); remember(picture_[1], picture_[0]); }
        last_saves_ = count;
        picture_at_ = missed_since_ = -1;
        noted_ = saving;
    } else if (was_saving_ && !saving) { if (!noted_ && read()) picture_at_ = now; noted_ = false; }
    was_saving_ = saving;
}

} // namespace ace::actions

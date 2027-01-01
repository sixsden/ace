#include "ace/maker/maker.hpp"
#include "ace/maker/irises.hpp"
#include "complete.hpp"
#include "copier.hpp"
#include "text.hpp"
#include <algorithm>
#include <fstream>
#include <mutex>
#include <sstream>

namespace ace::maker {
using swap::Kit; using swap::KitList; using swap::State;
namespace {
constexpr int64_t kOnePerson = 8'000, kLongest = 60'000; // ms
constexpr std::size_t kMostWearers = 24, kMost = 20;
bool holds(const State& s, uint32_t id) { return std::any_of(s.records.begin(), s.records.end(), [&](const auto& r) { return std::any_of(r.kits.begin(), r.kits.end(), [&](Kit k) { return k.id == id; }); }); }
bool holds(const std::vector<uint32_t>& l, uint32_t id) { return std::find(l.begin(), l.end(), id) != l.end(); }
int place_of(const State& s, uint32_t id) { const auto i = std::find(s.places.begin(), s.places.end(), id); return i == s.places.end() ? -1 : static_cast<int>(i - s.places.begin()); }
int free_places(const State& s) { return static_cast<int>(std::count(s.places.begin() + 2, s.places.begin() + 22, 0u)); }
Who other(Who w) { return w == Who::Jason ? Who::Lucia : Who::Jason; }
bool same(const Choice& a, const Choice& b) { return a.test == b.test && a.original == b.original && a.pattern == b.pattern && a.palette == b.palette && a.picture == b.picture && (!a.palette || a.numbers == b.numbers); }
uint64_t iris_of(const Piece& p) { const Version* v = version(p, kEyesBase); return v ? v->files[1] : 0; }
std::string places(int n) { return std::to_string(n) + (n == 1 ? " storage place" : " storage places"); }
constexpr const char* kNothing = " Nothing was changed.";
} // namespace

Maker::Maker(live::Natives& natives, live::Live& live, Engine& engine, Options options) : live_(live), options_(std::move(options)), look_(std::make_unique<LastLook>(natives)),
    copier_(std::make_unique<Copier>(*look_, live, engine, options_.whole_copies, [this](const std::string& s) { say(s); }))
{
    read_book();
}
Maker::~Maker() { let_go(); }
bool Maker::blocked() const { return copier_->blocked(); }
void Maker::let_go()
{
    for (const auto& l : loading_) if (l.request) try { live_.release(l.request); } catch (...) {}
    loading_.clear(); asked_.clear();
}
void Maker::finish(How how, std::string text)
{
    let_go();
    stage_ = Stage::Idle;
    say(std::string("maker: ") + (how == How::Done ? "done: " : "failed: ") + text);
    reply_ = {how, std::move(text), how == How::Done ? ids_ : std::vector<uint32_t>{}};
}
void Maker::broken(std::string text) { dont_save_ = text; finish(How::Failed, std::move(text)); } // the line "running" stays in the file

// ---- the file --------------------------------------------------------------------------------------------------------
// Two files with the same lines. Once its place is empty nothing but a line in here says what a piece was made from, and Undo needs that
std::filesystem::path Maker::book(int n) const { return options_.folder / (options_.files + (n ? "-made-copy.txt" : "-made.txt")); }
void Maker::read_book()
{
    if (options_.folder.empty()) return;
    bool new_ones = false;
    for (int n = 0; n < 2; ++n) if (!lines_[n]) { lines_[n] = read_book(book(n)); new_ones = new_ones || lines_[n]; }
    if (!new_ones || !lines_[0] || !lines_[1]) return;
    if (*lines_[0] != *lines_[1]) not_the_same_ = true;
    if (not_the_same_ || !note_.empty() || *lines_[0] < book_.size()) (void)write_book({}); // the note is said once, not at every start. And what was made while a file could not be read
}
std::optional<std::size_t> Maker::read_book(const std::filesystem::path& file)
{
    std::error_code e;
    const bool there = std::filesystem::exists(file, e) || e;
    std::ifstream f(file);
    const auto held = [&] { if (!read_at_) say("maker: " + file.filename().string() + " can't be read now. It is left alone, and tried again"); return std::nullopt; };
    if (!f && there) return held();
    std::size_t good = 0;
    for (std::string line; std::getline(f, line);) {
        std::istringstream in(line);
        std::string word;
        in >> word;
        if (word == "running") { note_ = "The game ended while Ace was making a new piece."; say("maker: the last run ended in the middle: " + line); continue; }
        if (word != "piece") continue;
        uint32_t id = 0, n[3]{}, test = 0;
        Choice c;
        in >> std::hex >> id >> c.original >> c.pattern >> c.palette >> std::dec >> n[0] >> n[1] >> n[2] >> std::hex >> c.lender >> test;
        c.test = static_cast<uint8_t>(test);
        for (std::size_t i = 0; i < 3; ++i) c.numbers[i] = static_cast<uint8_t>(n[i]);
        const bool read = !in.fail();
        if (read && !in.eof() && !(in >> std::ws).eof()) in >> c.picture; // only eyes have it. An older Ace sees a piece without anything new there, and leaves the line out
        if (read && !in.fail() && id && id == id_of(c) && std::all_of(n, n + 3, [](uint32_t x) { return x < 256; })) remember(id, c), ++good; // the number proves the line: a damaged one is left out
        else say("maker: a line that makes no sense was left out: " + line.substr(0, 100));
    }
    if (f.bad()) return held();
    return good;
}
bool Maker::write_book(const std::string& running)
{
    if (options_.folder.empty()) return true;
    std::error_code e;
    std::filesystem::create_directories(options_.folder, e);
    bool good = true;
    for (int n = 0; n < 2; ++n) if (!lines_[n]) lines_[n] = read_book(book(n)); // first of all what is in there: it may be nowhere else
    const auto part = options_.folder / (options_.files + "-made.new");
    for (int n = 0; n < 2; ++n) good = lines_[n] && write_book(book(n), part, n ? std::string{} : running) && good; // one after the other: one of them is whole at any moment
    return good;
}
bool Maker::write_book(const std::filesystem::path& to, const std::filesystem::path& part, const std::string& running)
{
    std::error_code e;
    {
        std::ofstream f(part, std::ios::trunc);
        f << "What Ace has made. Keep this file and its copy: Undo needs them.\n";
        for (auto& [id, c] : book_) f << "piece " << hex(id) << " " << hex(c.original) << " " << hex(c.pattern) << " " << hex(c.palette) << " " << int{c.numbers[0]} << " " << int{c.numbers[1]} << " " << int{c.numbers[2]} << " " << hex(c.lender) << " " << int{c.test} << (c.picture ? " " + hex(c.picture, 16) : "") << "\n";
        if (!running.empty()) f << "running" << running << "\n";
        f.flush();
        if (!f) { say("maker: the file with the new pieces can't be written"); return false; }
    }
    std::filesystem::rename(part, to, e);
    if (e) say("maker: the file with the new pieces can't be written: " + e.message());
    return !e;
}
std::optional<Choice> Maker::choice_of(uint32_t id) const { std::shared_lock l(lock_); const auto i = book_.find(id); return i == book_.end() ? std::nullopt : std::optional(i->second); }

void Maker::learn(const Choice& c)
{
    if (const uint32_t id = id_of(c); id && !choice_of(id) && !(options_.of_the_game && options_.of_the_game(id))) remember(id, c);
}
void Maker::remember(uint32_t id, const Choice& c) { strange_.erase(id); std::unique_lock l(lock_); book_[id] = c; }

// The number is made from the original and what stands in the piece. So trying all originals finds the right one, without the file
std::optional<Choice> Maker::find_out(uint32_t id, uint32_t pattern, uint32_t palette, std::array<uint8_t, 3> numbers, uint64_t picture)
{
    if (auto c = choice_of(id)) return c;
    if (strange_.contains(id) || !options_.originals || (options_.of_the_game && options_.of_the_game(id))) return {};
    std::optional<Choice> found;
    options_.originals([&](uint32_t original) {
        if (iris(picture)) { if (const Choice c{.original = original, .picture = picture}; id_of(c) == id) found = c; return found.has_value(); }
        for (const Choice& c : {Choice{original, pattern}, Choice{original, 0, palette, numbers}, Choice{original, pattern, 0, {}, 0, 1}, Choice{original, pattern, 0, {}, 0, 2}, Choice{original, 0, palette, numbers, 0, 2}}) if (id_of(c) == id) { found = c; return true; }
        return false;
    });
    if (found) { say("maker: " + hex(id) + " was made from " + hex(found->original)); remember(id, *found); (void)write_book({}); }
    else strange_[id] = true;
    return found;
}
std::vector<Made> Maker::made(Who who)
{
    std::vector<Made> out;
    State s;
    if (!live_.calm() || !live_.look_at(who, s)) return out;
    for (int i = 2; i < 22; ++i) if (const uint32_t id = s.places[static_cast<std::size_t>(i)]) {
        if (strange_.contains(id) || (!book_.contains(id) && options_.of_the_game && options_.of_the_game(id))) continue;
        Piece p;
        if (!copier_->stored_piece(who, i, id, p)) continue;
        const auto c = find_out(id, p.pattern, p.palette, {p.bytes[0], p.bytes[1], p.bytes[2]}, iris_of(p));
        if (!c) continue;
        Made m{id, i, *c};
        m.trouble = copier_->wrong_with(who, i, id, *c);
        m.whole = m.trouble.empty();
        out.push_back(std::move(m));
    }
    return out;
}
uint64_t Maker::picture_of(uint32_t id)
{
    for (int up = 0; id && up < 16; ++up) {
        Piece p;
        if (copier_->piece(id, p) != Got::Yes) return 0;
        if (const uint64_t is = iris_of(p)) return is;
        id = p.link;
    }
    return 0;
}
std::vector<uint32_t> Maker::unused(Who who) { return not_in_use(who).value_or(std::vector<uint32_t>{}); }
std::optional<std::vector<uint32_t>> Maker::not_in_use(Who who)
{
    std::vector<uint32_t> out;
    State mine, his;
    KitList body;
    if (live_.played() != who || !live_.calm() || !live_.look_at(who, mine) || !live_.look_at(other(who), his) || !live_.read_body(body) || body.empty()) return {}; // nobody can say
    for (const Made& m : made(who))
        if (!holds(mine, m.id) && !(holds(his, m.id) && place_of(his, m.id) < 0) && std::none_of(body.begin(), body.end(), [&](Kit k) { return k.id == m.id; })) out.push_back(m.id);
    return out;
}

// ---- before anything changes -----------------------------------------------------------------------------------------
uint32_t Maker::lender_of(const Choice& c) const { return !c.palette ? 0 : c.lender ? c.lender : options_.lender ? options_.lender(c.palette) : 0; }
std::string Maker::no_sense(Who who, const Choice& c) const
{
    const uint32_t id = id_of(c);
    if (c.pattern && c.palette) return "Pick a pattern or colors, not both.";
    if (c.picture && (c.pattern || c.palette)) return "Eyes only take another eye color.";
    if (!id) return "Pick a piece and a pattern or colors first.";
    if (c.palette && !lender_of(c)) return "Ace can't tell if the game has these colors.";
    if (options_.refuse) if (std::string why = options_.refuse(who, c); !why.empty()) return why;
    const auto had = choice_of(id);
    if ((options_.of_the_game && options_.of_the_game(id)) || (had && !same(*had, c))) return "This number belongs to another piece already. Pick another pattern or color."; // never overwritten
    return {};
}
Count Maker::count(Who who, const std::vector<Choice>& choices)
{
    Count n;
    State mine;
    if (!live_.calm() || !live_.look_at(who, mine)) { n.text = "The outfits can't be read. Try again."; return n; }
    n.free = free_places(mine);
    std::vector<uint32_t> once;
    std::string why;
    for (const Choice& c : choices) {
        Line l{id_of(c), false, no_sense(who, c)};
        const int there = l.id ? place_of(mine, l.id) : -1;
        l.stored = there >= 0;
        if (l.why.empty() && l.stored) l.why = copier_->other_inside(who, there, l.id, c); // the number alone proves nothing
        else if (l.why.empty()) {
            Choice with = c;
            with.lender = lender_of(c);
            if (live_.loaded({c.original}) && (!with.lender || live_.loaded({with.lender}))) l.why = copier_->can(with, l.id, mine); // else it is looked at after the loading
        }
        if (why.empty()) why = l.why;
        if (!l.stored && l.why.empty() && !holds(once, l.id)) { ++n.needed; once.push_back(l.id); }
        n.lines.push_back(std::move(l));
    }
    if (choices.empty()) n.text = "Pick a piece first.";
    else if (!why.empty()) n.text = why;
    else if (!n.needed) n.text = "This uses no new storage place.", n.ok = true;
    else if (n.needed > n.free) n.text = "This needs " + places(n.needed) + ", and " + (n.free ? "only " + std::to_string(n.free) + (n.free == 1 ? " is" : " are") : "none is") + " free. Take off something Ace has stored, then try again.";
    else n.text = "This uses " + places(n.needed) + ". " + std::to_string(n.free) + (n.free == 1 ? " is" : " are") + " free.", n.ok = true;
    return n;
}
Reply Maker::make(Who who, std::vector<Choice> choices)
{
    if (busy()) return refuse("Ace has to finish something else first.");
    if (!dont_save_.empty()) return refuse(dont_save_);
    if (!live_.ready(who)) return refuse(live_.why_not(who));
    if (choices.size() > kMost) return refuse("That is too much at once.");
    const Count n = count(who, choices);
    if (!n.ok) return refuse(n.text + kNothing);
    for (Choice& c : choices) c.lender = lender_of(c);
    who_ = who;
    ids_.clear(); done_.clear(); why_.clear();
    for (const Choice& c : choices) ids_.push_back(id_of(c));
    choices_ = std::move(choices);
    next_ = 0; since_ = -1; saved_between_ = false;
    loads_ = live_.loads();
    stage_ = Stage::Load;
    say("maker: makes " + std::to_string(ids_.size()) + ". " + n.text);
    return reply_ = {How::Working, "One moment...", {}};
}
Reply Maker::remove(Who who, std::vector<uint32_t> ids)
{
    if (busy()) return refuse("Ace has to finish something else first.");
    if (!dont_save_.empty()) return refuse(dont_save_);
    if (!live_.ready(who)) return refuse(live_.why_not(who));
    if (ids.empty()) return refuse("There is nothing to remove.");
    State mine;
    if (!live_.look_at(who, mine)) return refuse("The outfits can't be read. Try again.");
    const auto all = made(who);
    const auto free = not_in_use(who);
    for (const uint32_t id : ids) {
        if (free && holds(*free, id)) continue;
        if (place_of(mine, id) < 0) return refuse("It is in no storage place.");
        if (std::none_of(all.begin(), all.end(), [&](const Made& m) { return m.id == id; })) return refuse(choice_of(id) ? "This storage place can't be read right now. Try again." : "Ace didn't make this piece, so it stays.");
        return refuse(free ? "An outfit still uses it. Take it off first." : std::string("Ace can't read what ") + (who == Who::Jason ? "Jason" : "Lucia") + " wears right now. Try again.");
    }
    // once a place is empty only the file knows what the piece was made from
    if (!write_book({})) return refuse("Ace can't write its file, and without it Undo could not bring this back. Nothing was changed.");
    who_ = who; ids_ = std::move(ids); done_.clear(); next_ = 0; since_ = -1; saved_between_ = false;
    loads_ = live_.loads();
    stage_ = Stage::Remove;
    return reply_ = {How::Working, "One moment...", {}};
}
void Maker::cancel() { if (stage_ == Stage::Load) finish(How::Failed, std::string("Cancelled.") + kNothing); }

// ---- the work --------------------------------------------------------------------------------------------------------
void Maker::tick(int64_t now)
{
    now_ = now;
    if (!busy() && (!lines_[0] || !lines_[1]) && (!read_at_ || now - read_at_ >= 5'000)) { read_at_ = std::max<int64_t>(now, 1); read_book(); }
    if (!busy()) { if (!dont_save_.empty() && !blocked() && live_.loads() != loads_) { dont_save_.clear(); (void)write_book({}); } return; } // another save: its places are whole
    try {
        if (live_.loads() != loads_) { copier_->forget(); (void)write_book({}); return finish(How::Failed, "A save was loaded in between, so Ace stopped."); } // nothing is half done any more: no line "running"
        if (since_ < 0) since_ = now;
        if (!live_.calm()) { // a loading screen: nobody is asked anything
            if (now - since_ <= kLongest) return;
            if (!copier_->half()) { copier_->forget(); (void)write_book({}); return finish(How::Failed, "The game does not answer." + left()); }
            copier_->forget();
            return broken(std::string("The game does not answer, so Ace could not finish.") + kDontSave);
        }
        switch (stage_) {
        case Stage::Load: return load(now);
        case Stage::Make: return work(now);
        case Stage::GoOn: return go_on(now);
        case Stage::Back: return back(now);
        case Stage::Remove: return take_out(now);
        default: return;
        }
    } catch (...) { // no memory
        if (stage_ == Stage::Load) { stage_ = Stage::Idle; reply_.how = How::Failed; let_go(); }
        else if (now - since_ > kLongest) { stage_ = Stage::Idle; reply_.how = How::Failed; let_go(); }
    }
}
std::vector<uint32_t> Maker::missing()
{
    std::vector<uint32_t> out;
    State mine;
    if (!live_.look_at(who_, mine)) return {choices_.front().original};
    for (std::size_t i = 0; i < choices_.size(); ++i) {
        if (place_of(mine, ids_[i]) >= 0) continue;
        for (const uint32_t k : {choices_[i].original, choices_[i].lender}) if (k && !live_.loaded({k}) && !holds(out, k)) out.push_back(k);
    }
    return out;
}
// People who wear the pieces are only loaded, never put anywhere. They are held until everything is done
void Maker::load(int64_t now)
{
    const auto need = missing();
    if (need.empty()) { stage_ = Stage::Make; since_ = now; return work(now); }
    if (now - since_ > kLongest) return finish(How::Failed, std::string("The game did not load the piece in time.") + kNothing);
    for (const uint32_t kit : need) {
        auto l = std::find_if(loading_.begin(), loading_.end(), [&](const Loading& x) { return x.kit == kit; });
        if (l != loading_.end()) {
            const auto is = live_.poll(l->request);
            if (is == swap::Poll::Waiting && now - l->since < kOnePerson) continue;
            if (is == swap::Poll::Ready && live_.loaded({kit})) continue;
            live_.release(l->request);
            loading_.erase(l);
        }
        std::vector<std::pair<const swap::Person*, live::Live::Way>> ways;
        if (options_.wearers) for (const Wearer& w : options_.wearers(who_, kit)) {
            if (!w.person) continue;
            if (w.outfit) ways.push_back({w.person, {w.outfit, false}});
            else for (const auto& way : live_.ways(*w.person)) if (!way.hidden) ways.push_back({w.person, way});
            if (ways.size() >= kMostWearers) break;
        }
        int request = 0;
        std::size_t& at = asked_[kit];
        while (!request && at < ways.size()) { request = live_.ask(*ways[at].first, ways[at].second); ++at; }
        if (!request) return finish(How::Failed, std::string("Ace can't load ") + (ways.empty() ? "this piece: it knows nobody who wears it." : "this piece right now.") + kNothing);
        say("maker: loads somebody who wears " + hex(kit));
        loading_.push_back({request, kit, now});
    }
}
void Maker::work(int64_t now)
{
    const bool late = now - since_ > kLongest;
    if (!live_.ready(who_) || live_.saving() || (options_.wait && options_.wait())) { // everything below happens in one tick
        saved_between_ = saved_between_ || (!done_.empty() && live_.saving());
        if (!late) return;
        why_ = live_.ready(who_) ? "The game was busy for too long." : live_.why_not(who_);
        since_ = now;
        return back(now);
    }
    if (!next_) { // all of them are looked at before the first one is made
        const Count n = count(who_, choices_);
        if (!n.ok) return finish(How::Failed, n.text + kNothing);
        for (std::size_t i = 0; i < choices_.size(); ++i) remember(ids_[i], choices_[i]);
        std::string running;
        for (const uint32_t id : ids_) running += " " + hex(id);
        (void)write_book(running); // it can be found out again without the file
    }
    while (next_ < choices_.size()) {
        const Outcome o = copier_->make(who_, choices_[next_], ids_[next_]);
        if (o.end == End::Done) { if (o.fresh) done_.push_back({ids_[next_], o.place}); ++next_; continue; }
        if (o.end == End::Broken) return broken(o.text);
        if (o.end == End::Later) { saved_between_ = true; why_.clear(); stage_ = Stage::GoOn; since_ = now; return; }
        if (o.saving && !late) { saved_between_ = saved_between_ || !done_.empty(); return; } // once more when the save is done
        why_ = o.text;
        since_ = now;
        return back(now);
    }
    (void)write_book({});
    const int n = static_cast<int>(done_.size());
    finish(How::Done, n ? "The new " + std::string(n == 1 ? "piece is" : "pieces are") + " ready. " + (n == 1 ? "It uses " : "They use ") + places(n) + "." : "It is stored already.");
}
void Maker::go_on(int64_t now)
{
    const Outcome o = copier_->go_on(now - since_ > kLongest);
    if (o.end == End::Later) return;
    if (o.end == End::Broken) return broken(o.text);
    since_ = now;
    if (o.saving) { stage_ = Stage::Make; return; } // it was only the save: from there on again
    why_ = o.text;
    back(now);
}
// What is true when Ace has to give up. The pieces of done_ are whole and in the game's list, and nobody wears them: a save with one is a good save
std::string Maker::left() const
{
    if (stage_ == Stage::Remove) return next_ ? " Only some storage places are empty now." : kNothing;
    if (done_.empty()) return kNothing;
    return done_.size() == 1 ? " One new piece is still in a storage place. Nobody wears it, and Ace can empty that place later."
                             : " " + std::to_string(done_.size()) + " new pieces are still in storage places. Nobody wears them, and Ace can empty those places later.";
}
// One of them did not work: the others go too
void Maker::back(int64_t now)
{
    stage_ = Stage::Back;
    const bool last = now - since_ > kLongest;
    while (!done_.empty()) {
        const Outcome o = copier_->pending() ? copier_->go_on(last) : copier_->take_out(who_, done_.back().place, done_.back().id);
        if (o.end == End::NotStarted && !copier_->pending() && copier_->gone(who_, done_.back().place, done_.back().id)) { done_.pop_back(); continue; } // the game has emptied it itself
        if (o.end == End::Broken) return broken(o.text);
        if (o.end != End::Done) {
            saved_between_ = saved_between_ || o.end == End::Later || o.saving;
            if (o.end == End::Later || !last) return;
            (void)write_book({});
            return finish(How::Failed, why_ + left());
        }
        done_.pop_back();
    }
    (void)write_book({});
    finish(How::Failed, why_ + (saved_between_ ? " Everything is as it was. The game saved in the middle of this, so save once more." : kNothing));
}
void Maker::take_out(int64_t now)
{
    const bool last = now - since_ > kLongest;
    if (!copier_->pending() && options_.wait && options_.wait() && !last) return;
    while (next_ < ids_.size()) {
        if (!copier_->pending() && !holds(unused(who_), ids_[next_])) {
            if (live_.ready(who_)) return finish(How::Failed, next_ ? "Only some storage places are empty now. Try again." : "It is in use, or can't be read right now. Nothing was changed.");
            if (!last) return;
        }
        const auto all = made(who_);
        const auto m = std::find_if(all.begin(), all.end(), [&](const Made& x) { return x.id == ids_[next_]; });
        const Outcome o = copier_->pending() ? copier_->go_on(last) : copier_->take_out(who_, m == all.end() ? -1 : m->place, ids_[next_]);
        if (o.end == End::Broken) return broken(o.text);
        if (o.end == End::Later || (o.saving && !last)) return;
        if (o.end != End::Done) return finish(How::Failed, o.text + (next_ ? " Only some storage places are empty now." : kNothing));
        ++next_;
    }
    finish(How::Done, ids_.size() == 1 ? "The storage place is free again." : "The storage places are free again.");
}
} // namespace ace::maker

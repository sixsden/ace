#include "pattern_work.hpp"

#include "lists.hpp"
#include "pattern_code.hpp"
#include "pattern_rows.hpp"

#include <algorithm>
#include <fstream>

namespace ace {
namespace {
using actions::How;
constexpr std::size_t kMine = 200;          // so many are kept in "My patterns"
constexpr const char* kMineHead = "# Ace: the page \"My patterns\". One code in each line, the newest first. Without this file only the list is empty, nobody loses clothes.";
maker::Choice choice(const NewLook& l) { return {.original = l.original, .pattern = l.pattern, .palette = l.palette, .numbers = l.numbers}; }
NewLook look_of(const maker::Choice& c) { return {c.original, c.pattern, c.palette, c.numbers}; }
const char* name_of(Who w) { return w == Who::lucia ? "Lucia" : "Jason"; }
constexpr std::int64_t kEyesAgain = 1'000; // ms. The game can change something by itself
} // namespace

PatternWork::PatternWork(const Parts& p, std::filesystem::path folder, std::string list_bytes, std::function<void(const std::string&)> log)
    : session_(p.session), table_(p.table), index_(p.index), log_(std::move(log)), bytes_(std::move(list_bytes)), pieces_(p.table, &p.index),
      maker_(p.natives, p.session.game(), p.engine, options(p, folder)), steps_(p.session, maker_, p.table, p.index), file_(folder / "ace-my-patterns.txt")
{
    if (bytes_.empty())
        list_problem_ = "The file ace-patterns.bin is missing. Put it beside ace.asi and start the game again.";
    else if (const char* why = list_.open(bytes_.data(), bytes_.size()))
        list_problem_ = "The file ace-patterns.bin can't be used. Put the one that came with this Ace beside ace.asi.", log_(std::string("patterns: ") + why);
    read_mine();
    for (const MyPattern& m : mine_)
        maker_.learn(choice(m.look)); // Undo needs to know them, also when the maker's own files are lost
    publish();
    swap::set_made_eyes(&maker::Maker::made_eyes, &maker_); // before the Session looks at any outfit
    made_by = this;
}
PatternWork::~PatternWork()
{
    made_by = nullptr;
    swap::set_made_eyes(nullptr, nullptr);
}

maker::Options PatternWork::options(const Parts& p, const std::filesystem::path& folder)
{
    // asked later only, so it does not matter that the list is opened after this
    maker::Options o = maker::options(p.table, p.index, pieces_, [this](std::uint32_t piece, std::uint32_t pattern) { return list() && list_.fit(piece, pattern).no == patterns::No::fine; });
    // The maker asks its list for underwear, bras and bikinis only. Swim shorts and bustiers get no see-through pattern either
    o.refuse = [this, before = std::move(o.refuse)](swap::Who who, const maker::Choice& c) {
        if (c.pattern && list() && list_.fit(c.original, c.pattern).no == patterns::No::see_through)
            return std::string(patterns::text(patterns::No::see_through)) + ".";
        return before ? before(who, c) : std::string();
    };
    o.folder = folder;
    o.whole_copies = p.whole;
    o.log = log_;
    o.lender = [this](std::uint32_t palette) { return lender(palette); };
    o.wait = [this] { return session_.busy() || !session_.notices().wait.empty(); };
    return o;
}
// A piece that has this palette and that somebody Ace may ask for wears: loading it proves that the game has the palette
std::uint32_t PatternWork::lender(std::uint32_t palette) const
{
    if (const auto it = lenders_.find(palette); it != lenders_.end())
        return it->second;
    std::uint32_t& out = lenders_[palette];
    if (list())
        for (std::uint32_t i = 0; i < index_.size() && !out; ++i)
            if (const items::Item x = index_.at(i); x.tab == items::Tab::clothing && !table_.is_child(x.id))
                if (const patterns::Piece is = list_.piece(x.id); is.palette == palette && is.no == patterns::No::fine && pieces_.can_load(x.id))
                    out = x.id;
    return out;
}

// ---- any thread: the lists never change, and the maker's own book has a lock ----
std::string PatternWork::why_no_piece(Who who, std::uint32_t id) const
{
    if (!list())
        return list_problem_;
    const patterns::Piece p = list_.piece(id);
    // the maker's own words first: they are about the kind, "Hats can't get a new look: ..."
    if (std::string why = maker::refuse(table_, index_, to_swap(who), {.original = id, .pattern = 1}, [](std::uint32_t, std::uint32_t) { return true; }); !why.empty())
        return why;
    if (p.no != patterns::No::fine)
        return std::string(patterns::text(p.no)) + ".";
    if (!(who == Who::lucia ? p.lucia : p.jason))
        return std::string("This piece does not fit ") + name_of(who) + ".";
    if (p.underwear && list_.offers(id, patterns::Level::untested, 1).empty() && list_.colors(id).empty())
        return "Ace knows no pattern the game uses on underwear like this.";
    return {};
}
std::string PatternWork::why_not(Who who, const NewLook& l) const
{
    if (!l.any() || (l.pattern && l.palette))
        return "Pick a pattern or a color first.";
    if (std::string why = why_no_piece(who, l.original); !why.empty())
        return why;
    if (l.pattern) {
        const std::size_t n = list_.find(l.pattern);
        if (n == list_.count() || !list_.pattern(n).clothing)
            return "Ace doesn't know this pattern.";
        const patterns::Fit fit = list_.fit(l.original, l.pattern);
        if (fit.level == patterns::Level::has_it)
            return "This piece has this pattern from the game.";
        if (!can_try(fit.level))
            return fit.level == patterns::Level::does_not_work ? level_text(fit.level).says : std::string(patterns::text(fit.no)) + ".";
    } else {
        const auto all = list_.colors(l.original);
        const auto it = std::find_if(all.begin(), all.end(), [&](const patterns::Color& c) { return c.palette == l.palette && std::equal(l.numbers.begin(), l.numbers.end(), c.numbers); });
        if (it == all.end())
            return all.empty() ? "This piece can't take a plain color." : "Ace doesn't know this color on this piece.";
        if (it->level == patterns::Level::has_it)
            return "This piece has this color from the game.";
    }
    return maker::refuse(table_, index_, to_swap(who), choice(l), [this](std::uint32_t piece, std::uint32_t pattern) { return list_.fit(piece, pattern).no == patterns::No::fine; });
}
std::optional<NewLook> PatternWork::made(std::uint32_t id) const
{
    const auto c = maker_.choice_of(id);
    return c ? std::optional(look_of(*c)) : std::nullopt;
}
std::uint32_t PatternWork::id_of(const NewLook& l) const { return maker::id_of(choice(l)); }
Item PatternWork::piece(Who who, std::uint32_t id) const
{
    Item out;
    const std::int64_t row = table_.is_child(id) ? -1 : index_.find(id);
    if (row < 0)
        return out;
    const items::Item is = index_.at(static_cast<std::uint32_t>(row));
    out.id = item_id(who, is.id);
    out.hash = is.id;
    out.name = is.name;
    out.worn_by = take_wearer(out.name);
    out.shape = shape_of(is.kind_name);
    return out;
}
std::string PatternWork::look_name(const NewLook& l) const
{
    if (!list())
        return {};
    if (l.pattern) {
        const std::size_t n = list_.find(l.pattern);
        return n < list_.count() ? std::string(list_.pattern(n).name) : "Unknown pattern";
    }
    for (const patterns::Color& c : list_.colors(l.original))
        if (c.palette == l.palette && std::equal(l.numbers.begin(), l.numbers.end(), c.numbers))
            return c.name;
    return "Own color";
}
std::shared_ptr<const PatternState> PatternWork::state() const
{
    std::lock_guard lock(mutex_);
    return state_;
}
void PatternWork::ask(Who who, const NewLook& look) const
{
    std::lock_guard lock(mutex_);
    asked_ = look.any() ? std::optional(std::pair{who, look}) : std::nullopt;
    asked_at_ = std::chrono::steady_clock::now();
}

// ---- script tick ----
void PatternWork::tick(std::int64_t ms)
{
    const bool worked = busy() || session_.busy();
    now_ = ms;
    maker_.tick(ms);
    steps_.tick();
    off_first_goes_on();
    eyes_go_on();
    if (worked || maker_.busy())
        eyes_seen_[0].good = eyes_seen_[1].good = false;
    if (doing_ && !busy()) {
        if (reply().how == How::Done)
            remember(doing_->first, doing_->second, true);
        doing_.reset();
        count_old_ = true;
    }
    if (session_.game().calm() && loads_ != session_.game().loads()) { // before anybody asks the Session about clothes: what has this save brought?
        loads_ = session_.game().loads();
        for (const Who who : {Who::jason, Who::lucia})
            for (const maker::Made& m : maker_.made(to_swap(who)))
                if (const NewLook l = look_of(m.choice); !m.choice.test && why_not(who, l).empty())
                    remember(who, l, false);
        count_old_ = true;
    }
    (void)settling();
    count(ms);
}
// Places of made pieces that nobody uses any more. Steps does this by itself, the Session's other buttons don't
bool PatternWork::settling()
{
    if (!tidy_)
        return false;
    if (session_.busy() || busy() || maker_.busy())
        return true;
    if (!session_.notices().wait.empty() || !session_.game().calm())
        return false; // later: the player need not wait for it
    const actions::Status& s = session_.status();
    if (!s.look[static_cast<int>(*tidy_)].offer.empty())
        return false; // "Put back on?": the piece that a load took off may be one of these
    const swap::Who who = *std::exchange(tidy_, std::nullopt);
    count_old_ = true;
    if (const auto idle = steps_.idle(who); !idle.empty())
        (void)maker_.remove(who, idle);
    return maker_.busy();
}
void PatternWork::count(std::int64_t ms)
{
    std::optional<std::pair<Who, NewLook>> asked;
    {
        std::lock_guard lock(mutex_);
        if (std::chrono::steady_clock::now() - asked_at_ < std::chrono::seconds(1))
            asked = asked_;
    }
    if (!asked || busy() || session_.busy() || maker_.busy() || !session_.game().calm())
        return;
    const auto& [who, look] = *asked;
    if (!count_old_ && counted_.who == who && counted_.look == look && ms - counted_at_ < 1000) // the game can fill a place too
        return;
    counted_at_ = ms;
    count_old_ = false;
    PatternCount now{.who = who, .look = look, .text = why_not(who, look)};
    if (now.text.empty()) {
        const maker::Count n = count_of(who, look);
        now.ok = n.ok;
        now.more = n.ok ? std::min(n.needed, n.free) : n.needed; // with too few free ones the look that is on gives its place
        now.text = n.text;
    }
    const bool same = now.who == counted_.who && now.look == counted_.look && now.ok == counted_.ok && now.more == counted_.more && now.text == counted_.text;
    counted_ = std::move(now);
    if (!same)
        publish();
}
void PatternWork::publish()
{
    auto next = std::make_shared<PatternState>();
    next->mine = mine_;
    next->count = counted_;
    std::lock_guard lock(mutex_);
    state_ = std::move(next);
}

PatternWork::On PatternWork::on_now(swap::Who who, std::uint32_t original) const
{
    for (const actions::Piece& p : session_.wearing(who).pieces)
        if (p.kit.id == original || maker_.stand_in(p.kit.id) == original)
            return {p.kit.id, p.kit.state == swap::kBaseState ? 0 : p.kit.state};
    return {};
}
actions::Reply PatternWork::no(std::string why) const
{
    log_("patterns: refused: " + why);
    return {How::Failed, std::move(why), {}};
}
bool PatternWork::own_place(swap::Who who, const NewLook& l) const
{
    const auto wearing = session_.wearing(who);
    return std::any_of(wearing.pieces.begin(), wearing.pieces.end(), [&](const actions::Piece& p) { return p.kit.id == l.original && p.place >= 0; });
}
maker::Count PatternWork::count_of(Who who, const NewLook& l)
{
    maker::Count n = steps_.count(to_swap(who), {choice(l)});
    if (!n.ok && own_place(to_swap(who), l))
        n.ok = true, n.needed = 0, n.text = "This uses the storage place of the piece that is on now.";
    return n;
}
void PatternWork::off_first_goes_on()
{
    if (off_first_ == OffFirst::no || steps_.busy() || !doing_)
        return;
    const auto [who, look] = *doing_;
    const actions::Reply r = steps_.reply();
    const auto end = [&](actions::Reply how) { said_ = std::move(how), off_first_ = OffFirst::no; };
    if (off_first_ != OffFirst::back && session_.game().loads() != off_loads_)
        return end({How::Failed, "A save was loaded in between, so Ace stopped.", {}});
    switch (off_first_) {
    case OffFirst::off:
        if (r.how != How::Done)
            return end(r);
        off_first_ = OffFirst::look;
        if (const actions::Reply next = steps_.look(to_swap(who), {choice(look)}, version_); next.how != How::Failed)
            return;
        break; // and it failed at once
    case OffFirst::look:
        if (r.how == How::Done)
            return end(r);
        break;
    default:
        return end({How::Failed, said_.text + (r.how == How::Done ? "" : " What was on before could not be put back: " + r.text), {}});
    }
    said_ = {How::Failed, steps_.reply().text, {}};
    off_first_ = OffFirst::back;
    (void)steps_.undo(to_swap(who)); // of the taking off
}
actions::Reply PatternWork::reply() const
{
    if (off_first_ == OffFirst::no)
        return said_counts_ ? said_ : steps_.reply();
    return steps_.reply().how == How::Asking ? steps_.reply() : actions::Reply{How::Working, "One moment...", {}};
}
actions::Reply PatternWork::put_on(swap::Who who, std::vector<actions::Pick> picks) { eyes_wish_.reset(); said_counts_ = false; count_old_ = true; return steps_.put_on(who, std::move(picks)); }
actions::Reply PatternWork::take_off(swap::Who who, std::uint32_t kit)
{
    if (!kit) // an empty list would mean everything
        return no("There is nothing to take off.");
    said_counts_ = false;
    count_old_ = true;
    return steps_.take_off(who, {kit});
}
actions::Reply PatternWork::undo(swap::Who who)
{
    said_counts_ = false;
    count_old_ = true;
    return steps_.undo(who);
}
actions::Reply PatternWork::order(Who w, const PatternOrder& o)
{
    const swap::Who who = to_swap(w);
    if (o.what == PatternOrder::Do::forget) { // only the list. The piece stays where it is
        std::erase_if(mine_, [&](const MyPattern& m) { return m.who == w && m.look == o.look; });
        write_mine();
        publish();
        return {How::Done, "It is out of the list. Your clothes stay as they are.", {}};
    }
    const On on = on_now(who, o.look.original);
    if (o.what == PatternOrder::Do::own_look) {
        if (!on.kit || on.kit == o.look.original)
            return no("The piece looks as the game has it already.");
        return put_on(who, {session_.pick(who, o.look.original, on.version)});
    }
    if (std::string why = why_not(w, o.look); !why.empty())
        return no(std::move(why));
    if (on.kit && on.kit == id_of(o.look))
        return no("It is on already.");
    said_counts_ = false;
    const bool off = on.kit == o.look.original && !steps_.count(who, {choice(o.look)}).ok && own_place(who, o.look);
    actions::Reply r = off ? steps_.take_off(who, {on.kit}) : steps_.look(who, {choice(o.look)}, on.version); // the version she wears now stays: open or closed, for example
    if (off && r.how != How::Failed)
        off_first_ = OffFirst::off, said_counts_ = true, version_ = on.version, off_loads_ = session_.game().loads();
    if (r.how != How::Failed)
        doing_ = {w, o.look};
    return r;
}

// ---- another color for the eyes ----
PatternWork::Eyes PatternWork::eyes_on(swap::Who who)
{
    Seen& seen = eyes_seen_[static_cast<int>(who)];
    if (!session_.game().calm())
        return {.why_not = "One moment. The game is loading."};
    const unsigned change = session_.wearing(who).change;
    if (!seen.good || seen.change != change || now_ - seen.at >= kEyesAgain) {
        std::uint32_t version = 0;
        seen = {true, change, now_, read_eyes(who, version)};
    }
    return seen.eyes;
}
PatternWork::Eyes PatternWork::read_eyes(swap::Who who, std::uint32_t& version)
{
    Eyes e;
    const auto no = [&](std::string why) { e.why_not = std::move(why); return e; };
    swap::State s;
    const swap::Record* look = session_.read(who, s) ? s.find(swap::kBaseLook) : nullptr;
    if (!look || !look->readable)
        return no("Ace can't read this look right now. Try again.");
    int pairs = 0;
    const auto only = [&](const swap::KitList& l) { // the pair in there. id 0: none, or more than one
        swap::Kit k{0};
        pairs = 0;
        for (const swap::Kit x : l)
            if (table_.layer(x.id).id == maker::kEyes)
                k = x, ++pairs;
        return pairs == 1 ? k : swap::Kit{0};
    };
    const swap::Kit pair = only(look->kits);
    const std::uint32_t kit = pair.id;
    version = pair.state == swap::kBaseState ? 0 : pair.state;
    if (!kit)
        return no(pairs ? "Two pairs of eyes are on, and Ace can't tell which one shows. Put on one pair under Pieces first." : "Ace can't find the eyes in this look. Pick a person in People first.");
    if (swap::KitList body; session_.game().played() == who && session_.game().read_body(body) && only(body).id != kit)
        return no("The eyes in this look are not on the character right now. Try again in a moment.");
    e.kit = kit;
    const std::uint32_t from = maker_.stand_in(kit);
    e.original = from ? from : kit;
    const std::uint64_t is = maker_.picture_of(kit);
    if (!is)
        return no("Ace can't read the color of these eyes.");
    e.known = true;
    e.picture = maker::iris(is) ? is : 0;
    const maker::Iris* other = std::begin(maker::kIrises); // any that is neither on nor the original's own
    const std::uint64_t own = from ? maker_.picture_of(from) : is;
    while (other->picture == is || other->picture == own)
        ++other;
    const maker::Count n = steps_.count(who, {{.original = e.original, .picture = other->picture}});
    e.places = n.needed;
    if (!n.ok)
        e.why_not = n.text;
    return e;
}
actions::Reply PatternWork::eyes(swap::Who who, std::uint64_t picture)
{
    if (busy() || maker_.busy() || session_.busy())
        return no("One moment. Ace is still busy with the last thing.");
    if (picture && !maker::iris(picture))
        return no("Ace doesn't know this eye color.");
    std::uint32_t version = 0; // the one that is on stays
    const Eyes on = read_eyes(who, version);
    if (!on.kit)
        return no(on.why_not);
    if (picture ? on.known && on.picture == picture : on.kit == on.original)
        return no(picture ? maker::kSameEyes : "These eyes have their own color already.");
    said_counts_ = false;
    count_old_ = true;
    if (!picture || maker_.picture_of(on.original) == picture)
        return put_on(who, {session_.pick(who, on.original, version)});
    // always from the original, never a copy of a copy. The free place is needed: what is on keeps its own until the new pair is on
    const maker::Choice wanted{.original = on.original, .picture = picture};
    if (const maker::Count n = steps_.count(who, {wanted}); !n.ok)
        return no(n.text + " Nothing was changed.");
    actions::Reply r = steps_.look(who, {wanted}, version);
    if (r.how != How::Failed)
        eyes_wish_ = Wish{who, on.original, version, session_.game().loads()};
    return r;
}
// After a new start of the game the original is not loaded, so nobody knows its own color before the maker has loaded it
void PatternWork::eyes_go_on()
{
    if (!eyes_wish_ || steps_.busy())
        return;
    const Wish w = *std::exchange(eyes_wish_, std::nullopt);
    const actions::Reply r = steps_.reply();
    if (r.how == How::Failed && r.text.starts_with(maker::kSameEyes) && session_.game().loads() == w.loads)
        (void)steps_.put_on(w.who, {session_.pick(w.who, w.original, w.version)});
}

// ---- codes ----
std::optional<Reply> PatternWork::check_code(Who who, std::string_view pasted)
{
    const LookCode code = read_look_code(pasted);
    if (!code.ours)
        return std::nullopt;
    using R = Reply::How;
    if (!code.look.any())
        return Reply{R::failed, code.problem};
    const Item is = piece(who, code.look.original);
    if (std::string why = why_not(who, code.look); !why.empty())
        return Reply{R::failed, (is.name.empty() ? std::string() : is.name + ": ") + why + " Nothing was changed."};
    const maker::Count n = count_of(who, code.look);
    if (!n.ok)
        return Reply{R::failed, is.name + ": " + n.text};
    Reply r{R::done, "\"" + is.name + "\" with " + (code.look.pattern ? "the pattern" : "the color") + " \"" + look_name(code.look) + "\", for " + name_of(who) + "."};
    if (code.look.pattern) {
        const LevelText label = level_text(list_.fit(code.look.original, code.look.pattern).level);
        r.lines.push_back(std::string(label.name) + ". " + label.says);
    }
    r.lines.push_back(n.text);
    r.lines.push_back("It takes the place of what is worn there now. Undo brings that back.");
    return r;
}
std::optional<actions::Reply> PatternWork::import_code(Who who, std::string_view pasted)
{
    const LookCode code = read_look_code(pasted);
    if (!code.ours)
        return std::nullopt;
    return code.look.any() ? order(who, {.look = code.look}) : no(code.problem);
}
void PatternWork::name_made(std::uint32_t kit, Item& card) const
{
    const auto l = made(kit);
    if (!l)
        return;
    if (const auto c = maker_.choice_of(kit); c && c->picture) {
        const maker::Iris* is = maker::iris(c->picture);
        card.name += std::string(", ") + (is ? is->name : "another color");
    } else
        card.name += ", " + look_name(*l);
    card.hash = 0; // the number means nothing on another PC: the page Patterns copies a code instead
    card.version.clear();
}
int PatternWork::with_originals(swap::State& state) const
{
    std::vector<std::uint32_t> seen;
    for (swap::Record& r : state.records)
        for (swap::Kit& k : r.kits)
            if (const std::uint32_t from = maker_.stand_in(k.id)) {
                if (table_.layer(from).id != maker::kEyes && std::find(seen.begin(), seen.end(), k.id) == seen.end())
                    seen.push_back(k.id);
                k.id = from;
            }
    return static_cast<int>(seen.size());
}

// ---- "My patterns" ----
void PatternWork::remember(Who who, const NewLook& look, bool first)
{
    const MyPattern it{who, look, id_of(look)};
    const auto at = std::find(mine_.begin(), mine_.end(), it);
    if (at != mine_.end() && (!first || at == mine_.begin()))
        return;
    if (at != mine_.end())
        mine_.erase(at);
    mine_.insert(first ? mine_.begin() : mine_.end(), it);
    if (mine_.size() > kMine)
        mine_.resize(kMine);
    write_mine();
    publish();
}
void PatternWork::read_mine()
{
    std::error_code e;
    const bool there = std::filesystem::exists(file_, e);
    std::ifstream in(file_, std::ios::binary);
    if (!in) {
        file_bad_ = there || e;
        if (file_bad_)
            log_("patterns: ace-my-patterns.txt can't be read. It is left alone");
        return;
    }
    int bad = 0;
    for (std::string line; std::getline(in, line) && mine_.size() < kMine;) { // "Lucia ACE-LOOK-1-..."
        while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        if (line.empty() || line[0] == '#')
            continue;
        const std::size_t space = line.find(' ');
        const std::string who = line.substr(0, space);
        const LookCode code = space == std::string::npos || (who != "Lucia" && who != "Jason") ? LookCode{} : read_look_code(std::string_view(line).substr(space + 1));
        if (!code.look.any()) {
            ++bad;
            continue;
        }
        const MyPattern it{who == "Lucia" ? Who::lucia : Who::jason, code.look, id_of(code.look)};
        if (std::find(mine_.begin(), mine_.end(), it) == mine_.end())
            mine_.push_back(it);
    }
    if (bad)
        log_("patterns: " + std::to_string(bad) + " damaged lines in ace-my-patterns.txt were left out");
}
void PatternWork::write_mine()
{
    if (file_bad_)
        return;
    const std::filesystem::path part = std::filesystem::path(file_).concat(".part");
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        out << kMineHead << "\r\n";
        for (const MyPattern& m : mine_)
            out << name_of(m.who) << ' ' << write_look_code(m.look) << "\r\n";
        out.close();
        if (!out) {
            log_("patterns: the list \"My patterns\" can't be written");
            return;
        }
    }
    std::error_code e;
    std::filesystem::rename(part, file_, e); // takes the place of the old one in one step
    if (e)
        log_("patterns: the list \"My patterns\" can't be written: " + e.message());
}

} // namespace ace

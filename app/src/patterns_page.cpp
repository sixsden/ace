#include "patterns_page.hpp"

#include "menu.hpp"
#include "pattern_code.hpp"

#include <algorithm>
#include <cmath>

namespace ace {
namespace {
using patterns::Level;
enum : Id { kSearch = 700, kGrid = 701, kList = 702, kOther = 706, kOwn = 707, kLook = 708, kColor = 709, kKind = 710, kChance = 711, kClear = 712, kBack = 713, kNext = 714,
            kPut = 715, kCopy = 716, kForget = 717, kMember = 718, kMode = 720, kOption = 730 };
constexpr float kRowA = 54, kRowB = 94, kRowC = 126; // below the top of the panel, as on the pages with pieces

const char* name_of(Who w) { return w == Who::lucia ? "Lucia" : "Jason"; }
std::string number(int n)
{
    std::string s = std::to_string(n);
    for (int at = static_cast<int>(s.size()) - 3; at > 0; at -= 3)
        s.insert(static_cast<std::size_t>(at), ",");
    return s;
}
Saves mark_of(Level l) // the small signs of the menu. The words beside them say what they mean here
{
    switch (l) {
    case Level::proven: case Level::has_it: return Saves::itself;
    case Level::in_the_game: return Saves::should;
    case Level::likely: return Saves::uses_place;
    case Level::untested: return Saves::untested;
    case Level::does_not_work: return Saves::cannot;
    case Level::not_possible: break;
    }
    return Saves::no_way;
}
std::vector<std::uint32_t> dots_of(const patterns::Pattern& p)
{
    std::vector<std::uint32_t> out;
    for (int i = 0; i < 3; ++i)
        if (!p.colors[i].empty())
            out.push_back(i == 0 && p.measured ? p.rgb : rgb_of(p.colors[i]));
    return out;
}
} // namespace

// ---- state ----
const PatternDesk* PatternsPage::desk() const { return m_.engine_.patterns(); }
const patterns::List* PatternsPage::list() const { return desk() ? desk()->list() : nullptr; }
void PatternsPage::start_over()
{
    piece_ = 0;
    color_ = false;
    filter_ = {};
    field_.set({});
    kind_ = -1;
    pick_ = Pick::none;
    changed();
}
void PatternsPage::changed()
{
    selected_ = 0;
    last_card_ = -1;
    card_of_ = 0;
    member_ = 0;
    refused_ = false;
    total_ = 1; // not known yet: the keyboard waits at the cards
    made_.page = -1;
}
void PatternsPage::go(List list)
{
    start_over();
    list_ = list;
}
void PatternsPage::open(std::uint32_t hash)
{
    const PatternDesk* d = desk();
    const auto made = d ? d->made(hash) : std::nullopt;
    piece_ = made ? made->original : hash;
    filter_ = {};
    field_.set({});
    pick_ = Pick::none;
    color_ = made ? made->palette != 0 : list() && !list()->colors(piece_).empty(); // a piece without a pattern starts with its colors
    changed();
    m_.ui_.focus = kGrid;
}
bool PatternsPage::changeable(std::uint32_t hash) const
{
    const PatternDesk* d = desk();
    if (!d || !hash || !d->list())
        return false;
    const auto made = d->made(hash);
    const std::uint32_t original = made ? made->original : hash;
    return d->why_no_piece(m_.who_, original).empty() && (d->loads(original) || now_on(original).on);
}
PatternsPage::Now PatternsPage::now_on(std::uint32_t original) const
{
    Now out;
    if (const auto& w = m_.look().wearing)
        for (const WornPiece& p : w->pieces)
            if (const auto made = desk()->made(p.hash); p.hash == original || (made && made->original == original)) {
                out.on = true;
                out.made = made;
                break;
            }
    return out;
}
bool PatternsPage::stored(const NewLook& look) const
{
    const auto& all = m_.look().stored_hashes;
    return std::find(all.begin(), all.end(), desk()->id_of(look)) != all.end();
}
const PatternsPage::Card* PatternsPage::chosen() const
{
    const int i = selected_ - (selected_ / a_page()) * a_page();
    return ready_ && i < static_cast<int>(cards_.size()) ? &cards_[static_cast<std::size_t>(i)] : nullptr;
}
int PatternsPage::pages() const { return std::max(1, (total_ + a_page() - 1) / a_page()); }
int PatternsPage::home() const { return pick_ != Pick::none ? static_cast<int>(kOption) : total_ ? static_cast<int>(kGrid) : static_cast<int>(kSearch); }
bool PatternsPage::back()
{
    if (pick_ != Pick::none) {
        m_.ui_.focus = pick_ == Pick::look ? kLook : pick_ == Pick::color ? kColor : kKind;
        pick_ = Pick::none;
        return true;
    }
    if (m_.ui_.focus == kSearch) {
        if (!total_ && !field_.text.empty()) // the way out of a search that finds nothing
            field_.set({}), filter_.words.clear(), changed();
        else if (total_)
            m_.ui_.focus = kGrid;
        else
            return false;
        return true;
    }
    if (piece_) {
        start_over();
        m_.ui_.focus = kGrid;
        return true;
    }
    return false;
}
void PatternsPage::type()
{
    if (m_.ui_.focus == kSearch || !m_.ui_.has_text())
        return;
    m_.ui_.focus = kSearch;
    field_.all = !field_.text.empty(); // a new search takes the place of the old one
    pick_ = Pick::none;
}
bool PatternsPage::pasted(int field, const std::string& text)
{
    if (field != kSearch)
        return false;
    field_.insert(text);
    filter_.words = field_.text;
    changed();
    return true;
}
std::uint64_t PatternsPage::looks_at() const
{
    const std::uint32_t it = piece_ ? piece_ : m_.ui_.ring || last_card_ >= 0 ? (chosen() ? chosen()->original : 0) : 0; // before anybody chose a card: the whole body
    return it && desk() ? desk()->piece(m_.who_, it).id : 0;
}
void PatternsPage::look_up()
{
    if (!piece_ && list_ == List::all)
        m_.loader_.look_up(asked_ = {{Page::clothing, m_.who_, kind_, field_.text, field_.text.find_first_not_of(' ') == std::string::npos ? -1 : 0, {.pattern = !refused_}}, selected_ / a_page()}); // 0: only clothing, no other page
    if (const PatternDesk* d = desk()) {
        const Card* c = chosen();
        d->ask(m_.who_, c && c->why.empty() ? c->look : NewLook{});
    }
}

// ---- which cards ----
PatternsPage::Card PatternsPage::piece_card(const Item& item, std::uint32_t original) const
{
    Card c;
    c.item = item;
    c.original = original;
    const patterns::List& l = *list();
    const Now now = now_on(original);
    c.on = now.on;
    c.why = desk()->why_no_piece(m_.who_, original);
    if (c.why.empty() && !now.on && !desk()->loads(original))
        c.why = "Ace knows no way to load this piece. It only works while it is on.";
    if (!c.why.empty()) {
        c.label = "Can't change";
        c.level = Level::not_possible;
        return c;
    }
    const std::size_t colors = l.colors(original).size();
    const auto good = l.offers(original, Level::likely).size();
    c.level = good || colors ? Level::in_the_game : Level::untested;
    c.label = colors ? "Patterns and colors" : "Patterns";
    c.second = now.made ? "On, with your look" : now.on ? "On" : "";
    c.more = now.made ? desk()->look_name(*now.made) : good ? number(static_cast<int>(good)) + (good == 1 ? " pattern has" : " patterns have") + " a good chance" : colors ? number(static_cast<int>(colors)) + " colors" : "All its patterns are untested";
    return c;
}
PatternsPage::Card PatternsPage::look_card(const NewLook& look, const patterns::Pattern* pattern, Level level) const
{
    Card c;
    c.look = look;
    c.original = look.original;
    c.level = level;
    c.label = level_text(level).name;
    if (pattern) {
        c.item.name = pattern->name;
        c.more = about(*pattern);
        c.dots = dots_of(*pattern);
    }
    return c;
}
void PatternsPage::make_cards()
{
    const Look& look = m_.look();
    Made now{.shown = !piece_ && list_ == List::all ? m_.shown_ : nullptr, .wearing = look.wearing, .state = desk()->state(), .stored = look.stored_hashes, .patterns = list(), .who = m_.who_, .list = list_,
             .piece = piece_, .color = color_, .filter = filter_, .page = selected_ / a_page(), .kind = kind_, .selected = list_ == List::all && !piece_ ? selected_ : -1, .refused = refused_, .member = member_};
    if (now == made_)
        return;
    const bool same_rows = made_.piece == piece_ && made_.color == color_ && made_.filter == filter_ && made_.patterns == now.patterns;
    made_ = now;
    cards_.clear();
    ready_ = true;
    const patterns::List& l = *list();
    if (piece_) {
        const Now on = now_on(piece_);
        const auto name = desk()->piece(m_.who_, piece_);
        if (!color_ && !same_rows)
            rows_ = pattern_rows(l, piece_, filter_);
        if (color_ && !same_rows)
            colors_ = color_rows(l, piece_, filter_.words, filter_.color);
        total_ = static_cast<int>(color_ ? colors_.size() : rows_.rows.size());
        selected_ = std::clamp(selected_, 0, std::max(0, total_ - 1));
        for (int i = selected_ / a_page() * a_page(); i < total_ && static_cast<int>(cards_.size()) < a_page(); ++i) {
            Card c;
            if (color_) {
                const patterns::Color& k = colors_[static_cast<std::size_t>(i)];
                c = look_card({.original = piece_, .palette = k.palette, .numbers = {k.numbers[0], k.numbers[1], k.numbers[2]}}, nullptr, k.level);
                c.item.name = k.name;
                c.dots = {k.rgb};
            } else {
                const patterns::Offer& o = rows_.rows[static_cast<std::size_t>(i)];
                const patterns::Pattern p = l.pattern(o.pattern);
                c = look_card({.original = piece_, .pattern = p.id}, &p, o.level);
            }
            c.item.shape = name.shape;
            c.on = on.on && (c.level == Level::has_it ? !on.made : on.made == c.look);
            if (!can_try(*c.level) && c.level != Level::has_it)
                c.why = level_text(*c.level).says;
            c.second = c.on ? "On" : stored(c.look) ? "Has a storage place" : "";
            cards_.push_back(std::move(c));
        }
        return;
    }
    if (list_ == List::all) {
        const Shown* s = now.shown.get();
        ready_ = s && s->of == asked_ && s->of.query.who == m_.who_ && s->of.query.kind == kind_ && s->of.query.words == field_.text && s->of.query.only.pattern == !refused_ && s->of.page == selected_ / a_page();
        if (ready_ && !s->total && !refused_ && (kind_ >= 0 || !filter_.words.empty()))
            refused_ = true, ready_ = false; // ask again, with those
        if (!ready_)
            return;
        total_ = s->total;
        selected_ = std::clamp(selected_, 0, std::max(0, total_ - 1));
        for (std::size_t i = 0; i < s->cards.size(); ++i) {
            const Item* item = &s->cards[i];
            const auto* family = i < s->families.size() && s->families[i].size() > 1 ? &s->families[i] : nullptr;
            if (family && static_cast<int>(i) == selected_ % a_page()) {
                if (card_of_ != item->id) { // begin with one that can be changed
                    card_of_ = item->id;
                    const auto first = std::find_if(family->begin(), family->end(), [&](const Item& x) { return desk()->why_no_piece(m_.who_, x.hash).empty(); });
                    const bool own = desk()->why_no_piece(m_.who_, item->hash).empty();
                    const auto at = own ? std::find_if(family->begin(), family->end(), [&](const Item& x) { return x.id == item->id; }) : first;
                    member_ = at == family->end() ? 0 : static_cast<std::size_t>(at - family->begin());
                    made_.member = member_;
                }
                item = &(*family)[std::min(member_, family->size() - 1)];
            }
            Card c = piece_card(*item, item->hash);
            if (family)
                c.second += (c.second.empty() ? "" : ", ") + number(static_cast<int>(family->size())) + " versions";
            cards_.push_back(std::move(c));
        }
        return;
    }
    std::vector<Card> all;
    const std::string words = filter_.words;
    const auto fits = [&](std::string text) {
        const auto lower = [](std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; };
        text = lower(std::move(text));
        const std::string want = lower(words);
        for (std::size_t at = 0; at < want.size();) {
            const std::size_t end = std::min(want.find(' ', at), want.size());
            if (end > at && text.find(want.substr(at, end - at)) == std::string::npos)
                return false;
            at = end + 1;
        }
        return true;
    };
    if (list_ == List::wearing) {
        if (look.wearing)
            for (const WornPiece& p : look.wearing->pieces) {
                if (p.group != WearGroup::clothing || !p.hash || !fits(p.item.name + ' ' + p.item.worn_by))
                    continue;
                const auto made = desk()->made(p.hash);
                const std::uint32_t original = made ? made->original : p.hash;
                Item item = made ? desk()->piece(m_.who_, original) : p.item;
                all.push_back(piece_card(item, original));
            }
        std::stable_partition(all.begin(), all.end(), [](const Card& c) { return c.why.empty(); });
    } else {
        for (const MyPattern& p : now.state->mine) {
            if (p.who != m_.who_)
                continue;
            const Item item = desk()->piece(m_.who_, p.look.original);
            const std::string name = desk()->look_name(p.look);
            if (!fits(name + ' ' + item.name))
                continue;
            Card c;
            if (p.look.pattern) {
                const std::size_t n = l.find(p.look.pattern);
                const patterns::Pattern of = l.pattern(n);
                c = look_card(p.look, &of, l.fit(p.look.original, p.look.pattern).level);
            } else {
                Level level = Level::untested;
                std::uint32_t rgb = 0x808080;
                for (const patterns::Color& k : l.colors(p.look.original))
                    if (k.palette == p.look.palette && std::equal(p.look.numbers.begin(), p.look.numbers.end(), k.numbers))
                        level = k.level, rgb = k.rgb;
                c = look_card(p.look, nullptr, level);
                c.dots = {rgb};
            }
            c.item.name = name;
            c.item.shape = item.shape;
            c.more = item.name.empty() ? "A piece Ace doesn't know any more" : item.name;
            c.why = desk()->why_not(m_.who_, p.look);
            c.on = now_on(p.look.original).made == p.look;
            c.second = c.on ? "On" : stored(p.look) ? "Has a storage place" : "";
            all.push_back(std::move(c));
        }
    }
    total_ = static_cast<int>(all.size());
    selected_ = std::clamp(selected_, 0, std::max(0, total_ - 1));
    for (int i = selected_ / a_page() * a_page(); i < total_ && static_cast<int>(cards_.size()) < a_page(); ++i)
        cards_.push_back(std::move(all[static_cast<std::size_t>(i)]));
}

// ---- the red button ----
int PatternsPage::need() const
{
    const Card* c = chosen();
    if (!c || !c->look.any() || c->on || !desk())
        return 0;
    const auto state = desk()->state();
    return state->count.who == m_.who_ && state->count.look == c->look ? state->count.more : 0;
}
std::string PatternsPage::cant() const
{
    const Card* c = chosen();
    if (!c)
        return "Pick a card first.";
    if (!c->why.empty())
        return c->why;
    if (!c->look.any())
        return {}; // choosing a piece changes nothing, so it always works
    const Status& s = m_.view_->status;
    if (c->on)
        return "It is on already.";
    if (!m_.view_->can(Feature::put_on))
        return "Putting things on isn't connected yet.";
    if (!s.ready)
        return s.why_not.empty() ? "Load a save first and play as Jason or Lucia." : s.why_not;
    if (!s.why_not.empty())
        return s.why_not;
    if (s.playing != m_.who_)
        return std::string("Switch to ") + name_of(m_.who_) + " in the game first.";
    if (const auto state = desk()->state(); c->level != Level::has_it && state->count.who == m_.who_ && state->count.look == c->look && !state->count.ok)
        return state->count.text;
    return {};
}
void PatternsPage::act()
{
    const Card* c = chosen();
    if (!c)
        return;
    if (const std::string why = cant(); !why.empty())
        return m_.say(why, c->on ? Menu::Mood::quiet : Menu::Mood::bad);
    if (!c->look.any()) {
        const std::uint32_t piece = c->original;
        return open(piece);
    }
    const auto what = c->level == Level::has_it ? PatternOrder::Do::own_look : PatternOrder::Do::put_on;
    m_.send({.op = Request::Op::pattern, .who = m_.who_, .order = std::make_shared<PatternOrder>(PatternOrder{what, c->look})});
}

// ---- drawing ----
void PatternsPage::message(Rect at, std::string_view title, std::string_view text)
{
    Painter& p = m_.ui_.p;
    float y = at.y + 40;
    p.text(at.x, y, title, 24, bold, ink::white);
    y += 32;
    for (const std::string& line : p.wrap(text, 15, regular, at.w, 4)) {
        p.text(at.x, y, line, 15, regular, ink::soft);
        y += 22;
    }
}
void PatternsPage::dots(float right, float y, const std::vector<std::uint32_t>& all, float size, float alpha)
{
    float x = right - size * .5f;
    for (std::size_t i = all.size(); i-- > 0; x -= size * .72f) // the first one last: it lies on top
        m_.colour_dot(x, y, size, all[i], alpha);
}
void PatternsPage::draw_card(Rect r, const Card& card, bool chosen, int index, const std::string& sheet, int pw, int ph)
{
    Painter& p = m_.ui_.p;
    const bool grey = !card.why.empty(), piece = !card.look.any();
    const Color faint = rgb(0xA38C8F, .75f);
    if (chosen)
        p.glow(r, rgb(0xFF283A, .2f), 10, 20);
    p.fill(r, rgb(0x000000, .5f), 10);
    if (chosen)
        p.fill(r, rgb(0x780C1A, .28f), 10);
    p.edge(r, chosen ? ink::hot : m_.ui_.over(r) ? rgb(0xFF4854, .5f) : ink::edge, 10, chosen ? 2.f : 1.f);
    if (piece) {
        const float px = p.sx(r.right() - 4 - 52), py = p.sy(r.y + 5);
        p.d->push_clip_rect(p.d->ctx, px, py, static_cast<float>(pw), static_cast<float>(ph));
        m_.art_.picture(p, PictureJob::Type::cards, sheet, px - static_cast<float>(index % kAcross * pw), py - static_cast<float>(index / kAcross * ph), static_cast<float>(kAcross * pw), static_cast<float>(kDown * ph),
                        grey ? .22f : chosen ? 1.f : .8f);
        p.d->pop_clip_rect(p.d->ctx);
    } else {
        dots(r.right() - 9, r.y + 18, card.dots, 20, grey ? .3f : 1.f);
    }
    m_.dot(r.x + 16.5f, r.y + 14.5f, mark_of(*card.level));
    p.text(r.x + 27, r.y + 14, p.fit(card.label, 12.5f, semibold, r.w - 27 - 62), 12.5f, semibold, grey ? faint : ink::soft);
    p.text(r.x + 12, r.y + 29.5f, p.fit(card.second, 12, card.on ? bold : regular, r.w - 12 - 62), 12, card.on ? bold : regular, card.on ? ink::white : grey ? faint : ink::quiet);
    const std::string& more = grey ? card.why : card.more;
    const auto [name, rest] = p.card_text(card.item.name, more, r.w - 24, 0, grey, !card.second.empty());
    const std::vector<std::string>&lines = *name, &below = *rest;
    float y = r.bottom() - 13 - (more.empty() ? 0.f : 15 * static_cast<float>(below.size())) - 16 * static_cast<float>(lines.size() - 1);
    for (const std::string& line : lines)
        p.text(r.x + 12, y, line, 13.5f, semibold, grey ? rgb(0xD8C9CA, .6f) : ink::white), y += 16;
    if (!more.empty())
        for (const std::string& line : below)
            p.text(r.x + 12, y, line, 12, regular, grey ? faint : ink::quiet), y += 15;
}
void PatternsPage::draw_color(Rect r, const Card& card, bool chosen)
{
    Painter& p = m_.ui_.p;
    p.fill(r, chosen ? rgb(0x780C1A, .5f) : rgb(0x000000, .5f), 10);
    p.edge(r, chosen ? ink::hot : m_.ui_.over(r) ? rgb(0xFF4854, .5f) : ink::edge, 10, chosen ? 2.f : 1.f);
    m_.colour_dot(r.x + 21, r.cy(), 22, card.dots[0]);
    p.text(r.x + 39, r.cy() - 8, p.fit(card.item.name, 13, semibold, r.w - 45), 13, semibold, ink::white);
    p.text(r.x + 39, r.cy() + 8, p.fit(card.on ? "On" : card.label, 12, card.on ? bold : regular, r.w - 45), 12, card.on ? bold : regular, card.on ? ink::white : ink::quiet);
}
void PatternsPage::grid(Rect at)
{
    Ui& ui = m_.ui_;
    Painter& p = ui.p;
    const int over = across(), rows = down(), page = selected_ / a_page() * a_page();
    const float w = (at.w - 8 * static_cast<float>(over - 1)) / static_cast<float>(over), h = (at.h - 8 * static_cast<float>(rows - 1)) / static_cast<float>(rows);
    const auto card_at = [&](int i) { return Rect{at.x + static_cast<float>(i % over) * (w + 8), at.y + static_cast<float>(i / over) * (h + 8), w, h}; };
    bool go = false;
    if (total_ > 0) {
        go = ui.stop(kGrid, card_at(selected_ - page), 10) && !ui.mouse.clicked;
        if (ui.focused(kGrid)) {
            const int last = total_ - 1;
            const auto move = [&](std::uint32_t key, int by) {
                if (selected_ + by >= 0 && selected_ + by <= last && ui.key(key))
                    selected_ += by;
                else if (by == over && selected_ / over < last / over && ui.key(key))
                    selected_ = last; // the last row is shorter
            };
            move(VK_RIGHT, 1);
            move(VK_LEFT, -1);
            move(VK_DOWN, over);
            move(VK_UP, -over);
        }
    }
    const int pw = static_cast<int>(std::lround(52 * p.k)), ph = static_cast<int>(std::lround(37 * p.k));
    PictureJob job;
    job.type = PictureJob::Type::cards;
    job.w = pw;
    job.h = ph;
    job.across = kAcross;
    job.down = kDown;
    job.key = std::to_string(pw);
    if (!piece_ && list_ != List::mine)
        for (std::size_t i = 0; i < cards_.size(); ++i) {
            job.shapes.emplace_back(cards_[i].item.shape, static_cast<std::uint32_t>(cards_[i].item.name.size() * 31 + i));
            job.key += '/' + cards_[i].item.shape + std::to_string(job.shapes.back().second);
        }
    const std::string sheet = job.key;
    if (!job.shapes.empty())
        m_.art_.want(std::move(job));
    for (int i = 0; i < static_cast<int>(cards_.size()); ++i) {
        const Rect r = card_at(i);
        const bool chosen = page + i == selected_;
        if (colors())
            draw_color(r, cards_[static_cast<std::size_t>(i)], chosen);
        else
            draw_card(r, cards_[static_cast<std::size_t>(i)], chosen, i, sheet, pw, ph);
        if (ui.clicked(r)) {
            ui.focus = kGrid;
            const bool twice = last_card_ == page + i && m_.now_ - last_click_ < .4;
            selected_ = page + i;
            last_card_ = twice ? -1 : selected_;
            last_click_ = m_.now_;
            go = go || (twice && ready_);
        }
    }
    if (go) {
        make_cards(); // the second click may have come with the first one's card still open
        act();
    }
}
void PatternsPage::pick_row(Rect at)
{
    Ui& ui = m_.ui_;
    float x = at.x;
    const auto button = [&](Id id, std::string_view label, bool on, std::optional<std::uint32_t> dot = {}) {
        const Rect r{x, at.y, ui.small_width(label) + (dot ? 18 : 0), at.h};
        const bool used = ui.chip(id, r, dot ? std::string_view{} : label, on);
        if (dot) {
            m_.colour_dot(r.x + 19, r.cy(), 11, *dot);
            ui.p.text(r.x + 31, r.cy(), label, 14, regular, on || ui.over(r) ? ink::white : ink::soft);
        }
        x = r.right() + 6;
        return used;
    };
    const auto open = [&](Pick what) {
        pick_ = pick_ == what ? Pick::none : what;
        ui.focus = pick_ == Pick::none ? static_cast<Id>(kGrid) : static_cast<Id>(kOption);
    };
    if (!piece_) {
        const auto& kinds = m_.shown_ && ready_ ? m_.shown_->kinds : std::vector<Kind>{};
        const std::string name = kind_ >= 0 && static_cast<std::size_t>(kind_) < kinds.size() ? kinds[static_cast<std::size_t>(kind_)].name : kind_ >= 0 ? "One kind" : "Any kind";
        if (button(kKind, name, kind_ >= 0 || pick_ == Pick::kind))
            open(Pick::kind);
    } else {
        if (!color_ && button(kLook, filter_.look.empty() ? "Any look" : shown_word(filter_.look), !filter_.look.empty() || pick_ == Pick::look))
            open(Pick::look);
        if (button(kColor, filter_.color.empty() ? "Any color" : shown_word(filter_.color), !filter_.color.empty() || pick_ == Pick::color, filter_.color.empty() ? kManyColours : rgb_of(filter_.color)))
            open(Pick::color);
        if (!color_ && button(kChance, "Good chance", filter_.good_chance))
            filter_.good_chance = !filter_.good_chance, changed();
    }
    if (kind_ >= 0 || !filter_.look.empty() || !filter_.color.empty() || filter_.good_chance) {
        const float w = ui.small_width("Clear all filters");
        if (ui.small_button(kClear, {at.right() - w, at.y, w, at.h}, "Clear all filters")) {
            const std::string words = filter_.words;
            filter_ = {.words = words};
            kind_ = -1;
            pick_ = Pick::none;
            ui.focus = kGrid;
            changed();
        }
    }
}
// Words to pick from, in place of the cards. True while it is open
bool PatternsPage::pick_panel(Rect at)
{
    if (pick_ == Pick::none)
        return false;
    Ui& ui = m_.ui_;
    Painter& p = ui.p;
    struct Option { std::string name, word; int count; std::optional<std::uint32_t> dot; };
    std::vector<Option> all;
    int now = 0;
    const auto add = [&](const PatternWord& w, bool colour, const std::string& chosen) {
        if (w.word == chosen)
            now = static_cast<int>(all.size());
        all.push_back({shown_word(w.word), w.word, w.count, colour ? std::optional(rgb_of(w.word)) : std::nullopt});
    };
    if (pick_ == Pick::kind) {
        all.push_back({"Any kind", {}, 0, {}});
        if (m_.shown_)
            for (const Kind& k : m_.shown_->kinds)
                all.push_back({k.name, k.name, 0, {}});
        now = kind_ + 1;
    } else if (pick_ == Pick::look) {
        all.push_back({"Any look", {}, 0, {}});
        for (const PatternWord& w : rows_.looks)
            add(w, false, filter_.look);
    } else {
        all.push_back({"Any color", {}, 0, kManyColours});
        std::vector<PatternWord> words = rows_.colors;
        if (color_) {
            words.clear();
            for (const patterns::Color& c : color_rows(*list(), piece_, filter_.words, {}))
                if (const auto it = std::find_if(words.begin(), words.end(), [&](const PatternWord& w) { return w.word == c.word; }); it != words.end())
                    ++it->count;
                else
                    words.push_back({std::string(c.word), 1});
        }
        for (const PatternWord& w : words)
            add(w, true, filter_.color);
    }
    constexpr int over = 4;
    const int rows = (static_cast<int>(all.size()) + over - 1) / over;
    const float w = (at.w - 8 * (over - 1)) / over, step = std::min(50.f, at.h / static_cast<float>(std::max(1, rows))), h = step - 6;
    for (int i = 0; i < static_cast<int>(all.size()); ++i) {
        const Option& o = all[static_cast<std::size_t>(i)];
        const Rect r{at.x + static_cast<float>(i % over) * (w + 8), at.y + static_cast<float>(i / over) * step, w, h};
        const bool used = ui.stop(kOption + i, r, 8), on = i == now;
        p.fill(r, on ? rgb(0x780C1A, .5f) : rgb(0x000000, .5f), 8);
        p.edge(r, on ? ink::hot : ui.over(r) ? rgb(0xFF4854, .5f) : ink::edge, 8, on ? 2.f : 1.f);
        const std::string count = o.count ? number(o.count) : std::string();
        const float room = p.width(count, 12.5f, regular), x = r.x + (o.dot ? 34.f : 12.f);
        if (o.dot)
            m_.colour_dot(r.x + 19, r.cy(), 15, *o.dot);
        p.text(x, r.cy(), p.fit(o.name, 13.5f, semibold, r.right() - 10 - room - 6 - x), 13.5f, semibold, ink::white);
        p.text(r.right() - 10, r.cy(), count, 12.5f, regular, ink::quiet, right);
        if (!used)
            continue;
        if (pick_ == Pick::kind)
            kind_ = i - 1;
        else
            (pick_ == Pick::look ? filter_.look : filter_.color) = o.word;
        pick_ = Pick::none;
        ui.focus = kGrid;
        changed();
        break;
    }
    return true;
}

void PatternsPage::main(Rect panel)
{
    Ui& ui = m_.ui_;
    Painter& p = ui.p;
    const float x = panel.x + 19, w = panel.w - 38;
    const Rect low{x, panel.y + kRowB, w, panel.bottom() - 46 - panel.y - kRowB};
    if (!desk())
        return message(low, "Patterns isn't connected yet", "This version of Ace only shows the menu.");
    if (!list())
        return message(low, "Ace can't show the patterns", desk()->problem());

    // the first row: search, and where from
    float right = panel.right() - 19;
    const auto chips = [&](Id first, const std::vector<std::pair<const char*, bool>>& all) { // from the right. Returns which one was pressed, -1: none
        for (const auto& [name, on] : all)
            right -= ui.small_width(name) + 6;
        float at = right + 6;
        int used = -1;
        for (std::size_t i = 0; i < all.size(); ++i) {
            const float wide = ui.small_width(all[i].first);
            if (ui.chip(first + static_cast<Id>(i), {at, panel.y + 57, wide, 28}, all[i].first, all[i].second))
                used = static_cast<int>(i);
            at += wide + 6;
        }
        return used;
    };
    if (piece_) {
        if (chips(kOther, {{"Other piece", false}}) == 0)
            start_over(), ui.focus = kGrid;
    }
    if (piece_) {
        if (!list()->colors(piece_).empty())
            if (const int one = chips(kMode, {{"Pattern", !color_}, {"Color", color_}}); one >= 0 && color_ != (one == 1)) {
                color_ = one == 1;
                filter_ = {};
                field_.set({});
                pick_ = Pick::none;
                changed();
            }
    } else if (const int one = chips(kList, {{"Wearing", list_ == List::wearing}, {"All clothing", list_ == List::all}, {"My patterns", list_ == List::mine}}); one >= 0) {
        go(static_cast<List>(one));
        if (ui.mouse.clicked)
            ui.focus = kGrid;
    }
    bool typed = false, paste = false;
    const char* hint = piece_ ? color_ ? "Search colors" : "Search patterns" : list_ == List::mine ? "Search my patterns" : "Search clothing";
    if (ui.field(kSearch, {x, panel.y + kRowA, right - x - 4, 34}, field_, hint, 15, true, typed, paste) || (ui.focused(kSearch) && ui.key(VK_DOWN)))
        ui.focus = kGrid;
    if (paste)
        m_.loader_.paste_into(kSearch);
    if (typed)
        filter_.words = field_.text, changed();
    make_cards();
    if (ui.focus == kGrid && ready_ && !total_)
        ui.focus = kSearch;

    // the second row: what this is about, and how many
    const float line = panel.y + kRowB + 14;
    std::string count = !ready_ ? std::string() : number(total_) + (piece_ ? color_ ? (total_ == 1 ? " color" : " colors") : (total_ == 1 ? " pattern" : " patterns") : total_ == 1 ? " result" : " results");
    float end = panel.right() - 19;
    p.text(end, line, count, 14, regular, ink::quiet, ace::right);
    end -= p.width(count, 14, regular) + 12;
    if (piece_) {
        const Now on = now_on(piece_);
        if (on.made) {
            const float wide = ui.small_width("Its own look");
            if (ui.small_button(kOwn, {end - wide, line - 14, wide, 28}, "Its own look"))
                m_.send({.op = Request::Op::pattern, .who = m_.who_, .order = std::make_shared<PatternOrder>(PatternOrder{PatternOrder::Do::own_look, *on.made})});
            end -= wide + 12;
        }
        const std::string name = desk()->piece(m_.who_, piece_).name;
        const std::string now = on.made ? "now " + desk()->look_name(*on.made) : on.on ? std::string("on ") + name_of(m_.who_) + " now" : "not on now";
        const float half = std::max(120.f, end - x - 10 - p.width(now, 14, regular));
        const std::string title = p.fit(name, 15, bold, half);
        p.text(x, line, title, 15, bold, ink::white);
        const float after = x + p.width(title, 15, bold) + 10;
        p.text(after, line, p.fit(now, 14, regular, end - after), 14, regular, ink::soft);
        pick_row({x, panel.y + kRowC, w, 28});
    } else if (list_ == List::all) {
        pick_row({x, panel.y + kRowB, end - x, 28});
    } else {
        p.text(x, line, list_ == List::mine ? std::string("Made for ") + name_of(m_.who_) + ". They can be put on again." : std::string("Clothes ") + name_of(m_.who_) + " has on. Pick one to change it.", 14.5f, regular, ink::soft);
    }
    const float top = panel.y + (piece_ ? 161.f : 130.f);
    const Rect at{x, top, w, panel.bottom() - 46 - top};
    if (pick_panel(at))
        return p.text(x, panel.bottom() - 26, "Pick one. Esc goes back", 14, regular, ink::quiet);
    if (ready_ && !total_) {
        const bool filtered = !filter_.look.empty() || !filter_.color.empty() || filter_.good_chance || kind_ >= 0;
        if (!piece_ && list_ == List::wearing && !m_.look().wearing)
            message(at, "Ace can't read the clothes right now", !m_.view_->status.why_not.empty() ? m_.view_->status.why_not : "Load a save first and play as Jason or Lucia.");
        else if (filtered && piece_ && !color_ && filter_.good_chance && rows_.without_chance)
            message(at, "Nothing with a good chance", number(rows_.without_chance) + " are there, but untested. Press Good chance again to see them.");
        else if (filtered)
            message(at, "Nothing is left", "Clear all filters to see more.");
        else if (!field_.text.empty())
            message(at, "Nothing found", piece_ ? "Try another word: camo, plaid, red ..." : "Try a shorter name.");
        else if (list_ == List::mine && !piece_)
            message(at, "Nothing here yet", "Every pattern and color you put on is kept here, so that you can use it again.");
        else
            message(at, "Nothing here", piece_ ? "Ace knows nothing it could put on this piece." : std::string(name_of(m_.who_)) + " has no clothes on that Ace can read.");
    } else {
        grid(at);
    }
    int turn = 0;
    const std::string keys = !total_ ? std::string("Esc closes Ace") : piece_ ? (chosen() && !chosen()->why.empty() ? "The gray ones don't work here, and say why" : "Enter puts it on, Undo takes it off") : list_ == List::mine ? "Enter puts it on again" : refused_ ? "None of these can change. Each one says why" : "Enter picks the piece. Nothing changes yet";
    const float middle = panel.bottom() - 26, next = ui.small_width("Next"), back_w = ui.small_width("Back");
    const std::string where = number(selected_ / a_page() + 1) + " of " + number(pages());
    float bx = panel.right() - 19 - next - p.width(where, 14, regular) - back_w - 12;
    p.text(x, middle, p.fit(keys, 14, regular, bx - x - 10), 14, regular, ink::quiet);
    const int page = selected_ / a_page();
    if (ui.small_button(kBack, {bx, middle - 14, back_w, 28}, "Back", page > 0) || (page > 0 && ui.key(VK_PRIOR)))
        turn = -1;
    bx += back_w + 6;
    p.text(bx, middle, where, 14, regular, ink::quiet);
    bx += p.width(where, 14, regular) + 6;
    if (ui.small_button(kNext, {bx, middle - 14, next, 28}, "Next", page + 1 < pages()) || (page + 1 < pages() && ui.key(VK_NEXT)))
        turn = 1;
    if (ui.over(at) && ui.mouse.wheel != 0) {
        wheel_ += ui.mouse.wheel;
        if (std::fabs(wheel_) >= 1)
            turn = wheel_ > 0 ? -1 : 1, wheel_ = 0;
    }
    if (turn) {
        selected_ = std::clamp((page + turn) * a_page(), 0, (pages() - 1) * a_page());
        if (ui.mouse.clicked)
            ui.focus = kGrid;
    }
}

void PatternsPage::side(Rect at)
{
    Ui& ui = m_.ui_;
    Painter& p = ui.p;
    const Card* c = desk() && list() ? chosen() : nullptr;
    const float button_y = at.bottom() - 42;
    if (!c) {
        const bool ready = desk() && list();
        p.text(at.x, at.y + 155, "Patterns", 20, bold, ink::white);
        float y = at.y + 190;
        for (const std::string& line : p.wrap(!ready ? "Nothing on this page can change your character." : "Give a piece of clothing another pattern or color.", 15, regular, at.w, 4))
            p.text(at.x, y, line, 15, regular, ink::soft), y += 21;
        return;
    }
    const bool look = c->look.any();
    const auto state = desk()->state();
    const patterns::Piece about_piece = list()->piece(c->original);
    // the texts, from the bottom up. The picture gets what is left
    std::string says = !c->why.empty() ? c->why : look ? c->level == Level::has_it ? "The piece comes with this one. It is no copy." : c->look.palette && *c->level == Level::in_the_game ? "The game has this shape in this color." : level_text(*c->level).says
                     : c->on ? "It is on now. Pick it to see what it can have." : "It goes on when you put a pattern on it.";
    std::string places;
    if (look && c->why.empty() && !c->on && c->level != Level::has_it) {
        const bool counted = state->count.who == m_.who_ && state->count.look == c->look;
        places = counted ? state->count.text : m_.view_->status.ready ? "Counting storage places..." : "";
        if (about_piece.own_picture && c->look.pattern && can_try(*c->level) && *c->level <= Level::likely)
            says += " It has a picture of its own, so a pattern may not show.";
        else if (about_piece.has_print && c->look.pattern)
            says += " A print on it stays.";
        says += list()->kept(c->look.original, c->look.pattern, c->look.palette, c->look.numbers.data()) ? " It stayed in a save too." : " Not tested in a save yet.";
        if (const std::size_t n = c->look.pattern ? list()->find(c->look.pattern) : list()->count(); n < list()->count() && list()->pattern(n).maybe_see_through)
            says += " It may be see-through.";
    }
    std::size_t members = 0;
    if (!look && !piece_ && list_ == List::all && m_.shown_)
        if (const std::size_t i = static_cast<std::size_t>(selected_ % a_page()); i < m_.shown_->families.size())
            members = m_.shown_->families[i].size();
    float bottom = button_y - 10;
    if (members > 1) {
        const float next = ui.small_width("Next"), back_w = ui.small_width("Back"), y = bottom - 28;
        p.text(at.x, y + 14, "Version " + std::to_string(member_ + 1) + " of " + std::to_string(members), 14.5f, semibold, ink::white);
        if (ui.small_button(kMember, {at.right() - next - 6 - back_w, y, back_w, 28}, "Back"))
            member_ = (member_ + members - 1) % members;
        if (ui.small_button(kMember + 1, {at.right() - next, y, next, 28}, "Next"))
            member_ = (member_ + 1) % members;
        bottom = y - 8;
    }
    const auto place_lines = p.wrap(places, 14, semibold, at.w, 3);
    const auto say_lines = p.wrap(says, 14.5f, regular, at.w, 5);
    const std::string title = c->item.name;
    const std::string more = look && piece_ ? c->more : look ? "On: " + c->more : !c->item.worn_by.empty() ? c->item.worn_by : "";
    const bool with_dots = look && !c->dots.empty();
    const auto more_lines = p.wrap(more, 14, regular, at.w, 2);
    const auto title_lines = p.wrap(title, 19, bold, at.w, 3, true);
    float high = 10 + 23 * static_cast<float>(title_lines.size()) + (more.empty() ? 0.f : 19 * static_cast<float>(more_lines.size())) + (with_dots ? 26.f : 0.f) + 26 + 20 * static_cast<float>(say_lines.size())
               + (places.empty() ? 0.f : 6 + 19 * static_cast<float>(place_lines.size()));
    const float picture = std::clamp(std::floor((bottom - at.y - 15 - high) / 4) * 4, 0.f, 116.f);
    if (picture >= 32) {
        PictureJob job;
        job.type = PictureJob::Type::one;
        job.w = static_cast<int>(std::lround(picture * 2.3f * p.k));
        job.h = static_cast<int>(std::lround(picture * p.k));
        const std::uint32_t seed = c->look.pattern ? c->look.pattern >> 16 : static_cast<std::uint32_t>(title.size()) * 7;
        job.shapes.emplace_back(c->item.shape, seed);
        job.key = c->item.shape + '/' + std::to_string(seed) + '/' + std::to_string(job.w);
        const std::string key = job.key;
        const Rect box{at.x, at.y + 15, 276, picture};
        const float jw = static_cast<float>(job.w), jh = static_cast<float>(job.h);
        m_.art_.want(std::move(job));
        p.clip(box);
        m_.art_.picture(p, PictureJob::Type::one, key, std::round(p.sx(box.x) + (box.w * p.k - jw) * .5f), p.sy(box.y), jw, jh);
        p.unclip();
    }
    float y = std::max(at.y + 28, bottom - high + 16);
    for (const std::string& l : title_lines)
        p.text(at.x, y, l, 19, bold, ink::white), y += 23;
    if (!more.empty())
        for (const std::string& l : more_lines)
            p.text(at.x, y, l, 14, regular, ink::quiet), y += 19;
    if (with_dots) {
        float dx = at.x + 9;
        for (const std::uint32_t d : c->dots)
            m_.colour_dot(dx, y + 3, 18, d), dx += 24;
        y += 26;
    }
    m_.dot(at.x + 4.5f, y + 2, mark_of(*c->level));
    p.text(at.x + 17, y + 2, c->on && look ? "On now" : c->label, 15, bold, ink::white);
    y += 25;
    for (const std::string& l : say_lines)
        p.text(at.x, y, l, 14.5f, regular, ink::soft), y += 20;
    if (!places.empty()) {
        y += 6;
        const bool bad = state->count.who == m_.who_ && state->count.look == c->look && !state->count.ok;
        for (const std::string& l : place_lines)
            p.text(at.x, y, l, 14, semibold, bad ? ink::bad : ink::white), y += 19;
    }

    const bool working = look && m_.waiting_ && m_.now_ - m_.waiting_since_ > .15;
    const bool ready = cant().empty() && (!look || (!m_.waiting_ && !m_.stopped()));
    const std::string_view what = working ? "Working..." : !c->why.empty() ? "Not possible" : !look ? (list()->colors(c->original).empty() ? "Choose a pattern" : "Choose a color") : c->on ? "It is on" : "Put on";
    const Rect r{at.x, button_y, at.w, 42};
    if (ready)
        p.gradient(r, ui.over(r) ? rgb(0xB81327) : ink::pill0, ui.over(r) ? rgb(0xF92A3E) : ink::pill1, 10);
    else
        p.fill(r, rgb(0xFF4854, .12f), 10);
    p.text(r.cx(), r.cy(), what, 16, bold, ready ? ink::white : ink::quiet, centre);
    if (ui.stop(kPut, r, 10)) // a button that can't work still says why
        act();
}
void PatternsPage::share_row(Rect at)
{
    const Card* c = desk() && list() ? chosen() : nullptr;
    if (!c || !c->look.any() || c->level == Level::has_it || !c->why.empty())
        return;
    Ui& ui = m_.ui_;
    if (!piece_ && list_ == List::mine) {
        if (ui.small_button(kForget, {at.x, at.y, ui.small_width("Remove from list"), at.h}, "Remove from list"))
            m_.send({.op = Request::Op::pattern, .who = m_.who_, .order = std::make_shared<PatternOrder>(PatternOrder{PatternOrder::Do::forget, c->look})});
    } else {
        ui.p.text(at.x, at.cy(), "To share this look", 14, regular, ink::quiet);
    }
    const float w = ui.small_width("Copy code");
    if (ui.small_button(kCopy, {at.right() - w, at.y, w, at.h}, "Copy code"))
        m_.loader_.copy(write_look_code(c->look), "Copied. Paste it into the line at the bottom of Ace, on this or another PC.");
}

} // namespace ace

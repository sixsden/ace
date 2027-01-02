#include "menu.hpp"

#include "ace/maker/irises.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ace {

const SliderInfo kSliderInfo[kSliders] = {
#include "sliders.inc"
};

namespace {
enum : Id { kWho = 1, kTab = 3, kSearch = 30, kGrid = 31, kBack = 32, kNext = 33, kPiercings = 34, kOwnLook = 35, kRedraw = 36, kUndress = 37, kPattern = 38,
            kMode = 20, kBox = 22, kCheck = 23, kMore = 24, kThirdMode = 25, kTone = 26, kEye = 27, kTick = 40, kPut = 50, kUndo = 51, kCopyHash = 52, kMatch = 53, kMatchBig = 54, kCode = 60, kCopy = 61, kSend = 65, kPart = 70, kSlot = 80, kVersion = 82,
            kAnyway = 84, kOnPage = 85, kGo = 87, kStop = 88, kCodeTick = 89, kTakeOff = 90, kCredits = 101, kKind = 110, kColour = 150, kCanGo = 151, kSaved = 152, kClear = 153, kFamily = 154, kShade = 156, kLess = 157, kPeople = 161,
            kPalette = 170, kSlider = 400, kNpcPaste = 300, kNpcOther = 301, kNpcBack = 302, kNpcMore = 303, kNpcGroup = 304, kNpcPiece = 310 };
constexpr const char* kTabs[] = {"Clothing", "Hair", "Tattoos", "Body", "Nails", "Other", "People", "Wearing", "Patterns", "Cars"}; // by Page
static_assert(std::size(kTabs) == kAllPages);
constexpr struct { const char *name, *says; } kLabels[] = {
    {"Saves", "The game keeps it in your save by itself."},
    {"Should save", "Pieces of this kind stay in the save. This one was not tested yet."},
    {"Saves, uses 1 place", "It needs a storage place, or the game drops it."},
    {"Untested", "Not proven to stay in a save yet."},
    {"Can't be saved", "You can wear it now, but it is gone after a reload."},
    {"Off after loading", "After loading, put it on again in the items menu. It uses no storage place."},
    {"Can't put on", "Ace can't put this on."}};
constexpr const char* kParts[] = {"Face", "Hairstyle", "Hair color", "Brows", "Beard", "Make-up", "Skin tone", "Tattoo", "Clothing"}; // by HashPart
constexpr const char* kGroups[kWearGroups] = {"Clothing", "Hair and face", "Tattoos", "Body", "Unknown"}; // by WearGroup
constexpr int kWontStay = static_cast<int>(kWearGroups); // the last one in the row of Wearing: a filter over all groups
constexpr int kNotOn = kWontStay + 1; // Wearing::spare. These are in no other filter, also not in All
constexpr const char* kNpcGroups[] = {"Face", "Hair", "Body", "Clothes"}; // by CodePart::group
constexpr const char* kMatchBody = "Match body to head";
constexpr const char *kUndressAll = "Take off all clothes", *kFreeAll = "Free all places";
constexpr const char* kNotSure = "Put it on anyway. I know it may not work.";
constexpr Rect kMain{40, 282, 716, 498}, kSide{768, 282, 312, 498}, kShare{40, 792, 1040, 84};
constexpr Rect kCard{kMain.x + 2, kMain.y + 52, kMain.w - 4, kMain.h - 54};
constexpr int kSlidersAPage = 18;
constexpr int kTonesAcross = 11, kEyes = static_cast<int>(std::size(maker::kIrises));
// As the NOTICE files ask: the first line stays exactly as it is
constexpr const char* kCreditLines[] = {
    "Ace is a modified version of parts of Save Garage, not the official one. NotHGM does not make, check or support Ace.",
    "Versions of a hash, the hash checker, NPC tattoos and body piercings: Boyley1996 (https://github.com/Boyley1996)",
    "The list of child pieces, which Ace never puts on: KLVS and Z-ROX",
    "Model names and the list of child models: VANTA / Modmee Character Editor 11.20",
    "Free software under the GNU GPL version 3, with no warranty. The licence and all notices are in the files beside ace.asi.",
    "Made by fans. Not made or approved by Rockstar Games or Take-Two Interactive."};

const char* name_of(Who w) { return w == Who::lucia ? "Lucia" : "Jason"; }
const char* own(Who w) { return w == Who::lucia ? "her" : "his"; }
std::string number(int n)
{
    std::string s = std::to_string(n);
    for (int at = static_cast<int>(s.size()) - 3; at > 0; at -= 3)
        s.insert(static_cast<std::size_t>(at), ",");
    return s;
}
std::uint32_t letters(const std::string& name) // characters, not bytes, as in the draft
{
    return static_cast<std::uint32_t>(std::count_if(name.begin(), name.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
}
std::string hex(std::uint32_t hash)
{
    char text[16];
    std::snprintf(text, sizeof text, "0x%08X", hash);
    return text;
}
std::string count_of(std::size_t which, const std::vector<Choice>& all) // "2 of 5: name"
{
    return std::to_string(which + 1) + " of " + std::to_string(all.size()) + (all[which].name.empty() ? "" : ": " + all[which].name);
}
bool in_colours(const std::vector<Item>& family) // else they only differ in some other way
{
    return std::any_of(family.begin(), family.end(), [&](const Item& i) { return !i.colour.empty() && (i.rgb != family[0].rgb || i.colour != family[0].colour); });
}
std::string id_in(std::string_view words) // the word with 8 hex digits, empty: there is none
{
    std::size_t run = 0;
    for (std::size_t i = 0; i <= words.size(); ++i) {
        const char c = i < words.size() ? words[i] : ' ';
        const char l = static_cast<char>(c | 32);
        if ((c >= '0' && c <= '9') || (l >= 'a' && l <= 'f')) ++run;
        else if (c == ' ' && run == 8) return std::string(words.substr(i - 8, 8));
        else run = 0;
    }
    return {};
}
} // namespace

// ---- state ----
Browse Menu::browse() const { return {{page_, who_, kind_, words_.text, tab_, only_}, selected_ / kCards}; }
const Item* Menu::selected() const
{
    if (!list_ready_)
        return nullptr;
    const std::size_t i = static_cast<std::size_t>(selected_ % kCards);
    return i < shown_->cards.size() ? &on_card(i, true) : nullptr;
}
const std::vector<Item>* Menu::family(std::size_t card) const { return card < shown_->families.size() && shown_->families[card].size() > 1 ? &shown_->families[card] : nullptr; }
const Item& Menu::on_card(std::size_t card, bool chosen) const
{
    const Item& start = shown_->cards[card];
    const ItemId want = chosen && colour_of_ == start.id ? colour_ : on_shown_ == shown_ && shown_->of.query.words.empty() ? on_[card] : 0; // a search shows what it found
    if (const auto* all = want ? family(card) : nullptr)
        for (const Item& item : *all)
            if (item.id == want)
                return item;
    return start;
}
void Menu::look_at_cards()
{
    if (shown_ && (on_shown_ != shown_ || on_view_ != view_)) {
        on_shown_ = shown_;
        on_view_ = view_;
        on_ = {};
        for (std::size_t i = 0; i < shown_->cards.size(); ++i) {
            const auto* all = family(i);
            for (const Item& item : all ? *all : std::vector<Item>{shown_->cards[i]})
                if (worn(item.id))
                    on_[i] = item.id;
        }
    }
    const std::size_t i = static_cast<std::size_t>(selected_ % kCards);
    if (list_ready_ && i < shown_->cards.size() && shown_->cards[i].id != colour_of_) {
        colour_of_ = shown_->cards[i].id;
        colour_ = on_card(i, false).id;
    }
}
const CanGo* Menu::live(const Item& item) const
{
    const Status& s = view_->status;
    if (!piece_page() || !s.ready || !s.why_not.empty() || s.playing != who_ || stopped() || view_->question.who != who_)
        return nullptr;
    const auto it = std::find_if(view_->can_go.begin(), view_->can_go.end(), [&](const CanGo& c) { return c.item == item.id; });
    return it == view_->can_go.end() ? nullptr : &*it;
}
std::string Menu::why_not(const Item& item) const
{
    const CanGo* now = live(item);
    return !now ? item.why : now->now || now->on ? std::string() : now->why;
}
std::string Menu::how_off(std::uint32_t hash, bool again) const
{
    const std::string on = "It is on already.";
    if (hash && look().wearing) // the page Wearing knows what stays on, and why
        for (const WornPiece& p : look().wearing->pieces)
            if (p.hash == hash)
                return on + ' ' + (p.off ? "The Wearing page can take it off." : p.why);
    return again ? on + " Take it off in the items menu." : on;
}
std::string Menu::on_already(const Item& item) const
{
    const CanGo* now = live(item);
    return !now || !now->on || worn(item.id) ? std::string() : how_off(item.hash, label_of(item) == Saves::again);
}
const WornPiece* Menu::on_by_hash() const
{
    const HashPick asked = pick();
    if (!asked.hash || !look().wearing || !can_now() || (view_->question == places_question() && view_->places > 0)) // it is on without the storage place it needs: putting it on again gets one
        return nullptr;
    const auto& all = look().wearing->pieces;
    const auto piece = std::find_if(all.begin(), all.end(), [&](const WornPiece& p) { return p.hash == asked.hash && p.shows; });
    if (piece == all.end() || (asked.version && piece->version != asked.version))
        return nullptr;
    const auto& mine = look().hashes;
    const auto was = std::find_if(mine.begin(), mine.end(), [&](const HashOn& h) { return h.pick.hash == asked.hash; });
    if (was != mine.end() ? was->pick.part != asked.part || was->pick.slot != asked.slot : picked_) // to another place on the body
        return nullptr;
    return &*piece;
}
bool Menu::nothing_to_put(const Item& item) const { return !on_already(item).empty() && (version_ >= item.versions.size() || item.versions.size() < 2 || item.versions[version_].id == live(item)->version); }
const Worn* Menu::worn(ItemId item) const
{
    const auto& all = look().worn;
    const auto it = std::find_if(all.begin(), all.end(), [&](const Worn& w) { return w.item == item; });
    return it == all.end() ? nullptr : &*it;
}
bool Menu::stored(ItemId item) const { return std::find(look().stored.begin(), look().stored.end(), item) != look().stored.end(); }
const WornPiece* Menu::worn_piece(const Item* item) const
{
    if (item && page_ == Page::wearing && look().wearing)
        for (const WornPiece& p : look().wearing->pieces)
            if (p.item.id == item->id)
                return &p;
    if (const SparePiece* s = spare_piece(item))
        return &s->piece;
    return nullptr;
}
const SparePiece* Menu::spare_piece(const Item* item) const
{
    if (item && page_ == Page::wearing && kind_ == kNotOn && look().wearing)
        for (const SparePiece& s : look().wearing->spare)
            if (s.piece.item.id == item->id)
                return &s;
    return nullptr;
}
void Menu::list_worn()
{
    const std::shared_ptr<const Wearing>& now = look().wearing;
    if (worn_shown_ && worn_shown_->of == browse() && worn_of_ == now && worn_shown_->connected == view_->can(Feature::wearing)) {
        shown_ = worn_shown_;
        return;
    }
    const auto lower = [](std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; };
    std::vector<std::string> words;
    for (std::size_t at = 0; at < words_.text.size();) { // every word has to be found, in the name or the hash
        const std::size_t end = std::min(words_.text.find(' ', at), words_.text.size());
        if (end > at)
            words.push_back(lower(words_.text.substr(at, end - at)));
        at = end + 1;
    }
    auto out = std::make_shared<Shown>();
    std::vector<const WornPiece*> found;
    std::array<int, kWearGroups> count{};
    int wont_stay = 0, not_on = 0;
    const auto wanted = [&](const WornPiece& p) {
        const std::string text = lower(p.item.name + ' ' + p.item.worn_by + ' ' + (p.hash ? hex(p.hash) : std::string()) + (p.made_from ? ' ' + hex(p.made_from) : std::string()));
        return std::all_of(words.begin(), words.end(), [&](const std::string& w) { return text.find(w) != std::string::npos; });
    };
    if (now) {
        for (const WornPiece& p : now->pieces) {
            if (!wanted(p))
                continue;
            const bool goes = p.item.saves == Saves::cannot;
            ++count[static_cast<std::size_t>(p.group)];
            wont_stay += goes;
            if (kind_ < 0 || kind_ == static_cast<int>(p.group) || (kind_ == kWontStay && goes))
                found.push_back(&p);
        }
        for (const SparePiece& s : now->spare)
            if (wanted(s.piece)) {
                ++not_on;
                if (kind_ == kNotOn)
                    found.push_back(&s.piece);
            }
    }
    out->connected = view_->can(Feature::wearing);
    out->total = static_cast<int>(found.size());
    out->found.last_from = out->found.pieces = found.size();
    for (std::size_t i = 0; i < kWearGroups; ++i)
        out->kinds.push_back({std::string(kGroups[i]) + (now ? " (" + std::to_string(count[i]) + ")" : std::string())}); // nothing was read: no numbers
    out->kinds.push_back({"Won't stay" + (now ? " (" + std::to_string(wont_stay) + ")" : std::string())});
    out->kinds.push_back({"Not on" + (now ? " (" + std::to_string(not_on) + ")" : std::string())});
    selected_ = std::clamp(selected_, 0, std::max(0, out->total - 1)); // the last one may just have gone
    out->of = browse();
    for (std::size_t i = static_cast<std::size_t>(out->of.page) * kCards; i < found.size() && out->cards.size() < kCards; ++i)
        out->cards.push_back(found[i]->item);
    worn_of_ = now;
    shown_ = worn_shown_ = std::move(out);
}
SwapChoice Menu::choice(const Item& person) const
{
    const SwapChoice& has = person.has;
    return {choice_.face && has.face, choice_.hair && has.hair, choice_.body && has.body, choice_.clothes && has.clothes, choice_.keep_own_skin && has.keep_own_skin,
            choice_.match_body && choice_.face && has.face && !(choice_.body && has.body), no_sunburn(person) && can_lose_sunburn(person)};
}
bool Menu::no_sunburn(const Item& person) const
{
    const Look& now = look();
    if (!now.known || now.person != person.id || !person.has.no_sunburn)
        return choice_.no_sunburn;
    if (want_sunburn_[static_cast<std::size_t>(who_)] == person.id)
        return false;
    return choice_.no_sunburn || !now.sunburn; // on without theirs: "Change again" must not bring it back
}
bool Menu::can_lose_sunburn(const Item& person) const { return look().sunburn || (person.has.no_sunburn && choice_.face && person.has.face); }
HashPick Menu::pick() const
{
    if (!hash_answer_ || !hash_question_ || !(hash_answer_->of == *hash_question_) || !hash_answer_->hash || !(hash_answer_->good || hash_answer_->needs_anyway) || hash_answer_->part == HashPart::none)
        return {};
    const HashAnswer& a = *hash_answer_;
    return {a.hash, a.part, a.slot, hash_version_ < a.versions.size() ? a.versions[hash_version_].id : 0, a.listed || (a.needs_anyway && anyway_)};
}
bool Menu::ready_now(const Item* item) const
{
    const CanGo* now = item && !item->note_here.empty() ? live(*item) : nullptr;
    return now && (now->now || now->on);
}
Saves Menu::label_of(const Item& item) const { const CanGo* now = live(item); return item.saves_here && ((now && now->on) || ready_now(&item) || worn(item.id)) ? *item.saves_here : item.saves; }
PlacesQuestion Menu::places_question() const
{
    if (hash_page())
        return {.who = who_, .hash = pick()};
    const Item* item = colour_page() ? eyes_ ? nullptr : tone() : grid_page() && page_ != Page::wearing ? selected() : nullptr;
    PlacesQuestion out{.who = who_, .item = item ? item->id : 0, .choice = item && page_ == Page::people ? choice(*item) : SwapChoice{}};
    if (piece_page() && list_ready_)
        for (std::size_t i = 0; i < shown_->cards.size(); ++i)
            out.cards.push_back(on_card(i, static_cast<int>(i) == selected_ % kCards).id);
    return out;
}
Menu::Card Menu::card() const
{
    if (view_->busy && view_->reply.how == Reply::How::asking)
        return Card::question;
    if (!checked_code_.empty() && checked_code_ == code_.text && !waiting_)
        return Card::code;
    if (!info_.text.empty() || credits_)
        return credits_ && info_.text.empty() ? Card::credits : Card::info;
    const std::string& offer = look().offer; // it can wait: nothing else is on the screen, and it could be done now
    return !offer.empty() && offer != offer_done_[static_cast<std::size_t>(who_)] && view_->status.playing == who_ && !view_->busy && !waiting_ && view_->status.ready && view_->status.why_not.empty() && view_->status.dont_save.empty()
               ? Card::offer : Card::none;
}
void Menu::close_card()
{
    if (view_ && card() == Card::offer)
        offer_done_[static_cast<std::size_t>(who_)] = look().offer;
    checked_code_.clear();
    info_ = {};
    credits_ = false;
}
bool Menu::nothing_here() const { return grid_page() && list_near_ && (!shown_->connected || !shown_->problem.empty() || (list_ready_ && shown_->cards.empty()) || (page_ == Page::wearing && !look().wearing)); }
bool Menu::can_now() const { const Status& s = view_->status; return s.ready && s.why_not.empty() && s.playing == who_; }
Id Menu::home() const { return card() != Card::none ? static_cast<Id>(kGo) : page_ == Page::patterns ? patterns_.home() : palette_ && piece_page() ? static_cast<Id>(kPalette) : nothing_here() ? static_cast<Id>(kSearch) : grid_page() ? static_cast<Id>(kGrid) : hash_page() ? static_cast<Id>(kBox) : colour_page() ? static_cast<Id>(eyes_ ? kEye : kTone) : kTab + static_cast<int>(page_); }
void Menu::say_news()
{
    const std::string& t = view_->status.news_text;
    const bool good = t.starts_with("Saved.") || t.starts_with("Back on: ") || t.find("put back") != std::string::npos || t.find("put it back") != std::string::npos || t.find("put them back") != std::string::npos;
    say(t, good ? Mood::good : Mood::bad);
    news_said_ = t;
}
void Menu::say(std::string text, Mood mood)
{
    say_ = std::move(text);
    mood_ = mood;
    said_at_ = now_;
}
void Menu::send(Request request)
{
    if (waiting_)
        return say("Still working on the last change.", Mood::quiet);
    waiting_ = true;
    waiting_since_ = now_;
    say_.clear();
    engine_.post(std::move(request));
}
void Menu::start_over()
{
    selected_ = 0;
    last_card_ = -1;
    colour_of_ = 0;
    if (words_.text.find_first_not_of(' ') == std::string::npos)
        tab_ = -1;
}
void Menu::go_to(Page page)
{
    close_card();
    const bool keep = page != page_ && page_ <= Page::people && (has_pieces(page) || (page == Page::people && list_near_ && shown_->found.people)); // the words go along, but not
                                                                                                                  // where they would only hide what is there
    page_ = page;
    patterns_.start_over();
    hash_mode_ = false;
    body_mode_ = BodyMode::pieces;
    clear_filters();
    kinds_scroll_ = 0;
    if (!keep)
        words_.set({});
    words_.all = keep && !words_.text.empty(); // typing starts a new search
    if (mood_ == Mood::bad)
        say_.clear(); // "Putting custom hashes on isn't connected yet" means nothing on another page
    start_over();
}
void Menu::clear_filters()
{
    only_ = {};
    kind_ = tab_ = -1;
    palette_ = false;
    start_over();
}
void Menu::go_who(Who who)
{
    close_card(); // the code was checked for the other one
    who_ = who;
    who_chosen_ = true;
    patterns_.start_over();
    kind_ = -1;
    kinds_scroll_ = 0;
    moving_slider_ = -1;
    colours_begin_ = true;
    on_page_ = 0;
    if (hash_question_) // another body: what was true for the first one may be wrong for this one
        ask_hash(true);
    start_over();
}
void Menu::put()
{
    if (hash_page())
        return put_hash();
    if (colour_page())
        return put_colour();
    if (page_ == Page::wearing) {
        const WornPiece* piece = worn_piece(selected());
        if (piece && !piece->off)
            return say(piece->why, Mood::bad);
        if (piece && piece->slider >= 0)
            return send({.op = Request::Op::slider, .who = who_, .slider = piece->slider, .step = -1});
        if (piece)
            send({.op = Request::Op::take_off_any, .who = who_, .hash = {.hash = piece->hash}});
        return;
    }
    const Item* item = selected();
    if (!item)
        return;
    Request r;
    r.who = who_;
    r.item = item->id;
    if (page_ == Page::people) {
        r.choice = choice(*item);
        if (!r.choice.any())
            return say("Tick at least one thing to change.", Mood::bad);
        r.op = Request::Op::swap;
    } else {
        const Worn* on = worn(item->id);
        if (nothing_to_put(*item))
            return say(on_already(*item), Mood::quiet);
        if (const CanGo* now = live(*item); !on && !item->why.empty() && now && !now->now && !now->on)
            return say(item->name + ": " + now->why, Mood::bad); // what the gray card says
        r.version = version_ < item->versions.size() ? item->versions[version_].id : 0;
        r.op = on && (item->versions.size() < 2 || on->version == r.version) ? Request::Op::take_off : Request::Op::put_on;
    }
    send(std::move(r));
}
void Menu::put_hash()
{
    if (!view_->can(Feature::hashes)) // the engine says so
        return send({.op = Request::Op::put_on_hash, .who = who_});
    if (!hash_answer_)
        return say("Paste a hash and press Check first.", Mood::bad);
    if (!hash_answer_->good && !hash_answer_->needs_anyway)
        return say(hash_answer_->hash ? "This hash can't go on here. The text under the box says why." : "Paste a hash and press Check first.", Mood::bad);
    const HashPick p = pick();
    if (!p.hash)
        return say("Pick where it goes first.", Mood::bad);
    if (const WornPiece* on = on_by_hash())
        return say(how_off(p.hash, on->item.saves == Saves::again), Mood::quiet);
    if (hash_answer_->needs_anyway && !p.anyway)
        return say(std::string("Tick \"") + kNotSure + "\" first.", Mood::bad);
    send({.op = Request::Op::put_on_hash, .who = who_, .hash = p});
}
bool Menu::tone_on(int which) const
{
    const Colours& c = look().colours;
    return c.known && (which ? which <= tones() && (*shown_->tones)[static_cast<std::size_t>(which - 1)].hash == c.tone : c.normal_known && c.tone == c.normal_tone);
}
bool Menu::eye_on(int which) const
{
    const Colours& c = look().colours;
    return c.eyes_known && (which ? maker::kIrises[which - 1].picture == c.iris : c.normal_eyes);
}
std::string Menu::colour_why() const
{
    const Colours& c = look().colours;
    if (eyes_)
        return eye_ ? c.why_eyes : std::string();
    return tone() ? tone()->why : c.known && !c.normal_known ? "Ace can't tell the normal skin tone of this face." : std::string();
}
void Menu::put_colour()
{
    if (colour_on())
        return say("It is on already.", Mood::quiet);
    if (const std::string why = colour_why(); !why.empty() && can_now())
        return say(why, Mood::bad);
    if (eyes_)
        return send({.op = Request::Op::eye_colour, .who = who_, .picture = eye_ ? maker::kIrises[eye_ - 1].picture : 0});
    if (tone_ && !tone())
        return;
    send({.op = Request::Op::skin_tone, .who = who_, .hash = {.hash = tone() ? tone()->hash : 0}});
}
void Menu::hash_from_search()
{
    const std::string id = "0x" + id_in(words_.text);
    go_to(Page::people);
    words_.set({});
    hash_mode_ = true;
    box_.set(id);
    ui_.focus = kBox;
    entered_ = true; // checked at once, and Enter puts it on
    ask_hash(true);
}
void Menu::ask_hash(bool choose)
{
    if (choose && !picked_) { // the shoes' slot of the last hash would push the shoes out
        part_ = HashPart::none;
        slot_ = 0;
    }
    hash_question_ = HashQuestion{who_, box_.text, part_, slot_, choose};
    loader_.check_hash(*hash_question_);
}
void Menu::forget_hash()
{
    hash_question_.reset();
    hash_answer_.reset();
}
void Menu::read_hash_answer()
{
    const std::shared_ptr<const HashAnswer> a = loader_.hash_answer();
    if (!a || a == hash_answer_ || !hash_question_ || !(a->of == *hash_question_))
        return;
    if (a->of.choose) {
        hash_version_ = a->version;
        anyway_ = false;
        if (a->good && entered_ && ui_.focus == kBox) { // Enter checks, Enter again puts it on, as in the lists
            ui_.focus = kPut;
            ui_.ring = true;
        }
    }
    hash_answer_ = a;
    if (a->part != HashPart::none) {
        picked_ = picked_ && part_ == a->part && slot_ == a->slot;
        part_ = a->part;
        slot_ = a->slot;
    }
}

void Menu::read_answers(double now)
{
    if (view_->answers != answers_) {
        answers_ = view_->answers;
        const Reply& reply = view_->reply;
        const Request& asked = view_->asked;
        const bool ended = reply.how != Reply::How::working;
        if (ended)
            waiting_ = false;
        const bool good = reply.how == Reply::How::done;
        if (reply.how == Reply::How::asking) {
            asked_at_ = now;
            ui_.focus = kGo;
            say("Ace has a question.", Mood::quiet);
        } else if (asked.op == Request::Op::slider) {
            if (ended && slider_sent_)
                moved_at_ = now; // the wanted step stays for the moment until the game's own arrives
            if (!good && ended && slider_sent_)
                moving_slider_ = -1; // jump back to what is true
            if (ended && !reply.text.empty())
                tell(reply, good ? Mood::good : Mood::bad);
        } else if (good && asked.op == Request::Op::export_code) {
            loader_.copy(reply.code, reply.text);
        } else if (good && asked.op == Request::Op::check_code) {
            checked_code_ = asked.text;
            code_says_ = reply;
            code_tick_ = false;
            npc_ = npc_page_ = 0;
            npc_ticks_.clear();
            for (const CodeNpc& npc : reply.npcs) {
                npc_ticks_.emplace_back();
                for (const CodePart& part : npc.parts)
                    npc_ticks_.back().push_back(part.why.empty());
            }
            while (npc_ + 1 < static_cast<int>(reply.npcs.size()) && !reply.npcs[static_cast<std::size_t>(npc_)].problem.empty())
                ++npc_; // the first one that can go on
            if (!reply.npcs.empty())
                ui_.focus = kGo, say("Tick what you want, then press Put on.", Mood::good);
            else
            say("Press the arrow again to use it.", Mood::good);
        } else {
            if (ended && asked.op == Request::Op::import_code) {
                checked_code_.clear();
                if (good && code_says_.npcs.size() < 2) // of several codes the next one may be wanted too
                    code_.set({});
            }
            if (ended && asked.op == Request::Op::swap && reply.text == "This look is already on.") {
                Reply more = reply;
                more.text += " With these ticks there is nothing to change.";
                tell(more, Mood::quiet);
            } else if (ended)
                tell(reply, good ? Mood::good : Mood::bad);
            else
                say(reply.text, Mood::quiet);
        }
    }
    if (const Status& s = view_->status; s.news != news_) {
        news_ = s.news;
        if (s.news_text.empty()) { // a save was loaded: what was said about the one before is old
            if (say_ == news_said_)
                say_.clear();
        } else if (!waiting_ && !(s.news_text.starts_with("Saved.") && mood_ == Mood::bad && !say_.empty() && say_ != news_said_ && now - said_at_ < 15)) // the autosave comes a second after "Nothing was changed.": nobody could read why
            say_news();
    }
    if (waiting_ && now - waiting_since_ > 1.5 && GetTickCount64() - engine_.last_tick() > 1500)
        say("Waiting for the game. It has to be running, not paused.", Mood::quiet);
    if (bool ok = false; true) {
        std::string text;
        if (loader_.copied(ok, text))
            say(ok ? text : "Nothing was copied: another program is using the clipboard. Try again.", ok ? Mood::good : Mood::bad);
    }
    int field = 0;
    if (std::string text; loader_.pasted(field, text)) {
        const bool npc = std::exchange(npc_paste_, false) && field == kCode;
        if (text.empty())
            say(npc ? "Copy an NPC code first, then press this again." : "There is no text to paste.", Mood::bad);
        if (!text.empty() && (npc || (field == kBox && text.find("npc.") != std::string::npos))) { // in the hash box it means the same
            code_.set({});
            code_.insert(text);
            return check_code();
        }
        if (!patterns_.pasted(field, text))
            (field == kCode ? code_ : field == kBox ? box_ : words_).insert(text);
        if (field == kSearch)
            start_over();
        if (field == kBox && !text.empty())
            forget_hash();
        if (field == kCode)
            checked_code_.clear();
    }
}

void Menu::tell(const Reply& all_of_it, Mood mood)
{
    Reply reply = all_of_it;
    info_ = {}; // what was said about the change before is old now, also after Undo
    if (mood == Mood::good) // general advice once is enough, and the number of places is on the screen anyway
        std::erase_if(reply.lines, [&](const std::string& line) {
            return line.find("of the 23 places") != std::string::npos || (line.find("gone") == std::string::npos && !told_.insert(line).second);
        });
    std::string all = reply.text;
    for (const std::string& line : reply.lines)
        all += ' ' + line;
    if (reply.lines.empty() || ui_.p.wrap(all, 13, regular, say_room_, 3).size() < 3)
        return say(std::move(all), mood);
    info_ = reply;
    info_bad_ = mood == Mood::bad;
    ui_.focus = kGo;
    say(reply.text, mood);
}
void Menu::import(bool ticked)
{
    Request request{.op = Request::Op::import_code, .who = who_, .text = code_.text, .ticked = ticked};
    if (static_cast<std::size_t>(npc_) < code_says_.npcs.size()) {
        const auto& parts = code_says_.npcs[static_cast<std::size_t>(npc_)].parts;
        request.npc.which = npc_;
        for (std::size_t i = 0; i < parts.size(); ++i)
            if (!npc_ticks_[static_cast<std::size_t>(npc_)][i])
                request.npc.without.insert(request.npc.without.end(), parts[i].pieces.begin(), parts[i].pieces.end());
    }
    send(std::move(request));
}
void Menu::send_slider()
{
    if (moving_slider_ < 0 || slider_sent_ || ui_.mouse.down || now_ - moved_at_ < .2)
        return;
    slider_sent_ = true;
    engine_.post({.op = Request::Op::slider, .who = who_, .slider = moving_slider_, .step = moving_step_});
}

// ---- one frame ----
void Menu::draw(const vise_draw_api_v1* d, double now, double dt, bool fresh)
{
    Painter& p = ui_.p;
    if (!p.begin(d))
        return;
    now_ = now;
    std::vector<KeyEvent> keys;
    input_.frame(p.vw, p.vh, fresh, ui_.mouse, keys);
    ui_.begin(keys, fresh);
    view_ = engine_.view();
    if (fresh) {
        waiting_ = false;
        answers_ = view_->answers;
        moving_slider_ = -1;
        who_chosen_ = false;
        film_from_.reset();
        film_moved_ = film_waits_ = false;
        code_.limit = 16000;
        box_.limit = 1200;
        anyway_ = false;
        choice_ = {}; // everything ticked: what most people want, and no surprise from last time
        want_sunburn_ = {};
        close_card();
        offer_done_ = {};
        offering_ = false;
        news_ = view_->status.news;
        ui_.focus = home();
        if (view_->news_at && GetTickCount64() - view_->news_at < 60'000) // the player saved with the menu closed and looks if it worked
            say_news();
        else
            say("Use mouse or keyboard. A controller does not work in Ace.", Mood::quiet);
    }
    if (!who_chosen_ && view_->status.playing && *view_->status.playing != who_) {
        go_who(*view_->status.playing);
        who_chosen_ = false;
        film_from_.reset(); // the player did not go there
        film_moved_ = false;
    }
    read_answers(now);
    const Card up = card();
    if (up == Card::offer && !offering_) { // it comes by itself, perhaps under a finger
        asked_at_ = now;
        offer_waits_ = true;
    }
    offering_ = up == Card::offer;
    if (offering_ && offer_waits_ && now - asked_at_ > .35) { // the buttons can be used from now on
        offer_waits_ = false;
        ui_.focus = kGo;
    }
    can_answer_ = (up != Card::question && up != Card::offer) || now - asked_at_ > .35; // Enter was still going down when the question came
    if (offering_ && !can_answer_)
        (void)ui_.key(VK_RETURN), (void)ui_.key(VK_SPACE); // and it is not meant for another button either
    ui_.only = up == Card::question ? std::optional(kCard) : std::nullopt;

    if (ui_.key(VK_ESCAPE)) {
        if (up == Card::question) {
            engine_.answer(false);
        } else if (up != Card::none && ui_.focus != kCode) {
            close_card();
            say({}, Mood::quiet);
        } else if (page_ == Page::patterns && ui_.focus != kCode && patterns_.back()) { // one step back
        } else if (palette_ && piece_page()) {
            palette_ = false;
            ui_.focus = kColour;
        } else if (ui_.focus == kSearch && nothing_here() && !words_.text.empty()) { // the way out of a search that finds nothing
            words_.set({});
            start_over();
        } else if (ui_.focus == kBox)
            ui_.focus = kCheck;
        else if ((ui_.focus == kSearch || ui_.focus == kCode) && ui_.focus != home())
            ui_.focus = home();
        else
            input_.set_open(false);
    }
    if (up != Card::question && ui_.key('Z', VISE_KEY_MOD_CTRL) && view_->status.can_undo)
        send({.op = Request::Op::undo, .who = who_});
    if (up == Card::none && ui_.focus != kSearch && ui_.focus != kCode && ui_.focus != kBox) { // just start typing to search, or paste a hash
        const bool paste = hash_page() && ui_.key('V', VISE_KEY_MOD_CTRL);
        if (page_ == Page::patterns)
            patterns_.type();
        if (hash_page() && (paste || ui_.has_text())) {
            ui_.focus = kBox;
            box_.all = !box_.text.empty(); // a new hash takes the place of the old one
            if (paste)
                loader_.paste_into(kBox);
        } else if (ui_.has_text() && grid_page()) {
            ui_.focus = kSearch;
            words_.all = !words_.text.empty(); // a new search takes the place of the old one
            palette_ = false;
        }
    }
    shown_ = loader_.shown();
    if (page_ == Page::wearing)
        list_worn();
    list_near_ = shown_ && shown_->of.query.page == page_ && shown_->of.query.who == who_;
    list_ready_ = list_near_ && shown_->of == browse();
    if (list_ready_ && selected_ >= shown_->total)
        selected_ = std::max(0, shown_->total - 1);
    ui_.home(home()); // now that it is known if there is a card to go to
    look_at_cards();
    read_hash_answer();
    if (const Item* item = grid_page() ? selected() : nullptr; item && item->id != version_of_) {
        version_of_ = item->id;
        version_ = 0;
        if (const Worn* on = worn(item->id))
            for (std::size_t i = 0; i < item->versions.size(); ++i)
                if (item->versions[i].id == on->version)
                    version_ = i;
        version_told_ = false;
    }
    if (const Item* item = grid_page() ? selected() : nullptr; item && on_already(*item).empty()) {
        version_told_ = false;
    } else if (item && !std::exchange(version_told_, true)) { // begin with the one that is on, once, when the game has said which
        for (std::size_t i = 0; i < item->versions.size(); ++i)
            if (item->versions[i].id == live(*item)->version)
                version_ = i;
    }

    art_.begin(p, now, dt);
    backdrop();
    header();
    warnings();
    main_panel(now);
    side_panel();
    share_panel();
    send_slider();
    film();
    ui_.end();
    ui_.pointer();

    if (page_ == Page::patterns)
        patterns_.look_up();
    else if (page_ <= Page::people)
        loader_.look_up(browse());
    engine_.ask_places(places_question());
}

void Menu::film()
{
    const Painter& p = ui_.p;
    const Mouse& mouse = ui_.mouse;
    const Rect free{room::free, p.stage_y(0), p.stage_x(p.vw) - room::free, p.stage_y(p.vh) - p.stage_y(0)};
    // Where to look: at the chosen card. While something goes on or off the camera stays where it is
    const bool waits = waiting_ || view_->busy;
    if (!waits || !film_waits_) {
        const Item* item = piece_page() ? selected() : nullptr; // a skin tone is looked at on the whole body
        const std::pair<Browse, int> at{browse(), selected_};
        if (!film_from_)
            film_from_ = at;
        film_moved_ = film_moved_ || !(at == *film_from_);
        wish_ = {};
        wish_.page = static_cast<int>(page_) * 3 + (hash_page() || slider_page() ? 1 : colour_page() ? 2 : 0);
        wish_.face = colour_page() && eyes_;
        wish_.item = page_ == Page::patterns ? patterns_.looks_at() : film_moved_ && item ? item->id : 0;
        wish_.stay = film_moved_ && (page_ >= Page::cars || (piece_page() && !item && !list_ready_)); // the list is still being looked up
    }
    film_waits_ = waits;
    FilmWish wish = wish_;
    wish.free_from = std::clamp(p.sx(room::free) / p.vw, 0.f, .95f);
    wish.aspect = p.vw / p.vh;
    if (ui_.clicked(free))
        turning_ = true;
    else if (!mouse.down)
        turning_ = false;
    else if (turning_) { // the character follows the mouse
        wish.turn = -(mouse.x - turn_x_) / p.vh * 240;
        wish.tilt = (mouse.y - turn_y_) / p.vh * 60;
    }
    turn_x_ = mouse.x;
    turn_y_ = mouse.y;
    if (ui_.over(free))
        wish.zoom = mouse.wheel;
    engine_.watch(wish);
}

void Menu::backdrop()
{
    // Black behind the menu, nothing over the character, and a little shade at the bottom for the hill.
    const Painter& p = ui_.p;
    const vise_draw_api_v1* d = p.d;
    const float solid = p.sx(room::solid), clear = p.sx(room::free), shade = p.sy(770);
    film_ = engine_.film();
    if (GetTickCount64() - film_.at > 500) // the ticks have stopped: nobody is left in the dark
        film_ = {};
    if (film_.dark > 0) // first, so that everything of the menu is over it
        d->draw_rect(d->ctx, solid, 0, p.vw - solid, p.vh, 0, 0, 0, film_.dark, 0);
    if (*film_.line) {
        const float middle = (room::free + p.stage_x(p.vw)) / 2, width = std::min(p.stage_x(p.vw) - room::free - 40, 460.f);
        float y = 420;
        for (const std::string& line : ui_.p.wrap(film_.line, 18, semibold, width, 4))
            ui_.p.text(middle, y, line, 18, semibold, ink::soft, centre), y += 26;
    }
    d->draw_rect(d->ctx, 0, 0, solid, p.vh, 0, 0, 0, .97f, 0);
    d->draw_rect_gradient(d->ctx, solid, 0, clear - solid, p.vh, 0, 0, 0, .97f, 0, 0, 0, 0, VISE_GRADIENT_HORIZONTAL);
    d->draw_rect_gradient(d->ctx, solid, shade, p.vw - solid, p.vh - shade, 0, 0, 0, 0, 0, 0, 0, .8f, VISE_GRADIENT_VERTICAL);
    art_.background(p);
}

void Menu::header()
{
    Painter& p = ui_.p;
    const Status& status = view_->status;
    const Look& now = look();
    const bool can = view_->can(Feature::places), known = can && status.ready && now.known;
    const std::string big = known ? std::to_string(free_of(now)) : "--";

    PictureJob job;
    job.type = PictureJob::Type::big_words;
    job.words = big;
    job.k = p.k;
    job.key = big + '/' + std::to_string(p.k);
    const std::string key = job.key;
    const float w = std::floor(340 * p.k), h = std::floor(216 * p.k);
    art_.want(std::move(job));
    if (!art_.picture(p, PictureJob::Type::big_words, key, p.sx(40), p.sy(20), w, h)) {
        p.text(48, 58, "ace", 64, bold, ink::white);
        p.text(44, 182, big, 112, bold, ink::white);
    }

    float x = 206;
    for (const Who who : {Who::jason, Who::lucia}) {
        const Rect r{x, 44, p.width(name_of(who), 15, semibold) + 28, 32};
        if (ui_.pill(kWho + static_cast<int>(who), r, name_of(who), who == who_))
            go_who(who), after_mouse();
        x = r.right() + 4;
    }
    if (kDemo) {
        const std::string_view text = "DEMO: nothing changes in the game";
        const Rect r{x + 14, 47, p.width(text, 13, semibold) + 20, 26};
        p.edge(r, ink::hot, 6);
        p.text(r.cx(), r.cy(), text, 13, semibold, ink::white, centre);
    }
    {
        const Rect r{kSide.right() - ui_.small_width("Credits"), 46, ui_.small_width("Credits"), 28};
        if (ui_.small_button(kCredits, r, "Credits")) {
            close_card();
            credits_ = true;
            ui_.focus = kGo;
        }
    }
    if (film_.on && film_.dark < .5f && status.playing)
        p.text(kSide.right(), 92, std::string("Drag ") + name_of(*status.playing) + " to turn. Scroll to zoom.", 13, regular, ink::soft, right);
    std::string tag = "Every change shows on your character right away.";
    if (!status.dont_save.empty())
        tag = status.why_not.empty() ? "Read the red note first." : "Ace changes nothing until then.";
    else if (status.blocked && status.ready)
        tag = "You can look around.";
    else if (std::none_of(view_->connected.begin(), view_->connected.end(), [](bool on) { return on; }))
        tag = "This version only shows the menu. It can't change anything yet.";
    else if (view_->read && !status.ready)
        tag = status.why_not.empty() || status.blocked ? "Load a save to start. Ace changes nothing until then." : status.why_not;
    else if (status.playing && *status.playing != who_)
        tag = std::string("You are playing as ") + name_of(*status.playing) + ". Switch to " + name_of(who_) + " in the game to see " + own(who_) + " changes.";
    else if (!status.why_not.empty() && !status.blocked && !view_->busy)
        tag = status.why_not;
    else if (status.unsaved)
        tag = "Not in a save yet. Save the game to keep what you changed.";
    p.text(51, 109, tag, 17, regular, ink::soft);
    const std::string where = known ? std::string(now.free_places < 0 ? "of 23 storage places free on " : "storage places free on ") + name_of(who_)
                              : !can ? "Storage places aren't connected yet"
                              : !status.ready && (status.playing || !status.dont_save.empty()) ? "The storage places can't be read right now" // a save is loaded
                              : !status.ready ? "Load a save to see the storage places"
                                              : std::string("The storage places of ") + name_of(who_) + " aren't read yet";
    p.text(51, 252, where, 17, regular, ink::soft);
}

// "Don't save" can't be overlooked: a full red field, large words. The others are dark with a red edge.
void Menu::box(Painter& p, Rect r, std::string_view title, std::string_view text, bool red)
{
    if (red) {
        p.glow(r, rgb(0xFF283A, .5f), 14, 26);
        p.fill(r, rgb(0xB40F20), 14);
        p.edge(r, rgb(0xFF8B95), 14, 2);
    } else {
        p.fill(r, rgb(0x0C0406, .92f), 14);
        p.edge(r, rgb(0xFF4854, .6f), 14);
    }
    float y = r.y + (red ? 30.f : 24.f);
    if (!title.empty()) {
        p.text(r.x + 22, y, title, red ? 28.f : 17.f, bold, ink::white);
        y += red ? 32.f : 24.f;
    }
    const float size = red ? 18.f : 15.f, step = red ? 23.f : 21.f;
    const int room = std::max(1, static_cast<int>((r.bottom() - 6 - y + step * .5f) / step));
    for (const std::string& line : p.wrap(text, size, semibold, r.w - 44, room)) {
        p.text(r.x + 22, y, line, size, semibold, red ? ink::white : ink::soft);
        y += step;
    }
}
float Menu::red_height(Painter& p, float w, std::string_view text)
{
    return std::max(104.f, 60 + 23 * static_cast<float>(p.wrap(text, 18, semibold, w - 44, 4).size()));
}
constexpr std::string_view kStayTitle = "Don't switch characters yet", kStayText = "Ace is still changing your character. It tells you when it's done.";
void Menu::warnings()
{
    const Status& s = view_->status;
    constexpr Rect at{400, 128, 680, 104};
    if (!s.dont_save.empty()) {
        const float h = red_height(ui_.p, at.w, s.dont_save); // it grows upwards, the sentence there is short then
        box(ui_.p, {at.x, at.bottom() - h, at.w, h}, "DON'T SAVE", s.dont_save, true);
    }
    else if (!s.wait.empty())
        box(ui_.p, at, s.wait.starts_with("Don't") ? "Don't save yet" : "Wait before you save", s.wait, false);
    else if (view_->stay)
        box(ui_.p, at, kStayTitle, kStayText, false);
    else if (s.blocked)
        box(ui_.p, at, "Ace only looks", s.why_not, false);
    else if (!look().note.empty())
        box(ui_.p, at, name_of(who_), look().note, false);
}
void Menu::notice(const vise_draw_api_v1* d)
{
    Painter& p = closed_;
    if (!p.begin(d))
        return;
    const std::shared_ptr<const View> v = engine_.view();
    const Status& s = v->status;
    Rect r{480, 20, 640, 104}; // top middle: the map, help texts and money are in the corners
    if (!s.dont_save.empty() || !s.wait.empty()) {
        const bool red = !s.dont_save.empty();
        r.h = red ? red_height(p, r.w, s.dont_save) : 80;
        box(p, r, red ? "DON'T SAVE" : s.wait.starts_with("Don't") ? "Don't save yet" : "Wait before you save", red ? s.dont_save : s.wait, red);
        r.y = r.bottom() + 10;
    }
    if (v->stay) {
        r.h = 80;
        box(p, r, kStayTitle, kStayText, false);
        r.y = r.bottom() + 10;
    }
    if (!v->toast.empty() && GetTickCount64() < v->toast_until && v->toast != s.dont_save) {
        r.h = p.wrap(v->toast, 15, semibold, r.w - 44, 2).size() > 1 ? 64.f : 44.f;
        box(p, r, {}, v->toast, false);
    }
}

void Menu::card_panel()
{
    Painter& p = ui_.p;
    const Card what = card();
    if (what == Card::code && !code_says_.npcs.empty())
        return npc_card();
    const Reply& r = what == Card::question ? view_->reply : what == Card::code ? code_says_ : info_;
    const float x = kCard.x + 20, w = kCard.w - 40, buttons = kCard.bottom() - 62;
    float y = kCard.y + 34;
    const char* title = what == Card::offer ? "After this load" : what == Card::question ? "One question first" : what == Card::code ? "What is in this code" : what == Card::credits ? "Credits" : info_bad_ ? "This did not work" : "Good to know";
    p.text(x, y, title, 24, bold, ink::white);
    y += 36;
    const std::string_view text = what == Card::credits ? std::string_view("Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage)") : what == Card::offer ? std::string_view(look().offer) : std::string_view(r.text);
    for (const std::string& line : p.wrap(text, 16, semibold, w, what == Card::question ? 6 : 4)) { // a question is never cut
        p.text(x, y, line, 16, semibold, ink::white);
        y += 23;
    }
    y += 8;
    const bool ticks = what == Card::code && !code_says_.tick.empty();
    const float end = buttons - 14 - (ticks ? 36.f : 0.f);
    const std::size_t n = what == Card::offer ? 0 : what == Card::credits ? std::size(kCreditLines) : std::all_of(r.lines.begin(), r.lines.end(), [&](const std::string& l) { return r.text.find(l) != std::string::npos; }) ? 0 : r.lines.size(); // names that the sentence says already
    for (std::size_t i = 0; i < n; ++i) {
        const auto& lines = p.wrap(what == Card::credits ? std::string_view(kCreditLines[i]) : std::string_view(r.lines[i]), 14.5f, regular, w - 16, 3);
        const float high = 20 * static_cast<float>(lines.size()) + 4;
        if (y + high + (i + 1 < n ? 20.f : 0.f) > end) {
            p.text(x + 16, y, "and " + std::to_string(n - i) + " more", 14.5f, regular, ink::quiet);
            break;
        }
        p.fill({x + 2, y - 2, 5, 5}, ink::bar1, 2.5f);
        for (std::size_t j = 0; j < lines.size(); ++j)
            p.text(x + 16, y + 20 * static_cast<float>(j), lines[j], 14.5f, regular, ink::soft);
        y += high;
    }
    if (ticks)
        ui_.check(kCodeTick, {x, buttons - 40, w, 28}, code_says_.tick, code_tick_);
    if (what == Card::info || what == Card::credits) {
        if (ui_.big_button(kGo, {x, buttons, 150, 42}, "OK", true))
            close_card();
        return;
    }
    const bool offer = what == Card::offer;
    const bool go = ui_.big_button(kGo, {x, buttons, 190, 42}, offer ? "Put back on" : "Go on", true, can_answer_), stop = ui_.big_button(kStop, {x + 204, buttons, 150, 42}, offer ? "Leave it off" : "Stop", false, can_answer_);
    if (offer) {
        if (go || stop) {
            close_card(); // it doesn't come again while the menu is open, also when this fails
            send({.op = Request::Op::give_back, .who = who_, .ticked = go});
        }
    } else if (what == Card::question) {
        if (go || stop)
            engine_.answer(go);
    } else if (go) {
        import(code_tick_);
    } else if (stop) {
        close_card();
        say("Nothing was changed.", Mood::quiet);
    }
}

// NPC codes: what goes on is ticked by group or piece by piece
void Menu::npc_card()
{
    Painter& p = ui_.p;
    constexpr int kRows = 8, kPieces = kRows * 2;
    const int codes = static_cast<int>(code_says_.npcs.size());
    const CodeNpc& npc = code_says_.npcs[static_cast<std::size_t>(npc_)];
    std::vector<bool>& ticks = npc_ticks_[static_cast<std::size_t>(npc_)];
    const float x = kCard.x + 20, w = kCard.w - 40, buttons = kCard.bottom() - 62;
    float y = kCard.y + 34, room = w;
    if (codes > 1) {
        const std::string label = "Next code (" + std::to_string(npc_ + 1) + " of " + std::to_string(codes) + ")";
        const float wide = ui_.small_width(label);
        room -= wide + 12;
        if (ui_.small_button(kNpcOther, {x + w - wide, y - 14, wide, 28}, label)) {
            npc_ = (npc_ + 1) % codes;
            npc_page_ = 0;
            return; // drawn from the next frame on
        }
    }
    p.text(x, y, p.fit(npc.name, 24, bold, room), 24, bold, ink::white);
    y += 33;
    int ticked = 0, places = 0, out = 0;
    const CodePart* first_out = nullptr;
    for (std::size_t i = 0; i < npc.parts.size(); ++i) {
        ticked += ticks[i];
        places += ticks[i] ? npc.parts[i].places : 0;
        if (!npc.parts[i].why.empty() && ++out == 1)
            first_out = &npc.parts[i];
    }
    const auto lines = [&](std::string_view text, Color c, int most) {
        for (const std::string& line : p.wrap(text, 14.5f, regular, w, most)) {
            p.text(x, y, line, 14.5f, regular, c);
            y += 20;
        }
    };
    if (!npc.problem.empty()) {
        lines(npc.problem, ink::white, 5);
    } else {
        lines(places ? "What is ticked needs up to " + number(places) + (places == 1 ? " storage place, " : " storage places, ") + number(npc.free) + (npc.free == 1 ? " is" : " are") + " free." + (places > npc.free ? " Untick something to keep the rest." : "")
                     : std::string("What is ticked needs no storage place."), places > npc.free ? ink::bad : ink::soft, 1);
        if (first_out)
            lines((out == 1 ? "1 can't go on. " : number(out) + " can't go on. ") + first_out->name + ": " + first_out->why, ink::quiet, 1);
        for (const std::string& line : code_says_.lines)
            if (codes == 1 && y < kCard.y + 110)
                lines(line, ink::quiet, 1);
        y += 12;
        float at = x;
        for (int g = 0; g < 4; ++g) {
            int all = 0, on = 0;
            for (std::size_t i = 0; i < npc.parts.size(); ++i)
                if (npc.parts[i].group == g && npc.parts[i].why.empty())
                    ++all, on += ticks[i];
            const std::string label = std::string(kNpcGroups[g]) + (all ? "  " + std::to_string(on) + " of " + std::to_string(all) : "");
            bool value = on > 0;
            if (ui_.check(kNpcGroup + g, {at, y - 14, w / 4 - 8, 28}, label, value, all > 0))
                for (std::size_t i = 0; i < npc.parts.size(); ++i)
                    if (npc.parts[i].group == g && npc.parts[i].why.empty())
                        ticks[i] = value;
            at += w / 4;
        }
        y += 20;
        p.fill({x, y, w, 1}, ink::edge, 0);
        y += 18;
        const int n = static_cast<int>(npc.parts.size()), pages = std::max(1, (n + kPieces - 1) / kPieces);
        npc_page_ = std::clamp(npc_page_, 0, pages - 1);
        for (int i = 0; i < kPieces && npc_page_ * kPieces + i < n; ++i) {
            const std::size_t k = static_cast<std::size_t>(npc_page_ * kPieces + i);
            const CodePart& part = npc.parts[k];
            const float half = w / 2 - 12, left = x + (i < kRows ? 0 : w / 2 + 12), line = y + 26 * static_cast<float>(i % kRows);
            const bool good = part.why.empty();
            const char* says = !good ? "Can't go on" : part.saves == Saves::cannot ? "Can't be saved" : part.saves == Saves::again ? "Off after loading" : part.saves == Saves::untested ? "Untested" : part.saves == Saves::should ? "Should save" : "Saves";
            const float label = p.width(says, 13, regular);
            bool value = ticks[k];
            if (ui_.check(kNpcPiece + i, {left, line - 13, half - label - 24, 26}, part.name, value, good))
                ticks[k] = value;
            p.text(left + half - label, line, says, 13, regular, ink::quiet);
            dot(left + half - label - 11, line, good ? part.saves : Saves::no_way);
        }
        if (pages > 1) {
            const std::string where = number(npc_page_ + 1) + " of " + number(pages);
            const float next = ui_.small_width("More"), back = ui_.small_width("Back"), middle = p.width(where, 14, regular);
            float to = x + w - next - middle - back - 12;
            if (ui_.small_button(kNpcBack, {to, buttons + 7, back, 28}, "Back", npc_page_ > 0) || (npc_page_ > 0 && ui_.key(VK_PRIOR)))
                --npc_page_;
            to += back + 6;
            p.text(to, buttons + 21, where, 14, regular, ink::quiet);
            to += middle + 6;
            if (ui_.small_button(kNpcMore, {to, buttons + 7, next, 28}, "More", npc_page_ + 1 < pages) || (npc_page_ + 1 < pages && ui_.key(VK_NEXT)))
                ++npc_page_;
            if (ui_.over(kCard) && ui_.mouse.wheel != 0)
                npc_page_ = std::clamp(npc_page_ + (ui_.mouse.wheel > 0 ? -1 : 1), 0, pages - 1);
        }
    }
    const bool go = ui_.big_button(kGo, {x, buttons, 190, 42}, "Put on", true, npc.problem.empty() && ticked > 0), stop = ui_.big_button(kStop, {x + 204, buttons, 150, 42}, "Stop", false);
    if (go) {
        import(false);
    } else if (stop) {
        close_card();
        say("Nothing was changed.", Mood::quiet);
    }
}

void Menu::dot(float x, float y, Saves saves) // x, y is the middle
{
    Painter& p = ui_.p;
    const Rect r{x - 4.5f, y - 4.5f, 9, 9};
    switch (saves) {
    case Saves::itself: p.fill(r, ink::white, 4.5f); break;
    case Saves::should: // a ring with a dot: nearly the full one
        p.edge(r, ink::white, 4.5f, 1.2f);
        p.fill({x - 1.8f, y - 1.8f, 3.6f, 3.6f}, ink::white, 1.8f);
        break;
    case Saves::uses_place:
        p.clip({r.x, r.y, 4.5f, 9});
        p.fill(r, ink::white, 4.5f);
        p.unclip();
        p.edge(r, ink::white, 4.5f, 1.2f);
        break;
    case Saves::untested:
        for (int i = 0; i < 6; ++i) {
            const float a = static_cast<float>(i) * 1.0472f, b = a + .5f;
            p.line(x + 4.2f * std::cos(a), y + 4.2f * std::sin(a), x + 4.2f * std::cos(b), y + 4.2f * std::sin(b), ink::quiet, 1.4f);
        }
        break;
    case Saves::no_way: // a bar in a ring: no entry
        p.edge(r, ink::quiet, 4.5f, 1.2f);
        p.line(x - 2.6f, y, x + 2.6f, y, ink::quiet, 1.6f);
        break;
    case Saves::cannot:
        p.edge(r, ink::bar1, 4.5f, 1.2f);
        p.line(x - 3, y - 3, x + 3, y + 3, ink::bar1, 1.6f);
        break;
    case Saves::again: // most of a ring, with the head of an arrow: once more
        for (int i = 0; i < 9; ++i) {
            const float a = -.6f + static_cast<float>(i) * .55f, b = a + .56f;
            p.line(x + 4 * std::cos(a), y + 4 * std::sin(a), x + 4 * std::cos(b), y + 4 * std::sin(b), ink::white, 1.3f);
        }
        p.line(x + 3.3f, y - 2.2f, x + 4.4f, y - 5, ink::white, 1.3f);
        p.line(x + 3.3f, y - 2.2f, x + .5f, y - 2.4f, ink::white, 1.3f);
        break;
    }
}

// ---- the big panel ----
void Menu::main_panel(double now)
{
    Painter& p = ui_.p;
    p.fill(kMain, ink::panel, 14);
    p.edge(kMain, ink::edge, 14);
    float x = kMain.x + 15, names = 0;
    for (std::size_t i = 0; i < kPages; ++i)
        names += p.width(kTabs[static_cast<std::size_t>(kTabOrder[i])], 15, semibold);
    const float air = std::min(24.f, (kMain.w - 30 - names - static_cast<float>(kPages - 1)) / static_cast<float>(kPages)); // all of them have to fit
    for (std::size_t i = 0; i < kPages; ++i) {
        const Page page = kTabOrder[i];
        const int id = static_cast<int>(page);
        const Rect r{x, kMain.y + 14, p.width(kTabs[id], 15, semibold) + air, 32};
        if (ui_.pill(kTab + id, r, kTabs[id], page == page_)) {
            go_to(page); // also on the open tab: that clears the search and the filter
            list_ready_ = list_near_ = false; // the old list belongs to the old page
            after_mouse();
        }
        x = r.right() + 1;
    }
    if (card() != Card::none)
        return card_panel();
    if (page_ == Page::patterns)
        return patterns_.main(kMain);
    if (page_ > Page::wearing) {
        p.text(kMain.x + 34, kMain.y + 212, kTabs[static_cast<int>(page_)], 34, bold, ink::white);
        p.text(kMain.x + 34, kMain.y + 256, "This page is not built yet.", 16, regular, ink::soft);
        return;
    }

    float right_end = kMain.right() - 19;
    if (page_ == Page::people || page_ == Page::body) {
        const bool people = page_ == Page::people;
        const int pressed = people ? mode_buttons({"People", "Custom hash"}, hash_mode_) : mode_buttons({"Pieces", "Colors", "Sliders"}, static_cast<int>(body_mode_));
        if (pressed >= 0) {
            palette_ = false;
            if (people)
                hash_mode_ = pressed == 1;
            else if (body_mode_ != static_cast<BodyMode>(pressed)) {
                body_mode_ = static_cast<BodyMode>(pressed);
                start_over();
                eyes_ = false;
                tone_ = eye_ = 0;
                colours_begin_ = true;
                if (colour_page())
                    after_mouse();
            }
            if (hash_page()) {
                ui_.focus = kBox; // ready to paste
                box_.all = !box_.text.empty();
            }
        }
        if (people && !hash_mode_) {
            const float wide = ui_.small_width("Paste NPC code");
            if (ui_.small_button(kNpcPaste, {right_end - 195.f - wide, kMain.y + 57, wide, 28}, "Paste NPC code")) {
                npc_paste_ = true;
                loader_.paste_into(kCode);
            }
            right_end -= wide + 12;
        }
        right_end -= people ? 195.f : ui_.small_width("Pieces") + ui_.small_width("Colors") + ui_.small_width("Sliders") + 24;
    }
    if (hash_page())
        return hash_panel();
    if (slider_page())
        return sliders(kMain);
    if (colour_page())
        return colours(now);
    bool changed = false, paste = false;
    const bool wearing = page_ == Page::wearing, pieces = piece_page();
    if (wearing) {
        const float wide = ui_.small_width(kind_ == kNotOn ? kFreeAll : kUndressAll);
        right_end -= wide + 12;
        undress({right_end + 12, kMain.y + 57, wide, 28});
    }
    const bool connected = !list_near_ || shown_->connected;
    std::string count;
    if (list_near_ && connected && (!wearing || look().wearing)) { // nothing was read: no number either
        count = number(shown_->total) + (wearing ? (kind_ == kNotOn ? " stored" : shown_->total == 1 ? " thing on" : " things on") : shown_->total == 1 ? " result" : " results");
        if (pieces && static_cast<int>(shown_->found.pieces) > shown_->total)
            count += ", " + number(static_cast<int>(shown_->found.pieces)) + " pieces";
    }
    const Rect search{kMain.x + 19, kMain.y + 54, right_end - (pieces ? 192 : 113) - kMain.x - 19, 34};
    if (ui_.field(kSearch, search, words_, pieces ? "Search everything" : "Search by name", 15, true, changed, paste) || (ui_.focused(kSearch) && ui_.key(VK_DOWN)))
        ui_.focus = kGrid;
    if (paste)
        loader_.paste_into(kSearch);
    if (changed)
        start_over();
    if (!count.empty())
        p.text(right_end, search.cy(), count, 14, regular, ink::quiet, right);

    const Rect row{kMain.x + 15, kMain.y + 94, kMain.w - 30, 28};
    const float top = kMain.y + (pieces ? 161 : page_ == Page::people ? 141 : 130);
    const Rect at{kMain.x + 19, top, kMain.w - 38, kMain.bottom() - 46 - top};
    if (page_ == Page::people)
        look_row({kMain.x + 19, kMain.y + 97, kMain.w - 38, 34});
    else
        kinds_row(row);
    if (!connected) {
        return trouble(std::string(kTabs[static_cast<int>(page_)]) + " isn't connected yet", "This version of Ace only shows the menu. The items come with the next one.");
    }
    if (list_near_ && !shown_->problem.empty())
        return trouble("Ace can't show this list", shown_->problem);
    if (wearing && !look().wearing) {
        const std::string& why = view_->status.why_not;
        return trouble("Ace can't read this right now", !why.empty() ? why : !view_->status.ready ? "Load a save first and play as Jason or Lucia." : "One moment. The list comes back by itself.");
    }
    if (pieces) {
        filter_row({kMain.x + 19, kMain.y + 126, kMain.w - 38, 28});
        if (palette_)
            return palette(at);
        if (list_ready_ && shown_->cards.empty() && (only_.any() || kind_ >= 0 || tab_ >= 0))
            return nothing_left(at);
    }
    grid(at, now);
    const int pages = list_near_ ? std::max(1, (shown_->total + kCards - 1) / kCards) : 1;
    int turn = 0;
    std::string hint = nothing_here() ? std::string(words_.text.empty() ? "Esc closes Ace" : "Esc clears the search") : view_->can(page_ == Page::people ? Feature::swap : Feature::put_on) ? "Arrow keys move, Enter puts it on, Esc closes Ace" : "Arrow keys move, Esc closes Ace";
    if (wearing)
        hint = kind_ == kNotOn ? std::string("Not on, but each of these uses a storage place") : look().wearing->screen ? std::string("This is read from the game, whoever put it on") : std::string("Play as ") + name_of(who_) + " to change this";
    else if (page_ == Page::people && look().person && look().free_places >= 0 && look().free_places < 4)
        hint = "Don't pick up hats or glasses while wearing this look";
    else if (list_near_) {
        const Found& found = shown_->found;
        const std::size_t begin = static_cast<std::size_t>(shown_->of.page * kCards);
        if (found.closest)
            hint = found.on_other ? "These are only close. " + number(static_cast<int>(found.on_other)) + " fit better on " + name_of(who_ == Who::jason ? Who::lucia : Who::jason) : words_.text.find(' ') == std::string::npos ? "Nothing is called that. These are the closest" : "Nothing has all these words. These are the closest";
        else if (begin + shown_->cards.size() > found.last_from && !ready_now(selected()))
            hint = begin < found.last_from ? "The gray ones can't go on now, and say why" : "These can't go on now. Each one says why";
        else if (only_.colour)
            hint = "Only pieces whose color Ace knows are here";
    }
    if (kind_away_.size() && list_near_)
        hint = "The list shows: " + kind_away_;
    if (const int people = pieces && list_near_ ? static_cast<int>(shown_->found.people) : 0) {
        const std::string label = number(people) + (people == 1 ? " person matches." : " people match.") + " Open People";
        if (ui_.small_button(kPeople, {kMain.x + 19, kMain.bottom() - 40, ui_.small_width(label), 28}, label))
            go_to(Page::people), after_mouse();
        hint.clear();
    }
    pager(kMain, selected_ / kCards, pages, hint, turn);
    if (ui_.over(at) && ui_.mouse.wheel != 0) {
        wheel_ += ui_.mouse.wheel;
        if (std::fabs(wheel_) >= 1) {
            turn = wheel_ > 0 ? -1 : 1;
            wheel_ = 0;
        }
    }
    if (turn)
        after_mouse();
    if (turn && list_near_)
        selected_ = std::clamp((selected_ / kCards + turn) * kCards, 0, (pages - 1) * kCards);
}

// ---- the filters ----
void Menu::colour_dot(float x, float y, float size, std::uint32_t rgb, float alpha) // x, y is the middle
{
    Painter& p = ui_.p;
    const Rect r{x - size * .5f, y - size * .5f, size, size};
    if (rgb == kManyColours) { // three stripes
        constexpr std::uint32_t some[] = {0xE8202E, 0xFFDD2E, 0x2F7DF0};
        for (int i = 0; i < 3; ++i) {
            p.clip({r.x + size / 3 * static_cast<float>(i), r.y, size / 3, size});
            p.fill(r, ace::rgb(some[i], alpha), size * .5f);
            p.unclip();
        }
    } else {
        p.fill(r, ace::rgb(rgb, alpha), size * .5f);
    }
    p.edge(r, ace::rgb(0xFFFFFF, .4f * alpha), size * .5f); // black is a dot too
}
void Menu::filter_row(Rect at)
{
    Painter& p = ui_.p;
    float x = at.x;
    const auto button = [&](Id id, std::string_view label, bool on, std::optional<std::uint32_t> dot = {}) {
        const Rect r{x, at.y, ui_.small_width(label) + (dot ? 18 : 0), at.h};
        const bool used = ui_.chip(id, r, dot ? std::string_view{} : label, on);
        if (dot) {
            colour_dot(r.x + 19, r.cy(), 11, *dot);
            p.text(r.x + 31, r.cy(), label, 14, regular, on || ui_.over(r) ? ink::white : ink::soft);
        }
        x = r.right() + 6;
        return used;
    };
    const Colour* chosen = nullptr;
    int known = 0;
    if (list_near_)
        for (const Colour& c : shown_->found.colours) {
            known += static_cast<int>(c.count);
            if (c.number == only_.colour)
                chosen = &c;
        }
    if (known >= 10 || only_.colour || palette_) // hair and tattoos: hardly any colour is known
        if (button(kColour, chosen ? chosen->name : "Any color", chosen != nullptr || palette_, chosen ? chosen->rgb : kManyColours)) {
            palette_ = !palette_;
            ui_.focus = palette_ ? kPalette + only_.colour : static_cast<int>(kColour);
        }
    if (button(kCanGo, "Can put on now", only_.can_go))
        only_.can_go = !only_.can_go, start_over(), after_mouse();
    if (button(kSaved, "Saves for sure", only_.saved))
        only_.saved = !only_.saved, start_over(), after_mouse();
    float end = at.right();
    if (only_.any() || kind_ >= 0 || tab_ >= 0) {
        const float w = ui_.small_width("Clear all filters");
        end -= w + 6;
        if (ui_.small_button(kClear, {at.right() - w, at.y, w, at.h}, "Clear all filters")) {
            clear_filters();
            ui_.focus = kGrid;
        }
    }
    // The Body page opens here. The big one, with what it will do, is beside the sliders
    if (const float w = ui_.small_width(kMatchBody); page_ == Page::body && x + w <= end)
        match_button({end - w, at.y, w, at.h});
}
void Menu::match_button(Rect at)
{
    const MatchBody& m = look().match_body;
    if (ui_.small_button(kMatch, at, kMatchBody, view_->can(Feature::swap) && can_now() && !waiting_ && !stopped() && m.known && !m.matches))
        send({.op = Request::Op::match_body, .who = who_});
}
void Menu::palette(Rect at)
{
    if (!list_near_)
        return;
    Painter& p = ui_.p;
    const std::vector<Colour>& all = shown_->found.colours;
    constexpr int across = 4;
    const float w = (at.w - 8 * (across - 1)) / across, h = 50;
    for (int i = 0; i <= static_cast<int>(all.size()); ++i) {
        const Colour* c = i ? &all[static_cast<std::size_t>(i - 1)] : nullptr;
        const Rect r{at.x + static_cast<float>(i % across) * (w + 8), at.y + static_cast<float>(i / across) * (h + 8), w, h};
        const bool chosen = only_.colour == (c ? c->number : 0), any = !c || c->count || chosen;
        const bool used = any && ui_.stop(kPalette + i, r, 10);
        p.fill(r, chosen ? rgb(0x780C1A, .5f) : rgb(0x000000, .5f), 10);
        p.edge(r, chosen ? ink::hot : any && ui_.over(r) ? rgb(0xFF4854, .5f) : ink::edge, 10, chosen ? 2.f : 1.f);
        colour_dot(r.x + 24, r.cy(), 18, c ? c->rgb : kManyColours, any ? 1.f : .3f);
        const Color words = any ? ink::white : ink::quiet;
        p.text(r.x + 43, r.cy() - (c ? 8.f : 0.f), c ? c->name : "Any color", 14, semibold, words);
        if (c)
            p.text(r.x + 43, r.cy() + 9, c->count ? number(static_cast<int>(c->count)) : "none here", 12.5f, regular, ink::quiet);
        if (used) {
            only_.colour = c ? c->number : 0;
            palette_ = false;
            ui_.focus = kGrid;
            start_over();
        }
    }
    p.text(at.x, kMain.bottom() - 26, "Pick a color. Pieces whose color Ace doesn't know are left out then", 14, regular, ink::quiet);
}
void Menu::nothing_left(Rect at)
{
    Painter& p = ui_.p;
    const Found& found = shown_->found;
    float y = at.y + 26;
    p.text(at.x, y, "Nothing is left", 24, bold, ink::white);
    y += 32;
    const bool helps = std::any_of(found.without.begin(), found.without.end(), [](std::size_t n) { return n > 0; });
    p.text(at.x, y, helps ? "Take one of these filters away:" : words_.text.empty() ? "One filter less is not enough. Clear all filters to start again." : "One filter less is not enough. Clear all filters, or try a shorter word.", 15, regular, ink::soft);
    y += 24;
    std::string colour = "Color";
    for (const Colour& c : found.colours)
        if (c.number == only_.colour)
            colour = c.name;
    const auto name = [](const std::vector<Kind>& all, int i) { return i >= 0 && static_cast<std::size_t>(i) < all.size() ? all[static_cast<std::size_t>(i)].name : std::string(); };
    const std::string names[] = {colour, "Can put on now", "Saves for sure", kind_ >= 0 ? name(shown_->kinds, kind_) : name(found.tabs, tab_)};
    for (int i = 0; i < 4; ++i) {
        const int n = static_cast<int>(found.without[static_cast<std::size_t>(i)]);
        if (!n)
            continue;
        const std::string label = "Take away \"" + names[i] + "\"";
        const Rect r{at.x, y, ui_.small_width(label), 30};
        if (ui_.small_button(kLess + i, r, label)) {
            if (i == 0) only_.colour = 0;
            else if (i == 1) only_.can_go = false;
            else if (i == 2) only_.saved = false;
            else kind_ = tab_ = -1;
            ui_.focus = kGrid;
            start_over();
        }
        p.text(r.right() + 12, r.cy(), "Then there " + std::string(n == 1 ? "is " : "are ") + number(n), 14.5f, regular, ink::quiet);
        y += 38;
    }
}

void Menu::trouble(std::string_view title, std::string_view text)
{
    Painter& p = ui_.p;
    float y = kMain.y + 255;
    p.text(kMain.x + 19, y, title, 24, bold, ink::white);
    y += 32;
    for (const std::string& line : p.wrap(text, 15, regular, kMain.w - 38, 3)) {
        p.text(kMain.x + 19, y, line, 15, regular, ink::soft);
        y += 22;
    }
}

// ---- custom hashes ----
int Menu::mode_buttons(std::initializer_list<const char*> names, int on)
{
    constexpr Id ids[] = {kMode, kMode + 1, kThirdMode};
    float x = kMain.right() - 13;
    for (const char* name : names)
        x -= ui_.small_width(name) + 6;
    int pressed = -1, i = 0;
    for (const char* name : names) {
        const float w = ui_.small_width(name);
        if (ui_.chip(ids[i], {x, kMain.y + 57, w, 28}, name, on == i))
            pressed = i;
        x += w + 6;
        ++i;
    }
    return pressed;
}
int Menu::stepper(Id id, float y, std::string_view label, std::string_view text, bool can)
{
    Painter& p = ui_.p;
    const float x = kMain.x + 19, back = ui_.small_width("Back"), next = ui_.small_width("Next");
    p.text(x, y + 14, label, 14.5f, bold, ink::white);
    const int step = ui_.small_button(id, {x + 110, y, back, 28}, "Back", can) ? -1 : ui_.small_button(id + 1, {x + 110 + back + 408, y, next, 28}, "Next", can) ? 1 : 0;
    p.text(x + 110 + back + 204, y + 14, p.fit(text, 15, regular, 400), 15, regular, ink::white, centre);
    return step;
}
void Menu::hash_panel()
{
    Painter& p = ui_.p;
    const float x = kMain.x + 19, w = kMain.w - 38;
    if (!list_near_)
        return;
    const HashPage& page = shown_->hash;
    if (!page.connected)
        return trouble("Custom hash isn't connected yet", "This version of Ace only shows the menu.");
    if (!page.problem.empty())
        return trouble("Ace can't check hashes", page.problem);
    p.text(x, kMain.y + 77, view_->can(Feature::hashes) ? std::string("Put any hash on ") + name_of(who_) + ". It may not work, and Undo takes it off."
                                                        : "You can check hashes here. Putting them on isn't connected yet.", 15, regular, ink::soft);

    bool changed = false, paste = false;
    bool check = ui_.field(kBox, {x, kMain.y + 102, w - 92, 40}, box_, "Paste a hash, a number or a name", 16, true, changed, paste);
    if (paste)
        loader_.paste_into(kBox);
    if (changed)
        forget_hash();
    entered_ = check || (entered_ && !changed);
    const Rect button{x + w - 84, kMain.y + 102, 84, 40};
    p.gradient(button, ui_.over(button) ? rgb(0xB81327) : ink::pill0, ui_.over(button) ? rgb(0xF92A3E) : ink::pill1, 10);
    p.text(button.cx(), button.cy(), "Check", 15, bold, ink::white, centre);
    check = ui_.stop(kCheck, button, 10) || check;
    if (check) {
        entered_ = entered_ && !ui_.mouse.clicked;
        ask_hash(true);
        say({}, Mood::quiet); // an old message would seem to be about this hash
    }

    const HashAnswer* a = hash_answer_.get();
    float y = kMain.y + 159;
    int lines = 0;
    const auto say_line = [&](std::string_view text, Color c) {
        p.text(x, y, text, 14.5f, regular, c);
        y += 21;
        ++lines;
    };
    if (!a) {
        for (const std::string& line : p.wrap("Works with 0xABCDEF12, 8 letters and digits, a whole number, a name, or a whole line copied from a hash list.", 14.5f, regular, w, 2))
            say_line(line, ink::soft);
    } else {
        const bool refused = !a->good && !a->needs_anyway;
        if (a->hash) {
            const std::string id = hex(a->hash), name = p.fit(!a->name.empty() ? a->name : refused ? "This hash" : "Unknown hash", 15, bold, w - 120);
            p.text(x, y, name, 15, bold, refused ? ink::bad : ink::white);
            p.text(x + p.width(name, 15, bold) + 12, y, id, 14.5f, regular, ink::quiet);
            y += 21;
            ++lines;
        }
        for (const std::string& line : p.wrap(a->says, 14.5f, regular, w, 3))
            say_line(line, refused ? ink::bad : ink::soft);
    }
    y += lines < 3 ? 21.f * static_cast<float>(3 - lines) : 0.f; // the parts stay where they are for most answers

    p.text(x, y + 5, "Where it goes", 14.5f, bold, ink::white);
    y += 19;
    float at = x;
    const HashPart old = part_;
    for (int i = 0; i < static_cast<int>(HashPart::none); ++i) {
        const HashPart part = static_cast<HashPart>(i);
        if (part == HashPart::beard && who_ == Who::lucia)
            continue;
        const float wide = ui_.small_width(kParts[i]) - 4;
        if (ui_.chip(kPart + i, {at, y, wide, 28}, kParts[i], part_ == part))
            part_ = part, picked_ = true;
        at += wide + 6;
    }
    y += 38;
    if (part_ == HashPart::clothing && !page.slots.empty()) {
        std::size_t i = 0;
        while (i < page.slots.size() && page.slots[i].id != slot_) ++i;
        if (i == page.slots.size()) i = 0;
        const bool fixed = a && a->slot_fixed;
        if (const int step = stepper(kSlot, y, "Clothing slot", page.slots[i].name + (fixed ? ". The game decides it." : ""), !fixed)) {
            slot_ = page.slots[(i + page.slots.size() + static_cast<std::size_t>(step + 1) - 1) % page.slots.size()].id;
            picked_ = true;
            if (hash_question_)
                ask_hash(false);
        }
        y += 34;
    }
    if (part_ != old && hash_question_)
        ask_hash(false);
    if (a && a->versions.size() > 1) {
        hash_version_ = std::min(hash_version_, a->versions.size() - 1);
        if (const int step = stepper(kVersion, y, "Version", count_of(hash_version_, a->versions), true))
            hash_version_ = (hash_version_ + a->versions.size() + static_cast<std::size_t>(step + 1) - 1) % a->versions.size();
        y += 34;
    }
    if (a && a->needs_anyway) {
        ui_.check(kAnyway, {x, y, w * .7f, 28}, kNotSure, anyway_);
        y += 34;
    }
    hashes_on(y + 4);
}
void Menu::hashes_on(float top)
{
    const auto& on = look().hashes;
    if (on.empty() || !view_->can(Feature::hashes) || !look().known)
        return;
    Painter& p = ui_.p;
    const float x = kMain.x + 19, w = kMain.w - 38, first = top + 30;
    const int n = static_cast<int>(on.size()), rows = std::max(1, static_cast<int>((kMain.bottom() - 8 - first) / 32)), pages = (n + rows - 1) / rows;
    int turn = 0;
    if (pages > 1) {
        const std::string where = std::to_string(std::clamp(on_page_, 0, pages - 1) + 1) + " of " + std::to_string(pages);
        const float next = ui_.small_width("Next"), back = ui_.small_width("Back"), middle = p.width(where, 14, regular);
        float at = x + w - next - middle - back - 12;
        on_page_ = std::clamp(on_page_, 0, pages - 1);
        if (ui_.small_button(kOnPage, {at, top - 2, back, 28}, "Back", on_page_ > 0) || (on_page_ > 0 && ui_.key(VK_PRIOR)))
            turn = -1;
        at += back + 6;
        p.text(at, top + 12, where, 14, regular, ink::quiet);
        at += middle + 6;
        if (ui_.small_button(kOnPage + 1, {at, top - 2, next, 28}, "Next", on_page_ + 1 < pages) || (on_page_ + 1 < pages && ui_.key(VK_NEXT)))
            turn = 1;
        if (ui_.over({x, top, w, kMain.bottom() - top}) && ui_.mouse.wheel != 0)
            turn = ui_.mouse.wheel > 0 ? -1 : 1;
    }
    on_page_ = std::clamp(on_page_, 0, pages - 1);
    if (const int row = ui_.focus - kTakeOff, seen = std::min(rows, n - on_page_ * rows); row >= seen && row < 10)
        ui_.focus = kTakeOff + seen - 1; // the last one of the page is gone: go to the one before it
    p.text(x, top + 12, "On now" + (n > 1 ? " (" + std::to_string(n) + ")" : std::string()), 14.5f, bold, ink::white);
    const float off = ui_.small_width("Take off");
    for (int i = 0; i < rows && on_page_ * rows + i < n; ++i) {
        const HashOn& h = on[static_cast<std::size_t>(on_page_ * rows + i)];
        const float y = first + static_cast<float>(i) * 32;
        const std::string name = p.wrap(h.name.empty() ? hex(h.pick.hash) : h.name, 14.5f, semibold, 440, 1, true).front();
        std::string where = h.pick.part < HashPart::none ? kParts[static_cast<std::size_t>(h.pick.part)] : "";
        if (h.pick.part == HashPart::clothing) {
            where = "Beside the clothes";
            for (const Choice& slot : shown_->hash.slots)
                if (h.pick.slot && slot.id == h.pick.slot)
                    where = slot.name;
        }
        p.text(x, y + 14, name, 14.5f, semibold, ink::white);
        const float room = x + p.width(name, 14.5f, semibold) + 12;
        p.text(room, y + 14, p.fit(where, 14.5f, regular, x + w - off - 10 - room), 14.5f, regular, ink::soft);
        if (ui_.small_button(kTakeOff + i, {x + w - off, y, off, 28}, "Take off"))
            send({.op = Request::Op::take_off_hash, .who = who_, .hash = h.pick});
    }
    on_page_ = std::clamp(on_page_ + turn, 0, pages - 1);
}

void Menu::pager(Rect panel, int page, int pages, std::string_view hint, int& turn)
{
    Painter& p = ui_.p;
    const float cy = panel.bottom() - 26;
    p.text(panel.x + 19, cy, hint, 14, regular, ink::quiet);
    const std::string where = number(page + 1) + " of " + number(pages);
    const float next = ui_.small_width("Next"), back = ui_.small_width("Back"), middle = p.width(where, 14, regular);
    float x = panel.right() - 19 - next - middle - back - 12;
    if (ui_.small_button(kBack, {x, cy - 14, back, 28}, "Back", page > 0) || (page > 0 && ui_.key(VK_PRIOR)))
        turn = -1;
    x += back + 6;
    p.text(x, cy, where, 14, regular, ink::quiet);
    x += middle + 6;
    if (ui_.small_button(kNext, {x, cy - 14, next, 28}, "Next", page + 1 < pages) || (page + 1 < pages && ui_.key(VK_NEXT)))
        turn = 1;
}

void Menu::kinds_row(Rect at)
{
    kind_away_.clear();
    if (!list_near_ || shown_->kinds.size() < 2)
        return;
    Painter& p = ui_.p;
    const bool everywhere = !shown_->found.tabs.empty(); // a search on all pages: the row has the pages
    const std::vector<Kind>& all = everywhere ? shown_->found.tabs : shown_->kinds;
    int& now = everywhere ? tab_ : kind_;
    const auto name_of_kind = [&](int i) { return i < 0 ? std::string(everywhere ? "Everything" : "All") : all[static_cast<std::size_t>(i)].name + (everywhere ? " " + number(static_cast<int>(all[static_cast<std::size_t>(i)].count)) : ""); };
    const auto wide_of = [&](int i) { return p.width(name_of_kind(i), 13.5f, i == now ? semibold : regular) + 15; };
    const int n = static_cast<int>(all.size());
    float total = 0, from = 0, to = 0; // of the one to keep in view
    const int keep = ui_.focus >= kKind && ui_.focus <= kKind + n ? ui_.focus - kKind - 1 : now;
    for (int i = -1; i < n; ++i) {
        if (i == keep) from = total;
        total += wide_of(i);
        if (i == keep) to = total;
    }
    const float more = ui_.small_width("More");
    const Rect whole = at;
    if (total > at.w)
        at.w -= more + 8;
    const float extra = std::max(0.f, total - at.w);
    float after = 0, sum = 0; // where the first kind begins that isn't whole in view behind the last one
    if (ui_.over(at) && ui_.mouse.wheel != 0)
        kinds_scroll_ -= ui_.mouse.wheel * 90;
    else if (keep != kinds_kept_)
        kinds_scroll_ = std::clamp(kinds_scroll_, to - at.w, from);
    kinds_kept_ = keep;
    kinds_scroll_ = std::clamp(kinds_scroll_, 0.f, extra);
    for (int i = -1; i < n && !after; sum += wide_of(i++))
        if (sum + wide_of(i) > kinds_scroll_ + at.w + 1)
            after = sum;
    p.clip(at);
    float x = at.x - kinds_scroll_;
    int picked = -2;
    bool marked = false;
    for (int i = -1; i < n; ++i) {
        const Rect r{x, at.y, wide_of(i), at.h};
        x = r.right();
        if (r.x < at.x - 1 || r.right() > at.right() + 1) { // not whole in view: not drawn, but still a stop for the keyboard
            if (ui_.stop(kKind + 1 + i, {r.x < at.x ? at.x : at.right() - 8, r.y, 8, r.h}) && !ui_.mouse.clicked)
                picked = i;
            continue;
        }
        const bool on = i == now;
        if (ui_.stop(kKind + 1 + i, r, 4))
            picked = i;
        p.text(r.x + 7.5f, r.cy(), name_of_kind(i), 13.5f, on ? semibold : regular, on || ui_.over(r) ? ink::white : ink::quiet);
        if (on)
            p.fill({r.x, r.bottom() - 2, r.w, 2}, ink::bar1), marked = true;
    }
    p.unclip();
    kind_away_ = now >= 0 && !marked ? all[static_cast<std::size_t>(now)].name : std::string();
    if (extra > 0 && ui_.small_button(kMore, {whole.right() - more, at.y + 1, more, 28}, "More")) // the last page is followed by the first
        kinds_scroll_ = std::min(extra, after);
    if (picked > -2 && picked != now) {
        now = picked;
        palette_ = false;
        start_over();
        after_mouse();
    }
}
void Menu::after_mouse() // the arrow keys and Enter go on with the cards
{
    if (ui_.mouse.clicked && grid_page())
        ui_.focus = kGrid;
    else if (ui_.mouse.clicked && colour_page())
        ui_.focus = home();
}

void Menu::look_row(Rect at)
{
    Painter& p = ui_.p;
    const Look& now = look();
    const bool other = now.person.has_value(), can = view_->can(Feature::swap);
    const std::string back = std::string("Put back ") + own(who_) + " own look";
    float x = at.right();
    const auto button = [&](Id id, std::string_view label, bool also = false) {
        const float w = ui_.small_width(label);
        x -= w;
        const bool used = ui_.small_button(id, {x, at.cy() - 14, w, 28}, label, can && (other || also));
        x -= 8;
        return used;
    };
    if (button(kOwnLook, back, !now.hashes.empty() || !now.worn.empty() || !now.own_face || now.own_open))
        send({.op = Request::Op::own_look, .who = who_});
    if (button(kPiercings, "Take piercings out", !now.worn.empty() || !now.hashes.empty()))
        send({.op = Request::Op::piercings_out, .who = who_});
    if (now.known && !now.own_face && button(kMatch, kMatchBody, now.match_body.known && !now.match_body.matches)) // after a new head. The Body page has it always
        send({.op = Request::Op::match_body, .who = who_});
    // Only for the look that needs it (Vicki).
    const Item* item = selected();
    if (other && item && item->id == *now.person && item->offers_redraw && button(kRedraw, "Redraw hair and body"))
        send({.op = Request::Op::redraw, .who = who_});
    const std::string begins = std::string(name_of(who_)) + (can && now.known && other && now.face_only ? " has the face of " : " looks like ");
    p.text(at.x, at.cy(), begins, 15, regular, ink::soft);
    const float w = p.width(begins, 15, regular);
    const std::string name = !can || !now.known ? "..." : other ? now.person_name : !now.own_face ? "someone Ace can't name" : who_ == Who::lucia ? "herself" : "himself";
    p.text(at.x + w, at.cy(), p.fit(name, 15, bold, x - at.x - w - 6), 15, bold, ink::white);
}

void Menu::grid(Rect at, double now)
{
    Painter& p = ui_.p;
    const float w = (at.w - 8 * (kAcross - 1)) / kAcross, h = (at.h - 8 * (kDown - 1)) / kDown;
    const auto card_at = [&](int i) { return Rect{at.x + static_cast<float>(i % kAcross) * (w + 8), at.y + static_cast<float>(i / kAcross) * (h + 8), w, h}; };
    const bool empty = list_ready_ && shown_->cards.empty();
    if (!empty) {
        const bool used = ui_.stop(kGrid, card_at(selected_ % kCards), 10);
        if (used && !ui_.mouse.clicked)
            put();
        if (ui_.focused(kGrid) && list_near_ && shown_->total > 0) {
            const int last = shown_->total - 1;
            const auto move = [&](std::uint32_t key, int by) {
                if (selected_ + by >= 0 && selected_ + by <= last && ui_.key(key))
                    selected_ += by;
                else if (by == kAcross && selected_ / kAcross < last / kAcross && ui_.key(key))
                    selected_ = last; // the last row is shorter
            };
            move(VK_RIGHT, 1);
            move(VK_LEFT, -1);
            move(VK_DOWN, kAcross);
            move(VK_UP, -kAcross);
        }
    }
    if (!list_near_)
        return;
    const int pw = static_cast<int>(std::lround(52 * p.k)), ph = static_cast<int>(std::lround(37 * p.k));
    PictureJob job;
    job.type = PictureJob::Type::cards;
    job.w = pw;
    job.h = ph;
    job.across = kAcross;
    job.down = kDown;
    job.key = std::to_string(pw);
    for (std::size_t i = 0; i < shown_->cards.size(); ++i) {
        const Item& item = shown_->cards[i];
        job.shapes.emplace_back(item.shape, letters(item.name) * 31 + static_cast<std::uint32_t>(i));
        job.key += '/' + item.shape + std::to_string(job.shapes.back().second);
    }
    const std::string key = job.key;
    if (!shown_->cards.empty())
        art_.want(std::move(job));

    const Look& mine = look();
    const bool wearing = page_ == Page::wearing, people = page_ == Page::people;
    const int first = shown_->of.page * kCards;
    for (int i = 0; i < static_cast<int>(shown_->cards.size()); ++i) {
        const std::size_t n = static_cast<std::size_t>(i);
        const bool chosen = first + i == selected_;
        const Item& item = on_card(n, chosen);
        const Rect r = card_at(i);
        const CanGo* now_on = live(item);
        const bool on = wearing ? false : people ? mine.person == item.id : worn(item.id) || (now_on && now_on->on), other_on = !on && !wearing && on_shown_ == shown_ && on_[n] != 0;
        const std::string why = wearing || people ? std::string() : why_not(item);
        const bool grey = !why.empty();
        if (chosen)
            p.glow(r, rgb(0xFF283A, .2f), 10, 20);
        p.fill(r, rgb(0x000000, .5f), 10);
        if (chosen)
            p.fill(r, rgb(0x780C1A, .28f), 10);
        p.edge(r, chosen ? ink::hot : ui_.over(r) ? rgb(0xFF4854, .5f) : ink::edge, 10, chosen ? 2.f : 1.f);
        const float px = p.sx(r.right() - 4 - 52), py = p.sy(r.y + 5);
        p.d->push_clip_rect(p.d->ctx, px, py, static_cast<float>(pw), static_cast<float>(ph));
        art_.picture(p, PictureJob::Type::cards, key, px - static_cast<float>(i % kAcross * pw), py - static_cast<float>(i / kAcross * ph),
                     static_cast<float>(kAcross * pw), static_cast<float>(kDown * ph), grey ? .22f : chosen ? 1.f : .8f);
        p.d->pop_clip_rect(p.d->ctx);

        // whether it saves, how many colours there are, the name, and what else to know
        const Color faint = rgb(0xA38C8F, .75f);
        const WornPiece* piece = worn_piece(&item);
        const Saves saves = label_of(item);
        dot(r.x + 16.5f, r.y + 14.5f, saves);
        p.text(r.x + 27, r.y + 14, piece ? std::string_view(piece->label) : saves == Saves::uses_place && stored(item.id) ? "Saves, has its place" : std::string_view(kLabels[static_cast<std::size_t>(saves)].name), 12.5f, semibold, grey ? faint : ink::soft);
        const auto* all = family(n);
        const auto& worn_now = look().wearing;
        const bool my_look = !on && !people && !piece && item.hash && worn_now && std::any_of(worn_now->pieces.begin(), worn_now->pieces.end(), [&](const WornPiece& x) { return x.made_from == item.hash; });
        std::string second = on ? (people && mine.face_only ? "The face is on" : "On") : my_look ? "On, with your look" : other_on ? "One is on" : piece && piece->by_ace ? "Put on with Ace" : "";
        if (all)
            second += (second.empty() ? "" : ", ") + number(static_cast<int>(all->size())) + (in_colours(*all) ? " colors" : " styles");
        p.text(r.x + 12, r.y + 29.5f, second, 12, on || my_look ? bold : regular, on || my_look ? ink::white : grey ? faint : ink::quiet);
        const std::string more = grey ? why : about(item);
        const bool coloured = !grey && !item.colour.empty();
        const float more_x = r.x + 12 + (coloured ? 15.f : 0.f);
        const auto [name, about_it] = p.card_text(item.name, more, r.w - 24, more_x - r.x - 12, grey, !second.empty());
        const std::vector<std::string>&lines = *name, &rest = *about_it;
        float y = r.bottom() - 13 - (more.empty() ? 0.f : 15 * static_cast<float>(rest.size())) - 16 * static_cast<float>(lines.size() - 1);
        for (const std::string& line : lines) {
            p.text(r.x + 12, y, line, 13.5f, semibold, grey ? rgb(0xD8C9CA, .6f) : ink::white);
            y += 16;
        }
        if (coloured)
            colour_dot(r.x + 17, y, 9, item.rgb);
        for (const std::string& line : rest) {
            p.text(more_x, y, line, 12, regular, grey ? faint : ink::quiet);
            y += 15;
        }
        if (ui_.clicked(r)) {
            ui_.focus = kGrid;
            const bool twice = last_card_ == first + i && now - last_click_ < .4;
            selected_ = first + i;
            last_card_ = twice ? -1 : selected_;
            last_click_ = now;
            if (twice && list_ready_)
                put();
        }
    }
}

void Menu::undress(Rect at)
{
    const auto& now = look().wearing;
    if (kind_ == kNotOn) {
        const bool some = now && std::any_of(now->spare.begin(), now->spare.end(), [](const SparePiece& s) { return s.piece.off; });
        if (ui_.small_button(kUndress, at, kFreeAll, some && view_->can(Feature::wearing) && !stopped() && can_now()))
            send({.op = Request::Op::spare_off, .who = who_});
        return;
    }
    const bool any = now && std::any_of(now->pieces.begin(), now->pieces.end(), [](const WornPiece& p) { return p.off && p.group == WearGroup::clothing; });
    if (ui_.small_button(kUndress, at, kUndressAll, any && view_->can(Feature::wearing) && !stopped() && can_now()))
        send({.op = Request::Op::clothes_off, .who = who_});
}

void Menu::sliders(Rect panel)
{
    Painter& p = ui_.p;
    const Look& now = look();
    const bool can = view_->can(Feature::sliders);
    constexpr int pages = (static_cast<int>(kSliders) + kSlidersAPage - 1) / kSlidersAPage;
    for (int i = 0; i < kSlidersAPage; ++i) {
        const int index = slider_page_ * kSlidersAPage + i;
        if (index >= static_cast<int>(kSliders))
            break;
        const SliderInfo& info = kSliderInfo[index];
        const Rect r{panel.x + 19 + static_cast<float>(i % 2) * 356, panel.y + 92 + static_cast<float>(i / 2) * 39, 322, 36};
        int step = can && now.known ? now.sliders[static_cast<std::size_t>(index)] : -1;
        // While it is being moved the wanted step is shown; afterwards what the game says.
        if (moving_slider_ == index && (now_ - moved_at_ < 1 || !slider_sent_ || view_->busy))
            step = moving_step_;
        const std::optional<int> moved = ui_.slider(kSlider + index, {r.x + 138, r.y + 5, r.w - 138 - 42, 26}, step, info.steps);
        if (moved && !can) {
            say(not_connected_text(Feature::sliders), Mood::bad);
        } else if (moved) {
            moving_slider_ = index;
            moving_step_ = step = *moved;
            moved_at_ = now_;
            slider_sent_ = false;
        }
        p.text(r.x, r.cy(), p.fit(info.name, 14.5f, semibold, 134), 14.5f, semibold, ink::white);
        char value[16] = "-";
        if (step >= 0 && step < info.steps)
            std::snprintf(value, sizeof value, "%.1f", static_cast<double>(info.value[step]));
        p.text(r.right(), r.cy(), value, 14.5f, regular, ink::soft, right);
    }
    int turn = 0;
    pager(panel, slider_page_, pages, can ? "Drag a slider, or use the left and right arrow keys" : "The sliders aren't connected yet", turn);
    if (ui_.over({panel.x, panel.y + 60, panel.w, panel.h - 60}) && ui_.mouse.wheel != 0)
        turn = ui_.mouse.wheel > 0 ? -1 : 1;
    slider_page_ = std::clamp(slider_page_ + turn, 0, pages - 1);
}

// ---- skin tone and eye color ----
void Menu::begin_colours()
{
    if (!look().colours.known || !std::exchange(colours_begin_, false))
        return;
    tone_ = eye_ = 0;
    for (int i = 1; i <= tones() && !tone_on(0); ++i)
        if (tone_on(i))
            tone_ = i;
    for (int i = 1; i <= kEyes && !eye_on(0); ++i)
        if (eye_on(i))
            eye_ = i;
}
// "Normal" and then the colors in rows. One stop for the keyboard, and the arrow keys go on in the other group
void Menu::colour_group(Id id, int& chosen, int last, int across, bool eyes, const std::function<Rect(int)>& at, double now)
{
    if (ui_.stop(id, at(chosen), -1) && !ui_.mouse.clicked) // no white ring for the keyboard: here white means that it is on
        put();
    const int before = chosen;
    if (ui_.focused(id)) {
        eyes_ = eyes;
        const auto go = [&](std::uint32_t key, bool can, int to) {
            if (can && ui_.key(key))
                chosen = to;
        };
        const int row = chosen ? (chosen - 1) / across : -1;
        go(VK_RIGHT, chosen < last, chosen + 1);
        go(VK_LEFT, chosen > 0, chosen - 1);
        go(VK_DOWN, chosen + (chosen ? across : 1) <= last, chosen + (chosen ? across : 1));
        go(VK_UP, row >= 0, row > 0 ? chosen - across : 0);
    }
    for (int i = 0; i <= last; ++i) {
        const Rect r = at(i);
        const bool over = ui_.over(r);
        if (over && ui_.mouse.wheel != 0) {
            const int to = std::clamp(chosen + (ui_.mouse.wheel > 0 ? -1 : 1), 0, last);
            chosen = to, eyes_ = eyes, ui_.focus = id;
            break;
        }
        if (!ui_.clicked(r))
            continue;
        const int card = i + (eyes ? 1000 : 0);
        const bool twice = last_card_ == card && now - last_click_ < .4;
        chosen = i;
        eyes_ = eyes;
        ui_.focus = id;
        last_card_ = twice ? -1 : card;
        last_click_ = now;
        colours_begin_ = false;
        if (twice)
            put();
    }
    colours_begin_ = colours_begin_ && chosen == before;
}
void Menu::colours(double now)
{
    if (!list_near_) {
        (void)ui_.stop(home(), {kMain.x + 19, kMain.y + 102, kMain.w - 38, 50}, -1); // the keyboard waits here, or it would be somewhere else once the colors are there
        return;
    }
    if (!tones())
        return trouble(shown_->problem.empty() ? "Colors aren't connected yet" : "Ace can't show this list", shown_->problem.empty() ? "This version of Ace only shows the menu." : shown_->problem);
    begin_colours();
    Painter& p = ui_.p;
    const float x = kMain.x + 19, w = kMain.w - 38, normal = ui_.small_width("Normal");
    const float tone_top = kMain.y + 102, tone_w = (w - 8 * (kTonesAcross - 1)) / kTonesAcross, tone_h = 50, eye_row = tone_top + 4 * (tone_h + 8) + 10, eye_step = w / kEyes, eye_size = 38;
    const float words = p.width("Skin tone", 17, bold) + 16;
    const auto tone_at = [&](int i) { return i ? Rect{x + static_cast<float>((i - 1) % kTonesAcross) * (tone_w + 8), tone_top + static_cast<float>((i - 1) / kTonesAcross) * (tone_h + 8), tone_w, tone_h} : Rect{x + words, kMain.y + 57, normal, 28}; };
    const auto eye_at = [&](int i) { return i ? Rect{x + eye_step * (static_cast<float>(i) - .5f) - eye_size / 2, eye_row + 44, eye_size, eye_size} : Rect{x + words, eye_row, normal, 28}; };
    colour_group(kTone, tone_, tones(), kTonesAcross, false, tone_at, now);
    if (ui_.focused(kTone) && tone_ > tones() - kTonesAcross && ui_.key(VK_DOWN))
        ui_.focus = kEye, eyes_ = true, eye_ = 0;
    else if (ui_.focused(kEye) && !eye_ && ui_.key(VK_UP))
        ui_.focus = kTone, eyes_ = false, tone_ = tones() - kTonesAcross + 1;
    match_button({x + words + normal + 8, kMain.y + 57, ui_.small_width(kMatchBody), 28});
    colour_group(kEye, eye_, kEyes, kEyes, true, eye_at, now);

    const auto normal_button = [&](Rect r, bool chosen, bool on) {
        p.fill(r, chosen ? rgb(0x780C1A, .5f) : rgb(0x000000, .5f), 8);
        p.edge(r, chosen ? ink::hot : on ? ink::white : ui_.over(r) ? rgb(0xFF4854, .5f) : ink::edge, 8, chosen || on ? 2.f : 1.f);
        p.text(r.cx(), r.cy(), "Normal", 14, on ? semibold : regular, chosen || on ? ink::white : ink::soft, centre);
    };
    // white: it is on. Red: it is chosen
    const bool keys = ui_.ring && (ui_.focused(kTone) || ui_.focused(kEye));
    const auto rings = [&](Rect r, float round, bool chosen, bool on) {
        if (on)
            p.edge(r, ink::white, round, 3);
        else
            p.edge(r, ui_.over(r) ? rgb(0xFF4854, .8f) : rgb(0xFFFFFF, .16f), round);
        if (chosen)
            p.edge(r.grow(keys ? 4.f : 3.f), ink::hot, round + (keys ? 4 : 3), keys ? 3.f : 2.f);
    };
    p.text(x, kMain.y + 71, "Skin tone", 17, bold, ink::white);
    normal_button(tone_at(0), !eyes_ && !tone_, tone_on(0));
    for (int i = 1; i <= tones(); ++i) {
        const Item& one = (*shown_->tones)[static_cast<std::size_t>(i - 1)];
        const Rect r = tone_at(i);
        p.fill(r, rgb(one.rgb, one.why.empty() ? 1.f : .3f), 8);
        if (!one.why.empty()) // not for this body
            p.line(r.x + 8, r.bottom() - 8, r.right() - 8, r.y + 8, rgb(0xFFFFFF, .5f), 1.5f);
        rings(r, 8, !eyes_ && i == tone_, tone_on(i));
    }
    p.text(x, eye_row + 14, "Eye color", 17, bold, ink::white);
    normal_button(eye_at(0), eyes_ && !eye_, eye_on(0));
    for (int i = 1; i <= kEyes; ++i) {
        const maker::Iris& one = maker::kIrises[i - 1];
        const Rect r = eye_at(i);
        p.fill(r, rgb(one.rgb), eye_size / 2);
        p.fill({r.cx() - 6, r.cy() - 6, 12, 12}, rgb(0x000000), 6);
        rings(r, eye_size / 2, eyes_ && i == eye_, eye_on(i));
        p.text(r.cx(), r.bottom() + 14, p.fit(one.name, 12, regular, eye_step - 2), 12, regular, ink::quiet, centre);
    }
    p.text(x, kMain.bottom() - 26, "White ring: what you have on. Arrow keys move, Enter puts it on", 14, regular, ink::quiet);
}
void Menu::colour_words(std::string& title, std::string& text, std::optional<Saves>& label) const
{
    const Colours& c = look().colours;
    const std::string why = colour_why(), whose = look().person ? look().person_name : std::string(name_of(who_));
    if (eyes_) {
        title = eye_ ? maker::kIrises[eye_ - 1].name : "Normal eyes";
        if (eye_)
            label = Saves::should;
        text = !eye_ ? "The eyes that belong to this face." : !why.empty() ? why
               : "Another color stays in the save. It was still there after a save and a restart.";
        return;
    }
    if (const Item* one = tone()) {
        title = one->name;
        label = one->saves;
        const MatchBody& m = look().match_body;
        text = !why.empty() ? why : (one->note.empty() ? kLabels[static_cast<std::size_t>(*label)].says : one->note) + (m.known && !m.matches ? " Pick one close to the face, or press Match body to head." : " The face can keep its own shade, so pick one close to it.");
        return;
    }
    title = "Normal tone";
    text = !why.empty() ? why : c.normal_known && !c.normal_tone ? whose + " has no extra skin tone." + (tone_on(0) ? "" : " This takes off the one that is on.") : "The skin tone that belongs to " + (look().person ? "this look: " + whose : whose) + ".";
    for (int i = 1; i <= tones(); ++i)
        if (const Item& one = (*shown_->tones)[static_cast<std::size_t>(i - 1)]; c.normal_known && one.hash == c.normal_tone)
            title += " (" + std::to_string(i) + ")", label = one.saves;
}
void Menu::big_colour(Rect at)
{
    Painter& p = ui_.p;
    std::uint32_t colour = 0;
    if (eyes_) {
        const std::uint64_t picture = eye_ ? maker::kIrises[eye_ - 1].picture : look().colours.normal_eyes ? look().colours.iris : 0;
        const maker::Iris* one = maker::iris(picture);
        colour = one ? one->rgb : 0;
        const Rect r{at.x, at.y, at.h, at.h};
        p.fill(r, colour ? rgb(colour) : rgb(0x1C1012), at.h / 2);
        p.edge(r, rgb(0xFFFFFF, .4f), at.h / 2);
        if (colour)
            p.fill({r.cx() - at.h * .16f, r.cy() - at.h * .16f, at.h * .32f, at.h * .32f}, rgb(0x000000), at.h * .16f);
        else
            p.text(r.cx(), r.cy(), "?", at.h * .4f, bold, ink::soft, centre);
        return;
    }
    const Item* one = tone();
    if (!one)
        for (int i = 1; i <= tones(); ++i)
            if (look().colours.normal_known && (*shown_->tones)[static_cast<std::size_t>(i - 1)].hash == look().colours.normal_tone)
                one = &(*shown_->tones)[static_cast<std::size_t>(i - 1)];
    p.fill(at, one ? rgb(one->rgb) : rgb(0x1C1012), 10);
    p.edge(at, rgb(0xFFFFFF, .4f), 10);
    if (!one)
        p.text(at.cx(), at.cy(), look().colours.normal_known && !look().colours.normal_tone ? "None" : "No color known", 16, semibold, ink::soft, centre);
}

// ---- the panel for the chosen item ----
int Menu::family_row(Rect at, const std::vector<Item>& all, int chosen)
{
    Painter& p = ui_.p;
    const int n = static_cast<int>(all.size());
    const bool colours = in_colours(all);
    const float next = ui_.small_width("Next"), back = ui_.small_width("Back");
    int to = chosen;
    p.text(at.x, at.y + 14, (colours ? "Color " : "Style ") + std::to_string(chosen + 1) + " of " + std::to_string(n), 14.5f, semibold, ink::white);
    if (ui_.small_button(kFamily, {at.right() - next - 6 - back, at.y, back, 28}, "Back"))
        to = (chosen + n - 1) % n;
    if (ui_.small_button(kFamily + 1, {at.right() - next, at.y, next, 28}, "Next"))
        to = (chosen + 1) % n;
    if (!colours)
        return to;
    constexpr int seen = 12; // dots at a time
    const float each = at.w / seen, cy = at.y + 45;
    const Rect strip{at.x, at.y + 33, at.w, 24};
    const int first = std::min(chosen / seen * seen, std::max(0, n - seen)), last = std::min(n, first + seen);
    const bool used = ui_.stop(kShade, {strip.x, strip.y, each * static_cast<float>(last - first), strip.h}, 8);
    if (used && ui_.mouse.clicked)
        to = std::clamp(first + static_cast<int>((p.stage_x(ui_.mouse.x) - strip.x) / each), first, last - 1);
    if (ui_.focused(kShade)) {
        if (chosen + 1 < n && ui_.key(VK_RIGHT)) to = chosen + 1;
        else if (chosen > 0 && ui_.key(VK_LEFT)) to = chosen - 1;
    }
    if (n > seen && ui_.over(strip) && ui_.mouse.wheel != 0) // the next dots
        to = std::clamp(first + (ui_.mouse.wheel > 0 ? -seen : seen), 0, n - 1);
    for (int i = first; i < last; ++i) {
        const Item& item = all[static_cast<std::size_t>(i)];
        const float cx = strip.x + each * (static_cast<float>(i - first) + .5f), dim = why_not(item).empty() ? 1.f : .35f;
        if (item.colour.empty()) { // not known: only a ring
            p.edge({cx - 7, cy - 7, 14, 14}, rgb(0xA38C8F, dim), 7);
            p.text(cx, cy, "?", 12, regular, rgb(0xA38C8F, dim), centre);
        } else {
            colour_dot(cx, cy, item.mark.empty() ? 14.f : 17.f, item.rgb, dim);
            if (!item.mark.empty()) { // black on light dots, white on dark ones
                const std::uint32_t c = item.rgb;
                const bool light = (c >> 16 & 255) * 299 + (c >> 8 & 255) * 587 + (c & 255) * 114 > 130'000;
                p.text(cx, cy, item.mark, 11, semibold, rgb(light ? 0x000000 : 0xFFFFFF, dim), centre);
            }
        }
        if (i == chosen)
            p.edge({cx - 10, cy - 10, 20, 20}, ink::white, 10, 2);
    }
    return to;
}
Menu::Shared Menu::shared(const Item* item, const HashAnswer* answer) const
{
    if (answer) { // of the page Custom hash. What can't go on is nothing to pass on
        if (!answer->hash || (!answer->good && !answer->needs_anyway))
            return {};
        Shared out{.hash = answer->hash};
        if (hash_version_ > 0 && hash_version_ < answer->versions.size()) {
            const std::string& name = answer->versions[hash_version_].name;
            out.version = "version " + std::to_string(hash_version_ + 1) + " of " + std::to_string(answer->versions.size()) + (name.empty() || name.starts_with("0x") ? "" : ": " + name); // no second number beside the hash
        }
        return out;
    }
    if (!item)
        return {};
    Shared out{.hash = item->hash, .version = item->version, .by = item->by_hash};
    if (page_ == Page::people)
        out.label = "Face hash";
    else if (version_ > 0 && version_ < item->versions.size())
        out.version = "version " + count_of(version_, item->versions);
    return out;
}
void Menu::hash_row(Rect at, const Shared& it)
{
    if (!it.hash)
        return;
    Painter& p = ui_.p;
    const std::string id = hex(it.hash);
    const std::string more = !it.version.empty() ? "as " + it.version.substr(0, it.version.find(':')) : it.by == ByHash::search ? "for Ace's search only" : "";
    const float button = ui_.small_width("Copy hash"), cy = at.cy() - (more.empty() ? 0.f : 7.f);
    p.text(at.x, cy, it.label, 14, regular, ink::quiet);
    p.text(at.x + p.width(it.label, 14, regular) + 7, cy, id, 14.5f, semibold, ink::white);
    if (!more.empty())
        p.text(at.x, cy + 16, p.fit(more, 12.5f, regular, at.w - button - 10), 12.5f, regular, ink::quiet);
    if (ui_.small_button(kCopyHash, {at.right() - button, at.y, button, at.h}, "Copy hash")) // on another thread: read_answers says how it went
        loader_.copy(id, "Copied " + id + "." + (it.by == ByHash::no ? " But Ace can't put it on by its hash."
                                                 : it.version.starts_with("version ") ? std::string(it.by == ByHash::search ? " Paste it in Ace's search" : " Paste it in Custom hash") + ", then pick " + it.version + "."
                                                 : !it.version.empty() ? " Its version can't be shared."
                                                 : it.by == ByHash::search ? " Paste it in Ace's search. Custom hash can't put it on." : ""));
}
void Menu::big_choice(Rect r, std::string_view what, bool ready)
{
    Painter& p = ui_.p;
    if (ready) {
        p.gradient(r, ui_.over(r) ? rgb(0xB81327) : ink::pill0, ui_.over(r) ? rgb(0xF92A3E) : ink::pill1, 10);
        p.text(r.cx(), r.cy(), what, 16, bold, ink::white, centre);
    } else {
        p.fill(r, rgb(0xFF4854, .12f), 10);
        p.text(r.cx(), r.cy(), what, 16, bold, ink::quiet, centre);
    }
    if (ui_.stop(kPut, r, 10)) // a button that can't work still says why
        put();
}
void Menu::side_panel()
{
    Painter& p = ui_.p;
    p.fill(kSide, ink::panel, 14);
    p.edge(kSide, ink::edge, 14);
    const float x = kSide.x + 19, y = kSide.y, w = kSide.w - 38;
    const Card shown = card();
    const bool card_up = shown != Card::none, hashes = hash_page() && !card_up, people = page_ == Page::people && !hashes, wearing = page_ == Page::wearing, patterns = page_ == Page::patterns && !card_up, coloured = colour_page() && !card_up;
    const Item* item = grid_page() && !card_up ? selected() : nullptr;
    const WornPiece* piece = worn_piece(item);
    const HashAnswer* answer = hashes ? hash_answer_.get() : nullptr;
    const Look& now = look();
    const WornPiece* on_hash = hashes ? on_by_hash() : nullptr;

    std::string title, text;
    std::optional<Saves> label;
    std::string shape = "person";
    std::uint32_t seed = 3;
    bool placed = false; // has its place already: the label counts that
    const std::string why = item && piece_page() ? why_not(*item) : std::string();
    const std::vector<Item>* all = item && piece_page() ? family(static_cast<std::size_t>(selected_ % kCards)) : nullptr; // its colours
    if (card_up) {
        title = shown == Card::credits ? "ace" : std::string(name_of(who_)) + "'s look";
        text = shown == Card::question || shown == Card::code ? "Nothing has changed yet." : "";
    } else if (item) {
        title = item->name;
        label = label_of(*item);
        placed = stored(item->id);
        text = item->note.empty() ? kLabels[static_cast<std::size_t>(*label)].says : ready_now(item) ? item->note_here : item->note;
        if (item->why.empty() && !why.empty()) // only the running game says no
            text = why;
        else if (std::string already = on_already(*item); !already.empty())
            text = std::move(already);
        shape = item->shape;
        seed = letters(item->name) * 7;
    } else if (hashes) {
        title = !answer || !answer->hash ? "Custom hash" : answer->name.empty() ? hex(answer->hash) : answer->name;
        text = "Paste a hash and press Check. Nothing changes until you put it on.";
        shape = "ink";
        if (answer && answer->hash) {
            const bool refused = !answer->good && !answer->needs_anyway;
            if (!refused)
                label = answer->saves;
            text = !answer->note.empty() || refused ? answer->note : kLabels[static_cast<std::size_t>(answer->saves)].says;
            if (on_hash)
                text = how_off(answer->hash, on_hash->item.saves == Saves::again);
            placed = !refused && std::find(now.stored_hashes.begin(), now.stored_hashes.end(), answer->hash) != now.stored_hashes.end();
            shape = answer->shape;
            seed = answer->hash >> 16;
        }
    } else if (colour_page()) {
        if (tones())
            colour_words(title, text, label);
    } else if (slider_page()) {
        title = std::string(name_of(who_)) + "'s body";
        text = "Sliders move in fixed steps, because those are the steps the game can keep.";
        if (const MatchBody& m = now.match_body; m.known)
            text = (m.says.empty() ? "The button below changes only the skin, not the shape." : m.says) + " " + text;
        if (ui_.big_button(kMatchBig, {x, y + 321, w, 42}, kMatchBody, true, view_->can(Feature::swap) && can_now() && !waiting_ && !stopped() && now.match_body.known && !now.match_body.matches))
            send({.op = Request::Op::match_body, .who = who_});
        if (view_->can(Feature::sliders) && list_near_)
            label = shown_->sliders;
    } else if (wearing && list_ready_ && shown_->connected) {
        title = !now.wearing ? "Not read yet" : words_.text.empty() ? "Nothing here" : "Nothing found";
        text = !now.wearing ? "Nothing was changed." : kind_ == kNotOn && words_.text.empty() ? "Everything in " + std::string(name_of(who_)) + "'s storage places is on, or in an outfit." : words_.text.empty() ? std::string(name_of(who_)) + " has nothing like this on." : "Try a shorter name, or pick All.";
    } else if (patterns) { // its own texts, below
    } else if (!grid_page()) {
        title = kTabs[static_cast<int>(page_)];
        text = "This page comes later.";
    } else if (list_ready_ && shown_->connected && !shown_->problem.empty()) {
        title = "No list";
        text = "Nothing was changed.";
    } else if (list_ready_ && shown_->connected) {
        const Who other = who_ == Who::jason ? Who::lucia : Who::jason;
        const std::uint32_t there = shown_->found.on_other;
        const bool hidden = std::any_of(shown_->found.without.begin(), shown_->found.without.end(), [](std::size_t n) { return n > 0; });
        title = hidden ? "Filters hide it" : "Nothing found";
        text = hidden ? "There is something here, but your filters hide it. The list says which one to take away."
               : there ? number(static_cast<int>(there)) + " found on " + name_of(other) + ". Switch character at the top."
               : !id_in(words_.text).empty() ? "This id is in none of the lists. Custom hash can check it." : page_ == Page::people ? "Try a shorter name." : only_.any() ? "Clear the filters, or try a shorter name." : "Try a shorter name, or pick All.";
        if (!hidden && !there && !id_in(words_.text).empty() && ui_.big_button(kPut, {x, y + 321, w, 42}, "Open in Custom hash", true))
            hash_from_search();
    } else if (list_ready_) {
        title = "Not connected yet";
        text = "Nothing on this page can change your character.";
    }

    if (coloured && !eyes_ && tone())
        placed = std::find(now.stored_hashes.begin(), now.stored_hashes.end(), tone()->hash) != now.stored_hashes.end();
    placed = placed && label && why.empty() && (*label == Saves::uses_place || *label == Saves::untested);
    if (placed) // but what a test has shown is worth more than the place
        text = *label == Saves::uses_place ? "It has a storage place already, so it takes no new one."
               : (item || answer) && !(item ? item->note_placed : answer->note_placed).empty() ? (item ? item->note_placed : answer->note_placed)
               : "It has a storage place already. This piece was not tested in the game yet.";
    if (item && piece_page() && why.empty() && !item->note_shirt.empty() &&
        (!view_->status.complete_clothes || (now.wearing && std::any_of(now.wearing->pieces.begin(), now.wearing->pieces.end(), [&](const WornPiece& o) { return o.hash == item->hash && o.gaps; }))))
        text += " " + item->note_shirt;

    // The picture; on the people page it is small and stands beside the name. Elsewhere the draft's places are kept, and
    // a long name, a long text or a version row takes its room from the picture.
    const bool tall = people && item, stepped = item && !tall && item->versions.size() > 1, colours = all && in_colours(*all);
    const float put_y = y + 321, title_x = tall ? kSide.x + 105 : x, title_w = kSide.right() - 18 - title_x;
    const float version_y = put_y - 38, family_y = (stepped ? version_y - 8 : put_y - 10) - (colours ? 56 : 28);
    const float end = all ? family_y - 8 : stepped ? version_y - 8 : put_y - 10; // of the texts
    const std::string what_else = item && !tall ? about(*item) : std::string();
    const bool dotted = item && !tall && !item->colour.empty();
    const float else_x = x + (dotted ? 17.f : 0.f);
    const auto& else_lines = p.wrap(what_else, 14, regular, kSide.right() - 18 - else_x, all && stepped ? 1 : 2);
    const float else_high = what_else.empty() ? 0.f : 19 * static_cast<float>(else_lines.size());
    const auto& text_lines = p.wrap(text, 15, regular, w, hashes ? 6 : 5);
    const float label_y = tall ? y + 81 : std::min(y + 243, end - 12 - 21 * static_cast<float>(text_lines.size()));
    // The whole name, smaller when it is long. Only one that no panel could hold loses its middle
    const float title_end = label_y - (else_high > 0 ? 31.f : 26.f) - else_high;
    const bool long_name = p.wrap(title, tall ? 18.f : 20.f, bold, title_w, 9).size() > (tall || all || stepped ? 2u : 3u);
    const float size = (tall ? 18.f : 20.f) - (long_name ? 4.f : 0.f), step = size + (long_name ? 3.f : 4.f);
    const auto& title_lines = p.wrap(title, size, bold, title_w, tall ? (long_name ? 3 : 2) : std::clamp(1 + static_cast<int>((title_end - y - 22) / step), 1, 6), true);
    float at = tall ? y + 30 : std::min(y + 155, title_end - step * static_cast<float>(title_lines.size() - 1));
    const float high = tall ? 76.f : std::floor((at - y - 35) / 4) * 4;
    PictureJob job;
    job.type = PictureJob::Type::one;
    job.w = static_cast<int>(std::lround(high * 2.3f * p.k));
    job.h = static_cast<int>(std::lround(high * p.k));
    job.shapes.emplace_back(shape, seed);
    job.key = shape + '/' + std::to_string(seed) + '/' + std::to_string(job.w);
    if (coloured) {
        if (!title.empty() && high >= 24)
            big_colour({x, y + 19, w, high - 4});
    } else if (!title.empty() && high >= 32) {
        const std::string key = job.key;
        const Rect box = tall ? Rect{x - 4, y + 15, 84, 76} : Rect{x, y + 15, 276, high};
        const float jw = static_cast<float>(job.w), jh = static_cast<float>(job.h);
        art_.want(std::move(job));
        p.clip(box);
        art_.picture(p, PictureJob::Type::one, key, std::round(p.sx(box.x) + (box.w * p.k - jw) * .5f), p.sy(box.y), jw, jh);
        p.unclip();
    }
    for (const std::string& line : title_lines) {
        p.text(title_x, at, line, size, bold, ink::white);
        at += step;
    }
    if (!what_else.empty()) {
        at -= 1;
        if (dotted)
            colour_dot(x + 6, at, 11, item->rgb);
        for (const std::string& line : else_lines) {
            p.text(else_x, at, line, 14, regular, ink::quiet);
            at += 19;
        }
    }
    at = label_y;
    if (label) {
        dot(title_x + 4.5f, at, *label);
        p.text(title_x + 17, at, coloured && eyes_ && !colour_on() && now.colours.eye_places == 1 ? "Should save, uses 1 of 23 places" : piece ? piece->label.c_str() : placed && *label == Saves::uses_place ? "Saves, has its place" : kLabels[static_cast<std::size_t>(*label)].name, tall ? 14.f : 15.f, bold, ink::white);
        at += 24;
    }
    if (tall && !text.empty() && !item->note.empty())
        p.text(x, y + 102, p.fit(text, 13.5f, regular, w), 13.5f, regular, ink::soft);
    if (!tall)
        for (const std::string& line : text_lines) {
            p.text(x, at, line, 15, regular, ink::soft);
            at += 21;
        }
    if (stepped) {
        const float next = ui_.small_width("Next"), back = ui_.small_width("Back"), top = version_y;
        const std::size_t n = item->versions.size();
        version_ = std::min(version_, n - 1);
        p.text(x, top + 14, p.fit("Version " + count_of(version_, item->versions), 14.5f, semibold, w - next - back - 14), 14.5f, semibold, ink::white);
        if (ui_.small_button(kVersion, {x + w - next - 6 - back, top, back, 28}, "Back"))
            version_ = (version_ + n - 1) % n;
        if (ui_.small_button(kVersion + 1, {x + w - next, top, next, 28}, "Next"))
            version_ = (version_ + 1) % n;
    }

    if (all) {
        const auto it = std::find_if(all->begin(), all->end(), [&](const Item& i) { return i.id == item->id; });
        const int chosen = static_cast<int>(it - all->begin());
        if (const int to = family_row({x, family_y, w, colours ? 56.f : 28.f}, *all, chosen); to != chosen)
            colour_ = (*all)[static_cast<std::size_t>(to)].id;
    }

    if (tall) {
        p.text(x, y + 123, "What to change", 14.5f, bold, ink::white);
        const std::string skin = std::string("Keep ") + name_of(who_) + "'s own skin";
        const SwapChoice& has = item->has;
        const struct { const char* name; bool& value; bool can; } ticks[] = {
            {"Face and make-up", choice_.face, has.face}, {"Hair", choice_.hair, has.hair}, {"Body and skin", choice_.body, has.body},
            {"Clothes", choice_.clothes, has.clothes}, {skin.c_str(), choice_.keep_own_skin, has.keep_own_skin}};
        p.fill({x, y + 237, w, 1}, ink::edge);
        const auto row = [&](int i) { return Rect{x, (i < 4 ? y + 137 : y + 145) + static_cast<float>(i) * 24, w, 24}; };
        const bool face = choice_.face && has.face, body = choice_.body && has.body;
        for (int i = 0; i < 5; ++i)
            ui_.check(kTick + i, row(i), ticks[i].name + std::string(ticks[i].can ? "" : i < 4 ? ": not in this look" : ": no need"), ticks[i].value, ticks[i].can);
        ui_.check(kTick + 5, row(5), kMatchBody + std::string(!face ? ": needs a face" : body ? ": no need" : ""), choice_.match_body, face && !body);
        const bool burnt = can_lose_sunburn(*item);
        ItemId& wanted = want_sunburn_[static_cast<std::size_t>(who_)];
        if (now.known && now.person != wanted)
            wanted = 0; // somebody else is on
        bool none = no_sunburn(*item);
        if (ui_.check(kTick + 6, row(6), std::string("No sunburn") + (burnt ? "" : ": there is none"), none, burnt)) {
            choice_.no_sunburn = none;
            if (now.known && now.person == item->id)
                wanted = none ? 0 : item->id;
        }
    }

    // storage places: used ones red, the ones this item would take white
    const bool places_known = view_->can(Feature::places) && view_->status.ready && now.known;
    const int used = static_cast<int>(std::count(now.places.begin(), now.places.end(), true)), free = free_of(now);
    const Worn* worn_now = item && !people ? worn(item->id) : nullptr;
    const bool on = item && (people ? now.person == item->id : worn_now != nullptr);
    const bool here_already = item && !people && !wearing && !on_already(*item).empty(); // a hat, or from an outfit
    const bool only_on = on_hash || (here_already && nothing_to_put(*item)), other_version = here_already || (worn_now && stepped && worn_now->version != item->versions[version_].id);
    const HashPick picked = hashes ? pick() : HashPick{};
    const int need = patterns ? patterns_.need() : slider_page() ? now.match_body.places : coloured ? eyes_ ? eye_ && !colour_on() ? now.colours.eye_places : 0 : !tone_on(tone_) && view_->question == places_question() ? std::max(0, view_->places) : 0 : ((picked.hash && !on_hash) || (item && (people || !(on || only_on)))) && view_->question == places_question() ? std::max(0, view_->places) : 0;
    const bool too_many = places_known && need > free;

    if (patterns)
        patterns_.side({x, y, w, 363});
    if (coloured && tones()) {
        const bool can = view_->can(Feature::put_on), on_now = colour_on();
        const std::string_view what = !can ? "Not connected yet" : waiting_ && now_ - waiting_since_ > .15 ? "Working..." : on_now ? "It is on" : "Put on";
        const Rect r{x, put_y, w, 42};
        big_choice(r, what, can && can_now() && !waiting_ && !stopped() && !on_now && colour_why().empty());
    }
    if (item || hashes) {
        const bool can = view_->can(wearing ? Feature::wearing : hashes ? Feature::hashes : people ? Feature::swap : Feature::put_on);
        const std::string_view what = !can ? "Not connected yet" : waiting_ && now_ - waiting_since_ > .15 ? "Working..."
                                      : wearing ? (!piece || !piece->off ? spare_piece(item) ? "Stays" : "Stays on" : spare_piece(item) ? "Free its place" : piece->slider >= 0 ? "Set to normal" : "Take off")
                                      : people ? (on ? "Change again" : "Become this person") : only_on ? "It is on" : other_version ? "Change version" : on ? "Take off" : "Put on";
        const bool ready = can && can_now() && !waiting_ && !stopped() && !only_on && (on || why.empty()) && (!wearing || (piece && piece->off)) && (!people || choice(*item).any()) && (!hashes || (picked.hash && (picked.anyway || answer->good)));
        Rect r{x, put_y, w, 42};
        if ((page_ == Page::clothing || (piece && piece->group == WearGroup::clothing && !spare_piece(item))) && item && patterns_.changeable(piece ? piece->hash : item->hash)) {
            const float half = 134;
            r.w -= half + 8;
            const std::uint32_t it = piece ? piece->hash : item->hash;
            if (ui_.big_button(kPattern, {r.right() + 8, put_y, half, 42}, "Change pattern", false)) {
                go_to(Page::patterns);
                return patterns_.open(it); // item belonged to the old page
            }
        }
        big_choice(r, what, ready);
    }
    {
        const Rect r{x, y + 368, w, 32};
        const bool can = view_->can(Feature::undo) && view_->status.can_undo && !waiting_;
        const bool hover = can && ui_.over(r);
        p.edge(r, hover ? ink::hot : rgb(0xFF4854, can ? .17f : .08f), 10);
        p.text(r.cx(), r.cy(), !view_->can(Feature::undo) ? "Undo isn't connected yet" : can && !view_->status.undo_what.empty() ? p.fit("Undo: " + view_->status.undo_what, 15, semibold, w - 24) : "Undo", 15, semibold, hover ? ink::white : rgb(0xD8C9CA, can ? 1.f : .45f), centre);
        if (can && ui_.stop(kUndo, r, 10))
            send({.op = Request::Op::undo, .who = who_});
    }
    if (patterns)
        patterns_.share_row({x, y + 405, w, 26});
    hash_row({x, y + 405, w, 26}, coloured ? eyes_ ? Shared{} : tone() ? Shared{.hash = tone()->hash, .by = tone()->by_hash} : Shared{.hash = now.colours.normal_tone} : shared(item, answer));
    p.text(x, y + 448, "Storage places", 14.5f, bold, ink::white);
    std::string count = places_known ? std::to_string(used) + " of 23 used" : "not read yet";
    if (places_known && need)
        count = too_many ? "needs " + std::to_string(need) + ", only " + std::to_string(free) + " free" : std::to_string(used) + " used, this needs " + std::to_string(need);
    p.text(x + w, y + 448, count, 14.5f, regular, too_many ? ink::bad : ink::quiet, right);
    const auto kept_free = [&](int i) { return now.free_places >= 0 && (i < 2 || i == 22); }; // the hat, glasses and headphones the player picks up in the game
    std::array<bool, kPlaces> fresh{};
    int left = too_many ? 0 : need;
    for (const auto [from, to] : {std::pair{11, 4}, {21, 13}, {3, 0}, {12, 12}, {22, 22}})
        for (int i = from; i >= to && left > 0; --i)
            if (!now.places[static_cast<std::size_t>(i)] && !kept_free(i)) {
                fresh[static_cast<std::size_t>(i)] = true;
                --left;
            }
    if (places_known) { // why "used" and "free" are not 23 together, and what sits in places when little is on
        const int for_game = now.free_places >= 0 ? 23 - used - free : 0;
        int wheel = 0, other = 0, outfits = 0;
        if (now.wearing)
            for (const std::uint32_t h : now.stored_hashes) {
                if (std::any_of(now.wearing->pieces.begin(), now.wearing->pieces.end(), [&](const WornPiece& one) { return one.hash == h; }))
                    continue;
                const auto& all_spare = now.wearing->spare;
                const auto s = std::find_if(all_spare.begin(), all_spare.end(), [&](const SparePiece& one) { return one.piece.hash == h; });
                ++(s == all_spare.end() ? outfits : s->wheel ? wheel : other);
            }
        std::string rest;
        for (const auto& [n, what] : {std::pair{wheel, " on the wheel"}, {other, " not on"}, {outfits, " in other outfits"}})
            if (n)
                rest += ", " + std::to_string(n) + what;
        std::string kept = for_game > 0 ? std::to_string(for_game) + " kept free for the game" + rest : rest.empty() ? "" : rest.substr(2);
        if (for_game > 0 && p.width(kept, 12.5f, regular) > w)
            kept = std::to_string(for_game) + " kept free" + rest;
        p.text(x, y + 485, p.fit(kept, 12.5f, regular, w), 12.5f, regular, ink::quiet);
    }
    for (int i = 0; i < static_cast<int>(kPlaces); ++i) {
        const float bar = (w - 22 * 3) / 23;
        const Rect r{x + static_cast<float>(i) * (bar + 3), y + 459, bar, 16};
        if (places_known && now.places[static_cast<std::size_t>(i)])
            p.gradient_down(r, ink::bar1, ink::bar0);
        else
            p.fill(r, places_known && fresh[static_cast<std::size_t>(i)] ? ink::white : places_known && kept_free(i) ? rgb(0xFF4854, .05f) : ink::track, 2);
    }
}

// ---- codes ----
void Menu::check_code()
{
    close_card();
    send({.op = Request::Op::check_code, .who = who_, .text = code_.text});
}
void Menu::share_panel()
{
    Painter& p = ui_.p;
    p.fill(kShare, ink::panel, 14);
    p.edge(kShare, ink::edge, 14);
    bool changed = false, paste = false;
    bool go = ui_.field(kCode, {kShare.x + 7, kShare.y + 5, 1026, 40}, code_, "Paste an Ace, SaveGarage or NPC code", 16, false, changed, paste);
    if (paste)
        loader_.paste_into(kCode);
    if (changed)
        checked_code_.clear();

    const float y = kShare.y + 48;
    float x = kShare.right() - 63;
    const struct { const char* name; CodeKind kind; } copies[] = {{"Copy body code", CodeKind::body}, {"Copy outfit code", CodeKind::outfit}, {"Copy car code", CodeKind::car}};
    constexpr int n = kCarsReady ? 3 : 2;
    Rect at[n];
    for (int i = 0; i < n; ++i) {
        const float w = ui_.small_width(copies[i].name);
        at[i] = {x - w, y, w, 28};
        x -= w + 6;
    }
    for (int i = n - 1; i >= 0; --i) // left to right, for Tab
        if (ui_.small_button(kCopy + i, at[i], copies[i].name))
            send({.op = Request::Op::export_code, .who = who_, .code = copies[i].kind});

    const Rect arrow{kShare.right() - 49, kShare.y + 46, 32, 32};
    go = ui_.stop(kSend, arrow, 9) || go;
    const bool hover = ui_.over(arrow);
    p.gradient(arrow, hover ? rgb(0xFF4A5A) : ink::bar1, hover ? rgb(0xB81327) : ink::pill0, 9);
    p.line(arrow.cx(), arrow.y + 21.5f, arrow.cx(), arrow.y + 11, ink::white, 2);
    p.line(arrow.cx() - 4.5f, arrow.y + 15.2f, arrow.cx() + .4f, arrow.y + 10.5f, ink::white, 2);
    p.line(arrow.cx() + 4.5f, arrow.y + 15.2f, arrow.cx() - .4f, arrow.y + 10.5f, ink::white, 2);
    if (go) {
        if (code_.text.find_first_not_of(' ') == std::string::npos)
            say("Paste a code first: click the line above, then press Ctrl and V.", Mood::bad);
        else if (checked_code_ == code_.text)
            import(code_tick_);
        else {
            check_code();
        }
    }

    const std::string_view text = say_.empty() ? std::string_view(kCarsReady ? "Outfits, cars and body sliders" : "Outfits and body sliders") : std::string_view(say_);
    const Color c = mood_ == Mood::bad && !say_.empty() ? ink::bad : mood_ == Mood::good && !say_.empty() ? ink::white : ink::quiet;
    const float room = say_room_ = x - 14 - (kShare.x + 21);
    if (p.width(text, 14.5f, regular) <= room) {
        p.text(kShare.x + 21, kShare.y + 62, text, 14.5f, regular, c);
    } else {
        const auto& lines = p.wrap(text, 13, regular, room, 2);
        for (std::size_t i = 0; i < lines.size(); ++i)
            p.text(kShare.x + 21, kShare.y + 54 + 16 * static_cast<float>(i), lines[i], 13, regular, c);
    }
}

} // namespace ace

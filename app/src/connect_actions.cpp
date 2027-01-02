// The real actions: from the menu's items, people, hashes, sliders and codes to actions::Session, and back to what the menu
// shows. All truth about looks, saves, Undo and repairs is in actions/, all truth about codes in share/. This file only
// translates, and keeps Ace still while another plugin that changes clothes is there.
//
// Everything runs on the script tick, except the making: the lists and the Session are made on a thread of their own,
// because that takes longer than a tick may.
#include "lists.hpp"
#include "menu.hpp"
#include "pattern_work.hpp"

#include "ace/actions/session.hpp"
#include "ace/live/vise_natives.hpp"
#include "ace/maker/menu.hpp"
#include "ace/maker/vise_engine.hpp"
#include "ace/preview/preview.hpp"
#include "ace/share/share.hpp"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <thread>

namespace ace {
namespace {
using actions::Session;
using How = Reply::How;

Reply no(std::string why) { return {How::failed, std::move(why), {}}; }
constexpr const char* kNoSave = "Load a save first and play as Jason or Lucia.";

int parts_of(const SwapChoice& c) { return (c.face ? swap::kFace : 0) | (c.hair ? swap::kHair : 0) | (c.body ? swap::kBody : 0) | (c.clothes ? swap::kClothes : 0); }

int slider_of(std::uint32_t kit) // the menu's number, -1: no step of a slider
{
    for (std::size_t i = 0; i < kSliders; ++i)
        if (const auto at = codes::find_body_slider(kSliderInfo[i].id))
            for (const auto& step : codes::body_sliders()[*at].steps)
                if (step.kit == kit)
                    return static_cast<int>(i);
    return -1;
}

// Plugins that change clothes too. Two of them at once undo each other's work, and the save gets something in between
constexpr struct { const wchar_t* file; const char* name; } kOthers[] = {
    {L"vanta.asi", "VANTA"}, {L"VantaTrainer.asi", "VANTA"}, {L"ace-facetest.asi", "Ace's face test"}, {L"ace-savetest.asi", "Ace's save test"}};

// The note that outlives Ace, but not the game: its camera is on. The next Ace reads it and gives the camera back
constexpr const wchar_t* kFilmNote = L"ACE_PREVIEW"; // ace-previewtest uses the same one
std::string read_film_note()
{
    wchar_t text[128]{};
    const DWORD n = GetEnvironmentVariableW(kFilmNote, text, 128);
    std::string out;
    for (DWORD i = 0; i < n && n < 128; ++i)
        out += static_cast<char>(text[i]);
    return out;
}
void write_film_note(const std::string& text) { SetEnvironmentVariableW(kFilmNote, text.empty() ? nullptr : std::wstring(text.begin(), text.end()).c_str()); }
#ifdef ACE_TEST
std::atomic<std::int64_t> test_ms{-1}; // the pretend game's own time, so that a test needs no real seconds
#endif
std::int64_t steady_ms() // not VISE's step added up: that one stands still in a pause
{
#ifdef ACE_TEST
    if (const std::int64_t t = test_ms; t >= 0)
        return t;
#endif
    LARGE_INTEGER t, rate;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&rate);
    return t.QuadPart / rate.QuadPart * 1000 + t.QuadPart % rate.QuadPart * 1000 / rate.QuadPart;
}

// The game's own step that takes a new piece into its list. The test puts the one of its pretend game in here
struct AddStep final : maker::Engine {
    maker::ViseEngine own;
    std::atomic<maker::Engine*> test{nullptr};
    maker::Engine& now() { return test ? *test : own; }
    const maker::Engine& now() const { return test ? static_cast<const maker::Engine&>(*test) : own; }
    const maker::Addresses& addresses() const override { return now().addresses(); }
    bool ready() override { return now().ready(); }
    maker::Added add(std::uint64_t piece) override { return now().add(piece); }
    const std::string& why() const override { return now().why(); }
};

class LiveActions final : public Actions {
public:
    LiveActions(const vise_host_api_v1* host, const std::filesystem::path& folder, const ActionOptions& options)
        : folder_(folder), options_(options), natives_(new live::ViseNatives)
    {
        look_for_others();
        maker_ = std::thread([this, host = vise::Host(host)] { make(host); });
    }
    ~LiveActions() override // no script tick any more: nothing may be let go of, so the Session stays where it is
    {
        maker_.join();
        if (Session* s = made_)
            s->end_disk();
    }

    bool connected(Feature) const override { return true; } // cars and redrawing have an honest answer of their own
    void tick(double seconds, bool open) override
    {
        ms_ += seconds * 1000;
        if (ms_ >= next_look_) { // the others may be loaded after Ace
            next_look_ = ms_ + 1000;
            look_for_others();
        }
        if (!s_ && !(s_ = made_.load(std::memory_order_acquire)))
            return;
        LARGE_INTEGER from, to, rate;
        QueryPerformanceCounter(&from);
        if (!work_)
            work_ = work_made_; // null: without the item list there is no page Patterns, and everything goes on as before
        const std::string held = blocked_.empty() ? own_dont_save() : std::string();
        if (whole_)
            add_step_->own.on_script_tick(); // the Session stores clothes, and that may need the add step
        s_->hold_still(held.empty() ? blocked_ : held);
        s_->show(open);
        s_->tick(static_cast<std::int64_t>(ms_));
        if (work_) {
            add_step_->own.on_script_tick();
            work_->tick(static_cast<std::int64_t>(ms_));
        }
        QueryPerformanceCounter(&to);
        QueryPerformanceFrequency(&rate);
        if (const double ms = static_cast<double>(to.QuadPart - from.QuadPart) * 1000 / static_cast<double>(rate.QuadPart); ms > slowest_ * 1.2) { // only the records
            slowest_ = ms;
            char text[64];
            std::snprintf(text, sizeof text, "slowest tick so far: %.1f ms", ms);
            say(text);
        }
    }
    Film film(const FilmWish& wish, bool show) override
    {
        if (!s_) // no natives before that either
            return {};
        if (!film_) // made with preview = off too: an earlier Ace may have left its camera on
            film_ = std::make_unique<preview::Preview>(*natives_, preview::Options{.log = options_.log, .read_note = read_film_note, .write_note = write_film_note});
        live::Live& game = s_->game();
        preview::Now now;
        now.ms = steady_ms();
        now.show = show && options_.preview && blocked_.empty();
        now.calm = game.calm();
        now.loads = game.loads();
        now.who = game.played();
        now.unseen = wish.working && film_on_; // she may flicker while a piece goes on: that is no reason to go back to the game's camera
        if (wish.stay)
            now.shot.view = preview::View::keep;
        else if (wish.item != film_item_ || wish.face != film_face_) { // looked up once, not every tick
            film_item_ = wish.item;
            film_face_ = wish.face;
            const auto m = wish.item ? lists_->meaning(wish.item) : std::nullopt;
            film_shot_ = wish.face ? preview::shot_for("Eyes", {}) : m && !m->person ? preview::shot_for(m->piece.kind_name, m->piece.name) : preview::Shot{};
            film_kind_ = wish.face ? "Eyes" : m && !m->person ? looked_at_as(m->piece.kind_name) : std::string();
        }
        // Another page or another kind of piece. A search that is still looking changes nothing yet
        if (std::pair now_at{wish.page, wish.stay ? film_at_.second : film_kind_}; now_at != film_at_) {
            film_at_ = std::move(now_at);
            ++film_about_;
        }
        now.about = film_about_;
        if (!wish.stay)
            now.shot = film_shot_;
        now.turn = wish.turn;
        now.tilt = wish.tilt;
        now.zoom = wish.zoom;
        now.free_from = wish.free_from;
        now.aspect = wish.aspect;
        now.lamps = 1'600; // found in the real game
        const preview::Shown shown = film_->tick(now);
        film_on_ = shown.on;
        return {.on = shown.on, .dark = shown.curtain, .line = options_.preview ? shown.line : ""};
    }
    void film_end_of_tick() override { if (film_) film_->end_of_tick(steady_ms()); }
    void film_give_back() noexcept override { if (film_) film_->give_back(); }
    bool film_owes() const noexcept override { return film_ && film_->owes(); }
    void film_settle() noexcept override { if (film_ && !film_settled_) film_settled_ = film_->settle_after_crash(steady_ms()); }
    void read(Status& out) override
    {
        out = {};
        if (!s_) {
            out.why_not = not_yet();
            out.blocked = !blocked_.empty();
            return;
        }
        const actions::Status& now = s_->status();
        notices(now, out);
        for (const Who who : {Who::jason, Who::lucia})
            fill(who, now.look[static_cast<int>(to_swap(who))], out.look[static_cast<std::size_t>(who)]);
        if (out.playing) {
            const actions::SkinMatch m = s_->body_match(to_swap(*out.playing));
            using Is = actions::SkinMatch::Is;
            out.look[static_cast<std::size_t>(*out.playing)].match_body = {m.is != Is::NotRead, m.is == Is::Already, m.is == Is::Ready ? m.places.more : 0, m.says};
            const swap::Who w = to_swap(*out.playing);
            const actions::SkinTone tone = s_->tone(w);
            const PatternWork::Eyes eyes = work_ ? work_->eyes_on(w) : PatternWork::Eyes{.why_not = desk_.problem()};
            out.look[static_cast<std::size_t>(*out.playing)].colours = {tone.known, tone.on, tone.normal, tone.normal_known, eyes.known, eyes.kit == eyes.original, eyes.picture, eyes.places, eyes.why_not};
        }
        out.complete_clothes = whole_ != nullptr;
        out.ready = out.playing && out.look[static_cast<std::size_t>(*out.playing)].known;
        if (out.ready != told_ready_) {
            told_ready_ = out.ready;
            say(out.ready ? std::string("the menu can work: playing as ") + (*out.playing == Who::lucia ? "Lucia" : "Jason") : "nobody is played, or nothing could be read yet");
        }
    }
    void read_closed(Status& out) override
    {
        if (s_)
            notices(s_->notices(), out);
    }

    int places_needed(Who who, ItemId item, const SwapChoice& choice) override
    {
        const auto m = s_ ? lists_->meaning(item) : std::nullopt;
        if (!m || m->who != who)
            return -1;
        const swap::Who w = to_swap(who);
        const actions::Places p = m->person ? (choice.match_body ? s_->places_with_skin(w, m->person->id, parts_of(choice), choice.keep_own_skin, choice.no_sunburn) : s_->places_needed(w, m->person->id, parts_of(choice), choice.keep_own_skin, choice.no_sunburn)) : s_->places_needed(w, {s_->pick(w, m->piece.id)});
        return p.known ? p.more : -1;
    }
    CanGo can_go(Who who, ItemId item) override
    {
        const auto m = piece(who, item);
        if (!m)
            return {};
        actions::Can can = s_->can_go_on(to_swap(who), m->piece.id);
        return {item, can.now, can.on, std::move(can.why), can.version};
    }
    int places_needed(Who who, const HashPick& pick) override
    {
        if (!s_)
            return -1;
        const actions::Places p = s_->places_needed(to_swap(who), {hash_pick(who, pick)});
        return p.known ? p.more : -1;
    }

    Reply put_on(Who who, ItemId item, std::uint32_t version) override
    {
        const auto m = piece(who, item);
        return m ? put_on_these(to_swap(who), s_->pick(to_swap(who), m->piece.id, version)) : no("This piece is not in Ace's list.");
    }
    Reply take_off(Who who, ItemId item) override
    {
        const auto m = piece(who, item);
        return m ? take_off_this(to_swap(who), m->piece.id) : no("This piece is not in Ace's list.");
    }
    Reply swap(Who who, ItemId item, const SwapChoice& choice) override
    {
        const auto m = s_ ? lists_->meaning(item) : std::nullopt;
        if (!m || !m->person || m->who != who)
            return no("This person is not in Ace's list.");
        const int parts = parts_of(choice);
        if (choice.match_body && !choice.body)
            return start(s_->become_and_match(to_swap(who), m->person->id, parts, choice.keep_own_skin, choice.no_sunburn));
        return start(s_->become(to_swap(who), m->person->id, parts == swap::possible_parts(*m->person) ? -1 : parts, choice.keep_own_skin, choice.no_sunburn));
    }
    Reply put_on_hash(Who who, const HashPick& pick) override { return s_ ? put_on_these(to_swap(who), hash_pick(who, pick)) : no(not_yet()); }
    Reply take_off_hash(Who who, std::uint32_t hash) override { return s_ ? take_off_this(to_swap(who), hash) : no(not_yet()); }
    Reply take_off_any(Who who, std::uint32_t hash) override { return s_ ? start(s_->remove(to_swap(who), {hash})) : no(not_yet()); }
    Reply clothes_off(Who who) override { return s_ ? start(s_->clothes_off(to_swap(who))) : no(not_yet()); }
    Reply spare_off(Who who) override { return s_ ? start(s_->spare_off(to_swap(who))) : no(not_yet()); }
    Reply own_look(Who who) override { return s_ ? start(s_->own_look(to_swap(who))) : no(not_yet()); }
    Reply piercings_out(Who who) override { return s_ ? start(s_->piercings_out(to_swap(who))) : no(not_yet()); }
    Reply match_body(Who who) override { return s_ ? start(s_->match_body(to_swap(who))) : no(not_yet()); }
    Reply skin_tone(Who who, std::uint32_t kit) override { return s_ ? start(s_->skin_tone(to_swap(who), kit)) : no(not_yet()); }
    Reply eye_colour(Who who, std::uint64_t picture) override { return work_ ? steps(work_->eyes(to_swap(who), picture)) : no(s_ ? desk_.problem() : not_yet()); }
    Reply redraw(Who) override { return no("Drawing hair and body again is not in Ace yet. Nothing was changed."); }
    Reply undo() override
    {
        if (!s_)
            return no(not_yet());
        const auto who = s_->notices().playing;
        return who ? work_ ? steps(work_->undo(*who)) : start(s_->undo(*who)) : no(kNoSave);
    }
    PatternDesk* patterns() override { return &desk_; }
    Reply pattern(Who who, const PatternOrder& order) override { return work_ ? steps(work_->order(who, order)) : no(s_ ? desk_.problem() : not_yet()); }

    Reply give_back(Who who, bool yes) override { return s_ ? start(s_->give_back(to_swap(who), yes), false) : no(not_yet()); } // it goes on a moment later: until then nothing uses its place

    Reply set_slider(Who who, int slider, int step) override
    {
        if (!s_ || slider < 0 || slider >= static_cast<int>(kSliders))
            return no(not_yet());
        const SliderInfo& info = kSliderInfo[slider];
        const auto at = codes::find_body_slider(info.id); // share/ has them in another order
        if (!at)
            return no("Ace doesn't know this slider.");
        if (const swap::State* now = s_->seen(to_swap(who)))
            if (const share::Sliders is = share::read_sliders(*now); is.known && is.same_everywhere && is.step[*at] == step)
                return {How::done, {}, {}}; // moved away and back again
        Reply r = start(s_->change(to_swap(who), [lists = share_lists(), n = *at, step](const swap::State& now, hash::Earlier) {
            return planned(share::plan_slider(lists, now, n, step));
        }, info.name));
        slider_ = info.name; // for the sentence at the end
        return r;
    }

    Reply check_code(Who who, std::string_view pasted) override
    {
        if (!s_)
            return no(not_yet());
        if (auto ours = work_ ? work_->check_code(who, pasted) : std::nullopt)
            return *std::move(ours);
        const share::Found found = share::look_at(lists_->table, pasted);
        say("a code was pasted: " + found.sentence); // never the code itself
        if (found.is == share::Is::Hash)
            return no("This is a hash, not a code. Open People, then Custom hash.");
        if (found.is == share::Is::Npc)
            return npc_codes(who, found.npcs);
        if (!found.usable())
            return no(found.sentence.empty() ? "Ace can't read this. Try again." : found.sentence);
        swap::State now;
        if (!s_->notices().playing || !s_->read(to_swap(who), now))
            return no(found.sentence + " Load a save to use it.");
        if (found.is == share::Is::Body)
            return preview(share::plan_body(share_lists(), now, found.body));
        const auto kept = s_->kept(to_swap(who));
        auto plan = share::plan_outfit(share_lists(), now, found.outfit, {.kept = kept});
        std::string tick;
        if (plan.asking) {
            tick = "Put the " + (plan.asking == 1 ? std::string("unknown piece") : std::to_string(plan.asking) + " unknown pieces") + " on too. I know it may not work.";
            if (plan.can == share::Can::No) { // nothing but unknown pieces
                const auto all = share::plan_outfit(share_lists(), now, found.outfit, {.unknown_too = true, .kept = kept});
                if (all.can == share::Can::Yes)
                    return {How::done, plan.preview, {}, plan.lines, tick};
            }
        }
        Reply r = preview(plan);
        if (r.how == How::done)
            r.tick = std::move(tick);
        // The code may bring the very piece one of them was made from. With a storage place of its own Ace can't make the look from it again: Undo says no then
        if (r.how == How::done)
            warn_of_patterns(now, r);
        return r;
    }
    Reply import_code(Who who, std::string_view pasted, bool ticked, const CodeChoice& choice) override
    {
        if (!s_)
            return no(not_yet());
        if (const auto ours = work_ ? work_->import_code(who, pasted) : std::nullopt)
            return steps(*ours);
        const share::Found found = share::look_at(lists_->table, pasted);
        if (found.is == share::Is::Npc) {
            if (choice.which < 0 || choice.which >= static_cast<int>(found.npcs.size()))
                return no("This code is not there any more. Paste it again.");
            const auto clothes = [this, who](const std::vector<std::uint32_t>& pieces) {
                codes::Outfit outfit;
                outfit.character = share::to_codes(to_swap(who));
                for (const std::uint32_t k : pieces)
                    outfit.garments.push_back({k, swap::kBaseState});
                return outfit_planner(std::move(outfit), false);
            };
            return start(s_->put_on_look(to_swap(who), found.npcs[static_cast<std::size_t>(choice.which)].pieces, choice.without, clothes));
        }
        if (!found.usable())
            return no(found.sentence);
        if (found.is == share::Is::Body)
            return start(s_->change(to_swap(who), [lists = share_lists(), body = found.body](const swap::State& now, hash::Earlier) { return planned(share::plan_body(lists, now, body)); }, "Body code"));
        return start(s_->change(to_swap(who), outfit_planner(found.outfit, ticked), "Outfit code"));
    }
    Reply export_code(Who who, CodeKind kind) override
    {
        if (kind == CodeKind::car)
            return no("Cars are not in Ace yet. Nothing was copied.");
        if (!s_)
            return no(not_yet());
        swap::State now;
        if (!s_->read(to_swap(who), now))
            return no("The outfit can't be read. Nothing was copied. Try again in a moment.");
        const int own_patterns = work_ && kind == CodeKind::outfit ? work_->with_originals(now) : 0;
        const share::Export e = kind == CodeKind::body ? share::export_body(now) : share::export_outfit(share_lists(), now, s_->kept(to_swap(who)), carried(to_swap(who)));
        say("copy a code: " + e.sentence);
        if (!e.done)
            return no((e.sentence.empty() ? "There is no code to copy." : e.sentence) + " Nothing was copied.");
        return {How::done, "Copied. " + e.sentence + (own_patterns ? " Your own patterns are not in it: copy those on the page Patterns." : ""), e.code};
    }

    Reply go_on(double) override
    {
        if (!s_)
            return no(not_yet());
        if (stepping_)
            return convert(work_->reply());
        Reply r = convert(s_->reply());
        if (work_ && r.how == How::done && work_->settling()) // the places of made pieces that came off are emptied: a moment
            return {How::working, "One moment...", {}};
        return r;
    }
    void answer(bool yes) override
    {
        if (!s_)
            return;
        say(yes ? "the player says: go on" : "the player says: stop");
        s_->answer(yes);
    }

    void use_add_step(maker::Engine* e) { add_step_->test = e; } // for the test
    live::ViseNatives* natives_when_ready()
    {
        while (!finished_) Sleep(1);
        return natives_;
    }

private:
    void say(const std::string& text) const { if (options_.log) options_.log(text); }
    std::string own_dont_save() const { return whole_ && !whole_->dont_save().empty() ? whole_->dont_save() : work_ ? work_->dont_save() : std::string(); }
    void make(vise::Host host)
    {
        try {
            const Lists& lists = load_lists(folder_);
            for (const std::string* problem : {&lists.index_problem, &lists.table_problem})
                if (!problem->empty())
                    say(*problem);
            natives_->bind(host);
            add_step_->own.bind(host);
            say("game build " + natives_->build() + "; outfits: " + natives_->text() + "; stored pieces: " + natives_->memory_text());
            if (lists.table.ready()) { // without it Ace can't tell which pieces belong to children: it changes nothing at all
                std::error_code e;
                std::filesystem::create_directories(options_.files, e);
                if (e)
                    say("the folder for Ace's files can't be made: " + e.message());
                lists_ = &lists;
                auto* const session = new Session(*natives_, lists.table, lists.index_problem.empty() ? &lists.index : nullptr,
                                        {.folder = options_.files, .build = natives_->build(), .hidden_people = options_.hidden_people, .log = options_.log});
                if (options_.complete_clothes && lists.index_problem.empty()) { // before anybody can use the Session
                    whole_ = new maker::WholeCopies(*natives_, *add_step_, maker::whole_options(lists.table, lists.index, [this](const std::string& t) { say(t); }));
                    session->game().store_whole_with(whole_);
                    say("complete clothes: on. " + add_step_->own.text());
                }
                if (lists.index_problem.empty())
                    try {
                        say("patterns: " + add_step_->own.text());
                        std::ifstream in(folder_ / "ace-patterns.bin", std::ios::binary);
                        auto* const work = new PatternWork({*natives_, *session, *add_step_, lists.table, lists.index, whole_ != nullptr}, options_.files, std::string(std::istreambuf_iterator<char>(in), {}), [this](const std::string& t) { say(t); });
                        work_made_ = work;
                        desk_.to.store(work, std::memory_order_release);
                    } catch (const std::exception& error) {
                        say(std::string("patterns: the start went wrong: ") + error.what());
                    }
                made_.store(session, std::memory_order_release);
            }
        } catch (const std::exception& e) {
            say(std::string("the start went wrong: ") + e.what());
        }
        desk_.never = !desk_.to.load();
        finished_ = true;
    }
    void look_for_others()
    {
        const char* found = nullptr;
        std::error_code e;
        for (const auto& other : kOthers)
            if (!found && (GetModuleHandleW(other.file) || std::filesystem::exists(folder_ / other.file, e)))
                found = other.name;
        std::string why = found ? std::string(found) + " is here too and changes looks as well. Ace changes nothing until it is gone. Take it out of the game's folder and restart." : "";
        if (why != blocked_)
            say(found ? std::string(found) + " is here too: Ace changes nothing" : "no other plugin that changes clothes is here any more");
        blocked_ = std::move(why);
    }
    std::string not_yet() const
    {
        if (!blocked_.empty())
            return blocked_;
        if (!finished_)
            return "One moment. Ace is still reading its lists.";
        const Lists* lists = lists_if_loaded();
        return lists && !lists->table_problem.empty() ? lists->table_problem : "Ace could not start. ace.log says why. Nothing can be changed.";
    }
    share::Lists share_lists() const { return {lists_->table, lists_->index_problem.empty() ? &lists_->index : nullptr}; }
    std::optional<Meaning> piece(Who who, ItemId item) const
    {
        auto m = s_ ? lists_->meaning(item) : std::nullopt;
        return m && !m->person && m->who == who ? m : std::nullopt;
    }
    actions::Pick hash_pick(Who who, const HashPick& p) const { return s_->pick_hash(to_swap(who), to_hash(p.part), p.hash, p.slot, p.version, p.anyway); }

    swap::KitList carried(swap::Who who) const // the hat, glasses and headphones that are on, and in no outfit
    {
        swap::KitList on;
        if (const actions::Wearing& is = s_->wearing(who); is.known)
            for (const actions::Piece& p : is.pieces)
                if (p.again && p.shows)
                    on.push_back(p.kit);
        return on;
    }
    template <class Plan> static actions::Planned planned(Plan plan)
    {
        actions::Planned out;
        out.ok = plan.can == share::Can::Yes;
        out.problem = std::string(plan.problem);
        out.after = std::move(plan.change.after);
        out.load = std::move(plan.change.load);
        out.carry = std::move(plan.change.carry);
        out.will_not_stay = std::move(plan.change.will_not_stay);
        out.lines = std::move(plan.lines);
        return out;
    }
    actions::Planner outfit_planner(codes::Outfit outfit, bool unknown_too) const
    {
        return [lists = share_lists(), outfit = std::move(outfit), unknown_too](const swap::State& now, hash::Earlier kept) {
            auto plan = share::plan_outfit(lists, now, outfit, {.unknown_too = unknown_too, .kept = kept});
            auto kept_now = std::move(plan.kept);
            auto out = planned(std::move(plan));
            out.kept = std::move(kept_now);
            return out;
        };
    }
    void warn_of_patterns(const swap::State& now, Reply& r) const
    {
        if (!work_ || !now.find(now.active))
            return;
        swap::State on;
        on.records.push_back(*now.find(now.active));
        if (work_->with_originals(on))
            r.lines.push_back("Your own patterns may come off. If Undo can't bring one back, My patterns can.");
    }
    // What is in NPC codes, a line for each piece. The head, eyes and teeth are one line, and the skin of the body is one
    Reply npc_codes(Who who, const std::vector<share::NpcCode>& codes)
    {
        swap::State now;
        if (!s_->notices().playing || !s_->read(to_swap(who), now))
            return no("This is an NPC code. Load a save to use it.");
        Reply r{How::done, codes.size() == 1 ? "This is an NPC code." : std::to_string(codes.size()) + " NPC codes.", {}};
        int good = 0, clothes = 0;
        for (const share::NpcCode& code : codes) {
            const actions::CodeLook look = s_->read_look(to_swap(who), code.pieces);
            CodeNpc to;
            to.name = look.person ? std::string(look.person->name) : code.number.empty() ? "NPC code" : "NPC code " + code.number;
            to.problem = look.problem;
            to.free = look.free;
            int face = -1, skin = -1;
            for (const actions::CodePiece& p : look.pieces) {
                int* const together = p.core ? &face : p.skin && p.why.empty() ? &skin : nullptr;
                Saves saves = Saves::untested;
                if (const auto row = lists_->index.find(p.kit); row >= 0)
                    saves = promise(*lists_, lists_->index.at(static_cast<std::uint32_t>(row))).saves;
                if (together && *together >= 0) {
                    CodePart& with = to.parts[static_cast<std::size_t>(*together)];
                    with.pieces.push_back(p.kit);
                    with.places += p.place;
                    if (saves > with.saves)
                        with.saves = saves;
                    continue;
                }
                if (together)
                    *together = static_cast<int>(to.parts.size());
                std::string name = p.core ? "Head, eyes and teeth" : p.skin ? "Skin of the body" : p.name;
                if (const auto at = name.find(" (worn by "); at != std::string::npos) // whose it is says nothing here, and the line is short
                    name.erase(at);
                to.parts.push_back({static_cast<int>(p.part), std::move(name), {p.kit}, saves, p.place, p.why});
                clothes += p.part == actions::CodePiece::Part::Clothes && p.why.empty();
            }
            std::stable_sort(to.parts.begin(), to.parts.end(), [](const CodePart& a, const CodePart& b) { return a.group < b.group; });
            good += to.problem.empty();
            if (code.unreadable)
                r.lines.push_back(to.name + ": " + (code.unreadable == 1 ? "1 piece is" : std::to_string(code.unreadable) + " pieces are") + " damaged in the code and left out.");
            r.npcs.push_back(std::move(to));
        }
        say("NPC codes: " + std::to_string(codes.size()) + ", usable " + std::to_string(good));
        if (!good)
            return no(r.npcs[0].problem);
        if (clothes)
            warn_of_patterns(now, r);
        return r;
    }
    template <class Plan> static Reply preview(const Plan& plan)
    {
        if (plan.can != share::Can::Yes)
            return {How::failed, std::string(plan.problem), {}, plan.lines};
        return {How::done, plan.preview, {}, plan.lines};
    }
    Reply convert(const actions::Reply& r) const
    {
        static constexpr How how[] = {How::done, How::failed, How::working, How::asking};
        Reply out{how[static_cast<int>(r.how)], r.text, {}, r.lines};
        if (!slider_.empty() && r.how == actions::How::Done && r.text.starts_with("On. "))
            out.text = slider_ + " is set." + r.text.substr(3);
        return out;
    }
    // With the maker these three go through its steps: a made piece needs its storage place, and the Session alone would not give it back
    Reply put_on_these(swap::Who who, const actions::Pick& pick) { return work_ ? steps(work_->put_on(who, {pick})) : start(s_->put_on(who, pick)); }
    Reply take_off_this(swap::Who who, std::uint32_t kit) { return work_ ? steps(work_->take_off(who, kit)) : start(s_->take_off(who, kit)); }
    Reply steps(const actions::Reply& r)
    {
        Reply out = start(r, false);
        stepping_ = r.how == actions::How::Working;
        return out;
    }
    Reply start(const actions::Reply& r, bool tidy = true) // nothing else says why a button did nothing. tidy: afterwards a made piece may have a place for nothing
    {
        stepping_ = false;
        if (tidy && work_ && r.how == actions::How::Working)
            if (const auto who = s_->notices().playing)
                work_->others_changed(*who);
        slider_.clear();
        if (r.how == actions::How::Failed)
            say("refused: " + r.text);
        return convert(r);
    }

    void notices(const actions::Status& now, Status& out) const
    {
        out.playing = now.playing ? std::optional(from_swap(*now.playing)) : std::nullopt;
        out.why_not = now.why_not;
        out.blocked = !blocked_.empty();
        out.can_undo = now.can_undo;
        out.undo_what = now.undo_what;
        out.dont_save = now.dont_save.empty() ? own_dont_save() : now.dont_save;
        out.only_undo = now.only_undo;
        out.wait = now.wait;
        out.unsaved = now.unsaved;
        out.news = now.news;
        out.news_text = now.news_text;
    }
    void fill(Who who, const actions::Look& from, Look& to)
    {
        to.known = from.known;
        if (!from.known)
            return;
        const swap::Who w = to_swap(who);
        to.free_places = from.free_places;
        to.note = from.note;
        to.offer = from.offer;
        to.own_face = from.own_face;
        to.own_open = from.own_open;
        to.sunburn = from.sunburn;
        if (from.person) {
            to.person = item_id(*from.person);
            to.person_name = from.person->name;
            to.face_only = from.face_only;
        }
        for (std::size_t i = 0; i < kPlaces; ++i)
            if (const std::uint32_t kit = from.places[i]) {
                to.places[i] = true;
                if (!i || i == 1 || i == 22) // the hat, glasses and headphones, kept there by the game itself
                    continue;
                to.stored.push_back(item_id(who, kit));
                to.stored_hashes.push_back(kit);
            }
        for (const actions::On& on : from.on) {
            const ItemId id = item_id(who, on.entry.kit);
            if (!on.custom && lists_->meaning(id)) {
                to.worn.push_back({id, on.version});
                continue;
            }
            HashOn h{{on.entry.kit, from_hash(on.entry.part), on.entry.slot, on.version, on.entry.anyway}, s_->name(w, on.entry.kit)};
            if (const auto version = lists_->table.version_name(on.entry.kit, on.version); on.version != swap::kBaseState && !version.empty())
                h.name += ", " + std::string(version);
            to.hashes.push_back(std::move(h));
        }
        if (const swap::State* now = s_->seen(w))
            if (const share::Sliders is = share::read_sliders(*now); is.known)
                for (std::size_t i = 0; i < kSliders; ++i)
                    if (const auto at = codes::find_body_slider(kSliderInfo[i].id))
                        to.sliders[i] = is.step[*at];
        to.wearing = wearing(who, to);
    }
    // Everything the character has on, as cards. Made anew only when something is different
    std::shared_ptr<const Wearing> wearing(Who who, const Look& look)
    {
        const swap::Who w = to_swap(who);
        const actions::Wearing& from = s_->wearing(w);
        if (!from.known)
            return nullptr;
        Made& made = wearing_[static_cast<std::size_t>(who)];
        if (made.list && made.change == from.change && made.sliders == look.sliders)
            return made.list;
        auto out = std::make_shared<Wearing>();
        out->screen = from.screen;
        const std::string name = who == Who::lucia ? "Lucia" : "Jason";
        for (const actions::Piece& p : from.pieces) {
            if (const int slider = slider_of(p.kit.id); slider >= 0 && look.sliders[static_cast<std::size_t>(slider)] >= 0)
                continue; // as a slider, below
            const std::int64_t row = p.known && lists_->index_problem.empty() ? lists_->index.find(p.kit.id) : -1;
            const items::Item known = row < 0 ? items::Item{} : lists_->index.at(static_cast<std::uint32_t>(row));
            WornPiece to;
            to.hash = p.kit.id;
            to.group = static_cast<WearGroup>(p.area);
            to.by_ace = p.by == actions::Piece::By::Ace;
            to.shows = p.shows;
            to.version = p.kit.state;
            to.off = p.off;
            to.why = p.why;
            to.item.id = p.kit.id | 1ull << 40;
            const std::vector<std::uint32_t> all = versions_of(*lists_, p.kit.id);
            const auto at = std::find(all.begin(), all.end(), p.kit.state);
            const std::string_view version = lists_->table.version_name(p.kit.id, p.kit.state);
            if (!lists_->table.is_child(p.kit.id)) { // Ace never puts that on, so its hash is no use to anybody
                to.item.hash = p.kit.id;
                to.item.by_hash = by_hash(*lists_, who, p.kit.id);
                if (p.kit.state && p.kit.state != (all.empty() ? swap::kBaseState : all[0])) // the bare hash starts with the first
                    to.item.version = at == all.end() ? "an unknown version" : "version " + std::to_string(at - all.begin() + 1) + " of " + std::to_string(all.size()) + (version.empty() ? "" : ": " + std::string(version));
            }
            to.item.name = s_->name(w, p.kit.id);
            if (!to.item.name.empty() && to.item.name[0] >= 'a' && to.item.name[0] <= 'z')
                to.item.name[0] -= 32;
            to.item.worn_by = take_wearer(to.item.name);
            to.item.shape = shape_of(known.kind_name);
            if (p.known && p.kit.state != swap::kBaseState) { // which version, when it isn't the normal one
                if (!version.empty())
                    to.item.name += ", " + std::string(version);
                else if (at != all.end() && all.size() > 1)
                    to.item.name += ", version " + std::to_string(at - all.begin() + 1);
            }
            const std::optional<NewLook> own_look = work_ ? work_->made(p.kit.id) : std::nullopt;
            if (own_look) {
                work_->name_made(p.kit.id, to.item);
                to.made_from = own_look->original;
            }
            std::string& note = to.item.note;
            // the list answers for a made piece with the one it was made from. What that one does in a save says nothing about this one
            const Promise promised = own_look ? Promise{work_->kept(*own_look) ? Saves::itself : Saves::untested} : known.id ? promise(known) : Promise{};
            switch (p.keeps) {
            case actions::Keeps::Yes:
                to.item.saves = p.by == actions::Piece::By::Own ? Saves::itself : promised.saves == Saves::itself || promised.saves == Saves::should ? promised.saves : Saves::untested;
                to.label = to.item.saves == Saves::itself ? "Saves" : to.item.saves == Saves::should ? "Should save" : "Untested";
                break;
            case actions::Keeps::Place:
                to.item.saves = promised.saves == Saves::untested ? Saves::untested : Saves::uses_place;
                to.label = to.item.saves == Saves::untested ? "Untested, has its place" : "Saves, has its place";
                if (!own_look && known.id && known.reason == "off_after_load") { // a real test beats the storage place
                    to.label = "Stored, was off once";
                    note = "It was off after a restart in our test. If that happens, put it on again. ";
                }
                break;
            case actions::Keeps::Broken:
                to.item.saves = Saves::cannot;
                to.label = "Stored, but not complete";
                note = "It may not show after the next start of the game. ";
                break;
            case actions::Keeps::No:
                to.item.saves = Saves::cannot;
                to.label = known.label == items::Label::cannot ? "Can't be saved" : "Has no storage place";
                note = "It may be gone after the next load. ";
                break;
            case actions::Keeps::NotKnown:
                to.item.saves = Saves::untested;
                to.label = "Untested";
                break;
            }
            if (p.again && p.keeps != actions::Keeps::Broken) { // `why` below says what to do
                to.item.saves = Saves::again;
                to.label = "Off after loading";
            }
            if (p.again)
                note += "After loading, put it on again in the items menu. ";
            to.gaps = p.gaps;
            if (!own_look && !promised.shirt.empty() && (!whole_ || p.gaps))
                note += promised.shirt + " ";
            if (!p.off)
                note += p.why + " ";
            note += to.by_ace ? "Put on with Ace." : p.by == actions::Piece::By::Own ? "It belongs to " + name + "." : p.by == actions::Piece::By::Person ? "It comes with this look." : p.again ? "" : "Not put on from Ace's lists."; // a hat: Ace doesn't remember who put it on
            if (!p.known)
                note += " Ace doesn't know what it is.";
            if (p.saved_outfit)
                note += " It is in a saved outfit too.";
            if (p.keeps == actions::Keeps::Yes && p.place < 0 && p.off && p.area != actions::Area::Body && p.area != actions::Area::Unknown) // or it looks as if taking it off should free one
                note += " It uses no storage place.";
            if (!p.shows)
                note += " It is in the outfit, but not on the screen just now.";
            while (note.ends_with(' '))
                note.pop_back();
            out->pieces.push_back(std::move(to));
        }
        const auto body = std::find_if(out->pieces.begin(), out->pieces.end(), [](const WornPiece& p) { return p.group > WearGroup::body; });
        std::vector<WornPiece> sliders;
        for (std::size_t i = 0; i < kSliders; ++i) {
            const SliderInfo& info = kSliderInfo[i];
            const int step = look.sliders[i];
            if (step < 0 || step >= info.steps || info.value[step] == 0)
                continue;
            char value[16];
            std::snprintf(value, sizeof value, ": %+.1f", static_cast<double>(info.value[step]));
            WornPiece to;
            to.slider = static_cast<int>(i);
            to.group = WearGroup::body;
            to.item = {.id = 1ull << 41 | i, .name = std::string(info.name) + value, .shape = "person", .saves = Saves::itself, .note = "A body slider. Its normal is 0."};
            to.label = "Saves";
            to.off = true;
            sliders.push_back(std::move(to));
        }
        out->pieces.insert(body, std::make_move_iterator(sliders.begin()), std::make_move_iterator(sliders.end()));
        for (const actions::Spare& x : from.spare) {
            const std::int64_t row = !lists_->table.is_child(x.kit.id) && lists_->index_problem.empty() ? lists_->index.find(x.kit.id) : -1;
            SparePiece spare{.wheel = x.wheel};
            WornPiece& to = spare.piece;
            to.hash = x.kit.id;
            to.shows = false;
            to.off = x.off;
            to.why = x.why;
            to.label = x.wheel ? "On the wheel" : "Stored, not on";
            to.item.id = x.kit.id | 1ull << 40;
            if (!lists_->table.is_child(x.kit.id)) {
                to.item.hash = x.kit.id;
                to.item.by_hash = by_hash(*lists_, who, x.kit.id);
            }
            to.item.name = s_->name(w, x.kit.id);
            if (!to.item.name.empty() && to.item.name[0] >= 'a' && to.item.name[0] <= 'z')
                to.item.name[0] -= 32;
            to.item.worn_by = take_wearer(to.item.name);
            to.item.shape = shape_of(row < 0 ? std::string_view{} : lists_->index.at(static_cast<std::uint32_t>(row)).kind_name);
            to.item.saves = Saves::uses_place;
            to.item.note = x.wheel ? "Not on now. The game keeps it for " + name + "'s items menu, and it uses 1 storage place." : "Not on now, and in none of " + name + "'s outfits. It uses 1 storage place.";
            if (!x.off)
                to.item.note += " " + x.why;
            out->spare.push_back(std::move(spare));
        }
        made = {from.change, look.sliders, std::move(out)};
        return made.list;
    }

    std::filesystem::path folder_;
    ActionOptions options_;
    live::ViseNatives* natives_; // never deleted: the Session may outlive this object
    const Lists* lists_ = nullptr;
    std::thread maker_;
    std::unique_ptr<preview::Preview> film_; // script tick only
    preview::Shot film_shot_;
    ItemId film_item_ = 0;
    bool film_face_ = false;
    // Hairstyles, hair colors and brows stand mixed on one page and are looked at together, and so are both kinds of tattoos: one kind each
    static std::string looked_at_as(std::string_view kind)
    {
        for (const std::string_view hair : {"Hairstyles", "Hair colors", "Beards", "Beard and brow colors", "Eyebrows"})
            if (kind == hair)
                return "Hair";
        return std::string(kind.ends_with(" tattoos") ? std::string_view("Tattoos") : kind);
    }
    std::string film_kind_;          // "Shoes"; empty: a person, or no piece at all
    std::pair<int, std::string> film_at_{-1, {}};
    std::uint32_t film_about_ = 0;
    bool film_on_ = false, film_settled_ = false;
    std::atomic<Session*> made_{nullptr};
    AddStep* const add_step_ = new AddStep;       // as the Session: never deleted, because nothing may be let go of without a script tick
    maker::WholeCopies* whole_ = nullptr;         // written before made_, so whoever has the Session sees it. null: complete_clothes is off
    std::atomic<PatternWork*> work_made_{nullptr};
    PatternWork* work_ = nullptr;                 // script tick
    LateDesk desk_;
    bool stepping_ = false;                       // the running action belongs to work_
    std::atomic<bool> finished_{false};
    Session* s_ = nullptr;
    std::string blocked_, slider_;
    struct Made { unsigned change = 0; std::array<std::int8_t, kSliders> sliders{}; std::shared_ptr<const Wearing> list; };
    std::array<Made, 2> wearing_;
    double ms_ = 0, next_look_ = 0, slowest_ = 2;
    bool told_ready_ = false;
};
LiveActions* newest = nullptr;
} // namespace

#ifdef ACE_TEST
// The pretend game has no program file to search: the test hands over what ViseNatives would have found in the real one.
extern "C" {
__declspec(dllexport) void ace_test_clock(long long ms) { test_ms = ms; }
__declspec(dllexport) void ace_test_outfits(void* fn) { newest->natives_when_ready()->use_outfit_list(reinterpret_cast<live::ViseNatives::OutfitList>(fn)); }
__declspec(dllexport) void ace_test_add_step(void* engine) { newest->use_add_step(static_cast<maker::Engine*>(engine)); }
__declspec(dllexport) void ace_test_memory(void* table, void* count, void* lookup)
{
    const auto at = [](void* p) { return static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(p)); };
    newest->natives_when_ready()->use_memory({at(table), at(count)}, reinterpret_cast<live::ViseNatives::Lookup>(lookup));
}
}
#endif

const bool kDemo = false;
std::unique_ptr<Actions> connect_actions(const vise_host_api_v1* host, const std::filesystem::path& folder, const ActionOptions& options)
{
    auto made = std::make_unique<LiveActions>(host, folder, options);
    newest = made.get();
    return made;
}
} // namespace ace

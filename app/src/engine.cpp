#include "engine.hpp"

#include <windows.h>

#include <algorithm>
#include <exception>

namespace ace {
namespace { constexpr std::uint64_t kToast = 8000; }

int free_of(const Look& look) { return look.free_places >= 0 ? look.free_places : static_cast<int>(std::count(look.places.begin(), look.places.end(), false)); }

Feature feature_of(const Request& r)
{
    using Op = Request::Op;
    switch (r.op) {
    case Op::pattern:
    case Op::skin_tone:
    case Op::eye_colour:
    case Op::put_on:
    case Op::take_off: return Feature::put_on;
    case Op::swap:
    case Op::own_look:
    case Op::piercings_out:
    case Op::match_body:
    case Op::redraw: return Feature::swap;
    case Op::slider: return Feature::sliders;
    case Op::undo: return Feature::undo;
    case Op::check_code:
    case Op::import_code: return Feature::import_code;
    case Op::export_code: return r.code == CodeKind::outfit ? Feature::export_outfit : r.code == CodeKind::car ? Feature::export_car : Feature::export_body;
    case Op::put_on_hash:
    case Op::take_off_hash: return Feature::hashes;
    case Op::take_off_any:
    case Op::give_back:
    case Op::clothes_off:
    case Op::spare_off: return Feature::wearing;
    }
    return Feature::undo;
}
const char* not_connected_text(Feature feature)
{
    switch (feature) {
    case Feature::put_on: return "Putting things on isn't connected yet. Nothing was changed.";
    case Feature::swap: return "Changing into other people isn't connected yet. Nothing was changed.";
    case Feature::sliders: return "The body sliders aren't connected yet. Nothing was changed.";
    case Feature::undo: return "Undo isn't connected yet. Nothing was changed.";
    case Feature::import_code: return "Reading codes isn't connected yet. Nothing was changed.";
    case Feature::export_outfit: return "Outfit codes aren't connected yet. Nothing was copied.";
    case Feature::export_car: return "Car codes aren't connected yet. Nothing was copied.";
    case Feature::export_body: return "Body codes aren't connected yet. Nothing was copied.";
    case Feature::places: return "Storage places aren't connected yet.";
    case Feature::wearing: return "Taking things off isn't connected yet. Nothing was changed.";
    case Feature::hashes: return "Putting custom hashes on isn't connected yet. Nothing was changed.";
    }
    return "";
}

void Engine::start(vise::Host host, std::unique_ptr<Actions> actions)
{
    natives_.bind(host);
    actions_ = std::move(actions);
    patterns_ = actions_->patterns();
    for (std::size_t i = 0; i < kFeatures; ++i)
        connected_[i] = actions_->connected(static_cast<Feature>(i));
    auto first = std::make_shared<View>();
    first->connected = connected_;
    view_ = std::move(first);
}
std::shared_ptr<const View> Engine::view() const
{
    std::lock_guard lock(mutex_);
    return view_;
}
void Engine::post(Request request)
{
    std::lock_guard lock(mutex_);
    if (request.op == Request::Op::slider) // dragging sends many: only the newest step of a slider matters
        std::erase_if(queue_, [&](const Request& r) { return r.op == request.op && r.slider == request.slider && r.who == request.who; });
    if (queue_.size() < 64 || request.op != Request::Op::slider) // the menu waits for an answer to everything else
        queue_.push_back(std::move(request));
}
void Engine::answer(bool go_on)
{
    std::lock_guard lock(mutex_);
    answer_ = go_on;
}
void Engine::publish(std::shared_ptr<View> next)
{
    const Status& s = next->status;
    warned_ = !s.dont_save.empty() || !s.wait.empty();
    // Don't save and wait stay until they are over; a toast has its time
    notice_until_ = !s.dont_save.empty() || !s.wait.empty() || next->stay ? ~std::uint64_t{0} : next->toast.empty() ? 0 : next->toast_until;
    std::lock_guard lock(mutex_);
    view_ = std::move(next);
}
void Engine::ask_places(const PlacesQuestion& question)
{
    std::lock_guard lock(mutex_);
    question_ = question;
}

void Engine::watch(const FilmWish& wish) // the newest one counts, but what the mouse has done adds up until the next tick
{
    std::lock_guard lock(mutex_);
    const FilmWish before = std::exchange(wish_, wish);
    wish_.turn += before.turn;
    wish_.tilt += before.tilt;
    wish_.zoom += before.zoom;
}
Film Engine::film() const
{
    std::lock_guard lock(mutex_);
    return film_;
}

void Engine::hold_input()
{
    if (!natives_.ready())
        return;
    // Lasts one frame, so it is repeated every tick. The list is vise-menu's (trainer.cpp:1705), and what other menus block besides: the game's
    // scripts, the phone's too, read the arrow keys under names of their own (INPUT_SCRIPT_...). A name the game doesn't know does nothing.
    static constexpr auto controls = [] {
        constexpr std::string_view names[] = {
            "INPUT_GAME_MENU_UP", "INPUT_GAME_MENU_DOWN", "INPUT_GAME_MENU_LEFT", "INPUT_GAME_MENU_RIGHT", "INPUT_GAME_MENU_ACCEPT", "INPUT_GAME_MENU_CANCEL",
            "INPUT_GAME_MENU_OPTION", "INPUT_GAME_MENU_TAB_LEFT", "INPUT_GAME_MENU_TAB_RIGHT", "INPUT_FRONTEND_UP", "INPUT_FRONTEND_DOWN", "INPUT_FRONTEND_LEFT",
            "INPUT_FRONTEND_RIGHT", "INPUT_FRONTEND_ACCEPT", "INPUT_FRONTEND_CANCEL", "INPUT_FRONTEND_X", "INPUT_FRONTEND_Y", "INPUT_PHONE", "INPUT_CELLPHONE_CANCEL",
            "INPUT_HUD_SPECIAL", "INPUT_SPECIAL_ABILITY", "INPUT_JUMP", "INPUT_SPRINT", "INPUT_ENTER", "INPUT_VEH_EXIT", "INPUT_ATTACK", "INPUT_AIM",
            "INPUT_MELEE_ATTACK_LIGHT", "INPUT_MELEE_ATTACK_HEAVY", "INPUT_RELOAD", "INPUT_OPEN_WHEEL_MENU", "INPUT_CONTEXT", "INPUT_CONTEXT_Y", "INPUT_COVER",
            "INPUT_VEH_ATTACK", "INPUT_VEH_AIM", "INPUT_VEH_HORN", "INPUT_VEH_HANDBRAKE", "INPUT_MOVE_LR", "INPUT_MOVE_UD", "INPUT_MOVE_UP_ONLY", "INPUT_MOVE_DOWN_ONLY",
            "INPUT_MOVE_LEFT_ONLY", "INPUT_MOVE_RIGHT_ONLY", "INPUT_DUCK", "INPUT_DIVE", "INPUT_LOOK_LR", "INPUT_LOOK_UD", "INPUT_LOOK_BEHIND", "INPUT_NEXT_CAMERA",
            "INPUT_VEH_MOVE_LR", "INPUT_VEH_MOVE_UD", "INPUT_VEH_MOVE_LEFT_ONLY", "INPUT_VEH_MOVE_RIGHT_ONLY", "INPUT_VEH_ACCELERATE", "INPUT_VEH_BRAKE",
            "INPUT_VEH_ATTACK2", "INPUT_VEH_PASSENGER_ATTACK", "INPUT_VEH_PASSENGER_AIM", "INPUT_VEH_HEADLIGHT", "INPUT_VEH_NEXT_RADIO", "INPUT_VEH_PREV_RADIO",
            "INPUT_SELECT_WEAPON", "INPUT_WEAPON_WHEEL_UD", "INPUT_WEAPON_WHEEL_LR", "INPUT_WEAPON_WHEEL_NEXT", "INPUT_WEAPON_WHEEL_PREV", "INPUT_SELECT_NEXT_WEAPON",
            "INPUT_SELECT_PREV_WEAPON", "INPUT_DRAW_WEAPON", "INPUT_ATTACK2", "INPUT_MELEE_ATTACK", "INPUT_MELEE_BLOCK", "INPUT_MELEE_ATTACK_ALTERNATE",
            "INPUT_CHARACTER_WHEEL", "INPUT_VEH_SELECT_NEXT_WEAPON", "INPUT_VEH_SELECT_PREV_WEAPON", "INPUT_CONTEXT_SECONDARY", "INPUT_FRONTEND_PAUSE",
            "INPUT_FRONTEND_PAUSE_ALTERNATE",
            "INPUT_SCRIPT_PAD_UP", "INPUT_SCRIPT_PAD_DOWN", "INPUT_SCRIPT_PAD_LEFT", "INPUT_SCRIPT_PAD_RIGHT", "INPUT_SCRIPT_RUP", "INPUT_SCRIPT_RDOWN",
            "INPUT_SCRIPT_RLEFT", "INPUT_SCRIPT_RRIGHT", "INPUT_SCRIPT_LB", "INPUT_SCRIPT_RB", "INPUT_SCRIPT_LT", "INPUT_SCRIPT_RT", "INPUT_SCRIPT_LS",
            "INPUT_SCRIPT_RS", "INPUT_SCRIPT_SELECT", "INPUT_MAP", "INPUT_CONTEXT_A", "INPUT_CONTEXT_B", "INPUT_CONTEXT_X", "INPUT_SWITCH_CHARACTER",
            "INPUT_SWITCH_CHARACTER_ALT", "INPUT_SHOW_SWITCH_CHARACTER", "INPUT_NEXT_WEAPON", "INPUT_PREV_WEAPON", "INPUT_TOGGLE_HOLSTER",
            "INPUT_VEH_TOGGLE_HOLSTER", "INPUT_THROW", "INPUT_THROW_GRENADE", "INPUT_DETONATE", "INPUT_QUICK_EQUIP_ITEM", "INPUT_MELEE_GRAPPLE",
            "INPUT_MELEE_GRAPPLE_ATTACK", "INPUT_MELEE_COUNTER", "INPUT_SELECT_WEAPON_UNARMED", "INPUT_SELECT_WEAPON_MELEE", "INPUT_SELECT_WEAPON_HANDGUN",
            "INPUT_SELECT_WEAPON_SHOTGUN", "INPUT_SELECT_WEAPON_SMG", "INPUT_SELECT_WEAPON_AUTO_RIFLE", "INPUT_SELECT_WEAPON_SNIPER",
            "INPUT_SELECT_WEAPON_HEAVY", "INPUT_SELECT_WEAPON_SPECIAL", "INPUT_SELECT_QUICKSELECT_SIDEARMS_LEFT", "INPUT_SELECT_QUICKSELECT_SIDEARMS_RIGHT",
            "INPUT_SELECT_QUICKSELECT_DUALWIELD", "INPUT_SELECT_QUICKSELECT_UNARMED", "INPUT_SELECT_QUICKSELECT_MELEE_NO_UNARMED",
            "INPUT_SELECT_QUICKSELECT_PRIMARY_LONGARM", "INPUT_SELECT_QUICKSELECT_SECONDARY_LONGARM", "INPUT_SELECT_QUICKSELECT_THROWN"};
        std::array<std::uint32_t, std::size(names)> out{};
        for (std::size_t i = 0; i < out.size(); ++i)
            out[i] = vise::game::joaat32(names[i]);
        return out;
    }();
    for (const std::int32_t group : {0, 2})
        for (const std::uint32_t control : controls)
            natives_.invoke_void(vise::natives::PAD::DISABLE_CONTROL_ACTION, group, control, true);
    // Keys that VODKA polls. The block runs out by itself after the tick, so nothing has to be undone.
    if (!block_polled_keys_)
        if (const HMODULE hook = GetModuleHandleW(L"ViceHook.dll"))
            block_polled_keys_ = reinterpret_cast<Block>(reinterpret_cast<void*>(GetProcAddress(hook, "blockGameInput")));
    if (block_polled_keys_)
        block_polled_keys_(1); // VH_BLOCK_KEYBOARD
}

Reply Engine::run(const Request& r)
{
    using Op = Request::Op;
    switch (r.op) {
    case Op::put_on: return actions_->put_on(r.who, r.item, r.version);
    case Op::take_off: return actions_->take_off(r.who, r.item);
    case Op::swap: return actions_->swap(r.who, r.item, r.choice);
    case Op::own_look: return actions_->own_look(r.who);
    case Op::piercings_out: return actions_->piercings_out(r.who);
    case Op::redraw: return actions_->redraw(r.who);
    case Op::match_body: return actions_->match_body(r.who);
    case Op::slider: return actions_->set_slider(r.who, r.slider, r.step);
    case Op::undo: return actions_->undo();
    case Op::check_code: return actions_->check_code(r.who, r.text);
    case Op::import_code: return actions_->import_code(r.who, r.text, r.ticked, r.npc);
    case Op::export_code: return actions_->export_code(r.who, r.code);
    case Op::put_on_hash: return actions_->put_on_hash(r.who, r.hash);
    case Op::take_off_hash: return actions_->take_off_hash(r.who, r.hash.hash);
    case Op::take_off_any: return actions_->take_off_any(r.who, r.hash.hash);
    case Op::clothes_off: return actions_->clothes_off(r.who);
    case Op::spare_off: return actions_->spare_off(r.who);
    case Op::give_back: return actions_->give_back(r.who, r.ticked);
    case Op::pattern: return actions_->pattern(r.who, *r.order);
    case Op::skin_tone: return actions_->skin_tone(r.who, r.hash.hash);
    case Op::eye_colour: return actions_->eye_colour(r.who, r.picture);
    }
    return {};
}
void Engine::finish(Reply reply, View& next)
{
    running_ = false;
    since_read_ = 1; // read the character again right away
    if (reply.how == Reply::How::not_connected)
        reply.text = not_connected_text(feature_of(current_));
    if (!was_open_ && !reply.text.empty()) { // the menu can't show it any more
        next.toast = reply.text;
        next.toast_until = GetTickCount64() + kToast;
    }
    ++next.answers;
    next.news_at = 0;
    next.reply = std::move(reply);
    next.asked = current_;
}

void Engine::tick(double seconds, bool open, bool block)
{
    last_tick_ = GetTickCount64();
    if (block)
        hold_input();
    // Whatever goes wrong inside an action must end as a message, not as a crash or a hanging "busy".
    const auto guarded = [](auto&& call) -> Reply {
        try {
            return call();
        } catch (const std::exception&) {
            return {Reply::How::failed, "Something went wrong inside Ace. Check your character before you save.", {}};
        }
    };
    guarded([&] { actions_->tick(seconds, open); return Reply{}; });
    { // before the way out for the closed menu: closing it is what gives the camera back
        FilmWish wish;
        {
            std::lock_guard lock(mutex_);
            wish = wish_;
            wish_.turn = wish_.tilt = wish_.zoom = 0;
        }
        wish.working = running_;
        Film film;
        guarded([&] { film = actions_->film(wish, open && block); return Reply{}; });
        film.at = last_tick_;
        std::lock_guard lock(mutex_);
        film_ = film;
    }
    if (!open && !running_ && !was_open_) { // closed: only what the player has to know before saving
        if ((since_read_ += seconds) < .25)
            return;
        since_read_ = 0;
        const std::shared_ptr<const View> shown = view();
        auto next = std::make_shared<View>();
        next->status = shown->status;
        guarded([&] { actions_->read_closed(next->status); return Reply{}; });
        const Status &a = next->status, &b = shown->status;
        const bool news = a.news != news_, old = !shown->toast.empty() && GetTickCount64() >= shown->toast_until;
        if (!news && !old && a.dont_save == b.dont_save && a.wait == b.wait)
            return;
        Status now = std::move(next->status);
        *next = *shown;
        next->status = std::move(now);
        if (old)
            next->toast.clear();
        if (news) {
            news_ = next->status.news;
            next->toast = next->status.news_text;
            next->toast_until = GetTickCount64() + kToast;
            next->news_at = next->toast.empty() ? 0 : GetTickCount64();
        }
        return publish(std::move(next));
    }
    if (open && !was_open_)
        since_read_ = 1;
    was_open_ = open;

    PlacesQuestion question;
    std::optional<bool> answer;
    bool start = false;
    {
        std::lock_guard lock(mutex_);
        if (!open)
            queue_.clear(); // the player closed the menu: start nothing new, but let a running action end
        if (!running_ && !queue_.empty()) {
            current_ = std::move(queue_.front());
            queue_.pop_front();
            start = true;
        }
        question = question_;
        answer = std::exchange(answer_, std::nullopt);
    }
    const std::shared_ptr<const View> shown = view();
    auto next = std::make_shared<View>(*shown);
    bool changed = false;
    const bool worked = start || running_;
    if (worked) {
        Reply reply;
        // Undo may be the way out of a broken look, and copying or reading a code changes nothing
        const bool harmless = current_.op == Request::Op::check_code || current_.op == Request::Op::export_code || (current_.op == Request::Op::undo && next->status.can_undo);
        if (start && !connected_[static_cast<std::size_t>(feature_of(current_))])
            reply.how = Reply::How::not_connected;
        else if (start && !harmless && !next->status.why_not.empty())
            reply = {Reply::How::failed, next->status.why_not, {}};
        else if (start && !next->status.ready && (!harmless || current_.op == Request::Op::export_code))
            reply = {Reply::How::failed, "Load a save first and play as Jason or Lucia.", {}};
        else {
            changing_ = current_.op != Request::Op::check_code && current_.op != Request::Op::export_code;
            if (start && changing_) {
                changing_since_ = last_tick_;
                next->toast.clear(); // how the last one ended is old now
            }
            reply = guarded([&] {
                if (!start) {
                    if (answer && next->reply.how == Reply::How::asking)
                        actions_->answer(*answer);
                    return actions_->go_on(seconds);
                }

                return run(current_);
            });
        }
        running_ = reply.how == Reply::How::working || reply.how == Reply::How::asking;
        changing_ = changing_ && running_;
        if (!running_)
            finish(std::move(reply), *next);
        else if (reply.text != next->reply.text || reply.how != next->reply.how) {
            next->reply = std::move(reply);
            next->asked = current_;
            ++next->answers;
        }
        changed = true;
    }
    // Not in the tick in which an action worked: the last step of one writes and checks, and reading everything again comes on top
    if ((since_read_ += seconds) >= .25 && !running_ && !worked) {
        since_read_ = 0;
        Status now;
        guarded([&] { actions_->read(now); return Reply{}; });
        if (now.news != news_ && !open) {
            next->toast = now.news_text;
            next->toast_until = GetTickCount64() + kToast;
        }
        if (now.news != news_)
            next->news_at = now.news_text.empty() ? 0 : GetTickCount64();
        news_ = now.news;
        next->status = std::move(now);
        next->read = changed = true;
        next->places = -1;
        next->question = {};
    }
    if (!(question == next->question) && !running_) {
        next->question = question;
        next->places = -1;
        next->can_go.clear();
        if (next->status.ready)
            guarded([&] {
                if (question.item || question.hash.hash)
                    next->places = question.item ? actions_->places_needed(question.who, question.item, question.choice) : actions_->places_needed(question.who, question.hash);
                for (const ItemId card : question.cards)
                    if (CanGo can = actions_->can_go(question.who, card); can.item)
                        next->can_go.push_back(std::move(can));
                return Reply{};
            });
        changed = true;
    }
    {
        std::lock_guard lock(mutex_);
        const bool busy = running_ || !queue_.empty();
        if (busy != next->busy)
            changed = true;
        next->busy = busy;
    }
    // The player should not switch characters now. Not while Ace waits for an answer; a slider that is dragged would make it flicker
    const bool stay = changing_ && next->reply.how != Reply::How::asking && (current_.op != Request::Op::slider || last_tick_ - changing_since_ >= 400);
    if (stay != next->stay)
        changed = true;
    next->stay = stay;
    if (changed)
        publish(std::move(next));
}

} // namespace ace

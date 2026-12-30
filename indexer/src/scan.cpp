#include "scan.hpp"
#include <cstdio>
#include <cstring>
#include <utility>

namespace ace::index {
namespace {
std::string count(uint64_t v) // 31,204
{
    std::string s = std::to_string(v);
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<std::size_t>(i), 1, ',');
    return s;
}
std::string duration(int64_t ms)
{
    const int64_t minutes = (ms + 30'000) / 60'000;
    return minutes < 1 ? "less than a minute" : minutes == 1 ? "about a minute" : "about " + std::to_string(minutes) + " minutes";
}
constexpr const char* kRestart = " Close the game, start it again and choose 2. It goes on where it stopped.";
} // namespace

Scan::Scan(Game& game, Store& store, Data data, Limits limits, Log log, std::string broken)
    : g_(game), r_(game), store_(store), data_(data), limits_(limits), log_(std::move(log)), broken_(std::move(broken))
{
    for (const uint64_t k : store_.pieces) main_ += k >> 32 == 0, new_ += k >> 32 == 0 && !data_.is_known(static_cast<uint32_t>(k));
    if (broken_.empty() && store_.foreign()) broken_ = "The results in the folder ace-index are from another game version. Move that folder away first.";
    if (broken_.empty() && !store_.ok()) broken_ = "Ace can't write its results. Is the disk full?";
    if (!store_.lost.empty()) log_("the game closed while these were being read: " + std::to_string(store_.lost.size()));
    show();
}

View Scan::view() const { const std::lock_guard l(lock_); return view_; }
double Scan::spent() { return g_.now_us() - started_us_; }
int Scan::held_requests() const { return static_cast<int>(later_.size() + static_cast<std::size_t>(std::ranges::count_if(jobs_, [](auto& j) { return j.request.valid(); }))); }
void Scan::block(const std::string& why)
{
    if (blocked_ == why) return;
    blocked_ = why;
    shown_ = -1; // what runs is stopped in the next tick
}
bool Scan::save(Store::File f, const std::string& lines)
{
    if (store_.add(f, lines)) return true;
    broken_ = "Ace can't write its results. Is the disk full?";
    if (!stopping_) stop(broken_);
    return false;
}

// ---- what is going on ------------------------------------------------------------------------------------------------
// A question the game does not answer once keeps its last answer for a second. After that nobody knows
bool Scan::flag(std::size_t i, uint64_t hash)
{
    std::optional<bool> v;
    if (hash == n::kInVehicle) v = g_.ask<bool>(hash, ped_, false, false, false);
    else if (hash == n::kDead) v = g_.ask<bool>(hash, ped_, false);
    else v = g_.ask<bool>(hash);
    if (v) flags_[i] = {*v, now_};
    return flags_[i].at >= 0 && now_ - flags_[i].at <= limits_.silent_ms;
}

void Scan::look_around(int64_t passed)
{
    const auto set = [&](Pause p, const char* why) { if (p == Pause::Hard) calm_from_ = now_ + limits_.calm_ms; pause_ = p; why_ = why; };
    // The game keeps a request only by what is asked for, without a name on it, and throws all of them away when a save is loaded.
    // So Ace gives one back only as long as it can be sure that nothing was loaded since it asked
    ours_ = false;
    const bool gap = std::exchange(touch_lost_, false) || passed > limits_.gap_ms;
    const auto ped = g_.ask<Handle>(n::kPlayerPed);
    const auto who = g_.ask<uint32_t>(n::kPlayerCharacter, uint32_t{0});
    const bool other = ped && ped->valid() && ped_.valid() && *ped != ped_;
    flag(8, n::kSaving);
    const bool queued = g_.ask<bool>(n::kAutosaveQueued).value_or(false);
    if (!queued) queued_since_ = -1;
    else if (queued_since_ < 0) queued_since_ = now_;
    saving_ = flags_[8].value || (queued && now_ - queued_since_ < limits_.queued_ms); // one that never comes must not stop the scan for good
    if (ped && who) ped_ = *ped, who_ = {*who && ped->valid(), now_};
    if (!(flag(0, n::kLoadingScreen) & flag(1, n::kFadedOut) & flag(2, n::kFadingOut)) || who_.at < 0 || now_ - who_.at > limits_.silent_ms) return set(Pause::Hard, "The game doesn't answer.");
    if (!who_.value) return set(Pause::Hard, "Load a save first.");
    ours_ = !gap && !other && !flags_[0].value && !flags_[1].value;
    if (flags_[0].value || flags_[1].value || flags_[2].value || !ours_) return set(Pause::Hard, "The game is loading.");
    if (!(flag(3, n::kCutscene) & flag(4, n::kSwitching) & flag(5, n::kMission) & flag(6, n::kInVehicle) & flag(7, n::kDead) & flag(8, n::kSaving))) return set(Pause::Hard, "The game doesn't answer.");
    if (flags_[4].value) return set(Pause::Hard, "You are switching characters.");
    if (now_ < calm_from_) { pause_ = Pause::Hard; why_ = "The game has just loaded."; return; }
    if (saving_) return set(Pause::Save, "The game is saving.");
    if (flags_[3].value) return set(Pause::Soft, "A cutscene is on.");
    if (flags_[5].value) return set(Pause::Soft, "You are in a mission.");
    if (flags_[6].value) return set(Pause::Soft, "Get out of the vehicle.");
    if (flags_[7].value) return set(Pause::Soft, "Wait until you are back on your feet.");
    set(Pause::None, "");
}

// The game is about to load, or was loaded. What Ace asked for is given back before, never after: then it could be somebody else's
void Scan::let_go()
{
    if (!ours_) {
        const int n = held_requests();
        for (auto& j : jobs_) j.request = {};
        later_.clear();
        if (n) log_(std::to_string(n) + " requests are not given back: the game was loaded, or nobody can say. They may not be ours any more");
        forgotten_ += n;
    } else if (!saving_) {
        for (auto& j : jobs_) give_back(j);
        while (!later_.empty() && g_.tell(n::kReleaseRequest, later_.back())) later_.pop_back();
    }
    for (auto& j : jobs_) {
        if (j.stage == Stage::Ask || j.stage >= Stage::Write) continue;
        if (j.request.valid()) { if (j.stage >= Stage::Entry) j.stage = Stage::Entry; }
        else {
            j.stage = Stage::Ask; // from the start, when the game goes on
            j.way = 0;
            j.noted = false;
            j.since = j.asked_at = now_;
            j.tries = 0;
            if (store_.ok()) store_.add(Store::Progress, "drop " + hex(j.id) + " .\n");
        }
        j.rounds = 0;
    }
}

// ---- start and end ---------------------------------------------------------------------------------------------------
void Scan::start(Action a)
{
    if (a == Action::Stop) { if (phase_ != Phase::Idle) stop("Stopped. You can go on at any time."); return; }
    if (phase_ != Phase::Idle || !jobs_.empty() || !later_.empty() || !broken_.empty() || !blocked_.empty()) return;
    if (a == Action::Full && store_.quick != "good" && store_.quick != "odd") return;
    what_ = a;
    phase_ = Phase::Look;
    stopping_ = careful_ = false;
    step_ = again_ = bad_ticks_ = odd_ = bad_run_ = forgotten_ = 0;
    at_ = 0;
    full_since_ = silent_since_ = -1;
    run_ms_ = 0;
    total_ = finished_ = next_ = read_ = stayed_ = 0;
    if (a == Action::Quick) quick_.clear();
    save(Store::Progress, std::string("part ") + (a == Action::Quick ? "quick" : "full") + " .\n");
    log_(a == Action::Quick ? "---- quick test ----" : "---- scan everything ----");
}

void Scan::stop(const std::string& status) // no new work. What the game was asked for is given back first
{
    if (stopping_ || phase_ == Phase::Idle) return;
    stopping_ = true;
    end_status_ = status;
    end_mood_ = 0;
    log_("stopping: " + status);
    for (auto& j : jobs_) {
        if (j.stage == Stage::Gone) continue;
        if (store_.ok()) store_.add(Store::Progress, "drop " + hex(j.id) + " .\n");
        const bool asked = j.request.valid();
        give_back(j);
        j.stage = Stage::Gone;
        j.since = now_;
        j.over = !asked;
    }
}

void Scan::finish(const std::string& status, int mood)
{
    phase_ = Phase::Idle;
    looking_.clear();
    end_status_ = status;
    end_mood_ = mood;
    stopping_ = false;
    shown_ = -1;
    if (store_.ok()) store_.add(Store::Progress, "end .\n");
    if (pause_ != Pause::Hard) look_outfit_room();
    log_("room for outfits: at the start " + std::to_string(outfits_first_.count) + " of " + std::to_string(outfits_first_.capacity) + ", now " + std::to_string(outfits_last_.count) + " of " + std::to_string(outfits_last_.capacity) + ", most seen " + std::to_string(outfits_most_) +
         ". The game was changing a list while Ace looked: " + std::to_string(r_.busy()) + " times. Pieces that never came: " + std::to_string(store_.missing()));
    char t[200];
    std::snprintf(t, sizeof t, "own work: %.3f ms a tick on average over %llu ticks, longest %.1f ms", ticks_ ? sum_us_ / 1000 / static_cast<double>(ticks_) : 0, static_cast<unsigned long long>(ticks_), worst_us_ / 1000);
    log_("END " + status + " Wardrobes read " + std::to_string(read_) + ", stayed loaded " + std::to_string(stayed_) + ", pieces in our files " + std::to_string(store_.pieces.size()) + ", new " + std::to_string(new_) + ", " + t);
}

void Scan::shut()
{
    if (!broken_.empty() && !store_.ok()) return;
    if (held_requests()) log_("the plugin goes while " + std::to_string(held_requests()) + " wardrobes are still asked for. They stay loaded until the game is closed");
    if (phase_ != Phase::Idle) store_.add(Store::Progress, "end .\n");
}

void Scan::tick(int64_t now)
{
    const int64_t passed = last_tick_ < 0 ? 0 : now - last_tick_;
    now_ = last_tick_ = now;
    started_us_ = g_.now_us();
    const Action a = pending_.exchange(Action::None);
    if (idle() && later_.empty()) {
        if (a == Action::Quick || a == Action::Full) start(a);
        if (idle()) { ped_ = {}; touch_lost_ = false; return show(); } // nothing was asked for: whatever is loaded now does no harm
    }
    const Pause was = pause_;
    look_around(passed);
    work_us_ = g_.now_us();
    if (pause_ == Pause::Hard) let_go(); // before anything else can give something back
    if (a == Action::Stop) start(a);
    if (!blocked_.empty()) stop(blocked_);
    if (forgotten_ > limits_.forgotten) stop(std::string("The game was loaded too often during the scan.") + kRestart); // each one keeps a wardrobe loaded
    if (pause_ >= Pause::Save) { // the game is left alone, and time stands still
        for (auto& j : jobs_) j.since += passed, j.from += passed;
        std::erase_if(jobs_, [](auto& j) { return j.over; });
        if (full_since_ >= 0) full_since_ += passed;
        if (pause_ == Pause::Hard && phase_ == Phase::Look) { step_ = again_ = bad_ticks_ = 0; at_ = 0; looking_.clear(); }
        if (was != pause_) log_("pause: " + why_);
        if (stopping_ && jobs_.empty() && later_.empty()) finish(end_status_, end_mood_);
        return show();
    }
    if (was != pause_) log_(pause_ == Pause::None ? "going on" : "nothing new for now: " + why_);
    while (!later_.empty() && g_.tell(n::kReleaseRequest, later_.back())) later_.pop_back();
    if (phase_ == Phase::Look && !stopping_) look();
    else if (phase_ == Phase::Run || stopping_) {
        if (pause_ == Pause::None && !stopping_) run_ms_ += passed;
        for (auto& j : jobs_) if (!j.over) work(j);
        std::erase_if(jobs_, [](auto& j) { return j.over; });
        if (!stopping_) feed();
        if (stopping_ && jobs_.empty() && later_.empty()) finish(end_status_, end_mood_);
        else if (phase_ == Phase::Run && !stopping_ && jobs_.empty() && next_ >= queue_.size()) {
            if (what_ == Action::Quick) judge_quick();
            else if (careful_ || !leftovers(false)) { // the skipped ones and those with gaps get their second try by themselves
                save(Store::Progress, "complete .\n");
                store_.complete = true;
                const std::size_t bad = store_.failed.size() + store_.lost.size(), gaps = store_.missing();
                const std::string pieces = count(gaps) + (gaps == 1 ? " piece" : " pieces");
                finish(bad ? "Finished. " + count(bad) + (bad == 1 ? " wardrobe" : " wardrobes") + " could not be read, also not the second time." :
                       gaps ? "Finished. Everything Ace may ask for has been read, but " + pieces + " did not come." : "Finished. Everything Ace may ask for has been read.", 1);
            }
        }
    }
    const double us = spent();
    sum_us_ += us;
    worst_us_ = std::max(worst_us_, us);
    ++ticks_;
    show();
}

// ---- the first look: nothing is asked for -----------------------------------------------------------------------------
void Scan::look()
{
    const auto next = [&] { ++step_; at_ = 0; again_ = bad_ticks_ = 0; looking_.clear(); };
    const auto doubt = [&] { return ++bad_ticks_ <= limits_.tries; }; // a table can be half changed for a moment
    const auto odd = [&](const std::string& what) { log_("the first look: " + what + ": " + r_.why()); stop("The game's lists look different than expected. Nothing was asked for. Stop here and send the files."); };
    while (!stopping_ && phase_ == Phase::Look && time_left()) {
        if (again_ > 200) { log_("the first look: step " + std::to_string(step_) + " kept changing"); return stop("The game is too busy right now. Stand still in a quiet place and try again."); }
        if (step_ == 0) {
            ways_.clear(); homes_.clear(); closed_.clear(); home_of_.clear(); open_ids_.clear(); closed_ids_.clear();
            closed_read_.clear(); unknown_.clear();
            buffer_.clear();
            Room other;
            const Got a = r_.room(0, before_), b = a == Got::Yes ? r_.room(1, other) : a;
            if (b == Got::Moved) { ++again_; return; }
            if (b != Got::Yes) { if (doubt()) return; return odd("the lists of pieces"); }
            if (!before_.count) return odd("the list of pieces is empty");
            log_("pieces in the game's lists now: " + std::to_string(before_.count) + " of " + std::to_string(before_.capacity) + ", and " + std::to_string(other.count) + " for other bodies");
            outfits_most_ = 0;
            look_outfit_room();
            outfits_first_ = outfits_last_;
            log_("outfits in the game's list now: " + std::to_string(outfits_first_.count) + " of " + std::to_string(outfits_first_.capacity));
            (void)store_.fresh();
            if (!save(Store::Models, "G " + std::to_string(before_.count) + " " + std::to_string(before_.capacity) + " " + std::to_string(other.count) + " " + std::to_string(other.capacity) + " .\n")) return;
            next();
        } else if (step_ == 1) { if (!look_models()) return; next(); }
        else if (step_ == 2) {
            std::vector<Pair> all;
            const Got g = r_.listed_wardrobes(all);
            if (g == Got::Moved) { ++again_; return; }
            if (g != Got::Yes) { if (doubt()) return; return odd("the list of wardrobes"); }
            std::string s;
            std::unordered_set<uint32_t> ours;
            for (auto& [_, w] : home_of_) ours.insert(w);
            std::size_t nobody = 0;
            for (auto& [w, outfits] : all) { nobody += !ours.contains(w); s += "L " + hex(w) + " " + std::to_string(outfits) + (ours.contains(w) ? " .\n" : " nobody .\n"); }
            log_(std::to_string(all.size()) + " wardrobes in the game, " + std::to_string(ways_.size()) + " of grown people Ace knows, " + std::to_string(closed_.size()) + " left out, " + std::to_string(nobody) + " of nobody in our list");
            if (!save(Store::Models, s)) return;
            if (!store_.complete_models()) { save(Store::Progress, ""); return; } // the old list stays until the new one is whole
            next();
        } else if (step_ == 3) {
            const Got g = r_.wardrobe_ids(ids_);
            if (g == Got::Moved) { ++again_; return; }
            if (g != Got::Yes) { if (doubt()) return; return odd("the loaded wardrobes"); }
            loaded_before_ = {ids_.begin(), ids_.end()};
            log_(std::to_string(ids_.size()) + " wardrobes are loaded now");
            next();
        } else if (step_ == 4) { if (!look_wardrobes()) return; next(); }
        else if (step_ == 5 || step_ == 8) {
            const Got g = r_.piece_ids(step_ == 5 ? 0 : 1, ids_);
            if (g == Got::Moved) { ++again_; return; }
            if (g != Got::Yes) { if (doubt()) return; return odd("the list of pieces"); }
            next();
            if (step_ == 9) return; // that was enough for one tick
        } else if (step_ == 6) { if (!look_late()) return; next(); return; }
        else if (step_ == 7 || step_ == 9) { if (!look_pieces(step_ == 7 ? 0 : 1)) return; next(); }
        else { plan(); return; }
    }
}

bool Scan::look_models()
{
    for (; at_ < data_.models.size(); ++at_, again_ = 0) {
        if (!time_left()) return false;
        const ModelRow& row = data_.models[at_];
        const Use use = static_cast<Use>(row.use);
        if (use == Use::NotPeople) continue;
        Model m;
        const Got g = r_.model(row.key, m);
        if (g == Got::Moved) { ++again_; return false; }
        if (g == Got::Bad && ++again_ < 8) return false;
        if (g == Got::Bad) {
            log_("model " + hex(row.key, 16) + " " + row.name + ": " + r_.why());
            if ((use != Use::Ask && use != Use::Unknown) || ++odd_ > 20) { stop("The game's list of people looks different than expected. Nothing was asked for. Stop here and send the files."); return false; }
            continue;
        }
        if (g == Got::No) continue;
        home_of_[row.key] = m.wardrobe;
        std::string s = "M " + hex(row.key, 16) + " " + std::to_string(row.use) + " " + hex(m.wardrobe) + " " + (m.described ? hex(m.body) : "?") + " " + (m.described ? m.person ? "1" : "0" : "?");
        for (const uint32_t o : m.outfits) s += " " + hex(o);
        buffer_ += s + " .\n";
        // a child in doubt beats every grown person who uses the same wardrobe
        if (use == Use::Child) closed_[m.wardrobe] = "a child uses it";
        else if (use == Use::Held) closed_.emplace(m.wardrobe, "somebody held back uses it");
        else if (use == Use::Unknown) unknown_.insert(m.wardrobe);
        else if (m.described && (!m.person || m.body != kMainBody)) closed_.emplace(m.wardrobe, "another kind of body");
        else if (!m.outfits.empty()) {
            auto [at, fresh] = ways_.try_emplace(m.wardrobe);
            if (fresh) homes_.push_back(m.wardrobe);
            for (const uint32_t o : m.outfits) if (at->second.size() < static_cast<std::size_t>(limits_.outfits) && std::ranges::none_of(at->second, [&](auto& w) { return w.outfit == o; })) at->second.push_back({row.key, o});
        }
        if (buffer_.size() > 50'000) { if (!save(Store::Models, buffer_)) return false; buffer_.clear(); }
    }
    for (const uint32_t w : unknown_) if (!ways_.contains(w)) closed_.emplace(w, "nothing is known about the people who use it");
    for (auto& [w, why] : closed_) { ways_.erase(w); buffer_ += "B " + hex(w) + " " + why + " .\n"; }
    std::erase_if(homes_, [&](uint32_t w) { return closed_.contains(w); });
    const bool saved = save(Store::Models, buffer_);
    buffer_.clear();
    if (saved && ways_.empty()) { log_("no wardrobe to ask for"); stop("The game's list of people looks different than expected. Nothing was asked for. Stop here and send the files."); return false; }
    return saved;
}

// wardrobes the game has loaded by itself: read where they are. Those of children only as a list of what is in them, to leave it out
bool Scan::look_wardrobes()
{
    while (at_ < ids_.size()) {
        if (!time_left()) return false;
        const uint32_t id = ids_[at_];
        if (const auto c = closed_.find(id); c != closed_.end() || store_.held.contains(id)) {
            const Got g = look_closed(id);
            if (stopping_ || ((g == Got::Moved || g == Got::Bad) && ++again_ < limits_.tries)) return false;
            if (g == Got::Bad) log_("loaded wardrobe " + hex(id) + ": " + r_.why());
            ++at_;
            again_ = 0;
            continue;
        }
        if (looking_.empty()) {
            looking_.emplace_back();
            looking_[0].id = id;
            looking_[0].resident = true;
            looking_[0].stage = Stage::Entry;
            looking_[0].since = now_;
        }
        work(looking_[0]);
        if (stopping_ || looking_.empty()) return false;
        if (!looking_[0].over) return false; // go on in the next tick
        for (const uint32_t p : looking_[0].home.pieces) (looking_[0].child ? closed_ids_ : open_ids_).insert(p);
        looking_.clear();
        ++at_;
    }
    return true;
}

Got Scan::look_closed(uint32_t id) // Yes: it is loaded. closed_read_ has it once its list could be read
{
    Wardrobe w;
    const Got g = r_.wardrobe(id, w);
    if (g != Got::Yes || !w.ready || closed_read_.contains(id)) return g;
    std::string s = "C " + hex(id);
    for (const uint32_t p : w.pieces) { s += " " + hex(p); closed_ids_.insert(p); store_.note('C', p); }
    closed_read_.insert(id);
    save(Store::Wardrobes, s + " .\n");
    return g;
}

// The list of pieces was read a moment ago. A wardrobe that must be left out can have come after the first look at the wardrobes:
// its pieces have to be known before anything is written
bool Scan::look_late()
{
    std::vector<uint32_t> now;
    if (r_.wardrobe_ids(now) != Got::Yes) { ++again_; return false; }
    for (const uint32_t id : now) if (!closed_read_.contains(id) && (closed_.contains(id) || store_.held.contains(id))) {
        const Got g = look_closed(id);
        if (stopping_) return false;
        if (g != Got::No && !closed_read_.contains(id)) { ++again_; return false; } // still being filled
    }
    return true;
}

void Scan::look_outfit_room()
{
    if (Room r; r_.outfit_room(r) == Got::Yes) { outfits_last_ = r; outfits_most_ = std::max(outfits_most_, r.count); }
}

// every piece in the game's list, whatever brought it in
bool Scan::look_pieces(uint8_t catalogue)
{
    const auto flush = [&] {
        std::string s;
        for (auto& f : found_) if (!store_.pieces.contains(Store::key(catalogue, f.id))) { s += f.text; written(catalogue, f.id); }
        found_.clear(); seen_.clear();
        return s.empty() || save(Store::Pieces, s);
    };
    for (; at_ < ids_.size(); ++at_, again_ = 0) {
        if (!time_left()) return flush() && false;
        const uint32_t id = ids_[at_];
        if (!catalogue && closed_ids_.contains(id) && !open_ids_.contains(id)) { if (store_.note('N', id)) buffer_ += "N " + hex(id) + " .\n"; continue; } // only in a wardrobe that is left out
        uint32_t child = 0;
        const Got g = take(catalogue, id, found_, seen_, child);
        if (g == Got::Moved) { if (++again_ < limits_.tries) return flush() && false; log_("piece " + hex(id) + " kept changing"); }
        if (g == Got::Bad && ++again_ < limits_.tries / 4) return flush() && false;
        if (g == Got::Bad) log_("piece " + hex(id) + ": " + r_.why());
        if (child && store_.note('K', id)) buffer_ += "K " + hex(id) + " .\n";
    }
    if (!flush()) return false;
    const bool saved = buffer_.empty() || save(Store::Pieces, buffer_);
    buffer_.clear();
    if (saved) log_(std::to_string(ids_.size()) + " loaded pieces looked at" + (catalogue ? " for other bodies" : "") + ", new so far " + std::to_string(new_));
    return saved;
}

// What is left at the end: skipped wardrobes, and those that named pieces the game did not give. Again, one at a time.
// One that was open twice when the game closed is only tried again when the player asks for it (all)
bool Scan::leftovers(bool all)
{
    std::vector<uint32_t> q;
    std::unordered_set<uint32_t> looked_for;
    std::size_t gaps = 0;
    for (const uint32_t w : homes_) {
        if (store_.held.contains(w)) continue;
        if (!store_.finished.contains(w)) { if (const auto c = store_.crashes.find(w); all || c == store_.crashes.end() || c->second < 2) q.push_back(w); }
        else if (const auto g = store_.gaps.find(w); g != store_.gaps.end() && store_.times[w] < 2) { // one wardrobe for each piece is enough
            bool fresh = false;
            for (const uint32_t p : g->second) if (!store_.pieces.contains(Store::key(0, p))) fresh |= looked_for.insert(p).second;
            if (fresh) q.push_back(w), ++gaps;
        }
    }
    if (q.empty()) return false;
    log_("again, one at a time: " + std::to_string(q.size() - gaps) + " skipped wardrobes and " + std::to_string(gaps) + " with missing pieces");
    if (!save(Store::Progress, "again .\n")) return true;
    for (const uint32_t w : q) store_.lost.erase(w);
    store_.failed.clear();
    store_.complete = false;
    careful_ = true;
    queue_ = std::move(q);
    total_ = queue_.size();
    next_ = finished_ = 0;
    run_ms_ = 0;
    return true;
}

void Scan::plan()
{
    queue_.clear();
    next_ = 0;
    phase_ = Phase::Run;
    if (what_ == Action::Quick) {
        for (auto& q : data_.quick) {
            Quick r;
            r.model = q.model;
            r.expected = q.pieces.size();
            const auto home = home_of_.find(q.model);
            if (home == home_of_.end()) r.why = "the game doesn't know this person";
            else if (r.home = home->second; closed_.contains(r.home)) r.why = "left out: " + closed_.at(r.home);
            else if (!ways_.contains(r.home)) r.why = "no outfits";
            else if (std::ranges::find(queue_, r.home) == queue_.end()) queue_.push_back(r.home);
            quick_.push_back(r);
        }
    } else {
        std::size_t skipped = 0, held = 0;
        std::erase_if(store_.lost, [&](uint32_t w) { return !ways_.contains(w); }); // left out by now: nobody will try it again
        std::erase_if(store_.failed, [&](auto& f) { return !ways_.contains(f.first); });
        for (const uint32_t w : homes_) {
            if (store_.finished.contains(w)) continue;
            if (store_.held.contains(w)) ++held;
            else if (store_.lost.contains(w) || store_.failed.contains(w)) ++skipped;
            else queue_.push_back(w);
        }
        log_(std::to_string(queue_.size()) + " wardrobes to read, " + std::to_string(skipped) + " skipped for now, " + std::to_string(held) + " held back for a child's piece");
        const bool asked_for = store_.complete; // it said so at the end, and the player chose "Try the skipped ones again"
        if (queue_.empty() && (leftovers(false) || (asked_for && leftovers(true)))) return;
    }
    total_ = queue_.size();
}

// ---- one wardrobe -----------------------------------------------------------------------------------------------------
void Scan::feed()
{
    if (pause_ != Pause::None || next_ >= queue_.size() || jobs_.size() >= static_cast<std::size_t>(careful_ ? 1 : limits_.side_by_side) || !later_.empty() || !time_left()) return;
    Room now;
    const Got g = r_.room(0, now);
    if (g == Got::Moved) return;
    if (g != Got::Yes && ++bad_ticks_ <= limits_.tries) return;
    if (g != Got::Yes) { log_("room: " + r_.why()); return stop("The game's lists look different than expected. Stop here and send the files."); }
    if (now.count > before_.count + limits_.growth || now.count > limits_.most || now.capacity - now.count < limits_.spare) { // wait until the game has cleared up
        if (full_since_ < 0) { full_since_ = now_; log_("no room: " + std::to_string(now.count) + " of " + std::to_string(now.capacity) + ", at the start " + std::to_string(before_.count)); }
        if (now_ - full_since_ > limits_.full_ms && jobs_.empty()) stop(std::string("The game's list of clothes is getting full.") + kRestart);
        return;
    }
    full_since_ = -1;
    bad_ticks_ = 0;
    look_outfit_room();
    Job j;
    j.id = queue_[next_++];
    j.ways = ways_.at(j.id);
    j.since = j.asked_at = now_;
    jobs_.push_back(std::move(j));
    work(jobs_.back());
    std::erase_if(jobs_, [](auto& x) { return x.over; });
}

void Scan::give_back(Job& j) // once. When the game doesn't answer it is tried again, by tick()
{
    if (!j.request.valid()) return;
    if (saving_ || !g_.tell(n::kReleaseRequest, j.request)) later_.push_back(j.request);
    j.request = {};
}

void Scan::fail(Job& j, const std::string& why)
{
    if (j.resident) { log_("loaded wardrobe " + hex(j.id) + " was not read: " + why); j.over = true; return; } // it can still be asked for
    log_("FAIL " + hex(j.id) + " " + name_of(j.id) + ": " + why);
    for (auto& q : quick_) if (what_ == Action::Quick && q.home == j.id) q.why = why;
    store_.failed[j.id] = why;
    save(Store::Progress, "fail " + hex(j.id) + " " + why + " .\n");
    ++finished_;
    if (stopping_) return; // stop() has seen to it
    const bool asked = j.request.valid();
    give_back(j);
    j.stage = Stage::Gone;
    j.since = now_;
    j.over = !asked;
    if (++bad_run_ >= limits_.fails_in_a_row && !careful_) stop(std::to_string(bad_run_) + " wardrobes in a row could not be read." + kRestart + " If it happens again, send the files.");
}

void Scan::hold(Job& j) // a piece for a child is in it: nothing of it is written as something to wear
{
    log_("HELD " + hex(j.id) + " " + name_of(j.id) + ": it has the piece " + hex(j.child) + ", made for a child");
    for (auto& q : quick_) if (what_ == Action::Quick && q.home == j.id) q.why = "it has a piece made for a child";
    closed_[j.id] = "a child's piece is in it";
    store_.held[j.id] = hex(j.child);
    std::string s = "C " + hex(j.id);
    for (const uint32_t p : j.home.pieces) { s += " " + hex(p); store_.note('C', p); }
    closed_read_.insert(j.id);
    if (!save(Store::Wardrobes, s + " .\n") || !save(Store::Progress, "held " + hex(j.id) + " " + hex(j.child) + " .\n")) return;
    if (j.resident) { j.over = true; return; }
    ++finished_;
    bad_run_ = 0;
    give_back(j);
    j.stage = Stage::Gone;
    j.since = now_;
}

void Scan::ask(Job& j)
{
    if (now_ < j.since || pause_ != Pause::None) return;
    if (j.way >= j.ways.size()) {
        if (++j.rounds < (careful_ ? 1 : 2)) { j.way = 0; j.since = now_ + 1'000; return; }
        return fail(j, j.tries ? "the game never finished loading it" : "the game refused it");
    }
    const Way w = j.ways[j.way];
    if (!j.noted && !save(Store::Progress, "ask " + hex(j.id) + " " + hex(w.model, 16) + " " + hex(w.outfit) + " .\n")) return; // before it is done: a crash must leave a trace
    j.noted = true;
    const auto h = g_.ask<Handle>(n::kModelOutfit, w.model, w.outfit);
    if (!h) {
        if (silent_since_ < 0) silent_since_ = now_;
        if (now_ - silent_since_ > limits_.silent_ms) stop(std::string("VISE doesn't take requests any more.") + kRestart);
        return;
    }
    silent_since_ = -1;
    ++j.way;
    j.noted = false;
    if (!h->valid()) { j.since = now_ + 250; return; } // refused: the next outfit of the same wardrobe
    j.request = *h;
    j.stage = Stage::Loading;
    j.since = now_;
}

void Scan::work(Job& j)
{
    switch (j.stage) {
    case Stage::Ask: return ask(j);
    case Stage::Loading: {
        const auto done = g_.ask<bool>(n::kRequestLoaded, j.request);
        if (!done) {
            if (silent_since_ < 0) silent_since_ = now_;
            if (now_ - silent_since_ > limits_.silent_ms) stop(std::string("The game doesn't answer any more.") + kRestart);
            return;
        }
        silent_since_ = -1;
        if (*done) { j.stage = Stage::Entry; j.since = now_; j.tries = 0; j.rounds = 0; return; }
        if (now_ - j.since > limits_.load_ms) { ++j.tries; give_back(j); j.stage = Stage::Ask; j.since = now_ + 250; }
        return;
    }
    case Stage::Write: return write(j);
    case Stage::Gone: {
        Wardrobe w;
        const Got g = r_.wardrobe(j.id, w);
        const bool gone = g == Got::No || loaded_before_.contains(j.id); // the game had it before Ace asked: it may keep it
        if (!gone && now_ - j.since <= limits_.gone_ms) return;
        if (!gone && j.good) { ++stayed_; save(Store::Progress, "stays " + hex(j.id) + " .\n"); }
        for (auto& q : quick_) if (what_ == Action::Quick && q.home == j.id) q.gone = gone;
        j.over = true;
        return;
    }
    default: return read(j);
    }
}

// One piece, with the templates it takes values from. Written lines go to out. child: the piece that must not be listed
Got Scan::take(uint8_t catalogue, uint32_t id, std::vector<Found>& out, std::unordered_set<uint32_t>& seen, uint32_t& child)
{
    if (data_.is_blank(id)) { // never listed. Only when it draws nothing in this game either does it leave the wardrobe free
        Piece p;
        if (const Got g = r_.piece(catalogue, id, p); g != Got::Yes) return g;
        if (!p.link && std::ranges::all_of(p.versions, [](auto& v) { return v.files == std::array<uint64_t, 4>{} && v.extras.empty(); })) return Got::Yes;
    }
    if (data_.is_kid(id) || kids_seen_.contains(id)) { child = id; return Got::Yes; }
    if (store_.pieces.contains(Store::key(catalogue, id)) || seen.contains(id)) return Got::Yes;
    std::vector<Piece> chain;
    uint32_t next = id;
    while (next && chain.size() < 16 && std::ranges::none_of(chain, [&](auto& p) { return p.id == next; })) {
        Piece p;
        const Got g = r_.piece(catalogue, next, p);
        if (g == Got::Moved || (g != Got::Yes && chain.empty())) return g;
        if (g != Got::Yes) break; // the template is not loaded
        next = p.link;
        chain.push_back(std::move(p));
    }
    if (next && data_.is_kid(next)) { kids_seen_.insert(id); child = id; return Got::Yes; } // the template is not loaded, but we know it
    for (auto& p : chain) if (data_.is_kid(p.id) || for_a_child(p.tags)) { kids_seen_.insert(id); child = id; return Got::Yes; }
    // the farthest template first: a file cut short never holds a piece without the templates it needs
    for (std::size_t i = chain.size(); i-- > 0;) { const Piece& p = chain[i]; if (!store_.pieces.contains(Store::key(catalogue, p.id)) && seen.insert(p.id).second) out.push_back({p.id, to_text(catalogue, p) + " .\n"}); }
    return Got::Yes;
}

void Scan::read(Job& j)
{
    const auto moved = [&] { if (++j.tries > limits_.tries) fail(j, "it kept changing while it was read"); };
    if (j.stage == Stage::Entry) {
        Wardrobe w;
        const Got g = r_.wardrobe(j.id, w);
        if (g == Got::Moved) return moved();
        if (g == Got::Bad) { if (++j.tries > limits_.tries) fail(j, r_.why()); return; }
        if (g == Got::No || !w.ready || !w.refs) { if (j.resident || now_ - j.since > limits_.entry_ms) fail(j, "it is not in the game's list of loaded wardrobes"); return; }
        for (auto& q : quick_) if (what_ == Action::Quick && q.home == j.id && !q.ms) q.ms = std::max<int64_t>(1, now_ - j.asked_at);
        j.home = std::move(w);
        j.at = 0;
        j.from = now_;
        j.out.clear(); j.notes.clear(); j.missing.clear(); j.lost.clear(); j.seen.clear();
        j.second = false;
        j.stage = Stage::Pieces;
    }
    while (time_left()) {
        if (j.stage == Stage::Pieces) {
            const auto& list = j.second ? j.missing : j.home.pieces;
            if (j.at < list.size()) {
                const uint32_t id = list[j.at];
                const Got g = take(0, id, j.out, j.seen, j.child);
                if (j.child) return hold(j);
                if (g == Got::Moved) return moved();
                if (g == Got::Bad && ++j.tries <= limits_.tries / 4) return;
                if (g == Got::No && j.second && careful_ && now_ - j.from < limits_.late_ms) return; // the second try also waits a little
                if (g != Got::Yes) (j.second ? j.lost : j.missing).push_back(id);
                if (g != Got::Yes && j.second) j.notes.push_back("X " + hex(j.id) + " " + hex(id) + (g == Got::No ? " not in the list of loaded pieces" : " " + r_.why()) + " .\n");
                j.tries = 0;
                ++j.at;
            } else if (!j.second && !j.missing.empty()) { j.second = true; j.at = 0; return; }
            else { j.stage = Stage::Outfits; j.at = 0; }
        } else if (j.stage == Stage::Outfits) {
            if (j.at < j.home.outfits.size()) {
                Outfit o;
                const uint32_t id = j.home.outfits[j.at];
                const Got g = r_.outfit(0, id, o);
                if (g == Got::Moved || (g == Got::Bad && j.tries < limits_.tries / 4)) return moved();
                j.notes.push_back(g == Got::Yes ? "O " + hex(j.id) + " " + to_text(o) + " .\n" : "Y " + hex(j.id) + " " + hex(id) + (g == Got::No ? " not in the list of loaded outfits" : " " + r_.why()) + " .\n");
                j.tries = 0;
                ++j.at;
            } else j.stage = Stage::Check;
        } else { // still the same wardrobe as at the start?
            Wardrobe w;
            const Got g = r_.wardrobe(j.id, w);
            if (g == Got::Moved || (g == Got::Bad && j.tries < limits_.tries / 4)) return moved();
            if (g != Got::Yes || !w.ready || w.pieces != j.home.pieces || w.outfits != j.home.outfits) {
                if (j.resident) return fail(j, "it went while it was read");
                if (++j.rounds > 3) return fail(j, "it kept changing while it was read");
                j.stage = Stage::Entry;
                j.since = now_;
                return;
            }
            if (j.home.pieces.empty() || j.lost.size() * 2 > j.home.pieces.size()) return fail(j, j.home.pieces.empty() ? "it is empty" : "most of its pieces could not be read");
            std::string s = "W " + hex(j.id) + (j.resident ? " r" : " l");
            for (const uint32_t p : j.home.pieces) s += " " + hex(p);
            j.notes.insert(j.notes.begin(), s + " .\n");
            j.at = 0;
            j.stage = Stage::Write;
            return write(j);
        }
    }
}

void Scan::written(uint8_t catalogue, uint32_t id)
{
    if (!store_.pieces.insert(Store::key(catalogue, id)).second || catalogue) return;
    ++main_;
    new_ += !data_.is_known(id);
}

void Scan::write(Job& j) // not too much in one tick. The wardrobe's own lines come last, and "done" after them
{
    std::string s;
    for (; j.at < j.out.size() && s.size() < 60'000; ++j.at) if (!store_.pieces.contains(Store::key(0, j.out[j.at].id))) { s += j.out[j.at].text; written(0, j.out[j.at].id); }
    if (!s.empty() && !save(Store::Pieces, s)) return;
    if (j.at < j.out.size()) return;
    if (!store_.finished.contains(j.id) || (store_.gaps.contains(j.id) && store_.times[j.id] < 2)) {
        s.clear();
        for (auto& l : j.notes) s += l;
        if (!save(Store::Wardrobes, s + "E " + hex(j.id) + " .\n")) return;
        store_.finished.insert(j.id);
        ++store_.times[j.id];
        store_.gaps.erase(j.id);
        for (const uint32_t p : j.lost) { store_.note('X', p); store_.gaps[j.id].insert(p); }
    }
    store_.failed.erase(j.id);
    store_.lost.erase(j.id);
    store_.crashes.erase(j.id);
    j.good = true;
    if (j.resident) { j.over = true; return; }
    if (!save(Store::Progress, "done " + hex(j.id) + " " + std::to_string(j.home.pieces.size()) + " .\n")) return;
    for (auto& q : quick_) if (what_ == Action::Quick && q.home == j.id) {
        q.read = true;
        q.pieces = j.home.pieces.size();
        std::unordered_set<uint32_t> has(j.home.pieces.begin(), j.home.pieces.end());
        for (const uint32_t p : j.lost) has.erase(p);
        for (auto& row : data_.quick) if (row.model == q.model) for (const uint32_t p : row.pieces) q.found += has.contains(p);
    }
    ++read_;
    ++finished_;
    bad_run_ = 0;
    give_back(j);
    j.stage = Stage::Gone;
    j.since = now_;
}

void Scan::judge_quick()
{
    std::size_t bad = 0, odd = 0;
    for (auto& q : quick_) {
        const bool most = q.found * 10 >= q.expected * 8;
        bad += !q.read || !most;
        odd += q.read && most && (q.found < q.expected || !q.gone);
        log_("QUICK " + hex(q.model, 16) + " wardrobe " + hex(q.home) + ": " + (q.read ? "read, " + std::to_string(q.pieces) + " pieces, " + std::to_string(q.found) + " of " + std::to_string(q.expected) + " known ones, loaded after " + std::to_string(q.ms) + " ms, " + (q.gone ? "gone again" : "STILL LOADED after it was given back") : "NOT READ: " + q.why));
    }
    store_.quick = bad ? "bad" : odd ? "odd" : "good";
    if (!save(Store::Progress, "quick " + store_.quick + " .\n")) return;
    finish(bad ? "The quick test did not go as expected. Don't scan everything. Close the game and send the files." :
           odd ? "The quick test worked, with small differences. You can scan everything." : "The quick test went as expected. You can scan everything.", bad ? 2 : 1);
}

std::string Scan::name_of(uint32_t wardrobe) const
{
    const auto w = ways_.find(wardrobe);
    if (w == ways_.end() || w->second.empty()) return "";
    const uint64_t key = w->second[0].model;
    for (auto& m : data_.models) if (m.key == key) return *m.name ? m.name : hex(key, 16);
    return hex(key, 16);
}

// ---- the window ---------------------------------------------------------------------------------------------------------
void Scan::show()
{
    if (shown_ >= 0 && now_ - shown_ < 200) return;
    shown_ = now_;
    View v;
    const bool free = idle() && later_.empty(), usable = broken_.empty() && blocked_.empty();
    const bool tested = store_.quick == "good" || store_.quick == "odd";
    const std::size_t trouble = store_.lost.size() + store_.failed.size();
    v.menu.push_back({Action::Quick, "1  Quick test (about a minute)", free && usable});
    v.menu.push_back({Action::Full, store_.complete && trouble ? "2  Try the skipped ones again" : store_.complete ? "2  Scan again (only what is new)" : tested && store_.finished.size() > 200 ? "2  Go on with the scan" : "2  Scan everything", free && usable && tested});
    v.menu.push_back({Action::Stop, "3  Stop", !free && !stopping_});
    v.menu.push_back({Action::Close, "4  Close this window", true});

    if (!broken_.empty() && free) v.status = broken_;
    else if (!blocked_.empty() && free) v.status = blocked_;
    else if (stopping_) v.status = "Stopping. Ace gives back what it asked for.";
    else if (phase_ == Phase::Look) v.status = step_ < 3 ? "Reading the game's list of people." : "Reading what is loaded already.";
    else if (phase_ == Phase::Run) v.status = (what_ == Action::Quick ? "Quick test: wardrobe " : careful_ ? "Trying the skipped ones again: wardrobe " : "Scanning: wardrobe ") + count(std::min(finished_ + 1, std::max<std::size_t>(total_, 1))) + " of " + count(total_) + ".";
    else if (!end_status_.empty()) v.status = end_status_;
    else v.status = tested ? "Ready. Stand still in a quiet place, then choose 2." : "Ready. Stand still in a quiet place, then choose 1.";

    if (!free && pause_ != Pause::None) v.progress = "Waiting. " + why_ + " It goes on by itself.";
    else if (!free && full_since_ >= 0) v.progress = "Waiting until the game has put some clothes away.";
    else if (phase_ == Phase::Run && what_ == Action::Full && finished_ >= 10) v.progress = "Time left: " + duration(run_ms_ / static_cast<int64_t>(finished_) * static_cast<int64_t>(total_ - std::min(total_, finished_))) + ". You can stop at any time. There is nothing to save.";
    else if (!free) v.progress = "You can stop at any time. There is nothing to save.";

    if (main_) v.lines.push_back({"Pieces read: " + count(main_) + ". In none of our lists: " + count(new_) + ".", new_ ? 1 : 0});
    if (store_.quick == "bad" && free && usable) v.lines.push_back({"The last quick test did not go as expected.", 2});
    if (main_) {
        std::string yes, no, elsewhere;
        std::size_t found = 0, named = 0, out = 0;
        for (auto& p : data_.named) if (*p.name) {
            const bool there = store_.pieces.contains(Store::key(0, p.id));
            ++named;
            found += there;
            const bool seen = store_.pieces.contains(Store::key(1, p.id)) || store_.outside.contains(p.id);
            std::string& s = there ? yes : seen ? elsewhere : no;
            s += (s.empty() ? "" : ", ") + std::string(p.name);
        }
        if (named) v.lines.push_back({"Of your " + std::to_string(named) + " pieces the game showed " + std::to_string(found) + (yes.empty() ? "." : ": " + yes + "."), found ? 1 : 0});
        if (!elsewhere.empty()) v.lines.push_back({"In the game, but Ace could not read them: " + elsewhere + ".", 1});
        if (!no.empty()) v.lines.push_back({(store_.complete ? "Not seen: " : "Not seen yet: ") + no + ".", 0});
        for (auto& m : data_.models) out += m.use != static_cast<uint8_t>(Use::Ask) && m.use != static_cast<uint8_t>(Use::NotPeople);
        if (store_.complete && !no.empty()) v.lines.push_back({"Ace left out " + count(out) + " people, so these can still be in the game. Or somebody made them with an editor.", 0});
    }
    if (!store_.lost.empty()) {
        std::string s = "The game closed while Ace read " + std::string(store_.lost.size() == 1 ? "this wardrobe" : "one of these wardrobes") + ", so it skips " + (store_.lost.size() == 1 ? "it" : "them") + " for now: ";
        std::size_t i = 0;
        for (const uint32_t w : store_.lost) { if (i++ == 4) { s += " and more"; break; } s += (i > 1 ? ", " : "") + hex(w); }
        v.lines.push_back({s + ".", 0});
    }
    if (!store_.failed.empty()) v.lines.push_back({"Could not be read: " + count(store_.failed.size()) + " wardrobes. The reasons are in the files.", 0});
    if (phase_ == Phase::Run && what_ == Action::Full && !stopping_) v.banner = "Ace reads the game's clothes: " + count(finished_) + " of " + count(total_) + (pause_ != Pause::None ? ". Waiting." : ".") + " Home opens the window.";
    const std::lock_guard l(lock_);
    view_ = std::move(v);
}
} // namespace ace::index

// The last way to load a face: make a person of that model where nobody sees them, read what they wear, keep those
// pieces loaded with a list of our own, and take the person away again. One at a time, for a few seconds.
//
// - Made with VISE's tracked call. The game's own call, used directly, gave back something else and crashed (VISE changelog).
// - The game lets only the script thread that made a person dress, hide or delete them; from another one it does nothing or
//   crashes (VANTA's experience). So everything waits for that thread. Only the call that needs no owner may come from elsewhere.
// - Nobody is kept or used again: hidden people that stayed crashed the game within minutes (VISE's notes).
#include "ace/live/live.hpp"
#include "words.hpp"
#include <algorithm>

namespace ace::live {
using namespace ace::swap;

// the game jumps into nowhere when a quarter of a handle is all ones (VISE's trainer never passes such a handle on)
static bool usable_handle(Handle h)
{
    for (uint64_t x : {h.lo, h.hi}) if (static_cast<uint32_t>(x) == 0xFFFFFFFF || x >> 32 == 0xFFFFFFFF) return false;
    return h.valid();
}

bool Live::in_its_thread() { return person_ && n_.ask<int32_t>(n::kThread) == person_->thread; }

void Live::remove_hidden(bool good)
{
    Hidden& h = *person_;
    h.good = good;
    h.step = Hidden::Remove;
    h.since = now_;
    h.failed = 0;
}

void Live::hidden_gone()
{
    Hidden& h = *person_;
    const auto i = requests_.find(h.request);
    if (i != requests_.end() && h.good) { i->second.list = std::exchange(h.list, -1); i->second.below = Below::Ready; }
    else if (i != requests_.end()) i->second.below = Below::Failed;
    drop_list(h.list);
    person_.reset();
}

void Live::step_hidden()
{
    if (black_ || (black_at_ >= 0 && now_ - black_at_ < 1'000)) return; // nothing while loading
    if (!person_) {
        const auto next = std::find_if(requests_.begin(), requests_.end(), [](auto& r) { return r.second.way.hidden && r.second.below == Below::Queued; });
        if (next == requests_.end()) return;
        if (!hidden_allowed()) { next->second.below = Below::Failed; return; }
        next->second.below = Below::Waiting;
        person_ = std::make_unique<Hidden>();
        person_->request = next->first;
        person_->person = next->second.person;
        person_->lacked = next->second.lacked;
        person_->since = person_->first = now_;
    }
    Hidden& h = *person_;
    const auto r = requests_.find(h.request);
    const bool wanted = r != requests_.end();
    // a save was loaded: everybody from before is gone, and their handles must not be used any more
    if (h.loads != loads_ && (h.step == Hidden::Look || h.step == Hidden::Hold || h.step == Hidden::Remove || h.step == Hidden::Gone)) { h.good = false; return hidden_gone(); }

    switch (h.step) {
    case Hidden::Spawn: {
        if (!wanted || !usable()) return hidden_gone();
        const auto thread = n_.ask<int32_t>(n::kThread);
        const auto here = n_.ask<Vec3>(n::kCoords, ped_, true);
        if (thread && *thread && here) {
            // not every script can make a person: 0 means ask again, from the next one
            h.spawn = n_.ask<uint32_t>(n::kSpawn, h.person->model_key, Vec3{here->x, here->y, here->z - 10.f}, 0.f).value_or(0);
            h.thread = *thread;
            h.loads = loads_;
            if (h.spawn) { h.step = Hidden::Asked; h.since = now_; return; }
        }
        if (now_ - h.since > 8'000) { say(std::string(h.person->id) + ": no hidden person could be made"); hidden_gone(); }
        return;
    }
    case Hidden::Asked: { // wait for the end even when nobody wants it any more: letting go now would leave a person behind
        Call c;
        c.hash = n::kSpawnResult; c.count = 1; c.args[0] = h.spawn;
        if (!n_.call(c)) c.returns[0] = 1;
        const auto state = static_cast<int32_t>(static_cast<uint32_t>(c.returns[0]));
        if (state != 0 && state != 2 && state != 3) { // 1, or an answer that makes no sense: it is still being made
            if (now_ - h.since > 60'000 && !h.slow) { h.slow = true; hidden_off_ = true; say("a hidden person is still being made after a minute: no more of them"); }
            return;
        }
        if (state == 0) { // VISE does not know it (any more). After a load that is right: everybody is gone
            if (h.loads != loads_) return hidden_gone();
            if (now_ - h.since > 10'000) { ++left_; hidden_off_ = true; say("nobody knows what became of a hidden person: no more of them"); hidden_gone(); }
            return;
        }
        h.ped = {c.returns[1], c.returns[2]};
        n_.tell(n::kSpawnRelease, h.spawn);
        if (h.loads != loads_) return hidden_gone(); // VISE still names a person from before the load
        if (state != 2 || !usable_handle(h.ped)) { say(std::string(h.person->id) + ": the game made no hidden person"); return hidden_gone(); }
        h.step = Hidden::Look;
        h.since = now_;
        [[fallthrough]];
    }
    case Hidden::Look: {
        const bool late = now_ - h.since > 8'000;
        if (!wanted || late) return remove_hidden(false);
        if (!in_its_thread()) return;
        const auto there = n_.ask<bool>(n::kExists, h.ped);
        // was there before, or the call fails (VISE caught a crash): do not go on asking, hundreds of those end the game
        if ((there && !*there && h.hid) || (!there && ++h.failed >= 3)) return remove_hidden(false);
        if (!there.value_or(false)) return;
        if (!h.hid) {
            h.hid = true;
            n_.tell(n::kFreeze, h.ped, true);
            n_.tell(n::kVisible, h.ped, false);
            n_.tell(n::kNoCollision, h.ped, false, true);
            n_.tell(n::kInvincible, h.ped, true);
        }
        auto worn = worn_by(h.ped);
        if (!worn) return;
        if (*worn != h.seen) { h.seen = std::move(*worn); h.seen_at = now_; return; } // still dressing
        if (now_ - h.seen_at < 300) return;
        r->second.seen = h.seen;
        const auto& lacked = r->second.lacked;
        const bool useful = std::any_of(h.seen.begin(), h.seen.end(), [&](Kit k) { return std::find(lacked.begin(), lacked.end(), k.id) != lacked.end(); });
        std::string heads;
        for (Kit k : h.seen) if (role_of(h.person->who, k.id) == Role::Head) heads += " " + hex(k.id);
        say(std::string(h.person->id) + ": hidden person with " + std::to_string(h.seen.size()) + " pieces, head" + (heads.empty() ? " unknown" : heads));
        if (!useful) return remove_hidden(false);
        // our own list keeps the pieces loaded when the person is gone
        h.list = new_list();
        if (!valid(h.list) || !fill(h.list, h.seen) || !n_.ask<bool>(n::kLoadList, h.list).value_or(false)) { say("their pieces can't be kept: " + trouble_); return remove_hidden(false); }
        h.step = Hidden::Hold;
        h.since = now_;
        return;
    }
    case Hidden::Hold: {
        if (!wanted || now_ - h.since > 8'000) return remove_hidden(false);
        const auto request = n_.ask<Handle>(n::kAppearance, h.list);
        if (request && request->valid() && n_.ask<bool>(n::kRequestLoaded, *request).value_or(false)) remove_hidden(true);
        return;
    }
    case Hidden::Remove: {
        // From here on no other native is called on this person. A person who was deleted can still be found through the old
        // handle, so even "does it exist" would read memory that is free: that crashed the game (VISE changelog, Clear Area).
        if (h.failed < 3 && in_its_thread() && (!h.tries || now_ - h.tried_at >= 250)) {
            alignas(16) uint64_t copy[2]{h.ped.lo, h.ped.hi};
            if (!n_.tell(n::kDeletePed, static_cast<void*>(copy))) ++h.failed;
            ++h.tries;
            h.tried_at = now_;
            // The game clears the copy when the person is deleted. It also does that for a script that does not own the
            // person, but this is the script that does. Not cleared = refused, and the person is still there
            if (!copy[0] && !copy[1]) {
                say("hidden person gone, " + std::to_string(now_ - h.first) + " ms in all" + (h.tries > 1 ? ", " + std::to_string(h.tries) + " tries" : ""));
                h.step = Hidden::Gone;
                h.since = now_;
                return;
            }
        }
        if (now_ - h.since > 20'000) { // refused every time, or its thread does not come back: the call that needs no owner, once
            const bool answered = n_.tell(n::kDeleteLater, h.ped);
            // it does not say whether it worked, and asking is not allowed. Never refused before: once that is good enough
            if (h.tries || !answered || ++unsure_people_ > 1) { ++left_; hidden_off_ = true; say("a hidden person may still be there: no more of them"); }
            else say("hidden person removed without their own script, " + std::to_string(now_ - h.first) + " ms in all");
            h.step = Hidden::Gone;
            h.since = now_;
        }
        return;
    }
    case Hidden::Gone: // their pieces may stay loaded a moment longer and must not count as brought by the next one
        if (now_ - h.since >= 200) hidden_gone();
        return;
    }
}

} // namespace ace::live

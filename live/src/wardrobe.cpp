// The barber's hairstyle row in the wardrobe. Both characters hang under one root:
//   root > character 4F31C2D3 > wardrobe 350BCC77 > rows. The wardrobe that holds F31883A7 is Lucia's, 28B9713F Jason's.
// Reading works in the game (a trainer does it this way). Removing a wardrobe row this way has never been tried there.
#include "ace/live/live.hpp"
#include "words.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <set>

namespace ace::live {
using namespace ace::swap;
namespace {
constexpr uint32_t kCharacter = 0x4F31C2D3, kWardrobeItem = 0x350BCC77, kWardrobeSlot = 0x3DABBFA7, kFemale = 0xF31883A7, kMale = 0x28B9713F;
struct Buffer { // what the game fills: +00 guid, +10 item, +14 parent guid, +24 slot, +38 number of children
    alignas(16) uint8_t b[128]{};
    uint32_t u(int at) const { uint32_t v; std::memcpy(&v, b + at, 4); return v; }
    bool parent() const { return u(0x14) || u(0x18) || u(0x1C) || u(0x20); }
    bool parent_is(const uint64_t (&guid)[2]) const { return std::memcmp(b + 0x14, guid, 16) == 0; }
};
struct Guid { alignas(16) uint64_t v[4]{}; };
Guid copy(const uint64_t (&g)[2]) { Guid r; r.v[0] = g[0]; r.v[1] = g[1]; return r; }
bool same(const uint64_t (&a)[2], const uint64_t (&b)[2]) { return a[0] == b[0] && a[1] == b[1]; }
} // namespace

std::optional<Live::Row> Live::row_at(int32_t inventory, const uint64_t (&guid)[2])
{
    Guid g = copy(guid);
    Buffer b;
    if (!n_.ask<bool>(n::kGetRow, inventory, static_cast<void*>(g.v), static_cast<void*>(b.b), false).value_or(false)) return std::nullopt;
    Row r;
    std::memcpy(r.guid, b.b, 16);
    r.item = b.u(0x10); r.slot = b.u(0x24); r.kids = b.u(0x38);
    if (!same(r.guid, guid)) return std::nullopt;
    return r;
}
std::optional<Live::Row> Live::child_of(int32_t inventory, const Row& parent, uint32_t i)
{
    Guid g = copy(parent.guid);
    Buffer b;
    if (!n_.ask<bool>(n::kGetChild, inventory, static_cast<void*>(g.v), static_cast<int32_t>(i), static_cast<void*>(b.b)).value_or(false)) return std::nullopt;
    Row r;
    std::memcpy(r.guid, b.b, 16);
    r.item = b.u(0x10); r.slot = b.u(0x24); r.kids = b.u(0x38);
    if (!b.parent_is(parent.guid) || (!r.guid[0] && !r.guid[1])) return std::nullopt;
    return r;
}

// The whole wardrobe of one character, or nothing: half a wardrobe could hide a row.
std::optional<Live::Wardrobe> Live::walk(Who who)
{
    auto no = [&](const char* why) { fail(std::string("wardrobe: ") + why); return std::nullopt; };
    const auto ped = n_.ask<Handle>(n::kPlayerPed);
    if (!ped || !ped->valid()) return no("no person");
    const int32_t inv = n_.ask<int32_t>(n::kInventoryOf, *ped).value_or(-1);
    if (inv == -1) return no("no inventory");
    Guid zero, any;
    if (!n_.ask<bool>(n::kGuidOfItem, inv, static_cast<void*>(zero.v), kWardrobeItem, kWardrobeSlot, static_cast<void*>(any.v)).value_or(false)) return no("not found");
    uint64_t at[2]{any.v[0], any.v[1]};
    bool top = false;
    for (int up = 0; up < 16 && !top; ++up) {
        Guid g = copy(at);
        Buffer b;
        if (!n_.ask<bool>(n::kGetRow, inv, static_cast<void*>(g.v), static_cast<void*>(b.b), false).value_or(false)) return no("a parent can't be read");
        if (b.parent()) std::memcpy(at, b.b + 0x14, 16);
        else top = true;
    }
    if (!top) return no("no root");
    const auto root = row_at(inv, at);
    if (!root || root->kids > 256) return no("the root can't be read");
    std::optional<Wardrobe> mine;
    for (uint32_t i = 0; i < root->kids; ++i) {
        const auto person = child_of(inv, *root, i);
        if (!person) return no("a branch can't be read");
        if (person->item != kCharacter) continue;
        if (person->kids > 256) return no("a character has too many branches");
        for (uint32_t j = 0; j < person->kids; ++j) {
            const auto box = child_of(inv, *person, j);
            if (!box) return no("a branch can't be read");
            if (box->item != kWardrobeItem) continue;
            if (box->kids > 8192) return no("too many rows");
            Wardrobe w;
            w.inventory = inv; w.self = *box; w.loads = loads_; w.at = now_;
            bool female = false, male = false;
            for (uint32_t k = 0; k < box->kids; ++k) {
                const auto row = child_of(inv, *box, k);
                if (!row) return no("a row can't be read");
                female = female || row->item == kFemale;
                male = male || row->item == kMale;
                if (who == Who::Lucia ? male : female) break; // the other one's. The marker is among the first rows, and there can be 2,500
                w.rows.push_back(*row);
            }
            if (female == male || female != (who == Who::Lucia)) continue;
            if (mine) return no("two wardrobes for one character");
            mine = std::move(w);
        }
    }
    if (!mine) return no("this character has none");
    check_removal(who, *mine);
    return mine;
}

// Thousands of rows, and the job asks many times: as long as the wardrobe has the same number of rows and the hair rows are
// still where they were, the last walk counts. Not after five seconds, a load or a change of our own.
std::optional<std::vector<uint32_t>> Live::hair_rows(Who who)
{
    Wardrobe& w = wardrobe_[static_cast<int>(who)];
    bool good = w.inventory != -1 && w.loads == loads_ && now_ - w.at < 5'000 && !removal_;
    if (good) {
        const auto self = row_at(w.inventory, w.self.guid);
        good = self && self->kids == w.self.kids && self->item == w.self.item;
        for (auto& r : w.rows) if (good && r.slot == kHairRowSlot) { const auto now = row_at(w.inventory, r.guid); good = now && now->item == r.item && now->slot == r.slot; }
    }
    if (!good) {
        auto now = walk(who);
        if (!now) { w = {}; return std::nullopt; }
        w = std::move(*now);
    }
    std::vector<uint32_t> out;
    for (auto& r : w.rows) if (r.slot == kHairRowSlot) out.push_back(r.item);
    return out;
}

// After a removal: once the row is gone, every other row must still be there.
void Live::check_removal(Who who, const Wardrobe& now)
{
    if (!removal_ || removal_->who != who) return;
    const Removal& r = *removal_;
    using Key = std::array<uint64_t, 3>; // thousands of rows: look them up, don't compare each with each
    std::set<Key> have;
    for (auto& y : now.rows) have.insert({y.guid[0], y.guid[1], y.item});
    auto there = [&](const Row& x) { return have.contains({x.guid[0], x.guid[1], x.item}); };
    int lost = 0;
    for (auto& x : r.others) if (!there(x)) { ++lost; say("wardrobe row gone that should have stayed: " + hex(x.item) + " slot " + hex(x.slot)); }
    if (lost) { alarm_ = "Something else is gone from the wardrobe. Don't save. Load your last save."; removal_.reset(); return; }
    if (!there(r.target)) { say("the barber row " + hex(r.target.item) + " is gone, all " + std::to_string(r.others.size()) + " others are there"); removal_.reset(); }
    else if (now_ - r.since > 6'000) { say("the barber row " + hex(r.target.item) + " did not go"); removal_.reset(); }
}

bool Live::remove_hair_row(Who who, uint32_t item)
{
    wardrobe_[static_cast<int>(who)] = {};
    const auto w = walk(who);
    if (!w) return false;
    Removal r{who, {}, {}, now_};
    int found = 0;
    for (auto& x : w->rows) if (x.slot == kHairRowSlot && x.item == item && !found++) r.target = x; else r.others.push_back(x);
    if (!found) return true;
    if (found > 1) { say("the barber row is there " + std::to_string(found) + " times: left alone"); return false; }
    if (r.target.kids) { say("the barber row " + hex(item) + " has " + std::to_string(r.target.kids) + " rows under it: left alone"); return false; }
    Guid g = copy(r.target.guid);
    const auto answer = n_.ask<int32_t>(n::kRemoveRow, w->inventory, static_cast<void*>(g.v)); // what the number means is not known
    say("remove barber row " + hex(item) + ": " + (answer ? "answer " + std::to_string(*answer) : "no answer"));
    removal_ = std::move(r);
    auto after = walk(who);
    const bool gone = after && std::none_of(after->rows.begin(), after->rows.end(), [&](const Row& x) { return x.slot == kHairRowSlot && x.item == item; });
    if (after) wardrobe_[static_cast<int>(who)] = std::move(*after); // just read: no need to walk again in this tick
    return gone;
}

bool Live::add_hair_row(Who who, uint32_t item)
{
    wardrobe_[static_cast<int>(who)] = {};
    if (played_ != who || adds_ >= 6) return false; // VISE takes six a tick
    const auto ped = n_.ask<Handle>(n::kPlayerPed);
    if (!ped || !ped->valid()) return false;
    ++adds_;
    const bool queued = n_.ask<bool>(n::kWardrobeAdd, *ped, item, kHairRowSlot).value_or(false);
    say("put back barber row " + hex(item) + ": " + (queued ? "asked" : "refused"));
    return queued;
}

} // namespace ace::live

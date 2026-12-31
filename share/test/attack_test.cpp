// Broken lists and hostile texts: nothing crashes, and what must never happen does not.
//   attack_test.exe ace-hash.bin ace-items.bin
#include "npc_codes.hpp"
#include "common.hpp"
#include "../src/internal.hpp"

namespace {
std::mt19937 g_random(7);
u32 pick(u32 n) { return static_cast<u32>(g_random() % n); }
} // namespace

int main(int argc, char** argv)
{
    Data d;
    if (!d.open(argc, argv)) return 2;
    std::vector<u32> children;
    for (u32 i = 0; i < d.table.size(); ++i) if (d.table.is_child(d.table.id_at(i))) children.push_back(d.table.id_at(i));
    const auto sliders = codes::body_sliders();
    const auto kit = [&]() -> Kit {
        const u32 r = pick(20);
        const u32 id = r < 9 ? d.index.at(pick(d.index.size())).id : r < 15 ? d.table.id_at(pick(d.table.size())) : r < 16 ? children[pick(static_cast<u32>(children.size()))]
            : r < 18 ? sliders[pick(35)].steps[pick(5)].kit : r < 19 ? pick(3) : g_random();
        return {id, pick(4) ? swap::kBaseState : pick(3) ? g_random() : 0};
    };
    const auto list = [&](u32 most) { KitList l(pick(most + 1)); for (Kit& k : l) k = kit(); return l; };
    int went = 0, on = 0, bodies = 0;
    for (int n = 0; n < 20000; ++n) {
        const Who who = pick(2) ? Who::Jason : Who::Lucia;
        State now = character(who, list(40), list(20));
        if (!pick(4)) { auto more = list(30); auto& to = now.records[pick(3)].kits; to.insert(to.begin() + static_cast<std::ptrdiff_t>(pick(static_cast<u32>(to.size()))), more.begin(), more.end()); }
        if (!pick(10)) now.records[pick(5)].readable = false;
        if (!pick(20)) now.records.erase(now.records.begin() + static_cast<std::ptrdiff_t>(pick(5)));
        if (!pick(30)) now.records.clear();
        if (!pick(3)) now.active = now.last = pick(3) ? 0xfefd631d : g_random();
        for (std::size_t i = 0; i < now.places.size(); ++i) if (!pick(3)) now.places[i] = pick(2) ? kit().id : 0x50000000 + static_cast<u32>(i);
        for (std::size_t i = 0; i < now.places.size(); ++i) if (std::count(now.places.begin(), now.places.end(), now.places[i]) > 1) now.places[i] = 0; // the game stores a piece once
        for (Kit k : list(30)) now.other_uses.push_back(k.id);
        std::vector<hash::Remembered> kept;
        for (Kit k : list(70)) kept.push_back({k.id, static_cast<hash::Part>(pick(10)), g_random(), pick(2) == 0});
        for (std::size_t i = 0; i < now.places.size(); ++i) if (now.places[i] && !pick(3)) kept.push_back({now.places[i], hash::Part::Piece, 0, false});
        const State copy = now;
        const auto change_ok = [&](const Change& c, bool sliders_too) {
            CHECK(c.before == copy);
            CHECK(c.after.places[0] == now.places[0] && c.after.places[1] == now.places[1] && c.after.places[22] == now.places[22]);
            std::array<int, swap::kPlaces> once{};
            for (const auto& s : c.store) {
                CHECK(s.place > 1 && s.place < 22 && !once[static_cast<std::size_t>(s.place)]++ && now.places[static_cast<std::size_t>(s.place)] == s.was && !detail::holds(now.places, s.kit));
            }
            for (std::size_t i = 0; i < now.places.size(); ++i) if (const u32 was = now.places[i]; was && c.after.places[i] != was) {
                // only what Ace knows it put there, and only when no list and nobody else has it
                bool used = detail::holds(now.other_uses, was), mine = std::any_of(kept.begin(), kept.end(), [&](auto& r) { return r.kit == was; });
                for (auto& s : sliders) for (auto& t : s.steps) mine = mine || t.kit == was;
                for (auto& r : c.after.records) used = used || !r.readable || detail::holds(r.kits, was);
                CHECK(!used && mine);
            }
            CHECK(c.after.records.size() == now.records.size() && c.after.hair_rows == now.hair_rows);
            for (std::size_t i = 0; i < now.records.size(); ++i) if (!(c.after.records[i] == now.records[i])) CHECK((now.records[i].slot == swap::kWornRecord) != sliders_too && now.records[i].slot != 0xfefd631d && now.records[i].readable);
            for (const Kit k : c.hold) CHECK(detail::holds(c.load, k.id));
            // the way swap::Job goes there and back
            if (c.any()) {
                const swap::Plan there = swap::make_plan(now, c.request());
                CHECK(there.status == swap::Status::Ready && swap::after_plan(now, there).places == c.after.places && swap::after_plan(now, there).records == c.after.records);
                const swap::Plan back = swap::make_plan(c.after, c.way_back());
                CHECK(back.status == swap::Status::Ready && swap::after_plan(c.after, back) == now);
            }
        };
        codes::Outfit o{to_codes(who), g_random(), pick(1000), {}};
        for (Kit k : list(70)) o.garments.push_back({k.id, k.state});       // also what no code can hold: zeros, repeats, more than 60
        const auto p = plan_outfit(d.lists, now, o, {.unknown_too = pick(2) == 0, .kept = kept});
        CHECK((p.can == Can::Yes) == p.problem.empty());
        if (p.can != Can::No) {
            ++went;
            change_ok(p.change, false);
            const auto& was = now.find(swap::kWornRecord)->kits;
            const auto& is = p.change.after.find(swap::kWornRecord)->kits;
            for (const Kit k : is) if (!detail::holds(was, k.id)) { ++on; const auto row = d.index.find(k.id); CHECK(!d.table.is_child(k.id) && k.id && k.state && (row < 0 || d.index.at(static_cast<u32>(row)).reason != "car_part")); }
            for (const Kit k : is) CHECK(std::count_if(is.begin(), is.end(), [&](Kit x) { return x.id == k.id; }) <= std::max<std::ptrdiff_t>(1, std::count_if(was.begin(), was.end(), [&](Kit x) { return x.id == k.id; })));
            const auto again = plan_outfit(d.lists, p.change.after, o, {.unknown_too = false, .kept = p.kept});
            CHECK(again.can != Can::No || p.asking || p.can == Can::Nothing || std::any_of(p.pieces.begin(), p.pieces.end(), [](auto& x) { return x.why == Why::Unknown; }));
        }
        codes::BodyShape b;
        for (int i = 0; i < 10; ++i) { const auto& s = sliders[pick(35)]; CHECK(b.set(s.layer, s.steps[pick(5)].kit) == codes::Error::none); }
        const auto q = pick(2) ? plan_body(d.lists, now, b) : plan_slider(d.lists, now, pick(36), static_cast<int>(pick(24)) - 2);
        CHECK((q.can == Can::Yes) == q.problem.empty());
        if (q.can == Can::Yes) { ++bodies; change_ok(q.change, true); }
        const auto e = export_outfit(d.lists, now, kept);
        if (e.done) {
            const auto back = codes::read_outfit_code(e.code);
            CHECK(back.ok() && back.value().label == kPlainOutfit && back.value().flag == 0);
            for (const auto& g : back.value().garments) CHECK(!d.table.is_child(g.item));
        }
        const auto body = export_body(now);
        if (body.done) CHECK(codes::read_body_code_strict(body.code).value() == read_sliders(now).shape);
        CHECK(now == copy);
    }
    // texts: pieces of codes, control bytes, half characters, very long ones
    const char* parts[] = {"SG2-L-", "SG1-J-", "SGBODY1-", "SGV2-", "SGP3-", "SGT3.", "SG", "-", "452ea98b.", "0x809A989F", "\xEF\xBC\x8D", "\xFF", "\xE2\x80", "`", "\n", "\0", "**", "https://x.y/#wdx=", "zzzz", " "};
    int kinds[16]{};
    for (int n = 0; n < 60000; ++n) {
        std::string s;
        for (u32 i = pick(12); i-- > 0;) if (pick(3)) s += parts[pick(20)]; else for (u32 k = pick(12); k-- > 0;) s += static_cast<char>(pick(3) ? 32 + pick(95) : pick(256));
        const auto f = look_at(d.table, s);
        ++kinds[static_cast<int>(f.is)];
        CHECK(!f.sentence.empty() && f.sentence.size() < 200);
        CHECK(f.is != Is::Outfit || f.outfit.garments.size() <= 60);
    }
    codes::Outfit good{codes::Character::jason, kPlainOutfit, 0, {}};
    for (int i = 0; i < 12; ++i) good.garments.push_back({0x01000000u + static_cast<u32>(i), swap::kBaseState});
    codes::Car car;
    car.model = 0x12345678;
    const auto car_code = codes::write_car_code(car);
    const std::string whole[] = {codes::write_outfit_code(good).value(), "SGBODY1-452ea98b.e136982c", car_code.ok() ? car_code.value() : std::string("SGV2-"), std::string(kNpcHostess).substr(0, 300)};
    for (int n = 0; n < 60000; ++n) {       // whole codes in a message, some of them damaged
        std::string s = whole[pick(4)];
        for (u32 i = pick(3); i-- > 0;) { const auto at = static_cast<std::ptrdiff_t>(pick(static_cast<u32>(s.size()))); if (pick(2)) s.erase(s.begin() + at); else s.insert(s.begin() + at, static_cast<char>(pick(256))); }
        if (pick(2)) s = parts[pick(20)] + s;
        if (pick(2)) s += parts[pick(20)];
        const auto f = look_at(d.table, s);
        ++kinds[static_cast<int>(f.is)];
        CHECK(!f.sentence.empty() && f.sentence.size() < 200);
        if (f.is == Is::Car) CHECK(f.sentence.ends_with("Cars are not in Ace yet."));
        if (f.is == Is::Outfit) CHECK(f.outfit == good || f.outfit.garments.size() <= 60);
        CHECK((f.is == Is::Npc) == (!f.npcs.empty() && !f.npcs[0].pieces.empty()));
    }
    for (const char* part : {"SG2-L-", "SGBODY1-", "SGV2-", "S", "0", " ", "SGBODY1-452ea98b.", "\xEF\xBC\x8D"}) { std::string s; while (s.size() < 3'000'000) s += part; CHECK(!look_at(d.table, s).sentence.empty()); }
    std::printf("attack_test: %d outfits planned, %d new pieces, %d bodies; texts: %d nothing, %d outfit, %d body, %d car, %d hash, %d other, %d broken; %d checks, %d failed\n", went, on, bodies, kinds[0], kinds[1], kinds[2], kinds[3], kinds[4], kinds[5], kinds[6], g_checks, g_failed);
    return g_failed ? 1 : 0;
}

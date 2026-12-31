// The rules one by one, on made-up characters.
//   share_test.exe ace-hash.bin ace-items.bin
#include "npc_codes.hpp"
#include "common.hpp"
#include "../src/internal.hpp"
#include <chrono>

namespace {
codes::Outfit code_of(Who who, const KitList& l) { codes::Outfit o{to_codes(who), kPlainOutfit, 0, {}}; for (Kit k : l) o.garments.push_back({k.id, k.state}); return o; }
const KitList& worn(const State& s) { return s.find(swap::kWornRecord)->kits; }
bool in(const KitList& l, u32 k) { return detail::holds(l, k); }
bool says(const std::vector<std::string>& l, std::string_view s) { return std::any_of(l.begin(), l.end(), [&](auto& x) { return x.find(s) != std::string::npos; }); }

// clothes of the item list for one character, one for each wardrobe slot
KitList clothes(const Data& d, Who who, std::size_t n, hash::Need need)
{
    KitList l;
    std::vector<u32> slots;
    for (u32 i = 0; i < d.index.size() && l.size() < n; ++i) {
        const u32 k = d.index.at(i).id;
        const u32 slot = detail::slot_of(detail::garment(k));
        if ((need == hash::Need::No) != (slot != 0) || detail::holds(slots, slot)) continue;
        if (hash::place_need(&d.index, d.table, who, k) != need || detail::kind_of(d.lists, who, k, {}) != detail::Kind::Clothes) continue;
        if (d.index.at(i).label == items::Label::cannot || hash::worn_place(&d.index, d.table, k) >= 0) continue; // hats, glasses and headphones have a case of their own
        const auto p = plan_outfit(d.lists, character(who, {}), code_of(who, {{k, swap::kBaseState}}));
        if (p.can != Can::Yes) continue;
        l.push_back({k});
        if (slot) slots.push_back(slot);
    }
    return l;
}
} // namespace

// The lines of Kerosene's saved NPCs, whole, several, cut and damaged
static void npc_codes(const Data& d)
{
    const std::string a = kNpcHostess, b = kNpcTourist;
    const auto one = read_npcs(a), two = read_npcs(b);
    CHECK(one.size() == 1 && one[0].number == "22" && one[0].model == "0x08DF843E0D78A193" && one[0].pieces.size() == 34 && !one[0].unreadable);
    CHECK(two.size() == 1 && two[0].number == "90" && two[0].model == "csc_mlm_dlvr2_f_00" && two[0].pieces.size() == 26 && !two[0].unreadable);
    CHECK(one[0].pieces.front() == 0x1b5cb616 && one[0].pieces.back() == 0xd43cf37d && two[0].pieces.front() == 0x098bb855 && two[0].pieces.back() == 0x12040710);
    const auto f = look_at(d.table, a);
    CHECK(f.is == Is::Npc && f.npcs.size() == 1 && f.sentence == "NPC code, 34 pieces." && !f.usable());
    for (const char* between : {"\n", "\r\n", " ", "", "  \n\n", " and this one: ", "\n**"}) { // the box makes one line of several
        const auto both = read_npcs("look:\n" + a + between + b + "\n");
        CHECK(both.size() == 2 && both[0].pieces == one[0].pieces && both[1].pieces == two[0].pieces && both[1].model == two[0].model);
    }
    std::string low = a;
    for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    CHECK(read_npcs(low)[0].pieces == one[0].pieces);
    CHECK(read_npcs("`" + a + "`")[0].pieces == one[0].pieces && read_npcs("`" + a + "` try it")[0].pieces.size() == 34);
    CHECK(read_npcs(a.substr(7))[0].pieces == one[0].pieces);               // without "npc.22="
    CHECK(read_npcs(a.substr(0, a.size() - 3))[0].pieces.size() == 33 && read_npcs(a.substr(0, a.size() - 3))[0].unreadable == 1); // cut: not guessed
    CHECK(read_npcs("npc.1=x|look:1,=1234567:1,=123456789:12345678,=XYZ,=,=:,=00000000:12345678,=12345678:12345678,=12345678:12345678")[0].pieces == std::vector<std::uint32_t>{0x12345678});
    for (const char* no : {"", "npc.", "npc.=", "npc.5", "npc.x=1", "hello, =world:one", "SG2-L-abc", "0x809A989F 1b5cb616"}) CHECK(read_npcs(no).empty());
    CHECK(look_at(d.table, "npc.5=csc_x|look:1").is == Is::Broken && look_at(d.table, "npc.5=").is != Is::Npc);
    std::string many, long_one = "npc.1=a_b|look:1";
    for (int i = 0; i < 100; ++i) many += "npc." + std::to_string(i) + "=abc|look:1,=12345678:12345678\n";
    for (int i = 0; i < 5000; ++i) { char t[32]; std::snprintf(t, sizeof t, ",=%08X:12345678", 0x1000 + i); long_one += t; }
    CHECK(read_npcs(many).size() == kMaxNpcCodes && read_npcs(long_one)[0].pieces.size() == kMaxNpcPieces);
    for (std::size_t n = 0; n <= a.size(); ++n) (void)read_npcs(std::string_view(a).substr(0, n)); // no end is read past
    // hashes and other codes are what they were
    CHECK(look_at(d.table, "0x1b5cb616").is == Is::Hash && look_at(d.table, "SGBODY1-452ea98b.e136982c").is == Is::Body);
}

int main(int argc, char** argv)
{
    Data d;
    if (!d.open(argc, argv)) return 2;
    npc_codes(d);
    for (const Who who : {Who::Lucia, Who::Jason}) {
        const Who other = who == Who::Lucia ? Who::Jason : Who::Lucia;
        const KitList a = clothes(d, who, 6, hash::Need::No), b = clothes(d, who, 8, hash::Need::Unknown);
        CHECK(a.size() == 6 && b.size() == 8);

        // the whole outfit changes, the look pieces stay
        KitList before{a[0], {own_kits(who)[0].id}, a[1]};
        State now = character(who, before);
        auto p = plan_outfit(d.lists, now, code_of(who, {a[2], a[3], b[0], b[1]}));
        CHECK(p.can == Can::Yes && p.going == 4 && p.taken_off.size() == 2);
        CHECK(!in(worn(p.change.after), a[0].id) && !in(worn(p.change.after), a[1].id) && in(worn(p.change.after), before[1].id) && worn(p.change.after).size() == 5);
        CHECK(p.change.needed == 2 && p.change.store.size() == 2 && p.change.store[0].place == 11 && p.change.store[1].place == 10);
        CHECK(p.change.load.size() == 4 && p.change.hold.size() == 2);
        CHECK(p.kept.size() == 2);
        CHECK(p.change.before == now && p.change.records.size() == 1);
        for (std::size_t i = 0; i < now.records.size(); ++i) if (now.records[i].slot != swap::kWornRecord) CHECK(now.records[i] == p.change.after.records[i]);
        std::printf("  %s\n", p.preview.c_str());
        for (auto& s : p.lines) std::printf("    %s\n", s.c_str());

        // hash/ alone would leave the old clothes on, and it refuses the one pair that shares a slot
        hash::Order order;
        for (const auto& x : p.pieces) order.custom.push_back(x.entry);
        const auto by_hash = hash::make_plan(d.table, &d.index, now, order);
        CHECK(by_hash.ready() && by_hash.lists.find(swap::kWornRecord) && (in(by_hash.lists.find(swap::kWornRecord)->after, a[0].id) || in(by_hash.lists.find(swap::kWornRecord)->after, a[1].id)));
        u32 undies = 0;
        for (u32 i = 0; i < d.index.size() && !undies; ++i) if (const auto g = detail::garment(d.index.at(i).id); g.bits & detail::kUndies && plan_outfit(d.lists, now, code_of(who, {{g.id}})).can == Can::Yes) undies = g.id;
        const auto pair = plan_outfit(d.lists, now, code_of(who, {{0x5d61ba5b}, {undies}}));
        if (who == Who::Lucia) {
            CHECK(pair.going == 2);
            CHECK(hash::check_entries(d.table, who, std::vector{pair.pieces[0].entry, pair.pieces[1].entry}) == hash::Error::BadRequest);
        }

        // the same again: already on. Then another one: the two places are used again
        State then = p.change.after;
        const auto same = plan_outfit(d.lists, then, code_of(who, {a[2], a[3], b[0], b[1]}), {.kept = p.kept});
        CHECK(same.can == Can::Nothing && !same.change.any());
        for (std::size_t i = 2; i < 22; ++i) if (!then.places[i]) then.places[i] = 0x66000000u + static_cast<u32>(i);
        const auto full = plan_outfit(d.lists, then, code_of(who, {b[2], b[3], b[4]}), {.kept = p.kept});
        CHECK(full.can == Can::Yes && full.change.store.size() == 2 && full.change.store[0].was == b[0].id && full.change.store[1].was == b[1].id);
        CHECK(full.change.will_not_stay.size() == 1 && full.change.will_not_stay[0] == b[4].id && says(full.lines, "will be gone after the next load"));
        CHECK(!full.pieces[2].stays && full.pieces[2].label == "Can't be saved");
        const auto strange = plan_outfit(d.lists, then, code_of(who, {b[2]}));          // nobody said those two are Ace's
        CHECK(strange.change.store.empty() && strange.change.free.empty() && strange.change.will_not_stay.size() == 1);
        State blind = then;
        blind.records.back().readable = false;                                          // it may use them
        CHECK(plan_outfit(d.lists, blind, code_of(who, {b[2]}), {.kept = p.kept}).change.store.empty());
        then.other_uses = {b[0].id, b[1].id};                                           // the other character wears them
        CHECK(plan_outfit(d.lists, then, code_of(who, {b[2]}), {.kept = p.kept}).change.store.empty());

        // a hat, glasses and headphones: on the person only, never in an outfit or a place, and the sentences say what happens after a load
        KitList hats;
        for (int place : {0, 1, 22}) for (u32 i = 0; i < d.index.size(); ++i) {
            const u32 id = d.index.at(i).id;
            if (hash::worn_place(&d.index, d.table, id) != place || d.index.at(i).label == items::Label::cannot || plan_outfit(d.lists, now, code_of(who, {{id}})).going != 1) continue;
            hats.push_back({id});
            break;
        }
        CHECK(hats.size() == 3);
        State few = now;
        for (std::size_t i = 2; i < 22; ++i) few.places[i] = i == 5 ? 0 : 0x66000000u + static_cast<u32>(i); // room for one piece
        KitList with{b[0]};
        with.insert(with.end(), hats.begin(), hats.end());
        const auto hat = plan_outfit(d.lists, few, code_of(who, with));
        CHECK(hat.can == Can::Yes && hat.going == 4 && hat.change.needed == 1 && hat.change.store.size() == 1 && hat.change.store[0].kit == b[0].id && hat.change.will_not_stay.empty());
        CHECK(hat.change.carry == hats && hat.change.request().carry == hats && hat.change.load.size() == 4 && hat.change.hold.size() == 4 && hat.kept.size() == 1);
        for (Kit h : hats) { CHECK(!in(worn(hat.change.after), h.id) && !detail::holds(hat.change.after.places, h.id)); }
        CHECK(std::count_if(hat.pieces.begin(), hat.pieces.end(), [](auto& x) { return x.again && x.stays && !x.uses_place; }) == 3);
        CHECK(hat.preview.find("3 come off at every load") != std::string::npos && says(hat.lines, "put these on again in the items menu"));
        CHECK(plan_outfit(d.lists, few, code_of(who, {hats[0]})).preview.find("1 comes off at every load") != std::string::npos);
        State has = now;                     // an outfit has the hat already: it stays there
        has.find(swap::kWornRecord)->kits.push_back(hats[0]);
        const auto keeps = plan_outfit(d.lists, has, code_of(who, {hats[0], a[2]}));
        CHECK(keeps.change.carry.empty() && in(worn(keeps.change.after), hats[0].id));
        State elsewhere = now;               // only a saved outfit that is not on has it: it is a new hat all the same
        elsewhere.find(0xfefd631d)->kits.push_back(hats[0]);
        const auto new_one = plan_outfit(d.lists, elsewhere, code_of(who, {hats[0], a[2]}));
        CHECK(new_one.change.carry == KitList{hats[0]} && !in(worn(new_one.change.after), hats[0].id));
        // and out again as a code: only with the pieces that are on the person
        const auto out = export_outfit(d.lists, now, {}, hats);
        CHECK(out.pieces == export_outfit(d.lists, now).pieces + 3 && codes::read_outfit_code(out.code).value().garments.back().item == hats[2].id);
        CHECK(export_outfit(d.lists, has, {}, {hats[0]}).pieces == export_outfit(d.lists, has).pieces); // once

        // refused, each for its reason
        CHECK(plan_outfit(d.lists, now, code_of(other, {a[0]})).can == Can::No);
        CHECK(plan_outfit(d.lists, now, code_of(who, {})).can == Can::No);
        u32 child = 0, car = 0, version = 0;
        for (u32 i = 0; i < d.table.size() && !child; ++i) if (d.table.is_child(d.table.id_at(i))) child = d.table.id_at(i);
        for (u32 i = 0; i < d.index.size() && !car; ++i) if (d.index.at(i).reason == "car_part") car = d.index.at(i).id;
        for (u32 i = 0; i < d.table.size() && !version; ++i) for (u32 s : d.table.versions(d.table.id_at(i))) if (d.table.is_version(s) && !d.table.known(who, s).known && d.index.find(s) < 0) version = s;
        CHECK(child && car && version);
        const u32 slider = codes::body_sliders()[0].steps[0].kit, head = own_kits(who)[0].id;
        p = plan_outfit(d.lists, now, code_of(who, {{child}, {car}, {version}, {slider}, {head}, {0x01020304}, a[2]}));
        const Why want[] = {Why::Child, Why::CarPart, Why::VersionCode, Why::NotClothes, Why::NotClothes, Why::Unknown, Why::None};
        for (std::size_t i = 0; i < 7; ++i) CHECK(p.pieces[i].why == want[i]);
        CHECK(p.going == 1 && p.asking == 1 && p.left_out == 5 && p.lines.size() >= 5);
        { // a head is never clothes, also one that only the item list knows, and not when the player says yes to unknown pieces
            int heads = 0, wrong = 0, others = 0;
            for (u32 i = 0; i < d.index.size(); ++i) if (const auto it = d.index.at(i); it.kind_name == "Heads" && !d.table.is_child(it.id)) {
                const auto y = plan_outfit(d.lists, now, code_of(who, {{it.id}, a[2]}), {.unknown_too = true});
                ++heads, wrong += y.going != 1 || y.asking || in(worn(y.change.after), it.id), others += y.pieces[0].why != Why::NotClothes && y.pieces[0].why != Why::BadVersion;
            }
            std::printf("  %d heads in a code, %d go on\n", heads, wrong);
            CHECK(heads > 2000 && !wrong && !others);
        }
        const auto bare = plan_outfit(d.lists, now, code_of(who, {{0x4916b136}, {0x6c3fb0d3}, {0x87f58d72}, {0xc8452b46}, a[2]}), {.unknown_too = true}); // the bare body, also when the player says yes to unknown pieces
        CHECK(bare.left_out == 4 && bare.going == 1 && std::count_if(bare.pieces.begin(), bare.pieces.end(), [](auto& x) { return x.why == Why::BareBody; }) == 4);
        std::printf("  %s\n", p.preview.c_str());
        for (auto& s : p.lines) std::printf("    %s\n", s.c_str());
        p = plan_outfit(d.lists, now, code_of(who, {{0x01020304}, a[2], {child}}), {.unknown_too = true});
        CHECK(p.going == 2 && in(worn(p.change.after), 0x01020304) && !in(worn(p.change.after), child));
        const auto k = hash::check_entries(d.table, who, std::vector{p.pieces[0].entry, p.pieces[1].entry});
        CHECK(k == hash::Error::None);       // the entries are what hash:: wants
        // the unknown piece is on now. It is clothing because the kept list says so, and it goes into a code and off again
        CHECK(export_outfit(d.lists, p.change.after, p.kept).pieces == 2 && export_outfit(d.lists, p.change.after).pieces == 1);
        CHECK(!in(worn(plan_outfit(d.lists, p.change.after, code_of(who, {a[3]}), {.kept = p.kept}).change.after), 0x01020304));

        // a child piece that is worn already never gets into a code, whatever the kept list says
        const std::vector<hash::Remembered> lie{{child, hash::Part::Piece, 0, false}};
        CHECK(export_outfit(d.lists, character(who, {{child}, a[0]}), lie).pieces == 1);
        // a saved outfit is on: that one is exported, and it stays as it is on import
        State saved = character(who, {a[0]}, {a[1], a[2]});
        saved.active = 0xfefd631d;
        const auto x = export_outfit(d.lists, saved);
        CHECK(x.done && codes::read_outfit_code(x.code).value() == code_of(who, {a[1], a[2]}));
        p = plan_outfit(d.lists, saved, code_of(who, {a[3]}));
        CHECK(p.change.after.active == swap::kWornRecord && p.change.after.find(0xfefd631d)->kits == saved.find(0xfefd631d)->kits);
        const auto goes_off = [&](const State& s) { return says(plan_outfit(d.lists, s, code_of(who, {a[3]})).lines, "that only that outfit has go off"); };
        CHECK(!goes_off(saved));
        saved.find(0xfefd631d)->kits.push_back({own_kits(who)[0].id}); // a piece of the look as well: that stays
        CHECK(!goes_off(saved));
        for (const u32 only : {0xfcd6d91bu, 0xeb10ff11u, 0xab404a14u}) if (d.index.find(only) >= 0) { // a real save: make-up and nails only the saved outfit has
            State more = saved;
            more.find(0xfefd631d)->kits.push_back({only});
            CHECK(goes_off(more));
            more.find(swap::kWornRecord)->kits.push_back({only}); // the other outfit has it too
            CHECK(!goes_off(more));
        }
        // lists that can't be read, or no face
        State bad = now; bad.find(swap::kWornRecord)->readable = false;
        CHECK(plan_outfit(d.lists, bad, code_of(who, {a[2]})).can == Can::No && !export_outfit(d.lists, bad).done);
        bad = now; bad.records.erase(bad.records.begin(), bad.records.begin() + 3);
        CHECK(plan_outfit(d.lists, bad, code_of(who, {a[2]})).can == Can::No && plan_body(d.lists, bad, {}).can == Can::No && !read_sliders(bad).known);

        // ---- sliders
        const auto sliders = codes::body_sliders();
        now = character(who, before);
        CHECK(!export_body(now).done && plan_body_reset(d.lists, now).can == Can::Nothing);
        const Sliders none = read_sliders(now);
        for (std::size_t i = 0; i < sliders.size(); ++i) {
            const auto& s = sliders[i];
            CHECK(none.shape.kit(i) == 0 && (none.step[i] < 0 ? true : s.steps[static_cast<std::size_t>(none.step[i])].tenths == 0));
            State step = now;
            for (int n = 0; n < static_cast<int>(s.steps.size()); ++n) {
                const auto q = plan_slider(d.lists, step, i, n);
                CHECK(q.can == (s.steps[static_cast<std::size_t>(n)].tenths || n ? Can::Yes : Can::Nothing));
                if (q.can == Can::Yes) step = q.change.after;
                CHECK(read_sliders(step).step[i] == n && read_sliders(step).same_everywhere);
                for (auto& r : q.change.records) CHECK(r.slot != swap::kWornRecord && r.slot != 0xfefd631d);
            }
            CHECK(plan_slider(d.lists, step, i, kNeutral).change.after.records == now.records); // neutral: as it was
        }
        CHECK(plan_slider(d.lists, now, 35, 0).can == Can::No && plan_slider(d.lists, now, 0, 21).can == Can::No && plan_slider(d.lists, now, 0, -2).can == Can::No);
        for (const char* text : {"SGBODY1-452ea98b", "SGBODY1-452ea98b.e136982c", "SGBODY1-e3a5b95a.a5ae809c.73064183"}) {
            const auto f = look_at(d.table, text);
            CHECK(f.is == Is::Body);
            const auto q = plan_body(d.lists, now, f.body);
            CHECK(q.can == Can::Yes && q.change.records.size() == 3 && export_body(q.change.after).code == text);
            CHECK(plan_body_reset(d.lists, q.change.after).change.after.records == now.records);
            std::printf("  %s %s\n", q.preview.c_str(), q.lines.empty() ? "" : q.lines[0].c_str());
        }
        CHECK(plan_body(d.lists, now, look_at(d.table, "SGBODY1-22fa097d").body).can == Can::Nothing); // Muscle: neck 0.0
        std::printf("  %s\n", plan_slider(d.lists, now, 0, 3).preview.c_str());

        // hash/ can't carry a slider: no part takes the piece
        for (const auto& s : sliders) for (const auto& t : s.steps) for (int part = 0; part < 9; ++part) {
            CHECK(d.table.verdict(who, static_cast<hash::Part>(part), t.kit) != hash::Verdict::Ok);
            CHECK(d.index.at(static_cast<u32>(d.index.find(t.kit))).loaded);
        }

        // how long it takes, with a big save's worth of lists
        State big = now;
        for (u32 i = 0; i < 26; ++i) big.records.push_back({0x70000000 + i, KitList(60, Kit{0x71000000 + i})});
        for (u32 i = 0; i < 1500; ++i) big.other_uses.push_back(0x72000000 + i);
        const auto time = [](auto&& f) { double best = 1e9; for (int i = 0; i < 50; ++i) { const auto t = std::chrono::steady_clock::now(); f(); best = std::min(best, std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t).count()); } return best; };
        KitList lot = a; lot.insert(lot.end(), b.begin(), b.end());
        codes::BodyShape all;
        for (const auto& s : sliders) CHECK(all.set(s.layer, s.steps.back().kit) == codes::Error::none);
        const double t1 = time([&] { (void)plan_outfit(d.lists, big, code_of(who, lot)); }), t2 = time([&] { (void)plan_body(d.lists, big, all); }), t3 = time([&] { (void)export_outfit(d.lists, big); });
        const std::string text = export_outfit(d.lists, character(who, lot)).code;
        const double t4 = time([&] { (void)look_at(d.table, "look at this\n" + text + "\nnice, isn't it?"); });
        std::printf("  outfit %.0f us, body %.0f us, export %.0f us, reading a code %.0f us\n", t1, t2, t3, t4);
#ifndef __SANITIZE_ADDRESS__
        CHECK(t1 < 1000 && t2 < 1000 && t3 < 1000 && t4 < 1000);
#endif
    }
    // texts
    for (const char* t : {"", "  \n", "hello there", "0x809A989F", "SG2-L-", "SGBODY1-", "SGV2-abc", "SGP3-abc", "SGBODY1-00000000", "SG9-L-ABCDEFGH"}) std::printf("  [%s] %s\n", t, look_at(d.table, t).sentence.c_str());
    for (int w = 1; w <= static_cast<int>(Why::BareBody); ++w) for (int n : {1, 2}) CHECK(!why_sentence(static_cast<Why>(w), n, Who::Lucia).empty());
    hash::Table empty;
    const share::Lists nothing{empty, nullptr};
    CHECK(plan_outfit(nothing, character(Who::Lucia, {}), code_of(Who::Lucia, {{1}})).can == Can::No && !export_outfit(nothing, character(Who::Lucia, {{1}})).done);
    std::printf("share_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}

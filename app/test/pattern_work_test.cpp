// The game side of the page Patterns with the real Session, the real maker and the real lists on the maker's pretend game.
//   pattern_work_test <empty folder> <folder with the .bin files> [part]
#include "work_rig.hpp"

#include <windows.h>

namespace {
void put_on() // every piece: the count is said first, it goes on, stays after a restart, and Undo is exact
{
    for (const Who x : kBoth) {
        const Clothes c = clothes(x);
        for (const auto& [what, l] : {std::pair{"vest", c.vest}, {"gloves", c.gloves}, {"pants", c.pants}, {"color", c.color}}) {
            Desk d(x);
            const std::string t = std::string(name(x)) + ", " + what, before = outside(d.g);
            const int free = free_now(d.g);
            expect(d.w->why_not(x, l).empty(), t + ": it may be tried: " + d.w->why_not(x, l));
            const auto n = d.count(l);
            expect(n.ok && n.more == 1 && n.text == "This uses 1 storage place. " + std::to_string(free) + " are free.", t + ": counted first: " + n.text);
            expect(outside(d.g) == before, t + ": and counting changes nothing");
            const auto r = d.put(l);
            const std::uint32_t id = id_of(l);
            if (!expect(r.how == How::Done && on(d.g, id) && place(d.g, id) >= 0 && free_now(d.g) == free - 1, t + ": on: " + r.text + d.tail())) continue;
            expect(d.mine().size() == 1 && d.mine()[0].look == l && d.mine()[0].who == x && d.mine()[0].id == id, t + ": it is in My patterns");
            expect(d.w->made(id) == l, t + ": Ace knows what it was made from");
            ace::Item card;
            card.name = "Piece";
            card.hash = id;
            d.w->name_made(id, card);
            expect(card.hash == 0 && card.name.find(d.w->look_name(l)) != std::string::npos, t + ": its card on Wearing: " + card.name);
            const auto again = d.put(l);
            expect(again.how == How::Failed && again.text == "It is on already.", t + ": twice: " + again.text);
            const Saved with = d.save();
            for (const bool restart : {false, true}) {
                d.load(with, restart);
                expect(on(d.g, id) && d.s->status().dont_save.empty() && d.w->dont_save().empty(), t + ": on after a load: " + d.w->dont_save() + d.tail());
                expect(d.w->made(id) == l && d.mine().size() == 1, t + ": and known");
            }
            const auto u = d.all(d.w->undo(d.sw));
            expect(u.how == How::Done && !on(d.g, id) && outside(d.g) == before, t + ": Undo is exact: " + u.text + "\n" + before + "\n---\n" + outside(d.g) + d.tail());
            expect(d.mine().size() == 1, t + ": it stays in My patterns");
            d.clean(t);
        }
    }
}
void change_again() // another pattern on the same piece: one place, not two. Then the piece as it was
{
    for (const Who x : kBoth) {
        Desk d(x);
        const std::string t = name(x), before = outside(d.g);
        const int free = free_now(d.g);
        expect(d.put(d.c.vest).how == How::Done, t + ": first look" + d.tail());
        for (int i = 0; i < 3; ++i) {
            const NewLook& next = i % 2 ? d.c.vest : d.c.vest_other;
            const auto r = d.put(next);
            expect(r.how == How::Done && on(d.g, id_of(next)) && free_now(d.g) == free - 1, t + ": change " + std::to_string(i + 1) + " uses no second place: " + r.text + " " + std::to_string(free_now(d.g)) + " of " + std::to_string(free) + d.tail());
        }
        expect(d.mine().size() == 2 && d.mine()[0].look == d.c.vest_other, t + ": the newest first, none twice");
        const auto back = d.all(d.w->undo(d.sw));
        expect(back.how == How::Done && on(d.g, id_of(d.c.vest)) && !on(d.g, id_of(d.c.vest_other)), t + ": Undo brings the look from before: " + back.text + d.tail());
        const auto own = d.all(d.w->order(x, {PatternOrder::Do::own_look, d.c.vest}));
        expect(own.how == How::Done && on(d.g, d.c.vest.original) && !on(d.g, id_of(d.c.vest)) && place(d.g, id_of(d.c.vest)) < 0, t + ": its own look: " + own.text + d.tail());
        const auto twice = d.w->order(x, {PatternOrder::Do::own_look, d.c.vest});
        expect(twice.how == How::Failed, t + ": and only once: " + twice.text);
        std::string said;
        for (int i = 0; i < 6 && outside(d.g) != before; ++i) said += "\n   " + d.all(d.w->undo(d.sw)).text;
        expect(outside(d.g) == before, t + ": with Undo back to the exact start:" + said);
        d.clean(t);
    }
}
// The piece has a storage place itself, as when Ace put it on: it comes off first, and the new look takes its place
void own_place()
{
    Desk d(Who::lucia);
    const std::uint32_t piece = d.c.vest.original, id = id_of(d.c.vest);
    expect(d.all(d.w->put_on(d.sw, {d.s->pick(d.sw, piece)})).how == How::Done && on(d.g, piece) && place(d.g, piece) >= 0, "the piece is on and has a place" + d.tail());
    fill(d.g, 0);
    d.run(2'000);
    const std::string with = outside(d.g);
    const auto n = d.count(d.c.vest);
    expect(n.ok && !n.more && n.text == "This uses the storage place of the piece that is on now.", "counted: " + n.text);
    const Saved save = d.save();
    const auto r = d.put(d.c.vest);
    expect(r.how == How::Done && on(d.g, id) && !on(d.g, piece) && place(d.g, id) >= 0 && place(d.g, piece) < 0 && d.mine().size() == 1, "the look took its place: " + r.text + d.tail());
    for (int i = 0; i < 2; ++i) (void)d.all(d.w->undo(d.sw));
    expect(outside(d.g) == with, "two Undos, and the piece is back exactly" + d.tail());
    // the game does not take the new piece: the old one goes on again. Another pattern: the first one is known to the game already
    d.g.add_fault = World::Fault::SayNo;
    auto bad = d.w->order(Who::lucia, {.look = d.c.vest_other});
    expect(bad.how == How::Working, "it begins: " + bad.text);
    for (int i = 0; i < 3'000 && d.w->busy() && d.w->reply().how == How::Working; ++i) { if (on(d.g, piece) == false && !d.s->busy() && place(d.g, piece) < 0 && i > 200) d.g.add_fault = World::Fault::None; d.step(); }
    d.g.add_fault = World::Fault::None;
    bad = d.all(bad);
    expect(bad.how == How::Failed && on(d.g, piece) && !on(d.g, id_of(d.c.vest_other)) && d.mine().size() == 1, "it fails, and the piece is on again: " + bad.text + d.tail());
    // loads at every moment of it
    d.load(save, false);
    const std::string saved = outside(d.g);
    for (int at = 1; at < 60; at += 4) {
        (void)d.w->order(Who::lucia, {.look = d.c.vest});
        for (int i = 0; i < at && d.w->busy(); ++i) d.step();
        if (!d.w->busy()) break;
        d.g.load(save, false);
        const auto l = d.all(d.w->reply());
        d.run(20'000);
        expect(l.how == How::Failed && outside(d.g) == saved && d.w->dont_save().empty(), "a load after " + std::to_string(at * 100) + " ms: " + l.text + d.tail());
    }
    // its own look gives the place back to the piece. Undo of that is not possible, and says what is
    d.load(save, false);
    expect(d.put(d.c.vest).how == How::Done && d.all(d.w->order(Who::lucia, {PatternOrder::Do::own_look, d.c.vest})).how == How::Done && on(d.g, piece), "its own look again" + d.tail());
    const auto one = d.all(d.w->undo(d.sw)), two = d.all(d.w->undo(d.sw)); // no place was free, so it was two steps
    expect(one.how == How::Done && two.how == How::Done && on(d.g, id), "two Undos bring the look back: " + one.text + " " + two.text + d.tail());
    d.clean("own place");
}
// "Own look" (or an outfit code) with free places: one step, and the piece itself has a storage place from then on. The game keeps no second copy of
// it, so Undo has to take it off before it can make the look again. One press all the same, and exact
void undo_own_look()
{
    for (const Who x : kBoth) for (const NewLook Clothes::*which : {&Clothes::vest, &Clothes::gloves, &Clothes::pants}) {
        const NewLook l = clothes(x).*which;
        Desk e(x);
        const std::uint32_t piece = l.original, id = id_of(l);
        const std::string t = std::string(name(x)) + ", " + std::to_string(id) + ": ", bare = outside(e.g);
        expect(e.put(l).how == How::Done, t + "the look is on" + e.tail());
        const std::string look = outside(e.g);
        const int free = free_now(e.g);
        expect(e.all(e.w->order(x, {PatternOrder::Do::own_look, l})).how == How::Done && on(e.g, piece), t + "its own look" + e.tail());
        if (place(e.g, piece) < 0) { std::printf("     %sthe piece needs no place\n", t.c_str()); continue; }
        const std::string own = outside_but_versions(e.g);
        const Saved save = e.save();
        // the game refuses the new piece: what was on is on again. With complete_clothes it still knows the one from before
        if (complete_clothes) while (e.g.listed(id).id) e.g.let_go(id);
        e.g.add_fault = World::Fault::SayNo;
        auto bad = e.w->undo(e.sw);
        for (int i = 0; i < 3'000 && e.w->busy() && e.w->reply().how == How::Working; ++i) { if (!on(e.g, piece) && !e.s->busy() && place(e.g, piece) < 0 && i > 200) e.g.add_fault = World::Fault::None; e.step(); }
        e.g.add_fault = World::Fault::None;
        bad = e.all(bad);
        expect(bad.how == How::Failed && outside_but_versions(e.g) == own, t + "it can't be made, and the piece is on again: " + bad.text + e.tail());
        const auto u = e.all(e.w->undo(e.sw));
        expect(u.how == How::Done && outside(e.g) == look && on(e.g, id) && !on(e.g, piece) && free_now(e.g) == free, t + "one Undo brings the look back, exactly: " + u.text + e.tail());
        const auto first = e.all(e.w->undo(e.sw));
        expect(first.how == How::Done && outside(e.g) == bare && !e.s->status().can_undo, t + "and the next one the very first look: " + first.text + e.tail());
        // after a restart too, and with a load at every moment of it
        e.load(save, true);
        expect(on(e.g, piece) && place(e.g, piece) >= 0 && !on(e.g, id) && e.s->status().can_undo, t + "the save, and Ace knows its look" + e.tail());
        const std::string loaded = outside(e.g); // after a start the game has the piece from its place, not from its list
        for (int at = 1; at < 60; at += 7) {
            (void)e.w->undo(e.sw);
            for (int i = 0; i < at && e.w->busy(); ++i) e.step();
            if (!e.w->busy() || e.w->reply().how == How::Done) break; // done before the load
            e.g.load(save, false);
            const auto stopped = e.all(e.w->reply());
            e.run(20'000);
            expect(stopped.how == How::Failed && (outside_but_versions(e.g) == own || outside(e.g) == loaded) && e.w->dont_save().empty() && e.s->status().dont_save.empty(), t + "a load after " + std::to_string(at * 100) + " ms: " + stopped.text + e.tail());
        }
        e.load(save, true);
        const auto later = e.all(e.w->undo(e.sw));
        expect(later.how == How::Done && outside(e.g) == look, t + "Undo after a restart: " + later.text + e.tail());
        // a saved outfit holds the piece too: its place does not get free, so Undo says no, and nothing is different
        e.load(save, false);
        constexpr std::uint32_t kSaved = 0xfefd631d;
        auto& kept = e.g.chars[static_cast<int>(e.sw)].records[kSaved];
        const auto was = kept;
        kept.push_back({piece});
        e.run(3'000);
        const std::string both = outside(e.g);
        const auto no = e.all(e.w->undo(e.sw));
        expect(no.how == How::Failed ? outside(e.g) == both && no.text == "Undo can't bring your own look back. The piece itself keeps its storage place: another outfit uses it, or it was there before. What was on is on again." : outside(e.g) != both && on(e.g, id), t + "a saved outfit needs the place: " + no.text + e.tail());
        kept = was;
        e.clean(t);
    }
}
void full_places()
{
    for (const Who x : kBoth) {
        Desk d(x);
        const std::string t = name(x);
        fill(d.g, 1);
        d.run(2'000);
        const std::string before = outside(d.g);
        expect(d.put(d.c.vest).how == How::Done && free_now(d.g) == 0, t + ": the last place" + d.tail());
        const auto same = d.count(d.c.vest_other), other = d.count(d.c.gloves);
        expect(same.ok && same.more == 0 && same.text == "This uses the storage place of the look that is on now.", t + ": another look takes the same place: " + same.text);
        expect(!other.ok && other.more == 1 && !other.text.empty(), t + ": another piece has none: " + other.text);
        const std::string now = outside(d.g);
        const auto no = d.put(d.c.gloves);
        expect(no.how == How::Failed && outside(d.g) == now && d.mine().size() == 1, t + ": it says no and changes nothing: " + no.text);
        const auto yes = d.put(d.c.vest_other);
        expect(yes.how == How::Done && on(d.g, id_of(d.c.vest_other)), t + ": the other look is on: " + yes.text + d.tail());
        for (int i = 0; i < 4 && outside(d.g) != before; ++i) (void)d.all(d.w->undo(d.sw));
        expect(outside(d.g) == before, t + ": Undo back to the exact start" + d.tail());
        d.clean(t);
    }
}
void load_in_the_middle() // at every tenth of a second of it
{
    for (const Who x : kBoth) {
        Desk d(x);
        const std::string t = name(x);
        const Saved save = d.save();
        d.load(save, false);
        const std::string before = outside(d.g);
        int stopped = 0, ended = 0;
        for (int at = 0; at < 60 && !ended; at += 3) {
            (void)d.w->order(x, {.look = d.c.pants});
            for (int i = 0; i < at && d.w->busy(); ++i) d.step();
            if (!d.w->busy()) { ++ended; break; }
            d.g.load(save, false);
            const auto r = d.all(d.w->reply());
            d.run(20'000);
            stopped += r.how == How::Failed;
            expect(r.how == How::Failed && !on(d.g, id_of(d.c.pants)) && outside(d.g) == before && d.w->dont_save().empty(), t + ": a load after " + std::to_string(at * 100) + " ms: " + r.text + d.tail());
            expect(d.mine().empty(), t + ": and it is not in My patterns");
        }
        expect(stopped > 5, t + ": it was loaded in the middle " + std::to_string(stopped) + " times");
        d.load(save, false);
        expect(d.put(d.c.pants).how == How::Done, t + ": afterwards it works" + d.tail());
        d.clean(t);
    }
}
void my_list() // the file: damaged lines, a code of the other character, and no way to lose it
{
    Desk d(Who::jason);
    expect(d.put(d.c.vest).how == How::Done && d.put(d.c.gloves).how == How::Done, "two looks" + d.tail());
    const fs::path file = d.folder / "ace-my-patterns.txt";
    d.stop();
    const std::string vest = ace::write_look_code(d.c.vest), gloves = ace::write_look_code(d.c.gloves);
    std::string text;
    { std::ifstream f(file, std::ios::binary); text.assign(std::istreambuf_iterator<char>(f), {}); }
    expect(text.find("Jason " + gloves) < text.find("Jason " + vest) && text.find(vest) != std::string::npos, "the newest first, as codes:\n" + text);
    { std::ofstream f(file, std::ios::binary); f << "rubbish\r\nJason " << vest.substr(0, vest.size() - 1) << "\r\nBob " << gloves << "\r\nJason " << gloves << "\nJason " << gloves << "\n\n\xff\xfe\nLucia " << vest << "\r\n" << std::string(100'000, 'x'); }
    d.start(); d.run(20'000);
    const auto mine = d.mine();
    expect(mine.size() >= 2 && mine[0].look == d.c.gloves && mine[1].who == Who::lucia, "good lines are read, damaged ones are not: " + std::to_string(mine.size()));
    expect(!d.w->why_not(Who::lucia, d.c.vest).empty(), "a piece of his in her list says why not: " + d.w->why_not(Who::lucia, d.c.vest));
    const auto gone = d.all(d.w->order(Who::jason, {PatternOrder::Do::forget, d.c.gloves}));
    expect(gone.how == How::Done && on(d.g, id_of(d.c.gloves)), "taken out of the list, and still on: " + gone.text);
    bool there = false;
    for (const auto& m : d.mine()) there = there || m.look == d.c.gloves;
    expect(!there, "it is out");
    d.clean("my list");
    // a file that can't be read is never written over
    d.stop();
    fs::remove(file); fs::create_directories(file);
    d.start(); d.run(5'000);
    expect(d.mine().size() <= 2 && fs::is_directory(file), "the list can't be read: the page goes on without it");
}
void shared_codes()
{
    for (const Who x : kBoth) {
        Desk d(x);
        const Who other = x == Who::jason ? Who::lucia : Who::jason;
        const std::string t = name(x), before = outside(d.g);
        expect(!d.w->check_code(x, "SG1:something") && !d.w->import_code(x, "SG1:something"), t + ": somebody else's code is left to share/");
        const std::string good = ace::write_look_code(d.c.color);
        const auto says = d.w->check_code(x, good);
        expect(says && says->how == ace::Reply::How::done && says->lines.size() >= 2, t + ": a good code: " + (says ? says->text : ""));
        // whole codes whose content is not allowed
        std::vector<std::pair<std::string, std::string>> bad{{"damaged", good.substr(0, good.size() - 2)}, {"other", ace::write_look_code(clothes(other).vest)}};
        const auto code = [](NewLook l) { return ace::write_look_code(l); };
        bad.push_back({"unknown pattern", code({.original = d.c.vest.original, .pattern = 0x12345678})});
        bad.push_back({"unknown piece", code({.original = 0x12345678, .pattern = kPurple})});
        bad.push_back({"unknown palette", code({.original = d.c.color.original, .palette = 0x12345678, .numbers = {1, 2, 3}})});
        NewLook numbers = d.c.color;
        numbers.numbers = {1, 2, 3};
        bad.push_back({"other numbers", code(numbers)});
        bad.push_back({"a color on a pattern", code({.original = d.c.vest.original, .palette = d.c.color.palette, .numbers = d.c.color.numbers})});
        bad.push_back({"a made piece again", code({.original = id_of(d.c.vest), .pattern = kPurple})});
        const std::uint8_t mine = x == Who::jason ? ace::items::kJason : ace::items::kLucia;
        std::uint32_t hat = 0, child = 0, hair = 0, underwear = 0, sheer = 0;
        for (std::uint32_t i = 0; i < lists->index.size(); ++i) {
            const auto it = lists->index.at(i);
            if (lists->table.is_child(it.id)) { child = child ? child : it.id; continue; }
            if (it.who && !(it.who & mine)) continue;
            if (!hat && it.kind_name == "Hats and caps") hat = it.id;
            if (!hair && it.tab == ace::items::Tab::hair) hair = it.id;
            if (const auto p = patterns_.piece(it.id); !underwear && p.underwear && p.no == ace::patterns::No::fine && (x == Who::jason ? p.jason : p.lucia))
                for (std::size_t n = 0; n < patterns_.count(); ++n)
                    if (patterns_.pattern(n).clothing && patterns_.fit(it.id, patterns_.pattern(n).id).no == ace::patterns::No::see_through) { underwear = it.id, sheer = patterns_.pattern(n).id; break; }
        }
        expect(hat && hair && underwear, t + ": there is one of each to try");
        for (const auto& [what, id] : {std::pair{"a hat", hat}, {"a child's piece", child}, {"hair", hair}}) if (id) bad.push_back({what, code({.original = id, .pattern = kPurple})});
        bad.push_back({"a pattern that is not for underwear", code({.original = underwear, .pattern = sheer})});
        if (x == Who::jason) for (std::size_t n = 0; n < patterns_.count(); ++n) if (patterns_.fit(0x052E6D72, patterns_.pattern(n).id).level == ace::patterns::Level::does_not_work) { bad.push_back({"seen not to work", code({.original = 0x052E6D72, .pattern = patterns_.pattern(n).id})}); break; }
        // lace the game itself has on underwear, and lace on swim shorts and a bustier, which are filed under other kinds
        for (const auto& [what, l] : {std::pair{"lace on a G-string", NewLook{.original = 0x02E4BEC3, .pattern = 0x7730659E}}, {"lace on a bra", {.original = 0x02541AE6, .pattern = 0xC107E670}}, {"lace on swim shorts", {.original = 0x00AAD5DB, .pattern = 0x7730659E}}, {"lace on a bustier", {.original = 0x00410E74, .pattern = 0xC107E670}}}) {
            const auto p = patterns_.piece(l.original);
            if (!(x == Who::jason ? p.jason : p.lucia)) continue;
            bad.push_back({what, code(l)});
            expect(p.no != ace::patterns::No::fine || d.w->why_not(x, l).find("may be see-through") != std::string::npos, t + ", " + what + ": " + d.w->why_not(x, l));
        }
        for (const auto& [what, text] : bad) {
            const auto look = d.w->check_code(x, text);
            expect(look && look->how == ace::Reply::How::failed && !look->text.empty(), t + ", " + what + ": it is refused: " + (look ? look->text : "not ours"));
            if (look && x == Who::jason) std::printf("     %s: %s\n", what.c_str(), look->text.c_str());
            const auto go = d.w->import_code(x, text); // also without asking first
            expect(go && go->how == How::Failed && !d.w->busy(), t + ", " + what + ": and does nothing");
        }
        d.run(3'000);
        expect(outside(d.g) == before && d.mine().empty(), t + ": nothing was changed");
        const auto r = d.w->import_code(x, good);
        expect(r && d.all(*r).how == How::Done && on(d.g, id_of(d.c.color)), t + ": the good one goes on" + d.tail());
        d.clean(t);
    }
}
void other_buttons() // the Session's own actions beside a made piece: its place is not lost for ever, and the outfit code has no number of ours
{
    for (const Who x : kBoth) {
        Desk d(x);
        const std::string t = name(x);
        const int free = free_now(d.g);
        expect(d.put(d.c.vest).how == How::Done, t + ": on");
        ace::swap::State now;
        now.records.push_back({ace::swap::kWornRecord, {{id_of(d.c.vest)}, {0x1234}}});
        expect(d.w->with_originals(now) == 1 && now.records[0].kits[0].id == d.c.vest.original && now.records[0].kits[1].id == 0x1234, t + ": a code gets the piece of the game");
        const auto off = d.s->take_off(d.sw, id_of(d.c.vest)); // not through the page, as "Take off all clothes" does it
        expect(off.how != How::Failed, t + ": off: " + off.text);
        d.w->others_changed(d.sw);
        for (int i = 0; i < 3'000 && (d.s->busy() || d.w->settling()); ++i) { if (d.s->reply().how == How::Asking) d.s->answer(true); d.step(); }
        d.run(2'000);
        expect(!on(d.g, id_of(d.c.vest)) && place(d.g, id_of(d.c.vest)) < 0 && free_now(d.g) >= free, t + ": off, and its place is free again: " + std::to_string(free_now(d.g)) + " of " + std::to_string(free) + d.tail());
        const auto u = d.all(d.w->undo(d.sw));
        expect(u.how == How::Done && on(d.g, id_of(d.c.vest)) && place(d.g, id_of(d.c.vest)) >= 0, t + ": Undo makes it again: " + u.text + d.tail());
        d.clean(t);
    }
}
// SAV-1: a made piece was the last thing that was put on, and the first load after a start leaves it off. It is asked for, it goes back on, the save
// after that has it, and Undo is as long as before
void off_after_a_load()
{
    for (const Who x : kBoth) {
        const Clothes c = clothes(x);
        for (const auto& [what, l] : {std::pair{"vest", c.vest}, {"gloves", c.gloves}, {"pants", c.pants}, {"color", c.color}}) for (int how = 0; how < 4; ++how) { // 1: another made piece before. 2: the same piece had another look before. 3: made, taken off, and back with Undo
            Desk d(x);
            const std::string t = std::string(name(x)) + ", " + what + ", " + std::to_string(how);
            const std::uint32_t id = id_of(l);
            if (how == 1) expect(d.put(l == c.vest ? c.gloves : c.vest).how == How::Done, t + ": another piece first" + d.tail());
            if (how == 2) { if (l != c.vest) continue; expect(d.put(c.vest_other).how == How::Done, t + ": another look first" + d.tail()); }
            expect(d.put(l).how == How::Done, t + ": on" + d.tail());
            if (how == 3) expect(d.all(d.w->take_off(d.sw, id)).how == How::Done && !on(d.g, id) && d.all(d.w->undo(d.sw)).how == How::Done && on(d.g, id), t + ": off and on again" + d.tail());
            const Saved good = d.save();
            for (int again = 0; again < 2; ++again) { // the same save can be loaded like that twice
                d.load(d.all_off(good), true);
                expect(!on(d.g, id) && place(d.g, id) >= 0 && d.offer().find("still stored") != std::string::npos, t + ": it is off, and Ace asks: '" + d.offer() + "'" + d.tail());
                expect(d.s->status().dont_save.empty() && d.w->dont_save().empty() && d.s->status().can_undo, t + ": nothing is red, and Undo is there");
            }
            expect(d.s->give_back(d.sw, true).how == How::Done, t + ": yes");
            d.run(20'000);
            expect(on(d.g, id) && d.offer().empty() && d.s->status().news_text.starts_with("Back on: "), t + ": back on: " + d.s->status().news_text + d.tail());
            d.load(d.save(), false);
            expect(on(d.g, id) && place(d.g, id) >= 0 && d.offer().empty() && d.s->status().dont_save.empty(), t + ": the save after it has it" + d.tail());
            const auto u = d.all(d.w->undo(d.sw));
            expect(u.how == How::Done && !on(d.g, id), t + ": Undo takes back this step: " + u.text + d.tail());
            if (how < 2) expect(d.s->status().can_undo == (how == 1), t + ": and no other");
            std::erase_if(d.g.mistakes, [](const std::string& m) { return m.find("without pants") != std::string::npos; }); // the load did that
            d.clean(t);
        }
        // "no" counts, and a look that really was saved without the piece is no loss
        Desk d(x);
        const std::string t = name(x);
        const std::uint32_t id = id_of(c.vest);
        expect(d.put(c.vest).how == How::Done, t + ": the vest" + d.tail());
        const Saved off = d.all_off(d.save());
        d.load(off, true);
        expect(!d.offer().empty() && d.s->give_back(d.sw, false).how == How::Done, t + ": no" + d.tail());
        d.load(off, true);
        expect(d.offer().empty() && !on(d.g, id), t + ": it is not asked again: " + d.offer());
        Desk e(x);
        const Saved plain = e.save();
        expect(e.put(c.vest).how == How::Done && e.all(e.w->take_off(e.sw, id)).how == How::Done, t + ": on and off" + e.tail());
        for (const Saved& s : {e.save(), plain}) { e.load(e.all_off(s), true); expect(e.offer().empty() && !on(e.g, id), t + ": a save without it asks nothing: " + e.offer() + e.tail()); }
    }
}
// SAV-2: while Ace asks "Put it back on?", a "no" of any other button takes nothing away
void question_stays()
{
    for (const Who x : kBoth) for (const bool pants : {false, true}) for (int how = 0; how < 4; ++how) {
        Desk d(x);
        const NewLook l = pants ? d.c.pants : d.c.vest;
        const std::uint32_t id = id_of(l);
        const std::string t = std::string(name(x)) + (pants ? ", pants, " : ", vest, ") + std::to_string(how);
        expect(d.put(l).how == How::Done, t + ": on" + d.tail());
        d.load(d.all_off(d.save()), true);
        expect(!d.offer().empty(), t + ": it asks" + d.tail());
        const std::string before = outside(d.g);
        ace::actions::Reply r;
        if (how == 0) r = d.all(d.w->put_on(d.sw, {d.s->pick(d.sw, id_of(d.c.gloves))})); // a number nobody knows
        if (how == 1) r = d.all(d.w->take_off(d.sw, x == Who::jason ? pretend::kMyShirt : d.c.wears[0])); // Ace did not put it on
        if (how == 2) { d.g.add_fault = World::Fault::SayNo; r = d.put(d.c.gloves); d.g.add_fault = World::Fault::None; } // the game does not take a new piece
        if (how == 3) { d.w->others_changed(d.sw); r = d.all(d.w->order(x, {.look = {.original = 0x12345678, .pattern = kPurple}})); } // another button, and an order that makes no sense
        d.run(10'000);
        expect(r.how == How::Failed, t + ": refused: " + r.text);
        expect(outside(d.g) == before && place(d.g, id) >= 0 && !d.offer().empty(), t + ": the piece keeps its place and its question: " + r.text + " '" + d.offer() + "'" + d.tail());
        if (how == 2) expect(place(d.g, id_of(d.c.gloves)) < 0, t + ": and what this action made is gone");
        expect(d.s->give_back(d.sw, true).how == How::Done, t + ": yes");
        d.run(20'000);
        expect(on(d.g, id) && d.offer().empty() && d.s->status().dont_save.empty(), t + ": back on" + d.tail());
        // after "no" the place is free again as soon as something else has worked
        d.load(d.all_off(d.g.made_saves.front()), true);
        (void)d.s->give_back(d.sw, false);
        expect(d.put(pants ? d.c.vest : d.c.pants).how == How::Done && place(d.g, id) < 0, t + ": after a no it gives its place back" + d.tail());
    }
}
// SAV-4: the files that say what a piece was made from are held by another program at the start, or damaged
void held_files()
{
    const char* files[] = {"ace-made.txt", "ace-made-copy.txt"};
    for (const Who x : kBoth) for (int how = 0; how < 5; ++how) { // held: 0 both, 1 the first, 2 the copy. 3: both until after the next piece. 4: both damaged, and My patterns knows them
        Desk d(x);
        const std::string t = std::string(name(x)) + ", " + std::to_string(how), first = outside(d.g);
        expect(d.put(d.c.vest).how == How::Done && d.put(d.c.vest_other).how == How::Done, t + ": two looks" + d.tail()); // the place of the first one is empty now
        const Saved s = d.save();
        d.stop();
        const auto lines = [&](const char* f) { std::ifstream in(d.folder / f); int n = 0; for (std::string l; std::getline(in, l);) n += l.starts_with("piece"); return n; };
        expect(lines(files[0]) == 2 && lines(files[1]) == 2, t + ": both files know both");
        std::error_code e;
        if (how != 4) fs::remove(d.folder / "ace-my-patterns.txt", e); // without the help of the page
        HANDLE held[2]{INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE};
        for (int i = 0; i < 2; ++i) if (how == 0 || how == 3 || how == i + 1) held[i] = CreateFileW((d.folder / files[i]).c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (how == 4) for (const char* f : files) std::ofstream(d.folder / f, std::ios::trunc) << "x";
        const auto let_go = [&] { for (HANDLE& h : held) if (h != INVALID_HANDLE_VALUE) CloseHandle(std::exchange(h, INVALID_HANDLE_VALUE)); };
        d.start();
        if (how != 3) let_go();
        d.load(s, false);
        const auto r = d.put(d.c.gloves);
        expect(r.how == How::Done, t + ": another piece goes on: " + r.text + d.tail());
        if (how == 3) { let_go(); d.run(10'000); }
        expect(d.w->made(id_of(d.c.vest)) == d.c.vest, t + ": Ace knows what the first look was made from" + d.tail());
        if (how != 4) expect(lines(files[0]) == 3 && lines(files[1]) == 3, t + ": nothing is lost in the files: " + std::to_string(lines(files[0])) + " " + std::to_string(lines(files[1])));
        const auto one = d.all(d.w->undo(d.sw)), two = d.all(d.w->undo(d.sw));
        expect(one.how == How::Done && two.how == How::Done && on(d.g, id_of(d.c.vest)), t + ": two Undos bring the first look back: " + one.text + " " + two.text + d.tail());
        const auto three = d.all(d.w->undo(d.sw));
        expect(three.how == How::Done && outside(d.g) == first, t + ": and the third one the start: " + three.text);
        d.clean(t);
    }
}
void no_list() // a missing or damaged file: the page says so, everything else goes on
{
    const std::string good = std::exchange(list_bytes, {});
    for (const std::string& bytes : {std::string(), good.substr(0, good.size() / 2), std::string(5'000, 'x')}) {
        list_bytes = bytes;
        Desk d(Who::jason);
        expect(!d.w->list() && !d.w->problem().empty() && !d.w->why_not(Who::jason, d.c.vest).empty(), "no list: " + d.w->problem());
        expect(d.w->order(Who::jason, {.look = d.c.vest}).how == How::Failed, "and nothing is made");
        d.clean("no list");
    }
    list_bytes = good;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc < 3) return 2;
    root = argv[1];
    fs::create_directories(root);
    { std::ifstream f(fs::path(argv[2]) / "ace-patterns.bin", std::ios::binary); list_bytes.assign(std::istreambuf_iterator<char>(f), {}); }
    lists = &ace::load_lists(argv[2]);
    if (!lists->index_problem.empty() || patterns_.open(list_bytes.data(), list_bytes.size())) return std::puts("FAILED: the lists can't be read"), 1;
    pieces = std::make_unique<ace::actions::Pieces>(lists->table, &lists->index);
    for (const Who x : kBoth) { const Clothes c = clothes(x); std::printf("     %s: vest %08x, gloves %08x, pants %08x, color of %08x: %08x lent by %08x, %08x lent by %08x\n", name(x), c.vest.original, c.gloves.original, c.pants.original, c.color.original, c.color.palette, c.lender, c.color_other.palette, c.lender_other); if (!c.vest.original || !c.gloves.original || !c.pants.original || !c.color.any() || !c.color_other.any()) return std::puts("FAILED: no pieces to try"), 1; }
    return check::run({{"put-on", put_on}, {"change-again", change_again}, {"own-place", own_place}, {"undo-own-look", undo_own_look}, {"full-places", full_places}, {"load", load_in_the_middle}, {"my-list", my_list}, {"codes", shared_codes}, {"other-buttons", other_buttons}, {"off-after-load", off_after_a_load}, {"question-stays", question_stays}, {"held-files", held_files}, {"no-list", no_list}}, argc > 3 ? argv[3] : "");
}

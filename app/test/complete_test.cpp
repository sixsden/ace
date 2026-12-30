// complete_clothes = on, from a button to a save: the Session, the page Patterns and the lists on the maker's pretend game. A jacket whose hide masks
// are only in its templates goes on, is saved, comes back after a load and after a start without Ace, and Undo takes it off again.
//   complete_test <empty folder> <folder with the .bin files> [part]
#include "work_rig.hpp"

#include "coats.hpp"
#include "text.hpp"

namespace {
using Sw = ace::swap::Who;
Who other_of(Who w) { return w == Who::jason ? Who::lucia : Who::jason; }

struct Wear { std::uint32_t jacket = 0, watch = 0; };
NewLook look_on(std::uint32_t kit, std::uint32_t pattern) { return {.original = kit, .pattern = pattern}; }
std::uint32_t pattern_for(std::uint32_t kit) { return covers(kit, kPurple) ? kPurple : kOtherPurple; }
std::uint32_t find(Who who, std::string_view kind) // the first one of the list that somebody Ace may ask for wears
{
    const auto mask = who == Who::jason ? ace::items::kJason : ace::items::kLucia;
    for (std::uint32_t i = 0; i < lists->index.size(); ++i) {
        const auto x = lists->index.at(i);
        if (x.tab != ace::items::Tab::clothing || x.kind_name != kind || x.who != mask || !x.slot || x.probably || lists->table.is_child(x.id)) continue;
        for (std::uint32_t n = 0; n < x.carrier_count; ++n) if (pieces->to_ask(lists->index.carrier(i, n).model, x)) return x.id;
    }
    return 0;
}
Wear wear_of(Who who)
{
    static const Wear his{coats::kJacket, find(Who::jason, "Watches")}, hers{find(Who::lucia, "Jackets and coats"), find(Who::lucia, "Watches")};
    return who == Who::jason ? his : hers;
}
void with_coats(World& g) // both characters' pieces, in the data of people who wear them. The templates are there all the time
{
    std::uint32_t n = 0;
    for (const Who who : kBoth) for (const std::uint32_t id : {wear_of(who).jacket, wear_of(who).watch}) {
        ++n;
        const std::uint32_t near_id = id == coats::kJacket ? coats::kNear : 0x62001000 + n, far_id = id == coats::kJacket ? coats::kFar : 0x62002000 + n;
        coats::chain(g, id, near_id, far_id, 0x9a000000 + n, n * 0x100);
        g.resident.insert(near_id); g.resident.insert(far_id);
        const auto row = static_cast<std::uint32_t>(lists->index.find(id));
        const auto x = lists->index.at(row);
        for (std::uint32_t c = 0; c < x.carrier_count; ++c) {
            const auto a = lists->index.carrier(row, c);
            if (pieces->to_ask(a.model, x)) { auto& o = g.models[a.model]; o.push_back({a.outfit ? a.outfit : 0xA000 + n, {id}}); }
        }
    }
    for (const Who who : kBoth) { const auto l = look_on(wear_of(who).jacket, pattern_for(wear_of(who).jacket)); g.may_make({l.original, id_of(l), l.pattern, 0, {}, true, 0}); }
    { Saved start = g.save(); g.load(start, true); } // with these templates loaded
}
struct Try : Desk {
    explicit Try(Who x) : Desk(x, with_coats) { run(5'000); }
    Wear mine() const { return wear_of(who); }
    ace::actions::Reply wear(std::uint32_t kit) { return all(w->put_on(sw, {s->pick(sw, kit)})); }
    ace::actions::Reply back() { return all(w->undo(sw)); }
    bool said(const std::string& t) const { return std::any_of(log.begin(), log.end(), [&](auto& l) { return l.find(t) != std::string::npos; }); }
    pretend::Def in(const Saved& x, std::uint32_t id, std::optional<Sw> c = {}) const { for (const auto& p : x.places[static_cast<int>(c.value_or(sw))]) if (p.id == id) return coats::in_order(p); return {}; }
    pretend::Def full(std::uint32_t id) const { return coats::in_order(g.seen(id)); }
    void play(Who x) { who = x; sw = ace::to_swap(x); g.who = sw; run(4'000); }
};
std::string label(Who who, const std::string& t) { return std::string(name(who)) + ": " + t; }

bool gaps(Try& d, std::uint32_t kit) // what the cards go by
{
    d.run(15'000);
    const auto& all = d.s->wearing(d.sw).pieces;
    const auto p = std::find_if(all.begin(), all.end(), [&](const ace::actions::Piece& x) { return x.kit.id == kit; });
    expect(p != all.end(), "the page Wearing has it");
    return p != all.end() && p->gaps;
}
void on_save_undo()
{
    for (const Who who : kBoth) {
        Try d(who);
        const std::string start = outside(d.g);
        const Wear m = d.mine();
        expect(m.jacket && m.watch, label(who, "pieces to try"));
        const auto r = d.wear(m.jacket);
        expect(r.how == How::Done && on(d.g, m.jacket) && place(d.g, m.jacket) >= 0, label(who, "the jacket goes on: ") + r.text + d.tail());
        expect(d.said("stored " + ace::maker::hex(m.jacket)) && d.said("with all its lists: added hide masks in ") && d.said("hide masks in 4 of 5 states, links in 5 of 5 states: complete"), label(who, "the log says that it is complete") + d.tail());
        const Saved one = d.save();
        expect(d.in(one, m.jacket) == d.full(m.jacket), label(who, "the save has everything"));
        expect(!gaps(d, m.jacket), label(who, "the page Wearing knows that the stored copy is complete"));
        const std::string with_one = outside(d.g);
        expect(d.wear(m.watch).how == How::Done && on(d.g, m.jacket) && on(d.g, m.watch), label(who, "a second piece") + d.tail());
        const Saved two = d.save();
        expect(d.in(two, m.jacket) == d.full(m.jacket) && d.in(two, m.watch) == d.full(m.watch), label(who, "both are complete in the save"));
        expect(d.back().how == How::Done && outside(d.g) == with_one, label(who, "Undo takes the second one off, and only it") + d.tail());
        expect(d.back().how == How::Done && outside(d.g) == start, label(who, "Undo once more: as at the start") + d.tail());
        const auto again = d.wear(m.jacket);
        expect(again.how == How::Done && d.in(d.save(), m.jacket) == d.full(m.jacket), label(who, "and on again") + d.tail());
        expect(d.all(d.w->take_off(d.sw, m.jacket)).how == How::Done && !on(d.g, m.jacket), label(who, "taken off with the button") + d.tail());
        expect(d.back().how == How::Done && on(d.g, m.jacket) && d.in(d.save(), m.jacket) == d.full(m.jacket), label(who, "and Undo of that: complete again") + d.tail());
        expect(d.g.helpers.size() == 2 && d.s->status().dont_save.empty(), label(who, "two helper pieces, and no warning"));
        d.clean(label(who, "on, save, Undo"));
    }
}
void load_and_start()
{
    for (const Who who : kBoth) for (const int way : {0, 1, 2}) { // a load, a start, a start without Ace in between
        Try d(who);
        const Wear m = d.mine();
        const std::string start = outside(d.g), t = way == 0 ? "a load" : way == 1 ? "a start" : "a start without Ace";
        expect(d.wear(m.jacket).how == How::Done && d.wear(m.watch).how == How::Done, label(who, "both on") + d.tail());
        Saved x = d.save();
        if (way == 2) { d.stop(); d.g.load(x, true); for (int i = 0; i < 200; ++i) d.g.step(100); expect(on(d.g, m.jacket) && coats::in_order(d.g.listed(m.jacket)) == d.full(m.jacket), label(who, "without Ace it is there, with all its lists")); d.g.start_save(); x = d.g.made_saves.back(); d.g.step(1'000); }
        d.load(x, way > 0);
        for (const std::uint32_t k : {m.jacket, m.watch}) {
            expect(on(d.g, k) && place(d.g, k) >= 0, label(who, t + ": it is on") + d.tail());
            if (way) expect(coats::in_order(d.g.listed(k)) == d.full(k), label(who, t + ": what the game draws from is complete"));
            expect(d.in(d.save(), k) == d.full(k), label(who, t + ": and so is the next save"));
        }
        expect(d.offer().empty() && d.s->status().dont_save.empty(), label(who, t + ": no question and no warning: ") + d.offer());
        expect(d.back().how == How::Done && d.back().how == How::Done && outside(d.g) == start, label(who, t + ": Undo is exact") + d.tail());
        d.clean(label(who, t));
    }
}
void switch_character()
{
    for (const Who first : kBoth) {
        Try d(first);
        const Who second = other_of(first);
        const Wear a = wear_of(first), b = wear_of(second);
        expect(d.wear(a.jacket).how == How::Done, label(first, "first") + d.tail());
        d.play(second);
        expect(d.wear(b.jacket).how == How::Done && d.wear(b.watch).how == How::Done, label(second, "then the other one") + d.tail());
        d.play(first);
        expect(on(d.g, a.jacket) && d.wear(a.watch).how == How::Done, label(first, "and back") + d.tail());
        const Saved x = d.save();
        d.load(x, true);
        for (const auto& [who, l] : {std::pair{first, a}, {second, b}}) for (const std::uint32_t k : {l.jacket, l.watch}) expect(d.in(x, k, ace::to_swap(who)) == d.full(k) && d.in(d.g.save(), k, ace::to_swap(who)) == d.full(k), label(who, "complete after all that"));
        d.play(second);
        expect(on(d.g, b.jacket) && d.back().how == How::Done && !on(d.g, b.watch) && on(d.g, b.jacket), label(second, "Undo for the one who is played") + d.tail());
        d.play(first);
        expect(on(d.g, a.jacket) && on(d.g, a.watch), label(first, "the other one keeps everything"));
        d.clean(label(first, "switch"));
    }
}
void with_patterns() // together with pieces Ace makes itself
{
    for (const Who who : kBoth) {
        Try d(who);
        const std::string start = outside(d.g);
        const Wear m = d.mine();
        expect(d.put(d.c.vest).how == How::Done && d.wear(m.jacket).how == How::Done && d.put(d.c.color).how == How::Done, label(who, "a look, the jacket, a look") + d.tail());
        expect(on(d.g, m.jacket) && on(d.g, id_of(d.c.color)), label(who, "they are on"));
        const Saved x = d.save();
        d.load(x, true);
        expect(on(d.g, m.jacket) && on(d.g, id_of(d.c.color)) && d.in(d.save(), m.jacket) == d.full(m.jacket), label(who, "after a start") + d.tail());
        for (int i = 0; i < 3; ++i) expect(d.back().how == How::Done, label(who, "Undo") + d.tail());
        expect(outside(d.g) == start, label(who, "all gone again"));
        d.clean(label(who, "with patterns"));
    }
}
void new_look_of_a_jacket() // a piece Ace makes itself has everything its templates have, in the place and in the save
{
    for (const Who who : kBoth) for (const bool jacket_first : {false, true}) {
        Try d(who);
        const std::string start = outside(d.g), t = jacket_first ? "the jacket is on: " : "nothing is on: ";
        const std::uint32_t jacket = d.mine().jacket;
        const NewLook l = look_on(jacket, pattern_for(jacket));
        if (const auto why = d.w->why_not(who, l); !why.empty()) { expect(false, label(who, t + "a pattern to try: " + why)); continue; }
        const std::uint32_t id = id_of(l);
        if (jacket_first) expect(d.wear(jacket).how == How::Done, label(who, t + "on") + d.tail());
        const std::string before = outside(d.g);
        const auto r = d.put(l);
        expect(r.how == How::Done && on(d.g, id) && !on(d.g, jacket) && place(d.g, id) >= 0, label(who, t + "the new look goes on: ") + r.text + d.tail());
        pretend::Def want = coats::in_order(d.g.made_whole(d.g.makes.at(id)));
        expect(coats::in_order(d.g.place(d.sw, place(d.g, id))) == want, label(who, t + "complete in its place"));
        expect(d.said("put together by Ace") && d.said("hide masks in 4 of 5 states, links in 5 of 5 states: complete") && !d.said("NOT COMPLETE"), label(who, t + "the log says so") + d.tail());
        expect(!gaps(d, id), label(who, t + "the page Wearing knows it"));
        want.link = 0;
        const Saved x = d.save();
        expect(d.in(x, id) == want, label(who, t + "and complete in the save"));
        std::size_t masks = 0, original = 0;
        for (const auto& v : d.in(x, id).vers) masks += v.masks.size();
        for (const auto& v : d.full(jacket).vers) original += v.masks.size();
        expect(masks == original && masks > 30, label(who, t + "all hide masks of the jacket: ") + std::to_string(masks));
        for (const bool start_again : {false, true}) {
            d.load(x, start_again);
            expect(on(d.g, id) && place(d.g, id) >= 0 && d.in(d.save(), id) == want, label(who, t + (start_again ? "after a start" : "after a load") + ": on and complete") + d.tail());
        }
        expect(d.offer().empty() && d.s->status().dont_save.empty() && d.dont_save().empty(), label(who, t + "no question and no warning"));
        expect(d.back().how == How::Done && !on(d.g, id) && outside(d.g) == before, label(who, t + "Undo") + d.tail());
        if (jacket_first) expect(d.in(d.save(), jacket) == d.full(jacket) && d.back().how == How::Done, label(who, t + "the jacket is complete again, and Undo") + d.tail());
        expect(outside(d.g) == start, label(who, t + "as at the start"));
        d.clean(label(who, t + "a new look"));
    }
}
void refused_try()
{
    for (const Who who : kBoth) for (const auto fault : {World::Fault::SayNo, World::Fault::NotAdded, World::Fault::WrongCopy}) {
        Try d(who);
        const std::string start = outside(d.g);
        d.g.add_fault = fault;
        const std::uint32_t k = d.mine().jacket;
        const auto r = d.wear(k);
        expect(r.how == How::Done && on(d.g, k) && place(d.g, k) >= 0, label(who, "it goes on as it always did: ") + r.text + d.tail());
        expect(d.said("NOT stored with all its lists") && d.said("NOT COMPLETE, a save loses hide masks in 44e21c90"), label(who, "and the log says that it is not complete") + d.tail());
        expect(d.s->status().dont_save.empty() && d.back().how == How::Done && outside(d.g) == start, label(who, "Undo is exact"));
        d.clean(label(who, "refused"));
    }
}
void error_in_the_add_step()
{
    for (const Who who : kBoth) {
        Try d(who);
        const std::string start = outside(d.g);
        d.g.add_fault = World::Fault::Crash; d.g.goes_back_after_error = true;
        const std::uint32_t k = d.mine().jacket;
        const auto r = d.wear(k);
        expect(r.how != How::Done && place(d.g, k) < 0 && outside(d.g) == start, label(who, "nothing is left of it: ") + r.text + d.tail());
        expect(d.s->status().dont_save.empty() ? !d.dont_save().empty() : true, label(who, "the player is told not to save"));
        const int adds = d.g.adds;
        expect(d.s->put_on(d.sw, d.s->pick(d.sw, d.mine().watch)).how == How::Failed && d.g.adds == adds, label(who, "every button says no from then on"));
        d.clean(label(who, "error"));
    }
}
void an_older_jacket() // stored by an Ace without this setting
{
    for (const Who who : kBoth) {
        const std::uint32_t k = wear_of(who).jacket;
        complete_clothes = false;
        Try d(who);
        expect(d.wear(k).how == How::Done, label(who, "on, as before") + d.tail());
        Saved x = d.save();
        const auto main = [&](const Saved& in) { const auto p = d.in(in, k); for (const auto& v : p.vers) if (v.id == ace::swap::kBaseState) return static_cast<int>(v.masks.size()); return -1; };
        expect(main(x) == 0 && !d.said("hide masks in ") && !d.said("complete clothes"), label(who, "without its masks, and not a new word in the log"));
        complete_clothes = true;
        d.load(x, true);
        expect(on(d.g, k) && d.said("MAYBE NOT COMPLETE"), label(who, "the log says it") + d.tail());
        expect(gaps(d, k), label(who, "and so does the page Wearing"));
        expect(d.all(d.w->take_off(d.sw, k)).how == How::Done && d.wear(k).how == How::Done && main(d.save()) == 0, label(who, "off and on in the same start: as it was") + d.tail());
        expect(d.all(d.w->take_off(d.sw, k)).how == How::Done, label(who, "off") + d.tail());
        d.load(d.save(), true);
        expect(!on(d.g, k) && !d.g.listed(k).id, label(who, "gone after a start"));
        expect(d.wear(k).how == How::Done && d.in(d.save(), k) == d.full(k), label(who, "and now it is complete") + d.tail());
        d.clean(label(who, "older"));
    }
}
void off() // the setting is off: the same steps, and nothing of the new way
{
    complete_clothes = false;
    for (const Who who : kBoth) {
        Try d(who);
        const std::string start = outside(d.g);
        expect(d.wear(d.mine().jacket).how == How::Done && d.wear(d.mine().watch).how == How::Done, label(who, "on") + d.tail());
        d.load(d.save(), true);
        expect(on(d.g, d.mine().jacket) && d.back().how == How::Done && d.back().how == How::Done && outside(d.g) == start, label(who, "Undo") + d.tail());
        expect(d.g.adds == 0 && d.g.helpers.empty() && !d.said("all its lists") && !d.said("hide masks in ") && !d.said("normal way"), label(who, "no add step and no new line in the log"));
        d.clean(label(who, "off"));
    }
    complete_clothes = true;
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
    for (const Who x : kBoth) std::printf("     %s: jacket %08x, watch %08x\n", name(x), wear_of(x).jacket, wear_of(x).watch);
    complete_clothes = true;
    return check::run({{"on-save-undo", on_save_undo}, {"load-and-start", load_and_start}, {"switch", switch_character}, {"with-patterns", with_patterns}, {"new-look", new_look_of_a_jacket}, {"refused", refused_try}, {"error", error_in_the_add_step},
        {"older-jacket", an_older_jacket}, {"off", off}}, argc > 3 ? argv[3] : "");
}

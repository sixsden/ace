// A look out of a code: which of its pieces can go on, and as what. See session.hpp
#include "ops.hpp"
#include <algorithm>
#include <set>

namespace ace::actions {
using swap::Group;
using swap::Role;
using Part = CodePiece::Part;

CodeLook Session::read_look(Who who, const std::vector<std::uint32_t>& pieces)
{
    CodeLook out;
    const Who other = who == Who::Lucia ? Who::Jason : Who::Lucia;
    const auto& heads = heads_[static_cast<int>(who)];
    if (std::any_of(pieces.begin(), pieces.end(), [&](std::uint32_t k) { return table_.is_child(k); })) { out.problem = "A piece of this code belongs to a child character, or may do. Ace never uses such a code."; return out; }
    std::vector<std::uint32_t> all, head;
    for (const std::uint32_t k : pieces) if (k && !holds(all, k)) all.push_back(k);
    for (const std::uint32_t k : all) if (swap::role_of(who, k) == Role::Head) head.push_back(k);
    int eyes = 0;
    for (const std::uint32_t k : all) eyes += swap::role_of(who, k) == Role::Eyes;
    // Whose head is it? Only somebody of the People page: then it is a grown person, and Ace knows how to load it
    int best = -1;
    if (!head.empty()) if (const auto h = heads.find(head[0]); h != heads.end()) for (const swap::Person* p : h->second) {
        const auto theirs = swap::head_ids(*p);
        if (!offered(*p) || theirs.size() != head.size() || !std::all_of(head.begin(), head.end(), [&](std::uint32_t k) { return holds(theirs, k); })) continue;
        int same = 0;
        for (const auto* l : {&p->face, &p->hair}) for (const Kit k : swap::kits(*l)) same += holds(all, k.id);
        if (same > best) { best = same; out.person = p; }
    }
    std::string no_head;
    if (!out.person && !head.empty()) {
        const auto& others = heads_[static_cast<int>(other)];
        if (std::all_of(head.begin(), head.end(), [&](std::uint32_t k) { return others.contains(k); }) && std::none_of(head.begin(), head.end(), [&](std::uint32_t k) { return heads.contains(k); })) {
            out.problem = std::string("This NPC is made for ") + name_of(other) + "'s body. Play as " + name_of(other) + " to use the code.";
            return out;
        }
        no_head = under_->pieces.off_limits(head[0]) ? std::string(Pieces::kOffLimits) : head.size() > 1 ? "This code has two heads that don't belong together." : "Ace knows nobody with this head, so it can't load it.";
    } else if (out.person && !eyes) no_head = "The eyes for this head are missing in the code.";
    if (!no_head.empty()) out.person = nullptr;

    const bool read = seen_ok_[static_cast<int>(who)];
    const State s = read ? seen_[static_cast<int>(who)] : State{};
    out.free = read ? room(s) : 0;
    const auto loads = [&](std::uint32_t k) { return can_bring(who, k) || (read && in_outfits(s, k)) || here(k); };
    for (const std::uint32_t k : all) {
        CodePiece p;
        p.kit = k;
        p.name = name(who, k);
        const items::Item is = item(k);
        const Role role = swap::role_of(who, k);
        const Group group = swap::group_of(who, k);
        if (group >= Group::Face && group <= Group::Body) {
            p.part = group == Group::Face ? Part::Face : group == Group::Hair ? Part::Hair : Part::Body;
            if (is.kind_name == "Make-up") p.part = Part::Face; // lips are in the list of the body
            p.core = role == Role::Head || role == Role::Eyes || role == Role::EyeCaps || role == Role::Teeth;
            p.skin = role == Role::Hands || role == Role::Feet;
            if (under_->pieces.bare_body(who, k)) p.why = hash::sentence(table_, who, hash::Error::BareBody, k);
            else if (is.id && is.who && !(is.who & (who == Who::Lucia ? items::kLucia : items::kJason))) p.why = hash::sentence(table_, who, hash::Error::OtherBody, k);
            else if (p.core && !out.person) p.why = no_head.empty() ? "This only goes on together with its head." : no_head;
        } else {
            const Pick pick = this->pick(who, k);
            const std::string_view kind = is.kind_name;
            const Group spot = table_.layer(k).spot;
            p.part = is.tab == items::Tab::clothing && (!pick.ok() || pick.entry.part == hash::Part::Piece) ? Part::Clothes : is.tab == items::Tab::hair ? Part::Hair
                   : spot == Group::Face || kind == "Make-up" || kind == "Piercings and earrings" || kind == "Eyelashes" ? Part::Face : Part::Body;
            p.why = !is.id ? "Ace doesn't know this piece." : pick.problem;
        }
        if (p.why.empty() && !loads(k)) p.why = "Ace knows no way to load this.";
        p.place = p.why.empty() && !holds_place(s, k) && under_->worn_place(k) < 0 && hash::place_need(index_, table_, who, k) != hash::Need::No;
        p.label = hash::save_label(index_, table_, who, k, read ? out.free : swap::kPlaces, holds_place(s, k));
        out.places += p.place;
        out.pieces.push_back(std::move(p));
    }
    // the parts of the face that can't go on alone need all of each other
    if (const auto bad = std::find_if(out.pieces.begin(), out.pieces.end(), [&](const CodePiece& p) { return !p.why.empty() && (swap::role_of(who, p.kit) == Role::Head || swap::role_of(who, p.kit) == Role::Eyes); }); bad != out.pieces.end()) {
        const std::string why = bad->why;
        for (CodePiece& p : out.pieces) if (p.core && p.why.empty()) p.why = why;
        out.person = nullptr;
    }
    if (std::none_of(out.pieces.begin(), out.pieces.end(), [](const CodePiece& p) { return p.why.empty(); })) out.problem = out.pieces.empty() ? "There are no pieces in this code." : "No piece of this code can go on. " + out.pieces[0].why;
    return out;
}

Reply Session::put_on_look(Who who, const std::vector<std::uint32_t>& pieces, const std::vector<std::uint32_t>& without, const std::function<Planner(const std::vector<std::uint32_t>&)>& clothes)
{
    if (const std::string why = why_not(who, false); !why.empty()) return refuse(why);
    State s;
    if (!live_.calm() || !live_.look_at(who, s)) return refuse("The outfits can't be read. Nothing was changed. Try again.");
    KitList body;
    if (!live_.read_body(body)) body.clear();
    const CodeLook look = read_look(who, pieces);
    if (!look.problem.empty()) return refuse(look.problem);
    std::vector<const CodePiece*> on;
    for (const CodePiece& p : look.pieces) if (p.why.empty() && !holds(without, p.kit)) on.push_back(&p);
    if (on.empty()) return refuse("Nothing is ticked, so there is nothing to put on.");

    const auto is_on = [&](const CodePiece* p) {
        const bool look = swap::group_of(who, p->kit) != Group::None;
        const auto in = [&](std::uint32_t slot) { const swap::Record* r = s.find(slot); return r && std::any_of(r->kits.begin(), r->kits.end(), [&](Kit k) { return k.id == p->kit && k.state == swap::kBaseState; }); };
        return in(look ? swap::kBaseLook : s.active) || (!look && holds(body, p->kit));
    };
    if (!no_eyes(s) && std::all_of(on.begin(), on.end(), is_on)) return refuse("All of this is already on.");

    const auto role = [&](const CodePiece* p) { return swap::role_of(who, p->kit); };
    const auto any = [&](Role r) { return std::any_of(on.begin(), on.end(), [&](const CodePiece* p) { return swap::group_of(who, p->kit) != Group::None && role(p) == r; }); };
    // A part goes on as that of a person when the piece it hangs on is there: else taking the old part out would leave a hole
    const bool whole[] = {look.person && any(Role::Head) && any(Role::Eyes), any(Role::Hair), any(Role::Hands) && any(Role::Feet)};
    KitList person;
    std::vector<std::uint32_t> worn, single;
    int parts = 0;
    for (const CodePiece* p : on) {
        const Group g = swap::group_of(who, p->kit);
        if (g >= Group::Face && g <= Group::Body && whole[static_cast<int>(g) - 1]) { person.push_back({p->kit}); parts |= 1 << (static_cast<int>(g) - 1); }
        else if (p->core) return refuse("The head, eyes and teeth of this code only go on together.");
        else (p->part == Part::Clothes ? worn : single).push_back(p->kit);
    }
    // Brows, lashes or a colour the player has cleared: the ones on now stay, or there would be none
    if (const swap::Record* base = s.find(swap::kBaseLook)) for (const Kit k : base->kits) {
        const Role r = swap::role_of(who, k.id);
        const Group g = swap::group_of(who, k.id);
        const hash::Layer layer = table_.layer(k.id);
        if ((r != Role::Brows && r != Role::Lashes && r != Role::HairColour) || g < Group::Face || g > Group::Body || !(parts & 1 << (static_cast<int>(g) - 1)) || !layer.id || table_.is_child(k.id)) continue;
        const auto same = [&](std::uint32_t x) { return table_.layer(x).id == layer.id; };
        if (std::any_of(without.begin(), without.end(), same) && std::none_of(person.begin(), person.end(), [&](Kit x) { return same(x.id); })) person.push_back(k);
    }
    // One ring or a pair of shoes goes beside the clothes that are on. Only clothes that cover something take the place of all of them
    if (std::none_of(worn.begin(), worn.end(), [&](std::uint32_t k) { return covers(k, true) != 0; })) { single.insert(single.end(), worn.begin(), worn.end()); worn.clear(); }

    std::vector<Op> ops;
    if (parts) ops.push_back({.kind = Op::Kind::Person, .who = who, .what = kLookCode, .person = swap::add_guest(who, look.person ? look.person->name : kLookCode, person).id, .parts = parts, .code = true});
    if (!worn.empty()) {
        if (!clothes) return refuse("The clothes of this code can't go on.");
        ops.push_back({.kind = Op::Kind::Change, .who = who, .what = kLookCode, .planner = clothes(worn), .code = true});
    }
    // as many together as there is one for each spot
    std::vector<Pick> left;
    for (const std::uint32_t k : single) {
        Pick p = pick(who, k);
        if (!p.ok() || p.person || p.ask_game) return refuse(name(who, k) + ": " + (p.problem.empty() ? "This can't go on by itself." : p.problem) + " Untick it, or tick the rest of its group too.");
        left.push_back(std::move(p));
    }
    while (!left.empty()) {
        std::vector<Pick> now, later;
        std::vector<hash::Entry> list;
        for (Pick& p : left) {
            list.push_back(p.entry);
            if (list.size() <= 32 && hash::check_entries(table_, who, list) == hash::Error::None) now.push_back(std::move(p));
            else { list.pop_back(); later.push_back(std::move(p)); }
        }
        if (now.empty()) return refuse(name(who, later[0].entry.kit) + " can't go on. Untick it and try again.");
        ops.push_back({.kind = Op::Kind::PutOn, .who = who, .what = kLookCode, .picks = std::move(now), .code = true});
        left = std::move(later);
    }
    if (parts) { ops[0].later = std::move(worn); ops[0].later.insert(ops[0].later.end(), single.begin(), single.end()); }
    return begin(std::move(ops));
}

} // namespace ace::actions

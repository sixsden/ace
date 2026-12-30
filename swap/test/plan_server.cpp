// Used by diff_test.py: reads states and requests as text, answers with checksums of the finished lists. It also checks
// every single plan against the rules about places and undo, so the big comparison doubles as a property test.
#include "ace/swap/swap.hpp"
#include <algorithm>
#include <cstdio>
#include <iostream>
#include <set>
#include <sstream>
using namespace ace::swap;

static uint32_t crc(const std::string& s)
{
    static const auto table = [] { std::array<uint32_t, 256> t{}; for (uint32_t i = 0; i < 256; ++i) { uint32_t c = i; for (int k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1; t[i] = c; } return t; }();
    uint32_t c = ~0u;
    for (unsigned char ch : s) c = table[(c ^ ch) & 255] ^ (c >> 8);
    return ~c;
}
static std::string text(const KitList& l)
{
    std::string s; char b[24];
    for (Kit k : l) { std::snprintf(b, sizeof b, "%08x.%08x ", k.id, k.state); s += b; }
    return s;
}
static uint32_t hex(const std::string& s) { return static_cast<uint32_t>(std::stoul(s, nullptr, 16)); }

// what must hold for every plan, whoever is picked
static std::string broken(const State& now, const Plan& p, const State& original, bool undo)
{
    if (p.status != Status::Ready && p.status != Status::NothingToDo && p.status != Status::NotEnoughRoom) return {};
    const State after = after_plan(now, p);
    std::set<uint32_t> used(now.other_uses.begin(), now.other_uses.end()), twice;
    for (auto& r : after.records) for (Kit k : r.kits) used.insert(k.id);
    std::array<uint32_t, kPlaces> places = now.places;
    for (auto& s : p.store) {
        if (s.place < 0 || s.place >= kPlaces) return "place out of range";
        if (!undo && (s.place == 0 || s.place == 1 || s.place == 22)) return "uses the place of a worn hat, glasses or headphones";
        if (now.places[s.place] != s.was) return "wrong old piece";
        const auto has = [&](auto& l) { return std::find(l.begin(), l.end(), s.was) != l.end(); };
        if (s.was && used.contains(s.was) && !(undo && (has(p.places) || !has(original.places)))) return "takes a place that is still in use";
        if (!needs_place(now.who, s.kit) && !undo) return "stores a piece that needs no place";
        places[s.place] = s.kit;
    }
    for (auto& f : p.free) {
        const auto in = [&](auto& l) { return std::find(l.begin(), l.end(), f.kit) != l.end(); };
        const bool fine = undo && (in(p.places) || !in(original.places)); // moved back, or it had no place before either
        if (now.places[f.place] != f.kit || (used.contains(f.kit) && !fine)) return "frees a place that is still in use";
        places[f.place] = 0;
    }
    if (places != p.places) return "the places do not add up";
    for (uint32_t k : p.places) if (k && !twice.insert(k).second && std::count(now.places.begin(), now.places.end(), k) < 2) return "stored twice";
    // every new piece that needs a place has one, or the plan says that it will not stay
    std::set<uint32_t> before, lost;
    for (auto& r : now.records) for (Kit k : r.kits) before.insert(k.id);
    for (auto& k : p.will_not_stay) lost.insert(k.kit);
    for (auto& r : p.records) for (Kit k : r.after)
        if (!before.contains(k.id) && needs_place(now.who, k.id) && !lost.contains(k.id) && std::find(p.places.begin(), p.places.end(), k.id) == p.places.end() && !undo) return "loses a piece without saying so";
    // a face piece is only given up when nothing less important was stored
    bool face_lost = false, face_core = false;
    for (auto& k : p.will_not_stay) { face_lost = face_lost || group_of(now.who, k.kit) == Group::Face; face_core = face_core || k.role == Role::Head || k.role == Role::Eyes || k.role == Role::Hair; }
    if (!undo && face_lost) for (auto& s : p.store) { const Group g = group_of(now.who, s.kit); if (g != Group::Face && role_of(now.who, s.kit) != Role::Hair) return "gave up a face piece before something less important"; }
    if (!undo && face_core != (p.status == Status::NotEnoughRoom)) return "head, eyes or hair lost without refusing";
    if (p.person && p.status == Status::Ready) for (uint32_t slot : look_records(after)) {
        const auto& kits = after.find(slot)->kits;
        std::set<uint32_t> heads; for (Kit k : kits) if (role_of(now.who, k.id) == Role::Head) heads.insert(k.id);
        const auto want = head_ids(*p.person);
        if (heads != std::set<uint32_t>(want.begin(), want.end())) return "wrong head";
    }
    // the way back from here
    Request r; r.kind = Request::Kind::Undo; r.before = &original; r.after = &after;
    if (!undo && !(after == original)) {
        const Plan u = make_plan(after, r);
        const State back = after_plan(after, u);
        if (const bool same = u.status == Status::NothingToDo; u.status != Status::Ready && !same) return "undo refused: " + u.problem; // same: the swap has only moved a stored piece. The checks below look at that too
        if (back.records != original.records) return "undo is not exact: pieces";
        if (back.active != original.active || back.last != original.last || back.hair_rows != original.hair_rows) return "undo is not exact: outfit or haircut";
        // The same pieces are stored. One that both looks have stored stays where the swap has put it
        State wants = original; lie_as_now(wants, after);
        for (int i = 0; i < kPlaces; ++i) if (back.places[i] != wants.places[i]) {
            char b[96]; std::snprintf(b, sizeof b, "undo is not exact: place %d was %08x swap %08x undo %08x", i, wants.places[i], after.places[i], back.places[i]); return b;
        }
        if (!u.will_not_stay.empty()) return "undo loses a piece";
        return broken(after, u, original, true);
    }
    return {};
}

int main()
{
    std::ios::sync_with_stdio(false);
    State base, now; std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream in(line); std::string op, t; in >> op;
        if (op == "S") { base = State{}; int w; std::string a, l; in >> w >> a >> l; base.who = static_cast<Who>(w); base.active = hex(a); base.last = hex(l); }
        else if (op == "R") { Record r; in >> t; r.slot = hex(t); while (in >> t) r.kits.push_back({hex(t), hex(t.substr(9))}); base.records.push_back(r); }
        else if (op == "P") { for (auto& p : base.places) { in >> t; p = hex(t); } }
        else if (op == "H") { while (in >> t) base.hair_rows.push_back(hex(t)); }
        else if (op == "O") { while (in >> t) base.other_uses.push_back(hex(t)); }
        else if (op == "Q" || op == "C") { // Q: on the state itself, C: on top of the last answer
            if (op == "Q") now = base;
            Request r; int kind, skin, mark, pieces, bare, keep, show;
            in >> kind >> r.person >> r.parts >> skin >> r.face_from >> r.hair_from >> mark >> pieces >> r.wear >> bare >> keep >> show;
            r.kind = static_cast<Request::Kind>(kind); r.keep_own_skin = skin; r.no_hand_mark = mark; r.add_pieces = pieces; r.take_off_own_clothes = bare; r.keep_clothes_worn_now = keep;
            if (r.face_from == "-") r.face_from.clear();
            if (r.hair_from == "-") r.hair_from.clear();
            while (in >> t) { CustomHash c{hex(t), 0}; in >> c.part; r.custom.push_back(c); }
            const State before = base; r.before = &before;
            const Plan p = make_plan(now, r);
            std::string bad = broken(now, p, base, kind >= 3);
            const State after = after_plan(now, p);
            char b[64];
            std::string out = std::to_string(static_cast<int>(p.status));
            std::snprintf(b, sizeof b, " %d %d %d %08x %08x", p.needed, p.room, static_cast<int>(p.will_not_stay.size()), after.active, after.last); out += b;
            out += " [";
            for (uint32_t h : after.hair_rows) { std::snprintf(b, sizeof b, "%08x,", h); out += b; }
            out += "]";
            for (auto& x : after.records) { std::snprintf(b, sizeof b, " %08x:%08x", x.slot, crc(text(x.kits))); out += b; }
            if (show) for (auto& x : p.records) { std::snprintf(b, sizeof b, " %08x=", x.slot); out += b; for (Kit k : x.after) { std::snprintf(b, sizeof b, "%08x.%08x,", k.id, k.state); out += b; } }
            std::replace(bad.begin(), bad.end(), ' ', '_');
            out += " !" + bad;
            std::puts(out.c_str());
            now = after;
        }
    }
}

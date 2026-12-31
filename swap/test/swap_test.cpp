#include "common.hpp"
#include <chrono>
#include <map>
#include <set>
#include <map>

static void data()
{
    for (auto& s : check_data()) { std::printf("DATA %s\n", s.c_str()); CHECK(false); }
    int n[2]{}; for (auto& p : people()) ++n[static_cast<int>(p.who)];
    CHECK(n[0] == 676); CHECK(n[1] == 856); // SaveGarage offers 676 and 857; Phil Jr. is a child and is left out
    CHECK(!find_person(Who::Jason, "phil_jr"));
    // two people: numbered faces of a model, each with a full face
    const Person* nine = find_person(Who::Lucia, "s_f_y_aa_dancernine1nine_00_face5");
    const Person* club = find_person(Who::Lucia, "s_f_x_pg_stripclubdancers_00_face10");
    CHECK(nine && club);
    CHECK(head_ids(*nine) == std::vector<uint32_t>{0xaec9b72f} && nine->face_no == 5 && nine->model_key == 0xfceb0d55b80dcc92);
    CHECK(head_ids(*club) == std::vector<uint32_t>{0xa21ba642} && club->face_no == 10 && club->model_key == 0x56b067bc55b53e42);
    for (uint32_t k : {0xf64d90b8u, 0xb5d23a86u, 0x59ba7f9eu, 0x9a20772du, 0xadb206b7u}) CHECK(in(kits(nine->face), k));
    for (uint32_t k : {0x39c2df7au, 0xb5d23a86u, 0xed030e9au, 0x9a20772du, 0xadb206b7u}) CHECK(in(kits(club->face), k));
    CHECK(in(kits(nine->hair), 0xd0ca3df5) && in(kits(club->hair), 0x9e2dd625));
    int faceless = 0;
    for (auto& p : people()) faceless += head_ids(p).empty();
    CHECK(faceless == 1); // Mangrove: the data really has no head
    CHECK(people_without_face_data().size() == 11);
}

static void faces()
{
    // every person: a clean swap gives a face that is complete and theirs, in every record that holds a head
    for (Who w : {Who::Lucia, Who::Jason}) {
        const State now = clean(w);
        std::map<std::set<uint32_t>, int> seen;
        for (auto& p : people()) {
            if (p.who != w) continue;
            const Plan plan = make_plan(now, want(p.id));
            CHECK(plan.status == Status::Ready);
            if (p.has(kPRawWorn)) { CHECK(!plan.person); continue; }
            CHECK(plan.person == &p);
            const State after = after_plan(now, plan);
            for (uint32_t slot : look_records(after)) {
                const FaceCheck c = check_face(p, after.find(slot)->kits, now.find(kBaseLook)->kits, default_parts(p) & (kFace | kHair));
                CHECK(c.ok());
                if (!c.ok()) std::printf("  %s %08x %s\n", p.id, slot, c.text.c_str());
            }
            // the same face is not taken for somebody else's
            const Person* other = &people()[(&p - people().data()) + 1 < static_cast<int>(people().size()) ? (&p - people().data()) + 1 : 0];
            if (other->who == w && head_ids(*other) != head_ids(p) && !head_ids(*other).empty()) CHECK(!check_face(*other, after.find(kBaseLook)->kits).right_person);
        }
    }
    const Person& nine = *find_person(Who::Lucia, "s_f_y_aa_dancernine1nine_00_face5");
    const State now = clean(Who::Lucia);
    KitList face = after_plan(now, make_plan(now, want(nine.id))).find(kBaseLook)->kits;
    KitList mixed = face; for (Kit& k : mixed) if (k.id == 0xf64d90b8) k.id = 0x3e070a78; // a mixed face as found in a save: another person's eyes
    CHECK(!check_face(nine, mixed).ok() && check_face(nine, mixed).text.find("Part of another face") != std::string::npos);
    KitList none = face; std::erase_if(none, [](Kit k) { return role_of(Who::Lucia, k.id) == Role::Head; });
    CHECK(check_face(nine, none).text == "The face has not loaded. Try again."); // and not "no face"
    KitList bald = face; std::erase_if(bald, [](Kit k) { return k.id == 0xb5d23a86; });
    CHECK(check_face(nine, bald).right_person && !check_face(nine, bald).complete && check_face(nine, bald).text == "Something is missing: eyelashes.");
}

static void parts_and_options()
{
    const State now = clean(Who::Lucia);
    const Person& vicki = *find_person(Who::Lucia, "vicki");
    CHECK(default_parts(vicki) == kAllParts);
    CHECK(default_parts(*find_person(Who::Lucia, "s_f_y_aa_dancernine1nine_00_face5")) == (kFace | kHair));
    CHECK(default_parts(*find_person(Who::Jason, "tal_kb")) == kAllParts); // Kodak's chain goes on with him
    for (uint32_t specs : {0x015f5be1u, 0x01a5bb8du, 0x1568c6b9u}) { // clear glasses are glasses: never taken out of their place
        State s = now; s.places[13] = specs;
        CHECK(after_plan(s, make_plan(s, want("s_f_x_pg_stripclubdancers_00_face10", -1))).places[13] == specs);
    }
    // only what is ticked changes
    for (int ticks = 1; ticks < 8; ++ticks) {
        const State after = after_plan(now, make_plan(now, want("vicki", ticks)));
        for (int g = 1; g <= 3; ++g) if (!(ticks & (1 << (g - 1)))) {
            auto part = [&](const State& s) { KitList l; for (Kit k : s.find(kBaseLook)->kits) if (group_of(Who::Lucia, k.id) == static_cast<Group>(g)) l.push_back(k); return l; };
            CHECK(part(now) == part(after));
        }
        CHECK(in(after.find(kWornRecord)->kits, 0x11111111) && in(after.find(kWornRecord)->kits, 0x22222222)); // her clothes stay on
        CHECK(after.hair_rows.empty() == ((ticks & kHair) != 0));
    }
    CHECK(!in(after_plan(now, make_plan(now, want("vicki"))).find(kWornRecord)->kits, 0x11111111)); // Clothes ticked
    Request r = want("vicki", kFace | kBody); r.keep_own_skin = true;
    { const State a = after_plan(now, make_plan(now, r)); for (Kit k : kits(own_look(Who::Lucia).body)) if (role_of(Who::Lucia, k.id) == Role::Hands || role_of(Who::Lucia, k.id) == Role::Feet) CHECK(in(a.find(kBaseLook)->kits, k.id)); }
    // face of one, hair of another
    r = want("vicki", kBody); r.face_from = "mandy"; r.hair_from = "andrea";
    { const Plan p = make_plan(now, r); CHECK(p.status == Status::Ready && p.person == find_person(Who::Lucia, "mandy") && p.parts == (kFace | kHair | kBody));
      const auto h = heads(Who::Lucia, after_plan(now, p).find(kBaseLook)->kits); CHECK(h == std::set<uint32_t>{0xda41b1ae}); }
    r.parts = kFace; CHECK(make_plan(now, r).status == Status::BadRequest);
    // refusals, in words that are true
    CHECK(make_plan(now, want("nobody")).status == Status::NotOffered);
    CHECK(make_plan(now, want("yago_jimenez")).problem == "This person only fits the other character.");
    CHECK(make_plan(now, want("s_f_y_aa_dancernine1nine_00_face5", kBody)).status == Status::BadRequest);
    { const Plan p = make_plan(now, want("Shanese")); CHECK(p.status == Status::NoFaceData && p.problem.find("does not mean they have none") != std::string::npos); }
    { State bad = now; bad.find(kBaseLook)->readable = false; CHECK(make_plan(bad, want("vicki")).status == Status::Unreadable && make_plan(bad, want("vicki")).records.empty()); }
    { State bad = now; for (auto& x : bad.records) x.kits.clear(); CHECK(make_plan(bad, want("vicki")).status == Status::NoLook); }
    // a saved outfit is on: its clothes are kept, not the ones lying in the worn record
    State outfit = now; outfit.active = outfit.last = 0xfefd631d;
    { const Plan p = make_plan(outfit, want("andrea", kFace | kHair)); const State a = after_plan(outfit, p);
      CHECK(a.active == kWornRecord && in(a.find(kWornRecord)->kits, 0x33333333) && !in(a.find(kWornRecord)->kits, 0x11111111));
      Request u; u.kind = Request::Kind::Undo; u.before = &outfit; u.after = &a; CHECK(after_plan(a, make_plan(a, u)) == outfit); }
}

static void places()
{
    const State now = clean(Who::Lucia);
    const Request r = want("s_f_y_aa_dancernine1nine_00_face5");
    Plan p = make_plan(now, r);
    CHECK(p.needed == 6 && p.will_not_stay.empty() && p.store.size() == 6);
    CHECK(p.store[0].place == 11 && p.store[0].kit == 0xaec9b72f); // the head first
    for (auto& s : p.store) CHECK(s.place != 0 && s.place != 1 && s.place != 22 && !now.places[s.place]);

    // the warning about hats and glasses: only when fewer than four places stay free after the change
    for (int free = p.needed; free <= 20; ++free) {
        State s = now;
        for (int i = 2, n = 0; i < 22; ++i) s.places[i] = n++ < free ? 0 : 0x66660000u + static_cast<uint32_t>(i);
        const Plan q = make_plan(s, r);
        const auto left = after_plan(s, q).places;
        const bool said = std::any_of(q.warnings.begin(), q.warnings.end(), [](auto& w) { return w.find("Don't pick up hats") == 0; });
        CHECK(q.status == Status::Ready && std::count(left.begin() + 2, left.begin() + 22, 0u) == free - q.needed && said == (free - q.needed < 4));
    }

    // full of things that are not ours: refuse, say the numbers, touch nothing
    State full = now;
    for (int i = 0; i < kPlaces; ++i) full.places[i] = 0x66660000u + static_cast<uint32_t>(i);
    p = make_plan(full, r);
    CHECK(p.status == Status::NotEnoughRoom && p.store.empty() && p.free.empty() && p.problem == "Not enough room to save this look. Needs 6 places, has room for 0.");
    // room for less than all: the less important pieces go first and are named before anything is written
    State tight = full; for (int i : {4, 5, 6, 7}) tight.places[i] = 0;
    p = make_plan(tight, r);
    CHECK(p.status == Status::Ready && p.ask_first() && p.will_not_stay.size() == 2);
    for (auto& k : p.will_not_stay) CHECK(k.role != Role::Head && k.role != Role::Eyes && k.role != Role::Hair);
    CHECK(std::any_of(p.warnings.begin(), p.warnings.end(), [](auto& w) { return w.find("gone after the next load: ") != std::string::npos; }));

    // a second person: the first one's places are taken back when nothing uses them, never one that is in use
    const State first = after_plan(now, make_plan(now, r));
    Request second = want("s_f_x_pg_stripclubdancers_00_face10"); second.before = &now;
    p = make_plan(first, second);
    const State after = after_plan(first, p);
    CHECK(std::find(after.places.begin(), after.places.end(), 0xaec9b72fu) == after.places.end());
    State shared = first; shared.other_uses = {0xaec9b72f}; // Jason wears a piece of the first person too
    CHECK(after_plan(shared, make_plan(shared, second)).places[11] == 0xaec9b72f);
    // a hat of a person that the player carries is in no record. It still is not free
    uint32_t hat = 0;
    for (auto& x : people()) for (Kit k : kits(x.outfit)) if (std::string_view(kit_word(x.who, k.id)) == "clothes" && k.id == 0x38c22bfa) hat = k.id;
    State carried = first; carried.places[13] = 0x38c22bfa; (void)hat; // Niko's glasses
    CHECK(after_plan(carried, make_plan(carried, second)).places[13] == 0x38c22bfa);

    // undo is exact, and leaves alone what the game stored since
    Request undo; undo.kind = Request::Kind::Undo; undo.before = &now; undo.after = &after;
    CHECK(after_plan(after, make_plan(after, undo)) == now);
    State later = after; later.places[3] = 0x77777777; // new glasses picked up
    { State expect = now; expect.places[3] = 0x77777777; CHECK(after_plan(later, make_plan(later, undo)) == expect); }
    // the game took the places that the first person's pieces gave free. They get others, also those that this Undo gives back,
    // and only when there is none at all it says which ones will be lost
    Request to_first = undo; to_first.before = &first;
    const auto is_stored = [&](const Plan& u, uint32_t k) { return std::any_of(u.store.begin(), u.store.end(), [&](auto& s) { return s.kit == k; }); };
    const auto homes = [&](const State& s) { std::vector<uint32_t> l; for (int i = 2; i < 22; ++i) if (const uint32_t k = first.places[i]; k && s.places[i] != k && needs_place(Who::Lucia, k) && std::any_of(first.records.begin(), first.records.end(), [&](auto& r) { return in(r.kits, k); })) l.push_back(k); return l; };
    for (const bool room : {true, false}) {
        State taken = after;
        for (int i = 2; i < 22; ++i) if (first.places[i] != after.places[i] && first.places[i]) taken.places[i] = 0x71710000u + static_cast<uint32_t>(i);
        if (!room) for (int i = 2; i < 22; ++i) taken.places[i] = 0x71710000u + static_cast<uint32_t>(i);
        const auto l = homes(taken);
        CHECK(!l.empty());
        const Plan u = make_plan(taken, to_first);
        CHECK(u.status == Status::Ready && u.ask_first() == !room && u.will_not_stay.size() == (room ? 0 : l.size()));
        for (const uint32_t k : l) CHECK(is_stored(u, k) == room && std::any_of(u.will_not_stay.begin(), u.will_not_stay.end(), [&](auto& x) { return x.kit == k; }) == !room);
        for (auto& s : u.store) CHECK(s.place > 1 && s.place != 22 && (!taken.places[s.place] || taken.places[s.place] < 0x71710000u || taken.places[s.place] > 0x71710021u));
    }
    { // nothing is free, but the piece that goes off has a place
        State one = now, two = now, is = now;
        one.places[11] = 0xaec9b72f; one.find(kBaseLook)->kits.push_back({0xaec9b72f});
        two.places[10] = 0xa21ba642; two.find(kBaseLook)->kits.push_back({0xa21ba642});
        is = two; for (int i = 2; i < 22; ++i) if (!is.places[i]) is.places[i] = 0x71710000u + static_cast<uint32_t>(i);
        Request q; q.kind = Request::Kind::Undo; q.before = &one; q.after = &two;
        const Plan u = make_plan(is, q);
        CHECK(u.status == Status::Ready && u.will_not_stay.empty() && u.store.size() == 1 && u.store[0].place == 10 && u.store[0].kit == 0xaec9b72f);
        CHECK(std::none_of(u.free.begin(), u.free.end(), [](auto& f) { return f.place == 10; }));
    }
    // A made piece (maker/) that Undo needs is made again before it, and can get another place than it had. What is stored already stays where it is: a move empties
    // the place first, and nothing brings a made piece back. All ways two of them and a third piece can lie now, for both
    for (const Who x : {Who::Lucia, Who::Jason}) {
        constexpr uint32_t kA = 0x1bbeb914, kB = 0x81709da3, kC = 0x7e57c10c; // two made pieces, and one that no outfit uses
        State one; one.who = x; one.active = one.last = kWornRecord;
        one.records = {{kBaseLook, {}, true}, {kWornRecord, {{kA}, {kB}}, true}};
        for (const Kit k : kits(own_look(x).face)) one.records[0].kits.push_back(k);
        one.places[6] = kA; one.places[7] = kB; one.places[8] = kC;
        State two = one; two.records[1].kits = {{kB}}; two.places = {}; two.places[6] = kB; // A came off, and B had been made again in its place
        const auto set = [](const State& s) { std::vector<uint32_t> l(s.places.begin(), s.places.end()); std::sort(l.begin(), l.end()); return l; };
        for (int a = 7; a < 12; ++a) for (int c = 0; c < 12; ++c) {
            if (c == a || c == 6 || (c && c < 7)) continue;
            State is = two; is.places[static_cast<std::size_t>(a)] = kA; if (c) is.places[static_cast<std::size_t>(c)] = kC; // 0: not stored now
            Request q; q.kind = Request::Kind::Undo; q.before = &one; q.after = &two;
            const Plan u = make_plan(is, q);
            const State then = after_plan(is, u);
            CHECK(u.status == Status::Ready && u.will_not_stay.empty() && u.free.empty() && set(then) == set(one) && then.records == one.records);
            CHECK(then.places[6] == kB && then.places[static_cast<std::size_t>(a)] == kA && u.store.size() == (c ? 0u : 1u));
            for (const auto& s : u.store) CHECK(s.kit == kC && !s.was);
        }
    }
    State dressed = after; dressed.find(kWornRecord)->kits.push_back({0x12345678});
    { const Plan u = make_plan(dressed, undo); CHECK(u.status == Status::Ready && !u.warnings.empty() && after_plan(dressed, u) == now); }
    Request anyway = undo; anyway.kind = Request::Kind::UndoAnyway;
    { const State a = after_plan(dressed, make_plan(dressed, anyway)); CHECK(in(a.find(kWornRecord)->kits, 0x12345678) && a.find(kBaseLook)->kits.size() == now.find(kBaseLook)->kits.size() && a.hair_rows == now.hair_rows); CHECK(heads(Who::Lucia, a.find(kBaseLook)->kits) == heads(Who::Lucia, now.find(kBaseLook)->kits)); }
    Request none; none.kind = Request::Kind::Undo; CHECK(make_plan(after, none).status == Status::BadRequest);
}

void wearers() // people_with_kit goes by an index: the same people in the same order as going through all of them, and fast enough for a script tick
{
    std::map<uint32_t, std::vector<const Person*>> by[2];
    for (const Person& p : people()) {
        if (!p.model_key) continue;
        std::set<uint32_t> has;
        for (const auto* l : {&p.face, &p.hair, &p.body, &p.outfit, &p.pieces}) for (Kit k : kits(*l)) has.insert(k.id);
        for (const auto& c : clothes_of(p)) for (Kit k : c.kits) has.insert(k.id);
        for (uint32_t k : has) by[static_cast<int>(p.who)][k].push_back(&p);
    }
    int wrong = 0, calls = 0;
    double ms = 1e9;
    for (int round = 0; round < 3; ++round) { // the quickest of three: this PC may be busy
        calls = 0;
        const auto from = std::chrono::steady_clock::now();
        for (Who w : {Who::Lucia, Who::Jason}) for (const auto& [kit, who] : by[static_cast<int>(w)]) { wrong += people_with_kit(w, kit) != who; ++calls; }
        ms = std::min(ms, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
    }
    CHECK(!wrong && calls > 5000 && people_with_kit(Who::Lucia, 0x12345678).empty());
    std::printf("wearers of %d pieces: %.4f ms each\n", calls, ms / calls);
    CHECK(ms / calls < .004);
}

// Undo with too few places: the more important piece has one, as in a normal change. What somebody else has stored since is never taken
static void undo_places()
{
    for (Who w : {Who::Lucia, Who::Jason}) {
        State before = clean(w); // the look before: a whole person, all of it stored
        const Person* who = nullptr;
        for (const Person& p : people()) if (p.who == w && p.kind != PersonKind::Own && !p.has(kPRecipe) && !p.has(kPRawWorn) && default_parts(p) == kAllParts && make_plan(before, want(p.id)).store.size() > 7) { who = &p; break; }
        CHECK(who);
        if (!who) return;
        before = after_plan(before, make_plan(before, want(who->id)));
        Request own; own.kind = Request::Kind::OwnLook; own.before = &before;
        State after = after_plan(before, make_plan(before, own));
        for (int i = 2; i < 22; ++i) if (std::none_of(after.records.begin(), after.records.end(), [&](const Record& r) { return in(r.kits, after.places[i]); }) && after.places[i] >> 16 != 0x5555) after.places[i] = 0; // left there for Undo
        const auto stored = [](const State& s, uint32_t k) { return std::find(s.places.begin(), s.places.end(), k) != s.places.end(); };
        std::vector<uint32_t> pieces;
        for (uint32_t k : before.places) if (k && !stored(after, k)) pieces.push_back(k);
        CHECK(pieces.size() > 7);
        const auto rank = [&](uint32_t k) { const Role r = role_of(w, k); return r == Role::Head ? 0 : r == Role::Eyes ? 1 : r == Role::Hair ? 2 : group_of(w, k) == Group::None ? 9 : 5; };
        int short_of = 0, gave = 0;
        for (std::size_t room = 0; room < pieces.size() + 2; ++room) {
            State now = after; // the game has filled all but so many
            std::size_t free = 0;
            for (int i = 2; i < 22; ++i) if (!now.places[i] && free++ >= room) now.places[i] = 0x66660000u + i;
            Request q; q.kind = Request::Kind::Undo; q.before = &before; q.after = &after;
            const Plan p = make_plan(now, q);
            CHECK(p.status == Status::Ready);
            const State then = after_plan(now, p);
            for (uint32_t k : now.places) if (k >> 16 == 0x6666) CHECK(stored(then, k));
            int worst = -1, best = 99; // the least important with a place, the most important without one
            std::size_t without = 0;
            for (uint32_t k : pieces) if (stored(then, k)) worst = std::max(worst, rank(k)); else { best = std::min(best, rank(k)); ++without; }
            CHECK(worst <= best);
            for (uint32_t k : pieces) if (!stored(then, k) && needs_place(w, k)) CHECK(std::any_of(p.will_not_stay.begin(), p.will_not_stay.end(), [&](const NotKept& x) { return x.kit == k; }));
            short_of += without > 0;
            for (auto& k : p.will_not_stay) CHECK(!stored(then, k.kit));
        }
        CHECK(short_of > 2);
        { // a piece worn before and after gives its place to the old head. But not when a saved outfit needs it
            const uint32_t extra = 0x12340002; // a piece of clothing nobody knows: less important than any head
            const auto head = std::find_if(pieces.begin(), pieces.end(), [&](uint32_t k) { return rank(k) == 0; });
            CHECK(head != pieces.end());
            for (const bool saved : {false, true}) if (head != pieces.end()) {
                State one = before, two = after;
                one.find(kWornRecord)->kits.push_back({extra}); two.find(kWornRecord)->kits.push_back({extra});
                for (int i = 2; i < 22; ++i) if (!one.places[i] && !two.places[i]) { one.places[i] = two.places[i] = extra; break; }
                if (!stored(one, extra) || !stored(two, extra)) continue;
                State now = two;
                for (int i = 2; i < 22; ++i) if (!now.places[i]) now.places[i] = 0x66660000u + i;
                if (saved) now.find(0xfefd631d)->kits = now.find(kWornRecord)->kits;
                Request q; q.kind = Request::Kind::Undo; q.before = &one; q.after = &two;
                for (uint32_t k : now.places) if (k && k != extra) q.fixed.push_back(k);
                const Plan p = make_plan(now, q);
                const State then = after_plan(now, p);
                CHECK(stored(then, extra) == saved);
                CHECK(stored(then, *head) != saved);
                CHECK(std::any_of(p.will_not_stay.begin(), p.will_not_stay.end(), [&](const NotKept& x) { return x.kit == (saved ? *head : extra); }));
                ++gave;
                if (saved) { // unless Ace has stored that piece and may let it go: the head, eyes and hair come first. Nothing else gets its place
                    q.gives_way = {extra};
                    const Plan g = make_plan(now, q);
                    const State there = after_plan(now, g);
                    CHECK(!stored(there, extra) && stored(there, *head) && in(there.find(0xfefd631d)->kits, extra));
                    CHECK(std::any_of(g.will_not_stay.begin(), g.will_not_stay.end(), [&](const NotKept& x) { return x.kit == extra; }));
                    CHECK(std::none_of(g.will_not_stay.begin(), g.will_not_stay.end(), [&](const NotKept& x) { return x.kit == *head; }));
                    q.fixed.push_back(extra);
                    CHECK(!stored(after_plan(now, make_plan(now, q)), extra));
                    now.other_uses.push_back(extra); // the other character needs it
                    CHECK(stored(after_plan(now, make_plan(now, q)), extra) && !stored(after_plan(now, make_plan(now, q)), *head));
                }
            }
        }
        CHECK(gave == 2);
        { // the player has saved the outfit that was on: what the step stored for it stays
            State one = clean(w), two = one;
            two.find(kWornRecord)->kits.push_back({0x12340001}); two.places[11] = 0x12340001;
            State now = two; now.find(0xfefd631d)->kits = two.find(kWornRecord)->kits;
            Request q; q.kind = Request::Kind::Undo; q.before = &one; q.after = &two;
            const State then = after_plan(now, make_plan(now, q));
            CHECK(!in(then.find(kWornRecord)->kits, 0x12340001) && in(then.find(0xfefd631d)->kits, 0x12340001) && then.places[11] == 0x12340001);
        }
    }
}

// "No sunburn": every person, every tick that works for them. The same change without the layers of sunburn, and nothing else is different
static void sunburn()
{
    const auto burnt = [](const KitList& l) { return static_cast<int>(std::count_if(l.begin(), l.end(), [](Kit k) { return is_sunburn(k.id); })); };
    const auto without = [](KitList l) { std::erase_if(l, [](Kit k) { return is_sunburn(k.id); }); return l; };
    int bring = 0, plans = 0, keep = 0, all = 0; // keep: without the tick there is some afterwards, theirs or the own
    for (Who w : {Who::Lucia, Who::Jason}) {
        const State now = clean(w);
        State pale = now; for (auto& r : pale.records) r.kits = without(r.kits);
        CHECK(burnt(now.find(kBaseLook)->kits) == (w == Who::Lucia ? 3 : 1)); // the own faces have some too, and a person keeps them on
        for (auto& p : people()) {
            if (p.who != w) continue;
            int theirs = 0;
            for (Group g : {Group::Face, Group::Hair, Group::Body}) for (Kit k : part_kits(p, g)) if (is_sunburn(k.id)) { ++theirs; CHECK(g == Group::Face); }
            bring += theirs > 0;
            for (int parts = 1; parts < 16; ++parts) {
                if ((parts & possible_parts(p)) != parts) continue;
                if (p.has(kPRecipe) && parts != kAllParts) continue;
                Request r = want(p.id, parts), n = r; n.no_sunburn = true;
                const Plan a = make_plan(now, r), b = make_plan(now, n);
                const State x = after_plan(now, a), y = after_plan(now, b);
                ++plans;
                if (parts == default_parts(p)) { ++all; keep += burnt(x.find(kBaseLook)->kits) > 0; }
                CHECK((a.status == Status::Ready || a.status == Status::NothingToDo) && b.status == Status::Ready);
                int need = 0; std::set<uint32_t> once;
                for (auto& q : x.records) for (Kit k : q.kits) if (is_sunburn(k.id) && needs_place(w, k.id) && once.insert(k.id).second) ++need;
                CHECK(b.needed == a.needed - need); // places are counted without them
                for (auto& q : x.records) CHECK(y.find(q.slot)->kits == (wardrobe_outfit(q.slot) && q.slot != kWornRecord ? q.kits : without(q.kits)));
                std::multiset<uint32_t> px, py; for (uint32_t k : x.places) if (!is_sunburn(k)) px.insert(k); for (uint32_t k : y.places) py.insert(k);
                px.erase(0); py.erase(0);
                CHECK(px == py);
                Request u; u.kind = Request::Kind::Undo; u.before = &now; u.after = &y;
                CHECK(after_plan(y, make_plan(y, u)) == now); // one Undo, exact
                // nothing burnt anywhere before: for somebody who brings none the tick changes nothing at all
                if (!theirs && !p.has(kPRecipe)) { const State c = after_plan(pale, make_plan(pale, r)), d = after_plan(pale, make_plan(pale, n)); CHECK(c == d); }
                // on already: the same person again with the tick takes it off and gives its places back. And again with nothing left to do
                if (theirs && (parts & kFace)) {
                    CHECK(burnt(x.find(kBaseLook)->kits) >= theirs);
                    Request again = n; again.before = &now;
                    const Plan c = make_plan(x, again); const State z = after_plan(x, c);
                    for (auto& q : z.records) CHECK(!burnt(q.kits));
                    CHECK(std::none_of(z.places.begin(), z.places.end(), is_sunburn));
                    Request back; back.kind = Request::Kind::Undo; back.before = &x; back.after = &z;
                    CHECK(after_plan(z, make_plan(z, back)) == x);
                }
            }
        }
        // the own look brings the own ones back
        Request n = want(w == Who::Lucia ? "Bailey" : "Mattia"); n.no_sunburn = true;
        for (auto& p : people()) if (p.who == w && std::string_view(p.name) == n.person) { n.person = p.id; break; }
        const State y = after_plan(now, make_plan(now, n));
        CHECK(!burnt(y.find(kBaseLook)->kits) && head_ids(*find_person(w, n.person)) != head_ids(own_look(w)));
        Request own; own.kind = Request::Kind::OwnLook;
        CHECK(burnt(after_plan(y, make_plan(y, own)).find(kBaseLook)->kits) == (w == Who::Lucia ? 3 : 1));
        // a saved outfit with sunburn is on: it is copied first and stays as it is
        State outfit = now; outfit.active = outfit.last = 0xfefd631d; outfit.find(0xfefd631d)->kits.push_back({0x8f7da6cd});
        const State a = after_plan(outfit, make_plan(outfit, n));
        CHECK(a.active == kWornRecord && !burnt(a.find(kWornRecord)->kits) && in(a.find(kWornRecord)->kits, 0x33333333) && a.find(0xfefd631d)->kits == outfit.find(0xfefd631d)->kits);
        Request u; u.kind = Request::Kind::Undo; u.before = &outfit; u.after = &a; CHECK(after_plan(a, make_plan(a, u)) == outfit);
    }
    std::printf("sunburn: %d people bring some, on %d of %d there is some without the tick, %d plans\n", bring, keep, all, plans);
    CHECK(bring == 7);
}

// A look out of a code: the pieces of a person, without saying whose they are, change exactly the same things
static void guests()
{
    int plain = 0, same_worn = 0, same_plan = 0;
    std::map<std::string, int> odd;
    for (auto& p : people()) {
        if (p.flags & ~static_cast<uint32_t>(kPOwnSkinChoice | kPSkinUnsure | kPFaceOnly) || p.kind == PersonKind::Own) continue;
        ++plain;
        KitList all;
        for (auto* l : {&p.face, &p.hair, &p.body}) for (Kit k : kits(*l)) all.push_back(k);
        const Person& g = add_guest(p.who, p.name, all);
        CHECK(&add_guest(p.who, p.name, all) == &g && find_person(p.who, g.id) == &g && is_guest(g) && !is_guest(p) && !g.model_key);
        CHECK(!find_person(p.who == Who::Lucia ? Who::Jason : Who::Lucia, g.id));
        const auto set = [](const KitList& l) { std::set<uint32_t> s; for (Kit k : l) s.insert(k.id); return s; };
        CHECK(set(kits(g.face)) == set(kits(p.face)) && set(kits(g.hair)) == set(kits(p.hair)) && set(kits(g.body)) == set(kits(p.body)));
        same_worn += set(kits(g.worn)) == set(kits(p.worn));
        if (set(kits(g.worn)) != set(kits(p.worn))) {
            for (uint32_t k : set(kits(g.worn))) if (!in(kits(p.worn), k)) ++odd[std::string("+") + kit_word(p.who, k)];
            for (uint32_t k : set(kits(p.worn))) if (!in(kits(g.worn), k)) ++odd[std::string("-") + kit_word(p.who, k)];
        }
        const State now = clean(p.who);
        const Plan a = make_plan(now, want(p.id)), b = make_plan(now, want(g.id));
        CHECK(b.status == Status::Ready && b.person == &g);
        CHECK(check_face(g, after_plan(now, b).find(kBaseLook)->kits, now.find(kBaseLook)->kits).ok());
        const State x = after_plan(now, a), y = after_plan(now, b);
        same_plan += set(x.find(kBaseLook)->kits) == set(y.find(kBaseLook)->kits);
        Request u; u.kind = Request::Kind::Undo; u.before = &now; u.after = &y;
        CHECK(after_plan(y, make_plan(y, u)) == now);
    }
    std::printf("guests: %d people as a code, the same look for %d, the same pieces worn for %d\n", plain, same_plan, same_worn);
    for (auto& [what, n] : odd) std::printf("  worn %s: %d\n", what.c_str(), n);
    CHECK(same_plan == plain);
    CHECK(!find_person(Who::Lucia, "code-") && !find_person(Who::Lucia, "code-999999") && find_person(Who::Lucia, "vicki"));
}

int main()
{
    data(); faces(); parts_and_options(); places(); undo_places(); wearers(); sunburn(); guests();
    std::printf("swap_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}

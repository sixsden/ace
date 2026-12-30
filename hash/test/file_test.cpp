// The data file: cut, altered and deliberately broken copies are refused or are safe to read. And the answers for known cases.
#include "checks.hpp"
#include <cstring>
#include <random>

using namespace ace::hash;
namespace {
void set(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) { std::memcpy(b.data() + at, &v, 4); }
std::uint32_t get(const std::vector<std::uint8_t>& b, std::size_t at) { std::uint32_t v; std::memcpy(&v, b.data() + at, 4); return v; }
void seal(std::vector<std::uint8_t>& b) // a right checksum, so that the checks behind it are reached
{
    static std::uint32_t table[256];
    if (!table[1]) for (std::uint32_t i = 0; i < 256; ++i) { std::uint32_t c = i; for (int k = 0; k < 8; ++k) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); table[i] = c; }
    std::uint32_t c = ~0u;
    for (std::size_t i = 24; i < b.size(); ++i) c = c >> 8 ^ table[(c ^ b[i]) & 0xFF];
    set(b, 16, ~c);
}
std::size_t touch(const Table& t, std::uint32_t step) // read everything a broken number could send outside the file
{
    std::size_t n = 0;
    for (std::uint32_t i = 0; i < t.size(); i += step) {
        const std::uint32_t k = t.id_at(i);
        for (Who w : {Who::Lucia, Who::Jason}) {
            const Check c = t.check(w, Part::None, hex(k));
            n += c.name.size() + c.where.label.size() + t.slot_name(c.slot).size() + t.part_name(c.part).size() + t.what_name(c.known.what).size() + sentences(t, w, c).size();
            for (auto s : c.versions) n += s & 1;
            n += t.clears({Part::Piece, k}, t.item_slot(w, k));
        }
    }
    for (std::uint32_t i = 0; i < t.slot_count(); ++i) n += t.slot(i).name.size();
    for (std::uint32_t i = 0; i < t.piercing_count(); ++i) n += t.piercing(i).name.size();
    return n;
}
bool says(const std::vector<std::string>& s, const char* words) { for (auto& x : s) if (x.find(words) != std::string::npos) return true; return false; }
} // namespace

int wmain(int argc, wchar_t** argv)
{
    if (argc < 2) return 1;
    const auto file = read_file(argv[1]);
    Table t;
    CHECK(t.open(argv[1]) == FileError::None && t.size() > 60000);
    if (!t.ready()) { std::printf("%s\n", text(t.open(argv[1]))); return 1; }
    CHECK(touch(t, 1) > 0);

    // broken files
    Table bad;
    CHECK(bad.open(L"no such file") == FileError::NoFile && bad.open(static_cast<const wchar_t*>(nullptr)) == FileError::NoFile);
    CHECK(bad.open(nullptr, 0) == FileError::NotATable && bad.open("hello world", 11) == FileError::NotATable);
    std::mt19937 rnd(7);
    for (int i = 0; i < 300; ++i) CHECK(bad.open(file.data(), i < 150 ? static_cast<std::size_t>(i) : rnd() % file.size()) != FileError::None && !bad.ready());
    for (int i = 0; i < 100; ++i) { auto b = file; b[8 + rnd() % (b.size() - 8)] ^= static_cast<std::uint8_t>(1 + rnd() % 255); CHECK(bad.open(b.data(), b.size()) != FileError::None); }
    { auto b = file; set(b, 8, 2); CHECK(bad.open(b.data(), b.size()) == FileError::WrongVersion); }
    CHECK(bad.check(Who::Lucia, Part::Head, "0x1").verdict == Verdict::BadRequest && bad.known(Who::Lucia, 1).known == false && bad.versions(1).empty() && bad.name(1).empty() && bad.slot(0).id == 0 && bad.part_name(Part::Head).empty());
    int refused = 0, safe = 0;
    std::size_t sum = 0;
    for (int i = 0; i < 1200; ++i) {
        auto b = file;
        // aim at the header first, then at the start of every section, then anywhere
        const std::uint32_t s = rnd() % 11, at = get(b, 24 + 8 * s), rows = get(b, 28 + 8 * s);
        const std::size_t where = i % 3 == 0 ? 20 + 4 * (rnd() % 23) : i % 3 == 1 ? at + rnd() % 64 : at + rnd() % (rows + 1);
        const std::uint32_t values[] = {0, 1, 0xffffffff, 0x7fffffff, 0x80000000, static_cast<std::uint32_t>(b.size()), rnd(), get(b, where & ~3u) + 1, get(b, where & ~3u) - 1};
        if (where + 4 > b.size()) continue;
        set(b, where & ~std::size_t{3}, values[rnd() % 9]);
        seal(b);
        if (bad.open(b.data(), b.size()) == FileError::None) { ++safe; sum += touch(bad, 997); } else ++refused;
    }
    CHECK(refused > 300 && safe > 100 && sum > 0);
    std::printf("  altered files with a right checksum: %d refused, %d read without harm\n", refused, safe);

    // what Ace answers
    Check c = t.check(Who::Lucia, Part::None, "809A989F 4B2B0CC9");
    CHECK(c.hash == kBodyPiercings && c.how == How::Line && c.line_state == 0x4b2b0cc9 && c.part == Part::Piece && c.verdict == Verdict::Ok && c.versions.size() == 21 && c.can_add(false));
    CHECK(says(sentences(t, Who::Lucia, c), "21 versions") && t.piercing_count() == 21 && !t.version_name(c.hash, 0x4b2b0cc9).empty());
    CHECK(t.check(Who::Jason, Part::None, "0x809a989f").verdict == Verdict::OtherBody);
    c = t.check(Who::Jason, Part::None, "91AD10A3"); // the biker jacket of the first game test
    CHECK(c.part == Part::Piece && c.slot == 0x022bd537 && c.verdict == Verdict::Ok && c.name.size() > 3 && t.slot_name(c.slot) == "Jacket");
    c = t.check(Who::Jason, Part::Head, "91ad10a3");
    CHECK(c.verdict == Verdict::WrongPart && !c.can_add(true) && c.go_part == Part::Piece && says(sentences(t, Who::Jason, c), "belongs to another part"));
    c = t.check(Who::Lucia, Part::None, "0xaec9b72f"); // the head of Nine1Nine #5
    CHECK(c.part == Part::Head && c.verdict == Verdict::Ok && c.worn);
    CHECK(t.check(Who::Jason, Part::None, "0xaec9b72f").verdict == Verdict::OtherBody);
    c = t.check(Who::Lucia, Part::None, "44E21C90");
    CHECK(c.version_code && !c.can_add(true) && says(sentences(t, Who::Lucia, c), "code of a version"));
    c = t.check(Who::Lucia, Part::Tattoo, "0x12345678");
    CHECK(c.verdict == Verdict::Unknown && !c.can_add(false) && c.can_add(true) && c.name.empty());
    c = t.check(Who::Lucia, Part::None, "0x12345678");
    CHECK(c.part == Part::None && !c.can_add(true) && says(sentences(t, Who::Lucia, c), "Pick the part"));
    CHECK(t.check(Who::Lucia, Part::Beard, "0x12345678").verdict == Verdict::BadRequest);
    for (const char* no : {"", "   ", "0x", "0x123456789", "0xZZ", "0", "00000000", "-2147483649", "4294967296", "a b", "\xff\xfe", "what?"}) CHECK(t.check(Who::Lucia, Part::Head, no).verdict == Verdict::Bad);
    CHECK(t.check(Who::Lucia, Part::Head, std::string(2000, 'a')).verdict == Verdict::Bad);

    // child pieces: never, whatever is ticked, on any part, however it is typed
    int children = 0;
    for (std::uint32_t i = 0; i < t.size(); ++i) if (const std::uint32_t k = t.id_at(i); t.is_child(k)) {
        ++children;
        for (Who w : {Who::Lucia, Who::Jason}) for (int p = 0; p <= 9; ++p) {
            const Part part = static_cast<Part>(p);
            CHECK(!t.check(w, part, hex(k)).can_add(true));
            const std::string typed = hex(k);
            const Wanted want{part, typed, {}, {}, true};
            CHECK(entries(t, w, {&want, 1}).error != Error::None);
            const Entry e{part, k, 0, 0, true};
            CHECK(check_entries(t, w, {&e, 1}) != Error::None);
        }
    }
    CHECK(children >= 166 && says(sentences(t, Who::Lucia, t.check(Who::Lucia, Part::Piece, "0x045F5069")), "child character"));
    // not in Z-ROX's list: a sweatshirt only child models wear, and other versions of heads and clothes of listed pieces
    for (const std::uint32_t k : {0xca9e0ac5u, 0x2982da08u, 0x2fc91cebu, 0x7795059bu, 0x4f107448u, 0x8a6dfb4au, 0xa23818c0u}) CHECK(t.is_child(k));
    // the game's own tags: a skin tone for infants, three hairstyles of the group "kids", a head and a body with only a child's body tag
    for (const std::uint32_t k : {0x10db4714u, 0x20b35510u, 0x4b6daa84u, 0x4b7b8cddu, 0x0d30b509u, 0x25fd1f01u}) CHECK(t.is_child(k) && !t.check(Who::Lucia, Part::None, hex(k)).can_add(true) && !t.check(Who::Jason, Part::None, hex(k)).can_add(true));
    // the bare body, genitals, pubic hair: never, whatever is ticked, on any part. Only the character's own layers may stay
    int bare = 0;
    for (std::uint32_t i = 0; i < t.size(); ++i) for (Who w : {Who::Lucia, Who::Jason}) if (const std::uint32_t k = t.id_at(i); t.is_bare(w, k)) {
        ++bare;
        for (int p = 0; p <= 9; ++p) {
            const Part part = static_cast<Part>(p);
            const std::string typed = hex(k);
            const Wanted want{part, typed, {}, {}, true};
            const Entry e{part, k, 0, 0, true};
            CHECK(!t.check(w, part, typed).can_add(true) && !t.check(w, part, typed).needs_anyway() && entries(t, w, {&want, 1}).error != Error::None && check_entries(t, w, {&e, 1}) != Error::None);
        }
        if (const Layer l = t.layer(k); l.id) { const Entry e{l.part, k, l.many ? 0 : l.id}; CHECK(check_entries(t, w, {&e, 1}) == Error::BareBody); }
    }
    CHECK(bare > 150 && says(sentences(t, Who::Jason, t.check(Who::Jason, Part::None, "0xf0b420a0")), "bare body"));
    for (const std::uint32_t k : {0xc4a50ff5u, 0x5ba5864bu}) CHECK(!t.is_bare(Who::Lucia, k) && t.is_bare(Who::Jason, k)); // her own upper and lower skin
    for (const std::uint32_t k : {0x1058a252u, 0x76978833u, 0x7d49e472u}) CHECK(t.is_bare(Who::Jason, k) && t.is_bare(Who::Lucia, k)); // the game puts them on itself, nobody else has to
    // the color of pubic hair: Z-ROX's list calls four of them a hair color, and as one they took the place of the character's own
    int pubic = 0;
    for (std::uint32_t i = 0; i < t.size(); ++i) for (Who w : {Who::Lucia, Who::Jason}) if (const std::uint32_t k = t.id_at(i); t.layer(k).id == 0xceaa17c8) { ++pubic; CHECK(t.is_bare(w, k)); }
    CHECK(pubic >= 100);
    for (const std::uint32_t k : {0xe272209fu, 0x1093610au, 0x6c3f1c5eu, 0xef908bacu}) for (Who w : {Who::Lucia, Who::Jason}) CHECK(!t.check(w, Part::None, hex(k)).can_add(true) && !t.check(w, Part::HairColour, hex(k)).can_add(true) && says(sentences(t, w, t.check(w, Part::None, hex(k))), "bare body"));
    for (const std::uint32_t k : {0x7cf7e4d7u, 0x6701f054u}) CHECK(!t.is_bare(Who::Jason, k) && t.check(Who::Jason, Part::None, hex(k)).can_add(false)); // hair colors of the same men
    // pieces only Ace's list knows: still "unknown", but with their versions and their place. Two of them here
    c = t.check(Who::Jason, Part::None, "f743d19b");
    CHECK(c.verdict == Verdict::Unknown && c.part == Part::Piece && c.slot == 0x7b3af719 && c.drawing_data && !c.versions.empty() && !c.can_add(false) && c.can_add(true));
    CHECK(t.versions(0xed014ea6).size() == 7 && t.size() > 76000);
    CHECK(!t.is_child(0x57984996) && t.check(Who::Jason, Part::None, "0x57984996").verdict == Verdict::Ok); // a T-shirt two adults wear too
    // the list knows by the game's own tag that both can have it; Save Garage knows it from a look of one of them
    CHECK(t.check(Who::Jason, Part::None, "048030be").verdict != Verdict::OtherBody && t.where(0x0ff162e3).label == "Tattoo, Left Leg");
    CHECK(t.check(Who::Jason, Part::None, "0x809a989f").verdict == Verdict::OtherBody); // and where nothing says so, it stays the other one's
    // no other way of typing it gets past
    for (const char* typed : {"0x2982DA08", "2982da08", " 2982DA08\n", "\"2982DA08\"", "696441352", "=2982DA08:44E21C90", "2982DA08 337B1E77", "12345678 0X2982DA08"})
        for (int p = 0; p <= 9; ++p) {
            const Check x = t.check(Who::Jason, static_cast<Part>(p), typed);
            CHECK(!x.can_add(true) && (x.verdict == Verdict::Bad || (x.child && !x.needs_anyway() && sentences(t, Who::Jason, x).size() == 1)));
            const Wanted want{static_cast<Part>(p), typed, {}, 0x337b1e77, true};
            CHECK(entries(t, Who::Jason, {&want, 1}).error != Error::None);
        }

    // sentences that must not contradict each other
    c = t.check(Who::Jason, Part::None, "0x465593c9"); // a hair colour the game's data calls "browscolor"
    CHECK(c.can_add(false) && says(sentences(t, Who::Jason, c), "This is a color for the brows. It goes under: Hair color.") && !says(sentences(t, Who::Jason, c), "no part"));
    { // plain words for all of them: none from the game's files, and never "another part" when nobody has picked one
        int raw = 0, another = 0, both = 0;
        for (std::uint32_t i = 0; i < t.size(); ++i) for (Who w : {Who::Lucia, Who::Jason}) {
            const Check x = t.check(w, Part::None, hex(t.id_at(i)));
            const auto s = sentences(t, w, x);
            for (const char* word : {"scolor", "rcolor", "_color", "eyecaps", "fingernails", "Related", "Height?", "\"Tip\"", "Orifices", "The game uses it for \""}) raw += says(s, word);
            another += says(s, "another part");
            both += says(s, "can't go on") + says(s, "It fits") + says(s, "can't put this on") > 1;
        }
        CHECK(raw == 0 && another == 0 && both == 0);
        const auto eyes = sentences(t, Who::Lucia, t.check(Who::Lucia, Part::None, "ffff1c31"));
        CHECK(eyes.size() == 1 && eyes[0] == "Ace can't put this on: it is eyes.");
    }
    c = t.check(Who::Jason, Part::Overlay, "0xa91a1d63"); // the item list: a tattoo. The game's data: an overlay
    CHECK(c.verdict == Verdict::WrongPart && !says(sentences(t, Who::Jason, c), "The game puts it here"));
    CHECK(!says(sentences(t, Who::Lucia, t.check(Who::Lucia, Part::None, "809A989F 4B2B0CC9")), "keep Base") && says(sentences(t, Who::Lucia, t.check(Who::Lucia, Part::None, "809A989F")), "keep Base"));
    c = t.check(Who::Jason, Part::Head, "0x00078a6c");
    CHECK(c.known.what == What::Item && says(sentences(t, Who::Jason, c), "isn't part of a look") && !says(sentences(t, Who::Jason, c), "another part"));

    { // where the game wears the other kinds: its own category, the group, and if several go together
        const auto is = [&](std::uint32_t kit, std::uint32_t id, Part part, bool many = false) { const Layer l = t.layer(kit); return l.id == id && l.part == part && l.many == many; };
        CHECK(is(0xaec9b72f, 0x378ad10c, Part::FaceLayer) && is(0x56fa904d, 0xea24b45e, Part::FaceLayer) && is(0x9bb292b4, 0x96edae5c, Part::FaceLayer) && is(0x73c1edb8, 0x83a664e7, Part::FaceLayer));
        CHECK(is(0x776b20b8, 0xbc5d1108, Part::HairLayer) && is(0xc8c73da0, 0x904bb7ce, Part::BodyLayer) && is(0x70dae552, 0xc9469a2b, Part::BodyLayer) && t.layer(0x12345678).id == 0);
        CHECK(t.layer_named(0x1b2ae76c).part == Part::WornLayer && t.layer_named(0).id == 0 && t.layer_named(0x12345678).id == 0);
        const auto says_no = [&](Who w, Entry e) { return check_entries(t, w, std::span(&e, 1)); };
        CHECK(says_no(Who::Lucia, {Part::FaceLayer, 0x56fa904d, 0xea24b45e}) == Error::None);
        CHECK(says_no(Who::Lucia, {Part::HairLayer, 0x56fa904d, 0xea24b45e}) == Error::BadRequest && says_no(Who::Lucia, {Part::FaceLayer, 0x56fa904d, 0x96edae5c}) == Error::BadRequest && says_no(Who::Lucia, {Part::FaceLayer, 0x56fa904d}) == Error::BadRequest);
        CHECK(says_no(Who::Lucia, {Part::FaceLayer, 0x12345678, 0xea24b45e}) == Error::BadRequest && says_no(Who::Lucia, {Part::FaceLayer, 0x12345678, 0x99999999}) == Error::BadRequest && says_no(Who::Lucia, {Part::None, 0x56fa904d}) == Error::BadRequest);
        for (std::uint32_t i = 0; i < t.size(); ++i) if (const std::uint32_t k = t.id_at(i); t.is_child(k)) if (const Layer l = t.layer(k); l.id)
            for (Who w : {Who::Lucia, Who::Jason}) CHECK(says_no(w, {l.part, k, l.many ? 0 : l.id}) == Error::ChildPiece);
    }
    // the picked list and the remembered list
    std::vector<Entry> list;
    CHECK(add(list, {Part::Head, 1}) && add(list, {Part::Head, 2}) && list.size() == 1 && list[0].kit == 2);
    CHECK(add(list, {Part::Overlay, 3}) && add(list, {Part::Overlay, 4}) && add(list, {Part::Piece, 5}) && add(list, {Part::Piece, 6}) && list.size() == 5);
    CHECK(add(list, {Part::Piece, 7, 0x022bd537}) && add(list, {Part::Piece, 8, 0x022bd537}) && list.size() == 6 && add(list, {Part::Tattoo, 4}) && list.size() == 6);
    for (std::uint32_t i = 0; list.size() < kMaxCustom; ++i) CHECK(add(list, {Part::Overlay, 100 + i}));
    CHECK(!add(list, {Part::Overlay, 9999}) && list.size() == kMaxCustom && add(list, {Part::Head, 9}) && list.size() == kMaxCustom);
    std::vector<Remembered> kept;
    for (std::uint32_t i = 1; i <= 70; ++i) CHECK(remember(kept, {Part::Overlay, i}));
    CHECK(kept.size() == kMaxRemembered && kept[0].kit == 7 && remember(kept, {Part::Head, 20}) && kept.size() == 64 && kept.back().part == Part::Head);

    CHECK(piercing_entry(0x4b2b0cc9).state == 0x4b2b0cc9 && piercing_entry(ace::swap::kBaseState).state == 0 && piercing_now({{1}, {kBodyPiercings, 5}}) == 5 && piercing_now({{1}}) == 0);
    for (auto e : {Error::BadRequest, Error::HashBad, Error::WrongPart, Error::OtherBody, Error::Unknown, Error::NoFace, Error::ChildPiece, Error::VersionCode, Error::NoMemory, Error::BareBody}) CHECK(!sentence(t, Who::Lucia, e, 5).empty());
    { // the kept list as the person swap wants it: put on every part, then her own look comes back and nothing is left
        using namespace ace::swap;
        const std::vector<Remembered> list_on{{0x11, Part::Head}, {0x12, Part::Brows}, {0x13, Part::Beard}, {0x14, Part::Overlay}, {0x15, Part::Skin},
            {0x16, Part::Hair}, {0x17, Part::HairColour}, {0x18, Part::Tattoo}, {0x19, Part::Piece, 0x022bd537}};
        const auto l = for_swap(t, list_on);
        const int want[] = {kFace, kFace, kFace, kFace, kFace, kHair, kHair, kBody, 0};
        CHECK(l.size() == list_on.size());
        for (std::size_t i = 0; i < l.size(); ++i) CHECK(l[i].kit == list_on[i].kit && l[i].part == want[i]);
        State s; s.who = Who::Lucia;
        s.records = {{kBaseLook, {{0xaec9b72f}, {0x11}, {0x16}, {0x18}}}, {kWornRecord, {{0x19}}}};
        CHECK(still_on(s, list_on) == std::vector<Remembered>({list_on[0], list_on[5], list_on[7], list_on[8]}));
        ace::swap::Request r; r.kind = ace::swap::Request::Kind::OwnLook; r.custom = l;
        const auto plan = make_plan(s, r);
        CHECK(plan.status == ace::swap::Status::Ready && still_on(after_plan(s, plan), list_on).empty());
        r.parts = kHair;
        CHECK(still_on(after_plan(s, make_plan(s, r)), list_on) == std::vector<Remembered>({list_on[0], list_on[7]}));
        s.records.push_back({0xfefd631d, {}, false});
        CHECK(still_on(s, list_on) == list_on);
    }
    std::printf("file_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}

// Every sentence a player reads about a typed hash.
#include "internal.hpp"

namespace ace::hash {
namespace {
const char* whose(Who who) noexcept { return who == Who::Lucia ? "Lucia" : "Jason"; }
const char* other(Who who) noexcept { return who == Who::Lucia ? "Jason" : "Lucia"; }
std::string place_text(const Table& t, Part part, std::uint32_t slot)
{
    std::string s(t.part_name(part));
    if (part == Part::Piece) s += slot ? ", " + std::string(t.slot_name(slot)) : ", beside the clothes";
    return s;
}
// what it is, after "it is": the player's words, never the ones from the game's files
const char* thing(What what) noexcept
{
    switch (what) {
    case What::Head: return "a face";
    case What::Eyes: return "eyes";
    case What::Hair: return "hair";
    case What::HairColour: return "a hair color";
    case What::Brows: return "brows";
    case What::Beard: return "a beard";
    case What::BeardColour: return "a beard color";
    case What::Lashes: return "lashes";
    case What::Overlay: return "make-up or something on the skin";
    case What::Skin: return "skin";
    case What::Tattoo: return "a tattoo";
    case What::Piece: return "a piece of clothing";
    case What::Hands: return "hands";
    case What::Feet: return "feet";
    case What::Body: return "a body shape";
    case What::Teeth: return "teeth or a part of the eyes";
    case What::Item: return "an item that isn't part of a look";
    case What::None: break;
    }
    return "something else";
}
const char* thing(const Where& w) noexcept // only for what no part of the page takes
{
    static constexpr std::pair<std::string_view, const char*> words[] = {
        {"browscolor", "a color for the brows"}, {"lashescolor", "a color for the lashes"}, {"lashes", "lashes"}, {"eyes", "eyes"}, {"eyecaps", "a part of the eyes"},
        {"teeth", "teeth"}, {"fingernails", "nails"}, {"beard", "a beard"}, {"Nipple", "a detail of the chest"}, {"Breast", "a body shape"}, {"Butt", "a body shape"},
        {"Hip", "a body shape"}, {"Thigh", "a body shape"}};
    for (const auto& [begins, says] : words) if (w.label.starts_with(begins)) return says;
    return nullptr;
}
} // namespace

std::string sentence(const Table& t, Who who, Error error, std::uint32_t hash, What what) noexcept
{
    try {
        const std::string h = hash ? hex(hash) + ": " : "";
        switch (error) {
        case Error::None: return {};
        case Error::BadRequest: return h + "These hashes can't go on together. Use one hash per part, one per slot, and 32 at most.";
        case Error::HashBad: return "That isn't a hash. Type 0x and up to 8 hex digits, 8 hex digits, a whole number, or a name.";
        case Error::WrongPart:
            if (what == What::None && hash) what = t.known(who, hash).what;
            if (what == What::Item) return h + "This is an item that isn't part of a look.";
            return h + "This belongs to another part: it is " + thing(what) + ".";
        case Error::OtherBody: return h + "This is made for " + other(who) + "'s body. It can't go on " + whose(who) + ".";
        case Error::Unknown: return h + "Ace doesn't know this hash. Tick \"" + kAnyway + "\" first.";
        case Error::NoFace: return h + "This would leave " + whose(who) + " without a face. Nothing was changed.";
        case Error::ChildPiece: return h + "This is a child character's piece, or may be one. Ace never puts it on.";
        case Error::BareBody: return h + "This belongs to the bare body. Ace never puts it on.";
        case Error::VersionCode: return h + "This is the code of a version (a color or style), not a piece. Type the piece's own hash, then pick the version.";
        case Error::NoMemory: return "Not enough memory. Nothing was changed.";
        }
    } catch (...) {}
    return {};
}

std::string version_text(const Table& t, std::uint32_t kit, std::uint32_t state) noexcept
{
    try {
        const std::string n(t.version_name(kit, state));
        if (state == swap::kBaseState) return "Base" + (n.empty() ? "" : ": " + n) + " (" + hex(state) + ")";
        return (n.empty() ? "Unnamed version" : n) + " (" + hex(state) + ")";
    } catch (...) { return {}; }
}

std::vector<std::string> sentences(const Table& t, Who who, const Check& c) noexcept
{
    try {
        std::vector<std::string> s;
        if (c.verdict == Verdict::BadRequest) return {std::string(who == Who::Lucia ? "Lucia doesn't have this part." : "This part can't be used.")};
        if (c.verdict == Verdict::Bad) return {sentence(t, who, Error::HashBad)};
        if (c.child) return {sentence(t, who, Error::ChildPiece)};
        if (c.bare) return {sentence(t, who, Error::BareBody)};
        if (c.how == How::Decimal) s.push_back("Read as a whole number.");
        if (c.how == How::Name) s.push_back("Read as a name the game turns into a hash.");
        if (c.how == How::Line) s.push_back("Read from the pasted line." + (c.line_state ? " Version " + version_text(t, c.hash, c.line_state) + " is picked." : std::string()));
        if (c.version_code) { s.push_back(sentence(t, who, Error::VersionCode)); return s; }
        const bool ok = c.verdict == Verdict::Ok;
        // where the game's data and the item list name different parts, only the list's counts: the other one is refused
        const bool says_other = c.go_part != Part::None && c.known.known && !(c.known.parts & bit(c.go_part));
        bool same = false; // the picked part is the game's own: one short sentence says both
        bool no_part = false;
        const bool open = c.verdict == Verdict::Unknown; // nobody knows whether it fits: then everything that helps to decide is said
        if (c.verdict == Verdict::OtherBody) return {sentence(t, who, Error::OtherBody)};
        if (c.where.part == Part::Beard && who == Who::Lucia && !ok) { s.push_back("This is a beard. Only Jason can have one."); return s; }
        if (c.where.found && !says_other && (ok || open || c.go_part != Part::None)) {
            if (c.go_part != Part::None) {
                same = c.go_part == c.part && (c.part != Part::Piece || c.slot == c.go_slot);
                if (!same) s.push_back("The game puts it here: " + place_text(t, c.go_part, c.go_slot) + ".");
                else if (!ok) s.push_back("The game uses it for this part.");
            } else if (const char* is = thing(c.where)) {
                const bool many = !std::string_view(is).starts_with("a ");
                const std::string it = std::string(many ? "These are " : "This is ") + is + ". ";
                if (ok) { s.push_back(it + (many ? "They go" : "It goes") + " under: " + std::string(t.part_name(c.part)) + "."); same = true; }
                else { s.push_back(it + "There is no part for that here."); no_part = true; }
            } else s.push_back("The game's data doesn't say which part it is for.");
        }
        const bool said = same && c.go_part == Part::None;
        switch (c.verdict) {
        case Verdict::Ok: if (!said) s.push_back(same ? "This is the right part for it." : "It fits this part."); break;
        case Verdict::WrongPart: {
            const char* is = c.go_part == Part::None && !says_other ? thing(c.where) : nullptr; // the game's own word is the closer one
            if (c.part == Part::None) s.push_back(std::string("Ace can't put this on: it is ") + (is ? is : thing(c.known.what)) + "."); // the player picked no part
            else s.push_back(is ? std::string("This belongs to another part: it is ") + is + "." : sentence(t, who, Error::WrongPart, 0, c.known.what));
            break;
        }
        default:
            s.push_back("Ace doesn't know this hash, so it can't check that it fits.");
            if (c.part == Part::None) s.push_back(no_part ? "You can still pick a part yourself." : "Pick the part yourself.");
        }
        if ((c.verdict == Verdict::Ok || c.verdict == Verdict::Unknown) && c.versions.size() > 1)
            s.push_back("It comes in " + std::to_string(c.versions.size()) + (c.line_state ? " versions." : " versions. Pick one, or keep Base."));
        return s;
    } catch (...) { return {}; }
}

} // namespace ace::hash

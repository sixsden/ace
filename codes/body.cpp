// Ace share codes: body sliders. See body.hpp. Mirrors SaveGarage's ui/app.js (clShapeCode, clShapeRead) and
// engine/charlooks.py (BODY SLIDERS).
#include "body.hpp"

#include <cmath>
#include <iterator>

namespace ace::codes {
namespace {

#include "generated/body_tables.inc"

static_assert(std::size(body_slider_list) == kBodySliders);
static_assert(std::size(body_shape_kits) == std::size(body_shape_sliders));

constexpr std::size_t kKitDigits = 8;
constexpr std::string_view kHead = "SGBODY";
constexpr std::string_view kHead1 = "SGBODY1-";

// ---------------------------------------------------------------- kits
constexpr std::uint8_t kNoSlider = 255;

// The slider whose layer a kit is on, kNoSlider for a body-shape kit of another layer, nothing for any other kit.
std::optional<std::uint8_t> shape_kit(std::uint32_t kit) noexcept {
    const auto it = std::lower_bound(std::begin(body_shape_kits), std::end(body_shape_kits), kit);
    if (it == std::end(body_shape_kits) || *it != kit) return std::nullopt;
    return body_shape_sliders[it - std::begin(body_shape_kits)];
}
bool on_slider_layer(std::uint32_t kit) noexcept { return shape_kit(kit).value_or(kNoSlider) != kNoSlider; }

const BodyStep* find_step(std::size_t slider, std::uint32_t kit) noexcept {
    for (const BodyStep& step : body_slider_list[slider].steps)
        if (step.kit == kit) return &step;
    return nullptr;
}
// The slider a kit is a step of.
std::optional<std::size_t> slider_of_step(std::uint32_t kit) noexcept {
    const std::uint8_t slider = shape_kit(kit).value_or(kNoSlider);
    if (slider == kNoSlider || find_step(slider, kit) == nullptr) return std::nullopt;
    return slider;
}
// The slider of a layer when `kit` is one of its steps or 0.
std::optional<std::size_t> checked_slider(std::uint32_t layer, std::uint32_t kit) noexcept {
    const auto slider = find_body_slider(layer);
    if (!slider || (kit != 0 && find_step(*slider, kit) == nullptr)) return std::nullopt;
    return slider;
}

// ---------------------------------------------------------------- text
constexpr char kOther = '\x01';        // any character that can't be part of a code
constexpr char kInvisible = '\x02';
constexpr char kDash = '\x03';         // a dash that is not the ASCII one

struct Plain {
    std::string text;                  // one char for each character: ASCII, ' ' for every space, or one of the above
    std::size_t utf16 = 0;             // the length JavaScript gives the text
};

char plain_char(char32_t c) noexcept {
    if ((c >= 0x09 && c <= 0x0d) || c == 0x20 || c == 0xa0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 ||
        c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000 || c == 0xfeff)
        return ' ';                    // JavaScript's \s
    if (c > 0x20 && c < 0x7f) return static_cast<char>(c);
    if (c == 0xad || (c >= 0x200b && c <= 0x200f) || (c >= 0x2060 && c <= 0x2064)) return kInvisible;
    if ((c >= 0x2010 && c <= 0x2015) || c == 0x2212 || c == 0xfe58 || c == 0xfe63 || c == 0xff0d) return kDash;
    return kOther;
}

Plain to_plain(std::string_view s) {
    Plain out;
    out.text.reserve(s.size());
    for (std::size_t at = 0; at < s.size();) {
        const auto lead = static_cast<unsigned char>(s[at]);
        const std::size_t size = lead < 0x80 ? 1 : lead >= 0xc2 && lead <= 0xdf ? 2 : (lead & 0xf0) == 0xe0 ? 3 : lead >= 0xf0 && lead <= 0xf4 ? 4 : 0;
        char32_t c = lead < 0x80 ? lead : lead & (0x7fu >> size);
        std::size_t used = 1;
        while (used < size && at + used < s.size() && (static_cast<unsigned char>(s[at + used]) & 0xc0) == 0x80)
            c = (c << 6) | (static_cast<unsigned char>(s[at + used++]) & 0x3f);
        if (used != size || (size == 3 && c < 0x800) || (size == 4 && c < 0x10000)) c = 0xfffd;   // damaged, or overlong
        if (c == 0x2026) out.text += "...";                // an ellipsis: where someone cut the code
        else out.text += plain_char(c);
        out.utf16 += c > 0xffff ? 2 : 1;
        at += used;
    }
    return out;
}

constexpr char lower(char c) noexcept { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
constexpr bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }
constexpr bool is_alnum(char c) noexcept { return is_digit(c) || (lower(c) >= 'a' && lower(c) <= 'z'); }
constexpr bool is_hex(char c) noexcept { return is_digit(c) || (c >= 'a' && c <= 'f'); }
constexpr char code_char(char c) noexcept { return lower(c) == 'o' ? '0' : lower(c); }     // no hex digit is an O

bool starts_with_head(std::string_view s, std::string_view head) noexcept {
    return s.size() >= head.size() && std::equal(head.begin(), head.end(), s.begin(), [](char a, char b) { return lower(a) == lower(b); });
}

// How far `s` goes on as "<kit>.<kit>...", ending in a whole kit or not.
std::size_t code_like(std::string_view s) noexcept {
    std::size_t n = 0;
    while (n < s.size() && (n % (kKitDigits + 1) == kKitDigits ? s[n] == '.' : is_hex(s[n]))) ++n;
    return n;
}
constexpr bool whole_kits(std::size_t n) noexcept { return n % (kKitDigits + 1) == kKitDigits; }

std::uint32_t kit_at(std::string_view digits) noexcept {
    std::uint32_t kit = 0;
    for (const char c : digits.substr(0, kKitDigits)) kit = (kit << 4) | static_cast<std::uint32_t>(is_digit(c) ? c - '0' : c - 'a' + 10);
    return kit;
}

// `kits` is "<kit>.<kit>..." in whole kits. Stops at the first bad one, so at most 36 are looked at.
Result<BodyShape> body_of(std::string_view kits) noexcept {
    BodyShape shape;
    for (std::size_t at = 0; at < kits.size(); at += kKitDigits + 1) {
        const std::uint32_t kit = kit_at(kits.substr(at));
        const auto slider = slider_of_step(kit);
        if (!slider) return Error::share_checksum;
        if (shape.kit(*slider) != 0) return Error::share_bad_code;
        if (const Error e = shape.set(body_slider_list[*slider].layer, kit); e != Error::none) return e;
    }
    return shape;
}

constexpr std::size_t kMaxCodeChars = 8 + 64 * 9;          // SaveGarage's CL_CODE_MAX and CL_CODE_TYPED
constexpr std::size_t kMaxTypedChars = kMaxCodeChars + 128;

Result<BodyShape> read_strict(const Plain& plain) {
    if (plain.utf16 > kMaxTypedChars) return Error::share_too_long;
    std::string text;
    for (const char c : plain.text)
        if (c != ' ') text += c;
    if (text.empty()) return Error::share_empty;
    if (text.size() > kMaxCodeChars) return Error::share_too_long;
    if (!starts_with_head(text, kHead1)) return Error::share_not_code;
    std::string kits = text.substr(kHead1.size());
    for (char& c : kits) c = code_char(c);
    if (code_like(kits) != kits.size() || !whole_kits(kits.size())) return Error::share_checksum;
    return body_of(kits);
}

// Whether something that belongs to a code stands on its own anywhere in the text. share_bad_code: a slider step.
// share_checksum: what looks like a kit with a wrong, missing or extra digit, 6 to 10 hex digits that are no plain word.
Error leftover(std::string_view text) noexcept {
    Error found = Error::none;
    for (std::size_t at = 0; at < text.size();) {
        std::size_t end = at;
        while (end < text.size() && is_alnum(text[end])) ++end;
        char word[kKitDigits + 2];
        const std::size_t size = end - at;
        if (size >= kKitDigits - 2 && size <= std::size(word)) {
            std::transform(text.begin() + at, text.begin() + end, word, code_char);
            if (std::all_of(word, word + size, is_hex)) {
                if (size == kKitDigits && slider_of_step(kit_at({word, kKitDigits}))) return Error::share_bad_code;
                if (std::any_of(text.begin() + at, text.begin() + end, is_digit)) found = Error::share_checksum;
            }
        }
        at = end + 1;
    }
    return found;
}

// The code whose kits start at `at`. A chat may break it with spaces anywhere, and words may follow it, so it is the
// longest run of pieces that is whole kits. There is no checksum to tell a short reading from the right one, so when
// anything after it looks like more of a code the answer is an error. share_empty: no kit follows at all.
Result<BodyShape> read_kits(std::string_view text, std::size_t at) {
    std::string joined;
    std::size_t best = 0, best_at = 0;
    for (std::size_t valid = 0; valid == joined.size() && valid <= kMaxCodeChars;) {
        while (at < text.size() && text[at] == ' ') ++at;
        const std::size_t start = at;
        while (at < text.size() && (is_alnum(text[at]) || text[at] == '.')) joined += code_char(text[at++]);
        if (at == start) break;
        valid = code_like(joined);
        if (valid == joined.size() && whole_kits(valid)) {
            best = valid;
            best_at = at;
        }
    }
    if (code_like(joined) < kKitDigits) return Error::share_empty;
    if (best == 0 || (best < joined.size() && joined[best] == '.')) return Error::share_checksum;
    std::size_t next = best_at;                            // "<kit>*.<kit>" is a code with a wrong character in it
    while (next < text.size() && text[next] != '.' && !is_alnum(text[next])) ++next;
    if (next + 1 < text.size() && text[next] == '.' && is_alnum(text[next + 1])) return Error::share_checksum;
    auto body = body_of(std::string_view(joined).substr(0, best));
    if (!body) return body;
    if (const Error e = leftover(text.substr(best_at)); e != Error::none) return e;
    return body;
}

Result<BodyShape> read_pasted(const Plain& plain) {
    std::string text;
    for (const char c : plain.text)
        if (c != kInvisible) text += c == kDash ? '-' : c;
    if (text.find_first_not_of(' ') == std::string::npos) return Error::share_empty;
    bool head_only = false;
    for (std::size_t at = 0; at + kHead.size() < text.size(); ++at) {
        const std::string_view rest = std::string_view(text).substr(at);
        if (!starts_with_head(rest, kHead)) continue;
        if (at > 0 && is_alnum(text[at - 1])) continue;
        std::size_t end = kHead.size();
        while (end < rest.size() && is_digit(rest[end])) ++end;
        const std::string_view version = rest.substr(kHead.size(), end - kHead.size());
        while (end < rest.size() && rest[end] == ' ') ++end;
        if (version.empty() || end == rest.size() || rest[end] != '-') continue;
        if (version != "1") return Error::share_version;
        auto body = read_kits(text, at + end + 1);
        if (body.error() != Error::share_empty) return body;   // the first code decides, a damaged one too
        head_only = true;                                      // words about codes: "SGBODY1-..."
    }
    return head_only ? Error::share_checksum : Error::share_not_code;
}

// Runs a function that may run out of memory and turns that into an error.
template <class F>
auto guarded(F&& work) noexcept -> decltype(work()) {
    try {
        return work();
    } catch (...) {
        return Error::no_memory;
    }
}

template <std::size_t N>
bool in(const std::uint32_t (&sorted)[N], std::uint32_t kit) noexcept {
    return std::binary_search(std::begin(sorted), std::end(sorted), kit);
}
}  // namespace

// ---------------------------------------------------------------- the sliders
std::span<const BodySlider, kBodySliders> body_sliders() noexcept { return body_slider_list; }

std::optional<std::size_t> find_body_slider(std::uint32_t layer) noexcept {
    for (std::size_t i = 0; i < kBodySliders; ++i)
        if (body_slider_list[i].layer == layer) return i;
    return std::nullopt;
}

std::string_view body_error_message(Error e) noexcept {
    switch (e) {
    case Error::share_empty: return "There is no body here yet: nothing was pasted, or every slider is neutral.";
    case Error::share_too_long: return "That text is too long to be a body code. Copy only the code and try again.";
    case Error::share_not_code: return "No body code was found. A body code starts with SGBODY1-.";
    case Error::share_version: return "This body code was made with a newer version. Update Ace, then try again.";
    case Error::share_checksum: return "Part of this body code is wrong, missing or cut off. Copy the whole code again.";
    case Error::share_bad_code: return "This sets a slider twice or holds more than one body code. Copy just one whole code.";
    case Error::share_unsupported: return "That is not a body slider Ace knows, or not one of its amounts, so it was not used.";
    default: return error_message(e);
    }
}

// ---------------------------------------------------------------- a body
Error BodyShape::set(std::uint32_t layer, std::uint32_t kit) noexcept {
    const auto slider = checked_slider(layer, kit);
    if (!slider) return Error::share_unsupported;
    kits_[*slider] = kit;
    return Error::none;
}
std::optional<int> BodyShape::tenths(std::size_t slider) const noexcept {
    const std::uint32_t k = kit(slider);
    const BodyStep* step = k != 0 ? find_step(slider, k) : nullptr;
    return step != nullptr ? std::optional<int>(step->tenths) : std::nullopt;
}
std::size_t BodyShape::count() const noexcept {
    return kBodySliders - static_cast<std::size_t>(std::count(kits_.begin(), kits_.end(), 0u));
}

Result<NearestStep> nearest_body_step(std::uint32_t layer, double amount) noexcept {
    const auto slider = find_body_slider(layer);
    if (!slider || !std::isfinite(amount)) return Error::share_unsupported;
    amount = std::clamp(amount, -2.0, 2.0);                // past every slider's range, and still exact
    constexpr double kSame = 0.0005;                       // a live value is a float, so 0.3 is not exactly 0.3
    NearestStep best;                                      // neutral, the answer for 0 when no step is 0.0
    double distance = std::abs(amount);
    bool zero_step = false;
    for (const BodyStep& step : body_slider_list[*slider].steps) zero_step |= step.tenths == 0;
    if (zero_step) distance = HUGE_VAL;
    for (const BodyStep& step : body_slider_list[*slider].steps) {
        const double d = std::abs(amount - step.tenths / 10.0);
        const bool tie = std::abs(d - distance) < 1e-9;
        if (tie ? std::abs(step.tenths) < std::abs(best.tenths) : d < distance) {
            best = {step.kit, step.tenths, false};
            distance = d;
        }
    }
    best.snapped = distance > kSame;
    return best;
}

// ---------------------------------------------------------------- codes
Result<BodyShape> read_body_code(std::string_view pasted) noexcept {
    return guarded([&]() -> Result<BodyShape> {
        if (pasted.size() > kMaxBodyPaste) return Error::share_too_long;
        const Plain plain = to_plain(pasted);
        auto body = read_strict(plain);
        return body ? body : read_pasted(plain);
    });
}

Result<BodyShape> read_body_code_strict(std::string_view text) noexcept {
    return guarded([&]() -> Result<BodyShape> {
        if (text.size() > kMaxBodyPaste) return Error::share_too_long;
        return read_strict(to_plain(text));
    });
}

Result<std::string> write_body_code(const BodyShape& shape) noexcept {
    return guarded([&]() -> Result<std::string> {
        std::string code;
        for (std::size_t i = 0; i < kBodySliders; ++i) {
            const std::uint32_t kit = shape.kit(i);
            if (kit == 0) continue;
            code += code.empty() ? kHead1 : ".";
            for (int shift = 28; shift >= 0; shift -= 4) code += "0123456789abcdef"[(kit >> shift) & 15];
        }
        if (code.empty()) return Error::share_empty;
        return code;
    });
}

// ---------------------------------------------------------------- look records
BodyReading read_body_sliders(std::span<const Garment> kits) noexcept {
    BodyReading out;
    for (const Garment& g : kits) {
        if (const auto slider = slider_of_step(g.item)) {
            out.repeated += out.shape.kit(*slider) != 0;
            (void)out.shape.set(body_slider_list[*slider].layer, g.item);      // can't fail: it is one of its steps
        } else {
            out.unlisted += on_slider_layer(g.item);
        }
    }
    return out;
}

BodyPick::BodyPick(const BodyShape& body) noexcept {
    for (std::size_t i = 0; i < kBodySliders; ++i) kits_[i] = body.kit(i);
}
Error BodyPick::set(std::uint32_t layer, std::uint32_t kit) noexcept {
    const auto slider = checked_slider(layer, kit);
    if (!slider) return Error::share_unsupported;
    kits_[*slider] = kit;
    return Error::none;
}

Result<BodyEdit> apply_body_pick(Character who, std::span<const Garment> kits, const BodyPick& pick) noexcept {
    return guarded([&]() -> Result<BodyEdit> {
        std::vector<const BodySlider*> by_layer;           // the picked steps go in in the order of their layers
        bool any = false;
        for (std::size_t i = 0; i < kBodySliders; ++i) {
            any |= pick.kit(i).has_value();
            if (pick.kit(i).value_or(0) != 0) by_layer.push_back(&body_slider_list[i]);
        }
        BodyEdit out;
        if (!any) {
            out.kits.assign(kits.begin(), kits.end());
            return out;
        }
        std::sort(by_layer.begin(), by_layer.end(), [](const auto* a, const auto* b) { return a->layer < b->layer; });

        // Where they go: after the last body-shape kit, or the last body kit of a body without one, but before the first
        // hair or beard kit.
        const bool lucia = who == Character::lucia;
        std::size_t after_shape = 0, after_body = 0, groom = kits.size();
        for (std::size_t i = 0; i < kits.size(); ++i) {
            const std::uint32_t kit = kits[i].item;
            if (shape_kit(kit)) after_shape = i + 1;
            else if (lucia ? in(body_lucia_body, kit) : in(body_jason_body, kit)) after_body = i + 1;
            if (groom == kits.size() && (lucia ? in(body_lucia_groom, kit) : in(body_jason_groom, kit))) groom = i;
        }
        const std::size_t place = after_shape != 0 ? after_shape : after_body;
        if (place == 0) {
            out.kits.assign(kits.begin(), kits.end());
            out.placed = by_layer.empty();
            return out;
        }
        const std::size_t at = std::min(place, groom);

        const auto stays = [&](const Garment& g) {
            const std::uint8_t slider = shape_kit(g.item).value_or(kNoSlider);
            return slider == kNoSlider || !pick.kit(slider);
        };
        out.kits.reserve(kits.size() + by_layer.size());
        const auto before = kits.first(at), behind = kits.subspan(at);
        std::copy_if(before.begin(), before.end(), std::back_inserter(out.kits), stays);
        std::copy_if(behind.begin(), behind.end(), std::back_inserter(out.kits),
                     [&](const Garment& g) { return on_slider_layer(g.item) && stays(g); });
        for (const BodySlider* slider : by_layer)
            out.kits.push_back({*pick.kit(static_cast<std::size_t>(slider - body_slider_list)), kSliderState});
        std::copy_if(behind.begin(), behind.end(), std::back_inserter(out.kits),
                     [](const Garment& g) { return !on_slider_layer(g.item); });
        return out;
    });
}

}  // namespace ace::codes

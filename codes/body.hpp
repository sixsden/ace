// Ace share codes: body sliders. Reads and writes SaveGarage's body code, "SGBODY1-<kit>.<kit>...", and puts sliders into
// a character's look record in the place SaveGarage puts them.
//
// The code is SaveGarage's own (1.69.1, ui/app.js clShapeCode and clShapeRead; engine/charlooks.py body_shape and
// engine/bodysliders.json). It is written exactly as there, so SaveGarage reads what Ace writes and the other way round.
// It holds no name, no character (a code works for Lucia and Jason) and NO CHECKSUM. Every kit has to be a known step, so
// a wrong digit is caught, but a whole ".kit" lost from the end is not: show count() and the amounts before applying.
//
// The game's body has 35 sliders. Each has fixed steps, each step is one kit, and a look record holds at most one kit for
// each slider. No kit means neutral: the part is as the character's build makes it. A code sets the whole body, so a
// slider it doesn't name becomes neutral.
//
// No function throws, keeps state or touches the game. All of them may be called from any thread. For the sentence to
// show the player use body_error_message, not Result::message, which speaks of outfits and cars.
#pragma once

#include "outfits.hpp"

namespace ace::codes {

inline constexpr std::size_t kBodySliders = 35;
inline constexpr std::size_t kMaxBodyPaste = 6000;             // bytes
inline constexpr std::uint32_t kSliderState = 0x44e21c90;      // the state a slider kit is written with

// ---------------------------------------------------------------- the sliders
struct BodyStep {
    std::uint32_t kit;
    std::int8_t tenths;                // the amount, -10 to 10 for -1.0 to +1.0
};
struct BodySlider {
    std::uint32_t layer;
    std::string_view name;             // SaveGarage's English name, "Chest: volume"
    std::span<const BodyStep> steps;   // 5 to 21, rising
};

// All sliders, in the order of a code. A slider's place here is its number below.
std::span<const BodySlider, kBodySliders> body_sliders() noexcept;
std::optional<std::size_t> find_body_slider(std::uint32_t layer) noexcept;

// share_unsupported: a layer that is no slider, or a kit that is none of that slider's steps.
// share_empty: no code was given, or no slider is set. share_checksum: a kit that doesn't exist, or a code cut off.
// share_bad_code: one slider twice, or more than one code.
std::string_view body_error_message(Error e) noexcept;

// ---------------------------------------------------------------- a body
// Which step each slider is on. Can only hold steps that exist.
class BodyShape {
public:
    // kit 0 makes the slider neutral. share_unsupported changes nothing.
    [[nodiscard]] Error set(std::uint32_t layer, std::uint32_t kit) noexcept;

    std::uint32_t kit(std::size_t slider) const noexcept { return slider < kBodySliders ? kits_[slider] : 0; }   // 0: neutral
    std::optional<int> tenths(std::size_t slider) const noexcept;                                               // nothing: neutral
    std::size_t count() const noexcept;                                                                         // sliders set

    bool operator==(const BodyShape&) const = default;

private:
    std::array<std::uint32_t, kBodySliders> kits_{};
};

// The step nearest to a free amount, such as a live value of the running game. Of two equally near ones, the one nearer
// to 0. `snapped` says the amount was not that step's (or was out of the slider's range), so the player can be told.
// Butt: shape and Belly: roundness have no 0.0 step; there 0 is neutral, kit 0.
struct NearestStep {
    std::uint32_t kit = 0;
    int tenths = 0;
    bool snapped = false;
};
// share_unsupported: a layer that is no slider, or an amount that is not a number.
[[nodiscard]] Result<NearestStep> nearest_body_step(std::uint32_t layer, double amount) noexcept;

// ---------------------------------------------------------------- codes
// The body in a pasted code or chat message (UTF-8). Takes all that SaveGarage takes, and also a code with words, markdown
// or odd dashes around it. A code that looks cut off, or has what looks like a kit left over after it, is refused.
// share_empty, share_too_long, share_not_code, share_version, share_checksum, share_bad_code.
[[nodiscard]] Result<BodyShape> read_body_code(std::string_view pasted) noexcept;

// The same, but takes exactly what SaveGarage's own box takes: the code alone, in any case, with spaces or line breaks in
// it, and with the letter O for a zero.
[[nodiscard]] Result<BodyShape> read_body_code_strict(std::string_view text) noexcept;

// "SGBODY1-452ea98b.e136982c", at most 322 characters. share_empty when every slider is neutral: SaveGarage has no code
// for that.
[[nodiscard]] Result<std::string> write_body_code(const BodyShape& shape) noexcept;

// ---------------------------------------------------------------- look records
// A look record's kits are the {item, state} pairs of its list, in order. Sliders live in the character's look records,
// not in the saved outfits: a slider kit in an outfit does nothing SaveGarage would show.

// The sliders a list of kits holds; when it has two kits of one slider, the last counts. SaveGarage shows the sliders of
// the character's first look record that has kits. Works on an outfit's garments too.
struct BodyReading {
    BodyShape shape;
    std::uint32_t unlisted = 0;        // body-shape kits on a slider's layer that are none of its steps: no code can hold them
    std::uint32_t repeated = 0;        // more kits for a slider that already had one
};
BodyReading read_body_sliders(std::span<const Garment> kits) noexcept;

// A change to the sliders: each is left alone, made neutral, or put on a step.
class BodyPick {
public:
    BodyPick() noexcept = default;                       // leaves every slider alone
    // Exactly this body; BodyShape{} resets it. Pasting a code in SaveGarage changes less: only the sliders that differ from
    // the character's first look record, so a kit the sliders don't offer or another record's old slider can stay there.
    explicit BodyPick(const BodyShape& body) noexcept;

    // kit 0 makes the slider neutral. share_unsupported changes nothing.
    [[nodiscard]] Error set(std::uint32_t layer, std::uint32_t kit) noexcept;
    std::optional<std::uint32_t> kit(std::size_t slider) const noexcept { return slider < kBodySliders ? kits_[slider] : std::nullopt; }

private:
    std::array<std::optional<std::uint32_t>, kBodySliders> kits_{};
};

struct BodyEdit {
    std::vector<Garment> kits;         // the record's new list
    bool placed = true;                // false: the record has no body to put sliders on, so `kits` is unchanged
};

// A look record's kits with a pick put in, the list SaveGarage's body_shape gives. Every kit of a picked slider goes, and
// the picked ones go in after the last body-shape kit but never after the first hair, hair colour, beard or beard colour
// kit: slider kits behind those made Jason's beard disappear in the game. Slider kits an earlier edit left behind them
// move in front too. Nothing else moves.
// Do this to every look record of the character. A record with a kit in a form Ace can't read must not be edited at all.
[[nodiscard]] Result<BodyEdit> apply_body_pick(Character who, std::span<const Garment> kits, const BodyPick& pick) noexcept;

}  // namespace ace::codes

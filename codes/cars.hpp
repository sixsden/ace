// Ace share codes: cars. Reads SaveGarage's SGV1 and SGV2 car codes and .sgvehicle.json files, writes SGV2 codes and
// files, the same text SaveGarage writes. Follows docs/vehicle-share.md and engine/vehicleshare.py of SaveGarage 1.69.1.
//
// No function throws, keeps state or touches the game. All of them may be called from any thread.
//
// What is read here is well-formed, not necessarily safe to put in a save: codes come from strangers. Whether the parts
// and rows belong under this car (SaveGarage's catalogue_check) is for the import step to decide.
#pragma once

#include "bits.hpp"

namespace ace::codes {

inline constexpr std::size_t kMaxCarWords = 1024;
inline constexpr std::size_t kMaxCarRows = 256;
inline constexpr std::uint32_t kMaxCarQuantity = 0xffff;
inline constexpr std::size_t kMaxCarCode = 8000;             // characters, without the chat's spaces
inline constexpr std::size_t kMaxCarPaste = 4 * kMaxCarCode;
inline constexpr std::size_t kMaxCarFile = 1024 * 1024;      // bytes
inline constexpr std::size_t kMaxFileCars = 40;              // a whole garage
inline constexpr std::size_t kMaxCarNote = 100;              // characters

// The game's "no plate": the record holds no plate and the game picks one. Its last character is a NUL or a space.
inline constexpr std::string_view kNoPlate{"BOB  RU\0", 8};
inline constexpr std::string_view kNoPlateSpace{"BOB  RU ", 8};

// A row of the inventory under the car: a mod-shop item, an upgrade, wear, the trunk, a registration.
struct CarRow {
    std::uint32_t item = 0;
    std::uint32_t slot = 0;
    bool equipped = false;
    std::uint32_t quantity = 1;

    bool operator==(const CarRow&) const = default;
};

// Valid when: a model; 1 to 1,024 words, each once, none 0 or ffffffff; at most 256 rows, each slot once, no item or
// slot 0, no property, garage or parking-spot slot, quantity 1 to 65,535; name words from the game's list; a plate of
// 8 characters A-Z, 0-9 and space, or one of the two above; police only for a model that has a police spec.
struct Car {
    std::uint32_t model = 0;
    bool police = false;                     // on the model's police spec instead of its base spec
    std::uint32_t preset = 0;                // OriginalPresets, 0 for none
    std::array<std::uint32_t, 2> name{};     // the phone app's name, a word's label hash each, 0 for none
    std::string plate{kNoPlate};             // always 8 characters
    std::vector<std::uint32_t> words;        // the record's part words, in their order
    std::vector<CarRow> rows;                // in their order

    bool operator==(const Car&) const = default;
};

// ---------------------------------------------------------------- codes
// The car in a pasted code (UTF-8). Unlike an outfit's, the code has to be all of the text: only spaces, line breaks,
// invisible characters and quotes around it are ignored, as in SaveGarage. share_empty, share_too_long, share_not_code,
// share_outfit_code, share_version, share_checksum, share_bad_code, share_unknown_model, share_base_changed.
[[nodiscard]] Result<Car> read_car_code(std::string_view pasted) noexcept;

// The car as an SGV2 code. share_bad_code when it is not valid (see Car), share_unknown_model, share_too_long when the
// format cannot count its bits (no car gets there with today's tables). Like SaveGarage this writes a car of hundreds of
// parts and rows no table knows as a code longer than kMaxCarCode, which neither reads back: check the size and offer
// the file instead.
[[nodiscard]] Result<std::string> write_car_code(const Car& car) noexcept;

// ---------------------------------------------------------------- files
// The label (the model as the sender saw it) and the note are plain text for people, checked for length, control
// characters and < >. Empty when the file has none.
struct FileCar {
    Car car;
    std::string label;
    std::string note;

    bool operator==(const FileCar&) const = default;
};

// The 1 to 40 cars of a .sgvehicle.json file's bytes. share_bad_file, share_version, share_too_big. The model may be one
// Ace does not know.
[[nodiscard]] Result<std::vector<FileCar>> read_car_file(std::string_view bytes) noexcept;

// The file's text. The same errors: nothing is written that read_car_file would not read.
[[nodiscard]] Result<std::string> write_car_file(std::span<const FileCar> cars) noexcept;

// ---------------------------------------------------------------- the import preview
struct CarPaint {
    std::string_view part;                   // "Paint", "Livery", "Hood finish"...
    std::string_view name;                   // "Premium Metallic", "Gloss Black"..., the game's own English name

    bool operator==(const CarPaint&) const = default;
};

struct CarSummary {
    std::string model;                       // "Chavos XS", or the model's hash when it is not known
    bool known_model = false;
    bool police = false;
    std::string plate;                       // as the game shows it, empty when the car has none of its own
    std::string app_name;                    // "Dream Car", empty for none
    std::size_t parts = 0;                   // part words
    std::size_t rows = 0;
    std::vector<CarPaint> paint;             // what SaveGarage can name of it; colours have no names
};

// no_memory only. The car need not be valid.
[[nodiscard]] Result<CarSummary> summarize_car(const Car& car) noexcept;

// ---------------------------------------------------------------- tables (for the codec and its tests)
struct CarTables {
    struct Set {                             // how many of each table's first entries a code of this set may use
        std::uint32_t models, presets, words, items, suffixes, row_items;
    };
    RefTable models, presets, words, items;
    std::span<const std::string_view> suffixes;     // "bumper_f": the end of a mod slot's name
    // The mod-shop item of a part word and the slot it goes in: places in words, items and suffixes. row_order is the
    // places of these three, sorted by row_words and then by place.
    std::span<const std::uint16_t> row_words, row_items;
    std::span<const std::uint8_t> row_suffixes;
    std::span<const std::uint16_t> row_order;
    std::span<const std::uint32_t> sets;            // six numbers a set, as in Set

    std::size_t set_count() const noexcept { return sets.size() / 6; }
    Set set(std::size_t i) const noexcept {
        const auto s = sets.subspan(6 * i, 6);
        return {s[0], s[1], s[2], s[3], s[4], s[5]};
    }
};
const CarTables& car_tables() noexcept;
[[nodiscard]] Result<Car> read_car_code(std::string_view pasted, const CarTables& tables) noexcept;
[[nodiscard]] Result<std::string> write_car_code(const Car& car, const CarTables& tables) noexcept;

}  // namespace ace::codes

// The car side of the share codes on the command line, for test/car_diff.py. Reads one request a line from stdin and
// prints one line for each. Texts and files are hex, so a line break in one is no problem.
//
//   read <hex>                   -> ok <car>
//   write <car>                  -> ok <code>
//   file <hex>                   -> ok <file car> | <file car> ...
//   save <file car> | ...        -> ok <hex>
//   sum <car>                    -> ok <model hex> <known> <police> <plate hex> <app name hex> <parts> <rows> <part hex>=<name hex>,...
//   grow <models> <presets> <words> <items> <suffixes> <row items>   -> ok, and read/write use one more table set, with
//                                   these at the end of the tables: hashes with commas, suffixes with commas, row items as
//                                   <word>:<item>:<suffix>,... ("-" for none)
//   shrink                       -> ok, and they use the built-in tables again
//   time <n> <hex>               -> ok <microseconds one read takes>
//   timewrite <n> <car>          -> ok <microseconds one write takes>
//
// A <car> is: <model> <base|police> <preset> <name word> <name word> <plate hex> <word>,... <item>:<slot>:<0|1>:<quantity>,...
// and a <file car> is that and <label hex> <note hex> ("-" for none). A refusal prints the error's name. "?" is a request
// this tool doesn't understand.
#include <chrono>
#include <cstdio>
#include <iostream>
#include <memory>
#include <sstream>

#include <fcntl.h>
#include <io.h>

#include "cars.hpp"

namespace {
using namespace ace::codes;

std::string to_hex(std::string_view bytes) {
    std::string out;
    for (const char c : bytes) {
        out += "0123456789abcdef"[(static_cast<unsigned char>(c)) >> 4];
        out += "0123456789abcdef"[c & 15];
    }
    return out.empty() ? "-" : out;
}
std::string from_hex(std::string_view hex) {
    std::string out;
    if (hex == "-") return out;
    const auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2) out += static_cast<char>(digit(hex[i]) * 16 + digit(hex[i + 1]));
    return out;
}
std::uint32_t number(const std::string& text, int base = 16) { return static_cast<std::uint32_t>(std::stoul(text, nullptr, base)); }
void hash(std::string& out, std::uint32_t v) {
    char text[9];
    std::snprintf(text, sizeof text, "%08x", v);
    out += text;
}
std::vector<std::string> split(const std::string& text, char by) {
    std::vector<std::string> out;
    if (text == "-") return out;
    std::string one;
    for (std::istringstream list(text); std::getline(list, one, by);) out.push_back(one);
    return out;
}

std::string show(const Car& car) {
    std::string out;
    hash(out, car.model);
    out += car.police ? " police " : " base ";
    hash(out, car.preset);
    for (const std::uint32_t n : car.name) hash(out += ' ', n);
    out += ' ' + to_hex(car.plate) + ' ';
    for (const std::uint32_t w : car.words) {
        hash(out, w);
        out += ',';
    }
    out += car.words.empty() ? "- " : " ";
    for (const CarRow& r : car.rows) {
        hash(out, r.item);
        hash(out += ':', r.slot);
        out += (r.equipped ? ":1:" : ":0:") + std::to_string(r.quantity) + ',';
    }
    if (car.rows.empty()) out += '-';
    return out;
}
std::string show(const FileCar& f) { return show(f.car) + ' ' + to_hex(f.label) + ' ' + to_hex(f.note); }

Car parse(std::istream& in) {
    Car car;
    std::string model, spec, preset, n1, n2, plate, words, rows;
    in >> model >> spec >> preset >> n1 >> n2 >> plate >> words >> rows;
    car.model = number(model);
    car.police = spec == "police";
    car.preset = number(preset);
    car.name = {number(n1), number(n2)};
    car.plate = from_hex(plate);
    for (const std::string& w : split(words, ',')) car.words.push_back(number(w));
    for (const std::string& r : split(rows, ','))
        car.rows.push_back({number(r.substr(0, 8)), number(r.substr(9, 8)), r[18] == '1', number(r.substr(20), 10)});
    return car;
}
FileCar parse_file_car(std::istream& in) {
    FileCar f;
    std::string label, note;
    f.car = parse(in);
    in >> label >> note;
    f.label = from_hex(label);
    f.note = from_hex(note);
    return f;
}

// Tables with one more table set, as a later SaveGarage would have.
struct Grown {
    std::vector<std::uint32_t> values[4], sets;
    std::vector<std::uint16_t> order[4], row_words, row_items, row_order;
    std::vector<std::uint8_t> row_suffixes;
    std::vector<std::string> suffix_texts;
    std::vector<std::string_view> suffixes;
    CarTables tables;

    Grown(const CarTables& base, const std::vector<std::string> (&added)[6]) {
        const RefTable* from[4] = {&base.models, &base.presets, &base.words, &base.items};
        RefTable* to[4] = {&tables.models, &tables.presets, &tables.words, &tables.items};
        sets.assign(base.sets.begin(), base.sets.end());
        for (int t = 0; t < 4; ++t) {
            values[t].assign(from[t]->values.begin(), from[t]->values.end());
            for (const std::string& v : added[t]) values[t].push_back(number(v));
            sort_places(order[t], values[t]);
            *to[t] = {values[t], order[t]};
            sets.push_back(static_cast<std::uint32_t>(values[t].size()));
        }
        for (const std::string_view s : base.suffixes) suffix_texts.emplace_back(s);
        for (const std::string& s : added[4]) suffix_texts.push_back(s);
        suffixes.assign(suffix_texts.begin(), suffix_texts.end());
        row_words.assign(base.row_words.begin(), base.row_words.end());
        row_items.assign(base.row_items.begin(), base.row_items.end());
        row_suffixes.assign(base.row_suffixes.begin(), base.row_suffixes.end());
        for (const std::string& r : added[5]) {
            row_words.push_back(place(tables.words, number(r.substr(0, 8))));
            row_items.push_back(place(tables.items, number(r.substr(9, 8))));
            row_suffixes.push_back(static_cast<std::uint8_t>(std::find(suffixes.begin(), suffixes.end(), r.substr(18)) - suffixes.begin()));
        }
        sort_places(row_order, row_words);
        sets.push_back(static_cast<std::uint32_t>(suffixes.size()));
        sets.push_back(static_cast<std::uint32_t>(row_words.size()));
        tables.suffixes = suffixes;
        tables.row_words = row_words;
        tables.row_items = row_items;
        tables.row_suffixes = row_suffixes;
        tables.row_order = row_order;
        tables.sets = sets;
    }
    static std::uint16_t place(const RefTable& table, std::uint32_t value) {
        return static_cast<std::uint16_t>(table.find(value, static_cast<std::uint32_t>(table.values.size())).value());
    }
    template <class T>
    static void sort_places(std::vector<std::uint16_t>& order, const std::vector<T>& values) {
        for (std::size_t i = 0; i < values.size(); ++i) order.push_back(static_cast<std::uint16_t>(i));
        std::stable_sort(order.begin(), order.end(), [&](auto a, auto b) { return values[a] < values[b]; });
    }
};

template <class T, class F>
std::string answer(const Result<T>& result, F&& text) {
    return result ? "ok " + text(result.value()) : std::string(error_name(result.error()));
}
template <class F>
std::string timed(int count, F&& work) {
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < count; ++i) work();
    const std::chrono::duration<double, std::micro> took = std::chrono::steady_clock::now() - start;
    return "ok " + std::to_string(took.count() / count);
}

std::string reply(const std::string& line, std::unique_ptr<Grown>& grown) {
    std::istringstream in(line);
    std::string what, a;
    in >> what;
    const CarTables& tables = grown ? grown->tables : car_tables();
    const auto same = [](const std::string& s) { return s; };
    if (what == "read") {
        in >> a;
        return answer(read_car_code(from_hex(a), tables), [](const Car& car) { return show(car); });
    }
    if (what == "write") return answer(write_car_code(parse(in), tables), same);
    if (what == "file") {
        in >> a;
        return answer(read_car_file(from_hex(a)), [](const std::vector<FileCar>& all) {
            std::string out;
            for (const FileCar& f : all) out += (out.empty() ? "" : " | ") + show(f);
            return out;
        });
    }
    if (what == "save") {
        std::vector<FileCar> all;
        in >> std::ws;
        while (in.peek() != EOF) {
            all.push_back(parse_file_car(in));
            in >> a >> std::ws;
        }
        return answer(write_car_file(all), [](const std::string& s) { return to_hex(s); });
    }
    if (what == "sum") {
        return answer(summarize_car(parse(in)), [](const CarSummary& s) {
            std::string out = to_hex(s.model) + (s.known_model ? " 1" : " 0") + (s.police ? " 1 " : " 0 ") + to_hex(s.plate) + ' ' +
                              to_hex(s.app_name) + ' ' + std::to_string(s.parts) + ' ' + std::to_string(s.rows) + ' ';
            for (const CarPaint& p : s.paint) out += to_hex(p.part) + '=' + to_hex(p.name) + ',';
            return s.paint.empty() ? out + '-' : out;
        });
    }
    if (what == "grow") {
        std::vector<std::string> added[6];
        for (auto& list : added) {
            in >> a;
            list = split(a, ',');
        }
        grown = std::make_unique<Grown>(tables, added);
        return "ok";
    }
    if (what == "shrink") {
        grown.reset();
        return "ok";
    }
    if (what == "time" || what == "timewrite") {
        int count = 0;
        in >> count;
        bool ok = false;
        if (what == "timewrite") {
            const Car car = parse(in);
            return timed(count, [&] { ok = write_car_code(car).ok(); });
        }
        in >> a;
        const std::string text = from_hex(a);
        return timed(count, [&] { ok = read_car_code(text).ok(); });
    }
    return "?";
}
}  // namespace

int main() {
    _setmode(_fileno(stdout), _O_BINARY);
    std::unique_ptr<Grown> grown;
    for (std::string line; std::getline(std::cin, line);) std::cout << reply(line, grown) << std::endl;
    return 0;
}

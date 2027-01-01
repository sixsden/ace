// The real lists without the menu: is everything there, in a sensible order, with names a player can tell apart, and does
// every number lead back to its piece or person? What happens with missing and damaged files?
// lists_test <folder with ace-items.bin and ace-hash.bin> [folder for broken copies]
// With "problem <folder>" it only prints what the player would read with that folder.
#include <array>
#include "../src/lists.hpp"
#include "../src/painter.hpp"
#include "ace/actions/pieces.hpp"
#include "ace/hash/live.hpp"
#include "patterns.hpp"
#include "soft_draw.hpp"

#include <windows.h>
#include <objbase.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>

using namespace ace;
namespace {
int failures = 0;
void expect(bool ok, const std::string& what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    failures += !ok;
}
double now_ms()
{
    LARGE_INTEGER f, t;
    QueryPerformanceFrequency(&f), QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) / static_cast<double>(f.QuadPart) * 1e3;
}
const char* const kPage[] = {"Clothing", "Hair", "Tattoos", "Body", "Nails", "Other", "People"};
const char* const kSaves[] = {"Saves", "Should save", "Saves, 1 place", "Untested", "Can't be saved", "Off after loading", "Can't put on"};
bool not_looked_at(std::uint64_t model) // cs_catfish, the five women whose wardrobes the scan held back, and m_bil_fun_f_00
{
    return std::set<std::uint64_t>{0x81d06b37b96821f6, 0x397adc12ac14eee3, 0x51e85dcde2e476a1, 0x7ca631fedd1f9b70, 0x94d07ef2a436a0d3, 0xc3710a826b814ad4, 0xf78bb15d0a04c78b}.contains(model);
}
const char* name_of(Who w) { return w == Who::jason ? "Jason" : "Lucia"; }

int problem(const std::filesystem::path& folder)
{
    const auto c = connect_catalog(folder);
    for (const Page p : {Page::clothing, Page::people}) {
        const Found f = c->search({p, Who::jason, -1, ""});
        std::printf("%s: %zu shown, \"%s\"\n", kPage[static_cast<int>(p)], f.items.size(), c->problem(p).c_str());
    }
    const HashAnswer a = c->check_hash({Who::lucia, "0x809a989f"});
    std::printf("hash page: \"%s\"; check: good %d, \"%s\"\n", c->hash_page().problem.c_str(), a.good, a.says.c_str());
    return 0;
}
} // namespace

bool rules_say(const Lists& lists, Who who, std::uint32_t kit) { return actions::Pieces(lists.table, &lists.index).pick(to_swap(who), kit).ok(); }

int wmain(int argc, wchar_t** argv)
{
    if (argc == 3 && !wcscmp(argv[1], L"problem")) return problem(argv[2]);
    if (argc != 2) return 2;
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 2;
    double t = now_ms();
    expect(!lists_if_loaded(), "nothing is loaded before the catalog is made");
    const Lists& lists = load_lists(argv[1]);
    const double read = now_ms() - t;
    t = now_ms();
    const auto c = connect_catalog(argv[1]);
    std::printf("time: reading both files %.1f ms, sorting %.1f ms\n", read, now_ms() - t);
    expect(lists.index.ready() && lists.table.ready() && lists_if_loaded() == &lists, "both files are read");

    SoftDraw soft;
    { // the page Colors: the 44 skin tones, for both
        soft.size(1920, 1080);
        soft.begin();
        Painter paint;
        expect(paint.begin(&soft.table), "the painter starts");
        for (const Who who : {Who::jason, Who::lucia}) {
            const auto tones = c->skin_tones(who);
            std::map<Saves, int> how;
            std::string other;
            bool kind = true, order = true, texts = true;
            const auto light = [](std::uint32_t rgb) { return (rgb >> 16 & 255) * 299 + (rgb >> 8 & 255) * 587 + (rgb & 255) * 114; };
            for (std::size_t i = 0; i < tones.size(); ++i) {
                const Item& t = tones[i];
                const auto m = lists.meaning(t.id);
                kind = kind && m && m->who == who && m->piece.id == t.hash && m->piece.kind_name == "Skin tones" && t.name == "Skin tone " + std::to_string(i + 1) && t.versions.empty();
                order = order && t.rgb && (!i || light(t.rgb) <= light(tones[i - 1].rgb) + 12'000);
                ++how[t.saves];
                if (!t.why.empty()) other += hash::hex(t.hash) + ' ';
                else for (const char* more : {" Pick one close to the face, or press Match body to head.", " The face can keep its own shade, so pick one close to it."})
                    if (paint.wrap(t.note + more, 15, regular, 274, 9).size() > 5) texts = false, std::printf("     too long: %s%s\n", t.note.c_str(), more);
                expect(t.why.empty() == rules_say(lists, who, t.hash), t.name + " on " + name_of(who) + ": the page says the same as the Session: " + t.why);
            }
            expect(tones.size() == 44 && kind, std::string(name_of(who)) + ": all 44 skin tones are in the item list as Skin tones");
            expect(order, std::string(name_of(who)) + ": they go from light to dark");
            expect(texts, std::string(name_of(who)) + ": the side panel holds every text");
            expect(other.empty(), std::string(name_of(who)) + ": a skin tone is made for no body, all of them can go on: " + other);
            std::printf("     %s: %d save, %d should save, %d with a place, %d untested, %d can't go on\n", name_of(who), how[Saves::itself], how[Saves::should], how[Saves::uses_place], how[Saves::untested], how[Saves::no_way]);
            expect(how[Saves::itself] + how[Saves::should] + how[Saves::uses_place] + how[Saves::untested] + how[Saves::no_way] == 44 && how[Saves::untested] + how[Saves::uses_place] == 4, std::string(name_of(who)) + ": the labels");
        }
    }
    std::size_t shown = 0, with_versions = 0, no_way = 0, unnamed = 0, families = 0;
    std::set<std::uint32_t> pieces;
    std::map<int, std::size_t> labels;
    std::set<ItemId> all_ids;
    std::size_t other_label = 0, hats = 0, hat_wrong = 0, own = 0, story = 0, wrong_own = 0, silent = 0, for_other = 0, by_rule = 0, here = 0, guessed = 0, bad_wearer = 0, no_way_wrong = 0, reasons = 0, known = 0, unsaid = 0, only_held = 0, placed = 0, placed_wrong = 0;
    const actions::Pieces rules(lists.table, &lists.index); // what the Session itself goes by
    for (int page = 0; page <= static_cast<int>(Page::people); ++page)
        for (const Who who : {Who::jason, Who::lucia}) {
            const Page p = static_cast<Page>(page);
            const bool people = p == Page::people;
            const std::uint8_t bit = who == Who::jason ? items::kJason : items::kLucia;
            const std::string where = std::string(kPage[page]) + ", " + name_of(who);
            const Query q{.page = p, .who = who};
            t = now_ms();
            const Found f = c->search(q);
            const double took = now_ms() - t;
            std::set<std::uint32_t> here_pieces;
            std::set<ItemId> ids;
            std::vector<Item> list; // every piece, card by card
            bool back = true, texts = true, order = true, child = false, versions = true, one_shape = true;
            const auto look = [&](ItemId id, std::size_t card) {
                const auto item = c->item(id);
                const auto m = lists.meaning(id);
                if (!item || !m) { back = false; return; }
                back = back && item->id == id && m->who == who && ids.insert(id).second && all_ids.insert(id).second;
                back = back && (people ? m->person && item_id(*m->person) == id && swap::find_person(to_swap(who), m->person->id) == m->person
                                       : !m->person && item_id(who, m->piece.id) == id && lists.index.at(m->row).id == m->piece.id && static_cast<int>(m->piece.tab) == page);
                texts = texts && !item->name.empty() && !item->shape.empty() && (people || !item->note.empty());
                list.push_back(*item);
                if (people) return;
                here_pieces.insert(m->piece.id);
                pieces.insert(m->piece.id);
                ++labels[static_cast<int>(item->saves)];
                static constexpr const char* full[] = {"Saves", "Should save", "Saves, uses 1 of 23 places", "Untested", "Can't be saved"};
                const bool own_piece = m->piece.reason.starts_with("own_piece"), own_in_hash = lists.table.is_own(to_swap(who), m->piece.id);
                const auto promised = hash::save_label(&lists.index, lists.table, to_swap(who), m->piece.id, 23);
                // the rule changed: the game itself keeps hats, glasses and headphones and takes them off at every load, so they have a label of their own
                const bool hat = comes_off(lists, m->piece.id) && promised != full[4], goes = rules.pick(to_swap(who), m->piece.id).ok();
                // what can't go on has the label "Can't put on", and says what the save does when it is on already
                const bool none = !goes || !rules.can_load(m->piece.id);
                const Saves saves = none && item->saves_here ? *item->saves_here : item->saves;
                static constexpr const char* on_already[] = {"it stays.", "it should stay.", "it stays as long as it has its storage place.", "nobody has tested if it stays.", "it is gone after the next load.", "it is off after loading."};
                no_way_wrong += none != (item->saves == Saves::no_way) || none != item->saves_here.has_value() ||
                                (none && (!item->note.starts_with(item->why) || item->note.find(std::string("If it is already on ") + (who == Who::lucia ? "Lucia" : "Jason") + ", " + on_already[static_cast<int>(saves)]) == std::string::npos));
                if (hat) ++hats, hat_wrong += saves != Saves::again || (!none && (item->note.find("After loading, put it on again in the items menu. It uses no storage place.") == std::string::npos
                                                                                        || (item->note.find("Not tested yet.") == std::string::npos) != (promised == full[0] || promised == full[2])));
                else if (saves == Saves::again || promised != full[static_cast<int>(saves)]) ++other_label;
                own += own_piece, story += own_piece && !own_in_hash;
                wrong_own += own_piece && (m->piece.who == 0 || saves != (hat ? Saves::again : m->piece.reason == "own_piece" ? Saves::should : Saves::itself) || item->note.find("not one of") != std::string::npos);
                const actions::Pick as = rules.pick(to_swap(who), m->piece.id);
                const bool loads = rules.can_load(m->piece.id), late = !loads || !as.ok();
                bool held = false, others = false; // the people nobody has looked at yet (kNotLookedAt in actions/src/pieces.cpp): Ace doesn't ask for them
                for (std::uint32_t n = 0; n < m->piece.carrier_count; ++n) {
                    const std::uint64_t model = lists.index.carrier(m->row, n).model;
                    held = held || not_looked_at(model);
                    others = others || (!not_looked_at(model) && std::any_of(swap::people().begin(), swap::people().end(), [&](const swap::Person& x) { return x.model_key == model; }));
                }
                by_rule += loads != (m->piece.access <= items::Access::can_ask), only_held += held && !others && !loads && m->piece.access == items::Access::may_not_ask;
                here += !loads && as.ok() ? item->note_here.find("The game has it ready just now.") == std::string::npos || item->note_here.find("no way") != std::string::npos : !item->note_here.empty();
                guessed += m->piece.probably && ((as.ok() && item->note.find("only a good guess") == std::string::npos) || (!item->name.starts_with("Probably") && item->guess.empty()));
                silent += (!loads && as.ok() && item->note.find("It knows no way to load it.") == std::string::npos) || (!as.ok() && item->note.find(as.problem) == std::string::npos);
                reasons += late == item->why.empty();
                // LAST-2 and LAST-3: once a piece has its storage place, its card says neither that it can't go on nor that it still needs one
                const std::string& there = item->note_placed;
                placed += !there.empty(), placed_wrong += there.find("no way to load") != std::string::npos || there.find("can't put") != std::string::npos || there.find("It needs a storage place") != std::string::npos ||
                    (!hat && m->piece.label == items::Label::untested && m->piece.reason != "needs_place" && m->piece.reason != "loaded_once" && there.empty()) || (m->piece.reason == "needs_place_masks" && !hat && there.find("It may look wrong after a reload.") == std::string::npos);
                for_other += as.never || (m->piece.who && !(m->piece.who & bit)) || m->piece.reason == "car_part" || m->piece.kind_name == "Animal parts";
                if (as.ok() && m->piece.known_from && m->piece.known_from != bit && m->piece.not_listed_for != bit) ++known, unsaid += item->note.find("So far known from") == std::string::npos;
                if (as.ok() && m->piece.not_listed_for == bit) ++known, unsaid += item->note.find("The game lists it for") == std::string::npos;
                // the wearer has a line of its own, and nobody is named whom Ace doesn't offer
                bad_wearer += item->name.find("(worn by") != std::string::npos || item->name.find("(as on") != std::string::npos || (m->piece.name.find("(worn by") != std::string_view::npos && !item->worn_by.starts_with("Worn by "));
                if (card < f.items.size() && id == f.items[card]) order = order && late == (card >= f.last_from);
                child = child || lists.table.is_child(m->piece.id) || m->piece.id == 0xca9e0ac5;
                with_versions += item->versions.size() > 1;
                no_way += late;
                unnamed += m->piece.name_from == items::NameFrom::code;
                for (std::size_t v = 1; v < item->versions.size(); ++v) versions = versions && item->versions[v].id != items::kBaseState;
            };
            for (std::size_t i = 0; i < f.items.size(); ++i) {
                const std::vector<ItemId> all = c->family(q, f.items[i]);
                families += !all.empty();
                one_shape = one_shape && (all.empty() || (all.size() > 1 && std::find(all.begin(), all.end(), f.items[i]) != all.end()));
                if (all.empty()) { look(f.items[i], i); continue; }
                const auto first = lists.meaning(f.items[i]);
                for (const ItemId id : all) {
                    look(id, i);
                    const auto m = lists.meaning(id);
                    one_shape = one_shape && m && first && m->piece.family && m->piece.family == first->piece.family && m->piece.kind == first->piece.kind && m->piece.kind_name != "Heads";
                }
            }
            shown += list.size();
            std::printf("%s: %zu cards, %zu pieces, the last section from %zu; %.1f ms\n", where.c_str(), f.items.size(), list.size(), std::min(f.last_from, f.items.size()), took);
            for (std::size_t i = 0; i < std::min<std::size_t>(12, f.items.size()); ++i) if (const auto item = c->item(f.items[i])) std::printf("%s%s", i ? " | " : "     ", item->name.c_str());
            std::puts("");
            expect(back && texts, where + ": every number leads back to its piece or person, and has a name, a picture and a text");
            expect(f.pieces == list.size() && one_shape, where + ": a card has all pieces with its shape and nothing else, and they are counted");
            if (!people) {
                expect(order && !child && versions, where + ": what can't go on comes last, no child's piece, the normal version first");
                std::size_t gone = 0, twins = 0; // against the index itself: nothing that could be worn is left out
                for (std::uint32_t row = 0; row < lists.index.size(); ++row) {
                    const items::Item i = lists.index.at(row);
                    if (static_cast<int>(i.tab) != page || (i.who && !(i.who & bit)) || lists.index.kind(i.kind).hidden || i.reason == "car_part" || lists.table.is_child(i.id) || rules.pick(to_swap(who), i.id).never) continue;
                    if (i.tab == items::Tab::nails && i.fit == items::Fit::tag_only) { twins += !here_pieces.contains(i.id); continue; } // drawn exactly like another one
                    if (!here_pieces.contains(i.id) && ++gone < 6) std::printf("     left out: %08x %s\n", i.id, std::string(i.name).c_str());
                }
                expect(twins == (page == static_cast<int>(items::Tab::nails) && who == Who::lucia ? 31u : 0u), where + ": only the 31 nails that look like another one are left out (" + std::to_string(twins) + ")");
                expect(gone == 0, where + ": everything that can be worn is on the page (" + std::to_string(gone) + " left out)");
            }

            if (page == static_cast<int>(items::Tab::nails) && who == Who::lucia) {
                std::map<std::string, std::uint32_t> dot;
                std::map<std::string, std::uint32_t> word; // the app's color for each word
                for (const auto& w : f.colours) word[w.name] = w.rgb;
                std::size_t measured = 0, wrong_word = 0, no_number = 0, twice = 0, promises = 0;
                for (const Item& i : list) {
                    dot[hash::hex(i.hash)] = i.rgb;
                    const bool rough = i.note.find("only a rough color") != std::string::npos;
                    const bool own = !i.colour.empty() && i.rgb != word.at(i.colour);
                    measured += own;
                    wrong_word += i.saves != Saves::no_way && rough != (!i.mark.empty() && !own); // the card says when only the word is known
                    const std::size_t comma = i.name.find(','), space = i.name.rfind(' ', comma);
                    no_number += i.colour.empty() ? !i.mark.empty() : (i.name[comma - 1] >= '0' && i.name[comma - 1] <= '9') != !i.mark.empty() || (!i.mark.empty() && i.mark != i.name.substr(space + 1, comma - space - 1));
                    promises += i.saves == Saves::should || i.note.find("stay in the save") != std::string::npos;
                }
                for (const ItemId id : f.items) { // in one card no two dots are the same, by color and number. Only pieces of another texture can be: they have a "(2)"
                    std::set<std::string> dots;
                    for (const ItemId one : c->family(q, id)) if (const auto i = c->item(one); !i->mark.empty() && !i->name.ends_with(')')) twice += !dots.insert(i->colour + ' ' + i->mark).second;
                }
                expect(dot.at("0xDA1B714F") == 0x452932 && dot.at("0x053F5FF4") == 0x452932 && dot.at("0xB8B6DEDA") == 0x2D3543 && dot.at("0xD804C43D") == 0x5B4660 && dot.at("0x9F19614C") == 0xE8202E, "nails: a dot has the measured color, or the app's color for the word");
                expect(measured == 52 && !wrong_word && !no_number && !twice, "nails: 52 measured dots (" + std::to_string(measured) + "), every numbered color has its number in the dot, no two in a card are alike");
                expect(!promises, "nails: no card says that polish should stay in the save");
            }

            // what the cards show, with the menu's own text code: no two of them alike, colours of one card included
            for (const auto& [w, h] : {std::pair{1920, 1080}, {1280, 720}, {3440, 1440}}) {
                soft.size(w, h);
                soft.begin();
                Painter paint;
                expect(paint.begin(&soft.table), "the painter starts");
                std::map<std::string, std::string> cards;
                std::size_t alike = 0, cut = 0, note_cut = 0;
                for (const Item& item : list) {
                    if (const std::size_t on = item.note.find("If it is already on "); item.saves == Saves::no_way) { // the panel has 5 lines: the promise has to stand in them
                        std::string shown_note;
                        for (const std::string& line : paint.wrap(item.note, 15, regular, 276, 5)) shown_note += line + ' ';
                        const std::string must = item.note.substr(0, std::min(item.note.size(), item.note.find('.', std::min(on, item.note.size())) + 1));
                        if (on == std::string::npos || !shown_note.starts_with(must)) if (++note_cut < 6) std::printf("     cut: %s | %s\n", item.note.c_str(), shown_note.c_str());
                    }
                    if (!item.why.empty()) continue; // it says why, and the panel beside it says the rest
                    std::string card;
                    const auto text = paint.card_text(item.name, about(item), 196.6f, item.colour.empty() ? 0.f : 15.f);
                    for (const auto* lines : {text.name, text.more}) for (const std::string& line : *lines) card += line + '\n';
                    cut += card.find("\xE2\x80\xA6") != std::string::npos || card.find("...") != std::string::npos;
                    const std::string full = item.name + " / " + about(item);
                    if (const auto [it, fresh] = cards.emplace(card, full); !fresh && ++alike < 6) std::printf("     alike on the cards: \"%s\" and \"%s\"\n", it->second.c_str(), full.c_str());
                }
                soft.end();
                std::printf("     %dx%d: %zu texts cut\n", w, h, cut);
                expect(note_cut == 0, where + ", " + std::to_string(w) + "x" + std::to_string(h) + ": what happens to a piece that can't go on can be read whole (" + std::to_string(note_cut) + " cut)");
                expect(alike == 0, where + ", " + std::to_string(w) + "x" + std::to_string(h) + ": no two pieces look the same on the cards (" + std::to_string(alike) + ")");
            }
            if (people) continue;

            // every kind once, and the kinds together are everything
            std::size_t sum = 0, sum_pieces = 0;
            const auto kinds = c->kinds(p, who);
            std::string row;
            for (std::size_t k = 0; k < kinds.size(); ++k) {
                Query one = q;
                one.kind = static_cast<int>(k);
                const Found g = c->search(one);
                sum += g.items.size(), sum_pieces += g.pieces;
                row += (k ? ", " : "") + kinds[k].name + " " + std::to_string(g.items.size());
                if (g.items.empty()) expect(false, "empty kind " + kinds[k].name);
            }
            std::printf("     %s\n", row.c_str());
            expect(sum == f.items.size() && sum_pieces == f.pieces, where + ": the kinds together are the whole list");

            // the filters, each alone and all together, against every single piece
            const auto count = [&](const Only& only) {
                std::set<ItemId> n;
                for (const Item& i : list) {
                    const auto m = lists.meaning(i.id);
                    int colour = 0;
                    for (const Colour& x : f.colours) if (x.name == i.colour) colour = x.number;
                    if ((!only.colour || colour == only.colour) && (!only.saved || i.saves == Saves::itself || i.saves == Saves::uses_place)
                        && (!only.can_go || (i.why.empty() && !rules.pick(to_swap(who), m->piece.id).ask_game))) n.insert(i.id);
                }
                return n;
            };
            const auto got = [&](const Query& ask) {
                std::set<ItemId> n;
                for (const ItemId id : c->search(ask).items) {
                    n.insert(id);
                    for (const ItemId more : c->family(ask, id)) n.insert(more);
                }
                return n;
            };
            int wrong = 0, tried = 0;
            std::vector<int> some{0};
            for (const Colour& x : f.colours) if (x.count) some.push_back(x.number);
            for (const int colour : some) for (const bool can : {false, true}) for (const bool saved : {false, true}) {
                Query ask = q;
                ask.only = {colour, can, saved};
                ++tried, wrong += got(ask) != count(ask.only);
                const Found one = c->search(ask);
                if (colour) wrong += std::find_if(one.colours.begin(), one.colours.end(), [&](const Colour& x) { return x.number == colour; })->count != one.items.size(); // the number beside the dot
                if (!one.items.empty()) continue;
                Query less = ask;
                less.only.colour = 0, wrong += one.without[0] != (colour ? c->search(less).items.size() : 0);
                less = ask, less.only.can_go = false, wrong += one.without[1] != (can ? c->search(less).items.size() : 0);
                less = ask, less.only.saved = false, wrong += one.without[2] != (saved ? c->search(less).items.size() : 0);
            }
            expect(!wrong, where + ": " + std::to_string(tried) + " choices of filters show exactly the pieces that fit, and an empty one knows what to take away (" + std::to_string(wrong) + " wrong)");
        }
    std::printf("shown %zu entries, %zu different pieces, %zu cards with more than one, %zu pieces with more than one version, %zu can't go on, %zu without a name\n", shown, pieces.size(), families, with_versions, no_way, unnamed);
    for (const auto& [l, n] : labels) std::printf("     %s: %zu entries\n", kSaves[l], n);
    expect(!placed_wrong && placed > 5'000, "LAST-2, LAST-3: what a card says once the piece has its storage place (" + std::to_string(placed_wrong) + " of " + std::to_string(placed) + " wrong)");
    expect(!reasons, "grey exactly when it can't go on (" + std::to_string(reasons) + " wrong)");
    expect(!bad_wearer, "the wearer is on a line of its own (" + std::to_string(bad_wearer) + " wrong)");
    expect(known && !unsaid, "whom it is known from, and whom the game doesn't list it for, is said: " + std::to_string(known) + " (" + std::to_string(unsaid) + " silent)");

    std::printf("     own pieces: %zu, %zu of them only from story outfits\n", own, story);
    expect(own > 400 && story > 150 && !wrong_own, "own pieces are only on their owner's list, and say so (" + std::to_string(wrong_own) + " wrong)");
    expect(!no_way_wrong, "what Ace can't put on is labelled so, promises nothing, and says what happens when it is on already (" + std::to_string(no_way_wrong) + " wrong)");
    expect(hats > 100 && !hat_wrong, std::to_string(hats) + " hats, glasses and headphones say that they come off at every load, and use no place (" + std::to_string(hat_wrong) + " wrong)");
    expect(other_label == 0, "every label is the one the hash library gives (" + std::to_string(other_label) + " differ)");

    // A checker pressed every card: what can't work has to say so before the press
    expect(!silent, "every card of a piece that can't go on says why (" + std::to_string(silent) + " are silent)");
    expect(!by_rule && only_held > 5, "what can be loaded is what the list says, and nothing that only the people wear nobody has looked at (" + std::to_string(by_rule) + " differ, " + std::to_string(only_held) + " only theirs)");
    expect(!here, "a piece without a known way has a second text, for when the game has it ready, and no other has one (" + std::to_string(here) + " wrong)");
    expect(!guessed, "a piece whose kind is a guess says so (" + std::to_string(guessed) + " don't)");
    expect(!for_other, "nothing that is made for the other body, and nothing that is no part of a look (" + std::to_string(for_other) + ")");
    const auto card = [&](Page p, Who w, const char* id) { const Found f = c->search({p, w, -1, id}); return f.items.empty() ? Item{} : *c->item(f.items[0]); };
    const auto in_last = [&](Page p, Who w, const char* id) { const Found f = c->search({p, w, -1, id}); return !f.items.empty() && f.last_from == 0; };
    expect(card(Page::clothing, Who::jason, "4c919e47").id && !in_last(Page::clothing, Who::jason, "4c919e47") && card(Page::clothing, Who::jason, "4c919e47").why.empty(), "the racer jacket: somebody who is on no page brings it");
    { const Item racer = card(Page::clothing, Who::jason, "4c919e47"); expect(racer.saves == Saves::uses_place && racer.note.starts_with("Tested in the game") && racer.note.find("thick shirt") == std::string::npos && racer.note_shirt.find("wear a thin one or none") != std::string::npos, "the racer jacket saves, and the shirt under it is a text of its own: " + racer.note + " | " + racer.note_shirt); }
    for (const char* id : {"ddd0a6f5", "ed014ea6"}) expect(card(Page::clothing, Who::jason, id).id && card(Page::clothing, Who::jason, id).note_shirt.empty(), std::string(id) + ": nothing about a shirt, nobody has seen it");
    expect(in_last(Page::clothing, Who::jason, "f743d19b") && card(Page::clothing, Who::jason, "f743d19b").note.find("It knows no way to load it.") != std::string::npos, "the cross jeans: in the last section, and their card says why");
    for (const swap::Person& p : swap::only_wearers()) // they only bring clothes: no page has them, and no search finds them
        for (const Who w : {Who::jason, Who::lucia}) for (const std::string_view words : {std::string_view(p.id), std::string_view(p.model)}) if (!words.empty())
            for (const ItemId id : c->search({Page::people, w, -1, std::string(words)}).items) if (const auto m = lists.meaning(id); !m || !m->person || m->person->model_key == p.model_key) expect(false, "nobody finds " + std::string(p.id));
    expect(card(Page::hair, Who::jason, "9092f625").note.find("Ace puts it on as a piece of the outfit. Not tested yet.") != std::string::npos && card(Page::hair, Who::jason, "9092f625").saves == Saves::untested, "body hair goes on, untested");
    expect(card(Page::hair, Who::jason, "83675bce").id && card(Page::hair, Who::jason, "83675bce").why.empty(), "so does the one that counts as a haircut");
    {
        std::size_t beards = 0, told = 0;
        const Query q{.page = Page::hair, .who = Who::lucia, .words = "beard"};
        for (const ItemId from : c->search(q).items) {
            std::vector<ItemId> all = c->family(q, from);
            if (all.empty()) all.push_back(from);
            for (const ItemId id : all)
                if (const auto m = lists.meaning(id); m && m->piece.kind_name == "Beards") { ++beards; told += c->item(id)->why.find("Jason") != std::string::npos; }
        }
        std::printf("     beards for Lucia: %zu, %zu say it\n", beards, told);
        expect(!beards && c->item(item_id(Who::jason, 0)) == std::nullopt, "no beard is on Lucia's lists: only Jason can have one");
    }
    for (const char* id : {"d70d5a5d", "0xE267B179"}) {
        std::size_t at_all = 0, by_word = 0;
        for (const Who w : {Who::jason, Who::lucia}) {
            const Item it = card(Page::tattoos, w, id);
            at_all += it.id != 0 && it.name.find("Tattoo, ") == 0;
            const Found f = c->search({Page::tattoos, w, -1, "face tattoo"});
            by_word += it.id && std::find(f.items.begin(), f.items.end(), it.id) != f.items.end();
        }
        expect(at_all && at_all == by_word, std::string("the face tattoo ") + id + " is under Tattoos, by its id and by \"face tattoo\"");
    }

    // pieces that are on no list
    std::map<std::string, std::size_t> missing;
    for (std::uint32_t row = 0; row < lists.index.size(); ++row) {
        const items::Item i = lists.index.at(row);
        if (!pieces.contains(i.id)) ++missing[lists.table.is_child(i.id) ? "a child's" : std::string(i.kind_name) + ", " + (i.reason == "car_part" ? "a car part" : rules.pick(swap::Who::Jason, i.id).never && rules.pick(swap::Who::Lucia, i.id).never ? "never" : "OTHER")];
    }
    for (const auto& [why, n] : missing) std::printf("     not on a page: %s %zu\n", why.c_str(), n);

    // searching
    const auto first = [&](Page p, Who w, const char* words) { const Found f = c->search({p, w, -1, words}); return f.items.empty() ? std::string("(nothing)") : c->item(f.items[0])->name; };
    expect(c->search({Page::clothing, Who::lucia, -1, "91ad10a3"}).items.size() + c->search({Page::clothing, Who::jason, -1, "0x91AD10A3"}).items.size() >= 1, "an id finds its piece");
    expect(first(Page::people, Who::lucia, "vicki") == "Vicki" && c->item(c->search({Page::people, Who::lucia, -1, "vicki"}).items[0])->offers_redraw, "Vicki, with Redraw");
    expect(first(Page::people, Who::jason, "bermudez") != "(nothing)" && first(Page::people, Who::jason, "Berm\xC3\xBA" "dez") == first(Page::people, Who::jason, "bermudez"), "accents don't matter");
    const auto childs_piece = [&](const swap::Person& p) { for (const auto* some : {&p.face, &p.hair, &p.body, &p.outfit, &p.worn, &p.pieces}) for (const swap::Kit k : swap::kits(*some)) if (lists.table.is_child(k.id)) return true; return not_looked_at(p.model_key); }; // and who has a wardrobe with such a piece
    const auto left_out = static_cast<std::size_t>(std::count_if(swap::people().begin(), swap::people().end(), childs_piece));
    std::size_t offered = 0, wrong = 0;
    for (Who w : {Who::jason, Who::lucia}) for (const ItemId id : c->search({Page::people, w, -1, ""}).items) {
        const auto m = lists.meaning(id);
        ++offered, wrong += !m || !m->person || childs_piece(*m->person);
    }
    expect(offered + left_out == swap::people().size() && !wrong, "everybody of swap/ is offered, except who wears a child's piece: " + std::to_string(offered) + ", left out " + std::to_string(left_out));
    // second names: the player's own word for somebody. Only Lucia's page has her, and nobody comes along who is left out
    for (const char* typed : {"HOPAM", "hopam", "Encounter - HOPAM", "encounter hopam", "hopam koltandassoc"}) {
        const Found f = c->search({Page::people, Who::lucia, -1, typed});
        const auto x = f.items.empty() ? std::optional<Item>{} : c->item(f.items[0]);
        const auto m = f.items.empty() ? lists.meaning(0) : lists.meaning(f.items[0]);
        expect(x && m && m->person && m->person->model == std::string_view("g_f_m_koltandassoc_00") && x->name == "Koltandassoc (F)" && x->note.find("Also called Encounter - HOPAM.") != std::string::npos, std::string(typed) + " finds Koltandassoc (F)" + (x ? ": " + x->name + " | " + x->note : ""));
        for (const Who w : {Who::jason, Who::lucia}) for (const ItemId id : c->search({Page::people, w, -1, typed}).items) if (const auto y = lists.meaning(id); !y || !y->person || std::string_view(y->person->model) == "ie_hopam_f_00" || childs_piece(*y->person)) expect(false, std::string(typed) + " brings back nobody who is left out");
    }
    for (const char* phil : {"phil jr", "cs_phil_jr", "catfish"}) expect(c->search({Page::people, Who::jason, -1, phil}).items.empty(), std::string("no child: ") + phil);
    // a piece Ace can't load names one with the same drawing, for the same character, that can go on
    {
        std::size_t named = 0, bad = 0, twins = 0;
        std::string longest;
        for (const Who w : {Who::jason, Who::lucia}) for (std::uint32_t row = 0; row < lists.index.size(); ++row) {
            const std::uint32_t id = lists.index.at(row).id;
            const auto x = c->item(item_id(w, id));
            const bool twin = x && x->note.find("Ace can load a twin of it: ") != std::string::npos; // clothes and hats: not a drawing
            const std::string words = twin ? "Ace can load a twin of it: search for " : "Ace can load the same drawing: search for ";
            const std::size_t at = x ? x->note.find(words) : std::string::npos;
            if (at == std::string::npos) continue;
            ++named, twins += twin;
            if (x->note.size() > longest.size()) longest = x->note;
            const std::string like = x->note.substr(at + words.size(), 10);
            const Found f = c->search({Page::clothing, w, -1, like});
            const auto y = f.items.empty() ? std::optional<Item>{} : c->item(f.items[0]);
            bad += x->saves != Saves::no_way || x->why.find("no way to load") == std::string::npos || !y || hash::hex(y->hash) != like || y->saves == Saves::no_way || y->shape != x->shape;
        }
        expect(named > 1000 && twins > 100 && !bad, std::to_string(named) + " cards name a piece that looks the same and that Ace can load (" + std::to_string(twins) + " are clothes, " + std::to_string(bad) + " wrong)");
        std::printf("     the longest: %zu, %s\n", longest.size(), longest.c_str());
        const auto vein = c->item(item_id(Who::lucia, 0x1b4b890a));
        expect(vein && vein->note.find(" Ace can load the same drawing: search for 0x99D0B853. Its strength may differ.") != std::string::npos && vein->saves == Saves::no_way, "the vein of the left arm names 0x99D0B853: " + (vein ? vein->note : ""));
        expect(c->check_hash({Who::lucia, "1b4b890a", HashPart::none, 0, true}).note.find("Ace can load the same drawing: search for 0x99D0B853.") != std::string::npos, "and so does the check of a hash");
    }
    for (const char* she : {"prison guard", "police dispatch lc", "tourist high", "police boat kc", "police ambient lc"}) // their wardrobes have a23818c0, eyes on a list of children's pieces
        for (const ItemId id : c->search({Page::people, Who::lucia, -1, she}).items) if (const auto m = lists.meaning(id); !m || !m->person || not_looked_at(m->person->model_key)) expect(false, std::string("nobody has looked at her: ") + she);
    for (const ItemId bad : {ItemId{0}, ItemId{1}, item_id(Who::jason, 0xca9e0ac5), item_id(Who::jason, 5), ItemId{1} << 35, ~ItemId{0}, (ItemId{7} << 32) | 99})
        if (c->item(bad) || lists.meaning(bad)) expect(false, "a number nobody handed out is refused");
    // the best hit first, as catalog/ orders them, and the closest when nothing has every word
    for (const auto& [page, who, words, in_name] : {std::tuple{Page::clothing, Who::lucia, "red dress", "Red"}, {Page::clothing, Who::jason, "bulletproof vest", "vest"}, {Page::tattoos, Who::jason, "neck tattoo", "neck"},
                                                    {Page::hair, Who::lucia, "purple hair", "Lilac"}, {Page::clothing, Who::lucia, "zzzz bikini", "Bikini"}})
        expect(first(page, who, words).find(in_name) != std::string::npos, std::string("first hit for ") + words + ": " + first(page, who, words));
    expect(first(Page::clothing, Who::jason, "zzzz") == "(nothing)" && first(Page::clothing, Who::jason, "zzzz qqqq") == "(nothing)", "nonsense finds nothing");
    expect(c->search({Page::clothing, Who::lucia, -1, "zzzz bikini"}).closest && !c->search({Page::clothing, Who::lucia, -1, "bikini"}).closest, "only a near hit is called one");
    { // what a beginner types
        const auto kind_of = [&](ItemId id) { return std::string(lists.meaning(id)->piece.kind_name); };
        const auto top = [&](Page p, Who w, const char* words) { const Found f = c->search({p, w, -1, words}); return f.items.empty() ? std::string("(nothing)") : kind_of(f.items[0]) + ": " + c->item(f.items[0])->name; };
        for (const auto& [page, words, want] : {std::tuple{Page::clothing, "jaket", "Jackets and coats"}, {Page::clothing, "grey hodie", "Hoodies"}, {Page::hair, "bald", "Hairstyles"}, {Page::clothing, "tie", "Accessories"}, {Page::hair, "beard", "Beards"},
                                                {Page::hair, "chest hair", "Body hair"}, {Page::tattoos, "spider", "Shop tattoos"}})
            expect(top(page, Who::jason, words).starts_with(want), std::string("typed \"") + words + "\": " + top(page, Who::jason, words));
        expect(top(Page::clothing, Who::jason, "scar").find("Scars") != std::string::npos, "scar: " + top(Page::clothing, Who::jason, "scar"));
        expect(top(Page::clothing, Who::lucia, "nurse") != "(nothing)", "nurse: " + top(Page::clothing, Who::lucia, "nurse"));
        expect(c->search({Page::clothing, Who::lucia, -1, "hopam"}).people == 1 && !c->search({Page::clothing, Who::jason, -1, "hopam"}).people, "a second name counts there too, for the one who has it");
        expect(c->search({Page::clothing, Who::lucia, -1, "mandy"}).people > 0 && !c->search({Page::clothing, Who::jason, -1, "jacket"}).people, "a person's name on a page of pieces: how many are on People");
        std::size_t nowhere = 0, hers = 0, young = 0, other_spelling = 0;
        std::map<std::string, bool> found;
        for (const Who w : {Who::jason, Who::lucia}) for (int page = 0; page <= static_cast<int>(Page::people); ++page) {
            const Query q{.page = static_cast<Page>(page), .who = w};
            for (const Kind& k : c->kinds(q.page, w)) hers += w == Who::lucia && k.name == "Beards", other_spelling += k.name.find("olour") != std::string::npos;
            for (const ItemId id : c->search(q).items) {
                const Item i = *c->item(id);
                young += i.name.find("young)") != std::string::npos || i.worn_by.find("young)") != std::string::npos;
                other_spelling += i.name.find("olour") != std::string::npos || i.colour == "Grey";
                if (!i.worn_by.starts_with("Worn by ") || i.worn_by.find("(not on People)") != std::string::npos) continue;
                std::string name = i.worn_by.substr(8);
                if (const auto at = name.rfind(" and "); at != std::string::npos && name.find(" other", at) != std::string::npos) name.resize(at);
                const auto [it, fresh] = found.try_emplace(name, false);
                if (fresh) for (const Who x : {Who::jason, Who::lucia}) it->second = it->second || !c->search({Page::people, x, -1, name}).items.empty();
                if (!it->second && ++nowhere < 6) std::printf("     not on People: %s (%s)\n", name.c_str(), i.name.c_str());
            }
        }
        expect(!nowhere, "who is named as the wearer can be found on People, or the card says no (" + std::to_string(nowhere) + ")");
        expect(!hers && !young && !other_spelling, "no beards for Lucia, nobody called young, one spelling (" + std::to_string(hers) + ", " + std::to_string(young) + ", " + std::to_string(other_spelling) + ")");
        // the hash page tells the same story as the list
        const auto says = [&](std::uint32_t id) { return about(*c->item(item_id(Who::jason, id))); };
        expect(says(0xf743d19b).starts_with("Pants, "), "a card says what the piece is: " + says(0xf743d19b));
        const HashAnswer a = c->check_hash({Who::jason, "e267b179", HashPart::none, 0, true});
        const Item face = *c->item(item_id(Who::jason, 0xe267b179));
        expect(a.part == HashPart::tattoo && a.saves == face.saves && a.note.find("Ace knows no way to load this") == std::string::npos, "a listed hash on the hash page: the list's part and label: " + a.note);
        expect(a.good && a.listed && !a.needs_anyway && a.says == "This is the right part for it.", "and nothing has to be ticked: " + a.says);
        const HashAnswer boots = c->check_hash({Who::lucia, "20d3a366", HashPart::none, 0, true});
        expect(boots.listed && boots.good && boots.says == a.says && boots.versions.size() == 3 && boots.saves == Saves::uses_place, "boots of the list, with their versions: " + boots.says + " | " + boots.note);
        const HashAnswer moved = c->check_hash({Who::jason, "e267b179", HashPart::skin, 0, false}); // somewhere else: nobody has looked if it fits
        expect(!moved.good && moved.needs_anyway && !moved.listed && moved.note.ends_with("But Ace can't check that it fits here."), "in another part it has to be ticked: " + moved.says + " | " + moved.note);
        { // the hash page never puts on what the card refuses, and asks for no tick where the card doesn't
            std::size_t tried = 0, off = 0;
            for (std::uint32_t row = 0; row < lists.index.size(); row += 13) for (const Who w : {Who::jason, Who::lucia}) {
                const items::Item i = lists.index.at(row);
                const HashAnswer x = c->check_hash({w, hash::hex(i.id), HashPart::none, 0, true});
                if (!x.listed) continue;
                const actions::Pick as = rules.pick(to_swap(w), i.id);
                const hash::Check by = lists.table.check(to_swap(w), to_hash(x.part), hash::hex(i.id), x.slot); // what the session asks when the button is pressed
                ++tried, off += !as.ok() || !by.can_add(true) || as.entry.part != by.part || as.entry.slot != by.slot || i.probably || lists.table.is_child(i.id);
            }
            expect(tried > 1000 && !off, "a listed hash goes where its card puts it: " + std::to_string(tried) + " tried, " + std::to_string(off) + " wrong");
        }
        const HashAnswer b = c->check_hash({Who::jason, "1b4b890a", HashPart::none, 0, true}); // nobody Ace may ask for wears this one
        expect(b.saves == Saves::no_way && c->item(item_id(Who::jason, 0x1b4b890a))->saves == Saves::no_way && b.note.starts_with("Ace knows no way to load this. Ace can load the same drawing: search for 0x99D0B853. Its strength may differ. It only goes on while the game has it ready. If it is already on Jason, it stays"), "and one that can't be loaded: " + b.note);
        for (const Who w : {Who::jason, Who::lucia}) if (const auto x = c->item(item_id(w, 0x1b4b890a)); x)
            expect(x->saves == Saves::no_way && x->saves_here && x->note.starts_with(std::string("Ace can't put this on. It knows no way to load it. If it is already on ") + (w == Who::lucia ? "Lucia" : "Jason") + ", it stays") && x->note_here.starts_with("The game has it ready just now."), "its card promises nothing: " + x->note + " | " + x->note_here);
        std::size_t none = 0, promises = 0; // every piece that Ace can't load, on the hash page
        for (std::uint32_t row = 0; row < lists.index.size(); ++row) if (const items::Item i = lists.index.at(row); !rules.can_load(i.id)) for (const Who w : {Who::jason, Who::lucia}) {
            const HashAnswer x = c->check_hash({w, hash::hex(i.id), HashPart::none, 0, true});
            if (x.good || x.needs_anyway) ++none, promises += x.saves != (i.label == items::Label::cannot ? Saves::cannot : Saves::no_way) || !x.note.starts_with("Ace knows no way to load this.");
        }
        { // a question of the longest kind (actions/test: at most 460 letters) fits in the six lines of its card
            soft.size(1280, 720);
            soft.begin();
            Painter paint;
            expect(paint.begin(&soft.table), "the painter starts");
            std::string asks = "This also takes off 5 pieces. Undo brings them back. 4 pieces will not stay: ";
            while (asks.size() < 330) asks += "Skin detail (worn by Chart Bachelor and 2 others) #3, ";
            asks += "They may be gone after the next load. No storage place is free: your outfits or another tool use them. Go on?";
            const auto lines = paint.wrap(asks, 16, semibold, 672, 6);
            soft.end();
            expect(asks.size() >= 440 && lines.size() <= 6 && lines.back().ends_with("Go on?"), "a long question ends with \"Go on?\" on its card: " + std::to_string(asks.size()) + " letters, " + std::to_string(lines.size()) + " lines");
        }
        { // the panel has 6 lines for this note: all of it has to stand in them, the hash of a look-alike above all
            std::size_t looked = 0, hints = 0, cut = 0, long_says = 0, sent = 0, heads = 0, mute = 0, colours = 0, taken = 0, refused = 0;
            for (const auto& [wide, high] : {std::pair{1920, 1080}, {1280, 720}}) {
                soft.size(wide, high);
                soft.begin();
                Painter paint;
                expect(paint.begin(&soft.table), "the painter starts");
                for (std::uint32_t row = 0; row < lists.index.size(); ++row) for (const Who w : {Who::jason, Who::lucia}) {
                    const items::Item i = lists.index.at(row);
                    const HashAnswer x = c->check_hash({w, hash::hex(i.id), HashPart::none, 0, true});
                    if (const auto n = paint.wrap(x.says, 14.5f, regular, 676, 9).size(); n > 3 && ++long_says < 4) std::printf("     %zu lines on the left: %08x %s\n", n, i.id, x.says.c_str());
                    if (!x.good && !x.needs_anyway) continue;
                    ++looked, hints += x.note.find("search for 0x") != std::string::npos;
                    if (const auto n = paint.wrap(x.note, 15, regular, 276, 9).size(); n > 6 && ++cut < 9) std::printf("     %zu lines: %08x %s\n", n, i.id, x.note.c_str());
                }
                soft.end();
            }
            expect(looked > 10000 && hints > 1000 && !cut, "the note of a hash fits on its panel: " + std::to_string(looked) + " looked at, " + std::to_string(hints) + " with a look-alike, " + std::to_string(cut) + " cut");
            expect(!long_says, "and the sentence under the box in its three lines: " + std::to_string(long_says) + " cut");
            for (std::uint32_t row = 0; row < lists.index.size(); ++row) for (const Who w : {Who::jason, Who::lucia}) {
                const items::Item i = lists.index.at(row);
                const HashAnswer x = c->check_hash({w, hash::hex(i.id), HashPart::none, 0, true});
                const actions::Pick as = rules.pick(to_swap(w), i.id);
                if (const auto it = as.never ? std::nullopt : c->item(item_id(w, i.id)); it && it->by_hash == ByHash::custom && !x.good && !x.needs_anyway && ++sent < 9) std::printf("     %08x %.*s: %s\n", i.id, static_cast<int>(i.kind_name.size()), i.kind_name.data(), x.says.c_str());
                if (x.part == HashPart::face && i.kind_name == "Heads" && (x.good || x.needs_anyway)) ++heads, mute += x.note.find("The eyes and teeth stay as they are, so it may look wrong.") == std::string::npos;
                if (x.part != HashPart::hair_colour || (as.ok() && !as.ask_game && as.entry.part == hash::Part::HairColour)) continue;
                if (x.good) ++colours, taken += !as.ok() || x.says.find("so the hair color stays.") == std::string::npos;
                else if (!x.needs_anyway) ++refused, taken += as.ok() || x.says != (as.problem.starts_with("This belongs to the bare body.") ? "This belongs to the bare body. Ace never puts it on." : as.problem);
            }
            expect(!sent, "Copy hash sends nobody to Custom hash with a hash that it refuses: " + std::to_string(sent) + " wrong");
            expect(heads > 100 && !mute, "a head by its hash: the page says that the eyes and teeth stay (" + std::to_string(heads) + " heads, " + std::to_string(mute) + " without a word)");
            expect(colours > 500 && refused > 100 && !taken, "an eyelash color by its hash is no hair color: " + std::to_string(colours) + " go to their own place, " + std::to_string(refused) + " are refused as on their cards, " + std::to_string(taken) + " wrong");
        }
        expect(none > 100 && !promises, "no promise on the hash page either: " + std::to_string(none) + " looked at, " + std::to_string(promises) + " wrong");
    }
    { // a search looks on all pages, in the order of catalog/, and what can't go on comes after all others
        std::size_t bad = 0, tried = 0;
        for (const Who w : {Who::jason, Who::lucia}) for (const char* words : {"red", "gold ring", "eyes", "teeth", "nails", "vicki", "dress", "a", "style 5"}) {
            Query q{.page = Page::tattoos, .who = w, .words = words};
            const Found all = c->search(q);
            if (all.closest || all.tabs.size() != kPiecePages) { std::printf("     no exact hit for \"%s\"\n", words); ++bad; continue; }
            std::vector<std::uint32_t> rows(lists.index.size());
            rows.resize(lists.index.search({.words = words, .who = w == Who::jason ? items::kJason : items::kLucia}, rows.data(), lists.index.size()));
            std::vector<std::uint32_t> whole(lists.index.size());
            whole.resize(lists.index.search({.words = words, .who = w == Who::jason ? items::kJason : items::kLucia, .whole = true}, whole.data(), lists.index.size()));
            std::map<std::uint32_t, std::size_t> place; // whole words first, then the open page, then the best hit
            for (std::size_t i = 0; i < rows.size(); ++i) place[rows[i]] = i + (std::find(whole.begin(), whole.end(), rows[i]) == whole.end()) * 2'000'000 + (lists.index.at(rows[i]).tab != items::Tab::tattoos) * 1'000'000;
            std::size_t last = 0, sum = 0;
            for (std::size_t i = 0; i < all.items.size(); ++i) {
                const std::size_t at = place.at(lists.meaning(all.items[i])->row);
                bad += (i && i != all.last_from && at < last) || c->item(all.items[i])->why.empty() != (i < all.last_from);
                last = at;
            }
            for (int tab = 0; tab < static_cast<int>(kPiecePages); ++tab) {
                q.tab = tab, ++tried;
                const Found one = c->search(q);
                bad += one.items.size() != all.tabs[static_cast<std::size_t>(tab)].count;
                for (const ItemId id : one.items) bad += static_cast<int>(lists.meaning(id)->piece.tab) != tab;
                sum += one.items.size();
            }
            bad += sum != all.items.size();
            q.tab = -1, q.page = Page::clothing;
            const std::vector<ItemId> there = c->search(q).items;
            bad += std::set(there.begin(), there.end()).size() != all.items.size();
        }
        expect(tried == 108 && !bad, "a search finds the same from every page, in the order of the list, split over the six tabs (" + std::to_string(bad) + " wrong)");
        Query q{.page = Page::clothing, .who = Who::lucia, .words = "red dress"};
        const std::size_t red = c->search(q).items.size();
        q.only.saved = q.only.can_go = true;
        const std::size_t less = c->search(q).items.size();
        expect(less < red, "the filters work on a search too: " + std::to_string(red) + " and " + std::to_string(less));
        // the piece that was looked for is the one the card starts with, whatever else has its shape
        std::size_t other = 0, asked = 0;
        for (std::uint32_t row = 0; row < static_cast<std::uint32_t>(lists.index.size()); row += 97) {
            const items::Item i = lists.index.at(row);
            if (!pieces.contains(i.id)) continue;
            for (const Who w : {Who::jason, Who::lucia}) {
                const Found one = c->search({.page = Page::hair, .who = w, .words = hash::hex(i.id)});
                if ((i.who && !(i.who & (w == Who::jason ? items::kJason : items::kLucia))) || rules.pick(to_swap(w), i.id).never) continue;
                ++asked, other += one.items.size() != 1 || lists.meaning(one.items[0])->piece.id != i.id;
            }
        }
        expect(asked > 500 && !other, "an id finds its own piece: " + std::to_string(asked) + " tried (" + std::to_string(other) + " wrong)");
    }
    const auto hair_kinds = c->kinds(Page::hair, Who::jason);
    expect(std::any_of(hair_kinds.begin(), hair_kinds.end(), [](const Kind& k) { return k.name == "Body hair"; }) && std::none_of(hair_kinds.begin(), hair_kinds.end(), [](const Kind& k) { return k.name == "Other"; }), "every kind on the hair page has its own name");
    for (const char* words : {"", "a", "jacket", "biker jacket", "zzzz"}) { // on the loader's thread: no frame waits for it
        double worst = 0;
        std::size_t n = 0;
        for (int i = 0; i < 5; ++i) {
            t = now_ms();
            n = c->search({Page::clothing, Who::lucia, -1, words}).items.size();
            worst = std::max(worst, now_ms() - t);
        }
        std::printf("     search \"%s\": %zu, at most %.2f ms\n", words, n, worst);
    }

    // hashes: the texts come from hash/, so only what this side adds is checked
    const auto ask = [&](Who w, const char* typed, HashPart part = HashPart::none, std::uint32_t slot = 0, bool choose = true) {
        const HashAnswer a = c->check_hash({w, typed, part, slot, choose});
        std::printf("     %s \"%s\": hash %08x good %d anyway %d part %d slot %08x fixed %d versions %zu start %zu [%s] %s | %s | %s\n", name_of(w), typed, a.hash, a.good, a.needs_anyway, static_cast<int>(a.part), a.slot, a.slot_fixed,
                    a.versions.size(), a.version, kSaves[static_cast<int>(a.saves)], a.name.c_str(), a.says.c_str(), a.note.c_str());
        return a;
    };
    expect(ask(Who::lucia, "0x809a989f").good && ask(Who::lucia, "0x809a989f").versions.size() == 21, "Lucia's body piercings: 21 versions");
    expect(!ask(Who::jason, "0x809a989f").good, "they are not Jason's");
    expect(!ask(Who::lucia, "0xca9e0ac5").good && !ask(Who::lucia, "0xca9e0ac5").needs_anyway, "a child's piece: never");
    const HashAnswer strange = ask(Who::lucia, "0x12345678");
    expect(!strange.good && strange.needs_anyway, "an unknown hash asks first");
    expect(ask(Who::lucia, "0x12345678", HashPart::tattoo).part == HashPart::tattoo, "an unknown hash keeps the part picked before");
    expect(ask(Who::lucia, "SG2-J-DEMO").hash == 0 && ask(Who::lucia, "").hash == 0 && ask(Who::lucia, "  ").hash == 0, "a code or nothing is no hash");
    expect(ask(Who::jason, "0x91ad10a3").good, "a jacket");
    ask(Who::lucia, "0x67d2d61f");
    const HashAnswer jeans = ask(Who::lucia, "0x00274F50");
    expect(jeans.needs_anyway && !jeans.name.empty() && jeans.says.find("doesn't know") == std::string::npos && jeans.versions[0].name == "Base", "named but unchecked: no \"doesn't know\" under a name");
    ask(Who::lucia, "44e21c90");
    std::size_t children = 0, child_wrong = 0;
    const auto child = [&](std::uint32_t id) {
        for (const Who w : {Who::jason, Who::lucia})
            for (const HashPart part : {HashPart::none, HashPart::face, HashPart::clothing}) {
                const HashAnswer a = c->check_hash({w, hash::hex(id), part, 0, part == HashPart::none});
                ++children, child_wrong += a.good || a.needs_anyway || !a.name.empty() || !a.versions.empty() || a.saves != Saves::untested;
            }
    };
    child(0xc39c3ae4), child(0xca9e0ac5); // Phil Jr.'s head, and the piece known only from child models
    for (std::uint32_t row = 0; row < lists.index.size(); ++row)
        if (lists.table.is_child(lists.index.at(row).id)) child(lists.index.at(row).id);
    expect(children >= 12 && !child_wrong, "a child's piece is refused without its name (" + std::to_string(child_wrong) + " of " + std::to_string(children) + " wrong)");
    // what the catalog knows for sure is said on the hash page too
    std::size_t cars = 0, car_ok = 0, cannot = 0, cannot_ok = 0, own_seen = 0, own_ok = 0;
    for (std::uint32_t row = 0; row < lists.index.size(); ++row) {
        const items::Item i = lists.index.at(row);
        const bool car = i.reason == "car_part", no = i.label == items::Label::cannot && !car, mine = i.reason.starts_with("own_piece");
        if (!car && !no && !mine) continue;
        for (const Who w : {Who::jason, Who::lucia}) {
            const HashAnswer a = c->check_hash({w, hash::hex(i.id), HashPart::none, 0, true});
            const HashAnswer b = c->check_hash({w, hash::hex(i.id), HashPart::clothing, 0, false});
            for (const HashAnswer* x : {&a, &b}) {
                if (car) ++cars, car_ok += !x->good && !x->needs_anyway && x->versions.empty() && x->says == "This is a car part. It cannot be worn." && x->note == "This one can't go on.";
                if (no && (x->good || x->needs_anyway)) ++cannot, cannot_ok += x->saves == Saves::cannot;
                if (mine && x->good && i.kind_name == "Heads" && !rules.pick(to_swap(w), i.id).ok()) ++own_seen, own_ok += x->saves == Saves::untested; // the head alone: below
                else if (mine && x->good) ++own_seen, own_ok += comes_off(lists, i.id) ? x->saves == Saves::again : (x->saves == (i.reason == "own_piece" ? Saves::should : Saves::itself)) == ((i.who & (w == Who::lucia ? items::kLucia : items::kJason)) != 0);
            }
        }
    }
    expect(cars == 34 * 4 && car_ok == cars, "a car part can't be put on, not even anyway (" + std::to_string(car_ok) + " of " + std::to_string(cars) + ")");
    expect(cannot > 0 && cannot_ok == cannot, "\"Can't be saved\" stays that on the hash page (" + std::to_string(cannot_ok) + " of " + std::to_string(cannot) + ")");
    expect(own_seen > 0 && own_ok == own_seen, "an own piece should save on its owner, and only there (" + std::to_string(own_ok) + " of " + std::to_string(own_seen) + ")");
    { // nails typed after a jacket don't go into the jacket's slot
        const HashAnswer jacket = ask(Who::lucia, "0x171E9872"), nails = ask(Who::lucia, "0x1B668B9C", jacket.part, jacket.slot);
        expect(jacket.slot && nails.good && !nails.slot, "a new hash doesn't take over the slot of the one before");
        expect(ask(Who::lucia, "0x1B668B9C", nails.part, jacket.slot, false).slot == jacket.slot, "a slot the player picks stays");
    }
    ask(Who::jason, "e6334935");
    expect(c->hash_page().slots.size() == lists.table.slot_count() + 1u, "the clothing slots");
    { // the hash a card gives away: the real one, and Custom hash and the search know it
        std::size_t pieces_seen = 0, bad_card = 0, refused = 0, listed = 0, says_wrong = 0, many_versions = 0, other_order = 0, faces = 0, two = 0, not_found = 0, not_a_face = 0;
        for (const Who w : {Who::jason, Who::lucia}) {
            for (std::uint32_t row = 0; row < lists.index.size(); ++row) {
                const std::uint32_t id = lists.index.at(row).id;
                const auto item = c->item(item_id(w, id));
                if (!item) continue; // a child's piece
                ++pieces_seen, bad_card += item->hash != id;
                if (item->versions.size() < 2 && row % 13) continue;
                const HashAnswer a = c->check_hash({w, hash::hex(item->hash)});
                bad_card += a.hash != id;
                const bool taken = a.good || a.needs_anyway;
                if (row % 11 == 0 && c->search({Page::clothing, w, -1, hash::hex(id)}).items.size() == 1) ++listed, says_wrong += item->by_hash != (taken ? ByHash::custom : ByHash::search);
                if (!taken) { ++refused; continue; }
                bad_card += a.version != 0; // a bare hash starts with the first version, the normal one
                if (item->versions.size() < 2) continue;
                ++many_versions;
                bool same = a.versions.size() == item->versions.size();
                for (std::size_t i = 0; same && i < a.versions.size(); ++i) same = a.versions[i].id == item->versions[i].id;
                if (!same && !other_order++) std::printf("     other versions: %08x, %zu on the card and %zu in Custom hash\n", id, item->versions.size(), a.versions.size());
            }
            for (const ItemId id : c->search({Page::people, w, -1, ""}).items) {
                const auto item = c->item(id);
                if (!item->hash) { ++two; continue; }
                ++faces;
                const std::string typed = hash::hex(item->hash);
                const auto found = c->search({Page::people, w, -1, typed}).items;
                not_found += std::find(found.begin(), found.end(), id) == found.end();
                const HashAnswer a = c->check_hash({w, typed});
                not_a_face += a.hash != item->hash || a.part != HashPart::face || (!a.good && !a.needs_anyway);
            }
        }
        std::printf("     %zu cards of pieces, %zu refused by Custom hash, %zu with versions; %zu faces, %zu people without one hash\n", pieces_seen, refused, many_versions, faces, two);
        expect(pieces_seen > 100'000 && !bad_card, "every card has the hash of its own piece (" + std::to_string(bad_card) + " wrong)");
        expect(listed > 2'000 && !says_wrong, "and says rightly if Custom hash takes it or only the search (" + std::to_string(says_wrong) + " of " + std::to_string(listed) + " wrong)");
        expect(many_versions > 100 && !other_order, "\"version 2 of 3\" is the same one in Custom hash (" + std::to_string(other_order) + " of " + std::to_string(many_versions) + " are not)");
        expect(faces > 1'000 && !not_found && !not_a_face, "a face hash finds its person, and Custom hash takes it as a face (" + std::to_string(not_found) + " and " + std::to_string(not_a_face) + " wrong)");
    }
    { // heads that only people on no page have, whoever they are: the card, the hash page and "Copy hash" say the same (a checker found "Can't put on" here and "Untested" there)
        std::set<std::uint64_t> askable;
        for (const swap::Person& p : swap::people()) if (p.model_key && rules.offered(p)) askable.insert(p.model_key);
        std::size_t heads = 0, on_card = 0, on_page = 0, sent = 0, other_words = 0;
        for (std::uint32_t row = 0; row < lists.index.size(); ++row) {
            const items::Item i = lists.index.at(row);
            if (i.kind_name != "Heads" || i.loaded) continue;
            bool also = false;
            const bool theirs = i.carrier_count || i.access == items::Access::may_not_ask;
            for (std::uint32_t n = 0; n < i.carrier_count; ++n) also = also || askable.contains(lists.index.carrier(row, n).model);
            if (!theirs || also) continue;
            for (const Who w : {Who::jason, Who::lucia}) {
                if (rules.pick(to_swap(w), i.id).never) continue; // made for the other one
                const auto x = c->item(item_id(w, i.id));
                ++heads, on_card += !x || x->saves != Saves::no_way || !x->why.ends_with("Ace never puts it on.");
                sent += x && x->by_hash != ByHash::search;
                for (const HashQuestion& q : {HashQuestion{w, hash::hex(i.id)}, HashQuestion{w, hash::hex(i.id), HashPart::none, 0, true}, HashQuestion{w, hash::hex(i.id), HashPart::face, 0, false}, HashQuestion{w, hash::hex(i.id), HashPart::clothing, 0, false}}) {
                    const HashAnswer a = c->check_hash(q);
                    on_page += a.good || a.needs_anyway || a.listed || a.hash != i.id, other_words += x && a.says != x->why;
                }
            }
        }
        expect(heads > 90 && !on_card, "a head that only people on no page have can't go on: " + std::to_string(heads) + " cards, " + std::to_string(on_card) + " wrong");
        expect(!on_page && !other_words, "and Custom hash refuses it in the same words, whatever part is picked (" + std::to_string(on_page) + " and " + std::to_string(other_words) + " wrong)");
        expect(!sent, "and its card sends nobody to Custom hash (" + std::to_string(sent) + " wrong)");
        for (const auto& [w, id] : {std::pair{Who::jason, "461ad456"}, {Who::jason, "9e411273"}, {Who::lucia, "0282bf9e"}, {Who::lucia, "78a10cbb"}, {Who::lucia, "4f5d0f81"}}) {
            const HashAnswer a = c->check_hash({w, id, HashPart::none, 0, true});
            expect(a.hash && !a.good && !a.needs_anyway && a.says == actions::Pieces::kOffLimits, std::string("the head of somebody who is held back: ") + id + ": " + a.says);
        }
        const auto rural = c->search({Page::people, Who::jason, -1, "Genpop Rural (M) #2"}).items;
        expect(rural.size() == 1 && c->item(rural[0])->hash == 0xb84aa372 && c->check_hash({Who::jason, "b84aa372", HashPart::none, 0, true}).good, "Genpop Rural (M) #2 is on the People page, with his head");
        // the heads nobody Ace knows has: the card can't bring the eyes and teeth, Custom hash puts on the head alone. Each says so, and neither promises a save
        std::size_t alone = 0, silent_card = 0, promised = 0;
        for (std::uint32_t row = 0; row < lists.index.size(); ++row) if (const items::Item i = lists.index.at(row); i.kind_name == "Heads") for (const Who w : {Who::jason, Who::lucia}) {
            const auto x = c->item(item_id(w, i.id));
            if (!x || !x->why.starts_with("Ace knows nobody with this head")) continue;
            const HashAnswer a = c->check_hash({w, hash::hex(i.id), HashPart::none, 0, true});
            const bool goes = a.good || a.needs_anyway;
            ++alone, silent_card += goes != (x->note.find("Custom hash can put on the head alone.") != std::string::npos);
            if (goes) promised += a.saves == Saves::itself || a.saves == Saves::should || a.saves == Saves::uses_place;
        }
        expect(alone > 100 && !silent_card, "a head nobody has: its card says what Custom hash can do with it (" + std::to_string(alone) + " cards, " + std::to_string(silent_card) + " wrong)");
        expect(!promised, "and Custom hash promises no save for a head without its eyes and teeth (" + std::to_string(promised) + " wrong)");
        const HashAnswer man = c->check_hash({Who::jason, "32711341", HashPart::none, 0, true});
        expect(man.good && man.saves == Saves::untested, "32711341 is Untested on Custom hash: " + man.note);
        { // the side panel has five lines for the note of a card
            std::size_t notes = 0, cut = 0;
            for (const auto& [wide, high] : {std::pair{1920, 1080}, {1280, 720}}) {
                soft.size(wide, high);
                soft.begin();
                Painter paint;
                expect(paint.begin(&soft.table), "the painter starts");
                for (std::uint32_t row = 0; row < lists.index.size(); ++row) for (const Who w : {Who::jason, Who::lucia}) if (const auto x = c->item(item_id(w, lists.index.at(row).id)))
                    for (const std::string& note : {x->note, x->note_here, x->note_placed}) if (!note.empty())
                        if (++notes; paint.wrap(note, 15, regular, 276, 9).size() > 5 && ++cut < 9) std::printf("     cut in the panel: %08x %s\n", x->hash, note.c_str());
                soft.end();
            }
            expect(notes > 100'000 && !cut, "no note is cut in the side panel: " + std::to_string(notes) + " looked at, " + std::to_string(cut) + " cut");
        }
        const HashAnswer papa = c->check_hash({Who::jason, "e45e41dd"});
        expect(!papa.good && !papa.needs_anyway, "Papa Audacity's: " + papa.says + " | " + papa.note);
    }
    std::printf("%d failures\n", failures);
    { // the pattern list and the item list are made one after the other. A list from another day offers pieces nobody can load
        std::ifstream in(std::filesystem::path(argv[1]) / "ace-patterns.bin", std::ios::binary);
        const std::string bytes(std::istreambuf_iterator<char>(in), {});
        patterns::List list;
        const char* problem = list.open(bytes.data(), bytes.size());
        expect(!problem, "ace-patterns.bin is read");
        const actions::Pieces pieces(lists.table, &lists.index);
        std::size_t offered = 0, lost = 0, new_ones = 0;
        for (std::uint32_t row = 0; !problem && row < lists.index.size(); ++row) {
            const auto i = lists.index.at(row);
            if (i.tab != items::Tab::clothing || lists.table.is_child(i.id)) continue;
            const patterns::Piece p = list.piece(i.id);
            if (p.no == patterns::No::fine) ++offered, lost += !pieces.can_load(i.id);
            else if (p.no == patterns::No::nobody_has_it && pieces.can_load(i.id)) ++new_ones;
        }
        expect(offered > 15'000 && !lost && !new_ones, "patterns: " + std::to_string(offered) + " pieces are offered, " + std::to_string(lost) + " of them can't be loaded, " + std::to_string(new_ones) + " can be loaded and are not offered");
    }
    expect(kPages == 9 && !kCarsReady, "nine tabs, and none for cars");
    for (const std::uint32_t k : {0x4c919e47u, 0xddd0a6f5u}) expect(actions::Pieces(lists.table, &lists.index).can_load(k), "the racer jacket can be loaded");
    return failures != 0;
}

// The page Patterns: pick a piece of clothing, then a pattern, or a color for a piece without one. It draws and asks; pattern_work.cpp does.
// It is a part of the Menu (a friend, so that the shared file needs only a few calls) and uses its widgets, its messages and its lower panels.
#pragma once

#include "loader.hpp"
#include "pattern_rows.hpp"
#include "ui.hpp"

namespace ace {

class Menu;

class PatternsPage {
public:
    explicit PatternsPage(Menu& menu) : m_(menu) {}

    void start_over();                      // the tab was pressed, or the other character: back to the first step
    void open(std::uint32_t original);      // "Change pattern" on a card: straight to the patterns of this piece
    bool changeable(std::uint32_t hash) const; // whether a card gets that button

    void look_up();                         // every frame while the page is open, also under a card
    void main(Rect panel);                  // the big panel, below the tabs
    void side(Rect at);                     // the panel on the right, down to and with the red button. at: from its top to the bottom of the button
    void share_row(Rect at);                // where the other pages have "Copy hash"
    int need() const;                       // storage places the chosen look would take
    int home() const;
    bool back();                            // Esc. False: nothing to go back to, the menu closes
    void type();                            // letters that nobody has taken start a search
    bool pasted(int field, const std::string& text);
    std::uint64_t looks_at() const;         // for the live picture: the piece, 0: the whole body

private:
    enum class List : std::uint8_t { wearing, all, mine };
    enum class Pick : std::uint8_t { none, look, color, kind }; // open in place of the cards
    struct Card {
        Item item;                          // of a piece: name, shape. Of "My patterns" and of a pattern: only the name
        std::uint32_t original = 0;
        NewLook look;                       // empty for a piece
        std::optional<patterns::Level> level;
        std::string label, second, more, why; // why: gray, and the reason
        std::vector<std::uint32_t> dots;
        bool on = false;
    };
    struct Now { bool on = false; std::optional<NewLook> made; }; // what of this piece is on
    const PatternDesk* desk() const;
    const patterns::List* list() const;
    Now now_on(std::uint32_t original) const;
    bool stored(const NewLook& look) const;
    Card piece_card(const Item& item, std::uint32_t original) const;
    Card look_card(const NewLook& look, const patterns::Pattern* pattern, patterns::Level level) const;
    void make_cards();                      // of this page of the list
    const Card* chosen() const;
    int pages() const;
    int across() const { return colors() ? 4 : kAcross; }
    int down() const { return colors() ? 6 : kDown; }
    int a_page() const { return across() * down(); }
    bool colors() const { return piece_ && color_; }
    void go(List list);
    void changed();                         // words or a filter: from the first card
    void act();
    std::string cant() const;               // why the red button can't work now. Empty: it can
    void grid(Rect at);
    void draw_card(Rect r, const Card& card, bool chosen, int index, const std::string& sheet, int pw, int ph);
    void draw_color(Rect r, const Card& card, bool chosen);
    void pick_row(Rect at);
    bool pick_panel(Rect at);
    void dots(float right, float y, const std::vector<std::uint32_t>& all, float size, float alpha);
    void message(Rect at, std::string_view title, std::string_view text);

    Menu& m_;
    List list_ = List::wearing;
    std::uint32_t piece_ = 0;               // 0: still picking one
    bool color_ = false;                    // of a piece without a pattern: its colors
    PatternFilter filter_;                  // the words belong to the first step too
    int kind_ = -1;                         // of "All clothing"
    bool refused_ = false;                  // nothing that can change was found: show what can't, and why
    Pick pick_ = Pick::none;
    TextField field_;
    int selected_ = 0, last_card_ = -1;
    double last_click_ = -9;
    float wheel_ = 0;
    ItemId card_of_ = 0;                    // the card of "All clothing" that stands for several pieces, and which of them is chosen
    std::size_t member_ = 0;

    // what is on the screen, made again only when something is different
    struct Made {
        std::shared_ptr<const Shown> shown;
        std::shared_ptr<const Wearing> wearing;
        std::shared_ptr<const PatternState> state;
        std::vector<std::uint32_t> stored;
        const patterns::List* patterns = nullptr;
        Who who = Who::jason;
        List list = List::wearing;
        std::uint32_t piece = 0;
        bool color = false;
        PatternFilter filter;
        int page = -1, kind = -1, selected = -1;
        bool refused = false;
        std::size_t member = 0;
        bool operator==(const Made&) const = default;
    } made_;
    Browse asked_;                          // what look_up asked the loader last
    std::vector<Card> cards_;
    int total_ = 0;
    bool ready_ = false;                    // false: the search is still running
    PatternRows rows_;
    std::vector<patterns::Color> colors_;
};

} // namespace ace

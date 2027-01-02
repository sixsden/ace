// The whole menu, drawn once a frame on the render thread. Positions and colours are those of the approved draft.
#pragma once

#include "art.hpp"
#include "engine.hpp"
#include "loader.hpp"
#include "patterns_page.hpp"
#include "ui.hpp"

#include <functional>
#include <set>

namespace ace {

struct SliderInfo {
    const char* name;
    std::uint32_t id;
    int steps;
    float value[21];
};
extern const SliderInfo kSliderInfo[kSliders];

class Menu {
public:
    Menu(Engine& engine, Loader& loader, Art& art, Input& input) : engine_(engine), loader_(loader), art_(art), input_(input) {}
    // Only while the menu is closed, and only when the engine has a notice: "Don't save", "Wait", or how something ended
    void notice(const vise_draw_api_v1* d);
    // Call only while the menu is open. `fresh` on the first frame after it was opened.
    void draw(const vise_draw_api_v1* d, double now, double dt, bool fresh);

private:
    friend class PatternsPage;         // the page Patterns, in its own file
    enum class Mood { quiet, good, bad };
    enum class Card { none, question, code, info, credits, offer }; // takes the place of the list for a moment
    Card card() const;
    void close_card();
    bool hash_page() const { return page_ == Page::people && hash_mode_; }
    enum class BodyMode { pieces, colours, sliders };
    bool slider_page() const { return page_ == Page::body && body_mode_ == BodyMode::sliders; }
    bool colour_page() const { return page_ == Page::body && body_mode_ == BodyMode::colours; }
    bool grid_page() const { return page_ <= Page::wearing && !hash_page() && !slider_page() && !colour_page(); }
    bool piece_page() const { return has_pieces(page_) && !slider_page() && !colour_page(); }
    bool nothing_here() const;         // a list without a card: the keyboard stays at the search
    bool can_now() const;              // the game lets the character on this page change
    void after_mouse();
    Id home() const;                   // where the keyboard goes when nothing else has it
    const Look& look() const { return view_->status.look[static_cast<std::size_t>(who_)]; }
    Browse browse() const;
    const Item* selected() const;      // null while the list is still being looked up. Of a card with colours: the chosen one
    const std::vector<Item>* family(std::size_t card) const; // null: this card is alone
    const Item& on_card(std::size_t card, bool chosen) const; // which of its colours a card shows
    void look_at_cards();              // which card has something on, and which colour is the chosen one
    std::string on_already(const Item& item) const; // it is on, and this page can't take it off: who can, or why nobody. Empty: not so
    const WornPiece* on_by_hash() const;            // the piece on the page Custom hash is on just as the player asks for it. Null: not so
    std::string how_off(std::uint32_t hash, bool again) const; // the sentence for both
    bool nothing_to_put(const Item& item) const;    // the same, and the chosen version is the one that is on
    const CanGo* live(const Item& item) const; // what the running game says about it. Null: nothing just now
    std::string why_not(const Item& item) const; // it can't go on now, and why. Empty: it can
    const Worn* worn(ItemId item) const; // null: not on
    const WornPiece* worn_piece(const Item* item) const; // a card of the Wearing page
    const SparePiece* spare_piece(const Item* item) const; // and one of its filter "Not on"
    bool stored(ItemId item) const;
    void list_worn();                  // puts what is on into shown_, as the loader does for the other pages
    void undress(Rect at);             // "Take off all clothes"
    bool stopped() const { return view_->status.blocked || view_->status.only_undo; } // nothing new would start: grey, but a press still says why
    bool can_lose_sunburn(const Item& person) const; // they bring a layer of sunburn, or one is on already
    bool no_sunburn(const Item& person) const; // the tick. Whoever is on now shows how they are on
    SwapChoice choice(const Item& person) const; // the ticks, without those this look has nothing for
    HashPick pick() const;             // what the checked hash would be put on as; hash 0: nothing to put on
    Saves label_of(const Item& item) const; // "Can't put on" is not the last word when the running game has it ready, or it is on
    bool ready_now(const Item* item) const; // no list knows a way to load it, but the running game has it
    PlacesQuestion places_question() const;
    void say(std::string text, Mood mood);
    void say_news();
    void send(Request request);        // one at a time; tells the player when Ace is still busy
    void put();
    void put_hash();
    void ask_hash(bool choose);        // choose: Ace picks part and slot where it can
    void forget_hash();                // the text changed: the answer is about something else
    void read_hash_answer();
    void hash_from_search();           // the searched id, in the Custom hash box
    void go_to(Page page);
    void go_who(Who who);
    void start_over();                 // after the character, page, kind or words changed
    void read_answers(double now);
    void tell(const Reply& reply, Mood mood); // in the bottom bar when it fits, else as a card
    void import(bool ticked);
    int tones() const { return list_near_ && shown_->tones ? static_cast<int>(shown_->tones->size()) : 0; }
    const Item* tone() const { return tone_ > 0 && tone_ <= tones() ? &(*shown_->tones)[static_cast<std::size_t>(tone_ - 1)] : nullptr; } // the chosen square. Null: "Normal"
    bool tone_on(int which) const;     // 0: the normal one
    bool eye_on(int which) const;
    bool colour_on() const { return eyes_ ? eye_on(eye_) : tone_on(tone_); }
    void begin_colours();              // the chosen ones are those that are on, once that is known
    std::string colour_why() const;    // the chosen one can't go on, and why. Empty: it can
    void put_colour();
    void send_slider();                // once it has been left alone for a moment

    void backdrop();
    void film();                       // the free part: what the mouse does there, and the wish for the live picture
    void header();
    void warnings();
    static void box(Painter& p, Rect r, std::string_view title, std::string_view text, bool red);
    static float red_height(Painter& p, float w, std::string_view text);
    void card_panel();
    void main_panel(double now);
    void kinds_row(Rect at);
    void filter_row(Rect at);
    void palette(Rect at);             // the colours to pick from, in place of the cards
    void nothing_left(Rect at);        // no card: which filter to take away
    void clear_filters();
    void colour_dot(float x, float y, float size, std::uint32_t rgb, float alpha = 1);
    int family_row(Rect at, const std::vector<Item>& all, int chosen); // the new choice
    void look_row(Rect at);
    int mode_buttons(std::initializer_list<const char*> names, int on); // the one that was pressed, or -1
    void match_button(Rect at);
    void hash_panel();
    int stepper(Id id, float y, std::string_view label, std::string_view text, bool can); // -1 Back, 1 Next
    void hashes_on(float top);
    void trouble(std::string_view title, std::string_view text);
    void grid(Rect at, double now);
    void sliders(Rect at);
    void colours(double now);          // skin tone and eye color
    void colour_group(Id id, int& chosen, int last, int across, bool eyes, const std::function<Rect(int)>& at, double now);
    void big_colour(Rect at);          // the chosen one in the side panel
    void colour_words(std::string& title, std::string& text, std::optional<Saves>& label) const;
    void pager(Rect panel, int page, int pages, std::string_view hint, int& turn);
    void side_panel();
    void big_choice(Rect r, std::string_view what, bool ready); // the red button of the side panel
    struct Shared { std::uint32_t hash = 0; const char* label = "Hash"; std::string version; ByHash by = ByHash::custom; }; // version: what the hash alone does not bring
    Shared shared(const Item* item, const HashAnswer* answer) const; // the hash of what the panel shows. hash 0: it has none
    void hash_row(Rect at, const Shared& it);
    void share_panel();
    void npc_card();
    void check_code();
    void dot(float x, float y, Saves saves);

    Engine& engine_;
    Loader& loader_;
    Art& art_;
    Input& input_;
    Ui ui_;
    std::shared_ptr<const View> view_;
    std::shared_ptr<const Shown> shown_, worn_shown_;
    std::shared_ptr<const Wearing> worn_of_; // what worn_shown_ was made from
    bool list_ready_ = false;          // shown_ answers the current question
    bool list_near_ = false;           // shown_ is at least for this page and character

    PatternsPage patterns_{*this};
    Page page_ = Page::clothing;
    Who who_ = Who::jason;
    bool who_chosen_ = false;          // the player picked a character, so the played one no longer decides
    int kind_ = -1, selected_ = 0, slider_page_ = 0;
    int tab_ = -1;                     // of a search on all pages
    Only only_;
    bool palette_ = false;
    BodyMode body_mode_ = BodyMode::pieces;
    int tone_ = 0, eye_ = 0;           // the chosen ones on the page Colors: 0 "Normal", 1.. as shown
    bool colours_begin_ = false;       // nothing was chosen there yet
    bool eyes_ = false;                // the eyes were chosen last: the side panel is about them
    ItemId colour_of_ = 0, colour_ = 0; // the card, and which of its colours is chosen
    std::array<ItemId, kCards> on_{};  // what each card has on, 0: nothing
    std::shared_ptr<const Shown> on_shown_; // what on_ was made from
    std::shared_ptr<const View> on_view_;
    float kinds_scroll_ = 0, wheel_ = 0;
    std::string kind_away_;            // the chosen kind, when More has moved it out of view
    int kinds_kept_ = -1;              // the kind that was last scrolled into view
    TextField words_, code_;
    SwapChoice choice_;
    std::array<ItemId, 2> want_sunburn_{}; // by Who: this person is on, and the player has cleared "No sunburn" for them
    std::string checked_code_;         // the text that check_code accepted
    int npc_ = 0, npc_page_ = 0;       // which of the pasted NPC codes the card shows, and which page of its pieces
    std::vector<std::vector<bool>> npc_ticks_; // by code and piece
    bool npc_paste_ = false;           // "Paste NPC code" was pressed: look at the text as soon as it is here
    Reply code_says_, info_;           // what the cards show
    bool code_tick_ = false, credits_ = false, can_answer_ = false, entered_ = false; // entered_: the hash was checked with Enter
    std::set<std::string> told_;       // general advice the player has seen
    std::array<std::string, 2> offer_done_; // by Who: the offer that was answered or closed. It comes again when the menu is opened again
    double asked_at_ = -9;
    bool offering_ = false, offer_waits_ = false;
    int news_ = 0;
    std::string news_said_;
    Painter closed_;                   // for the closed menu
    std::string say_;
    Mood mood_ = Mood::quiet;
    double said_at_ = 0;
    bool info_bad_ = false;            // the card tells of something that failed. News in the bottom bar must not change its headline
    std::uint32_t answers_ = 0;
    bool waiting_ = false;
    double waiting_since_ = 0, now_ = 0, last_click_ = -9;
    int last_card_ = -1;
    ItemId version_of_ = 0;            // the item that version_ belongs to
    bool version_told_ = false;        // the game has said which version is on, and version_ began with it
    std::size_t version_ = 0;

    bool hash_mode_ = false;           // the people page shows custom hashes
    TextField box_;
    std::optional<HashQuestion> hash_question_; // empty: not checked since the text changed
    std::shared_ptr<const HashAnswer> hash_answer_; // the answer to exactly that question
    HashPart part_ = HashPart::none;
    bool picked_ = false;        // the player has picked part_ and slot_. Else they belong to the hash before
    std::uint32_t slot_ = 0;
    std::size_t hash_version_ = 0;
    bool anyway_ = false;
    int on_page_ = 0;
    int moving_slider_ = -1, moving_step_ = -1; // shown until the game's own value has arrived
    bool slider_sent_ = false;
    float say_room_ = 520;
    double moved_at_ = -9;
    Film film_;                        // what the live picture is doing. Empty when the script tick has stopped
    FilmWish wish_;                    // what the camera is to look at
    std::optional<std::pair<Browse, int>> film_from_; // the page and the card at the start. Until the player goes to another one, the whole body is shown
    bool film_moved_ = false, film_waits_ = false;
    bool turning_ = false;             // the mouse went down over the free part
    float turn_x_ = 0, turn_y_ = 0;
};

} // namespace ace

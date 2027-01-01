// Ace person swap: works out, without touching the game, what has to change to turn Lucia or Jason into somebody else.
// Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage), GPL-3.0. See swap/README.md and swap/NOTICE.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ace::swap {

enum class Who : uint8_t { Lucia, Jason };
constexpr uint32_t kBaseState = 0x44e21c90, kWornRecord = 0x9d26590d, kBaseLook = 0x3db5f65a, kHairRowSlot = 0x68146fbf;
constexpr int kPlaces = 23; // the game drops anything stored at index 23 or later
// Hats, glasses and headphones the player picks up need places too. Few left (fewer than four of 2 to 21): worth a warning when Ace fills one
constexpr bool little_room(const std::array<uint32_t, kPlaces>& places) { int n = 0; for (int i = 2; i < 22; ++i) n += !places[static_cast<std::size_t>(i)]; return n < 4; }
constexpr bool carried_place(int place) { return place == 0 || place == 1 || place == 22; } // the hat, glasses and headphones being worn: the game's own, Ace never writes them

struct Kit {
    uint32_t id = 0, state = kBaseState;
    bool operator==(const Kit&) const = default;
};
using KitList = std::vector<Kit>;

enum class Role : uint8_t { None, Head, Eyes, EyeCaps, Teeth, Brows, Lashes, Overlay, Complexion, Decal, Hair, HairColour,
                            Hands, Feet, Build, Shape, Tattoo, BodyDecal, SkinSet };
enum class Group : uint8_t { None, Face, Hair, Body, Clothes };
enum Parts : uint8_t { kFace = 1, kHair = 2, kBody = 4, kClothes = 8, kAllParts = 15 };

// ---- people ---------------------------------------------------------------------------------------------------------
struct ListRef { uint32_t first; uint32_t count; };
enum class PersonKind : uint8_t { HandMade, Cast, People, Library, NoHead, Own };
enum PersonFlag : uint32_t {
    kPClothes = 1,         // the Clothes tick works for this person
    kPConfirmed = 2, kPCommunity = 4, kPWholeSave = 8, // taken from a working save
    kPRecipe = 16,         // always put on whole (Niko)
    kPKeepsNothing = 32,   // the character's own pieces: replaces everything in the ticked parts
    kPRawWorn = 64,        // the data really has no head for this person
    kPFaceOnly = 128,      // face and hair only, the player's body stays
    kPSkinUnsure = 256,    // skin colour may be off
    kPOwnSkinChoice = 512  // "Keep my own skin colour" can be ticked
};
struct Person {
    const char *id, *name, *model; // id is the key: one per person and variant. Never look a person up by model or name alone
    uint64_t model_key;            // what the game's request wants; 0 = unknown (Mangrove only)
    uint32_t model_joaat;
    Who who;                       // the character that can become this person
    PersonKind kind;
    uint8_t status;                // on consoles, from edited saves: 0 not tested, 1 players say it works, 2 proven
    uint8_t face_no, hair_no;      // "face #5" / "hair #2" of a model with several; 0 = only one. Not an outfit number
    uint32_t flags;
    ListRef face, hair, body, outfit, worn, pieces;
    uint8_t piece_slot;
    uint16_t wears_first, wears_count;
    bool has(PersonFlag f) const { return (flags & f) != 0; }
};
std::span<const Person> people();                      // everybody who can be picked, both characters
std::span<const Person> only_wearers();                // grown people on no page, without any list: the game is asked for what they wear, never for a head. Nobody becomes one
const Person* find_person(Who who, std::string_view id); // guests too
// Somebody who is in no list: a look out of a code. Only pieces with a Group go in, the others are no part of a look. The caller has checked
// every one of them. The same pieces under the same name again: the same guest. Stays until the program ends. Any thread
const Person& add_guest(Who who, std::string_view name, const KitList& pieces);
bool is_guest(const Person& p);
KitList worn_with(Who who, const KitList& look);       // which pieces of a look also go into the outfit worn, by SaveGarage's rule for its own lists
const Person& own_look(Who who);                       // the look the game gives
KitList kits(const ListRef& list);
KitList part_kits(const Person& p, Group g);
std::vector<uint32_t> head_ids(const Person& p);       // two people have two heads, everybody else one
struct Clothes { std::string_view name; KitList kits; int missing; }; // missing: garments nobody can load yet
std::vector<Clothes> clothes_of(const Person& p);      // sets of clothes that can go on beside any look (Request::wear)
struct Faceless { const char* name; Who who; };
std::span<const Faceless> people_without_face_data();  // a gap in the data. It does NOT mean they have no face
std::vector<const Person*> people_with_kit(Who who, uint32_t kit); // whose request may also bring this piece

// Eyes with another color are pieces Ace has made (maker/): in no table here, but a pair of eyes like any other person's. Asked for every piece the
// tables don't know, from any thread. Set it before anybody uses this library, and back to nullptr before `of` is gone
using MadeEyes = bool (*)(const void* of, uint32_t kit) noexcept;
void set_made_eyes(MadeEyes is, const void* of) noexcept;
Role role_of(Who who, uint32_t kit);
Group group_of(Who who, uint32_t kit);
bool wardrobe_outfit(uint32_t slot);       // the worn outfit or one of the saved ones. Else it belongs to the look or the story
bool is_own(Who who, uint32_t kit);        // one of the character's own pieces
bool is_sunburn(uint32_t kit);              // a layer of sunburn on the skin, by the game's own word. Nothing else is in such a piece
bool needs_place(Who who, uint32_t kit);   // survives a load only from one of the 23 places
int importance(Who who, uint32_t kit);     // who gets a place first when they are short: 0 the head, then eyes, hair, the rest of the face, the body, clothes, tattoos
const char* kit_word(Who who, uint32_t kit); // "head", "hair colour", "clothes"...

// ---- what the character has now ---------------------------------------------------------------------------------------
struct Record { uint32_t slot = 0; KitList kits; bool readable = true; bool operator==(const Record&) const = default; };
struct State {
    Who who = Who::Lucia;
    std::vector<Record> records;               // every outfit record of the character (31), the worn one too
    std::array<uint32_t, kPlaces> places{};    // 0 = empty
    std::vector<uint32_t> hair_rows;           // items owned on the barber's hairstyle slot 68146fbf
    uint32_t active = kWornRecord, last = kWornRecord;
    std::vector<uint32_t> other_uses;          // every piece in the OTHER character's records: definitions are shared
    std::vector<uint32_t> carried;             // hats, glasses and headphones on the wheel, if they can be read
    const Record* find(uint32_t slot) const;
    Record* find(uint32_t slot);
    bool operator==(const State&) const = default;
};
std::vector<uint32_t> look_records(const State& s); // the records that hold a head, without the worn and saved outfits

// ---- asking for a change ----------------------------------------------------------------------------------------------
struct CustomHash { uint32_t kit = 0; int part = 0; }; // put on earlier as a custom hash. part: kFace, kHair, kBody, or 0 for a piece of clothing
struct Request {
    enum class Kind { Person, OwnLook, TakePiercingsOut, Undo, UndoAnyway } kind = Kind::Person;
    std::string person;                   // Person::id
    int parts = -1;                       // Parts; -1 = the normal ticks (default_parts)
    bool keep_own_skin = false;
    std::string face_from, hair_from;     // "use only this face / hair" of a second person; that part must not be ticked
    bool no_hand_mark = false;            // Mandy only
    bool no_sunburn = false;              // a person: no layer of sunburn in the look afterwards, neither theirs nor one that was on before
    bool add_pieces = false;              // Niko only: chain, watch and tank top
    int wear = -1;                        // index into clothes_of(person): put these clothes on too
    bool take_off_own_clothes = true;     // with wear: the player's own garment comes off where the set brings one
    bool keep_clothes_worn_now = true;    // a saved outfit is active: copy it first, so the clothes do not change
    std::vector<CustomHash> custom;       // custom hashes put on earlier: they go out with the parts this look replaces,
                                          // clothes only with the own look. Without this list Ace leaves pieces it does not know in
    KitList look_too, worn_too;           // a person or the own look: these go into every outfit of the look, and into the outfit worn, as
                                          // well. Only for pieces the game always has ready itself: they get no place
    std::vector<std::pair<uint32_t, Kit>> look_back; // the own look: this piece goes back into this one outfit of the look (its slot). No place either
    std::vector<uint32_t> give_back;      // the own look: stored pieces that give their place back at once, if no outfit has them afterwards. Undo loads them again
    std::vector<uint32_t> game_keeps;     // hats, glasses and headphones: they go on the person, never into an outfit or a place (Plan::carry)
    KitList carry;                        // Undo to any state: these go on the person as well, in the same way
    std::vector<uint32_t> take_off;       // Undo: hats, glasses and headphones that only come off the person. The items menu had them before too
    std::vector<uint32_t> store_too;      // Undo: these need a place afterwards as well, any one. The look before had them stored, and their place is gone
    std::vector<uint32_t> fixed;          // Undo: stored pieces that nothing but their place keeps in the game. They never give it to a more important one
    std::vector<uint32_t> gives_way;      // Undo: small pieces Ace has stored, also when a saved outfit has them. They give their place to the head, eyes and hair of the
                                          // look that comes back, and to nothing else
    const State* before = nullptr;        // the copy from before the first swap. Undo needs it; a swap uses it to keep
                                          // the pieces the undo will want
    const State* after = nullptr;         // Undo: what Ace left behind, to see what the player changed since
};
int default_parts(const Person& p);       // all ticks on, as SaveGarage: clothes only for people who have that tick
int possible_parts(const Person& p);

// ---- the plan -----------------------------------------------------------------------------------------------------------
enum class Status { Ready, NothingToDo, BadRequest, NotOffered, NoFaceData, NoLook, Unreadable, NotEnoughRoom };
struct PlannedRecord { uint32_t slot; KitList before, after; bool changed() const { return before != after; } };
struct Placed { int place; uint32_t kit; uint32_t was; }; // was: what is cleared first, 0 = the place is empty
struct Freed { int place; uint32_t kit; };
struct NotKept { uint32_t kit; Role role; std::string what; };
struct Plan {
    Status status = Status::BadRequest;
    Who who = Who::Lucia;
    const Person* person = nullptr; // whose head it is after the change, nullptr if the head does not change
    int parts = 0;
    std::vector<PlannedRecord> records;      // look records first, the base look last of them, then the worn record
    std::array<uint32_t, kPlaces> places{};  // after the change
    std::vector<Placed> store;               // definitions to store. Empty places come first
    std::vector<Freed> free;                 // places nothing uses any more: clear them last
    KitList carry;                           // go on the person only. The game itself writes them into its places 0, 1 and 22
    std::vector<uint32_t> carry_off;         // Undo: such pieces that come off again
    int needed = 0, room = 0;                // places this look needs (already stored ones too) / can have
    std::vector<NotKept> will_not_stay;      // gone after the next load. Ask the player before going on
    std::vector<uint32_t> hair_rows_out, hair_rows_in;
    uint32_t active = 0, last = 0;
    std::vector<uint32_t> must_load, may_load; // definitions the game must / should have before anything is written
    std::vector<std::string> warnings;       // simple English, for the player
    std::string problem;                     // why status is not Ready
    bool ask_first() const { return !will_not_stay.empty(); }
    const PlannedRecord* find(uint32_t slot) const;
};
Plan make_plan(const State& now, const Request& r);
// Which place a piece is in says nothing. In the copy s of an earlier look, every piece that is stored now gets the place it has now, and what the copy had
// there gets the other one. Else Undo would move it, and a move empties the place first: a made piece (maker/) is held by its place alone and would be gone
void lie_as_now(State& s, const State& now);
State after_plan(const State& now, const Plan& p); // what the game must read back when the plan is done

// ---- is the face right? -----------------------------------------------------------------------------------------------
struct FaceCheck {
    bool right_person = false, complete = false;
    std::vector<uint32_t> missing, foreign;  // pieces of the person that are not there / of somebody else that are
    std::string text;                        // for the player
    bool ok() const { return right_person && complete; }
};
// had: the pieces before the change (they decide whether the player's own teeth, eye caps or lashes had to stay)
FaceCheck check_face(const Person& p, std::span<const Kit> found, std::span<const Kit> had = {}, int parts = kFace | kHair, bool own_skin = false);
std::vector<std::string> check_data(); // empty = every person in the data has one own head, eyes and a sound list

} // namespace ace::swap

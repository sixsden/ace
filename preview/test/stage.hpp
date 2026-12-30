// A pretend game for the camera, under the table of natives. It behaves the way the notes on its functions say the
// real one does: a camera belongs to the script that made it, a picture changes with the next frame, a load ends everything.
// It proves Ace's own logic, not the game. Whatever Ace must never do is written down in `mistakes`.
#pragma once
#include "ace/live/natives.hpp"
#include "ace/preview/preview.hpp"
#include "framing.hpp"
#include "used.hpp"
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace stage {
using ace::live::Call; using ace::live::Handle; using ace::live::Vec3;
using ace::preview::V3; using ace::preview::View; using ace::preview::Shot;
namespace used = ace::preview::used;

enum class Pose { Standing, Leaning, Sitting, Lying, Crouching, Balcony }; // Balcony: with the numbers of the real game's log: legs 1.47, upright 0.82
enum class Bad { None, Silent, Zero, One, Junk }; // does not answer; answers without doing anything: 0, 1, nonsense
struct Fault { std::uint64_t hash = 0; Bad how = Bad::None; int from = 0, count = 0; }; // from the n-th call on, count times (0 = for good)
struct Box { V3 low, high; bool person = false, thing = false; }; // thing: has a number like a person, but is a plant or a lamp
struct Camera { std::uint32_t type = 0; std::int32_t owner = 0; V3 at, turn; double lens = 50, near_clip = 0, far_clip = 0; bool active = false, game = false; int loads = 0; };
enum class Picture { Game, Scene, Idle, Script, GameScript, Nobody };
struct Crash {};                       // thrown out of a native: stands for a real crash when `hard` is false
struct Dressing { std::int64_t from = 0, until = 0; };

class Stage final : public ace::live::Natives {
public:
    Stage();
    bool call(Call& c) override;
    static std::vector<std::uint64_t> natives(); // the ones it knows: all others are a mistake
    int outfits(std::uint64_t, std::uint32_t*, int) override { return -1; }

    void step(int ms);                 // a frame of the game
    // what happens in the game
    std::int64_t now = 0;
    int loads = 1;
    bool loading = false;
    std::int64_t loaded_at = -10'000;
    std::int32_t thread = 71;
    Handle ped{0x1000, 0x7};
    ace::swap::Who who = ace::swap::Who::Lucia;
    bool cutscene = false, switching = false, mission = false, vehicle = false, getting_in = false, dead = false, swimming = false, under_water = false, falling = false, fallen = false,
         jumping = false, climbing = false, ladder = false, in_air = false, parachute = false, fighting = false, first_person = false, game_script_camera = false, idle = false, invisible = false;
    bool game_took_back = false;       // the game's own camera has the picture although script cameras are switched on (a trainer: ViewHold::keep)
    bool oldest_wins = false;          // of two switched-on cameras the older one has the picture. Nobody knows what the real game does
    bool no_hands = false;             // the bones of the hands are not there
    std::uint32_t ray_status = 2;      // 1: not finished yet
    bool idle_kept_away = false;
    std::int64_t idle_after = 0;       // the idle camera comes after that many ms without input, 0 = never
    float speed = 0;
    std::int64_t speed_nonsense_until = 0; // until then the answer is about 1e9
    double head_aside = 0;             // metres to her left: she shifts her weight
    double head_turn = 0;              // degrees: she looks to her left, whatever her body does
    std::int64_t shows_after = 0;      // so many ms after it was switched on, the game shows the script camera
    Pose pose = Pose::Standing;
    double body = 1;                   // 1 = 1.78 m
    double heading = 90;               // degrees, where she looks in the world
    V3 place{-812.4, 1320.7, 11.2};    // of her soles
    std::optional<Dressing> dressing;  // the bones give nonsense for a while
    double breath = .006;
    std::vector<Box> world;            // round her: she stands at 0, 0, 0 and looks along +x
    int refuse_type = 0;               // 1: the first camera type never shows, 2: neither does
    bool number_again = false;         // after a load the game gives the same number to a camera of its own

    void load();                       // black screen, all scripts new
    void load_unseen();                // the same while no tick runs
    void finish_loading();
    void end_game_camera() { game_script_camera = false; script_ = false; } // a script of the game ends its camera: script cameras off for everybody

    // what the test looks at
    Picture picture() const { return picture_; }
    std::int32_t showing() const { return showing_; } // the camera that has the picture, 0 = none of the script cameras
    const Camera* ours() const;        // the one that has the picture
    bool script_cameras() const { return script_; }
    int cameras_left() const;          // made by Ace and still there
    int own_left() const;              // the same, of the script that runs now
    bool clean(std::string* why = nullptr) const; // nothing of the preview is on
    std::vector<std::string> mistakes;
    std::map<std::uint64_t, int> calls;
    int all_calls = 0, tick_calls = 0, most_calls = 0, rays_this_tick = 0, most_rays = 0, lamps_this_tick = 0;
    std::vector<V3> lamps;
    std::vector<float> lamp_power;
    void begin_tick();                 // counts per tick
    std::vector<Fault> faults;
    double clock = 0, ray_takes = 5, call_takes = .5; // microseconds, for Ace's own watch on time
    std::function<void(std::uint64_t)> watch; // before every call
    std::vector<V3> outline(View part, bool right_hand = false) const; // points on her body and clothes, in the world, that this view has to show
    V3 bone(int which) const;          // head, pelvis, left foot, right foot, left hand, right hand
    std::optional<double> hit(V3 a, V3 b, const Box** what = nullptr) const; // 0..1 of the way
    V3 to_world(V3 p) const;
    void mistake(const std::string& what) { if (told_.insert(what).second) mistakes.push_back(what + " at " + std::to_string(now)); }
private:
    std::map<std::int32_t, Camera> cams_;
    std::int32_t next_ = 3;
    bool script_ = false, once_ = false;
    std::int64_t script_since_ = 0;
    std::int32_t showing_ = 0;
    std::int64_t shown_at_ = -1, input_at_ = 0;
    Picture picture_ = Picture::Game;
    std::set<std::string> told_;
    struct Ray { std::optional<double> t; V3 a, b; bool person = false, thing = false; };
    std::map<std::int32_t, Ray> rays_;
    std::int32_t next_ray_ = 100;
    void update();
    Camera* mine(const Call& c, const char* what);
};

// Ace's side: what app/ will do every tick
struct Player {
    Stage& s;
    std::string note;                  // the environment variable
    std::vector<std::string> log;
    std::unique_ptr<ace::preview::Preview> p;
    ace::preview::Now now;
    ace::preview::Shown shown;
    bool keep_log = true;
    bool blind = false;                // Live has not noticed a load: the count of loads stands still
    explicit Player(Stage& stage) : s(stage) { fresh(); }
    void fresh();                      // Ace is loaded (again)
    void tick(int ms);                 // a frame, then a tick
    void run(double seconds, int ms = 16) { for (double t = 0; t < seconds * 1000; t += ms) tick(ms); }
    bool until(const std::function<bool()>& done, double seconds, int ms = 16) { for (double t = 0; t < seconds * 1000; t += ms) { if (done()) return true; tick(ms); } return done(); }
    bool live() const { return std::string_view(p->numbers().state) == "live"; }
    bool in(const char* state) const { return std::string_view(p->numbers().state) == state; }
    bool open() { now.show = true; return until([&] { return live() && shown.curtain == 0; }, 8); }
};
} // namespace stage

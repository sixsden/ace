// The real add step and the real tables, found by the code that uses them. Anything odd means: nothing is found, never a guess
#pragma once
#include "ace/maker/engine.hpp"
#include <array>
#include <vise.hpp>

namespace ace::maker {
using AddStep = bool(__fastcall*)(const void* piece);
struct Code { const uint8_t* at = nullptr; std::array<uint8_t, 0xA0> bytes{}; uint32_t size = 0; }; // as it was at the start
struct Located { Addresses tables; AddStep add = nullptr; std::array<Code, 5> code{}; std::string why; }; // why: empty when everything was found

Located locate(const uint8_t* image, uint64_t size, uint32_t stamp);

class ViseEngine final : public Engine {
public:
    void bind(vise::Host host);
    void use(const Located& l) { found_ = l; why_ = l.why; }  // for the tests
    void on_script_tick();                                    // remembers which thread that is: add() refuses every other one
    const std::string& text() const { return text_; }         // for the log, after bind()

    const Addresses& addresses() const override { return found_.tables; }
    bool ready() override;
    Added add(uint64_t piece) override;
    const std::string& why() const override { return why_; }
private:
    bool no(std::string why) { why_ = std::move(why); return false; }
    Located found_;
    uint32_t thread_ = 0;
    bool off_ = false;                                        // after an error inside the call: for good
    std::string why_ = "not looked for yet", text_;
};
} // namespace ace::maker

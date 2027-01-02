// No action is connected: every button says so, and none claims to have done something. For ace-lists.asi and ace-empty.asi,
// the test builds that can only look.
#include "model.hpp"

namespace ace {
namespace {
class NoActions final : public Actions {
    static Reply no() { return {Reply::How::not_connected, {}, {}}; }
    bool connected(Feature) const override { return false; }
    void read(Status&) override {}
    int places_needed(Who, ItemId, const SwapChoice&) override { return -1; }
    int places_needed(Who, const HashPick&) override { return -1; }
    Reply put_on(Who, ItemId, std::uint32_t) override { return no(); }
    Reply put_on_hash(Who, const HashPick&) override { return no(); }
    Reply take_off_hash(Who, std::uint32_t) override { return no(); }
    Reply take_off(Who, ItemId) override { return no(); }
    Reply swap(Who, ItemId, const SwapChoice&) override { return no(); }
    Reply take_off_any(Who, std::uint32_t) override { return no(); }
    Reply clothes_off(Who) override { return no(); }
    Reply spare_off(Who) override { return no(); }
    Reply own_look(Who) override { return no(); }
    Reply piercings_out(Who) override { return no(); }
    Reply redraw(Who) override { return no(); }
    Reply set_slider(Who, int, int) override { return no(); }
    Reply undo() override { return no(); }
    Reply check_code(Who, std::string_view) override { return no(); }
    Reply import_code(Who, std::string_view, bool, const CodeChoice&) override { return no(); }
    Reply export_code(Who, CodeKind) override { return no(); }
    Reply go_on(double) override { return no(); }
};
} // namespace
const bool kDemo = false;
std::unique_ptr<Actions> connect_actions(const vise_host_api_v1*, const std::filesystem::path&, const ActionOptions&) { return std::make_unique<NoActions>(); }
} // namespace ace

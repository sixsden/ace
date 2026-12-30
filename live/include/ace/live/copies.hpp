// A look on disk: every outfit list in order, the 23 places, the barber row and what was on the body. For Undo.
#pragma once
#include "ace/swap/live_steps.hpp"
#include <filesystem>
#include <optional>

namespace ace::live {

struct LookCopy {
    swap::State state; // other_uses and carried are not kept: they are about the moment, not the look
    swap::KitList body;
};
// Written beside the target first and read back, then moved into place. False: the old file, if any, is still there
bool save_look(const std::filesystem::path& file, const LookCopy& look);
std::optional<LookCopy> load_look(const std::filesystem::path& file); // nothing when it is missing, cut off or changed

} // namespace ace::live

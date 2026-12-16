#include "overlay_loader.h"

extern "C" int overlay_try_dispatch(std::uint32_t, int) { return 0; }

namespace gbarecomp {

void overlay_loader_init(const std::string&, const std::string&, const gba::GbaBios*) {}
void overlay_loader_shutdown() {}
bool overlay_request_compile(std::uint32_t, bool) { return false; }
void overlay_drain_ready() {}
bool overlay_query(std::uint32_t, bool, std::uint64_t* calls) {
    if (calls) *calls = 0;
    return false;
}
std::uint64_t overlay_game_thread_compile_ns() { return 0; }
void overlay_counters(std::uint64_t* healed, std::uint64_t* calls,
                      std::uint64_t* inflight, std::uint64_t* failed) {
    for (auto* counter : {healed, calls, inflight, failed}) {
        if (counter) *counter = 0;
    }
}
bool overlay_enabled() { return false; }
void overlay_set_adoption_mode(OverlayAdoptionMode) {}
std::vector<std::uint64_t> overlay_adopt_parked() { return {}; }
std::vector<std::uint64_t> overlay_active_keys() { return {}; }
bool overlay_replay_set_active(const std::vector<std::uint64_t>& keys, std::string* error) {
    if (keys.empty()) return true;
    if (error) *error = "This build has no executable overlays.";
    return false;
}
bool overlay_was_enabled() { return false; }

}  // namespace gbarecomp

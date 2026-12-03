#pragma once
#include "mhnet/types.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
namespace mhnet::native {
// Original game's 601-update expiry remains the silence budget. This is not a wall-clock timer.
inline constexpr unsigned kPresenceTimeoutTicks=601;
// A queued credit must be applied within one second of validated receive admission.
inline constexpr std::uint64_t kPresenceCreditMaxAgeMs=1000;
struct HunterMemory;
struct PresenceTick {std::array<NativePeerAlias,3> peers{};std::size_t count{};bool valid{};};
// Read only, on the game update thread, before entering Adapter state.
PresenceTick native_presence_tick(HunterMemory& memory,std::uintptr_t slide) noexcept;
enum class PresenceCall { update, timeout };
bool native_presence_callsite(const std::array<std::uint8_t,16>& uuid,std::uintptr_t image_base,
                              std::uintptr_t return_address,PresenceCall call) noexcept;
} // namespace mhnet::native

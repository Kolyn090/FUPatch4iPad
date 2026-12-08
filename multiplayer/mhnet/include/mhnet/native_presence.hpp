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
// Stage 4D.2F hall-return diagnostic (read only, game update thread). Addresses are unslid VAs of the
// verified iPad executable (UUID-checked by the caller); every read is bounded and may fail.
//   room_state   byte 0x10074CB40 (2 = departed, set at 1000101B8; 1/3 set by lobby init 10000F560)
//   status       LobbyNet (GOT 0x1006183C0) +0x187C hunter status
//   lb_scene     LbManager (GOT 0x100618400) +0x34 target scene (-1 none), gate of 10022F7C8
//   quest_index  GameSys (GOT 0x100618378) +0x28, cleared by 10022F7D4 on return
//   platform     0x10074CB40+0x24 count, +0x28 four 16-byte identities (6004 gate)
//   table        0x10074CB40+0x68 four 0x130-byte entries, identity at +0 (6005 insert target)
struct HallState {
    bool valid{}; std::int32_t room_state{-1}, status{-1}, lb_scene{-2}, quest_index{-1};
    std::uint32_t platform_count{}; std::array<NativePeerAlias,4> platform{}, table{};
};
HallState native_hall_state(HunterMemory& memory,std::uintptr_t slide) noexcept;
bool same_hall_state(const HallState& a,const HallState& b) noexcept;
enum class PresenceCall { update, timeout };
enum class DeleteCaller : std::uint8_t;
bool native_presence_callsite(const std::array<std::uint8_t,16>& uuid,std::uintptr_t image_base,
                              std::uintptr_t return_address,PresenceCall call) noexcept;
// Phase 2: which original deletePlayer: caller (return address after its bl to the facade
// 0x100457120: 0x10000801C, 0x100228EE4, 0x1002C1E58) made this call, for the verified executable.
bool native_delete_callsite(const std::array<std::uint8_t,16>& uuid,std::uintptr_t image_base,
                            std::uintptr_t return_address,DeleteCaller caller) noexcept;
} // namespace mhnet::native

#pragma once
// Stage 4B.6.1 diagnostic-only helpers: synthetic native-format hall-entry announcement (0x6201),
// application departure (0x6205) and read-only inspection of translated native lobby datagrams.
// Field provenance: docs/STAGE4B_HALL_DIAGNOSTIC.md. No captured payload, name or save ID is used.
#include "mhnet/lobby_codec.hpp"
#include "mhnet/transport_types.hpp"
#include <string>
#include <string_view>

namespace mhnet::probe {
inline constexpr std::uint16_t kHallAnnounceKey = 0x6201, kHallReplyKey = 0x6202, kHallDepartureKey = 0x6205;
inline constexpr std::uint16_t kHallFullStatus = 0x8072;
// Joiner's first sequenced record after join start: prefix 1, transaction 1 (VERIFIED, 4B.4.8
// capture). Departure is single-send: prefix 0 (VERIFIED); next shared transaction (INFERRED).
inline constexpr std::uint32_t kAnnounceSequence = 1, kDepartureSequence = 0;
inline constexpr std::uint16_t kAnnounceTransaction = 1, kDepartureTransaction = 2;
inline constexpr std::uint8_t kAnnounceRepeat = 2, kDepartureRepeat = 0;
inline constexpr std::uint8_t kAnnounceLobbyStatus = 1; // Joiner status in 0x6201 (VERIFIED); never 2.
inline constexpr std::size_t kNativeAnnounceBytes = 242, kPspAnnounceBytes = 206;
inline constexpr std::size_t kNativeDepartureBytes = 34, kPspDepartureBytes = 24;
inline constexpr std::size_t kNativeMinidataBytes = 0xBA, kNativeLobbyStatusOffset = 0xB9, kNativeLobbyFlagOffset = 0xB8;
inline constexpr std::size_t kSaveIdOffset = 0x71;
inline constexpr unsigned kMaxAnnounceCopies = 2;        // = repeat byte (sender-side transmit count).
inline constexpr TransportTime kAnnounceRepeatIntervalMs = 250; // Observed 250-272 ms resubmission.

bool valid_hall_name(std::string_view name) noexcept;     // Printable ASCII 0x20..0x7E, 1..8 characters.

// Optional local hunter-data template: exactly the game-owned character fields 0x00..0x70 of the
// minidata (113 bytes). Never contains the save ID (0x71..), name, identities or headers.
inline constexpr std::size_t kHunterTemplateBytes = 0x71;
struct HunterTemplateSummary { std::size_t nonzero{}; unsigned empty_armor_slots{}; };
// Exact length; builder gap 0x19..0x1B zero; not all-zero (use the explicit zero acknowledgement instead).
// empty_armor_slots counts u32 slots at 0x05..0x18 equal to the observed unarmored value 0xFFFFFF00.
Status validate_hunter_template(const TransportBytes& bytes, HunterTemplateSummary& out) noexcept;
// Reads at most kHunterTemplateBytes + 1 bytes from a local regular file, then validates.
Status load_hunter_template(const std::string& path, TransportBytes& out, HunterTemplateSummary& summary, std::string& error);
// Native 0x6201: prefix 1, broadcast alias, repeat 2, transaction 1, status 0, descriptor = name
// (UTF-16LE, NUL-terminated), minidata: game-owned 0x00..0x70 zero (UNVERIFIED, operator-acknowledged),
// synthetic save ID at 0x71 (bytes 0..2 = local MAC bytes 3..5, bytes 3..7 zero), 0xB8 = 0, 0xB9 = 1.
// With hunter_template, minidata 0x00..0x70 is copied from it (validated); everything else unchanged.
Status build_hall_announcement(const MacAddress& local, std::string_view name, TransportBytes& out,
                               const TransportBytes* hunter_template = nullptr);
// Native 0x6205: header-only broadcast, prefix 0, repeat 0, transaction 2, status 0.
Status build_hall_departure(TransportBytes& out);

// Offline construction check through the real codec with a private registry (local + expected peer):
// native -> PSP translation (exact PSP size) and PSP -> native round trip back to identical bytes.
struct HallConstruction { Status status{Status::ok}; std::size_t native_bytes{}, psp_bytes{}; bool round_trip{}; };
HallConstruction verify_hall_construction(const PeerConfig& local, const PeerConfig& remote,
                                          const TransportBytes& native, std::size_t expected_psp);

// Read-only view of one translated native lobby datagram (BE32 prefix + 30-byte native header).
struct NativeLobbyView {
    std::uint32_t sequence{}; std::uint16_t key{}, body{}, transaction{}, status{};
    NativePeerAlias destination{}; std::uint8_t repeat{}; std::size_t size{};
    bool participant{};          // 0x6005/0x6201/0x6202 body with descriptor and minidata.
    bool descriptor_terminated{}; std::uint8_t lobby_status{}; // Only meaningful when participant.
};
Status inspect_native_lobby(const TransportBytes& bytes, NativeLobbyView& out) noexcept;
} // namespace mhnet::probe

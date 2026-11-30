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

// ---- Stage 4B.6.3A visibility records (native format; existing allowlisted/experimental schemas) ----
inline constexpr std::uint16_t kHallPresenceKey = 0x6003, kHallMinidataKey = 0x6101;
inline constexpr std::uint16_t kHallMessageKey = 0x6402, kHallUnicastMessageKey = 0x6404;
inline constexpr std::uint32_t kStateRequestType = 14, kStateReplyType = 15;
inline constexpr std::size_t kNativePresenceBytes = 34, kPspPresenceBytes = 24;
inline constexpr std::size_t kNativeMinidataRecordBytes = 222, kPspMinidataRecordBytes = 186;
inline constexpr std::size_t kNativeStateReplyBytes = 92, kPspStateReplyBytes = 74;
inline constexpr std::uint8_t kPresenceRepeat = 2, kMinidataRepeat = 5, kMessageRepeat = 0;
inline constexpr std::uint8_t kVisibleLobbyStatus = 2;
// Pose template: type-15 payload bytes 0x0..0xD (f32 X, f32 Z, u16 heading, area 0xA, state 0xB,
// motion 0xC, flag 0xD) from an observed joiner state reply. 0xE..0xF are unwritten and excluded.
inline constexpr std::size_t kPoseTemplateBytes = 14;
// Exact size, finite X/Z, not all zero, and the observed stationary entrance profile: area (0xA),
// state (0xB), motion (0xC) and flag (0xD) all 0 (VERIFIED in both 4B.4.8 type-15 replies). This is
// a diagnostic restriction only; the lobby codec's accepted repertoire is unchanged.
Status validate_pose_template(const TransportBytes& bytes) noexcept;
Status load_pose_template(const std::string& path, TransportBytes& out, std::string& error);
// Header-only 0x6003 presence: broadcast, repeat 2, sequenced.
Status build_hall_presence(std::uint32_t prefix, std::uint16_t transaction, TransportBytes& out);
// 0x6101 minidata: the same participant minidata as the announcement (template, save ID, flag 0)
// with the given lobby status (1 or 2 only). Broadcast, repeat 5, sequenced.
Status build_hall_minidata(const MacAddress& local, const TransportBytes& hunter_template, std::uint8_t lobby_status,
                           std::uint32_t prefix, std::uint16_t transaction, TransportBytes& out);
// 0x6404 type 15 state reply, unicast to peer (outer and nested destination), descriptor = name,
// payload = pose + two zero bytes. Single-send: prefix 0, repeat 0. The pose must have finite X/Z,
// area and flag 0, state 0 and motion 0 or 1 (the template pose or the latest movement target).
Status build_hall_state_reply(std::string_view name, const MacAddress& peer, const TransportBytes& pose,
                              std::uint16_t transaction, TransportBytes& out);
// Departure with an explicit transaction (the no-argument form uses transaction 2).
Status build_hall_departure(std::uint16_t transaction, TransportBytes& out);

// Joiner-style counters (VERIFIED 4B.4.8): sequenced records take the current prefix, which then
// advances by that record's PSP datagram length; single-send records use prefix 0; every
// constructed record (not copy) takes the next transaction. Starts at prefix 1, transaction 1.
class HallSequencer {
public:
    std::uint32_t sequenced(std::size_t psp_datagram_bytes) noexcept { const auto p = prefix_; prefix_ += static_cast<std::uint32_t>(psp_datagram_bytes); return p; }
    std::uint16_t transaction() noexcept { return transaction_++; }
    std::uint32_t next_prefix() const noexcept { return prefix_; }
    std::uint16_t next_transaction() const noexcept { return transaction_; }
private:
    std::uint32_t prefix_{1}; std::uint16_t transaction_{1};
};

// Outbound kinds and the per-mode allowlist and hard caps (Stage 4B.6.3A section of the doc).
enum class HallOutbound : std::uint8_t { announce, presence, status2, state_reply, departure, status1, walk, stationary, count };
inline constexpr unsigned kMaxPresence = 7, kMaxStatus2 = 6, kMaxStateReplies = 3, kMaxDeparture = 1, kMaxStatus1 = 1;
inline constexpr unsigned kMaxVisibilityOutbound = kMaxAnnounceCopies + kMaxPresence + kMaxStatus2 + kMaxStateReplies + kMaxDeparture + kMaxStatus1; // 20
inline constexpr TransportTime kJoinHoldMs = 3000, kPresenceIntervalMs = 2000, kStatusRefreshMs = 2000, kDepartureGraceMs = 500;
const char* outbound_name(HallOutbound kind) noexcept;
// Diagnostic modes: announcement-only (0x6201/0x6205), visibility (+ presence, status 2/1, type 15),
// movement (+ type 10 walk/stationary updates). Each mode keeps the previous mode's caps.
enum class HallMode : std::uint8_t { announce, visibility, movement };
bool hall_outbound_permitted(HallMode mode, HallOutbound kind) noexcept;
unsigned hall_outbound_cap(HallMode mode, HallOutbound kind, unsigned announce_copies) noexcept;
unsigned hall_outbound_total_cap(HallMode mode, unsigned announce_copies) noexcept;
inline bool hall_outbound_permitted(bool visibility, HallOutbound kind) noexcept {
    return hall_outbound_permitted(visibility ? HallMode::visibility : HallMode::announce, kind);
}
inline unsigned hall_outbound_cap(bool visibility, HallOutbound kind, unsigned announce_copies) noexcept {
    return hall_outbound_cap(visibility ? HallMode::visibility : HallMode::announce, kind, announce_copies);
}

// ---- Stage 4B.6.4A movement (0x6402 type 10, existing experimental schema) ----
// Template: 2..6 samples of 12 bytes (f32 X, f32 Z, u16 heading, u8 state, u8 motion; LE) from an
// observed joiner walk. Diagnostic restrictions (evidence: 4B.4.8 capture, 4B.4.4/4B.4.6 static):
// state 0; motion 1 (walking) then 0 (standing), ending standing; every step, including from the
// spawn pose, <= 118 units (largest observed walking step 117.7); walking heading within 45 deg of
// the next displacement (forward walk); standing samples keep the previous heading.
inline constexpr std::size_t kMovementSampleBytes = 12, kMaxPathSamples = 6;
inline constexpr float kMaxWalkStep = 118.0F;
inline constexpr double kMaxWalkHeadingDeg = 45.0;
inline constexpr std::size_t kNativeMovementBytes = 92, kPspMovementBytes = 74;
inline constexpr std::uint32_t kMovementType = 10;
// Genuine producer: every 20 frames (VERIFIED 665..668 ms), single-send (prefix 0, repeat 0).
inline constexpr TransportTime kMovementIntervalMs = 667, kMovementSettleMs = 1000;
inline constexpr unsigned kMaxWalkUpdates = kMaxPathSamples, kMaxStationaryUpdates = 15, kMaxType10 = 15; // 15 = 10000 / 667.
inline constexpr unsigned kMaxMovementOutbound = kMaxVisibilityOutbound + kMaxType10; // 35
struct MovementSample { float x{}, z{}; std::uint16_t heading{}; std::uint8_t state{}, motion{}; };
Status parse_movement_template(const TransportBytes& bytes, const TransportBytes& pose_template, std::vector<MovementSample>& out);
Status load_movement_template(const std::string& path, const TransportBytes& pose_template, std::vector<MovementSample>& out, std::string& error);
// Native 0x6402 type 10 broadcast: descriptor = name, nested broadcast, payload X/Z/heading/state/motion,
// bytes 0xA, 0xD, 0xE..0xF zero. Single-send: prefix 0, repeat 0.
Status build_hall_movement(std::string_view name, const MovementSample& sample, std::uint16_t transaction, TransportBytes& out);
// Type-15 pose bytes (0x0..0xD) describing a sample: X, Z, heading, area 0, state, motion, flag 0.
TransportBytes movement_pose(const MovementSample& sample);

// Read-only view of one translated native lobby datagram (BE32 prefix + 30-byte native header).
struct NativeLobbyView {
    std::uint32_t sequence{}; std::uint16_t key{}, body{}, transaction{}, status{};
    NativePeerAlias destination{}; std::uint8_t repeat{}; std::size_t size{};
    bool participant{};          // 0x6005/0x6201/0x6202 body with descriptor and minidata.
    bool descriptor_terminated{}; std::uint8_t lobby_status{}; // Only meaningful when participant.
    bool message{}; std::uint32_t x_type{}; NativePeerAlias x_destination{}; // 0x6402/0x6404 D+X body.
};
Status inspect_native_lobby(const TransportBytes& bytes, NativeLobbyView& out) noexcept;
} // namespace mhnet::probe

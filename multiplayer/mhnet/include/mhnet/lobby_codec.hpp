#pragma once

#include "mhnet/registry.hpp"

#include <optional>

namespace mhnet {

using LobbyBytes = std::vector<std::uint8_t>;
struct LobbyInput {
    const std::uint8_t* data{};
    std::size_t size{};
};

enum class LobbyDirection : std::uint8_t { psp_to_native, native_to_psp };
inline constexpr std::size_t kMaxLobbyBodyBytes = 768;
// Stage 4D.3E.2C: Guild Card chunk records only (section 30), exact sizes from the original
// senders: PSP X 0x2FC (body 786), native relay form X 20 + 752 (body 794). Every other record
// keeps the 768-byte cap.
inline constexpr std::size_t kMaxGuildCardBodyBytes = 794;
// Stage 4E.2 (section 35): four-entry quest rosters only, at their exact original sizes: 6605
// PSP 773 / native 909 and 6704 PSP 774 / native 910 (the largest). Every other record keeps 768.
inline constexpr std::size_t kMaxQuestRosterBodyBytes = 910;
inline constexpr std::size_t kMaxLobbyDatagramBytes = 8192;
inline constexpr std::size_t kMaxLobbyStreams = 2 * kMaxPeers;

// Caller-attested removal context, not an inferred original message meaning.
struct LobbyRetiringPermit {
    std::uint16_t key{};
    std::uint8_t identity_slot{};
    MacAddress mac{};
};

struct LobbyContext {
    LobbyDirection direction{LobbyDirection::psp_to_native};
    MembershipGeneration generation{};
    MacAddress source{}; // Resolved external transport identity, checked against registry.
    bool allow_local_source{}; // Explicit outbound/synthetic opt-in; default remote-only.
    // Stage 4B.5 experimental opt-in, disabled by default: minimum Gathering Hall schemas
    // 0x6005/0x6201/0x6202, 0x6101, 0x6402 nested types 10/14 and 0x6404 nested type 15.
    // Also admits the bounded Stage 4D.1 room advertisement/join/cancel schemas.
    // Codec-only: grants no transport send, native delivery or game synchronization.
    bool experimental_hall{};
    std::array<LobbyRetiringPermit, 2> retiring_permits{};
    std::size_t retiring_permit_count{};
    // Verified PRO discovery references ONLY for minidata room-owner metadata.
    // Owned snapshot: never borrowed from the mutable catalog; grants no routing/source admission.
    static constexpr std::size_t kMaxRoomOwnerIdentities = 256;
    MembershipGeneration room_owner_generation{};
    std::array<MacAddress, kMaxRoomOwnerIdentities> room_owner_identities{};
    std::size_t room_owner_count{};
};

struct LobbyResult {
    Status status{Status::ok};
    std::size_t offset{};
    std::size_t records{}; // Zero on failure, including transactional multi-record failures.
};

// Read-only diagnostics: reuse allowlisted header/length/sentinel and record-boundary
// checks. Does not validate embedded identities/body semantics or grant forwarding.
LobbyResult inspect_lobby_datagram_layout(LobbyDirection direction, LobbyInput input) noexcept;

// Routing view of a datagram, from the same validated header/boundary parser as translation
// (allowlist and experimental gate follow context; no registry checks). Destinations are in the
// source form of context.direction: PSP MAC6 or native peer16.
struct LobbyRoute {
    std::size_t records{}, broadcast{}, unicast{};
    bool conflicting_unicast{}; // At least two different unicast destinations.
    std::array<std::uint8_t, 16> destination{}; // First unicast destination, zero padded.
};
LobbyResult inspect_lobby_route(const LobbyContext& context, LobbyInput input, LobbyRoute& out) noexcept;

// Shared outbound routing preflight (Stage 4C.3B.1, review M1): exactly the routing checks
// PdpBridge::submit_lobby applies before translation or send, so the dry-run translation path
// and the transmission path cannot disagree on what is routable. The caller passes its own
// native_to_psp context (the allowlist/experimental gate follows it, as in translation); the
// routing checks themselves are source-independent. Rejections: the parser status; conflicting
// or mixed broadcast/unicast records; a unicast request whose records name a different
// destination; a unicast destination that is not a valid unicast alias (invalid_mac). A
// datagram rejected here must never be translated or counted as translated. Size, null-input
// and health checks remain each caller's own admission rules.
Status preflight_outbound_lobby_route(const LobbyContext& context, const MacAddress& outer_destination,
                                      LobbyInput input, LobbyRoute& route) noexcept;

// Stage 4E.2: participant count (2..4) of the indexed quest roster 0x6704 carried by a datagram
// that the header parser accepts under context (allowlist and experimental gate included); 0
// when it carries none or the layout is rejected. Read-only; grants no translation or delivery.
std::uint8_t indexed_roster_count(const LobbyContext& context, LobbyInput datagram) noexcept;

// Stage 4D.1 transmission shape gate for one complete native quest record. Uses the
// same bounded schema table as translation. Identity/body semantics still require the codec.
bool quest_lobby_record_eligible(LobbyInput input) noexcept;

// Complete input only. On failure out is unchanged; registry is never mutated.
LobbyResult translate_lobby_record(const PeerRegistry& registry, const LobbyContext& context,
                                   LobbyInput input, LobbyBytes& out) noexcept;
LobbyResult translate_lobby_datagram(const PeerRegistry& registry, const LobbyContext& context,
                                     LobbyInput input, LobbyBytes& out) noexcept;

// Synthetic record fragments only: no UDP sequence parsing or real TCP protocol.
// Registry must outlive this synchronous, single-owner object. Errors poison only
// the affected key until reset. Previously successful feed outputs cannot be recalled.
class SyntheticLobbyRecordStream {
public:
    explicit SyntheticLobbyRecordStream(const PeerRegistry& registry,
                                        std::size_t stream_limit = kMaxLobbyStreams) noexcept;
    LobbyResult feed(const LobbyContext& context, LobbyInput fragment, LobbyBytes& out) noexcept;
    LobbyResult finish(const LobbyContext& context, LobbyBytes& out) noexcept;
    void reset() noexcept;
    void reset(const LobbyContext& context) noexcept;
    std::size_t stream_count() const noexcept;
    std::size_t buffered_bytes() const noexcept;

private:
    struct Stream {
        LobbyContext context{};
        LobbyBytes pending{};
        bool failed{};
        bool finished{};
    };
    Stream* find(const LobbyContext& context) noexcept;
    void discard_obsolete() noexcept;
    LobbyResult fail(const LobbyContext& context, Status status, std::size_t offset) noexcept;

    const PeerRegistry& registry_;
    const std::size_t stream_limit_;
    std::array<std::optional<Stream>, kMaxLobbyStreams> streams_{};
};

} // namespace mhnet

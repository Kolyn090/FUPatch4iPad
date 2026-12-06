#pragma once
// Stage 4D.3E.2C Guild Card exchange (ORIGINAL_MULTIPLAYER_LOGIC section 30).
//
// Card layouts: PSP 0x1078 bytes, native 0x100C bytes. Same fields; the 108-byte difference is
// alignment padding (awards u64 at PSP 0x148 / native 0x144) and the Felyne Comrade snapshot
// stride (PSP 13 x 0x40 / native 13 x 0x38). Monster records have the same size but different
// packing. The converters below map every named field; padding is written as zero.
//
// Wire: X types 0/2/16 carry one chunk {save id 8, data, u32 aux, u32 index}; data is 0x2E0
// (PSP, chunk 5 copies 0x218) or 0x2DC (native, chunk 5 copies 0x1C0). X types 1/3 are the
// acknowledgments {u32 result, u32 aux, u32 index}. The codec only carries PSP-layout chunks
// (payload 752) on both sides. On the native side such a record is MHNet's relay form; the
// game's own form (payload 748) is converted by GuildCardRelay and never reaches the codec.
//
// GuildCardRelay implements the section 30 schedules: one relay acknowledgment per directional
// transfer (native chunk 1 for native->PSP, PSP chunk 4 for PSP->native), never at index 5;
// every other acknowledgment, and always the final one, comes from the receiving game.
#include "mhnet/lobby_codec.hpp"
#include "mhnet/native_adapter.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mhnet {

inline constexpr std::size_t kPspCardBytes = 0x1078, kNativeCardBytes = 0x100C;
inline constexpr std::size_t kGuildCardChunks = 6;
inline constexpr std::size_t kPspCardChunk = 0x2E0, kNativeCardChunk = 0x2DC;
inline constexpr std::size_t kPspCardLastChunk = 0x218, kNativeCardLastChunk = 0x1C0;
inline constexpr std::size_t kPspCardChunkPayload = 8 + kPspCardChunk + 8;       // 752
inline constexpr std::size_t kNativeCardChunkPayload = 8 + kNativeCardChunk + 8; // 748
inline constexpr std::size_t kGuildCardAckPayload = 12;

// Field conversion. Returns false (output unspecified) when the source carries a value that has
// no representation on the other platform: PSP monster-record byte +1 or flag bits 5-7 or count
// bits 14-15; native monster-record bits 5-6 or 21-31.
bool psp_card_to_native(const std::uint8_t* psp, std::uint8_t* native) noexcept;
bool native_card_to_psp(const std::uint8_t* native, std::uint8_t* psp) noexcept;
// Byte map used by the converters: PSP offset of a native data byte, or -1 for native padding.
long guild_card_psp_offset(std::size_t native_offset) noexcept;
// True when the monster records of a card are representable on the other platform.
bool psp_card_representable(const std::uint8_t* psp) noexcept;
bool native_card_representable(const std::uint8_t* native) noexcept;

// Parsed native-form Guild Card datagram (BE32 prefix + exactly one record).
enum class GuildCardForm : std::uint8_t { none, game_chunk, relay_chunk, ack };
struct GuildCardRecord {
    GuildCardForm form{GuildCardForm::none};
    std::uint16_t key{};
    std::uint32_t type{}, aux{}, index{};
    bool broadcast{};
    bool destination_valid{};   // Header destination alias decoded (always false for broadcast).
    MacAddress destination{};   // Recipient named by the record header.
    std::size_t payload{}; // Offset of the X payload within the datagram.
};
GuildCardRecord parse_native_guild_card(const std::uint8_t* data, std::size_t size) noexcept;

struct GuildCardRoute {
    native::PeerTicket destination{};
    native::OutboundStamp stamp{};
};
struct GuildCardAction {
    enum class Kind : std::uint8_t { to_remote, to_local };
    Kind kind{Kind::to_remote};
    MacAddress peer{};        // Remote hunter: destination (to_remote) or apparent sender (to_local).
    GuildCardRoute route{};   // to_remote only.
    LobbyBytes bytes{};       // Native-form datagram: relay form to_remote, game form to_local.
    bool relay_ack{};         // The one bridge-originated acknowledgment of a transfer.
};
enum class GuildCardDisposition : std::uint8_t { not_card, consumed, dropped };
struct GuildCardRelayStats {
    std::uint64_t chunks_in{}, chunks_out{}, acks_forwarded{}, relay_acks{}, acks_consumed{};
    std::uint64_t final_results{}, broadcasts{}, unrepresentable{}, unexpected{}, no_transfer{};
    std::uint64_t capacity{}, expired{}, forgotten{}, resets{};
    std::uint64_t unknown_recipient{};   // Header recipient absent from the session (or route mismatch).
};

class GuildCardRelay {
public:
    // Ten reassembly slots per direction: the original receiver's own slot count.
    static constexpr std::size_t kSlots = 20;
    static constexpr std::uint64_t kIdleMs = 15000; // Above the original 300-tick windows.

    GuildCardRelay();
    // A datagram the game sends along `route`. not_card: the caller continues normally. The
    // recipient is the one named by the record header: the native game sends all hall traffic,
    // directed records included, through sendUDPALL (section 32), so a broadcast route is normal.
    // `peers` is the session's current remote set; it supplies the recipient's identity.
    GuildCardDisposition outbound(const GuildCardRoute& route, const native::PeerTicket* peers, std::size_t count,
                                  const std::uint8_t* data, std::size_t size,
                                  std::uint64_t now, std::vector<GuildCardAction>& out);
    // A codec-translated datagram received from `peer`.
    GuildCardDisposition inbound(const native::PeerTicket& peer, const std::uint8_t* data, std::size_t size,
                                 std::uint64_t now, std::vector<GuildCardAction>& out);
    // Peer set changed (departure or reentry): drop transfers of peers not in `peers` with the
    // same incarnation.
    void retain(const native::PeerTicket* peers, std::size_t count) noexcept;
    void expire(std::uint64_t now) noexcept;
    void reset() noexcept;
    std::size_t active() const noexcept;
    GuildCardRelayStats stats() const noexcept { return stats_; }

private:
    enum class Direction : std::uint8_t { in, out };
    struct Slot {
        bool used{}, failed{}, save_known{};
        Direction direction{Direction::in};
        MacAddress peer{};
        std::uint32_t incarnation{}, aux{};
        std::array<std::uint8_t, 8> save{};
        std::vector<std::uint8_t> source;       // PSP card (in) or native card (out).
        unsigned have{};                          // Source chunks received, in order.
        int awaiting{-1};                         // Target ack index expected.
        std::uint32_t result{}; bool has_result{};
        LobbyBytes chunk_template, ack_template;
        std::uint32_t chunk0_type{};
        GuildCardRoute route{}; bool has_route{};
        std::uint64_t last{};
    };
    Slot* find(Direction d, const MacAddress& peer, std::uint32_t aux) noexcept;
    Slot* open(Direction d, const MacAddress& peer, std::uint32_t incarnation, std::uint32_t aux, std::uint64_t now);
    void release(Slot& s) noexcept;
    LobbyBytes build_chunk(const Slot& s, const LobbyBytes& tmpl, std::uint32_t type, unsigned index, bool to_psp) const;
    static LobbyBytes rewrite_ack(const LobbyBytes& tmpl, std::uint32_t index);
    void store_chunk(Slot& s, const std::uint8_t* payload, unsigned index, bool psp) noexcept;

    std::array<Slot, kSlots> slots_{};
    GuildCardRelayStats stats_{};
};

} // namespace mhnet

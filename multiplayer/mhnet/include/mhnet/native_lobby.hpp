#pragma once
// Stage 4C.3B native lobby UDP channel (portable core). Two bounded, preallocated queues connect the
// game-facing hooks (game/main threads) with the backend owner thread:
//   * OutboundLobbyQueue: native game datagrams (envelope already stripped, payload copied by the
//     hook) waiting for owner-thread translation (4C.3B: dry run only) or, later, transmission.
//   * InboundLobbyQueue: translated PSP datagrams waiting for the game's receiveUDP (not produced
//     in 4C.3B; 4C.3C.1A admits only an owner-acknowledged receive context).
// Every entry carries a PeerTicket (session generation + peer incarnation) that is revalidated
// against the Adapter by the consumer. Queue locks are leaf locks: no other lock, Objective-C call
// or socket operation ever runs while one is held. No allocation after construction.
#include "mhnet/native_adapter.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <atomic>
#include <mutex>
#include <vector>

namespace mhnet::native {
inline constexpr std::size_t kLobbyEntryBytes = 8192;   // PdpTransport / kMaxPdpDatagram ceiling.
inline constexpr std::uint16_t kLobbyPort = 10000;      // Logical lobby port (gameplay is 20001).

struct OutboundLobbyEntry {
    PeerTicket destination{};
    std::uint16_t port{kLobbyPort};      // 10000 lobby; 20001 QuestNet gameplay (separate queue).
    OutboundStamp stamp{};
    std::uint64_t sequence{}, enqueued_ms{};
    std::size_t size{};
    std::array<std::uint8_t, kLobbyEntryBytes> bytes{};
};
struct OutboundLobbyStats {
    std::uint64_t pushed{}, popped{}, full{}, too_large{}, closed{}, flushed{};
    std::size_t depth{}, high_water{};
};

class OutboundLobbyQueue {
public:
    enum class Push : std::uint8_t { ok, full, too_large, closed };
    explicit OutboundLobbyQueue(std::size_t capacity = 32);   // Allocates once (not on a game thread).
    OutboundLobbyQueue(const OutboundLobbyQueue&) = delete; OutboundLobbyQueue& operator=(const OutboundLobbyQueue&) = delete;
    // Producer (game thread): copies `size` bytes; the caller's buffer may be released on return.
    Push push(const PeerTicket& destination, const std::uint8_t* data, std::size_t size, std::uint64_t now_ms, const OutboundStamp& stamp = {},
              std::uint16_t port = kLobbyPort) noexcept;
    // Consumer (owner thread): FIFO.
    bool pop(OutboundLobbyEntry& out) noexcept;
    // Discards every queued entry (generation end); returns how many.
    std::size_t flush() noexcept;
    // Permanent: refuses every later push and discards the queue (shutdown).
    void close() noexcept;
    std::size_t capacity() const noexcept { return slots_.size(); }
    OutboundLobbyStats stats() const noexcept;
private:
    mutable std::mutex mutex_;
    std::vector<OutboundLobbyEntry> slots_;
    std::size_t head_{}, count_{};
    std::uint64_t next_sequence_{};
    bool closed_{};
    OutboundLobbyStats stats_{};
};

struct InboundLobbyEntry {
    PeerTicket source{};
    ReceiveToken context{};
    std::uint16_t port{kLobbyPort};
    bool critical{};                    // Announcement/departure family: protected from eviction.
    std::size_t size{};
    std::array<std::uint8_t, kLobbyEntryBytes> bytes{};
};
struct InboundLobbyStats {
    std::uint64_t pushed{}, popped{}, evicted_normal{}, dropped_critical{}, too_large{}, closed{}, flushed{};
    std::size_t depth{}, high_water{};
};

struct NativeReceiveSnapshot {
    std::uint64_t delivered{}, truncated{}, empty{}, invalid_arguments{}, stale{}, ref_zero_discard{};
    std::uint64_t pending{}, unmatched{}, stale_generation{}, stale_incarnation{}, stale_lifetime{};
};
class NativeReceiveStats {
public:
    NativeReceiveSnapshot snapshot() const noexcept;
private:
    friend class Adapter;
    friend struct NativeReceiveStatsTestAccess; // Defined only in the unit-test translation unit.
    mutable std::mutex mutex_;
    NativeReceiveSnapshot values_{};
};
struct ReceiveLedgerSnapshot {
    ReceiveToken token{};
    std::uint32_t references{};
    bool ready{}, matched{};
    NativeReceiveSnapshot receive{};
    ReceiveAdmissionSnapshot admission{};
    InboundLobbyStats queue{};
    std::uint64_t lifetime_flushed{};
};


// Overflow policy: when full, the oldest *non-critical* entry is evicted (the original GameKit
// queue dropped the oldest of 64 entries). If every queued entry is critical, the incoming
// datagram is dropped instead (counted), so a queued announcement or departure is never evicted
// by later traffic.
enum class InboundPush : std::uint8_t { ok, evicted_oldest_normal, dropped_full_critical, too_large, closed, udp_closed_epoch };
class InboundLobbyQueue {
public:
    using Push = InboundPush;
    explicit InboundLobbyQueue(std::size_t capacity = 64);
    InboundLobbyQueue(const InboundLobbyQueue&) = delete; InboundLobbyQueue& operator=(const InboundLobbyQueue&) = delete;
    Push push(const PeerTicket& source, std::uint16_t port, bool critical, const std::uint8_t* data, std::size_t size,
              ReceiveToken context = {}) noexcept;
    bool pop(InboundLobbyEntry& out) noexcept;
    std::size_t flush() noexcept;
    void close() noexcept;
    std::size_t capacity() const noexcept { return slots_.size(); }
    InboundLobbyStats stats() const noexcept;
private:
    mutable std::mutex mutex_;
    std::vector<InboundLobbyEntry> slots_;      // Ring of `count_` entries from `head_`.
    std::size_t head_{}, count_{};
    bool closed_{};
    InboundLobbyStats stats_{};
};

// Native receiveUDP:maxLength:sender:recvPort: semantics (CONFIRMED 0x100453F34, minus its
// envelope handling, which belongs to GameKit only):
//   * empty queue -> 0 (the facade reports WOULD_BLOCK), nothing written;
//   * otherwise n = min(size, maxLength) bytes are copied, any excess is silently dropped
//     (truncation, counted), `sender` gets exactly 16 bytes (the peer alias: 12 hex + 4 NUL), *port
//     the logical source port, and n is returned.
// Defensive (the original would write through them): a null buffer, sender or port, or
// maxLength <= 0, returns 0 without consuming an entry. Entries whose ticket the Adapter no
// longer accepts (other generation, departed or re-admitted peer) are discarded first.
// Stage 4C.3C accounting: ref_zero_discard counts entries consumed while the game's UDP
// refcount is zero (never delivered); delivered includes truncated entries — truncation is a
// delivery attribute reported separately, never a second disposition.
int deliver_native_receive(InboundLobbyQueue& queue, Adapter& adapter, void* buffer, int max_length,
                           char* sender16, unsigned short* port, NativeReceiveStats& stats) noexcept;

// Returns the key of the first record of a native lobby datagram (BE32 prefix + 30-byte header),
// or 0 when too short. Diagnostics only.
bool outbound_lobby_eligible(const std::uint8_t* data, std::size_t size) noexcept;

std::uint16_t native_lobby_key(const std::uint8_t* data, std::size_t size) noexcept;

// Stage 4E.3 (ORIGINAL_MULTIPLAYER_LOGIC section 36): request correlation for outbound 0x6005.
// The PSP sends an identification reply (0x6005) only in answer to a 0x6004. The native game also
// announces itself with an unsolicited 0x6005 to every newly listed match player (GameKit glue
// 0x1002183F8), before its own 0x6201. A PSP adds the joiner from that announcement, and its
// original hall-full test (0x088AFBC0) then counts the joiner itself and answers the 0x6201 with
// 0x8072 when three hunters are present. MHNet cannot tell PSP from native recipients on the
// PSP-form wire, so the gate covers exactly the window in which an announcement can precede the
// sender's 0x6201: until the local 0x6201 of the session generation has been transmitted, a
// 0x6005 is transmitted only against an owed 0x6004 from its addressee (one reply per request,
// same peer incarnation). After the local 0x6201, 0x6005 transmission is unchanged; owed replies
// are still consumed. Departed or re-admitted peers and a new generation drop owed replies.
struct IdentifyGateStats { std::uint64_t requests{}, answered{}, suppressed{}; };
class IdentifyReplyGate {
public:
    // An admitted, translated (native-form) datagram from `source`: each 0x6004 owes one reply.
    void inbound(const PeerTicket& source, const std::uint8_t* data, std::size_t size) noexcept;
    // Transmission decision for a native-form datagram. `peers` are the current remote tickets.
    // Returns false when it carries a 0x6005 that may not be transmitted; nothing is consumed then.
    bool outbound(std::uint64_t generation, const PeerTicket* peers, std::size_t count,
                  const std::uint8_t* data, std::size_t size) noexcept;
    // A datagram was handed to the transport: records the local 0x6201 of this generation.
    void transmitted(std::uint64_t generation, const std::uint8_t* data, std::size_t size) noexcept;
    bool joined() const noexcept { return joined_; }
    IdentifyGateStats stats() const noexcept { return stats_; }
private:
    struct Owed { PeerTicket ticket{}; std::uint32_t count{}; };
    void scope(std::uint64_t generation) noexcept;
    std::array<Owed, kMaxPeers> owed_{};
    std::uint64_t generation_{};
    bool joined_{};
    IdentifyGateStats stats_{};
};

// Stage 4C.3C (review refinement: critical-packet protection): scans an already-translated
// native lobby datagram (BE32 prefix + records of 30-byte header + body) and reports whether
// any record carries a participant-family or departure key (0x6201, 0x6202, 0x6005, 0x6205).
// A queue-policy scan over codec-validated bytes, not new codec validation: a malformed walk
// conservatively returns false. Used by the inbound producer to set the §9.3 critical flag.
bool native_lobby_critical(const std::uint8_t* data, std::size_t size) noexcept;

// Stage 4D.2C native QuestNet stream slots. The game's seven GameCenterSupport Tcp* methods keep their
// original return contract (CONFIRMED 0x100455DAC..0x100456374, ORIGINAL_MULTIPLAYER_LOGIC section 16):
// four slots; open/listen return a slot or -1; connect returns -1 unused, -2 not matching,
// -3 empty peer, 0 pending, 1 connected; accept turns the listening slot itself into the
// connection and returns 1 once (sender alias + listen port), 0 while pending; send copies the whole
// buffer and returns 0, or 1 on failure; recv returns -1 when not matching / unused / not connected,
// otherwise the number of bytes copied (0 = none). Unlike the original GameKit message queue, recv is
// a byte stream and never drops the unread remainder (the game's framer accumulates records).
// Game threads use the public API; the owner thread uses the owner API. One leaf mutex; no I/O.
inline constexpr std::size_t kStreamSlots = 4;
inline constexpr std::size_t kStreamRingBytes = 65536;
enum class StreamSlotState : std::uint8_t { free, connector, listener, connected, broken };
struct StreamSlotView {
    int slot{-1}; std::uint64_t incarnation{}, generation{};
    StreamSlotState state{StreamSlotState::free};
    bool connect_requested{}; std::uint16_t port{}; NativePeerAlias peer{};
    std::size_t outbound{}, inbound_space{};
    bool remote_closed{};   // Broken by the peer's orderly EOF after a complete drain.
};
struct StreamSlotStats {
    std::uint64_t opened{}, listened{}, connected{}, accepted{}, broken{}, closed{}, reset{};
    std::uint64_t sent_bytes{}, send_failures{}, received_bytes{}, owner_out_bytes{}, owner_in_bytes{};
    std::uint64_t remote_closed{}, remote_closed_discarded_bytes{}, remote_closed_peer_lost{};
};
class NativeStreamSlots {
public:
    NativeStreamSlots();
    NativeStreamSlots(const NativeStreamSlots&) = delete; NativeStreamSlots& operator=(const NativeStreamSlots&) = delete;
    // Game threads.
    int open(const char* peer16, std::uint16_t port, std::uint64_t generation) noexcept;
    int listen(std::uint16_t port, std::uint64_t generation) noexcept;
    int connect(int slot, bool matching) noexcept;
    int accept(int slot, bool matching, char* sender16, unsigned short* port) noexcept;
    int send(int slot, bool matching, const void* data, int length) noexcept;
    int recv(int slot, bool matching, void* data, int length) noexcept;
    void close(int slot) noexcept;
    // Owner thread.
    std::size_t views(std::array<StreamSlotView, kStreamSlots>& out) const noexcept;
    void mark_connected(int slot, std::uint64_t incarnation, const NativePeerAlias& peer) noexcept;
    void mark_broken(int slot, std::uint64_t incarnation) noexcept;            // Transport failure: TcpSend 1.
    // Stage 4D.2F original remote-shutdown semantics: a remote TcpClose is invisible to the original
    // sender (100456228 keeps returning 0 while the peer is a match member). After an orderly EOF and
    // a complete drain the slot is broken but TcpSend accepts and discards (0, no socket write).
    void mark_remote_closed(int slot, std::uint64_t incarnation) noexcept;
    void mark_peer_lost(int slot, std::uint64_t incarnation) noexcept;         // Peer left the session: TcpSend 1.
    std::size_t peek_outbound(int slot, std::uint64_t incarnation, std::uint8_t* out, std::size_t max) const noexcept;
    void drop_outbound(int slot, std::uint64_t incarnation, std::size_t n) noexcept;
    bool put_inbound(int slot, std::uint64_t incarnation, const std::uint8_t* data, std::size_t n) noexcept;
    void reset() noexcept;                                // Session end: every slot becomes unused.
    StreamSlotStats stats() const noexcept;
private:
    struct Ring {
        std::vector<std::uint8_t> bytes; std::size_t head{}, size{};
        std::size_t space() const noexcept { return bytes.size() - size; }
        void clear() noexcept { head = size = 0; }
        bool push(const std::uint8_t* d, std::size_t n) noexcept;
        std::size_t peek(std::uint8_t* d, std::size_t n) const noexcept;
        void drop(std::size_t n) noexcept;
    };
    struct Slot {
        StreamSlotState state{StreamSlotState::free}; std::uint64_t incarnation{}, generation{};
        bool connect_requested{}, accept_reported{}, remote_closed{}; std::uint16_t port{}; NativePeerAlias peer{};
        Ring out, in;
    };
    Slot* live(int slot, std::uint64_t incarnation) noexcept;
    const Slot* live(int slot, std::uint64_t incarnation) const noexcept;
    int claim(std::uint16_t port, std::uint64_t generation, StreamSlotState state) noexcept;
    mutable std::mutex mutex_;
    std::array<Slot, kStreamSlots> slots_{};
    std::uint64_t next_incarnation_{};
    StreamSlotStats stats_{};
};
} // namespace mhnet::native

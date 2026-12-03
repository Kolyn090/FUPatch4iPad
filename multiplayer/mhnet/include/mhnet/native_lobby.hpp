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
    Push push(const PeerTicket& destination, const std::uint8_t* data, std::size_t size, std::uint64_t now_ms, const OutboundStamp& stamp = {}) noexcept;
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

// Stage 4C.3C (review refinement: critical-packet protection): scans an already-translated
// native lobby datagram (BE32 prefix + records of 30-byte header + body) and reports whether
// any record carries a participant-family or departure key (0x6201, 0x6202, 0x6005, 0x6205).
// A queue-policy scan over codec-validated bytes, not new codec validation: a malformed walk
// conservatively returns false. Used by the inbound producer to set the §9.3 critical flag.
bool native_lobby_critical(const std::uint8_t* data, std::size_t size) noexcept;
} // namespace mhnet::native

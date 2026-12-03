#pragma once
#include "mhnet/lobby_receive_evidence.hpp"
#include "mhnet/native_adapter.hpp"

namespace mhnet::native {
enum class FidelityState : unsigned { waiting, armed, candidate, claimed, complete, writing, written, inconclusive, write_failed };
struct FidelityReceipt { std::uint64_t observation{}, deadline_ms{}; };
struct FidelityRecord {
    LobbyReceiveEvidence input{};
    PeerTicket ticket{};
    ReceiveToken context{};
    std::uint64_t observation{1}, activated_ms{}, selected_ms{}, delivered_ms{};
    std::uint64_t popped{}, evicted{}, flushed{}, delivered_ordinal{}, delivered_evicted{}, delivered_flushed{};
    ReceiveToken delivered_context{};
    PeerTicket delivered_ticket{};
    std::uint16_t entry_port{};
    int returned{}, max_length{};
    std::uint16_t actual_port{};
    NativePeerAlias actual_sender{};
    std::array<std::uint8_t, 8192> actual{};
};
// Lifetime: Runtime/Adapter/owner and any asynchronous writer must outlive all users. The native
// Runtime is process-lifetime. Only Adapter state synchronization mutates waiting/armed/candidate.
// claimed gives exactly one hook exclusive output ownership; complete publishes immutable bytes.
// Closure/timeout never recycles a claimed/completed record. There is no reset/rearm API.
struct ReceiveFidelity {
    std::atomic<FidelityState> state{FidelityState::waiting};
    FidelityRecord record{};
    std::uint64_t deadline_ms{}; // Adapter-only until the selected receipt is issued.
    std::atomic<std::uint64_t> input_copies{0}, output_copies{0};
    void abandon() noexcept;
    // Called outside Adapter locks, before returning to the original caller. No I/O or allocation.
    void observe(FidelityReceipt receipt, int result, int capacity, const void* buffer,
                 const char* sender, const void* port, std::uint64_t now) noexcept;
};
inline constexpr std::size_t kFidelityFileLimit = 32768;
// Versioned single-record format. encode/decode use only bounded caller-owned storage.
bool encode_fidelity(const FidelityRecord&, std::uint8_t* out, std::size_t capacity, std::size_t& size) noexcept;
bool decode_fidelity(const std::uint8_t*, std::size_t, FidelityRecord&) noexcept;
// Offline: fresh registry and accepted codec, independent of the captured runtime translation.
// Returns false for incomplete metadata, identity/routing/byte/ABI mismatch. Truncation is valid
// ABI evidence, but require_full=true (physical closure default) requires the complete payload.
bool compare_fidelity(const FidelityRecord&, bool require_full = true) noexcept;
}

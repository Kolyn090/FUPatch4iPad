#pragma once
#include "mhnet/native_receive_fidelity.hpp"
#include "mhnet/native_lobby.hpp"
namespace mhnet::native {
// Owner-only acquisition; complete release-publishes immutable storage to the async writer.
// No reset, retry or replacement candidate. Runtime and recorder have process lifetime.
enum SendField : std::size_t {
    Activated, Selected, Observed, Queued, Sequence, Generation, Epoch, Revision,
    Core, Routing, Resource, Broadcast, RosterCount, OriginalSize, TranslatedSize,
    ActualSize, OpGeneration, OpIncarnation, OpId, PeerGeneration, PeerIncarnation,
    PermitGeneration, PermitEpoch, PermitRevision, PermitCore, PermitRouting,
    PermitResource, Committed, Consumed, ActualResource, LocalPort, RemotePort,
    ResultBits, SavedErrno, AdmissionPeerGeneration, AdmissionPeerIncarnation, ActualOpGeneration, ActualOpIncarnation, ActualOpId, FieldCount
};
struct SendFidelityRecord {
    std::array<std::uint64_t,FieldCount> fields{};
    std::array<MacAddress,kMaxPeers> macs{};
    std::array<Ipv4Address,kMaxPeers> ips{};
    MacAddress outer{}, peer{}, admitted_peer{};
    Ipv4Address local{}, remote{}, admitted_remote{};
    std::array<std::uint8_t,8192> original{}, translated{}, actual{};
};
struct SendFidelity {
    std::atomic<FidelityState> state{FidelityState::waiting};
    SendFidelityRecord record{};
    Clock* clock{}; // Borrowed monotonic clock; no calls while Adapter/queue locks are held.
    void activate(std::uint64_t now) noexcept;
    void tick(std::uint64_t now) noexcept;
};
bool encode_send_fidelity(const SendFidelityRecord&,std::uint8_t*,std::size_t,std::size_t&) noexcept;
bool decode_send_fidelity(const std::uint8_t*,std::size_t,SendFidelityRecord&) noexcept;
bool compare_send_fidelity(const SendFidelityRecord&) noexcept;
}

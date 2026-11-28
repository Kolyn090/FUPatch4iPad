#pragma once
#include "mhnet/ptp_transport.hpp"
#include "mhnet/identity.hpp"
#include <limits>
namespace test {
using namespace mhnet;
struct NativeSlotToken { MembershipGeneration generation{}; std::uint64_t incarnation{}; std::size_t slot{}; };
struct NativeAcceptOutput { std::size_t slot{}; NativePeerAlias peer{}; std::uint16_t port{}; };
// Test-only ownership model, not an ABI or implementation of native hooks.
class NativeSlotModel {
public:
    explicit NativeSlotModel(PtpTransport& transport) : transport_(transport) {}
    ~NativeSlotModel() { reset(); }
    Status listen(MembershipGeneration gen, std::uint32_t local, const MacAddress& peer,
                  std::uint32_t remote, NativeSlotToken& out) {
        std::size_t i = 0; while (i < slots_.size() && slots_[i]) ++i;
        if (i == slots_.size()) return Status::capacity_reached;
        if (incarnations_[i] == std::numeric_limits<std::uint64_t>::max()) return Status::generation_exhausted;
        TransportHandle h; const auto status = transport_.listen(gen, local, peer, remote, h);
        if (status != Status::ok) return status;
        const NativeSlotToken token{gen, ++incarnations_[i], i}; slots_[i] = Slot{token, h}; out = token; return Status::ok;
    }
    Status accept(NativeSlotToken token, TransportOperation& out) {
        const auto* slot = find(token); return slot ? transport_.accept(slot->backend, out) : Status::stale_operation;
    }
    Status complete(NativeSlotToken token, TransportOperation op, Status result, TransportEndpoint remote, NativeAcceptOutput& out) {
        auto* slot = find(token); if (!slot || !same_handle(slot->backend, op.handle)) return Status::stale_operation;
        PtpAccepted accepted{}; const auto status = transport_.complete_accept(op, result, remote, accepted);
        if (status != Status::ok) return status;
        if (accepted.handle.incarnation == 0) return transport_.operation_status(op);
        NativePeerAlias alias{}; const auto encoded = encode_unicast(accepted.peer, alias);
        if (encoded != Status::ok) { transport_.close(accepted.handle); return encoded; }
        const auto old = slot->backend;
        slot->backend = accepted.handle; // Mark replacement before releasing old resource.
        transport_.close(old);
        out = NativeAcceptOutput{token.slot, alias, accepted.remote_port}; return Status::ok;
    }
    Status close(NativeSlotToken token) {
        auto* slot = find(token); if (!slot) return Status::stale_operation;
        const auto h = slot->backend; slots_[token.slot].reset(); return transport_.close(h);
    }
    std::optional<TransportHandle> backend(NativeSlotToken token) {
        const auto* slot = find(token); return slot ? std::optional<TransportHandle>(slot->backend) : std::nullopt;
    }
    void reset() { for (auto& slot : slots_) if (slot) { const auto h = slot->backend; slot.reset(); transport_.close(h); } }
private:
    struct Slot { NativeSlotToken token{}; TransportHandle backend{}; };
    Slot* find(NativeSlotToken token) {
        if (token.slot >= slots_.size() || !slots_[token.slot]) return nullptr;
        auto& slot = *slots_[token.slot];
        return slot.token.generation == token.generation && slot.token.incarnation == token.incarnation ? &slot : nullptr;
    }
    PtpTransport& transport_; std::array<std::optional<Slot>, 4> slots_{}; std::array<std::uint64_t, 4> incarnations_{};
};
} // namespace test

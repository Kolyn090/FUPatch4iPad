#pragma once
#include "mhnet/transport_types.hpp"
namespace mhnet {
struct GameplayStreamKey { TransportHandle connection{}; MacAddress source{}; };
struct GameplayFrameLimits { std::size_t feed_bytes{8192}, records{64}; };
// Diagnostic framing only: no quest schema, participant authority or forwarding permission.
class GameplayDiagnosticFramer {
public:
    explicit GameplayDiagnosticFramer(GameplayStreamKey key, GameplayFrameLimits limits = {}) noexcept : key_(key), limits_(limits) {}
    Status feed(GameplayStreamKey key, TransportInput input, std::vector<TransportBytes>& out) noexcept;
    Status finish(GameplayStreamKey key) noexcept;
    void reset(GameplayStreamKey key) noexcept;
    std::size_t buffered_bytes() const noexcept { return buffered_; }
private:
    bool matches(GameplayStreamKey key) const noexcept;
    Status fail(Status status) noexcept;
    GameplayStreamKey key_{}; GameplayFrameLimits limits_{};
    std::array<std::uint8_t, 255> pending_{};
    std::size_t buffered_{}; bool closed_{};
};
} // namespace mhnet

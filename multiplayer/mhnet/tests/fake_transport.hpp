#pragma once
#include "mhnet/transport_types.hpp"
#include "test_support.hpp"
#include <algorithm>
#include <memory>
namespace test {
using namespace mhnet;
inline constexpr MacAddress local_mac{2, 0x4d, 0x48, 0, 0, 1};
inline constexpr MacAddress broadcast_mac{255, 255, 255, 255, 255, 255};
inline PeerConfig peer(std::uint8_t number) { return {{2, 0x4d, 0x48, 0, 0, number}, {192, 168, 1, number}, "Peer"}; }
struct Membership {
    std::unique_ptr<PeerRegistry> registry;
    MembershipGeneration generation{};
    explicit Membership(std::uint8_t remotes = 3) {
        CHECK(PeerRegistry::create(peer(1), registry) == Status::ok);
        CHECK(registry->begin_membership(generation) == Status::ok);
        for (std::uint8_t n = 2; n < 2 + remotes; ++n) CHECK(registry->connect(generation, peer(n)) == Status::ok);
    }
};
inline TransportInput input(const TransportBytes& bytes) { return {bytes.data(), bytes.size()}; }
class FakeTransport final : public SimulatedTransportIo {
public:
    struct Resource { SimResource id{}; SimResourceKind kind{}; TransportEndpoint local{}; bool listening{}; std::size_t closes{}; };
    std::array<Resource, 1024> history{};
    std::size_t created{}, live{}, close_calls{}, duplicate_closes{}, connect_requests{}, accept_requests{}, accepted{};
    Status create_result{Status::ok}, bind_result{Status::ok}, listen_result{Status::ok}, connect_result{Status::ok}, accept_result{Status::ok};
    Status create(SimResourceKind kind, SimResource& out) noexcept override {
        if (create_result != Status::ok) return create_result;
        if (created == history.size()) return Status::capacity_reached;
        const auto id = static_cast<SimResource>(created + 1);
        history[created++] = Resource{id, kind, {}, false, 0}; ++live; out = id; return Status::ok;
    }
    Resource* find(SimResource id) noexcept {
        for (std::size_t i = 0; i < created; ++i) if (history[i].id == id) return &history[i];
        return nullptr;
    }
    Status bind(SimResource id, TransportEndpoint local) noexcept override {
        auto* r = find(id); if (!r || r->closes) return Status::invalid_endpoint;
        if (bind_result != Status::ok) return bind_result;
        r->local = local; return Status::ok;
    }
    Status listen(SimResource id) noexcept override {
        auto* r = find(id); if (!r || r->closes) return Status::invalid_endpoint;
        if (listen_result != Status::ok) return listen_result;
        r->listening = true; return Status::ok;
    }
    Status request_connect(SimResource id, TransportEndpoint) noexcept override {
        if (!find(id) || find(id)->closes) return Status::invalid_endpoint;
        ++connect_requests; return connect_result;
    }
    Status request_accept(SimResource id) noexcept override {
        if (!find(id) || find(id)->closes || !find(id)->listening) return Status::invalid_endpoint;
        ++accept_requests; return Status::ok;
    }
    Status accept(SimResource listener, SimResource& out) noexcept override {
        if (!find(listener) || find(listener)->closes || !find(listener)->listening) return Status::invalid_endpoint;
        if (accept_result != Status::ok) return accept_result;
        const auto local = find(listener)->local;
        const auto result = create(SimResourceKind::stream, out);
        if (result == Status::ok) { find(out)->local = local; ++accepted; }
        return result;
    }
    void close(SimResource id) noexcept override {
        auto* r = find(id); ++close_calls;
        if (!r || r->closes) { ++duplicate_closes; return; }
        ++r->closes; --live;
    }
    void all_closed() const {
        CHECK(live == 0 && duplicate_closes == 0 && close_calls == created);
        for (std::size_t i = 0; i < created; ++i) CHECK(history[i].closes == 1);
    }
};
} // namespace test

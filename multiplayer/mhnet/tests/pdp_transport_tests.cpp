#include "mhnet/pdp_transport.hpp"
#include "fake_transport.hpp"
#include "allocation_failure.hpp"
#include <limits>
using namespace mhnet;
using test::input;
using test::peer;
namespace {
std::vector<TransportOutcome> outcomes(PdpTransport& p) { std::vector<TransportOutcome> out; CHECK(p.drain_outcomes(out) == Status::ok); return out; }
TransportHandle acquire(PdpTransport& p, MembershipGeneration g, std::uint32_t port = 10000) {
    TransportHandle h; CHECK(p.acquire(g, port, h) == Status::ok); return h;
}
void ownership_and_failures() {
    static_assert(static_cast<unsigned>(Status::would_block) == 30);
    test::Membership m; test::FakeTransport io;
    {
        PdpTransport p(*m.registry, io);
        auto a = acquire(p, m.generation), b = acquire(p, m.generation), c = acquire(p, m.generation, 20001);
        CHECK(!same_handle(a, b) && io.created == 2 && p.stats().owners == 3);
        CHECK(p.release(a) == Status::ok && io.live == 2);
        CHECK(p.release(a) == Status::invalid_endpoint);
        CHECK(p.release(b) == Status::ok && io.live == 1);
        CHECK(p.release(c) == Status::ok && io.live == 0);
        p.reset(); p.reset(); io.all_closed();
        TransportHandle unchanged{99, 99};
        for (std::uint32_t port : {0U, 9999U, 20000U, 65536U}) CHECK(p.acquire(m.generation, port, unchanged) == Status::invalid_endpoint);
        CHECK(unchanged.incarnation == 99);
        io.create_result = Status::resource_exhausted;
        CHECK(p.acquire(m.generation, 10000, unchanged) == Status::resource_exhausted && io.live == 0);
        io.create_result = Status::ok; io.bind_result = Status::transport_failure;
        CHECK(p.acquire(m.generation, 10000, unchanged) == Status::transport_failure && io.live == 0);
        CHECK(p.stats().owners == 0 && unchanged.incarnation == 99); io.all_closed();
    }
    for (unsigned setting = 0; setting < 7; ++setting) {
        PdpOptions o;
        switch (setting) { case 0:o.profile.direct_ipv4=false;break; case 1:o.profile.relay=true;break;
        case 2:o.profile.enet=true;break;case 3:o.profile.upnp=true;break;case 4:o.profile.nat_traversal=true;break;
        case 5:o.profile.local_offset=1;break;case 6:o.profile.remote_offset=1;break; }
        PdpTransport p(*m.registry, io, o); TransportHandle h;
        CHECK(p.acquire(m.generation, 10000, h) == Status::unsupported_profile && io.live == 0);
    }
    PdpOptions o; o.owners = 1; io.bind_result = Status::ok;
    PdpTransport limited(*m.registry, io, o); auto h = acquire(limited, m.generation); TransportHandle other;
    CHECK(limited.acquire(m.generation, 10000, other) == Status::capacity_reached && io.live == 1);
    limited.reset(); CHECK(limited.release(h) == Status::invalid_endpoint); io.all_closed();
}
void routing_and_fanout() {
    for (std::uint8_t peers = 1; peers <= 3; ++peers) {
        test::Membership m(peers); test::FakeTransport io; PdpTransport p(*m.registry, io);
        auto h = acquire(p, m.generation); TransportBytes bytes{0, 5, 0xff, 1, 2};
        std::vector<TransportOperation> ops;
        CHECK(p.send(h, test::broadcast_mac, 20001, input(bytes), ops) == Status::ok && ops.size() == peers);
        CHECK(p.stats().pending == peers && p.stats().received == 0);
        bytes[0] = 99;
        for (std::size_t i = 0; i < ops.size(); ++i) {
            PdpPendingSend w; CHECK(p.pending_send(ops[i], w) == Status::ok);
            CHECK(w.bytes[0] == 0 && w.bytes.size() == 5 && w.source_port == 10000 && w.remote.port == 20001);
            CHECK(w.destination != test::local_mac && w.remote.ipv4 == peer(static_cast<std::uint8_t>(i + 2)).ipv4);
            if (i == 0) {
                CHECK(p.report_send(ops[i], {TransportWriteDisposition::would_block, 0, 0}) == Status::would_block);
                CHECK(p.report_send(ops[i], {TransportWriteDisposition::progress, 4, 0}) == Status::invalid_argument);
                CHECK(p.report_send(ops[i], {TransportWriteDisposition::failure, 0, -51}) == Status::ok);
            } else CHECK(p.report_send(ops[i], {TransportWriteDisposition::progress, 5, 0}) == Status::ok);
        }
        const auto e = outcomes(p); CHECK(e.size() == peers && e[0].error == -51 && e[0].status == Status::transport_failure);
        for (std::size_t i = 1; i < e.size(); ++i) CHECK(e[i].status == Status::ok);
        CHECK(p.report_send(ops.back(), {TransportWriteDisposition::progress, 5, 0}) == Status::stale_operation);
        CHECK(outcomes(p).empty()); p.reset(); io.all_closed();
    }
    test::Membership m; test::FakeTransport io; PdpOptions o; o.endpoint_records = 2;
    PdpTransport limited(*m.registry, io, o); auto h = acquire(limited, m.generation);
    TransportBytes data{1, 2, 3}; std::vector<TransportOperation> ops{{{99, 99}, 99}};
    CHECK(limited.send(h, test::broadcast_mac, 10000, input(data), ops) == Status::capacity_reached);
    CHECK(limited.stats().pending == 0 && ops[0].id == 99 && outcomes(limited).empty());
    CHECK(limited.send(h, peer(2).mac, 10000, input(data), ops) == Status::ok && ops.size() == 1);
    PdpPendingSend old; CHECK(limited.pending_send(ops[0], old) == Status::ok && old.destination == peer(2).mac);
    CHECK(m.registry->remove(m.generation, peer(3).mac) == Status::ok);
    CHECK(limited.pending_send(ops[0], old) == Status::ok && old.remote.ipv4 == peer(2).ipv4); // Snapshot not refanned.
    CHECK(limited.send(h, peer(3).mac, 10000, input(data), ops) == Status::not_found);
    CHECK(limited.send(h, peer(99).mac, 10000, input(data), ops) == Status::not_found);
    CHECK(m.registry->remove(m.generation, peer(2).mac) == Status::ok);
    CHECK(limited.synchronize() == Status::ok && limited.stats().pending == 0);
    CHECK(outcomes(limited)[0].status == Status::retiring_identity);
    limited.reset(); io.all_closed();
}
void receive_and_self() {
    test::Membership m; test::FakeTransport io; PdpTransport p(*m.registry, io);
    const auto lobby = acquire(p, m.generation), game = acquire(p, m.generation, 20001);
    PdpDatagram out; out.source = peer(99).mac; out.bytes = {99};
    CHECK(p.receive(lobby, 10, out).status == Status::would_block && out.bytes == TransportBytes{99});
    TransportBytes a{1, 2, 3}, b{4, 5};
    CHECK(p.incoming(lobby, {peer(2).ipv4, 20001}, 10000, input(a)) == Status::ok);
    CHECK(p.incoming(lobby, {peer(3).ipv4, 10000}, 10000, input(b)) == Status::ok);
    auto small = p.receive(lobby, 2, out); CHECK(small.status == Status::too_small && small.required == 3);
    CHECK(out.source == peer(99).mac && out.bytes == TransportBytes{99} && p.stats().received == 2);
    CHECK(p.receive(lobby, 3, out).status == Status::ok && out.bytes == a && out.source == peer(2).mac);
    CHECK(out.source_port == 20001 && out.destination_port == 10000 && out.generation == m.generation);
    CHECK(p.receive(lobby, 99, out).status == Status::ok && out.bytes == b && out.source == peer(3).mac);
    CHECK(p.incoming(lobby, {peer(99).ipv4, 10000}, 10000, input(a)) == Status::not_found);
    CHECK(p.incoming(lobby, {peer(1).ipv4, 10000}, 10000, input(a)) == Status::local_identity);
    CHECK(p.incoming(lobby, {peer(2).ipv4, 0}, 10000, input(a)) == Status::invalid_endpoint);
    CHECK(p.incoming(lobby, {peer(2).ipv4, 10000}, 20001, input(a)) == Status::invalid_endpoint);
    CHECK(p.incoming(lobby, {peer(2).ipv4, 10000}, 10000, input(a), true) == Status::truncated);
    CHECK(p.incoming(lobby, {peer(2).ipv4, 10000}, 10000, {nullptr, 1}) == Status::invalid_argument);
    CHECK(p.stats().received == 0);
    CHECK(p.incoming(lobby, {peer(2).ipv4, 10000}, 10000, {}) == Status::ok);
    CHECK(p.receive(lobby, 0, out).status == Status::empty_datagram && out.bytes == b);
    CHECK(p.receive(lobby, 0, out, true).status == Status::ok && out.backend_empty && out.bytes.empty());
    std::vector<TransportOperation> ops;
    CHECK(p.send(lobby, test::local_mac, 20001, input(a), ops) == Status::ok && p.stats().pending == 0);
    CHECK(p.receive(game, 3, out).status == Status::ok && out.bytes == a && out.source == test::local_mac);
    CHECK(out.source_port == 10000 && out.destination_port == 20001 && outcomes(p).size() == 1);
    // Native short-buffer copy/drop is an isolated test model, not core receive behavior.
    CHECK(p.incoming(lobby, {peer(2).ipv4, 10000}, 10000, input(a)) == Status::ok);
    CHECK(p.receive(lobby, 8192, out).status == Status::ok);
    out.bytes.resize(1); CHECK(out.bytes == TransportBytes{1});
    CHECK(p.receive(lobby, 8192, out).status == Status::would_block);
    PeerSnapshot s; CHECK(m.registry->snapshot(s) == Status::ok); s.peers[2].peer.ipv4 = s.peers[1].peer.ipv4;
    PeerEntry unchanged; unchanged.peer.mac = peer(99).mac;
    CHECK(resolve_transport_ipv4(s, peer(2).ipv4, unchanged) == Status::endpoint_conflict && unchanged.peer.mac == peer(99).mac);
    p.reset(); io.all_closed(); CHECK(p.incoming(lobby, {peer(2).ipv4, 10000}, 10000, input(a)) == Status::invalid_endpoint);
}
void bounds_lifetimes_allocations() {
    test::Membership m; test::FakeTransport io; PdpTransport p(*m.registry, io);
    auto h = acquire(p, m.generation); TransportBytes max(8192, 0xa5); std::vector<TransportOperation> ops;
    CHECK(p.send(h, peer(2).mac, 10000, input(max), ops) == Status::ok);
    CHECK(p.incoming(h, {peer(2).ipv4, 20001}, 10000, input(max)) == Status::ok);
    max.push_back(0);
    CHECK(p.send(h, peer(2).mac, 10000, input(max), ops) == Status::too_large);
    CHECK(p.incoming(h, {peer(2).ipv4, 10000}, 10000, input(max)) == Status::too_large);
    CHECK(p.advance_time(4999) == Status::ok && p.stats().pending == 1);
    CHECK(p.advance_time(5000) == Status::ok && outcomes(p)[0].status == Status::timeout);
    CHECK(p.advance_time(4999) == Status::invalid_argument && p.stats().pending == 0);
    CHECK(m.registry->leave(m.generation) == Status::ok);
    CHECK(p.synchronize() == Status::missing_membership && p.stats().received == 0 && io.live == 0);
    CHECK(p.release(h) == Status::stale_generation);
    CHECK(m.registry->begin_membership(m.generation) == Status::ok);
    CHECK(m.registry->connect(m.generation, peer(2)) == Status::ok);
    auto fresh = acquire(p, m.generation); CHECK(!same_handle(fresh, h));
    CHECK(p.send(h, peer(2).mac, 10000, {}, ops) == Status::stale_generation);
    p.reset(); p.reset(); io.all_closed();
    // Count and byte budgets are independent, and include all fan-out copies.
    for (bool byte_limit : {false, true}) {
        PdpOptions o; o.endpoint_bytes = byte_limit ? 3 : 32768; o.aggregate_records = byte_limit ? 32 : 1;
        PdpTransport q(*m.registry, io, o); const auto qh = acquire(q, m.generation);
        TransportBytes bytes{1, 2, 3}; CHECK(q.send(qh, peer(2).mac, 10000, input(bytes), ops) == Status::ok);
        CHECK(q.send(qh, peer(2).mac, 10000, input(bytes), ops) == Status::capacity_reached && q.stats().pending == 1);
        q.reset(); io.all_closed();
    }
    test::Membership allocation_members(3);
    for (int n = 0; n < 20; ++n) {
        PdpTransport q(*allocation_members.registry, io); const auto qh = acquire(q, allocation_members.generation); TransportBytes bytes(128, 3);
        std::vector<TransportOperation> before{{{99, 99}, 99}};
        test::fail_allocation_after = n;
        const auto result = q.send(qh, test::broadcast_mac, 10000, input(bytes), before);
        test::fail_allocation_after = -1;
        CHECK(result == Status::ok || result == Status::resource_exhausted);
        if (result != Status::ok) CHECK(q.stats().pending == 0 && before[0].id == 99);
        else CHECK(q.stats().pending == 3 && before.size() == 3);
        q.reset(); io.all_closed();
    }
    PdpOptions tiny; tiny.completions = 1; PdpTransport q(*m.registry, io, tiny); h = acquire(q, m.generation);
    CHECK(q.send(h, peer(2).mac, 10000, {}, ops) == Status::ok);
    CHECK(q.report_send(ops[0], {TransportWriteDisposition::progress, 0, 0}) == Status::ok);
    CHECK(q.send(h, peer(2).mac, 10000, {}, ops) == Status::capacity_reached);
    CHECK(outcomes(q).size() == 1); CHECK(q.send(h, peer(2).mac, 10000, {}, ops) == Status::ok);
    q.reset(); CHECK(outcomes(q).size() == 1); q.reset(); CHECK(outcomes(q).empty()); io.all_closed();
    PdpTransport aggregate(*m.registry, io); h = acquire(aggregate, m.generation);
    const auto second = acquire(aggregate, m.generation, 20001); TransportBytes full(8192, 5);
    for (auto endpoint : {h, second}) for (int i = 0; i < 4; ++i)
        CHECK(aggregate.send(endpoint, peer(2).mac, 10000, input(full), ops) == Status::ok);
    CHECK(aggregate.stats().owned_bytes == 65536 && aggregate.stats().pending == 8);
    CHECK(aggregate.send(h, peer(2).mac, 10000, input(full), ops) == Status::capacity_reached);
    aggregate.reset(); CHECK(outcomes(aggregate).size() == 8); io.all_closed();
    PdpTransport cleanup(*m.registry, io); h = acquire(cleanup, m.generation);
    CHECK(cleanup.send(h, peer(2).mac, 10000, input(full), ops) == Status::ok);
    CHECK(cleanup.cancel(ops[0]) == Status::ok && cleanup.cancel(ops[0]) == Status::stale_operation);
    CHECK(outcomes(cleanup)[0].status == Status::cancelled && io.live == 1);
    CHECK(cleanup.send(h, peer(2).mac, 10000, input(full), ops) == Status::ok);
    CHECK(cleanup.incoming(h, {peer(2).ipv4, 10000}, 10000, input(full)) == Status::ok);
    CHECK(cleanup.release(h) == Status::ok && cleanup.stats().received == 0 && cleanup.stats().pending == 0);
    CHECK(outcomes(cleanup)[0].status == Status::cancelled); io.all_closed();
    h = acquire(cleanup, m.generation);
    CHECK(cleanup.send(h, peer(2).mac, 10000, input(full), ops) == Status::ok);
    CHECK(cleanup.transport_failed(h, -54) == Status::ok);
    std::vector<TransportOutcome> unchanged(1); unchanged[0].error = 99;
    test::fail_allocation_after = 0; const auto failed_drain = cleanup.drain_outcomes(unchanged); test::fail_allocation_after = -1;
    CHECK(failed_drain == Status::resource_exhausted && unchanged[0].error == 99 && cleanup.stats().completions == 1);
    const auto failure = outcomes(cleanup); CHECK(failure.size() == 1 && failure[0].error == -54);
    cleanup.reset(); io.all_closed();
    test::Membership evolving(1); test::FakeTransport snapshot_io; PdpTransport snapshot(*evolving.registry, snapshot_io);
    h = acquire(snapshot, evolving.generation);
    CHECK(snapshot.send(h, test::broadcast_mac, 20001, input(full), ops) == Status::ok && ops.size() == 1);
    CHECK(evolving.registry->connect(evolving.generation, peer(3)) == Status::ok);
    CHECK(snapshot.synchronize() == Status::ok && snapshot.stats().pending == 1);
    PdpPendingSend existing; CHECK(snapshot.pending_send(ops[0], existing) == Status::ok && existing.destination == peer(2).mac);
    CHECK(snapshot.report_send(ops[0], {TransportWriteDisposition::progress, full.size(), 0}) == Status::ok);
    snapshot.reset(); snapshot_io.all_closed();
}
void suite() { ownership_and_failures(); routing_and_fanout(); receive_and_self(); bounds_lifetimes_allocations(); }
}
int main() { return test::run("pdp_transport", suite); }

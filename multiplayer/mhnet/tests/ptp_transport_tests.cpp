#include "mhnet/ptp_transport.hpp"
#include "mhnet/gameplay_framer.hpp"
#include "fake_transport.hpp"
#include "native_slot_model.hpp"
#include "allocation_failure.hpp"
#include <limits>
using namespace mhnet;
using test::input;
using test::peer;
namespace {
std::vector<PtpOutcome> outcomes(PtpTransport& p) { std::vector<PtpOutcome> out; CHECK(p.drain_outcomes(out) == Status::ok); return out; }
PtpConnectionView view(PtpTransport& p, TransportHandle h) { PtpConnectionView v; CHECK(p.view(h, v) == Status::ok); return v; }
TransportHandle open(PtpTransport& p, MembershipGeneration g, std::uint8_t remote = 2, std::uint32_t local_index = 0) {
    TransportHandle h; CHECK(p.open(g, local_index, peer(remote).mac, 1, h) == Status::ok); return h;
}
TransportHandle connected(PtpTransport& p, MembershipGeneration g) {
    auto h = open(p, g); TransportOperation op; CHECK(p.connect(h, op) == Status::pending);
    CHECK(p.complete_connect(op, Status::ok) == Status::ok); CHECK(outcomes(p).size() == 1); return h;
}
TransportHandle listener(PtpTransport& p, MembershipGeneration g, std::uint32_t index = 2) {
    TransportHandle h; CHECK(p.listen(g, index, peer(2).mac, 1, h) == Status::ok); return h;
}
void progression_ownership() {
    test::Membership m; test::FakeTransport io;
    {
        PtpTransport p(*m.registry, io); auto h = open(p, m.generation);
        CHECK(view(p, h).phase == PtpPhase::allocated && io.live == 1);
        CHECK(view(p, h).local.port == 20000 && view(p, h).remote.port == 20001);
        TransportOperation op{}, repeated{};
        CHECK(p.connect(h, op) == Status::pending && io.connect_requests == 1);
        for (int n = 0; n < 20; ++n) {
            CHECK(p.connect(h, repeated) == Status::pending && same_operation(op, repeated));
            CHECK(p.operation_status(op) == Status::pending && io.created == 1 && io.connect_requests == 1);
        }
        CHECK(p.advance_time(4999) == Status::ok && view(p, h).phase == PtpPhase::connecting);
        CHECK(p.complete_connect(op, Status::would_block) == Status::would_block);
        CHECK(p.complete_connect(op, Status::ok) == Status::ok && view(p, h).phase == PtpPhase::connected);
        CHECK(p.complete_connect(op, Status::ok) == Status::stale_operation);
        auto e = outcomes(p); CHECK(e.size() == 1 && e[0].result.status == Status::ok);
        CHECK(p.close(h) == Status::ok && p.close(h) == Status::invalid_endpoint); io.all_closed();
        const auto listen = listener(p, m.generation); CHECK(io.live == 1);
        CHECK(p.accept(listen, op) == Status::pending);
        CHECK(p.accept(listen, repeated) == Status::pending && same_operation(op, repeated));
        CHECK(io.accept_requests == 1 && io.created == 2);
        PtpAccepted accepted{};
        CHECK(p.complete_accept(op, Status::ok, {peer(2).ipv4, 20001}, accepted) == Status::ok);
        CHECK(!same_handle(accepted.handle, listen) && accepted.peer == peer(2).mac && accepted.remote_port == 20001);
        CHECK(view(p, listen).phase == PtpPhase::listening && view(p, accepted.handle).phase == PtpPhase::connected);
        e = outcomes(p); CHECK(e.size() == 1 && e[0].accepted && same_handle(e[0].accepted->handle, accepted.handle));
        CHECK(p.close(listen) == Status::ok && io.live == 1);
        TransportOperation send; TransportBytes bytes{1}; CHECK(p.send(accepted.handle, input(bytes), send) == Status::ok);
        CHECK(p.close(accepted.handle) == Status::ok && outcomes(p).size() == 1); io.all_closed();
        const auto second = listener(p, m.generation); CHECK(p.accept(second, op) == Status::pending);
        CHECK(p.complete_accept(op, Status::ok, {peer(2).ipv4, 20001}, accepted) == Status::ok);
        CHECK(p.close(accepted.handle) == Status::ok && view(p, second).phase == PtpPhase::listening);
        p.reset(); p.reset(); io.all_closed();
    }
    std::uint16_t port = 99;
    for (std::uint32_t i = 0; i < 4; ++i) CHECK(reliable_port(i, port) == Status::ok && port == 20000 + i);
    CHECK(reliable_port(4, port) == Status::invalid_endpoint && port == 20003);
    for (int phase = 0; phase < 3; ++phase) {
        test::FakeTransport bad;
        if (phase == 0) bad.create_result = Status::resource_exhausted;
        if (phase == 1) bad.bind_result = Status::transport_failure;
        if (phase == 2) bad.listen_result = Status::transport_failure;
        PtpTransport p(*m.registry, bad); TransportHandle unchanged{99, 99};
        CHECK(p.listen(m.generation, 0, peer(2).mac, 1, unchanged) != Status::ok);
        CHECK(unchanged.incarnation == 99 && p.stats().handles == 0); bad.all_closed();
    }
}
void failed_operations() {
    test::Membership m; test::FakeTransport io; PtpTransport p(*m.registry, io);
    for (const auto failure : {Status::refused, Status::transport_failure}) {
        auto h = open(p, m.generation); TransportOperation op;
        CHECK(p.connect(h, op) == Status::pending);
        CHECK(p.complete_connect(op, failure, -61) == Status::ok);
        CHECK(view(p, h).phase == PtpPhase::draining_eof && io.live == 0);
        CHECK(p.cancel(op) == Status::stale_operation);
        auto e = outcomes(p); CHECK(e.size() == 1 && e[0].result.status == failure && e[0].result.error == -61);
        CHECK(p.close(h) == Status::ok); io.all_closed();
    }
    auto l = listener(p, m.generation); TransportOperation op;
    PtpAccepted out{{99, 99}, peer(99).mac, 99};
    for (TransportEndpoint endpoint : {TransportEndpoint{peer(99).ipv4, 20001}, {peer(3).ipv4, 20001}, {peer(2).ipv4, 20002}, {peer(1).ipv4, 20001}}) {
        CHECK(p.accept(l, op) == Status::pending); const auto before = io.created;
        CHECK(p.complete_accept(op, Status::ok, endpoint, out) == Status::ok);
        CHECK(io.created == before + 1 && io.live == 1 && out.handle.incarnation == 99 && out.peer == peer(99).mac && out.remote_port == 99);
        CHECK(view(p, l).phase == PtpPhase::listening);
        const auto e = outcomes(p); CHECK(e.size() == 1 && e[0].result.status != Status::ok && !e[0].accepted);
    }
    CHECK(p.accept(l, op) == Status::pending); io.accept_result = Status::resource_exhausted;
    CHECK(p.complete_accept(op, Status::ok, {peer(2).ipv4, 20001}, out) == Status::ok && io.live == 1);
    CHECK(outcomes(p)[0].result.status == Status::resource_exhausted); io.accept_result = Status::ok;
    CHECK(p.accept(l, op) == Status::pending);
    CHECK(p.cancel(op) == Status::ok && view(p, l).phase == PtpPhase::listening && io.live == 1);
    CHECK(p.complete_accept(op, Status::ok, {peer(2).ipv4, 20001}, out) == Status::stale_operation);
    CHECK(outcomes(p)[0].result.status == Status::cancelled);
    CHECK(p.accept(l, op) == Status::pending);
    CHECK(p.advance_time(5000) == Status::ok && view(p, l).phase == PtpPhase::listening);
    CHECK(outcomes(p)[0].result.status == Status::timeout);
    CHECK(p.advance_time(4999) == Status::invalid_argument && outcomes(p).empty());
    CHECK(p.close(l) == Status::ok); auto h = open(p, m.generation);
    CHECK(p.connect(h, op) == Status::pending);
    CHECK(p.advance_time(10000) == Status::ok && io.live == 0 && outcomes(p)[0].result.status == Status::timeout);
    CHECK(p.close(h) == Status::ok); auto newer = open(p, m.generation);
    CHECK(!same_handle(h, newer)); CHECK(p.complete_connect(op, Status::ok) == Status::invalid_endpoint);
    CHECK(view(p, newer).phase == PtpPhase::allocated);
    p.reset(); io.all_closed();
    test::FakeTransport request; request.connect_result = Status::refused; PtpTransport failed(*m.registry, request);
    h = open(failed, m.generation); CHECK(failed.connect(h, op) == Status::pending);
    CHECK(failed.operation_status(op) == Status::refused && request.live == 0);
    CHECK(outcomes(failed).size() == 1); failed.reset(); request.all_closed();
    PtpOptions o; o.resources = 1; PtpTransport limited(*m.registry, io, o); l = listener(limited, m.generation);
    CHECK(limited.accept(l, op) == Status::pending);
    CHECK(limited.complete_accept(op, Status::ok, {peer(2).ipv4, 20001}, out) == Status::ok);
    CHECK(outcomes(limited)[0].result.status == Status::capacity_reached && io.live == 1);
    TransportHandle unchanged{99, 99}; CHECK(limited.open(m.generation, 3, peer(3).mac, 1, unchanged) == Status::capacity_reached);
    CHECK(unchanged.incarnation == 99); limited.reset(); io.all_closed();
    TransportHandle invalid{99, 99};
    CHECK(p.open(m.generation, 4, peer(2).mac, 1, invalid) == Status::invalid_endpoint);
    CHECK(p.open(m.generation, 0, peer(99).mac, 1, invalid) == Status::not_found);
    CHECK(p.open(m.generation, 0, peer(1).mac, 1, invalid) == Status::local_identity && invalid.incarnation == 99);
    h = open(p, m.generation); CHECK(p.connect(h, op) == Status::pending);
    CHECK(p.cancel(op) == Status::ok && p.cancel(op) == Status::stale_operation && io.live == 0);
    CHECK(outcomes(p)[0].result.status == Status::cancelled); CHECK(p.close(h) == Status::ok);
    CHECK(p.listen(m.generation, 0, std::nullopt, 1, l) == Status::ok && p.accept(l, op) == Status::pending);
    const auto count = io.created;
    CHECK(p.complete_accept(op, Status::would_block, {}, out) == Status::would_block && io.created == count);
    CHECK(p.complete_accept(op, Status::ok, {peer(3).ipv4, 20001}, out) == Status::ok && out.peer == peer(3).mac);
    CHECK(outcomes(p)[0].result.peer == peer(3).mac); p.reset(); io.all_closed();
}
void streams_and_partial_io() {
    test::Membership m; test::FakeTransport io; PtpTransport p(*m.registry, io);
    auto h = connected(p, m.generation); TransportBytes first{1, 2, 3, 4, 5, 6}, second{7, 8, 9};
    TransportOperation a, b; CHECK(p.send(h, input(first), a) == Status::ok && p.send(h, input(second), b) == Status::ok);
    first[0] = 99; PtpPendingWrite w; CHECK(p.pending_write(h, w) == Status::ok && w.bytes[0] == 1);
    TransportBytes wire;
    const auto progress = [&](std::size_t count) {
        CHECK(p.pending_write(h, w) == Status::ok);
        wire.insert(wire.end(), w.bytes.begin(), w.bytes.begin() + static_cast<std::ptrdiff_t>(count));
        CHECK(p.report_write(w.token, {TransportWriteDisposition::progress, count, 0}) == Status::ok);
    };
    auto old = w.token;
    CHECK(p.report_write(w.token, {TransportWriteDisposition::progress, 7, 0}) == Status::invalid_argument);
    CHECK(p.report_write(w.token, {TransportWriteDisposition::would_block, 1, 0}) == Status::invalid_argument);
    progress(2);
    CHECK(p.report_write(old, {TransportWriteDisposition::progress, 1, 0}) == Status::stale_operation);
    CHECK(p.pending_write(h, w) == Status::ok && w.token.offset == 2 && w.bytes.size() == 4);
    CHECK(p.report_write(w.token, {TransportWriteDisposition::would_block, 0, 0}) == Status::would_block);
    CHECK(p.report_write(w.token, {TransportWriteDisposition::progress, 0, 0}) == Status::would_block);
    progress(1); progress(3); progress(3);
    CHECK(wire == (TransportBytes{1, 2, 3, 4, 5, 6, 7, 8, 9}));
    CHECK(p.pending_write(h, w) == Status::would_block);
    const auto e = outcomes(p); CHECK(e.size() == 2 && same_operation(e[0].result.operation, a) && same_operation(e[1].result.operation, b));
    CHECK(p.report_write(w.token, {TransportWriteDisposition::progress, 3, 0}) == Status::stale_operation);
    TransportBytes out{99}; CHECK(p.receive(h, 5, out) == Status::would_block && out == TransportBytes{99});
    for (const auto byte : wire) CHECK(p.incoming(h, {&byte, 1}) == Status::ok);
    CHECK(p.receive(h, 4, out) == Status::ok && out == (TransportBytes{1, 2, 3, 4}));
    CHECK(p.incoming(h, input(second)) == Status::ok);
    CHECK(p.eof(h) == Status::ok && io.live == 0 && view(p, h).received_bytes == 8);
    CHECK(p.incoming(h, input(second)) == Status::disconnected);
    CHECK(p.receive(h, 99, out) == Status::ok && out == (TransportBytes{5, 6, 7, 8, 9, 7, 8, 9}));
    CHECK(p.receive(h, 1, out) == Status::disconnected && out.size() == 8);
    CHECK(p.eof(h) == Status::invalid_state && p.close(h) == Status::ok); io.all_closed();
    // Backpressure counts full owned requests, not only their remaining suffixes.
    h = connected(p, m.generation); TransportBytes max(8192, 0xab);
    CHECK(p.send(h, input(max), a) == Status::ok); CHECK(p.pending_write(h, w) == Status::ok);
    CHECK(p.report_write(w.token, {TransportWriteDisposition::progress, 8191, 0}) == Status::ok);
    CHECK(p.send(h, input(second), b) == Status::capacity_reached && view(p, h).outbound_bytes == 1);
    CHECK(p.incoming(h, input(max)) == Status::ok);
    CHECK(p.incoming(h, input(second)) == Status::capacity_reached && view(p, h).received_bytes == 8192);
    CHECK(p.receive(h, 1, out) == Status::ok && out == TransportBytes{0xab});
    CHECK(p.incoming(h, {}) == Status::ok); CHECK(p.receive(h, 0, out) == Status::invalid_length);
    CHECK(p.cancel(a) == Status::ok && io.live == 0 && view(p, h).received_bytes == 0);
    CHECK(outcomes(p).size() == 1); CHECK(p.close(h) == Status::ok);
    h = connected(p, m.generation); CHECK(p.pending_write(h, w) == Status::would_block);
    CHECK(p.send(h, input(second), a) == Status::ok); CHECK(p.pending_write(h, w) == Status::ok);
    CHECK(p.report_write(w.token, {TransportWriteDisposition::failure, 0, -32}) == Status::ok);
    CHECK(outcomes(p)[0].result.error == -32 && io.live == 0);
    p.reset(); io.all_closed();
    h = connected(p, m.generation); CHECK(p.send(h, input(second), a) == Status::ok && p.incoming(h, input(second)) == Status::ok);
    CHECK(p.eof(h) == Status::ok && outcomes(p)[0].result.status == Status::disconnected);
    CHECK(p.receive(h, 99, out) == Status::ok && out == second); p.reset(); io.all_closed();
    h = connected(p, m.generation); CHECK(p.send(h, input(second), a) == Status::ok && p.incoming(h, input(second)) == Status::ok);
    CHECK(p.transport_failed(h, -60) == Status::ok && view(p, h).received_bytes == 0);
    CHECK(outcomes(p)[0].result.error == -60); p.reset(); io.all_closed();
}
void lifecycle_and_allocation() {
    test::Membership m; test::FakeTransport io; PtpTransport p(*m.registry, io);
    auto h = connected(p, m.generation); TransportOperation op; TransportBytes bytes(128, 7);
    CHECK(p.send(h, input(bytes), op) == Status::ok); PtpPendingWrite old; CHECK(p.pending_write(h, old) == Status::ok);
    CHECK(p.report_write(old.token, {TransportWriteDisposition::progress, 5, 0}) == Status::ok);
    CHECK(m.registry->remove(m.generation, peer(2).mac) == Status::ok);
    CHECK(p.synchronize() == Status::ok && io.live == 0 && p.stats().handles == 0);
    CHECK(outcomes(p)[0].result.status == Status::retiring_identity);
    CHECK(m.registry->release_retiring(m.generation, peer(2).mac) == Status::ok);
    CHECK(m.registry->connect(m.generation, peer(2)) == Status::ok);
    h = connected(p, m.generation); CHECK(p.report_write(old.token, {TransportWriteDisposition::progress, 1, 0}) == Status::invalid_endpoint);
    CHECK(p.pending_write(h, old) == Status::would_block);
    CHECK(p.send(h, input(bytes), op) == Status::ok);
    CHECK(p.advance_time(5000) == Status::ok && outcomes(p)[0].result.status == Status::timeout && io.live == 0);
    p.reset(); h = connected(p, m.generation); CHECK(p.incoming(h, input(bytes)) == Status::ok);
    CHECK(m.registry->leave(m.generation) == Status::ok);
    CHECK(p.synchronize() == Status::missing_membership && p.stats().received_bytes == 0 && io.live == 0);
    CHECK(p.incoming(h, input(bytes)) == Status::stale_generation);
    CHECK(m.registry->begin_membership(m.generation) == Status::ok && m.registry->connect(m.generation, peer(2)) == Status::ok);
    h = connected(p, m.generation); CHECK(p.pending_write(h, old) == Status::would_block); p.reset(); io.all_closed();
    for (int n = 0; n < 12; ++n) {
        PtpTransport q(*m.registry, io); auto qh = connected(q, m.generation); TransportOperation sentinel{{99, 99}, 99};
        test::fail_allocation_after = n; const auto status = q.send(qh, input(bytes), sentinel); test::fail_allocation_after = -1;
        CHECK(status == Status::ok || status == Status::resource_exhausted);
        if (status != Status::ok) CHECK(q.stats().writes == 0 && sentinel.id == 99);
        q.reset(); io.all_closed();
    }
    // Failure to copy receive output cannot consume bytes; failure to append cannot publish a prefix.
    h = connected(p, m.generation); CHECK(p.incoming(h, input(bytes)) == Status::ok); TransportBytes out{99};
    for (int n = 0; n < 6; ++n) {
        const auto before = view(p, h).received_bytes;
        test::fail_allocation_after = n; const auto status = p.receive(h, 1, out); test::fail_allocation_after = -1;
        CHECK(status == Status::ok || status == Status::resource_exhausted);
        CHECK(view(p, h).received_bytes == before - (status == Status::ok ? 1U : 0U));
    }
    p.reset(); io.all_closed();
    PtpOptions options; options.completions = 1; PtpTransport limited(*m.registry, io, options);
    h = connected(limited, m.generation); CHECK(limited.send(h, input(bytes), op) == Status::ok);
    TransportOperation unchanged{{99, 99}, 99}; CHECK(limited.send(h, input(bytes), unchanged) == Status::capacity_reached && unchanged.id == 99);
    limited.reset(); CHECK(outcomes(limited).size() == 1); limited.reset(); CHECK(outcomes(limited).empty()); io.all_closed();
    options = {}; options.profile.remote_offset = 1; PtpTransport profile(*m.registry, io, options); TransportHandle output;
    CHECK(profile.open(m.generation, 0, peer(2).mac, 1, output) == Status::unsupported_profile);
    options = {}; options.receive_bytes = 32769; PtpTransport invalid(*m.registry, io, options);
    CHECK(invalid.open(m.generation, 0, peer(2).mac, 1, output) == Status::invalid_argument);
    PtpTransport table(*m.registry, io); std::array<TransportHandle, 5> handles{};
    for (std::size_t i = 0; i < handles.size(); ++i) {
        CHECK(table.open(m.generation, static_cast<std::uint32_t>(i / 2), peer(2).mac,
                         static_cast<std::uint32_t>(i % 2), handles[i]) == Status::ok);
        TransportOperation connect; CHECK(table.connect(handles[i], connect) == Status::pending);
        CHECK(table.complete_connect(connect, Status::ok) == Status::ok);
    }
    CHECK(outcomes(table).size() == 5);
    TransportBytes byte{1};
    for (std::size_t i = 0; i < 4; ++i) for (int n = 0; n < 16; ++n) CHECK(table.send(handles[i], input(byte), op) == Status::ok);
    CHECK(table.stats().writes == 64);
    CHECK(table.send(handles[4], input(byte), op) == Status::capacity_reached && table.stats().writes == 64);
    table.reset(); CHECK(outcomes(table).size() == 64); io.all_closed();
    PtpTransport clock(*m.registry, io); CHECK(clock.advance_time(std::numeric_limits<TransportTime>::max() - 5) == Status::ok);
    h = open(clock, m.generation); CHECK(clock.connect(h, op) == Status::pending);
    CHECK(clock.advance_time(std::numeric_limits<TransportTime>::max()) == Status::ok && clock.operation_status(op) == Status::pending);
    clock.reset(); io.all_closed();
}
void diagnostic_framing() {
    const GameplayStreamKey key{{1, 1}, peer(2).mac};
    std::vector<TransportBytes> fixtures{{6, 0, 1, 0xff, 0, 1}, {10, 0x10, 1, 0xff, 0, 2, 0, 1, 2, 3}};
    for (const auto& inner : {TransportBytes{4, 0, 1, 0xff}, {5, 0, 2, 0xff, 42}, {4, 0, 3, 0xff}, {4, 0, 4, 0xff}}) {
        TransportBytes outer{static_cast<std::uint8_t>(6 + inner.size()), 1, 1, 0xff, 0x12, 0x34};
        outer.insert(outer.end(), inner.begin(), inner.end()); fixtures.push_back(outer);
    }
    TransportBytes max(255, 0); max[0] = 255; fixtures.push_back(max);
    std::vector<TransportBytes> out;
    for (const auto& record : fixtures) {
        for (std::size_t split = 0; split <= record.size(); ++split) {
            GameplayDiagnosticFramer f(key);
            CHECK(f.feed(key, {record.data(), split}, out) == Status::ok);
            CHECK(out.size() == (split == record.size() ? 1U : 0U));
            if (!out.empty()) CHECK(out[0] == record);
            CHECK(f.feed(key, {record.data() + split, record.size() - split}, out) == Status::ok);
            CHECK(out.size() == (split == record.size() ? 0U : 1U));
            if (!out.empty()) CHECK(out[0] == record);
            CHECK(f.finish(key) == Status::ok && f.buffered_bytes() == 0);
        }
        GameplayDiagnosticFramer f(key); std::size_t count = 0;
        for (const auto byte : record) { CHECK(f.feed(key, {&byte, 1}, out) == Status::ok); if (!out.empty()) { CHECK(out[0] == record); ++count; } }
        CHECK(count == 1);
        f.reset(key); CHECK(f.feed(key, {record.data(), record.size() - 1}, out) == Status::ok);
        CHECK(f.finish(key) == Status::truncated && f.feed(key, {}, out) == Status::invalid_state);
    }
    GameplayDiagnosticFramer f(key); TransportBytes combined;
    for (const auto& record : fixtures) combined.insert(combined.end(), record.begin(), record.end());
    CHECK(f.feed(key, input(combined), out) == Status::ok && out == fixtures);
    auto wrong = key; ++wrong.connection.generation; CHECK(f.feed(wrong, {}, out) == Status::stale_operation);
    wrong = key; ++wrong.connection.incarnation; CHECK(f.feed(wrong, {}, out) == Status::stale_operation);
    wrong = key; wrong.source = peer(3).mac; CHECK(f.feed(wrong, {}, out) == Status::stale_operation);
    GameplayDiagnosticFramer isolated(wrong); CHECK(isolated.feed(wrong, {fixtures[0].data(), 3}, out) == Status::ok);
    CHECK(f.buffered_bytes() == 0 && isolated.buffered_bytes() == 3);
    for (unsigned len = 0; len < 6; ++len) {
        f.reset(key); const auto b = static_cast<std::uint8_t>(len); out = {{99}};
        CHECK(f.feed(key, {&b, 1}, out) == Status::malformed_record && out == std::vector<TransportBytes>{{99}});
    }
    for (std::uint8_t len = 6; len < 10; ++len) {
        f.reset(key); TransportBytes invalid(len, 0); invalid[0] = len; invalid[1] = 0x10;
        CHECK(f.feed(key, input(invalid), out) == Status::malformed_record);
    }
    f.reset(key); combined = fixtures[0]; combined.push_back(1); out = {{99}};
    CHECK(f.feed(key, input(combined), out) == Status::malformed_record && out == std::vector<TransportBytes>{{99}});
    f.reset(key); TransportBytes too_big(8193, 0); CHECK(f.feed(key, input(too_big), out) == Status::too_large);
    GameplayDiagnosticFramer one(key, {8192, 1}); combined = fixtures[0]; combined.insert(combined.end(), fixtures[0].begin(), fixtures[0].end());
    CHECK(one.feed(key, input(combined), out) == Status::capacity_reached);
    f.reset(key); CHECK(f.feed(key, {max.data(), 254}, out) == Status::ok && f.buffered_bytes() == 254);
    CHECK(f.feed(key, {max.data() + 254, 1}, out) == Status::ok && out[0] == max);
    f.reset(key); CHECK(f.feed(key, {}, out) == Status::ok && out.empty());
    test::fail_allocation_after = 0; const auto status = f.feed(key, input(fixtures[0]), out); test::fail_allocation_after = -1;
    CHECK(status == Status::resource_exhausted && out.empty() && f.finish(key) == Status::invalid_state);
}
void native_slots() {
    test::Membership m; test::FakeTransport io; PtpTransport core(*m.registry, io); test::NativeSlotModel slots(core);
    std::array<test::NativeSlotToken, 4> tokens{};
    for (std::uint32_t i = 0; i < 4; ++i) CHECK(slots.listen(m.generation, i, peer(2).mac, 1, tokens[i]) == Status::ok && tokens[i].slot == i);
    test::NativeSlotToken unchanged{99, 99, 99};
    CHECK(slots.listen(m.generation, 0, peer(2).mac, 1, unchanged) == Status::capacity_reached && unchanged.slot == 99 && io.live == 4);
    const auto old = *slots.backend(tokens[0]); TransportOperation op; CHECK(slots.accept(tokens[0], op) == Status::pending);
    test::NativeAcceptOutput output{99, {}, 99};
    auto wrong_generation = tokens[0]; ++wrong_generation.generation;
    CHECK(slots.complete(wrong_generation, op, Status::ok, {peer(2).ipv4, 20001}, output) == Status::stale_operation && output.slot == 99);
    CHECK(slots.complete(tokens[0], op, Status::refused, {}, output) == Status::refused);
    CHECK(same_handle(*slots.backend(tokens[0]), old) && output.slot == 99 && output.port == 99 && io.live == 4);
    CHECK(slots.accept(tokens[0], op) == Status::pending);
    CHECK(slots.complete(tokens[0], op, Status::ok, {peer(2).ipv4, 20001}, output) == Status::ok);
    CHECK(output.slot == 0 && output.port == 20001 && output.peer[0] == '0' && output.peer[12] == 0);
    PtpConnectionView old_view;
    CHECK(!same_handle(*slots.backend(tokens[0]), old) && io.live == 4 && core.view(old, old_view) != Status::ok);
    CHECK(slots.close(tokens[0]) == Status::ok); const auto obsolete = tokens[0];
    CHECK(slots.listen(m.generation, 0, peer(2).mac, 1, tokens[0]) == Status::ok);
    CHECK(tokens[0].incarnation != obsolete.incarnation && tokens[0].slot == obsolete.slot);
    CHECK(slots.complete(obsolete, op, Status::ok, {peer(2).ipv4, 20001}, output) == Status::stale_operation);
    slots.reset(); slots.reset(); CHECK(core.stats().handles == 0); io.all_closed();
}
void suite() { progression_ownership(); failed_operations(); streams_and_partial_io(); lifecycle_and_allocation(); diagnostic_framing(); native_slots(); }
}
int main() { return test::run("ptp_transport", suite); }

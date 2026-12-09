#include "relay_checks.hpp"
#include "simpostoffice.hpp"
#include "mhnet/relay_codec.hpp"

#include <cstdio>
#include <memory>
#include <vector>

// Every fixture below is typed by hand from the I0 contract tables: packed little-endian fields,
// MACs followed by two zero pad bytes, ports as relay ports (PSP port + 10000). Nothing here calls
// the model's byte helpers, the PSP relay model, or the I2 codec (except the agreement group).
namespace og {
namespace {
using Bytes = std::vector<std::uint8_t>;
Bytes operator+(Bytes a, const Bytes& b) { a.insert(a.end(), b.begin(), b.end()); return a; }

const Ip kRelay{192, 0, 2, 1};
const Ip kHostA{10, 1, 0, 2}, kHostB{10, 1, 0, 3}, kPublicAB{203, 0, 113, 10};   // Two hunters behind one NAT.
const Ip kHostC{10, 2, 0, 2}, kPublicC{198, 51, 100, 20};
const Ip kHostE{10, 3, 0, 2}, kPublicE{198, 51, 100, 30};                       // Not a PRO member.
const Mac kMacA{0x02, 0x11, 0x22, 0x33, 0x44, 0x0A}, kMacB{0x02, 0x11, 0x22, 0x33, 0x44, 0x0B}, kMacC{0x02, 0x11, 0x22, 0x33, 0x44, 0x0C};

// --- hand-written wire fixtures (I0 §14.2, §14.3) ---
const Bytes kZero8{0, 0, 0, 0, 0, 0, 0, 0};
const Bytes kMacAWire{0x02, 0x11, 0x22, 0x33, 0x44, 0x0A, 0x00, 0x00};
const Bytes kMacBWire{0x02, 0x11, 0x22, 0x33, 0x44, 0x0B, 0x00, 0x00};
const Bytes kMacCWire{0x02, 0x11, 0x22, 0x33, 0x44, 0x0C, 0x00, 0x00};
const Bytes kPort30001{0x31, 0x75}, kPort30000{0x30, 0x75}, kPort30005{0x35, 0x75};
const Bytes kInitPdpA = Bytes{0x00, 0x00, 0x00, 0x00} + kMacAWire + kPort30001 + kZero8 + Bytes{0x00, 0x00};
const Bytes kInitPdpB = Bytes{0x00, 0x00, 0x00, 0x00} + kMacBWire + kPort30001 + kZero8 + Bytes{0x00, 0x00};
const Bytes kInitPdpC = Bytes{0x00, 0x00, 0x00, 0x00} + kMacCWire + kPort30001 + kZero8 + Bytes{0x00, 0x00};
const Bytes kFrameAtoB = kMacBWire + kPort30001 + Bytes{0x03, 0x00, 0x00, 0x00, 0x41, 0x42, 0x43};
const Bytes kFrameFromA = kMacAWire + kPort30001 + Bytes{0x03, 0x00, 0x00, 0x00, 0x41, 0x42, 0x43};   // As B must receive it.
const Bytes kEmptyAtoB = kMacBWire + kPort30001 + Bytes{0x00, 0x00, 0x00, 0x00};
const Bytes kEmptyFromA = kMacAWire + kPort30001 + Bytes{0x00, 0x00, 0x00, 0x00};
const Bytes kInitListenC = Bytes{0x01, 0x00, 0x00, 0x00} + kMacCWire + kPort30000 + kZero8 + Bytes{0x00, 0x00};
const Bytes kInitConnectA = Bytes{0x02, 0x00, 0x00, 0x00} + kMacAWire + kPort30001 + kMacCWire + kPort30000;
const Bytes kInitAcceptC = Bytes{0x03, 0x00, 0x00, 0x00} + kMacCWire + kPort30000 + kMacAWire + kPort30001;
const Bytes kNoticeA = kMacAWire + kPort30001;      // Notice to the listener, and the acceptor's record.
const Bytes kAckFromC = kMacCWire + kPort30000;     // The connector's success record.
const Bytes kBlockHello{0x05, 0x00, 0x00, 0x00, 0x68, 0x65, 0x6C, 0x6C, 0x6F};
const Bytes kBlockOk{0x02, 0x00, 0x00, 0x00, 0x6F, 0x6B};

struct Bench {
    SimNet net; ProServer pro; std::uint64_t now{10'000'000}; bool verbose{};
    std::unique_ptr<SimPostoffice> po;
    explicit Bench(SimPostoffice::Config c = {}, bool v = false) : verbose(v) {
        net.set_nat(kHostA, kPublicAB); net.set_nat(kHostB, kPublicAB); net.set_nat(kHostC, kPublicC); net.set_nat(kHostE, kPublicE);
        // relay_only PRO: CONNECT records carry synthetic ids (225 and 256+ included), logins keep the real source.
        pro.join({"A", kMacA, {1, 0, 0, 0}, kPublicAB}); pro.join({"B", kMacB, {225, 0, 0, 0}, kPublicAB}); pro.join({"C", kMacC, {0, 1, 0, 0}, kPublicC});
        po = std::make_unique<SimPostoffice>(net, pro, Addr{kRelay, 27313}, c, [this](const std::string& s) { if (verbose) std::printf("     [%.3f] %s\n", now / 1e6, s.c_str()); });
    }
    void tick(int n = 1) { for (int i = 0; i < n; ++i) { now += 16'667; po->pump(now); } }
};
struct Raw {
    SimNet* net{}; int s{-1}; Bytes got; bool eof{}; int connect{};
    Raw(SimNet& n, const Ip& host) : net(&n) { s = n.tcp_open(host); connect = n.tcp_connect(s, {kRelay, 27313}); }
    void send(const Bytes& b) { net->tcp_send(s, b.data(), b.size()); }
    const Bytes& pull() {
        for (;;) {
            std::uint8_t buf[2048]; const long k = net->tcp_recv(s, buf, sizeof buf);
            if (k > 0) { got.insert(got.end(), buf, buf + k); continue; }
            if (k == 0 || k == SimNet::kReset) eof = true;
            return got;
        }
    }
    Bytes take() { pull(); Bytes b; b.swap(got); return b; }
};

void nat_and_identity(Bench& b, const std::function<void(bool, const std::string&)>& expect) {
    Raw a(b.net, kHostA), bb(b.net, kHostB);
    b.tick();
    expect(a.connect == 0 && bb.connect == 0, "relay: both hunters behind one NAT reach the relay outbound");
    const auto pa = b.net.tcp_peer(a.s);
    expect(pa && pa->ip == kRelay && pa->port == 27313, "relay: clients see the relay's public address");
    a.send(kInitPdpA); bb.send(kInitPdpB); b.tick();
    const auto* sa = b.po->find(SimPostoffice::Kind::pdp, kMacA, 30001); const auto* sb = b.po->find(SimPostoffice::Kind::pdp, kMacB, 30001);
    expect(sa && sb && sa->remote.ip == kPublicAB && sb->remote.ip == kPublicAB && sa->remote.port != sb->remote.port,
           "relay: two MACs share one public IPv4 with distinct NAT ports and distinct relay sessions");
    // No inbound path to a NATed client: C cannot connect to A's private or public address, or send it UDP.
    const int t = b.net.tcp_open(kHostC);
    const auto blocked = b.net.counters.nat_blocked;
    expect(b.net.tcp_connect(t, {kHostA, 20000}) == SimNet::kRefused && b.net.counters.nat_blocked == blocked + 1, "NAT: inbound TCP to a NATed client's private address is refused");
    expect(b.net.tcp_connect(t, {kPublicAB, 20000}) == SimNet::kRefused, "NAT: inbound TCP to the NAT's public address is refused (no forwarding)");
    const int ua = b.net.udp_open(kHostA); b.net.udp_bind(ua, 30001);
    const int uc = b.net.udp_open(kHostC); b.net.udp_bind(uc, 30001);
    const std::uint8_t x = 1; b.net.udp_send(uc, {kHostA, 30001}, &x, 1);
    expect(!b.net.udp_recv(ua), "NAT: inbound UDP to a NATed client is dropped");
    b.net.tcp_close(t); b.net.udp_close(ua); b.net.udp_close(uc);
    b.net.tcp_close(a.s); b.net.tcp_close(bb.s); b.tick();
}

void pdp(Bench& b, const std::function<void(bool, const std::string&)>& expect) {
    Raw a(b.net, kHostA), bb(b.net, kHostB);
    a.send(kInitPdpA); bb.send(kInitPdpB); b.tick();
    expect(a.take().empty() && !a.eof, "PDP: no reply to a PDP init (§14.2)");
    a.send(kFrameAtoB); b.tick();
    expect(bb.take() == kFrameFromA, "PDP: frame delivered with the header naming the source MAC and port (hand fixture)");
    a.send(kEmptyAtoB); b.tick();
    expect(bb.take() == kEmptyFromA, "PDP: a zero-size datagram is delivered");
    const Bytes bcast = Bytes{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00} + kPort30001 + Bytes{0x01, 0x00, 0x00, 0x00, 0x7A};
    const Bytes nobody = kMacCWire + kPort30001 + Bytes{0x01, 0x00, 0x00, 0x00, 0x7A};
    const auto dropped = b.po->stats.pdp_dropped;
    a.send(bcast); a.send(nobody); b.tick();
    expect(bb.take().empty() && b.po->stats.pdp_dropped == dropped + 2, "PDP: broadcast MAC and unknown destination are dropped (no fan-out)");
    // Client-side fragmentation: the frame arrives one byte per server tick.
    for (auto byte : kFrameAtoB) { a.send({byte}); b.tick(); }
    expect(bb.take() == kFrameFromA, "PDP: a frame written one byte at a time is delivered once, whole");
    // Server-side fragmentation: 5 bytes per tick; B sees partial frames that reassemble exactly.
    b.po->config().chunk = 5; a.send(kFrameAtoB + kFrameAtoB);
    Bytes seen; int pieces = 0;
    for (int i = 0; i < 12; ++i) { b.tick(); auto part = bb.take(); if (!part.empty()) { ++pieces; seen = seen + part; } }
    b.po->config().chunk = 0;
    expect(pieces >= 6 && seen == kFrameFromA + kFrameFromA, "PDP: output fragmented into 5-byte pieces reassembles to two exact frames");
    // Oversize: a header announcing 20,481 bytes (twice the maximum + 1) removes the sender.
    a.send(kMacBWire + kPort30001 + Bytes{0x01, 0x50, 0x00, 0x00}); b.tick(2); a.pull();
    expect(a.eof && b.po->stats.pdp_oversize == 1, "PDP: a frame above 20,480 bytes closes the sender's session");
    b.net.tcp_close(bb.s); b.tick();
}

void ptp(Bench& b, const std::function<void(bool, const std::string&)>& expect) {
    Raw l(b.net, kHostC); l.send(kInitListenC); b.tick();
    expect(l.take().empty(), "PTP: no reply to a listen init");
    Raw c(b.net, kHostA); c.send(kInitConnectA); b.tick();
    expect(l.take() == kNoticeA, "PTP: listener receives the 10-byte notice naming the connector (hand fixture)");
    expect(c.take().empty() && !c.eof, "PTP: connector gets nothing before the accept");
    Raw acc(b.net, kHostC); acc.send(kInitAcceptC); b.tick();
    expect(c.take() == kAckFromC, "PTP: connector's success record names the acceptor");
    expect(acc.take() == kNoticeA, "PTP: acceptor's record names the connector");
    c.send(kBlockHello); b.tick();
    expect(acc.take() == kBlockHello, "PTP: block re-framed unchanged (u32 size prefix)");
    acc.send(kBlockOk + kBlockOk); b.tick();
    expect(c.take() == kBlockOk + kBlockOk, "PTP: consecutive blocks delivered in order");
    c.send(Bytes{0x00, 0x00, 0x00, 0x00}); b.tick();
    expect(acc.take() == Bytes{0x00, 0x00, 0x00, 0x00}, "PTP: zero-size block forwarded when the server forwards them (unverified option, on)");
    b.po->config().forward_zero_ptp = false; c.send(Bytes{0x00, 0x00, 0x00, 0x00}); b.tick(); b.po->config().forward_zero_ptp = true;
    expect(acc.take().empty() && !acc.eof, "PTP: zero-size block dropped when the server drops them (unverified option, off)");
    // Close with data in flight: the block arrives, then the other half closes in the same tick.
    c.send(kBlockHello); b.net.tcp_close(c.s); b.tick();
    const auto last = acc.take();
    expect(last == kBlockHello && acc.eof, "PTP: data sent before a close is delivered, then the other half closes");
    b.net.tcp_close(acc.s);
    // A block above 51,200 bytes closes the pair.
    Raw c2(b.net, kHostA); c2.send(kInitConnectA); b.tick(); l.take();
    Raw a2(b.net, kHostC); a2.send(kInitAcceptC); b.tick(); c2.take(); a2.take();
    c2.send(Bytes{0x01, 0xC8, 0x00, 0x00}); b.tick(2); c2.pull(); a2.pull();
    expect(c2.eof && a2.eof && b.po->stats.ptp_oversize == 1, "PTP: a block above 51,200 bytes closes both halves");
    b.net.tcp_close(l.s); b.tick();
}

void timing(Bench& b, const std::function<void(bool, const std::string&)>& expect) {
    // No listener: the connect is not refused at once; the server closes it at the init timeout.
    const auto t0 = b.now;
    Raw c(b.net, kHostA); c.send(Bytes{0x02, 0x00, 0x00, 0x00} + kMacAWire + kPort30001 + kMacCWire + kPort30005);
    while (!c.eof && b.now - t0 < 7'000'000) { b.tick(); c.pull(); }
    const auto took = b.now - t0;
    expect(c.eof && c.got.empty() && took >= 5'000'000 && took < 5'050'000, "PTP: connect without a listener is closed by the server at 5 s, without a record (" + std::to_string(took / 1000) + " ms)");
    // Listener present but nobody accepts: closed at the connect time limit after the notice.
    Raw l(b.net, kHostC); l.send(kInitListenC); b.tick();
    Raw c2(b.net, kHostA); c2.send(kInitConnectA); b.tick();
    const auto t1 = b.now; expect(l.take() == kNoticeA, "PTP: notice delivered for the unaccepted connect");
    bool open_at_4900 = false;
    while (!c2.eof && b.now - t1 < 7'000'000) { b.tick(); c2.pull(); if (b.now - t1 <= 4'900'000 && !c2.eof) open_at_4900 = true; }
    const auto window = b.now - t1;
    expect(open_at_4900 && c2.eof && window >= 4'980'000 && window < 5'050'000, "PTP: an unaccepted connect closes at the 5 s acceptance window (" + std::to_string(window / 1000) + " ms)");
    // An accept that matches nothing closes at once.
    Raw a(b.net, kHostC); a.send(kInitAcceptC); b.tick(2); a.pull();
    expect(a.eof && a.got.empty(), "PTP: accept without a pending connect is closed at once");
    // Server output latency: the notice and both records are delayed, not lost.
    b.po->config().latency_us = 300'000;
    Raw c3(b.net, kHostA); c3.send(kInitConnectA);
    const auto t2 = b.now; while (l.pull().empty() && b.now - t2 < 1'000'000) b.tick();
    const auto notice_delay = b.now - t2;
    Raw a3(b.net, kHostC); a3.send(kInitAcceptC);
    const auto t3 = b.now; while (c3.pull().empty() && b.now - t3 < 1'000'000) b.tick();
    const auto ack_delay = b.now - t3;
    b.po->config().latency_us = 0;
    expect(l.take() == kNoticeA && c3.take() == kAckFromC && notice_delay >= 300'000 && notice_delay < 350'000 && ack_delay >= 300'000 && ack_delay < 350'000,
           "relay: 300 ms server latency delays the notice and the success record by one latency each");
    // Partial or invalid inits.
    Raw p(b.net, kHostA); p.send(Bytes(10, 0x00));
    const auto t4 = b.now; while (!p.eof && b.now - t4 < 7'000'000) { b.tick(); p.pull(); }
    expect(p.eof && b.now - t4 >= 5'000'000 && b.now - t4 < 5'050'000, "init: a partial init is closed at the 5 s init timeout");
    Raw u(b.net, kHostA); u.send(Bytes{0x07, 0x00, 0x00, 0x00} + kMacAWire + kPort30001 + kZero8 + Bytes{0, 0}); b.tick(2); u.pull();
    Raw e(b.net, kHostA); e.send(Bytes{0x04, 0x00, 0x00, 0x00} + kMacAWire + kPort30001 + kZero8 + Bytes{0, 0}); b.tick(2); e.pull();
    expect(u.eof && e.eof, "init: unknown type 7 and the ENet-only type 4 are closed on TCP");
    for (int fd : {l.s, c3.s, a3.s}) b.net.tcp_close(fd);
    b.tick();
}

void strict_and_membership(Bench& b, const std::function<void(bool, const std::string&)>& expect) {
    Raw l(b.net, kHostC); l.send(kInitListenC); b.tick();
    // Impostor: declares A's MAC from another public address. Held, never routed, closed at 5 s.
    Raw imp(b.net, kHostE); imp.send(kInitConnectA);
    const auto t0 = b.now; while (!imp.eof && b.now - t0 < 7'000'000) { b.tick(); imp.pull(); }
    expect(imp.eof && l.take().empty() && b.po->stats.held_strict >= 1, "strict: a MAC declared from a different source address is held and closed, never notified");
    // A MAC that is not logged in is held too.
    Raw stranger(b.net, kHostE); stranger.send(Bytes{0x00, 0x00, 0x00, 0x00, 0x02, 0x11, 0x22, 0x33, 0x44, 0x0E, 0x00, 0x00} + kPort30001 + kZero8 + Bytes{0, 0}); b.tick(3);
    expect(!b.po->find(SimPostoffice::Kind::pdp, Mac{0x02, 0x11, 0x22, 0x33, 0x44, 0x0E}, 30001), "strict: a MAC outside the PRO group gets no session");
    b.net.tcp_close(stranger.s);
    // PRO leave removes relay sessions (relay follows PRO). Relay removal never changes PRO.
    Raw a(b.net, kHostA), bb(b.net, kHostB); a.send(kInitPdpA); bb.send(kInitPdpB); b.tick();
    const auto members = b.pro.members.size(); const auto generation = b.pro.generation;
    b.po->kill_mac(kMacA); b.tick(); a.pull();
    expect(a.eof && b.pro.members.size() == members && b.pro.generation == generation, "membership: relay removal of A leaves PRO membership unchanged");
    b.pro.leave(kMacB, b.now); b.tick(8); bb.pull();
    expect(bb.eof && b.po->stats.strict_removed >= 1, "strict: B's relay sessions end within the 100 ms snapshot after its PRO leave");
    b.pro.join({"B", kMacB, {225, 0, 0, 0}, kPublicAB});
    b.net.tcp_close(l.s); b.tick();
}

void limits_and_failures(Bench& b, const std::function<void(bool, const std::string&)>& expect) {
    // Duplicate key: a second PDP session for A:30001 replaces the first.
    Raw first(b.net, kHostA); first.send(kInitPdpA); b.tick();
    Raw second(b.net, kHostA); second.send(kInitPdpA); b.tick(); first.pull();
    Raw bb(b.net, kHostB); bb.send(kInitPdpB); b.tick();
    bb.send(kMacAWire + kPort30001 + Bytes{0x01, 0x00, 0x00, 0x00, 0x51}); b.tick();
    expect(first.eof && second.take() == kMacBWire + kPort30001 + Bytes{0x01, 0x00, 0x00, 0x00, 0x51}, "limits: a duplicate key replaces the old session silently; frames go to the new one");
    // Per-MAC limit (20): the 21st session of A is closed. A already holds one (second).
    std::vector<std::unique_ptr<Raw>> many;
    for (int i = 0; i < 20; ++i) {
        many.push_back(std::make_unique<Raw>(b.net, kHostA));
        const std::uint16_t port = static_cast<std::uint16_t>(40000 + i);
        many.back()->send(Bytes{0x01, 0x00, 0x00, 0x00} + kMacAWire + Bytes{static_cast<std::uint8_t>(port), static_cast<std::uint8_t>(port >> 8)} + kZero8 + Bytes{0, 0});
    }
    b.tick(2); for (auto& r : many) r->pull();
    expect(!many[18]->eof && many[19]->eof && b.po->sessions_of(kMacA) == 20, "limits: the 21st session for one MAC is closed (20 per MAC)");
    for (auto& r : many) b.net.tcp_close(r->s);
    b.tick();
    // A receiver that stops reading: its queue passes 512,000 bytes and it is disconnected.
    b.net.set_receive_limit(bb.s, 4096);
    const Bytes big = kMacBWire + kPort30001 + Bytes{0x00, 0x28, 0x00, 0x00} + Bytes(10240, 0x5A);
    for (int i = 0; i < 52 && !bb.eof; ++i) { second.send(big); b.tick(); }
    bb.pull();
    expect(b.po->stats.overflow_disconnects == 1 && bb.eof, "limits: a stalled receiver is disconnected when its queue exceeds 512,000 bytes");
    expect(b.po->find(SimPostoffice::Kind::pdp, kMacA, 30001) != nullptr, "limits: the sender keeps its session after the receiver's overflow");
    // Genuine path failure: A's network goes away; the server sees a reset and drops A's sessions.
    b.net.sever_host(kHostA); b.tick(2); second.pull();
    expect(second.eof && !b.po->find(SimPostoffice::Kind::pdp, kMacA, 30001), "failure: a severed client path resets its relay sessions");
    // Relay server loss and restart.
    Raw c(b.net, kHostC); c.send(kInitPdpC); b.tick();
    b.po->crash(); c.pull();
    Raw down(b.net, kHostA);
    expect(c.eof && down.connect == SimNet::kRefused, "failure: a crashed relay closes every session and refuses new connections");
    b.po->restart(); Raw up(b.net, kHostA); up.send(kInitPdpA); b.tick();
    expect(up.connect == 0 && b.po->find(SimPostoffice::Kind::pdp, kMacA, 30001), "failure: a restarted relay accepts new sessions");
    b.net.tcp_close(up.s); b.tick();
}

// Agreement, not evidence: MHNet's I2 decoders parse the model's actual output identically.
void codec_agreement(Bench& b, const std::function<void(bool, const std::string&)>& expect) {
    Raw a(b.net, kHostA), bb(b.net, kHostB); a.send(kInitPdpA); bb.send(kInitPdpB); b.tick();
    a.send(kFrameAtoB + kEmptyAtoB); b.tick();
    const auto bytes = bb.take();
    mhnet::relay::PdpDecoder d; std::size_t at = 0, used = 0; int frames = 0; bool ok = true;
    while (at < bytes.size()) {
        const auto s = d.feed(bytes.data() + at, bytes.size() - at, used); at += used;
        if (s == mhnet::relay::CodecStatus::ok) {
            ++frames; ok = ok && d.frame().from.mac == kMacA && d.frame().from.port == 30001;
            if (frames == 1) ok = ok && d.frame().payload == Bytes{0x41, 0x42, 0x43};
            if (frames == 2) ok = ok && d.frame().payload.empty();
        } else if (s != mhnet::relay::CodecStatus::need_more) { ok = false; break; }
    }
    expect(ok && frames == 2, "agreement: I2 PdpDecoder reads the model's PDP output (two frames, source A:30001)");
    Raw l(b.net, kHostC); l.send(kInitListenC); b.tick();
    mhnet::relay::InitBytes init{};
    (void)mhnet::relay::encode_init({mhnet::relay::InitType::ptp_connect, kMacB, 30001, kMacC, 30000}, init);
    Raw c(b.net, kHostB); c.send(Bytes(init.begin(), init.end())); b.tick();
    mhnet::relay::Endpoint e{}; const auto n = l.take();
    expect(n.size() == 10 && mhnet::relay::decode_notice(n.data(), n.size(), e) == mhnet::relay::CodecStatus::ok && e.mac == kMacB && e.port == 30001,
           "agreement: an I2-encoded connect init is accepted and its notice decodes with I2");
    for (int fd : {a.s, bb.s, l.s, c.s}) b.net.tcp_close(fd);
    b.tick();
}
} // namespace

void relay_protocol_checks(const std::function<void(bool, const std::string&)>& expect, bool verbose) {
    { Bench b({}, verbose); nat_and_identity(b, expect); }
    { Bench b({}, verbose); pdp(b, expect); }
    { Bench b({}, verbose); ptp(b, expect); }
    { Bench b({}, verbose); timing(b, expect); }
    { Bench b({}, verbose); strict_and_membership(b, expect); }
    { Bench b({}, verbose); limits_and_failures(b, expect); }
    { Bench b({}, verbose); codec_agreement(b, expect); }
    // Non-strict server: any MAC from any address is routed (§14.4).
    {
        SimPostoffice::Config c; c.strict = false; Bench b(c, verbose);
        Raw l(b.net, kHostC); l.send(kInitListenC); b.tick();
        Raw imp(b.net, kHostE); imp.send(kInitConnectA); b.tick();
        expect(l.take() == kNoticeA, "non-strict: a connect from an unrelated address is notified");
    }
}

} // namespace og

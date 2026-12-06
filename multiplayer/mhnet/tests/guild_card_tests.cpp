// Stage 4D.3E.2C Guild Card converter, relay and codec tests (ORIGINAL_MULTIPLAYER_LOGIC section 30).
// Native cards are SYNTHETIC fixtures (no physically captured native card exists). PSP reference
// cards are the own cards of local PPSSPP save states, read from the gitignored
// multiplayer/local/guildcard_r1/ when present (MHNET_GUILDCARD_FIXTURES overrides the folder);
// they are never embedded here. The original game logic is modelled only as far as section 30
// confirms it: senders advance on any acknowledgment below index 5 and record the index-5 result.
#include "mhnet/guild_card.hpp"
#include "mhnet/identity.hpp"
#include "mhnet/native_lobby.hpp"
#include "test_support.hpp"

#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <string>

using namespace mhnet;
namespace {
using Bytes = LobbyBytes;
constexpr auto P2N = LobbyDirection::psp_to_native;
constexpr auto N2P = LobbyDirection::native_to_psp;

PeerConfig peer(std::uint8_t id) { return {{2, 0x4d, 0x48, 0, 0, id}, {10, 0, 0, id}, "peer" + std::to_string(id)}; }
void put16(Bytes& b, std::size_t at, std::size_t v) { b.at(at) = static_cast<std::uint8_t>(v >> 8U); b.at(at + 1) = static_cast<std::uint8_t>(v); }
void put32le(std::uint8_t* p, std::uint32_t v) { for (int i = 0; i < 4; ++i) p[i] = static_cast<std::uint8_t>(v >> (8 * i)); }
std::uint32_t le32(const std::uint8_t* p) { return static_cast<std::uint32_t>(p[0] | (p[1] << 8U) | (p[2] << 16U)) | (static_cast<std::uint32_t>(p[3]) << 24U); }
void append(Bytes& to, const Bytes& from) { to.insert(to.end(), from.begin(), from.end()); }

// ---------------------------------------------------------------- synthetic cards
Bytes synthetic_native(std::uint32_t seed) {
    Bytes c(kNativeCardBytes);
    for (std::size_t i = 0; i < c.size(); ++i) c[i] = static_cast<std::uint8_t>((i * 31U + seed * 17U + (i >> 8U)) | 1U);
    for (std::size_t n = 0; n < c.size(); ++n) if (guild_card_psp_offset(n) < 0) c[n] = 0;   // Padding.
    for (std::size_t i = 0; i < 31; ++i) {
        auto* r = c.data() + 0x14C + i * 8;
        const std::uint32_t count = i == 0 ? 0x3FFF : (i * 523U + seed) % 9999U;              // Full 14-bit range.
        put32le(r, static_cast<std::uint32_t>((i + seed) & 0x1F) | (count << 7U));
    }
    return c;
}
Bytes synthetic_psp(std::uint32_t seed) {
    Bytes n = synthetic_native(seed), p(kPspCardBytes);
    CHECK(native_card_to_psp(n.data(), p.data()));
    return p;
}
Bytes fixture(const char* name) {
    const char* dir = std::getenv("MHNET_GUILDCARD_FIXTURES");
    for (const std::string& base : {std::string(dir ? dir : ""), std::string("../../guildcard_r1"), std::string("../../local/guildcard_r1"),
                                   std::string("../local/guildcard_r1"), std::string("multiplayer/local/guildcard_r1")}) {
        if (base.empty()) continue;
        std::ifstream f(base + "/" + name, std::ios::binary);
        if (!f) continue;
        Bytes b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (b.size() == kPspCardBytes) return b;
    }
    return {};
}

void conversion() {
    // Byte map: every native data byte has a distinct PSP byte; padding is 2 + 13 x 2 bytes.
    std::map<long, std::size_t> seen; std::size_t pads = 0;
    for (std::size_t n = 0; n < kNativeCardBytes; ++n) {
        const auto p = guild_card_psp_offset(n);
        if (p < 0) { ++pads; continue; }
        CHECK(p < static_cast<long>(kPspCardBytes) && seen.emplace(p, n).second);
    }
    CHECK(pads == 2 + 13 * 2 && seen.size() == kNativeCardBytes - pads);
    // 108 = (6 - 2) awards alignment + 13 x (0x40 - 0x38) snapshot stride (both padding only).
    CHECK(kPspCardBytes - kNativeCardBytes == 4 + 13 * 8);
    const struct { std::size_t n; long p; } fields[] = {
        {0x000, 0x000}, {0x011, 0x011}, {0x034, 0x034}, {0x098, 0x098}, {0x0A0, 0x0A0}, {0x0C4, 0x0C4}, {0x141, 0x141},
        {0x144, 0x148}, {0x244, 0x248}, {0x24C, 0x250}, {0x494, 0x498}, {0x624, 0x628}, {0x63C, 0x640}, {0xB8B, 0xB8F},
        {0xB8C, 0xB90}, {0xB8C + 0x0B, 0xB90 + 0x0B}, {0xB8C + 0x0C, 0xB90 + 0x10}, {0xB8C + 0x14, 0xB90 + 0x18},
        {0xB8C + 0x26, 0xB90 + 0x2A}, {0xB8C + 12 * 0x38 + 0x35, 0xB90 + 12 * 0x40 + 0x39}, {0xE64, 0xED0}, {0xEF0, 0xF5C},
        {0xF7C, 0xFE8}, {0x1008, 0x1074}, {0x100A, 0x1076}, {0x100B, 0x1077}};
    for (const auto& f : fields) CHECK(guild_card_psp_offset(f.n) == f.p);
    CHECK(guild_card_psp_offset(0x142) < 0 && guild_card_psp_offset(0xB8C + 0x36) < 0 && guild_card_psp_offset(kNativeCardBytes) < 0);

    for (std::uint32_t seed : {1U, 7U, 200U}) {
        const auto n = synthetic_native(seed);
        Bytes p(kPspCardBytes), back(kNativeCardBytes), p2(kPspCardBytes);
        CHECK(native_card_to_psp(n.data(), p.data()) && psp_card_to_native(p.data(), back.data()));
        CHECK(back == n);                                                        // Native round trip exact.
        CHECK(native_card_to_psp(back.data(), p2.data()) && p2 == p);            // PSP round trip exact.
        // Monster records: native u32 {bits 0-4 flags, 7-20 count} <-> PSP {u8 flags, u16 count}.
        for (std::size_t i = 0; i < 31; ++i) {
            const auto w = le32(n.data() + 0x14C + i * 8);
            const auto* r = p.data() + 0x150 + i * 8;
            CHECK(r[0] == (w & 0x1F) && r[1] == 0 && (r[2] | (r[3] << 8U)) == ((w >> 7U) & 0x3FFF));
            CHECK(std::memcmp(r + 4, n.data() + 0x14C + i * 8 + 4, 4) == 0);
        }
        CHECK((p[0x152] | (p[0x153] << 8U)) == 0x3FFF);                           // 16383 representable both ways.
        // PSP-only padding written as zero.
        for (std::size_t a : {0x142U, 0x147U, 0xB90U + 0x0CU, 0xB90U + 0x0FU, 0xB90U + 0x3AU, 0xB90U + 12U * 0x40U + 0x3FU}) CHECK(p[a] == 0);
    }
    // Unrepresentable bits: refused, never dropped silently.
    for (const auto bit : {5U, 6U, 21U, 31U}) {
        auto n = synthetic_native(3); n[0x14C + 8 * 4 + bit / 8] |= static_cast<std::uint8_t>(1U << (bit % 8));
        Bytes p(kPspCardBytes); CHECK(!native_card_representable(n.data()) && !native_card_to_psp(n.data(), p.data()));
    }
    for (const auto at : std::initializer_list<std::pair<std::size_t, std::uint8_t>>{{0, 0x20}, {0, 0x80}, {1, 1}, {3, 0x40}, {3, 0x80}}) {
        auto p = synthetic_psp(3); p[0x150 + 8 * 30 + at.first] |= at.second;
        Bytes n(kNativeCardBytes); CHECK(!psp_card_representable(p.data()) && !psp_card_to_native(p.data(), n.data()));
    }
    // PSP reference cards (local save states), when available: exact round trip.
    std::size_t real = 0;
    for (const char* name : {"psp_own_card_state0.bin", "psp_own_card_state1.bin"}) {
        const auto p = fixture(name);
        if (p.empty()) continue;
        ++real;
        Bytes n(kNativeCardBytes), back(kPspCardBytes);
        CHECK(psp_card_representable(p.data()) && psp_card_to_native(p.data(), n.data()) && native_card_to_psp(n.data(), back.data()));
        CHECK(back == p);
    }
    std::cout << "guild_card: PSP reference fixtures used: " << real << "\n";
}

void dependencies() {
    // Recompute the six-chunk dependency map from the byte map (monster repacking stays inside a record).
    std::array<unsigned, 6> native_needs{}, psp_needs{};
    for (std::size_t n = 0; n < kNativeCardBytes; ++n) {
        const auto p = guild_card_psp_offset(n);
        if (p < 0) continue;
        const auto nc = n / kNativeCardChunk, pc = static_cast<std::size_t>(p) / kPspCardChunk;
        native_needs[nc] = std::max<unsigned>(native_needs[nc], static_cast<unsigned>(pc));
        psp_needs[pc] = std::max<unsigned>(psp_needs[pc], static_cast<unsigned>(nc));
    }
    CHECK((native_needs == std::array<unsigned, 6>{0, 1, 2, 3, 5, 5}));
    CHECK((psp_needs == std::array<unsigned, 6>{0, 2, 3, 4, 4, 5}));
}

// ---------------------------------------------------------------- record builders
struct Hall {
    std::unique_ptr<PeerRegistry> registry; MembershipGeneration generation{}; std::uint8_t local{};
    explicit Hall(std::uint8_t local_id, std::initializer_list<std::uint8_t> others) : local(local_id) {
        CHECK(PeerRegistry::create(peer(local_id), registry) == Status::ok);
        CHECK(registry->begin_membership(generation) == Status::ok);
        for (auto id : others) CHECK(registry->connect(generation, peer(id)) == Status::ok);
    }
    LobbyContext context(LobbyDirection d, std::uint8_t source) const {
        LobbyContext c{}; c.direction = d; c.generation = generation; c.source = peer(source).mac;
        c.allow_local_source = d == N2P; c.experimental_hall = true; return c;
    }
};
Bytes ident(bool psp, std::uint8_t id) {
    const auto mac = id == 0 ? kBroadcastMac : peer(id).mac;
    if (psp) return Bytes(mac.begin(), mac.end());
    NativePeerAlias a{}; CHECK((id == 0 ? encode_broadcast(mac, a) : encode_unicast(mac, a)) == Status::ok);
    return Bytes(a.begin(), a.end());
}
Bytes card_datagram(bool psp, std::uint16_t key, std::uint32_t type, std::uint8_t dest, const Bytes& payload) {
    Bytes x(4); put32le(x.data(), type); append(x, ident(psp, dest)); if (psp) append(x, {0, 0}); append(x, payload);
    Bytes body(20, 0); put16(body, 0, 18); body[2] = 'K'; body[4] = 'L';
    Bytes len(2); put16(len, 0, x.size()); append(body, len); append(body, x);
    Bytes out{0x01, 0x02, 0xa0, 0xb0, 1, 0x10, 0, 0, 0, 0, 0x12, 0x34, 0, 0};
    put16(out, 6, key); put16(out, 8, body.size());
    append(out, ident(psp, dest)); append(out, {0, 0x5a, 0xff, 0xff}); append(out, body);
    return out;
}
std::size_t x_payload(bool psp) { return 4 + (psp ? 20 : 30) + 22 + (psp ? 12 : 20); }
Bytes chunk_payload(bool psp, const Bytes& card, const std::array<std::uint8_t, 8>& save, std::uint32_t aux, unsigned index) {
    const std::size_t chunk = psp ? kPspCardChunk : kNativeCardChunk;
    const std::size_t len = index == 5 ? (psp ? kPspCardLastChunk : kNativeCardLastChunk) : chunk;
    Bytes p(8 + chunk + 8, 0);
    std::copy(save.begin(), save.end(), p.begin());
    std::copy_n(card.begin() + static_cast<long>(index * chunk), len, p.begin() + 8);
    if (psp && index == 5) for (std::size_t i = 8 + len; i < 8 + chunk; ++i) p[i] = 0xEE; // Uninitialised sender tail.
    put32le(p.data() + 8 + chunk, aux); put32le(p.data() + 12 + chunk, index);
    return p;
}
Bytes ack_payload(std::uint32_t result, std::uint32_t aux, std::uint32_t index) {
    Bytes p(12); put32le(p.data(), result); put32le(p.data() + 4, aux); put32le(p.data() + 8, index); return p;
}

// ---------------------------------------------------------------- original game models
// Receiver (section 30 store): chunk 0 resets, chunks stored in order, intermediate result 2;
// at completion `final_result` (1 = existing card updated, 2 = pending registration).
struct Receiver {
    bool psp{}; std::uint32_t final_result{2};
    Bytes buffer; unsigned mask{}; std::vector<unsigned> chunks; bool complete{};
    Bytes take(const std::uint8_t* payload, unsigned index, std::uint32_t& result) {
        const std::size_t chunk = psp ? kPspCardChunk : kNativeCardChunk;
        const std::size_t len = index == 5 ? (psp ? kPspCardLastChunk : kNativeCardLastChunk) : chunk;
        if (buffer.empty()) buffer.assign(psp ? kPspCardBytes : kNativeCardBytes, 0);
        if (index == 0) mask = 0;
        std::memcpy(buffer.data() + index * chunk, payload + 8, len);
        mask |= 1U << index; chunks.push_back(index);
        complete = mask == 0x3F; result = complete ? final_result : 2;
        return {};
    }
};
// Sender: chunk i+1 on any ack below 5 (same aux); records the index-5 result.
struct Sender {
    bool psp{}; Bytes card; std::array<std::uint8_t, 8> save{}; std::uint32_t aux{}; std::uint32_t type{0};
    std::vector<unsigned> acks; std::uint32_t final_result{0xFFFFFFFF}; bool done{};
    Bytes payload(unsigned index) const { return chunk_payload(psp, card, save, aux, index); }
};

struct World {
    // Endpoint = one hunter. Native endpoints own a relay; PSP endpoints talk PSP form directly.
    struct End { std::uint8_t id{}; bool psp{}; std::unique_ptr<Hall> hall; GuildCardRelay relay; std::map<std::uint8_t, Sender> send; std::map<std::uint8_t, Receiver> recv; };
    std::map<std::uint8_t, End> ends; std::uint64_t now{1000};
    struct Wire { std::uint8_t from, to; Bytes psp; };   // PSP-form datagram in flight.
    std::deque<Wire> wire; std::size_t relay_acks{}, wire_records{};
    std::function<bool(const Wire&)> drop_wire;          // Failure injection.
    // The original native game sends every hall record through sendUDPALL (section 32): the route
    // is broadcast and only the record header names the recipient. udp_all=false models sendUDP.
    bool udp_all{true};
    std::set<std::uint8_t> departed;                     // Hunters no longer in a native session.
    std::vector<native::PeerTicket> all;                 // Session peers 1..4 (incarnation = id).
    World() { for (std::uint8_t id = 1; id <= 4; ++id) all.push_back({1, id, peer(id).mac, false}); }
    std::vector<native::PeerTicket> peers_of(std::uint8_t self) const {
        std::vector<native::PeerTicket> v;
        for (const auto& t : all) if (t.mac != peer(self).mac && !departed.count(t.mac[5])) v.push_back(t);
        return v;
    }
    void add(std::uint8_t id, bool psp, std::initializer_list<std::uint8_t> ids) {
        auto& e = ends[id]; e.id = id; e.psp = psp;
        std::vector<std::uint8_t> others; for (auto o : ids) if (o != id) others.push_back(o);
        e.hall = std::make_unique<Hall>(id, std::initializer_list<std::uint8_t>{});
        for (auto o : others) CHECK(e.hall->registry->connect(e.hall->generation, peer(o)) == Status::ok);
    }
    GuildCardRoute route(std::uint8_t to) const {
        GuildCardRoute r; r.destination.generation = 1; r.destination.mac = to ? peer(to).mac : kBroadcastMac;
        r.destination.broadcast = to == 0; r.destination.incarnation = to; r.stamp.count = 1; return r;
    }
    // Native game `from` emits a native game-form datagram addressed to `to` (0 = broadcast).
    std::function<bool(std::uint8_t, const Bytes&)> drop_native_out;   // Game -> relay loss.
    void native_out(std::uint8_t from, std::uint8_t to, const Bytes& d) {
        if (drop_native_out && drop_native_out(from, d)) return;
        auto& e = ends.at(from);
        std::vector<GuildCardAction> acts;
        const auto peers = peers_of(from);
        const auto disp = e.relay.outbound(route(udp_all ? 0 : to), peers.data(), peers.size(), d.data(), d.size(), now, acts);
        CHECK(disp != GuildCardDisposition::not_card);
        act(from, acts);
    }
    void act(std::uint8_t at, std::vector<GuildCardAction>& acts) {
        auto& e = ends.at(at);
        for (auto& a : acts) {
            if (a.relay_ack) ++relay_acks;
            if (a.kind == GuildCardAction::Kind::to_local) { native_in(at, a.peer[5], a.bytes); continue; }
            // Relay form -> PSP wire through the codec.
            Bytes psp;
            const auto r = translate_lobby_datagram(*e.hall->registry, e.hall->context(N2P, at), {a.bytes.data(), a.bytes.size()}, psp);
            CHECK(r.status == Status::ok);
            // Delivery follows the PSP record header (offset 4+10), as every PSP/native game filters.
            const MacAddress dest{psp[14], psp[15], psp[16], psp[17], psp[18], psp[19]};
            const std::uint8_t to = dest == kBroadcastMac ? 0 : dest[5];
            CHECK(a.peer == dest && (to == 0 || dest == peer(to).mac));
            CHECK(a.route.destination.broadcast == (udp_all || to == 0));   // The game's own route is reused.
            if (to == 0) { for (auto& [id, other] : ends) if (id != at) wire.push_back({at, id, psp}); }
            else wire.push_back({at, to, psp});
        }
    }
    void psp_send(std::uint8_t from, std::uint8_t to, std::uint16_t key, std::uint32_t type, const Bytes& payload) {
        const auto d = card_datagram(true, key, type, to, payload);
        if (to == 0) { for (auto& [id, other] : ends) if (id != from) wire.push_back({from, id, d}); }
        else wire.push_back({from, to, d});
    }
    // Delivery of one wire datagram.
    void deliver(const Wire& w) {
        ++wire_records;
        auto& e = ends.at(w.to);
        if (e.psp) { psp_game(e, w.from, w.psp.data() + x_payload(true) - 12, w.psp); return; }
        Bytes native;
        CHECK(translate_lobby_datagram(*e.hall->registry, e.hall->context(P2N, w.from), {w.psp.data(), w.psp.size()}, native).status == Status::ok);
        native::PeerTicket t; t.generation = 1; t.mac = peer(w.from).mac; t.incarnation = w.from;
        std::vector<GuildCardAction> acts;
        CHECK(e.relay.inbound(t, native.data(), native.size(), now, acts) != GuildCardDisposition::not_card);
        for (const auto& a : acts) CHECK(a.peer == t.mac);   // Apparent sender is the remote hunter.
        act(w.to, acts);
    }
    // Native game receives a game-form datagram (chunk or ack) from hunter `from`.
    void native_in(std::uint8_t at, std::uint8_t from, const Bytes& d) {
        auto& e = ends.at(at);
        const auto rec = parse_native_guild_card(d.data(), d.size());
        CHECK(rec.form == GuildCardForm::game_chunk || rec.form == GuildCardForm::ack);
        game(e, from, rec, d.data() + rec.payload, false);
    }
    void psp_game(End& e, std::uint8_t from, const std::uint8_t*, const Bytes& d) {
        const auto* x = d.data() + 4 + 20 + 22;
        GuildCardRecord rec; rec.type = le32(x);
        const std::size_t body = static_cast<std::size_t>(d[8] * 256 + d[9]);
        rec.form = body == 34 + kPspCardChunkPayload ? GuildCardForm::relay_chunk : GuildCardForm::ack;
        const auto* p = x + 12;
        if (rec.form == GuildCardForm::ack) { rec.aux = le32(p + 4); rec.index = le32(p + 8); }
        else { rec.aux = le32(p + kPspCardChunkPayload - 8); rec.index = le32(p + kPspCardChunkPayload - 4); }
        game(e, from, rec, p, true);
    }
    // Shared original logic for both platforms.
    void game(End& e, std::uint8_t from, const GuildCardRecord& rec, const std::uint8_t* p, bool psp) {
        if (rec.form == GuildCardForm::ack) {
            auto& s = e.send.at(from);
            CHECK(rec.aux == s.aux && !s.done);
            s.acks.push_back(rec.index);
            if (rec.index == 5) { s.final_result = le32(p); s.done = true; return; }
            const auto next = rec.index + 1;
            emit(e, from, s.type == 16 ? 2U : s.type, s.payload(next), psp);
            return;
        }
        auto& r = e.recv[from]; r.psp = psp;
        std::uint32_t result = 0; r.take(p, rec.index, result);
        CHECK(rec.aux == le32(p + (psp ? kPspCardChunkPayload : kNativeCardChunkPayload) - 8));
        const Bytes ack = ack_payload(result, rec.aux, rec.index);
        const std::uint32_t ack_type = rec.type == 0 ? 1U : 3U;
        if (psp) psp_send(e.id, from, 0x6404, ack_type, ack);
        else native_out(e.id, from, card_datagram(false, 0x6404, ack_type, from, ack));
    }
    void emit(End& e, std::uint8_t to, std::uint32_t type, const Bytes& payload, bool psp) {
        const std::uint16_t key = to == 0 ? 0x6402 : 0x6404;
        if (psp) psp_send(e.id, to, key, type, payload);
        else native_out(e.id, to, card_datagram(false, key, type, to, payload));
    }
    void start(std::uint8_t from, std::uint8_t to, std::uint32_t type, const Bytes& card, std::uint32_t aux) {
        auto& e = ends.at(from);
        Sender s; s.psp = e.psp; s.card = card; s.aux = aux; s.type = type;
        const std::size_t save_at = e.psp ? 0x248 : 0x244;
        std::copy_n(card.begin() + static_cast<long>(save_at), 8, s.save.begin());
        if (to == 0) { for (auto& [id, other] : ends) if (id != from) e.send[id] = s; }
        else e.send[to] = s;
        emit(e, to, type, s.payload(0), e.psp);
    }
    void run(std::size_t limit = 400) {
        while (!wire.empty() && limit--) {
            auto w = wire.front(); wire.pop_front();
            if (drop_wire && drop_wire(w)) continue;
            deliver(w);
        }
    }
};

void check_transfer(World& w, std::uint8_t from, std::uint8_t to, const Bytes& expected_card, std::uint32_t final_result) {
    const auto& s = w.ends.at(from).send.at(to);
    const auto& r = w.ends.at(to).recv.at(from);
    CHECK((s.acks == std::vector<unsigned>{0, 1, 2, 3, 4, 5}));        // Every index once, in order.
    CHECK((r.chunks == std::vector<unsigned>{0, 1, 2, 3, 4, 5}));      // Original chunk order preserved.
    CHECK(r.complete && r.buffer == expected_card);                     // Whole card, exact.
    CHECK(s.done && s.final_result == final_result);                    // The receiver's real result.
}

void paths() {
    const auto ncard = synthetic_native(11);
    Bytes pcard(kPspCardBytes); CHECK(native_card_to_psp(ncard.data(), pcard.data()));
    for (std::uint32_t final_result : {1U, 2U}) {
        // Native -> PSP (manual, type 0).
        World a; a.add(1, false, {1, 2}); a.add(2, true, {1, 2});
        a.ends.at(2).recv[1].final_result = final_result;
        a.start(1, 2, 0, ncard, 0x1111); a.run();
        check_transfer(a, 1, 2, pcard, final_result);
        auto st = a.ends.at(1).relay.stats();
        CHECK(a.relay_acks == 1 && st.relay_acks == 1 && st.acks_consumed == 1 && st.final_results == 1 && a.ends.at(1).relay.active() == 0);
        // PSP -> native (manual).
        World b; b.add(1, true, {1, 2}); b.add(2, false, {1, 2});
        b.ends.at(2).recv[1].final_result = final_result;
        b.start(1, 2, 0, pcard, 0x2222); b.run();
        check_transfer(b, 1, 2, ncard, final_result);
        st = b.ends.at(2).relay.stats();
        CHECK(b.relay_acks == 1 && st.relay_acks == 1 && st.acks_consumed == 1 && st.final_results == 1 && b.ends.at(2).relay.active() == 0);
        // Native -> native over the PSP wire: two relays, one relay acknowledgment each.
        World c; c.add(1, false, {1, 2}); c.add(2, false, {1, 2});
        c.ends.at(2).recv[1].final_result = final_result;
        c.start(1, 2, 0, ncard, 0x3333); c.run();
        check_transfer(c, 1, 2, ncard, final_result);
        CHECK(c.relay_acks == 2 && c.ends.at(1).relay.stats().relay_acks == 1 && c.ends.at(2).relay.stats().relay_acks == 1);
        // PSP -> PSP is untouched by MHNet (no relay): the model itself is consistent.
        World d; d.add(1, true, {1, 2}); d.add(2, true, {1, 2});
        d.ends.at(2).recv[1].final_result = final_result;
        d.start(1, 2, 0, pcard, 0x4444); d.run();
        check_transfer(d, 1, 2, pcard, final_result);
    }
}

void schedules() {
    // Exact acknowledgment schedule, native -> PSP, observed at the relay boundary.
    const auto ncard = synthetic_native(5);
    World w; w.add(1, false, {1, 2}); w.add(2, true, {1, 2});
    std::vector<std::pair<char, unsigned>> trace;   // 'n' native chunk out, 'p' PSP chunk on wire, 'a' PSP ack, 'g' ack to game
    w.drop_wire = [&](const World::Wire& x) {
        const auto body = static_cast<std::size_t>(x.psp[8] * 256 + x.psp[9]);
        const auto* p = x.psp.data() + x_payload(true);
        if (body == 34 + kPspCardChunkPayload) trace.push_back({'p', le32(p + kPspCardChunkPayload - 4)});
        else trace.push_back({'a', le32(p + 8)});
        return false;
    };
    w.start(1, 2, 0, ncard, 9); w.run();
    // PSP chunks and acks strictly alternate 0..5 on the wire.
    std::vector<std::pair<char, unsigned>> expect;
    for (unsigned i = 0; i < 6; ++i) { expect.push_back({'p', i}); expect.push_back({'a', i}); }
    CHECK(trace == expect);
    // Native sender ack pacing: relay ack 1 (result copied from PSP ack 0), then ack 2 <- PSP 1,
    // ack 3 <- PSP 2, PSP 3 consumed, ack 4 <- PSP 4, ack 5 <- PSP 5.
    CHECK((w.ends.at(1).send.at(2).acks == std::vector<unsigned>{0, 1, 2, 3, 4, 5}));
}

void failures() {
    const auto ncard = synthetic_native(21);
    Bytes pcard(kPspCardBytes); CHECK(native_card_to_psp(ncard.data(), pcard.data()));
    {   // Unrepresentable native bits: chunk 0 never leaves; the sender times out as in the original.
        auto bad = ncard; bad[0x14C + 2] |= 0x20;    // Native monster record 0, bit 21.
        World w; w.add(1, false, {1, 2}); w.add(2, true, {1, 2});
        std::vector<GuildCardAction> acts; auto& e = w.ends.at(1);
        Sender s; s.card = bad; s.aux = 1;
        const auto d = card_datagram(false, 0x6404, 0, 2, s.payload(0));
        CHECK(e.relay.outbound(w.route(0), w.all.data(), w.all.size(), d.data(), d.size(), w.now, acts) == GuildCardDisposition::dropped && acts.empty());
        CHECK(e.relay.stats().unrepresentable == 1);
        // Later chunks of the failed transfer stay dropped.
        const auto d1 = card_datagram(false, 0x6404, 0, 2, s.payload(1));
        CHECK(e.relay.outbound(w.route(0), w.all.data(), w.all.size(), d1.data(), d1.size(), w.now, acts) == GuildCardDisposition::dropped && acts.empty());
    }
    {   // Unrepresentable PSP bits on the inbound side.
        auto bad = pcard; bad[0x150 + 1] = 1;
        World w; w.add(1, true, {1, 2}); w.add(2, false, {1, 2});
        w.start(1, 2, 0, bad, 2); w.run();
        CHECK(w.ends.at(2).recv.empty() && w.ends.at(1).send.at(2).acks.empty() && w.ends.at(2).relay.stats().unrepresentable == 1);
    }
    {   // Duplicate and out-of-order chunks are dropped; the transfer still completes once.
        World w; w.add(1, true, {1, 2}); w.add(2, false, {1, 2});
        bool duplicated = false;
        w.drop_wire = [&](const World::Wire& x) {
            const auto body = static_cast<std::size_t>(x.psp[8] * 256 + x.psp[9]);
            if (!duplicated && x.from == 1 && body == 34 + kPspCardChunkPayload &&
                le32(x.psp.data() + x_payload(true) + kPspCardChunkPayload - 4) == 2) {
                duplicated = true; w.wire.push_front(x); w.wire.push_front(x);   // Delivered three times.
                auto skip = x; put32le(skip.psp.data() + x_payload(true) + kPspCardChunkPayload - 4, 4);
                w.wire.push_front(skip);                                       // And a gap before them.
                return true;
            }
            return false;
        };
        w.start(1, 2, 0, pcard, 3); w.run();
        check_transfer(w, 1, 2, ncard, 2);
        CHECK(w.ends.at(2).relay.stats().unexpected == 2);
    }
    {   // Native ack 4 lost: native chunk 5 is never delivered; the PSP sender never sees a result.
        World w; w.add(1, true, {1, 2}); w.add(2, false, {1, 2});
        w.drop_native_out = [](std::uint8_t from, const Bytes& d) {
            const auto r = parse_native_guild_card(d.data(), d.size());
            return from == 2 && r.form == GuildCardForm::ack && r.index == 4;
        };
        w.start(1, 2, 0, pcard, 4); w.run();
        CHECK(!w.ends.at(1).send.at(2).done && (w.ends.at(1).send.at(2).acks == std::vector<unsigned>{0, 1, 2, 3, 4}));
        CHECK((w.ends.at(2).recv.at(1).chunks == std::vector<unsigned>{0, 1, 2, 3, 4}) && w.ends.at(2).relay.active() == 1);
    }
    {   // Lost PSP chunk: the transfer stalls (no relay acknowledgment beyond schedule) and expires.
        World w; w.add(1, true, {1, 2}); w.add(2, false, {1, 2});
        w.drop_wire = [&](const World::Wire& x) {
            const auto body = static_cast<std::size_t>(x.psp[8] * 256 + x.psp[9]);
            return x.from == 1 && body == 34 + kPspCardChunkPayload && le32(x.psp.data() + x_payload(true) + kPspCardChunkPayload - 4) == 5;
        };
        w.start(1, 2, 0, pcard, 5); w.run();
        auto& relay = w.ends.at(2).relay;
        CHECK(!w.ends.at(1).send.at(2).done && relay.active() == 1 && relay.stats().relay_acks == 1);
        CHECK((w.ends.at(1).send.at(2).acks == std::vector<unsigned>{0, 1, 2, 3, 4}));   // Ack 4 is the relay's.
        CHECK(w.ends.at(2).recv.at(1).chunks.size() == 4);                                 // Native 4 never built.
        relay.expire(w.now + GuildCardRelay::kIdleMs - 1); CHECK(relay.active() == 1);
        relay.expire(w.now + GuildCardRelay::kIdleMs); CHECK(relay.active() == 0 && relay.stats().expired == 1);
    }
    {   // Peer departure and reentry with a new incarnation drop the old transfer; a restart works.
        World w; w.add(1, true, {1, 2}); w.add(2, false, {1, 2});
        w.drop_wire = [&](const World::Wire& x) { return x.from == 1 && w.wire_records > 3; };
        w.start(1, 2, 0, pcard, 6); w.run();
        auto& relay = w.ends.at(2).relay;
        CHECK(relay.active() == 1);
        native::PeerTicket same{1, 1, peer(1).mac, false}, reentered{1, 7, peer(1).mac, false};
        relay.retain(&same, 1); CHECK(relay.active() == 1);
        relay.retain(&reentered, 1); CHECK(relay.active() == 0 && relay.stats().forgotten == 1);
        w.drop_wire = nullptr; w.ends.at(2).recv.clear();
        w.start(1, 2, 0, pcard, 6); w.run();   // Same aux, chunk 0 restarts cleanly.
        check_transfer(w, 1, 2, ncard, 2);
    }
    {   // Records without a transfer, wrong broadcast use and out-of-range indices are dropped.
        GuildCardRelay relay; std::vector<GuildCardAction> acts; World w;
        Sender s; s.card = ncard; s.aux = 8;
        const auto mid = card_datagram(false, 0x6404, 0, 2, s.payload(3));
        CHECK(relay.outbound(w.route(0), w.all.data(), w.all.size(), mid.data(), mid.size(), 0, acts) == GuildCardDisposition::dropped && relay.stats().no_transfer == 1);
        const auto ack = card_datagram(false, 0x6404, 1, 2, ack_payload(2, 8, 0));
        CHECK(relay.outbound(w.route(0), w.all.data(), w.all.size(), ack.data(), ack.size(), 0, acts) == GuildCardDisposition::dropped);
        auto big = card_datagram(false, 0x6404, 0, 2, s.payload(0)); put32le(big.data() + x_payload(false) + kNativeCardChunkPayload - 4, 6);
        CHECK(relay.outbound(w.route(0), w.all.data(), w.all.size(), big.data(), big.size(), 0, acts) == GuildCardDisposition::dropped);
        const auto b1 = card_datagram(false, 0x6402, 2, 0, s.payload(1));
        CHECK(relay.outbound(w.route(0), w.all.data(), w.all.size(), b1.data(), b1.size(), 0, acts) == GuildCardDisposition::dropped);
        CHECK(acts.empty() && relay.active() == 0);
        // Non-card datagrams are not claimed.
        const auto item = card_datagram(false, 0x6404, 6, 2, Bytes{1, 0, 1, 0});
        CHECK(relay.outbound(w.route(0), w.all.data(), w.all.size(), item.data(), item.size(), 0, acts) == GuildCardDisposition::not_card);
    }
    {   // Capacity: the 21st concurrent transfer is refused, existing ones continue.
        GuildCardRelay relay; std::vector<GuildCardAction> acts; World w;
        for (std::uint32_t aux = 0; aux < GuildCardRelay::kSlots + 1; ++aux) {
            Sender s; s.card = ncard; s.aux = aux;
            const auto d = card_datagram(false, 0x6404, 0, 2, s.payload(0));
            const auto disp = relay.outbound(w.route(0), w.all.data(), w.all.size(), d.data(), d.size(), 0, acts);
            CHECK(disp == (aux < GuildCardRelay::kSlots ? GuildCardDisposition::consumed : GuildCardDisposition::dropped));
        }
        CHECK(relay.active() == GuildCardRelay::kSlots && relay.stats().capacity == 1);
        relay.reset(); CHECK(relay.active() == 0);
    }
}

void routing() {
    const auto ncard = synthetic_native(51);
    Bytes pcard(kPspCardBytes); CHECK(native_card_to_psp(ncard.data(), pcard.data()));
    {   // sendUDP (directed route) still works, and only the named recipient receives anything.
        World w; w.udp_all = false;
        for (std::uint8_t id = 1; id <= 4; ++id) w.add(id, id == 2 || id == 3, {1, 2, 3, 4});
        w.start(1, 2, 0, ncard, 0x31); w.run();
        check_transfer(w, 1, 2, pcard, 2);
        CHECK(w.ends.at(3).recv.empty() && w.ends.at(4).recv.empty());
    }
    {   // sendUDPALL: manual native -> PSP and native -> native reach only the header recipient.
        World w;
        for (std::uint8_t id = 1; id <= 4; ++id) w.add(id, id == 2 || id == 3, {1, 2, 3, 4});
        w.start(1, 2, 0, ncard, 0x32); w.start(4, 1, 0, ncard, 0x33); w.run();
        check_transfer(w, 1, 2, pcard, 2); check_transfer(w, 4, 1, ncard, 2);
        CHECK(w.ends.at(3).recv.empty() && w.ends.at(4).recv.empty() && w.ends.at(2).recv.size() == 1);
        CHECK(w.ends.at(1).relay.stats().unknown_recipient == 0 && w.ends.at(1).relay.stats().unexpected == 0);
    }
    Sender s; s.card = ncard; s.aux = 0x40;
    const auto chunk_to = [&](std::uint8_t to) { return card_datagram(false, 0x6404, 0, to, s.payload(0)); };
    const auto refused = [&](World& w, const GuildCardRoute& route, const std::vector<native::PeerTicket>& peers, const Bytes& d) {
        GuildCardRelay relay; std::vector<GuildCardAction> acts;
        CHECK(relay.outbound(route, peers.data(), peers.size(), d.data(), d.size(), w.now, acts) == GuildCardDisposition::dropped);
        CHECK(acts.empty() && relay.active() == 0 && relay.stats().unknown_recipient == 1);
    };
    World w;
    // Unknown recipient (not in the session), departed recipient, undecodable alias.
    refused(w, w.route(0), w.all, card_datagram(false, 0x6404, 0, 9, s.payload(0)));
    w.departed.insert(2); refused(w, w.route(0), w.peers_of(1), chunk_to(2)); w.departed.clear();
    auto garbled = chunk_to(2); garbled[4 + 10] ^= 0xFF; garbled[4 + 11] ^= 0xFF; refused(w, w.route(0), w.all, garbled);
    // Incorrect recipient: a directed route that disagrees with the header; broadcast header on a directed route.
    refused(w, w.route(3), w.all, chunk_to(2));
    refused(w, w.route(2), w.all, card_datagram(false, 0x6402, 2, 0, s.payload(0)));
    // Directed acknowledgments through sendUDPALL name the recipient the same way.
    refused(w, w.route(0), w.all, card_datagram(false, 0x6404, 1, 9, ack_payload(2, 0x40, 0)));
    {   // A departed recipient's in-flight transfer is dropped; the remaining recipient completes.
        World x;
        for (std::uint8_t id = 1; id <= 3; ++id) x.add(id, id != 1, {1, 2, 3});
        x.drop_wire = [&](const World::Wire& m) { return m.to == 3 && m.from == 1 && x.wire_records > 1; };
        x.start(1, 2, 0, ncard, 0x41); x.start(1, 3, 0, ncard, 0x42); x.run();
        check_transfer(x, 1, 2, pcard, 2);
        auto& relay = x.ends.at(1).relay; CHECK(relay.active() == 1);
        x.departed.insert(3); const auto left = x.peers_of(1);
        relay.retain(left.data(), left.size()); CHECK(relay.active() == 0 && relay.stats().forgotten == 1);
    }
}

void four_hunters() {
    // Hall of four: native 1 (local), PSP 2, PSP 3, native 4. Automatic refresh broadcast from 1,
    // acknowledged by every member (types 2/3), plus a simultaneous manual transfer 3 -> 1.
    const auto ncard = synthetic_native(31);
    Bytes pcard(kPspCardBytes); CHECK(native_card_to_psp(ncard.data(), pcard.data()));
    const auto ncard3 = synthetic_native(41);
    Bytes pcard3(kPspCardBytes); CHECK(native_card_to_psp(ncard3.data(), pcard3.data()));
    World w;
    for (std::uint8_t id = 1; id <= 4; ++id) w.add(id, id == 2 || id == 3, {1, 2, 3, 4});
    w.ends.at(2).recv[1].final_result = 1; w.ends.at(3).recv[1].final_result = 2; w.ends.at(4).recv[1].final_result = 1;
    w.start(1, 0, 2, ncard, 0x77);
    w.start(3, 1, 0, pcard3, 0x88);
    w.run(2000);
    check_transfer(w, 1, 2, pcard, 1);
    check_transfer(w, 1, 3, pcard, 2);
    check_transfer(w, 1, 4, ncard, 1);
    check_transfer(w, 3, 1, ncard3, 2);
    // Relay acknowledgments: local sender relay one per recipient (2, 3, 4), receiver relay of 4
    // one, local receiver relay of the transfer from 3 one.
    CHECK(w.ends.at(1).relay.stats().relay_acks == 4 && w.ends.at(4).relay.stats().relay_acks == 1);
    CHECK(w.ends.at(1).relay.stats().broadcasts == 1 && w.ends.at(1).relay.active() == 0 && w.ends.at(4).relay.active() == 0);
}

void codec_and_filters() {
    Hall h(1, {2, 3});
    const auto ncard = synthetic_native(51);
    Sender s; s.card = ncard; s.aux = 0x55;
    Bytes pcard(kPspCardBytes); CHECK(native_card_to_psp(ncard.data(), pcard.data()));
    Sender ps; ps.psp = true; ps.card = pcard; ps.aux = 0x55;
    auto translate = [&](LobbyDirection d, std::uint8_t source, const Bytes& in, Bytes& out) {
        return translate_lobby_datagram(*h.registry, h.context(d, source), {in.data(), in.size()}, out).status;
    };
    Bytes out;
    // PSP-form chunk (body 786) <-> native relay form (body 794), both keys where allowed.
    const auto psp_chunk = card_datagram(true, 0x6404, 0, 1, ps.payload(5));
    CHECK(psp_chunk.size() == 4 + 20 + 786);
    CHECK(translate(P2N, 2, psp_chunk, out) == Status::ok && out.size() == 4 + 30 + 794);
    const auto rec = parse_native_guild_card(out.data(), out.size());
    CHECK(rec.form == GuildCardForm::relay_chunk && rec.index == 5 && rec.aux == 0x55);
    CHECK(std::equal(psp_chunk.end() - 752, psp_chunk.end(), out.end() - 752));        // Payload byte for byte.
    Bytes back; CHECK(translate(N2P, 1, card_datagram(false, 0x6404, 0, 2, ps.payload(5)), back) == Status::ok && back.size() == 4 + 20 + 786);
    const auto bcast = card_datagram(true, 0x6402, 2, 0, ps.payload(0));
    CHECK(translate(P2N, 2, bcast, out) == Status::ok);
    CHECK(translate(P2N, 2, card_datagram(true, 0x6402, 16, 0, ps.payload(0)), out) == Status::ok);
    CHECK(translate(P2N, 2, card_datagram(true, 0x6404, 16, 1, ps.payload(0)), out) == Status::ok);
    // Acknowledgments: 0x6404 only, body 46 (PSP) / 54 (native).
    const auto pack = card_datagram(true, 0x6404, 3, 1, ack_payload(2, 0x55, 5));
    CHECK(pack.size() == 4 + 20 + 46 && translate(P2N, 2, pack, out) == Status::ok && out.size() == 4 + 30 + 54);
    // Rejections: game form (748, body 790) never enters the codec; wrong keys; ranges.
    out = {9};
    CHECK(translate(N2P, 1, card_datagram(false, 0x6404, 0, 2, s.payload(1)), out) == Status::too_large && out == Bytes{9});
    CHECK(translate(P2N, 2, card_datagram(true, 0x6402, 0, 0, ps.payload(0)), out) == Status::unsupported_schema);
    CHECK(translate(P2N, 2, card_datagram(true, 0x6402, 2, 0, ps.payload(1)), out) == Status::malformed_record);
    CHECK(translate(P2N, 2, card_datagram(true, 0x6402, 3, 0, ack_payload(2, 1, 0)), out) == Status::malformed_record);
    auto bad = card_datagram(true, 0x6404, 0, 1, ps.payload(0)); put32le(bad.data() + bad.size() - 4, 6);
    CHECK(translate(P2N, 2, bad, out) == Status::malformed_record);
    auto bad_ack = card_datagram(true, 0x6404, 1, 1, ack_payload(2, 1, 7));
    CHECK(translate(P2N, 2, bad_ack, out) == Status::malformed_record);
    CHECK(translate(P2N, 2, card_datagram(true, 0x6404, 4, 1, ps.payload(0)), out) == Status::unsupported_schema);
    LobbyContext off = h.context(P2N, 2); off.experimental_hall = false;
    CHECK(translate_lobby_datagram(*h.registry, off, {psp_chunk.data(), psp_chunk.size()}, out).status == Status::too_large);
    // Other records keep the 768-byte cap.
    auto big = card_datagram(true, 0x6404, 18, 1, Bytes(752, 0));
    CHECK(translate(P2N, 2, big, out) == Status::unsupported_schema);
    // Native send filter: relay form and acks only; critical delivery: game form and acks.
    const auto relay_form = card_datagram(false, 0x6404, 0, 2, ps.payload(1));
    const auto game_form = card_datagram(false, 0x6404, 0, 2, s.payload(1));
    const auto nack = card_datagram(false, 0x6404, 3, 2, ack_payload(2, 1, 1));
    const auto relay_bcast = card_datagram(false, 0x6402, 2, 0, ps.payload(0));
    CHECK(native::outbound_lobby_eligible(relay_form.data(), relay_form.size()));
    CHECK(native::outbound_lobby_eligible(relay_bcast.data(), relay_bcast.size()));
    CHECK(native::outbound_lobby_eligible(nack.data(), nack.size()));
    CHECK(!native::outbound_lobby_eligible(game_form.data(), game_form.size()));
    const auto bad_bcast = card_datagram(false, 0x6402, 0, 0, ps.payload(0));
    CHECK(!native::outbound_lobby_eligible(bad_bcast.data(), bad_bcast.size()));
    CHECK(native::native_lobby_critical(game_form.data(), game_form.size()) && native::native_lobby_critical(nack.data(), nack.size()));
    // Queue pressure: card steps evict ordinary traffic but never each other.
    native::InboundLobbyQueue q(2); native::PeerTicket t{};
    CHECK(q.push(t, 10000, native::native_lobby_critical(game_form.data(), game_form.size()), game_form.data(), game_form.size()) == native::InboundPush::ok);
    CHECK(q.push(t, 10000, true, nack.data(), nack.size()) == native::InboundPush::ok);
    CHECK(q.push(t, 10000, false, nack.data(), nack.size()) == native::InboundPush::dropped_full_critical);
}

void suite() {
    conversion();
    dependencies();
    paths();
    schedules();
    failures();
    routing();
    four_hunters();
    codec_and_filters();
}
} // namespace

int main() { return test::run("mhnet.guild_card", suite); }

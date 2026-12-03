// Stage 4B.5 experimental minimum Gathering Hall codec tests. Synthetic fixtures only:
// layouts follow STAGE4B_LOBBY_SCHEMAS.md; no captured payload, real name, save ID or device id.
#include "mhnet/lobby_codec.hpp"
#include "mhnet/identity.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <string>

using namespace mhnet;
namespace {
constexpr auto P2N = LobbyDirection::psp_to_native;
constexpr auto N2P = LobbyDirection::native_to_psp;
const LobbyBytes sentinel{0xde, 0xad, 0xbe, 0xef};

PeerConfig peer(std::uint8_t id) { return {{2, 0x4d, 0x48, 0, 0, id}, {10, 0, 0, id}, "peer" + std::to_string(id)}; }
LobbyInput view(const LobbyBytes& bytes) { return {bytes.data(), bytes.size()}; }
void put16(LobbyBytes& b, std::size_t at, unsigned v) {
    b.at(at) = static_cast<std::uint8_t>(v >> 8U); b.at(at + 1) = static_cast<std::uint8_t>(v & 255U);
}
void append(LobbyBytes& to, const LobbyBytes& from) { to.insert(to.end(), from.begin(), from.end()); }
bool psp(LobbyDirection format) { return format == P2N; }

// Destination: 0 = broadcast, otherwise registry peer id.
LobbyBytes identity(bool psp_form, std::uint8_t id) {
    const auto mac = id == 0 ? kBroadcastMac : peer(id).mac;
    if (psp_form) return LobbyBytes(mac.begin(), mac.end());
    NativePeerAlias alias{};
    CHECK((id == 0 ? encode_broadcast(mac, alias) : encode_unicast(mac, alias)) == Status::ok);
    return LobbyBytes(alias.begin(), alias.end());
}
struct Header {
    std::uint8_t family{2}, kind{0x10};
    std::uint16_t key{};
    std::uint16_t txn{0x1234}, status{0};
    std::uint8_t destination{0}, repeat{2}, unassigned{0x5a};
};
LobbyBytes record(bool psp_form, const Header& h, const LobbyBytes& body) {
    LobbyBytes out{h.family, h.kind, 0, 0, 0, 0, 0, 0, 0, 0};
    put16(out, 2, h.key); put16(out, 4, static_cast<unsigned>(body.size()));
    put16(out, 6, h.txn); put16(out, 8, h.status);
    append(out, identity(psp_form, h.destination));
    append(out, {h.repeat, h.unassigned, 0xff, 0xff});
    append(out, body);
    return out;
}
LobbyBytes datagram(const LobbyBytes& rec, std::uint32_t seq = 0x0102a0b0U) {
    LobbyBytes out{static_cast<std::uint8_t>(seq >> 24U), static_cast<std::uint8_t>(seq >> 16U),
                   static_cast<std::uint8_t>(seq >> 8U), static_cast<std::uint8_t>(seq)};
    append(out, rec);
    return out;
}
// Synthetic hunter name: LE16 units, NUL-terminated within 9 units.
LobbyBytes descriptor(const std::u16string& units) {
    LobbyBytes out(20, 0); put16(out, 0, 18);
    for (std::size_t i = 0; i < units.size() && i < 9; ++i) {
        out[2 + i * 2] = static_cast<std::uint8_t>(units[i] & 255U);
        out[3 + i * 2] = static_cast<std::uint8_t>(units[i] >> 8U);
    }
    return out;
}
// Semantic minidata, serialized independently per platform (not via the codec).
struct Minidata {
    std::array<std::uint8_t, 0x79> game{};
    std::array<std::uint8_t, 3> caller_tail{}; // 0x79..0x7B: unwritten caller bytes.
    std::uint8_t seat{}, flag{}, status{2};
};
Minidata sample_minidata() {
    Minidata m;
    for (std::size_t i = 0; i < m.game.size(); ++i) m.game[i] = static_cast<std::uint8_t>(0x30 + (i * 7U) % 0xc0);
    for (std::size_t i = 0; i < 8; ++i) m.game[0x71 + i] = static_cast<std::uint8_t>(0xa1 + i); // Synthetic save ID.
    return m;
}
LobbyBytes minidata(bool psp_form, const Minidata& m) {
    const std::size_t n = psp_form ? 0xA0 : 0xBA;
    LobbyBytes out(2 + n, 0); put16(out, 0, static_cast<unsigned>(n));
    std::copy(m.game.begin(), m.game.end(), out.begin() + 2);
    std::copy(m.caller_tail.begin(), m.caller_tail.end(), out.begin() + 2 + 0x79);
    if (psp_form) out[2 + 0x8C] = m.seat;
    out[2 + (psp_form ? 0x9E : 0xB8)] = m.flag;
    out[2 + (psp_form ? 0x9F : 0xB9)] = m.status;
    return out;
}
Minidata canonical(Minidata m) { m.caller_tail = {}; m.seat = 0; return m; } // Intentional losses.
struct Move {
    std::array<std::uint8_t, 10> position_heading{0x00, 0x20, 0x95, 0x45, 0x00, 0xa0, 0xaa, 0x45, 0x00, 0x40};
    std::uint8_t area{}, state{}, motion{1}, flag{};
    std::array<std::uint8_t, 2> tail{};
};
LobbyBytes payload(const Move& m) {
    LobbyBytes out(m.position_heading.begin(), m.position_heading.end());
    append(out, {m.area, m.state, m.motion, m.flag, m.tail[0], m.tail[1]});
    return out;
}
LobbyBytes message(bool psp_form, std::uint32_t type, std::uint8_t destination, const LobbyBytes& body,
                   std::uint8_t pad = 0) {
    LobbyBytes x{static_cast<std::uint8_t>(type), static_cast<std::uint8_t>(type >> 8U),
                 static_cast<std::uint8_t>(type >> 16U), static_cast<std::uint8_t>(type >> 24U)};
    append(x, identity(psp_form, destination));
    if (psp_form) append(x, {pad, pad});
    append(x, body);
    LobbyBytes out = descriptor(u"AB");
    LobbyBytes length(2, 0); put16(length, 0, static_cast<unsigned>(x.size()));
    append(out, length); append(out, x);
    return out;
}

struct Fixture {
    std::unique_ptr<PeerRegistry> registry{};
    MembershipGeneration generation{};
    Fixture() {
        CHECK(PeerRegistry::create(peer(1), registry) == Status::ok);
        CHECK(registry->begin_membership(generation) == Status::ok);
        CHECK(registry->connect(generation, peer(2)) == Status::ok);
        CHECK(registry->connect(generation, peer(3)) == Status::ok);
    }
    LobbyContext context(LobbyDirection direction, bool hall = true) const {
        LobbyContext c{}; c.direction = direction; c.generation = generation; c.source = peer(2).mac;
        c.experimental_hall = hall; return c;
    }
};
void ok(Fixture& f, LobbyDirection d, const LobbyBytes& in, const LobbyBytes& expected) {
    LobbyBytes out = sentinel;
    const auto r = translate_lobby_record(*f.registry, f.context(d), view(in), out);
    CHECK(r.status == Status::ok && r.records == 1 && r.offset == in.size());
    CHECK(out == expected);
    out = sentinel;
    CHECK(translate_lobby_datagram(*f.registry, f.context(d), view(datagram(in)), out).status == Status::ok);
    CHECK(out == datagram(expected)); // Sequence prefix preserved, never renumbered.
}
// A trailing byte is a malformed record alone but a truncated next record inside a datagram.
void fails(Fixture& f, const LobbyContext& c, const LobbyBytes& in, Status expected,
           Status datagram_expected = Status::ok) {
    if (datagram_expected == Status::ok) datagram_expected = expected;
    LobbyBytes out = sentinel;
    const auto r = translate_lobby_record(*f.registry, c, view(in), out);
    CHECK(r.status == expected && r.records == 0 && out == sentinel);
    CHECK(translate_lobby_datagram(*f.registry, c, view(datagram(in)), out).status == datagram_expected && out == sentinel);
}

LobbyBytes participant(bool psp_form, std::uint16_t key, std::uint8_t destination, const Minidata& m,
                       std::uint16_t status = 0, const std::u16string& name = u"AB") {
    Header h; h.key = key; h.destination = destination; h.status = status;
    LobbyBytes body = descriptor(name); append(body, minidata(psp_form, m));
    return record(psp_form, h, body);
}
LobbyBytes md_record(bool psp_form, const Minidata& m) {
    Header h; h.key = 0x6101; h.repeat = 5; return record(psp_form, h, minidata(psp_form, m));
}
LobbyBytes x_record(bool psp_form, std::uint16_t key, std::uint32_t type, std::uint8_t destination,
                    const LobbyBytes& body, std::uint8_t pad = 0) {
    Header h; h.family = 1; h.key = key; h.destination = destination; h.repeat = 0;
    return record(psp_form, h, message(psp_form, type, destination, body, pad));
}

void disabled_by_default() {
    Fixture f;
    const auto m = sample_minidata();
    for (const auto d : {P2N, N2P}) {
        const bool p = psp(d);
        for (const auto& in : {participant(p, 0x6201, 0, m), participant(p, 0x6202, 3, m), participant(p, 0x6005, 3, m),
                               md_record(p, m), x_record(p, 0x6402, 10, 0, payload(Move{})),
                               x_record(p, 0x6402, 14, 0, LobbyBytes{0}), x_record(p, 0x6404, 15, 3, payload(Move{}))}) {
            fails(f, f.context(d, false), in, Status::unsupported_schema);
            CHECK(inspect_lobby_datagram_layout(d, view(datagram(in))).status == Status::unsupported_schema);
        }
    }
}
void participant_records() {
    Fixture f;
    auto m = sample_minidata(); m.status = 1; m.flag = 0;
    for (const auto& [key, dest] : {std::pair<std::uint16_t, std::uint8_t>{0x6201, 0}, {0x6202, 3}, {0x6005, 3}}) {
        const auto p = participant(true, key, dest, m), n = participant(false, key, dest, m);
        CHECK(p.size() == 202 && n.size() == 238);                  // Datagrams 206 / 242.
        CHECK(datagram(p).size() == 206 && datagram(n).size() == 242);
        ok(f, P2N, p, n); ok(f, N2P, n, p);
    }
    // Accepted / hall-full responses: 0x6202 only.
    ok(f, P2N, participant(true, 0x6202, 3, m, 0x8072), participant(false, 0x6202, 3, m, 0x8072));
    fails(f, f.context(P2N), participant(true, 0x6202, 3, m, 0x8003), Status::malformed_record);
    fails(f, f.context(P2N), participant(true, 0x6201, 0, m, 0x8072), Status::malformed_record);
    // Broadcast vs unicast.
    fails(f, f.context(P2N), participant(true, 0x6201, 3, m), Status::malformed_record);
    fails(f, f.context(N2P), participant(false, 0x6202, 0, m), Status::malformed_record);
    // Unknown destination identity.
    auto unknown = participant(true, 0x6005, 3, m);
    const auto unknown_mac = peer(4).mac;
    std::copy(unknown_mac.begin(), unknown_mac.end(), unknown.begin() + 10);
    fails(f, f.context(P2N), unknown, Status::missing_membership);
    // Repeat byte, sentinel, descriptor and minidata length checks.
    auto bad = participant(true, 0x6201, 0, m); bad[16] = 0; fails(f, f.context(P2N), bad, Status::malformed_record);
    bad = participant(true, 0x6201, 0, m); bad[19] = 0; fails(f, f.context(P2N), bad, Status::malformed_record);
    bad = participant(true, 0x6201, 0, m); put16(bad, 20, 17); fails(f, f.context(P2N), bad, Status::malformed_record);
    bad = participant(true, 0x6201, 0, m); put16(bad, 40, 0xBA); fails(f, f.context(P2N), bad, Status::malformed_record);
    bad = participant(true, 0x6201, 0, m); bad.pop_back(); fails(f, f.context(P2N), bad, Status::truncated);
    bad = participant(true, 0x6201, 0, m); bad.push_back(0); fails(f, f.context(P2N), bad, Status::malformed_record, Status::truncated);
    bad = participant(false, 0x6201, 0, m); put16(bad, 4, 182); fails(f, f.context(N2P), bad, Status::malformed_record);
}
void hunter_names() {
    Fixture f;
    const auto m = sample_minidata();
    ok(f, P2N, participant(true, 0x6201, 0, m, 0, u"ABCDEFGH"), participant(false, 0x6201, 0, m, 0, u"ABCDEFGH"));
    // Nine units without NUL: rejected both directions.
    fails(f, f.context(P2N), participant(true, 0x6201, 0, m, 0, u"ABCDEFGHI"), Status::malformed_record);
    fails(f, f.context(N2P), participant(false, 0x6201, 0, m, 0, u"ABCDEFGHI"), Status::malformed_record);
    // Outside printable ASCII: accepted toward native (UTF-16), rejected toward PSP, never substituted.
    const std::u16string accented{u'A', char16_t{0x00e9}};
    ok(f, P2N, participant(true, 0x6201, 0, m, 0, accented), participant(false, 0x6201, 0, m, 0, accented));
    fails(f, f.context(N2P), participant(false, 0x6201, 0, m, 0, accented), Status::malformed_record);
    fails(f, f.context(N2P), participant(false, 0x6201, 0, m, 0, std::u16string{u'A', char16_t{0x1f}}), Status::malformed_record);
    // UTF-16 well-formedness toward native: valid pair kept; lone/unpaired surrogates rejected.
    const std::u16string pair{u'A', char16_t{0xd83d}, char16_t{0xde00}};
    ok(f, P2N, participant(true, 0x6201, 0, m, 0, pair), participant(false, 0x6201, 0, m, 0, pair));
    for (const auto& bad : {std::u16string{char16_t{0xde00}, u'A'}, std::u16string{u'A', char16_t{0xd83d}},
                            std::u16string{char16_t{0xd83d}, u'B'}, std::u16string{char16_t{0xd83d}, char16_t{0xd83d}, char16_t{0xde00}},
                            std::u16string{u'A', u'B', u'C', u'D', u'E', u'F', u'G', char16_t{0xd83d}, char16_t{0xde00}}}) {
        fails(f, f.context(P2N), participant(true, 0x6201, 0, m, 0, bad), Status::malformed_record);
    }
    // Surrogates are outside printable ASCII toward PSP.
    fails(f, f.context(N2P), participant(false, 0x6201, 0, m, 0, pair), Status::malformed_record);
}
void minidata_rules() {
    Fixture f;
    auto m = sample_minidata();
    for (const std::uint8_t status : std::initializer_list<std::uint8_t>{0, 1, 2, 3, 4, 5}) {
        m.status = status;
        ok(f, P2N, md_record(true, m), md_record(false, m));
        ok(f, N2P, md_record(false, m), md_record(true, m));
    }
    m.status = 6;
    fails(f, f.context(P2N), md_record(true, m), Status::malformed_record);
    fails(f, f.context(N2P), md_record(false, m), Status::malformed_record);
    m.status = 2;
    // Seat claim dropped toward native; synthesized 0 toward PSP. Caller tail zero-filled.
    auto lossy = m; lossy.seat = 4; lossy.caller_tail = {0x11, 0x22, 0x33}; lossy.flag = 1;
    ok(f, P2N, md_record(true, lossy), md_record(false, canonical(lossy)));
    LobbyBytes native, back;
    CHECK(translate_lobby_record(*f.registry, f.context(P2N), view(md_record(true, lossy)), native).status == Status::ok);
    CHECK(translate_lobby_record(*f.registry, f.context(N2P), view(native), back).status == Status::ok);
    CHECK(back == md_record(true, canonical(lossy)) && back != md_record(true, lossy));
    CHECK(std::equal(back.begin() + 22 + 0x71, back.begin() + 22 + 0x79, m.game.begin() + 0x71)); // Save ID kept.
    // Unknown nonzero gap bytes are rejected, not copied or dropped.
    auto gap = md_record(true, m); gap[22 + 0x80] = 1; fails(f, f.context(P2N), gap, Status::malformed_record);
    gap = md_record(false, m); gap[32 + 0x8C] = 1; fails(f, f.context(N2P), gap, Status::malformed_record);
    gap = md_record(false, m); gap[32 + 0xB7] = 1; fails(f, f.context(N2P), gap, Status::malformed_record);
    // Embedded participant minidata uses the same routine.
    ok(f, P2N, participant(true, 0x6201, 0, lossy), participant(false, 0x6201, 0, canonical(lossy)));
}
void movement_messages() {
    Fixture f;
    Move residue; residue.area = 0x0b; residue.flag = 0x97; residue.tail = {0x55, 0x66};
    Move clean = residue; clean.area = 0; clean.flag = 0; clean.tail = {};
    // Type 10: 0xA, 0xD, 0xE, 0xF zero-filled both directions; PSP pad dropped.
    ok(f, P2N, x_record(true, 0x6402, 10, 0, payload(residue), 0x77), x_record(false, 0x6402, 10, 0, payload(clean)));
    ok(f, N2P, x_record(false, 0x6402, 10, 0, payload(residue)), x_record(true, 0x6402, 10, 0, payload(clean)));
    CHECK(datagram(x_record(true, 0x6402, 10, 0, payload(clean))).size() == 74);
    CHECK(datagram(x_record(false, 0x6402, 10, 0, payload(clean))).size() == 92);
    // Type 14: one residue byte zero-filled; 59 <-> 77 bytes.
    ok(f, P2N, x_record(true, 0x6402, 14, 0, LobbyBytes{0x2a}), x_record(false, 0x6402, 14, 0, LobbyBytes{0}));
    ok(f, N2P, x_record(false, 0x6402, 14, 0, LobbyBytes{0x2a}), x_record(true, 0x6402, 14, 0, LobbyBytes{0}));
    CHECK(datagram(x_record(true, 0x6402, 14, 0, LobbyBytes{0})).size() == 59);
    CHECK(datagram(x_record(false, 0x6402, 14, 0, LobbyBytes{0})).size() == 77);
    // Type 15 unicast reply: area 0xA and flag 0xD kept, 0xE..0xF zeroed.
    Move reply = residue; Move reply_out = residue; reply_out.tail = {};
    ok(f, P2N, x_record(true, 0x6404, 15, 3, payload(reply)), x_record(false, 0x6404, 15, 3, payload(reply_out)));
    ok(f, N2P, x_record(false, 0x6404, 15, 3, payload(reply)), x_record(true, 0x6404, 15, 3, payload(reply_out)));
    // Non-finite X/Z rejected in both directions for types 10 and 15; finite extremes kept exactly.
    const std::array<std::array<std::uint8_t, 4>, 4> non_finite{{{0, 0, 0x80, 0x7f}, {0, 0, 0x80, 0xff},
                                                                 {0, 0, 0xc0, 0x7f}, {1, 0, 0x80, 0x7f}}};
    for (const auto& value : non_finite) {
        for (const std::size_t at : {std::size_t{0}, std::size_t{4}}) {
            Move bad = clean; std::copy(value.begin(), value.end(), bad.position_heading.begin() + static_cast<long>(at));
            fails(f, f.context(P2N), x_record(true, 0x6402, 10, 0, payload(bad)), Status::malformed_record);
            fails(f, f.context(N2P), x_record(false, 0x6402, 10, 0, payload(bad)), Status::malformed_record);
            fails(f, f.context(P2N), x_record(true, 0x6404, 15, 3, payload(bad)), Status::malformed_record);
            fails(f, f.context(N2P), x_record(false, 0x6404, 15, 3, payload(bad)), Status::malformed_record);
        }
    }
    Move extreme = clean;
    const std::array<std::uint8_t, 8> finite_edges{0xff, 0xff, 0x7f, 0xff, 0x01, 0, 0, 0x80}; // -FLT_MAX, -denormal.
    std::copy(finite_edges.begin(), finite_edges.end(), extreme.position_heading.begin());
    ok(f, P2N, x_record(true, 0x6402, 10, 0, payload(extreme)), x_record(false, 0x6402, 10, 0, payload(extreme)));
    // Variants are individually authorized.
    fails(f, f.context(P2N), x_record(true, 0x6402, 15, 0, payload(clean)), Status::unsupported_schema);
    fails(f, f.context(P2N), x_record(true, 0x6404, 10, 3, payload(clean)), Status::unsupported_schema);
    fails(f, f.context(P2N), x_record(true, 0x6402, 3, 0, LobbyBytes(12, 0)), Status::malformed_record); // Type-3 size.
    fails(f, f.context(P2N), x_record(true, 0x6402, 2, 0, LobbyBytes(0x2f0, 0)), Status::too_large);     // Guild card.
    fails(f, f.context(P2N), x_record(true, 0x6404, 16, 3, LobbyBytes(0x2f0, 0)), Status::too_large);
    // Broadcast/unicast and nested destination consistency.
    fails(f, f.context(P2N), x_record(true, 0x6402, 10, 3, payload(clean)), Status::malformed_record);
    fails(f, f.context(N2P), x_record(false, 0x6404, 15, 0, payload(clean)), Status::malformed_record);
    auto mismatch = x_record(true, 0x6404, 15, 3, payload(clean));
    mismatch[20 + 20 + 2 + 4 + 5] = 2; // Nested MAC differs from outer destination.
    fails(f, f.context(P2N), mismatch, Status::malformed_record);
    auto length = x_record(true, 0x6402, 10, 0, payload(clean)); put16(length, 40, 27);
    fails(f, f.context(P2N), length, Status::malformed_record);
}
void directed_state_request() {
    Fixture f;
    for(auto d:{P2N,N2P}) {
        const bool p=psp(d);
        const auto request=x_record(p,0x6404,14,3,LobbyBytes{0xa5});
        const auto expected=x_record(!p,0x6404,14,3,LobbyBytes{0});
        CHECK(datagram(request).size()==(p?59:77)); ok(f,d,request,expected);
        fails(f,f.context(d,false),request,Status::unsupported_schema);
        fails(f,f.context(d),x_record(p,0x6404,14,0,LobbyBytes{0}),Status::malformed_record);
        fails(f,f.context(d),x_record(p,0x6404,15,3,LobbyBytes{0}),Status::unsupported_schema);
        fails(f,f.context(d),x_record(p,0x6404,14,3,payload(Move{})),Status::unsupported_schema);
        auto mismatch=request; mismatch[(p?20:30)+20+2+4]^=1;
        fails(f,f.context(d),mismatch,Status::malformed_record);
        auto bad_length=request; put16(bad_length,(p?20:30)+20,0);
        fails(f,f.context(d),bad_length,Status::malformed_record);
        fails(f,f.context(d),x_record(p,0x6404,14,3,LobbyBytes{}),Status::malformed_record);
    }
}
void atomicity_and_context() {
    Fixture f;
    const auto m = sample_minidata();
    // Mixed datagram: supported 0x6003 + hall record + unsupported guild card: all-or-nothing.
    Header poll; poll.key = 0x6003; poll.repeat = 2;
    auto mixed = datagram(record(true, poll, {}));
    append(mixed, md_record(true, m));
    LobbyBytes out;
    CHECK(translate_lobby_datagram(*f.registry, f.context(P2N), view(mixed), out).status == Status::ok);
    auto expected = datagram(record(false, poll, {})); append(expected, md_record(false, m));
    CHECK(out == expected);
    Header unsupported; unsupported.family = 1; unsupported.key = 0x6701; unsupported.kind = 1; unsupported.repeat = 5;
    append(mixed, record(true, unsupported, LobbyBytes{0, 1, 2}));
    out = sentinel;
    CHECK(translate_lobby_datagram(*f.registry, f.context(P2N), view(mixed), out).status == Status::unsupported_schema);
    CHECK(out == sentinel);
    // Stale generation and local/unknown sources reuse existing context checks.
    auto stale = f.context(P2N); stale.generation = f.generation + 1;
    fails(f, stale, md_record(true, m), Status::stale_generation);
    auto local = f.context(P2N); local.source = peer(1).mac;
    fails(f, local, md_record(true, m), Status::local_identity);
    auto missing = f.context(P2N); missing.source = peer(5).mac;
    fails(f, missing, md_record(true, m), Status::missing_membership);
    // Synthetic stream: capability is part of the stream policy.
    SyntheticLobbyRecordStream stream(*f.registry);
    const auto rec = md_record(true, m);
    CHECK(stream.feed(f.context(P2N), {rec.data(), 30}, out).status == Status::ok && out.empty());
    CHECK(stream.feed(f.context(P2N, false), {rec.data() + 30, rec.size() - 30}, out).status == Status::invalid_state);
    stream.reset();
    CHECK(stream.feed(f.context(P2N), {rec.data(), 30}, out).status == Status::ok);
    CHECK(stream.feed(f.context(P2N), {rec.data() + 30, rec.size() - 30}, out).status == Status::ok);
    CHECK(out == md_record(false, m));
    // Departure of the source peer invalidates later records.
    CHECK(f.registry->remove(f.generation, peer(2).mac) == Status::ok);
    fails(f, f.context(P2N), md_record(true, m), Status::missing_membership);
}
void suite() {
    directed_state_request();
    disabled_by_default();
    participant_records();
    hunter_names();
    minidata_rules();
    movement_messages();
    atomicity_and_context();
}
} // namespace

int main() { return test::run("mhnet.hall_codec", suite); }

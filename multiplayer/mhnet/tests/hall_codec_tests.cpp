// Stage 4B.5 experimental minimum Gathering Hall codec tests. Synthetic fixtures only:
// layouts follow STAGE4B_LOBBY_SCHEMAS.md; no captured payload, real name, save ID or device id.
#include "mhnet/lobby_codec.hpp"
#include "mhnet/identity.hpp"
#include "mhnet/native_lobby.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <array>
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
    std::uint8_t seat{}, flag{}, status{2}, room_byte{}, room_owner{};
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
    out[2 + (psp_form ? 0x93 : 0xA3)] = m.room_byte;
    if (m.room_owner) {
        const auto owner = identity(psp_form, m.room_owner);
        std::copy(owner.begin(), owner.end(), out.begin() + 2 + (psp_form ? 0x98 : 0xA8));
    }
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

void quest_maintenance() {
    Fixture f;
    // Each platform can host (6001) or acknowledge as a member (6002).
    for (const auto key : {0x6001, 0x6002}) {
        for (const auto dest : {2, 3}) {
            Header h; h.key = static_cast<std::uint16_t>(key); h.destination = static_cast<std::uint8_t>(dest);
            const auto p = record(true, h, {}), n = record(false, h, {});
            ok(f, P2N, p, n); ok(f, N2P, n, p);
            for (const auto d : {P2N, N2P}) {
                fails(f, f.context(d), record(psp(d), h, {0}), Status::malformed_record);
                auto bad = record(psp(d), h, {}); bad.back() = 0;
                fails(f, f.context(d), bad, Status::malformed_record);
                h.destination = 4;
                fails(f, f.context(d), record(psp(d), h, {}), Status::missing_membership);
                h.destination = static_cast<std::uint8_t>(dest);
            }
        }
    }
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
    // PSP 0x7C..0x9D is fully assigned (offer, seat, room); native 0x7C..0x81 and 0x92 stay unknown.
    for (const std::size_t at : {0x7CU, 0x81U, 0x92U}) {
        auto gap = md_record(false, m); gap[32 + at] = 1; fails(f, f.context(N2P), gap, Status::malformed_record);
    }
    // Embedded participant minidata uses the same routine.
    ok(f, P2N, participant(true, 0x6201, 0, lossy), participant(false, 0x6201, 0, canonical(lossy)));
}
void quest_minidata_transitions() {
    Fixture f;
    auto m = sample_minidata();
    // Actual create/enter-room callbacks set status 3, host flag 1/0, the room
    // byte and owner before resending B. Exit-room returns to 2 with flag 0;
    // its producer retains the last room reference, so do not invent clearing.
    for (unsigned phase = 0; phase < 4; ++phase) {
        m.status = phase == 0 || phase == 3 ? 2 : 3;
        m.flag = phase == 1 ? 1 : 0;
        m.room_owner = phase ? 1 : 0; m.room_byte = phase ? 4 : 0;
        for (bool form : {true, false}) {
            const auto direction = form ? P2N : N2P;
            const auto input = md_record(form, m), expected = md_record(!form, m);
            CHECK(datagram(input).size() == (form ? 186U : 222U));
            ok(f, direction, input, expected);
            ok(f, direction, participant(form, 0x6201, 0, m), participant(!form, 0x6201, 0, m));
            auto bad = input;
            const auto offset = (form ? 22U : 32U) + (form ? 0x98U : 0xA8U);
            const auto broadcast = identity(form, 0);
            std::copy(broadcast.begin(), broadcast.end(), bad.begin() + offset);
            fails(f, f.context(direction), bad, Status::malformed_record);
            const auto unknown = identity(form, 9);
            std::copy(unknown.begin(), unknown.end(), bad.begin() + offset);
            fails(f, f.context(direction), bad, Status::missing_membership);
            if (!form) { bad = input; bad[32U + 0x92U] = 1; fails(f, f.context(direction), bad, Status::malformed_record); }
        }
    }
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
    // Guild Card (stage 4D.3E.2C): PSP-layout chunk records are carried verbatim; index <= 5.
    ok(f, P2N, x_record(true, 0x6402, 2, 0, LobbyBytes(0x2f0, 0)), x_record(false, 0x6402, 2, 0, LobbyBytes(0x2f0, 0)));
    ok(f, P2N, x_record(true, 0x6404, 16, 3, LobbyBytes(0x2f0, 0)), x_record(false, 0x6404, 16, 3, LobbyBytes(0x2f0, 0)));
    LobbyBytes late(0x2f0, 0); late[0x2ec] = 6;
    fails(f, f.context(P2N), x_record(true, 0x6404, 16, 3, late), Status::malformed_record);
    fails(f, f.context(P2N), x_record(true, 0x6404, 16, 3, LobbyBytes(0x2f4, 0)), Status::too_large);
    // Broadcast/unicast and nested destination consistency.
    fails(f, f.context(P2N), x_record(true, 0x6402, 10, 3, payload(clean)), Status::malformed_record);
    fails(f, f.context(N2P), x_record(false, 0x6404, 15, 0, payload(clean)), Status::malformed_record);
    auto mismatch = x_record(true, 0x6404, 15, 3, payload(clean));
    mismatch[20 + 20 + 2 + 4 + 5] = 2; // Nested MAC differs from outer destination.
    fails(f, f.context(P2N), mismatch, Status::malformed_record);
    auto length = x_record(true, 0x6402, 10, 0, payload(clean)); put16(length, 40, 27);
    fails(f, f.context(P2N), length, Status::malformed_record);
}
void target_pose_messages() {
    Fixture f;
    for (const auto flag : {0, 1}) {
        Move pose; pose.area = 0x7f; pose.flag = static_cast<std::uint8_t>(flag);
        pose.state = 6; pose.motion = 15; pose.tail = {0x55, 0x66};
        pose.position_heading[8] = 0x34; pose.position_heading[9] = 0xab;
        Move expected = pose; expected.area = 0; expected.tail = {};
        for (const auto d : {P2N, N2P}) {
            const auto input = x_record(psp(d), 0x6402, 9, 0, payload(pose));
            ok(f, d, input, x_record(!psp(d), 0x6402, 9, 0, payload(expected)));
            fails(f, f.context(d), x_record(psp(d), 0x6404, 9, 3, payload(pose)), Status::unsupported_schema);
            fails(f, f.context(d), x_record(psp(d), 0x6402, 9, 3, payload(pose)), Status::malformed_record);
            for (const auto offset : {0U, 4U}) {
                Move bad = pose;
                const LobbyBytes nan{0, 0, 0xc0, 0x7f};
                std::copy(nan.begin(), nan.end(), bad.position_heading.begin() + offset);
                fails(f, f.context(d), x_record(psp(d), 0x6402, 9, 0, payload(bad)), Status::malformed_record);
            }
            fails(f, f.context(d), x_record(psp(d), 0x6402, 9, 0, LobbyBytes(15)), Status::malformed_record);
            fails(f, f.context(d), x_record(psp(d), 0x6402, 20, 0, LobbyBytes{0}), Status::unsupported_schema);
            auto mismatch = input; mismatch[psp(d) ? 46 : 56] ^= 1;
            fails(f, f.context(d), mismatch, Status::malformed_record);
        }
    }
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
    Header unsupported; unsupported.family = 1; unsupported.key = 0x6705; unsupported.kind = 2; unsupported.repeat = 5;
    append(mixed, record(true, unsupported, LobbyBytes{1}));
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
// Quest fixtures are assembled independently in the two wire layouts.
LobbyBytes quest_identity(bool form, unsigned id) {
    LobbyBytes out(2, 0); put16(out, 0, form ? 8 : 16);
    append(out, identity(form, static_cast<std::uint8_t>(id)));
    if (form) append(out, {0, 0});
    return out;
}
LobbyBytes quest_record(bool form, unsigned key, unsigned kind, unsigned dest, const LobbyBytes& body,
                        unsigned status = 0) {
    Header h; h.family = 1; h.key = static_cast<std::uint16_t>(key); h.kind = static_cast<std::uint8_t>(kind);
    h.repeat = (key == 0x6603 || key == 0x6604 || key == 0x6605) ? 5 : 0;
    h.destination = static_cast<std::uint8_t>(dest); h.status = static_cast<std::uint16_t>(status);
    return record(form, h, body);
}
LobbyBytes quest_ad(bool form, unsigned key = 0x6606, unsigned owner = 2) {
    auto body = quest_identity(form, owner);
    append(body, {0, 66});
    LobbyBytes text(66, 0); text[0] = 'Q'; text[1] = 0; append(body, text);
    append(body, {0, 0, 0x27, 0x11, 0, 1, 4, 0x12, 0x34, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88});
    return quest_record(form, key, 0x10, key == 0x6606 ? 0 : 1, body);
}
LobbyBytes quest_join(bool form, bool password = false) {
    LobbyBytes body{0x12, 0x34};
    if (password) append(body, descriptor(u"1234")); else append(body, {0, 0});
    append(body, descriptor(u"AB")); append(body, minidata(form, canonical(sample_minidata())));
    return quest_record(form, 0x6603, 1, 1, body);
}
LobbyBytes quest_member(bool form, unsigned id, bool flag = false) {
    auto body = quest_identity(form, id); append(body, descriptor(u"AB"));
    append(body, minidata(form, canonical(sample_minidata())));
    if (flag) body.push_back(0xa5);
    return body;
}
LobbyBytes quest_roster(bool form, std::initializer_list<unsigned> ids = {2, 1}) {
    LobbyBytes body{static_cast<std::uint8_t>(ids.size())};
    for (auto id : ids) append(body, quest_member(form, id, true));
    return quest_record(form, 0x6605, 2, 1, body);
}
void quest_workflow() {
    Fixture f;
    for (const auto d : {P2N, N2P}) {
        const bool form = psp(d);
        std::vector<std::pair<LobbyBytes, LobbyBytes>> cases;
        for (unsigned key : {0x6602U, 0x6606U}) cases.push_back({quest_ad(form, key), quest_ad(!form, key)});
        for (bool password : {false, true}) cases.push_back({quest_join(form, password), quest_join(!form, password)});
        cases.push_back({quest_roster(form), quest_roster(!form)});
        cases.push_back({quest_roster(form, {2, 3, 1}), quest_roster(!form, {2, 3, 1})});
        cases.push_back({quest_record(form, 0x6608, 0x10, 0, quest_member(form, 3)), quest_record(!form, 0x6608, 0x10, 0, quest_member(!form, 3))});
        cases.push_back({quest_record(form, 0x6604, 1, 1, {0x12, 0x34}), quest_record(!form, 0x6604, 1, 1, {0x12, 0x34})});
        cases.push_back({quest_record(form, 0x6602, 0x10, 1, {}, 0x8000), quest_record(!form, 0x6602, 0x10, 1, {}, 0x8000)});
        cases.push_back({quest_record(form, 0x6605, 2, 1, {}, 0x8014), quest_record(!form, 0x6605, 2, 1, {}, 0x8014)});
        // Existing control/identity grammars required for discovery, join result, cancellation.
        for (const auto key : {0x6601U, 0x6603U, 0x6604U, 0x6605U}) {
            const auto kind = key == 0x6603 || key == 0x6604 ? 2U : key == 0x6605 ? 1U : 0x10U;
            cases.push_back({quest_record(form, key, kind, key == 0x6601 ? 0 : 1, {}), quest_record(!form, key, kind, key == 0x6601 ? 0 : 1, {})});
        }
        cases.push_back({quest_record(form, 0x6507, 0x10, 0, quest_identity(form, 2)), quest_record(!form, 0x6507, 0x10, 0, quest_identity(!form, 2))});
        auto changed = quest_identity(form, 2); append(changed, quest_identity(form, 3));
        auto changed_other = quest_identity(!form, 2); append(changed_other, quest_identity(!form, 3));
        cases.push_back({quest_record(form, 0x6609, 0x10, 0, changed), quest_record(!form, 0x6609, 0x10, 0, changed_other)});
        auto n = quest_identity(form, 2); n.push_back(2);
        auto other = quest_identity(!form, 2); other.push_back(2);
        cases.push_back({quest_record(form, 0x660b, 0x10, 0, n), quest_record(!form, 0x660b, 0x10, 0, other)});
        for (const auto& pair : cases) {
            ok(f, d, pair.first, pair.second);
            if (!form) {
                const auto packet = datagram(pair.first);
                CHECK(native::outbound_lobby_eligible(packet.data(), packet.size()));
            }
        }
        for (std::size_t i = 0; i < 10; ++i) fails(f, f.context(d, false), cases[i].first, Status::unsupported_schema);
        const auto ad = quest_ad(form);
        fails(f, f.context(d, false), ad, Status::unsupported_schema);
        const std::size_t sh = form ? 20U : 30U, iw = form ? 10U : 18U;
        auto bad = ad; bad[sh] = 1; fails(f, f.context(d), bad, Status::malformed_record);
        bad = quest_ad(form, 0x6606, 3); fails(f, f.context(d), bad, Status::malformed_record);
        bad = ad; put16(bad, sh + iw, 65); fails(f, f.context(d), bad, Status::malformed_record);
        for (const auto field : {4U, 5U, 6U}) {
            bad = ad; bad[sh + iw + 68 + field] = 5; fails(f, f.context(d), bad, Status::malformed_record);
        }
        bad = ad; bad[sh - 4] = 5; fails(f, f.context(d), bad, Status::malformed_record);
        bad = ad; bad[8] = 0x80; fails(f, f.context(d), bad, Status::malformed_record);
        bad = quest_join(form); put16(bad, sh + 2, 18); fails(f, f.context(d), bad, Status::malformed_record);
        bad = quest_join(form); put16(bad, sh + 4, 17); fails(f, f.context(d), bad, Status::malformed_record);
        // Native 0x7C stays unknown; PSP 0x7C is now the Felyne offer token (section 29).
        if (!form) { bad = quest_join(form); bad[sh + 4 + 20 + 2 + 0x7c] = 1; fails(f, f.context(d), bad, Status::malformed_record); }
        bad = quest_roster(form); bad[8] = 0x80; fails(f, f.context(d), bad, Status::malformed_record);
        bad = quest_roster(form, {2, 2}); fails(f, f.context(d), bad, Status::malformed_record);
        bad = quest_roster(form, {3, 1}); fails(f, f.context(d), bad, Status::malformed_record);
        // Original native/PSP constructor row20 uses repeat5, including a one-member reply.
        ok(f, d, quest_roster(form, {2}), quest_roster(!form, {2}));
        bad = quest_roster(form, {2}); bad[sh - 4] = 0;
        fails(f, f.context(d), bad, Status::malformed_record);
        // Outer sendUDPALL is not permission to broadcast the inner roster response.
        bad = quest_roster(form, {2});
        const auto broadcast = identity(form, 0);
        std::copy(broadcast.begin(), broadcast.end(), bad.begin() + 10);
        fails(f, f.context(d), bad, Status::malformed_record);
        bad = quest_roster(form); bad[sh] = 4; fails(f, f.context(d), bad, Status::malformed_record);
        // Stage 4E.2: three- and four-person rosters translate at their exact original sizes
        // (6605 = 1 + count x 193 PSP / 227 native: four entries are 773 / 909 bytes).
        CHECK(f.registry->connect(f.generation, peer(4)) == Status::ok);
        ok(f, d, quest_roster(form, {2, 3, 1}), quest_roster(!form, {2, 3, 1}));
        ok(f, d, quest_roster(form, {2, 3, 1, 4}), quest_roster(!form, {2, 3, 1, 4}));
        ok(f, d, quest_roster(form, {4, 1, 3, 2}), quest_roster(!form, {4, 1, 3, 2}));   // emitted order kept
        CHECK(quest_roster(form, {2, 3, 1, 4}).size() == (form ? 20U + 773 : 30U + 909));
        if (!form) { const auto p = datagram(quest_roster(form, {2, 3, 1, 4})); CHECK(native::outbound_lobby_eligible(p.data(), p.size())); }
        bad = quest_roster(form, {2, 3, 1, 2}); fails(f, f.context(d), bad, Status::malformed_record);   // duplicate
        // Only the exact four-entry size passes the cap: one extra byte, or a fifth entry, does not.
        bad = quest_roster(form, {2, 3, 1, 4}); bad.push_back(0); put16(bad, 4, static_cast<std::uint16_t>(bad.size() - sh));
        fails(f, f.context(d), bad, Status::too_large);
        bad = quest_roster(form, {2, 3, 1, 4}); bad.pop_back(); put16(bad, 4, static_cast<std::uint16_t>(bad.size() - sh));
        fails(f, f.context(d), bad, Status::too_large);
        bad = quest_roster(form, {2, 3, 1, 4, 2}); fails(f, f.context(d), bad, Status::too_large);
        fails(f, f.context(d, false), quest_roster(form, {2, 3, 1, 4}), Status::too_large);          // capability gate
        CHECK(f.registry->remove(f.generation, peer(4).mac) == Status::ok);
        CHECK(f.registry->release_retiring(f.generation, peer(4).mac) == Status::ok);
        for (const auto& packet : {ad, quest_join(form), quest_roster(form)}) {
            for (std::size_t nbytes = 0; nbytes < packet.size(); ++nbytes) {
                LobbyBytes out = sentinel;
                CHECK(translate_lobby_record(*f.registry, f.context(d), {packet.data(), nbytes}, out).status != Status::ok);
                CHECK(out == sentinel);
            }
            bad = packet; bad.push_back(0);
            fails(f, f.context(d), bad, Status::malformed_record, Status::truncated);
        }
        // A supported advertisement must not make a following opaque X body eligible.
        auto batch = datagram(ad); append(batch, x_record(form, 0x6402, 2, 0, LobbyBytes(16)));
        LobbyBytes out = sentinel;
        CHECK(translate_lobby_datagram(*f.registry, f.context(d), view(batch), out).status == Status::unsupported_schema && out == sentinel);
        if (!form) CHECK(!native::outbound_lobby_eligible(batch.data(), batch.size()));
        CHECK(f.registry->remove(f.generation, peer(3).mac) == Status::ok);
        fails(f, f.context(d), quest_ad(form, 0x6606, 3), Status::missing_membership);
        CHECK(f.registry->release_retiring(f.generation, peer(3).mac) == Status::ok);
        CHECK(f.registry->connect(f.generation, peer(3)) == Status::ok);
        // Fragmented record sizing uses the same quest table.
        SyntheticLobbyRecordStream stream(*f.registry); out = sentinel;
        CHECK(stream.feed(f.context(d), {ad.data(), sh}, out).status == Status::ok && out.empty());
        CHECK(stream.feed(f.context(d), {ad.data() + sh, ad.size() - sh}, out).status == Status::ok);
        CHECK(out == quest_ad(!form));
    }
}
void departure_workflow() {
    // Stage 4D.2B: readiness, start/acknowledgment, exclusion, ready count and the two-hunter
    // indexed roster. Host->member and member->host halves are exercised in both directions,
    // which covers PSP host / native member and native host / PSP member.
    const auto rec = [](bool form, unsigned key, unsigned kind, unsigned repeat, unsigned dest,
                        const LobbyBytes& body, unsigned status = 0) {
        Header h; h.family = 1; h.key = static_cast<std::uint16_t>(key); h.kind = static_cast<std::uint8_t>(kind);
        h.repeat = static_cast<std::uint8_t>(repeat); h.destination = static_cast<std::uint8_t>(dest);
        h.status = static_cast<std::uint16_t>(status); return record(form, h, body);
    };
    const auto entry = [](bool form, unsigned index, unsigned id) {
        LobbyBytes out{static_cast<std::uint8_t>(index)};
        append(out, quest_identity(form, id)); append(out, descriptor(u"AB"));
        append(out, minidata(form, canonical(sample_minidata())));
        return out;
    };
    const auto roster = [&](bool form, unsigned local, std::initializer_list<unsigned> ids, unsigned dest = 1) {
        LobbyBytes body{static_cast<std::uint8_t>(local), static_cast<std::uint8_t>(ids.size())};
        unsigned index = 0;
        for (auto id : ids) append(body, entry(form, index++, id));
        return rec(form, 0x6704, 0x10, 0, dest, body);
    };
    Fixture f;
    for (const auto d : {P2N, N2P}) {
        const bool form = psp(d);
        const std::size_t sh = form ? 20U : 30U;
        std::vector<std::pair<LobbyBytes, LobbyBytes>> cases;
        for (unsigned flag : {1U, 0U}) // ready and cancel-ready use the same request
            cases.push_back({rec(form, 0x6701, 1, 5, 1, {0x12, 0x34, static_cast<std::uint8_t>(flag)}),
                             rec(!form, 0x6701, 1, 5, 1, {0x12, 0x34, static_cast<std::uint8_t>(flag)})});
        for (unsigned status : {0U, 0x8033U}) // game-owned result, including a refusal
            cases.push_back({rec(form, 0x6701, 2, 5, 1, {}, status), rec(!form, 0x6701, 2, 5, 1, {}, status)});
        cases.push_back({rec(form, 0x6706, 0x10, 0, 0, {2}), rec(!form, 0x6706, 0x10, 0, 0, {2})});
        cases.push_back({rec(form, 0x6706, 0x10, 0, 0, {0}), rec(!form, 0x6706, 0x10, 0, 0, {0})});
        cases.push_back({rec(form, 0x6702, 0x10, 5, 1, {0x12, 0x34}), rec(!form, 0x6702, 0x10, 5, 1, {0x12, 0x34})});
        cases.push_back({rec(form, 0x6703, 0x10, 5, 1, {}), rec(!form, 0x6703, 0x10, 5, 1, {})});
        cases.push_back({rec(form, 0x6707, 0x10, 2, 1, {0x12, 0x34}), rec(!form, 0x6707, 0x10, 2, 1, {0x12, 0x34})});
        cases.push_back({rec(form, 0x6708, 0x10, 2, 0, {}), rec(!form, 0x6708, 0x10, 2, 0, {})});
        // Host (peer 2) at either position; the recipient's own record carries the local index.
        cases.push_back({roster(form, 1, {2, 1}), roster(!form, 1, {2, 1})});
        cases.push_back({roster(form, 0, {1, 2}), roster(!form, 0, {1, 2})});
        for (const auto& pair : cases) {
            ok(f, d, pair.first, pair.second);
            if (!form) {
                const auto packet = datagram(pair.first);
                CHECK(native::outbound_lobby_eligible(packet.data(), packet.size()));
            }
        }
        CHECK(datagram(roster(form, 1, {2, 1})).size() == (form ? 4U + 20 + 388 : 4U + 30 + 456));
        // The new bodies stay behind the experimental capability.
        for (std::size_t i : {0U, 4U, 6U, 8U, 10U}) fails(f, f.context(d, false), cases[i].first, Status::unsupported_schema);
        // Malformed readiness/departure bodies, headers and destinations.
        const auto bad = [&](const LobbyBytes& in, Status expected) { fails(f, f.context(d), in, expected); };
        bad(rec(form, 0x6701, 1, 5, 1, {0x12, 0x34, 2}), Status::malformed_record);    // flag not 0/1
        bad(rec(form, 0x6701, 1, 5, 1, {0x12, 0x34}), Status::malformed_record);       // short
        bad(rec(form, 0x6701, 1, 0, 1, {0x12, 0x34, 1}), Status::malformed_record);    // repeat
        bad(rec(form, 0x6701, 1, 5, 1, {0x12, 0x34, 1}, 1), Status::malformed_record); // request status
        bad(rec(form, 0x6701, 1, 5, 0, {0x12, 0x34, 1}), Status::malformed_record);    // broadcast request
        bad(rec(form, 0x6702, 0x10, 5, 1, {0x12}), Status::malformed_record);
        bad(rec(form, 0x6702, 0x10, 2, 1, {0x12, 0x34}), Status::malformed_record);
        bad(rec(form, 0x6702, 0x10, 5, 0, {0x12, 0x34}), Status::malformed_record);
        bad(rec(form, 0x6707, 0x10, 0, 1, {0x12, 0x34}), Status::malformed_record);    // native repeat is 2
        bad(rec(form, 0x6707, 0x10, 2, 0, {0x12, 0x34}), Status::malformed_record);
        bad(rec(form, 0x6706, 0x10, 0, 0, {5}), Status::malformed_record);
        bad(rec(form, 0x6706, 0x10, 0, 1, {2}), Status::malformed_record);             // count is broadcast
        bad(rec(form, 0x6703, 0x10, 5, 1, {0}), Status::malformed_record);
        // 6705 stays unsupported in every direction, with or without the capability.
        bad(rec(form, 0x6705, 1, 5, 1, {}), Status::unsupported_schema);
        bad(rec(form, 0x6705, 2, 5, 1, {1}), Status::unsupported_schema);
        // Indexed roster: strict count/index/authority checks, unsupported sizes never truncated.
        auto r = roster(form, 1, {2, 1}); r[sh] = 2; bad(r, Status::malformed_record);            // local >= count
        r = roster(form, 0, {2, 1}); bad(r, Status::malformed_record);                           // local is not recipient
        r = roster(form, 1, {2, 1}); r[sh + 1] = 3; bad(r, Status::malformed_record);            // count mismatch
        r = roster(form, 1, {2, 1}); r[sh + 2] = 1; bad(r, Status::malformed_record);            // permuted index
        bad(roster(form, 1, {2, 2}), Status::malformed_record);                                  // duplicate
        bad(roster(form, 1, {3, 1}), Status::malformed_record);                                  // host absent
        ok(f, d, roster(form, 1, {2, 3}, 3), roster(!form, 1, {2, 3}, 3));                       // another recipient
        bad(roster(form, 0, {2, 1}, 2), Status::malformed_record);                               // sent to the host itself
        bad(roster(form, 1, {2, 3}), Status::malformed_record);                                  // recipient absent
        bad(roster(form, 1, {2, 1}, 0), Status::malformed_record);                               // broadcast roster
        // Stage 4E.2: three and four hunters at every local index, host first or not, exact sizes
        // (6704 = 2 + count x 193 PSP / 227 native; four entries are 774 / 910 bytes).
        CHECK(f.registry->connect(f.generation, peer(4)) == Status::ok);
        ok(f, d, roster(form, 2, {2, 3, 1}), roster(!form, 2, {2, 3, 1}));
        ok(f, d, roster(form, 0, {1, 2, 3}), roster(!form, 0, {1, 2, 3}));
        ok(f, d, roster(form, 1, {3, 1, 2}), roster(!form, 1, {3, 1, 2}));
        for (unsigned local = 0; local < 4; ++local) {
            std::array<unsigned, 4> ids{}; // Local hunter (peer 1) at index `local`, others 2, 3, 4 in order.
            for (unsigned i = 0, next = 2; i < 4; ++i) ids[i] = i == local ? 1 : next++;
            const auto in = rec(form, 0x6704, 0x10, 0, 1, [&] {
                LobbyBytes body{static_cast<std::uint8_t>(local), 4};
                for (unsigned i = 0; i < 4; ++i) append(body, entry(form, i, ids[i]));
                return body; }());
            const auto out = rec(!form, 0x6704, 0x10, 0, 1, [&] {
                LobbyBytes body{static_cast<std::uint8_t>(local), 4};
                for (unsigned i = 0; i < 4; ++i) append(body, entry(!form, i, ids[i]));
                return body; }());
            CHECK(in.size() == (form ? 20U + 774 : 30U + 910));
            ok(f, d, in, out);
            CHECK(indexed_roster_count(f.context(d), view(datagram(in))) == 4);
            if (!form) { const auto p = datagram(in); CHECK(native::outbound_lobby_eligible(p.data(), p.size())); }
        }
        CHECK(indexed_roster_count(f.context(d), view(datagram(roster(form, 2, {2, 3, 1})))) == 3);
        CHECK(indexed_roster_count(f.context(d), view(datagram(roster(form, 1, {2, 1})))) == 2);
        CHECK(indexed_roster_count(f.context(d), view(datagram(cases[0].first))) == 0);       // not a 6704
        CHECK(indexed_roster_count(f.context(d, false), view(datagram(roster(form, 1, {2, 1})))) == 0);
        bad(roster(form, 3, {2, 3, 4, 2}), Status::malformed_record);                             // duplicate in four
        bad(roster(form, 2, {2, 3, 4, 1}), Status::malformed_record);                             // recipient not at local
        bad(roster(form, 3, {4, 3, 2, 1}, 3), Status::malformed_record);                          // recipient 3 sits at 1
        r = roster(form, 3, {2, 3, 4, 1}); r[sh + 1] = 3; bad(r, Status::malformed_record);      // count mismatch
        r = roster(form, 3, {2, 3, 4, 1}); r.push_back(0); put16(r, 4, static_cast<std::uint16_t>(r.size() - sh));
        bad(r, Status::too_large);                                                                // not the exact size
        bad(roster(form, 3, {2, 3, 4, 1, 2}), Status::too_large);                                 // five entries
        CHECK(f.registry->remove(f.generation, peer(4).mac) == Status::ok);
        bad(roster(form, 3, {2, 3, 4, 1}), Status::missing_membership);                           // departed member
        CHECK(f.registry->release_retiring(f.generation, peer(4).mac) == Status::ok);
        bad(roster(form, 0, {2}), Status::malformed_record);                                     // one-entry roster
        r = roster(form, 1, {2, 1}); r[sh + 2 + 1 + (form ? 10 : 18) + 2 + 18] = 1;              // descriptor not NUL-terminated
        bad(r, Status::malformed_record);
        for (std::size_t n = 0; n < r.size(); n += 7) {
            LobbyBytes out = sentinel; const auto good = roster(form, 1, {2, 1});
            CHECK(translate_lobby_record(*f.registry, f.context(d), {good.data(), n}, out).status != Status::ok && out == sentinel);
        }
        // Stale identities: a removed member cannot appear in a roster or be addressed.
        CHECK(f.registry->remove(f.generation, peer(3).mac) == Status::ok);
        bad(roster(form, 1, {3, 1}, 1), Status::missing_membership);
        bad(rec(form, 0x6702, 0x10, 5, 3, {0x12, 0x34}), Status::missing_membership);
        CHECK(f.registry->release_retiring(f.generation, peer(3).mac) == Status::ok);
        CHECK(f.registry->connect(f.generation, peer(3)) == Status::ok);
        auto stale = f.context(d); stale.generation = f.generation + 1;
        fails(f, stale, cases[0].first, Status::stale_generation);
    }
    // Outbound policy admits only the exact native forms: no wrong repeat/destination/size.
    const auto rejected = [&](const LobbyBytes& in) { const auto p = datagram(in); CHECK(!native::outbound_lobby_eligible(p.data(), p.size())); };
    rejected(rec(false, 0x6708, 0x10, 2, 1, {}));        // unicast 6708
    rejected(rec(false, 0x6703, 0x10, 2, 1, {}));        // wrong repeat
    rejected(rec(false, 0x6701, 2, 5, 0, {}));           // broadcast result
    rejected(rec(false, 0x6705, 2, 5, 1, {1}));
    rejected(rec(false, 0x6705, 1, 5, 1, {}));
    rejected(roster(false, 3, {2, 3, 4, 1, 2}));          // five entries exceed every original size
}
// Stage 4D.3E.1: directed item (6/7/8) and Felyne (17/18) exchange. Payloads are synthetic.
LobbyBytes item(std::uint16_t id, std::uint16_t qty, bool result = false, std::uint32_t status = 0) {
    LobbyBytes out{static_cast<std::uint8_t>(id), static_cast<std::uint8_t>(id >> 8U),
                   static_cast<std::uint8_t>(qty), static_cast<std::uint8_t>(qty >> 8U)};
    if (result) append(out, {static_cast<std::uint8_t>(status), static_cast<std::uint8_t>(status >> 8U), 0, 0});
    return out;
}
LobbyBytes felyne_result(std::uint32_t status) {
    LobbyBytes out(0x88);
    for (std::size_t i = 0; i < 0x84; ++i) out[i] = static_cast<std::uint8_t>(0x11 + i * 13U);   // Every byte distinct-ish.
    out[0] = 0; out[0x20] = 0x55;                                                               // Sender sanitization.
    out[0x84] = static_cast<std::uint8_t>(status);
    return out;
}
// Stage 4D.3E.1-r2: exchange offers published in the giver's own minidata (section 29).
// PSP token 0x7C, partner MAC 0x8D, item 0x94, qty 0x96; native token 0x82, partner alias 0x93,
// item 0xA4, qty 0xA6. partner 0 = none, 0xff = broadcast form, otherwise registry peer id.
struct Offer { bool token{}; std::uint8_t partner{}; std::uint16_t item{}, qty{}; };
LobbyBytes offer_record(bool psp_form, const Minidata& m, const Offer& o, std::uint16_t txn = 0x1234) {
    Header h; h.key = 0x6101; h.repeat = 5; h.txn = txn;
    auto md = minidata(psp_form, m);
    const std::size_t token = psp_form ? 0x7C : 0x82, partner = psp_form ? 0x8D : 0x93;
    const std::size_t item = psp_form ? 0x94 : 0xA4, qty = psp_form ? 0x96 : 0xA6;
    if (o.token) for (std::size_t i = 0; i < 16; ++i) md[2 + token + i] = static_cast<std::uint8_t>(0xc0 + i);
    if (o.partner) {
        const auto id = identity(psp_form, o.partner == 0xff ? 0 : o.partner);
        std::copy(id.begin(), id.end(), md.begin() + 2 + static_cast<long>(partner));
    }
    md[2 + item] = static_cast<std::uint8_t>(o.item); md[3 + item] = static_cast<std::uint8_t>(o.item >> 8U);
    md[2 + qty] = static_cast<std::uint8_t>(o.qty); md[3 + qty] = static_cast<std::uint8_t>(o.qty >> 8U);
    return record(psp_form, h, md);
}
void exchange_offer_minidata() {
    Fixture f; CHECK(f.registry->connect(f.generation, peer(4)) == Status::ok);   // Local 1, members 2..4.
    auto m = sample_minidata();
    for (const auto d : {P2N, N2P}) {
        const bool p = psp(d);
        // Repeated announcements through a whole item then Felyne exchange, as the original resends
        // 0x6101 while an offer stands; every one keeps translating with status and room intact.
        const Offer phases[] = {{}, {false, 3, 0x0001, 1}, {false, 3, 0x0001, 1}, {false, 3, 0x0001, 1}, {},
                                {true, 4, 0, 0}, {true, 4, 0, 0}, {true, 0, 0, 0}, {true, 0, 0, 0},
                                {false, 1, 0x04ec, 99}, {true, 1, 0, 0}};
        std::uint16_t txn = 0x1000;
        for (const auto& o : phases) {
            for (const std::uint8_t status : {std::uint8_t{2}, std::uint8_t{3}}) {
                m.status = status; m.room_owner = status == 3 ? 2 : 0; m.room_byte = status == 3 ? 4 : 0;
                const auto in = offer_record(p, m, o, ++txn);
                ok(f, d, in, offer_record(!p, m, o, txn));
                CHECK(datagram(in).size() == (p ? 186U : 222U));
                if (!p) CHECK(native::outbound_lobby_eligible(datagram(in).data(), datagram(in).size()));
                ok(f, d, participant(p, 0x6201, 0, m), participant(!p, 0x6201, 0, m));
            }
        }
        m.status = 2; m.room_owner = 0; m.room_byte = 0;
        // Unknown partner: the offer is emptied (token kept), never redirected; status still flows.
        ok(f, d, offer_record(p, m, {true, 9, 0x0001, 1}), offer_record(!p, m, {true, 0, 0, 0}));
        ok(f, d, offer_record(p, m, {false, 9, 0x0001, 1}), offer_record(!p, m, {}));
        // A broadcast partner is malformed, as for the room owner.
        fails(f, f.context(d), offer_record(p, m, {false, 0xff, 1, 1}), Status::malformed_record);
        // Remaining unknown native bytes stay rejected even beside a valid offer.
        if (!p) for (const std::size_t at : {0x7CU, 0x81U, 0x92U}) {
            auto bad = offer_record(false, m, {true, 3, 1, 1}); bad[32 + at] = 1;
            fails(f, f.context(d), bad, Status::malformed_record);
        }
    }
    // Departed partner: removed from the registry mid-offer; the giver keeps announcing.
    CHECK(f.registry->remove(f.generation, peer(3).mac) == Status::ok);
    for (const auto d : {P2N, N2P}) {
        const bool p = psp(d);
        for (std::uint16_t txn = 1; txn <= 3; ++txn)
            ok(f, d, offer_record(p, m, {true, 3, 0x0001, 1}, txn), offer_record(!p, m, {true, 0, 0, 0}, txn));
        ok(f, d, offer_record(p, m, {false, 4, 0x0001, 1}), offer_record(!p, m, {false, 4, 0x0001, 1})); // Survivor.
    }
}
void exchange_messages() {
    Fixture f; CHECK(f.registry->connect(f.generation, peer(4)) == Status::ok);   // Four hunters.
    LobbyBytes token(16); for (std::size_t i = 0; i < 16; ++i) token[i] = static_cast<std::uint8_t>(0xc0 + i);
    const std::pair<std::uint32_t, LobbyBytes> variants[] = {
        {6, item(0x04ec, 99)}, {7, item(0x04ec, 99)}, {8, item(0x04ec, 99, true, 0)}, {8, item(1, 1, true, 1)},
        {6, item(0x0001, 1)}, {17, token}, {18, felyne_result(0)}, {18, felyne_result(1)}};
    for (const auto d : {P2N, N2P}) {
        const bool p = psp(d);
        for (const auto& v : variants) {
            for (const std::uint8_t dest : {3, 4}) {
                const auto in = x_record(p, 0x6404, v.first, dest, v.second, 0x77);
                ok(f, d, in, x_record(!p, 0x6404, v.first, dest, v.second));   // Byte-exact payload, mapped identity.
            }
            fails(f, f.context(d, false), x_record(p, 0x6404, v.first, 3, v.second), Status::unsupported_schema);
            fails(f, f.context(d), x_record(p, 0x6404, v.first, 0, v.second), Status::malformed_record);   // Never broadcast.
            fails(f, f.context(d), x_record(p, 0x6404, v.first, 5, v.second), Status::missing_membership); // Unknown recipient.
            auto mismatch = x_record(p, 0x6404, v.first, 3, v.second);           // X destination must repeat outer.
            const auto other = identity(p, 4); std::copy(other.begin(), other.end(), mismatch.begin() + (p ? 20 : 30) + 20 + 2 + 4);
            fails(f, f.context(d), mismatch, Status::malformed_record);
        }
        CHECK(datagram(x_record(p, 0x6404, 6, 3, item(1, 1))).size() == (p ? 62U : 80U));
        CHECK(datagram(x_record(p, 0x6404, 18, 3, felyne_result(0))).size() == (p ? 194U : 212U));
        // Broadcast carrier and every other type/size pairing stay rejected.
        fails(f, f.context(d), x_record(p, 0x6402, 6, 0, item(1, 1)), Status::malformed_record);
        fails(f, f.context(d), x_record(p, 0x6402, 17, 0, token), Status::unsupported_schema);
        fails(f, f.context(d), x_record(p, 0x6404, 6, 3, item(1, 1, true)), Status::unsupported_schema);
        fails(f, f.context(d), x_record(p, 0x6404, 8, 3, item(1, 1)), Status::unsupported_schema);
        fails(f, f.context(d), x_record(p, 0x6404, 17, 3, item(1, 1)), Status::unsupported_schema);
        fails(f, f.context(d), x_record(p, 0x6404, 18, 3, token), Status::unsupported_schema);
        fails(f, f.context(d), x_record(p, 0x6404, 7, 3, felyne_result(0)), Status::unsupported_schema);
        fails(f, f.context(d), x_record(p, 0x6404, 18, 3, LobbyBytes(0x87)), Status::malformed_record);
        fails(f, f.context(d), x_record(p, 0x6404, 6, 3, LobbyBytes(3)), Status::malformed_record);
        fails(f, f.context(d), x_record(p, 0x6404, 5, 3, item(1, 1)), Status::unsupported_schema);
        fails(f, f.context(d), x_record(p, 0x6404, 0x106, 3, item(1, 1)), Status::unsupported_schema);
        // Stale identity: a departed recipient is no longer addressable.
    }
    {
        Fixture g; CHECK(g.registry->connect(g.generation, peer(4)) == Status::ok);
        CHECK(g.registry->remove(g.generation, peer(4).mac) == Status::ok);
        for (const auto d : {P2N, N2P})
            fails(g, g.context(d), x_record(psp(d), 0x6404, 7, 4, item(1, 1)), Status::missing_membership);
    }
    // Native outbound eligibility and inbound eviction protection (exact native variants only).
    for (const auto& v : variants) {
        const auto pkt = datagram(x_record(false, 0x6404, v.first, 3, v.second));
        CHECK(native::outbound_lobby_eligible(pkt.data(), pkt.size()) && native::native_lobby_critical(pkt.data(), pkt.size()));
    }
    for (const auto& bad : {x_record(false, 0x6404, 6, 3, item(1, 1, true)), x_record(false, 0x6402, 17, 0, token),
                            x_record(false, 0x6404, 2, 3, item(1, 1)), x_record(false, 0x6404, 18, 3, LobbyBytes(0x87))}) {
        const auto pkt = datagram(bad);
        CHECK(!native::outbound_lobby_eligible(pkt.data(), pkt.size()) && !native::native_lobby_critical(pkt.data(), pkt.size()));
    }
    // Queue pressure: movement fills the queue; exchange steps evict movement, never each other,
    // and keep their original order.
    native::InboundLobbyQueue q(4); native::PeerTicket t{};
    const auto move = datagram(x_record(false, 0x6402, 10, 0, payload(Move{})));
    for (int i = 0; i < 4; ++i)
        CHECK(q.push(t, 3658, native::native_lobby_critical(move.data(), move.size()), move.data(), move.size()) == native::InboundPush::ok);
    std::vector<LobbyBytes> steps;
    for (std::uint32_t type : {6U, 7U, 8U, 17U}) {
        const auto& body = type == 8 ? item(5, 2, true) : type == 17 ? token : item(5, 2);
        steps.push_back(datagram(x_record(false, 0x6404, type, 3, body)));
        CHECK(q.push(t, 3658, native::native_lobby_critical(steps.back().data(), steps.back().size()), steps.back().data(), steps.back().size()) ==
              native::InboundPush::evicted_oldest_normal);
    }
    const auto last = datagram(x_record(false, 0x6404, 18, 3, felyne_result(0)));
    CHECK(q.push(t, 3658, native::native_lobby_critical(last.data(), last.size()), last.data(), last.size()) == native::InboundPush::dropped_full_critical);
    native::InboundLobbyEntry e{};
    for (const auto& step : steps) { CHECK(q.pop(e) && e.size == step.size() && std::equal(step.begin(), step.end(), e.bytes.begin())); }
    CHECK(!q.pop(e) && q.stats().evicted_normal == 4);
}
void suite() {
    exchange_offer_minidata();
    exchange_messages();
    target_pose_messages();
    quest_maintenance();
    quest_workflow();
    departure_workflow();
    directed_state_request();
    disabled_by_default();
    participant_records();
    hunter_names();
    minidata_rules();
    quest_minidata_transitions();
    movement_messages();
    atomicity_and_context();
}
} // namespace

int main() { return test::run("mhnet.hall_codec", suite); }

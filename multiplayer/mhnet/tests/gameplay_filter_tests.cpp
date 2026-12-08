// Stage 4D.2C gameplay frame/record filter. Synthetic frames follow the verified shared layouts
// (ORIGINAL_MULTIPLAYER_LOGIC sections 16, 19, 20); no captured payloads.
#include "mhnet/gameplay_filter.hpp"
#include "test_support.hpp"

using namespace mhnet;
namespace {
constexpr auto P2N = LobbyDirection::psp_to_native;
constexpr auto N2P = LobbyDirection::native_to_psp;
using Bytes = TransportBytes;

Bytes record(unsigned family, unsigned subtype, std::size_t payload, unsigned queue = 0, std::uint8_t fill = 0x40) {
    Bytes r(4 + payload);
    r[0] = static_cast<std::uint8_t>(4 + payload); r[1] = static_cast<std::uint8_t>(queue);
    r[2] = static_cast<std::uint8_t>(subtype); r[3] = static_cast<std::uint8_t>(family);
    for (std::size_t i = 4; i < r.size(); ++i) r[i] = static_cast<std::uint8_t>(fill + i);
    return r;
}
// Movement (player subtype 10) in each platform's verified layout.
Bytes movement(bool psp, unsigned family = 1) {
    Bytes r = record(family, 10, psp ? 0x18 : 0x14, 1);
    if (psp) { r[0x12] = r[0x13] = 0; r[0x18] = 0xA1; r[0x19] = 0x20; r[0x1A] = r[0x1B] = 0; }
    else { r[0x12] = 0xA1; r[0x13] = 0x20; }
    return r;
}
Bytes frame(unsigned category, unsigned sender, std::initializer_list<Bytes> records, bool vector = false) {
    Bytes f{0, static_cast<std::uint8_t>(category | (vector ? 0x10U : 0U)), static_cast<std::uint8_t>(sender), 0x07, 0x12, 0x34};
    if (vector) f.insert(f.end(), {1, 2, 3, 4});
    for (const auto& r : records) f.insert(f.end(), r.begin(), r.end());
    f[0] = static_cast<std::uint8_t>(f.size());
    return f;
}
Status run(LobbyDirection d, const Bytes& in, Bytes& out, GameplayFilterStats& s) {
    GameplayFilterContext c; c.direction = d;
    return filter_gameplay_frame(c, {in.data(), in.size()}, out, s);
}
Bytes pass(LobbyDirection d, const Bytes& in) {
    Bytes out{0xEE}; GameplayFilterStats s;
    CHECK(run(d, in, out, s) == Status::ok);
    return out;
}
void fails(LobbyDirection d, const Bytes& in) {
    Bytes out{0xEE}; GameplayFilterStats s;
    CHECK(run(d, in, out, s) == Status::malformed_record && out == Bytes{0xEE} && s.frames_malformed == 1);
}

// Stage 4D.3A (section 23): family 7 subtypes 1 (take request) and 2 (host reply + taken mask) pass
// unchanged both ways at exactly 16 bytes; every other family-7 record is still removed.
Bytes supply(unsigned subtype, std::uint8_t requester, std::uint8_t result, std::uint32_t lo, std::uint32_t hi) {
    Bytes r(16, 0); r[0] = 16; r[1] = 0; r[2] = static_cast<std::uint8_t>(subtype); r[3] = 7;
    r[4] = requester; r[5] = result; r[6] = 0xA5; r[7] = 0x5A;                  // Unused bytes kept as sent.
    for (int i = 0; i < 4; ++i) { r[8 + i] = static_cast<std::uint8_t>(lo >> (8 * i)); r[12 + i] = static_cast<std::uint8_t>(hi >> (8 * i)); }
    return r;
}
void supply_box_family7() {
    const auto request = supply(1, 0, 17, 0, 0);
    const auto granted = supply(2, 1, 17, 0x80020001U, 0x40000003U);
    const auto taken = supply(2, 0, 0xFF, 0xFFFFFFFFU, 0x00000001U);
    for (const auto d : {P2N, N2P}) {
        for (const auto& r : {request, granted, taken}) {
            for (const unsigned category : {2U, 3U}) for (const bool vector : {false, true}) {
                const auto f = frame(category, 1, {r}, vector);
                CHECK(pass(d, f) == f);                                             // Header, vector, record unchanged.
            }
        }
        // Mixed frame: supply records keep their place among player records; others removed.
        const auto mixed = frame(2, 0, {record(1, 3, 0x14), granted, record(7, 3, 8), request, record(8, 3, 6), record(1, 7, 4)});
        const auto kept = frame(2, 0, {record(1, 3, 0x14), granted, request, record(1, 7, 4)});
        Bytes out; GameplayFilterStats s;
        CHECK(run(d, mixed, out, s) == Status::ok && out == kept);
        CHECK(s.records == 6 && s.records_forwarded == 4 && s.records_dropped == 2 && s.records_translated == 0);
        // Wrong sizes, unsupported subtypes (0, 3-8 at their own 12-byte size, 9) and selectors > 1 are removed.
        for (const auto& bad : {record(7, 1, 8), record(7, 2, 16), record(7, 1, 11), record(7, 2, 13), record(7, 0, 12),
                                record(7, 3, 8), record(7, 4, 8), record(7, 8, 8), record(7, 9, 12), record(7, 1, 12, 2)}) {
            Bytes o; GameplayFilterStats st;
            CHECK(run(d, frame(3, 1, {bad}), o, st) == Status::ok && o.empty() && st.records_dropped == 1);
        }
        // A record whose declared size overruns the frame is still malformed (frame never forwarded).
        auto overrun = frame(3, 1, {granted}); overrun[6] = 20; fails(d, overrun);
    }
}

// Stage 4D.3B (section 24): family 8 subtypes 1-5 pass unchanged both ways at exact sizes, slot < 20,
// subtype 4 handover index < participants; everything else in family 8 is removed.
Bytes enemy(unsigned subtype, std::uint8_t slot, std::uint8_t controller = 1, unsigned selector = 0) {
    static const std::size_t sizes[6]{0, 0x3C, 0x38, 0x3C, 0x3C, 0x14};
    Bytes r = record(8, subtype, sizes[subtype], selector, 0x71);
    r[4] = slot;
    if (subtype == 4) r[0x3B] = controller;
    if (subtype == 1) { r[0x3D] = 0x12; r[0x3E] = 0xF3; r[0x3F] = 0x2D; }       // Packed bitfield bytes.
    return r;
}
Status run_n(LobbyDirection d, std::uint8_t participants, const Bytes& in, Bytes& out, GameplayFilterStats& s) {
    GameplayFilterContext c; c.direction = d; c.participants = participants;
    return filter_gameplay_frame(c, {in.data(), in.size()}, out, s);
}
void monster_family8() {
    for (const auto d : {P2N, N2P}) {
        for (unsigned sub = 1; sub <= 5; ++sub) for (const std::uint8_t slot : {std::uint8_t{0}, std::uint8_t{7}, std::uint8_t{19}}) {
            for (const unsigned category : {2U, 3U}) for (const bool vector : {false, true}) {
                const auto f = frame(category, 1, {enemy(sub, slot)}, vector);
                CHECK(pass(d, f) == f);                                             // Exact bytes, header, vector.
            }
        }
        // Handover index must name a game participant (0..participants-1; 2-4 hunters, Stage 4E.2).
        for (const std::uint8_t p : {std::uint8_t{2}, std::uint8_t{3}, std::uint8_t{4}}) for (std::uint8_t idx = 0; idx < 6; ++idx) {
            const auto f = frame(2, 0, {enemy(4, 3, idx)});
            Bytes o; GameplayFilterStats st;
            CHECK(run_n(d, p, f, o, st) == Status::ok);
            if (idx < p) CHECK(o == f && st.records_forwarded == 1);
            else CHECK(o.empty() && st.records_dropped == 1);
        }
        // Invalid slots, wrong sizes, unsupported subtypes and selectors are removed.
        for (const auto& bad : {enemy(1, 20), enemy(3, 0xFF), enemy(4, 20), enemy(5, 21), enemy(2, 0, 1, 1),
                                record(8, 1, 0x38), record(8, 2, 0x3C), record(8, 4, 0x3B), record(8, 5, 0x18),
                                record(8, 0, 0x3C), record(8, 6, 0x3C), record(8, 9, 0x14)}) {
            Bytes o; GameplayFilterStats st;
            CHECK(run(d, frame(3, 1, {bad}), o, st) == Status::ok && o.empty() && st.records_dropped == 1);
        }
        // Mixed player, supply-box and monster records keep order; unsupported ones removed.
        const auto granted = supply(2, 1, 17, 0x80020001U, 0x40000003U);
        const auto mixed = frame(2, 0, {record(1, 3, 0x14), enemy(1, 2), granted, record(7, 3, 8), enemy(4, 2, 1),
                                        enemy(5, 25), enemy(5, 2), record(1, 7, 4)});   // 242 bytes.
        const auto kept = frame(2, 0, {record(1, 3, 0x14), enemy(1, 2), granted, enemy(4, 2, 1), enemy(5, 2), record(1, 7, 4)});
        Bytes out; GameplayFilterStats s;
        CHECK(run(d, mixed, out, s) == Status::ok && out == kept);
        CHECK(s.records == 8 && s.records_forwarded == 6 && s.records_dropped == 2 && s.records_translated == 0);
        // Overrun still malformed.
        auto overrun = frame(3, 1, {enemy(1, 0)}); overrun[6] = 0x60; fails(d, overrun);
    }
}

void compatible_records_unchanged() {
    for (const auto d : {P2N, N2P}) {
        // Loaded-state carriers (subtypes 1..3) and every other size-matched player subtype.
        for (unsigned sub : {1U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 11U, 12U, 13U, 15U}) {   // 2, 14: translated.
            static const std::size_t sizes[16]{0, 0x2C, 0x1C, 0x14, 0x14, 0x14, 0x1C, 4, 4, 0x10, 0, 0x18, 0x18, 0x18, 0x18, 0x10};
            for (unsigned sender : {0U, 1U}) {
                const auto f = frame(2, sender, {record(sender + 1, sub, sizes[sub])});
                CHECK(pass(d, f) == f);
                const auto g = frame(3, sender, {record(sender + 1, sub, sizes[sub], 1)});
                CHECK(pass(d, g) == g);
            }
        }
        for (unsigned sub : {1U, 2U, 3U, 4U, 5U, 6U, 8U, 9U, 11U, 12U, 13U}) {
            static const std::size_t sizes[14]{0, 1, 8, 8, 1, 8, 12, 0, 1, 1, 0, 1, 1, 1};
            const auto f = frame(2, 0, {record(10, sub, sizes[sub])});
            CHECK(pass(d, f) == f);
        }
        // QuestNet control commands 1..4 (category 1) with exact bytes.
        const Bytes c1{4, 0, 1, 0xFF}, c2{5, 0, 2, 0xFF, 0x3C}, c3{4, 0, 3, 0xFF}, c4{4, 0, 4, 0xFF};
        const auto ctl = frame(1, 1, {c1, c2, c3, c4});
        CHECK(pass(d, ctl) == ctl);
        // Peer vector and header bytes 1..5 are preserved exactly.
        const auto v = frame(2, 1, {record(2, 1, 0x2C)}, true);
        CHECK(pass(d, v) == v);
    }
}

void movement_translation() {
    const auto psp = frame(3, 1, {movement(true, 2)});
    const auto native = frame(3, 1, {movement(false, 2)});
    CHECK(psp.size() == 6 + 0x1C && native.size() == 6 + 0x18);
    CHECK(pass(P2N, psp) == native);
    CHECK(pass(N2P, native) == psp);
    // PSP padding is not carried into the native flags; native has no padding to invent.
    auto noisy = psp; noisy[6 + 0x12] = 0x55; noisy[6 + 0x1A] = 0x66;
    CHECK(pass(P2N, noisy) == native);
    // Wrong size in the source layout is dropped, never reinterpreted.
    auto wrong = frame(3, 1, {movement(false, 2)});
    Bytes out; GameplayFilterStats s;
    CHECK(run(P2N, wrong, out, s) == Status::ok && out.empty() && s.records_dropped == 1);
    // Mixed: compatible record + movement + dropped families keep their order.
    const auto mixed_psp = frame(2, 0, {record(1, 3, 0x14), movement(true, 1), record(8, 3, 6), record(7, 1, 2), record(1, 7, 4)});
    const auto mixed_native = frame(2, 0, {record(1, 3, 0x14), movement(false, 1), record(1, 7, 4)});
    s = {};
    CHECK(run(P2N, mixed_psp, out, s) == Status::ok && out == mixed_native);
    CHECK(s.records == 5 && s.records_forwarded == 2 && s.records_translated == 1 && s.records_dropped == 2);
    // Growth toward PSP never exceeds 255: movement records are dropped from the end.
    Bytes big{0, 3, 0, 1, 0, 1};
    for (int i = 0; i < 10; ++i) { const auto m = movement(false, 1); big.insert(big.end(), m.begin(), m.end()); }
    big[0] = static_cast<std::uint8_t>(big.size());          // 6 + 10*0x18 = 246
    s = {};
    CHECK(run(N2P, big, out, s) == Status::ok && out.size() <= 255 && out[0] == out.size() && s.records_oversize == 2);
    CHECK(out.size() == 6 + 8U * 0x1C);
}

// Player subtype 2 in each platform's verified layout (section 21). Common bytes 4..0x17 are filled.
struct Fields { std::uint32_t q, a, b, c, area, d; };
void put32(Bytes& r, std::size_t at, std::uint32_t v) { for (int i = 0; i < 4; ++i) r[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(v >> (8 * i)); }
Bytes status(bool psp, unsigned family, const Fields& v) {
    Bytes r = record(family, 2, 0x1C);
    if (psp) {
        put32(r, 0x18, v.q | v.a << 17 | v.b << 21 | v.c << 24 | v.area << 28);
        r[0x1C] = static_cast<std::uint8_t>(v.d); r[0x1D] = static_cast<std::uint8_t>(v.d >> 8); r[0x1E] = r[0x1F] = 0;
    } else {
        put32(r, 0x18, v.q); put32(r, 0x1C, v.a | v.b << 4 | v.c << 8 | v.area << 12 | v.d << 16);
    }
    return r;
}
void status_translation() {
    // Every area value, with nonzero neighbours and boundary widths, both directions and round trip.
    const Fields samples[]{{0, 0, 0, 0, 0, 0}, {0x1FFFF, 0xF, 7, 0xF, 0, 0xFFFF}, {1, 1, 1, 1, 0, 1},
                           {0x12345, 0xA, 5, 0x3, 0, 0xBEEF}, {0x1FFFF, 0, 0, 0, 0, 0}, {0, 0xF, 0, 0, 0, 0},
                           {0, 0, 7, 0, 0, 0}, {0, 0, 0, 0xF, 0, 0}, {0, 0, 0, 0, 0, 0xFFFF}};
    for (const auto& base : samples) for (std::uint32_t area = 0; area < 16; ++area) {
        auto v = base; v.area = area;
        const auto psp = frame(2, 0, {status(true, 1, v)}), native = frame(2, 0, {status(false, 1, v)});
        CHECK(pass(P2N, psp) == native);
        CHECK(pass(N2P, native) == psp);
        CHECK(pass(N2P, pass(P2N, psp)) == psp && pass(P2N, pass(N2P, native)) == native);
    }
    // PSP padding at +0x1E..0x1F never reaches native; native has no such bytes to invent.
    auto noisy = status(true, 1, {7, 1, 2, 3, 9, 0x1234}); noisy[0x1E] = 0xAA; noisy[0x1F] = 0x55;
    CHECK(pass(P2N, frame(2, 0, {noisy})) == frame(2, 0, {status(false, 1, {7, 1, 2, 3, 9, 0x1234})}));
    // Native values PSP cannot hold are dropped, never truncated: quest > 17 bits, B > 7.
    for (const auto& v : {Fields{0x20000, 0, 0, 0, 3, 0}, Fields{0xFFFFFFFF, 0, 0, 0, 3, 0}, Fields{0, 0, 8, 0, 3, 0}, Fields{0, 0, 0xF, 0, 3, 0}}) {
        Bytes out; GameplayFilterStats st;
        CHECK(run(N2P, frame(2, 0, {status(false, 1, v)}), out, st) == Status::ok && out.empty());
        CHECK(st.records_unrepresentable == 1 && st.records_dropped == 1);
    }
    // Mixed frame with subtypes 2 and 10 plus a removed record keeps order and both translations.
    const Fields v{0x10000, 0x5, 3, 0xC, 6, 0x0102};
    const auto psp = frame(2, 1, {status(true, 2, v), record(8, 1, 6), movement(true, 2), record(2, 3, 0x14)});
    const auto native = frame(2, 1, {status(false, 2, v), movement(false, 2), record(2, 3, 0x14)});
    Bytes out; GameplayFilterStats st;
    CHECK(run(P2N, psp, out, st) == Status::ok && out == native && st.records_translated == 2 && st.records_dropped == 1);
    st = {};
    CHECK(run(N2P, native, out, st) == Status::ok && out == frame(2, 1, {status(true, 2, v), movement(true, 2), record(2, 3, 0x14)}));
    CHECK(st.records_translated == 2);
    // Size checks still apply to subtype 2.
    CHECK(run(P2N, frame(2, 0, {record(1, 2, 0x18)}), out, st) == Status::ok && out.empty());
}
// Player subtype 14 in each platform's verified layout (section 31). Common bytes 4..0x16 are filled.
struct Vitals { std::uint32_t area, tame, flag, value, hp, red; };
Bytes vitals(bool psp, unsigned family, const Vitals& v, std::uint8_t fill = 0x40) {
    Bytes r = record(family, 14, 0x18, 0, fill);
    if (psp) {
        r[0x17] = static_cast<std::uint8_t>(v.area | v.tame << 4 | v.flag << 7);
        put32(r, 0x18, v.value | v.hp << 15 | v.red << 23);
    } else {
        r[0x17] = static_cast<std::uint8_t>(v.area | v.tame << 4);
        const std::uint32_t u = v.flag | v.value << 1;
        r[0x18] = static_cast<std::uint8_t>(u); r[0x19] = static_cast<std::uint8_t>(u >> 8);
        r[0x1A] = static_cast<std::uint8_t>(v.hp); r[0x1B] = static_cast<std::uint8_t>(v.red);
    }
    return r;
}
// Subtype 1 carries H at word +0x28 bits 19..26 and R at byte +0x2C on both platforms (unchanged).
Bytes loaded(unsigned family, std::uint32_t hp, std::uint32_t red) {
    Bytes r = record(family, 1, 0x2C);
    put32(r, 0x28, (0x5A5A5A5AU & ~(0xFFU << 19)) | hp << 19); r[0x2C] = static_cast<std::uint8_t>(red);
    return r;
}
void vitals_translation() {
    // Full (150, 100), damaged, zero, odd/even, H != R, flag set/clear, boundary of every field.
    const Vitals samples[]{{0, 0, 0, 0, 0, 0}, {15, 7, 1, 0x7FFF, 255, 255}, {3, 1, 1, 0x1234, 150, 150},
                           {3, 1, 1, 0x1234, 100, 100}, {5, 2, 0, 0, 61, 100}, {5, 2, 1, 1, 60, 99},
                           {9, 4, 0, 0x4000, 0, 37}, {1, 7, 1, 0x7FFE, 1, 0}, {0, 0, 1, 0x7FFF, 255, 0},
                           {15, 0, 0, 0x2AAA, 0, 255}, {8, 3, 0, 0x5555, 128, 127}, {2, 5, 1, 0, 127, 128}};
    for (const auto& v : samples) for (unsigned sender : {0U, 1U}) {
        const auto psp = frame(2, sender, {vitals(true, sender + 1, v)});
        const auto native = frame(2, sender, {vitals(false, sender + 1, v)});
        CHECK(pass(P2N, psp) == native);
        CHECK(pass(N2P, native) == psp);
        CHECK(pass(N2P, pass(P2N, psp)) == psp && pass(P2N, pass(N2P, native)) == native);
        const auto q = frame(3, sender, {vitals(true, sender + 1, v)});   // Queue category too.
        CHECK(pass(P2N, q) == frame(3, sender, {vitals(false, sender + 1, v)}));
    }
    // Bytes 0..0x16 are carried unchanged whatever their contents.
    for (const std::uint8_t fill : {std::uint8_t{0x00}, std::uint8_t{0x7F}, std::uint8_t{0xC0}}) {
        const Vitals v{6, 3, 1, 0x0F0F, 77, 91};
        const auto out = pass(P2N, frame(2, 0, {vitals(true, 1, v, fill)}));
        CHECK(out == frame(2, 0, {vitals(false, 1, v, fill)}));
        const auto in = vitals(true, 1, v, fill);
        CHECK(std::equal(in.begin(), in.begin() + 0x17, out.begin() + 6));
    }
    // PSP +0x18 bit 31 is unwritten by the PSP sender and unread by both receivers: never forwarded.
    auto noisy = vitals(true, 1, {4, 2, 1, 0x1111, 80, 90}); noisy[0x1B] |= 0x80;
    CHECK(pass(P2N, frame(2, 0, {noisy})) == frame(2, 0, {vitals(false, 1, {4, 2, 1, 0x1111, 80, 90})}));
    // Native tame >= 8 has no PSP representation: dropped and counted, never truncated.
    for (std::uint32_t tame : {8U, 0xFU}) {
        Bytes out{0xEE}; GameplayFilterStats st;
        CHECK(run(N2P, frame(2, 0, {vitals(false, 1, {3, tame, 1, 5, 50, 60})}), out, st) == Status::ok && out.empty());
        CHECK(st.records_unrepresentable == 1 && st.records_dropped == 1 && st.records_translated == 0);
    }
    // Mixed frame: subtype 1 unchanged, subtype 14 repacked, movement translated, removed record gone.
    const Vitals v{7, 2, 1, 0x0321, 45, 88};
    const auto psp = frame(2, 1, {loaded(2, 45, 88), vitals(true, 2, v), record(8, 1, 6), movement(true, 2), vitals(true, 2, {7, 2, 0, 0, 44, 88})});
    const auto native = frame(2, 1, {loaded(2, 45, 88), vitals(false, 2, v), movement(false, 2), vitals(false, 2, {7, 2, 0, 0, 44, 88})});
    Bytes out; GameplayFilterStats st;
    CHECK(run(P2N, psp, out, st) == Status::ok && out == native);
    CHECK(st.records_translated == 3 && st.records_forwarded == 1 && st.records_dropped == 1);
    st = {};
    CHECK(run(N2P, native, out, st) == Status::ok);
    CHECK(out == frame(2, 1, {loaded(2, 45, 88), vitals(true, 2, v), movement(true, 2), vitals(true, 2, {7, 2, 0, 0, 44, 88})}));
    CHECK(st.records_translated == 3 && st.records_forwarded == 1);
    // Size checks still apply to subtype 14.
    CHECK(run(P2N, frame(2, 0, {record(1, 14, 0x1C)}), out, st) == Status::ok && out.empty());
}
void invalid_and_unresolved() {
    for (const auto d : {P2N, N2P}) {
        Bytes out; GameplayFilterStats s;
        // Unresolved or unsafe families/subtypes are removed; the native receiver never sees them.
        for (unsigned family : {0U, 5U, 6U, 7U, 8U, 9U, 11U, 0xFFU}) {
            CHECK(run(d, frame(2, 0, {record(family, 1, 4)}), out, s) == Status::ok && out.empty());
        }
        for (unsigned sub : {0U, 7U, 10U, 14U, 0xFFU}) CHECK(run(d, frame(2, 0, {record(10, sub, 8)}), out, s) == Status::ok && out.empty());
        CHECK(run(d, frame(2, 0, {record(1, 0, 4)}), out, s) == Status::ok && out.empty());
        CHECK(run(d, frame(2, 0, {record(1, 16, 4)}), out, s) == Status::ok && out.empty());
        CHECK(run(d, frame(2, 0, {record(2, 1, 0x2C)}), out, s) == Status::ok && out.empty());   // family != sender + 1
        CHECK(run(d, frame(2, 0, {record(1, 1, 0x28)}), out, s) == Status::ok && out.empty());   // wrong size
        CHECK(run(d, frame(2, 0, {record(1, 1, 0x2C, 2)}), out, s) == Status::ok && out.empty()); // queue selector
        CHECK(run(d, frame(1, 0, {Bytes{4, 0, 5, 0xFF}}), out, s) == Status::ok && out.empty());  // unknown command
        CHECK(run(d, frame(1, 0, {Bytes{4, 1, 1, 0xFF}}), out, s) == Status::ok && out.empty());
        CHECK(run(d, frame(1, 0, {record(1, 1, 0x2C)}), out, s) == Status::ok && out.empty());     // game record in control
        CHECK(run(d, frame(2, 0, {Bytes{4, 0, 1, 0xFF}}), out, s) == Status::ok && out.empty());   // control in game data
        // Framing violations are malformed, never forwarded.
        fails(d, Bytes{});
        fails(d, Bytes{5, 2, 0, 0, 0});
        auto f = frame(2, 0, {record(1, 1, 0x2C)}); f[0] = static_cast<std::uint8_t>(f[0] - 1); fails(d, f);
        f = frame(2, 2, {record(3, 1, 0x2C)}); fails(d, f);                                       // sender beyond 2 hunters
        f = frame(0, 0, {record(1, 1, 0x2C)}); fails(d, f);                                       // category 0
        f = frame(4, 0, {record(1, 1, 0x2C)}); fails(d, f);
        f = frame(2, 0, {record(1, 1, 0x2C)}); f[1] = 0x22; fails(d, f);                          // unknown flag bits
        f = frame(2, 0, {Bytes{3, 0, 0}}); fails(d, f);                                           // record shorter than its header
        f = frame(2, 0, {record(1, 1, 0x2C)}); f.push_back(0); f[0] = static_cast<std::uint8_t>(f.size()); fails(d, f); // trailing byte
        f = Bytes{9, 0x12, 0, 0, 0, 1, 1, 2, 3}; fails(d, f);                                     // vector incomplete
        // A frame whose records were all removed is dropped; a vector-only frame keeps its vector.
        CHECK(run(d, frame(2, 1, {record(2, 1, 0x2C)}, true), out, s) == Status::ok && !out.empty());
        CHECK(run(d, frame(2, 1, {record(8, 1, 4)}, true), out, s) == Status::ok && out == frame(2, 1, {}, true));
        for (const std::uint8_t n : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{5}, std::uint8_t{0xFF}}) {
            GameplayFilterContext bad; bad.direction = d; bad.participants = n;
            CHECK(filter_gameplay_frame(bad, {f.data(), f.size()}, out, s) == Status::invalid_argument);
        }
    }
}

void stream_reassembly() {
    // Mixed-record stream frames arriving in arbitrary chunks (partial TCP reads).
    const auto a = frame(2, 1, {record(2, 1, 0x2C), record(8, 1, 6)});
    const auto b = frame(1, 1, {Bytes{4, 0, 1, 0xFF}});
    const auto c = frame(2, 1, {movement(true, 2)});
    const Bytes empty{6, 2, 1, 0, 0, 2};                      // total == 6: both parsers skip it
    Bytes in; for (const auto* f : {&a, &empty, &b, &c}) in.insert(in.end(), f->begin(), f->end());
    const auto expected_a = frame(2, 1, {record(2, 1, 0x2C)});
    const auto expected_c = frame(2, 1, {movement(false, 2)});
    Bytes expected; for (const auto* f : {&expected_a, &b, &expected_c}) expected.insert(expected.end(), f->begin(), f->end());
    for (std::size_t chunk : {std::size_t{1}, std::size_t{2}, std::size_t{7}, std::size_t{64}, in.size()}) {
        GameplayFilterContext ctx; ctx.direction = P2N;
        GameplayStreamFilter s(ctx); Bytes out;
        for (std::size_t at = 0; at < in.size(); at += chunk) {
            const auto n = std::min(chunk, in.size() - at);
            CHECK(s.feed({in.data() + at, n}, out) == Status::ok);
        }
        CHECK(out == expected && s.buffered() == 0 && !s.failed());
        CHECK(s.stats().frames_emptied == 1 && s.stats().records_translated == 1);
    }
    // Desynchronised stream: a frame length below 6 closes the filter permanently.
    GameplayStreamFilter s; Bytes out;
    const Bytes junk{3, 0, 0};
    CHECK(s.feed({junk.data(), junk.size()}, out) == Status::malformed_record && s.failed());
    CHECK(s.feed({a.data(), a.size()}, out) == Status::invalid_state && out.empty());
    // A malformed complete frame in the stream also fails closed.
    GameplayStreamFilter t; auto broken = frame(2, 3, {record(4, 1, 0x2C)});
    CHECK(t.feed({broken.data(), broken.size()}, out) == Status::malformed_record && t.failed());
    // Partial frame retained across feeds; nothing emitted until complete.
    GameplayStreamFilter u; out.clear();
    CHECK(u.feed({a.data(), 10}, out) == Status::ok && out.empty() && u.buffered() == 10);
    CHECK(u.feed({a.data() + 10, a.size() - 10}, out) == Status::ok && out == expected_a);
}

// Stage 4E.2 (section 35): 2-4 participants from the 6704 roster. Sender index, family = index + 1,
// translations, supply box requester and monster controller all follow the count.
void four_hunters() {
    for (const auto d : {P2N, N2P}) {
        const bool to_native = d == P2N;
        for (std::uint8_t p = 2; p <= 4; ++p) for (unsigned sender = 0; sender < 4; ++sender) {
            const unsigned family = sender + 1;
            const auto f = frame(2, sender, {loaded(family, 150, 100), record(family, 3, 0x14), record(family, 7, 4)}, true);
            Bytes out{0xEE}; GameplayFilterStats st;
            const auto s = run_n(d, p, f, out, st);
            if (sender < p) CHECK(s == Status::ok && out == f && st.records_forwarded == 3);
            else CHECK(s == Status::malformed_record && st.frames_malformed == 1);   // index outside the roster
            if (sender >= p) continue;
            // Movement, area (subtype 2) and health (subtype 14) translate for every index.
            const Fields area{0x10000, 0x5, 3, 0xC, 9, 0x0102};
            const Vitals hp{7, 2, 1, 0x1234, 61, 100};
            const auto psp = frame(3, sender, {movement(true, family), status(true, family, area), vitals(true, family, hp)});
            const auto native = frame(3, sender, {movement(false, family), status(false, family, area), vitals(false, family, hp)});
            out.clear(); st = {};
            CHECK(run_n(d, p, to_native ? psp : native, out, st) == Status::ok && out == (to_native ? native : psp));
            CHECK(st.records_translated == 3);
            // A record claiming another hunter's family is removed (only the sender's own records).
            const unsigned other = (sender + 1) % p + 1;
            out.clear(); st = {};
            CHECK(run_n(d, p, frame(2, sender, {record(other, 3, 0x14)}), out, st) == Status::ok && out.empty() && st.records_dropped == 1);
            // Supply box: request from this hunter, host reply naming it, any sender may carry them.
            const auto request = supply(1, static_cast<std::uint8_t>(sender), 17, 0, 0);
            const auto reply = supply(2, static_cast<std::uint8_t>(sender), 17, 1U << sender, 0);
            const auto sf = frame(2, sender, {request, reply});
            out.clear(); CHECK(run_n(d, p, sf, out, st) == Status::ok && out == sf);
        }
        // Requester outside the roster is removed; the frame survives.
        for (std::uint8_t p = 2; p <= 4; ++p) for (std::uint8_t req = p; req < 6; ++req) {
            Bytes out; GameplayFilterStats st;
            CHECK(run_n(d, p, frame(2, 0, {supply(2, req, 17, 0, 0), record(1, 7, 4)}), out, st) == Status::ok);
            CHECK(out == frame(2, 0, {record(1, 7, 4)}) && st.records_dropped == 1);
        }
        // Monster authority handover across all four hunters: each controller index, from each sender.
        for (std::uint8_t sender = 0; sender < 4; ++sender) for (std::uint8_t idx = 0; idx < 4; ++idx) {
            const auto f = frame(2, sender, {enemy(4, 5, idx), enemy(1, 5), enemy(5, 5)});
            Bytes out; GameplayFilterStats st;
            CHECK(run_n(d, 4, f, out, st) == Status::ok && out == f);
        }
        // QuestNet control commands (readiness 1, termination progression 3/4, extra byte 2) from
        // every index: quest start and completion run through these unchanged.
        for (std::uint8_t sender = 0; sender < 4; ++sender) {
            const auto f = frame(1, sender, {Bytes{4, 0, 1, 0xFF}, Bytes{5, 0, 2, 0xFF, 7}, Bytes{4, 0, 3, 0xFF}, Bytes{4, 0, 4, 0xFF}});
            Bytes out; GameplayFilterStats st;
            CHECK(run_n(d, 4, f, out, st) == Status::ok && out == f);
        }
        // Default (no roster seen) keeps the Stage 4D two-hunter scope.
        Bytes out; GameplayFilterStats st;
        CHECK(run(d, frame(2, 2, {record(3, 3, 0x14)}), out, st) == Status::malformed_record);
        // Reliable stream with four participants: frames from every index in arbitrary chunks.
        GameplayFilterContext ctx; ctx.direction = d; ctx.participants = 4;
        GameplayStreamFilter stream(ctx);
        Bytes in, expected;
        for (unsigned sender = 0; sender < 4; ++sender) {
            const auto a = frame(2, sender, {movement(to_native, sender + 1), record(sender + 1, 1, 0x2C)});
            const auto b = frame(2, sender, {movement(!to_native, sender + 1), record(sender + 1, 1, 0x2C)});
            in.insert(in.end(), a.begin(), a.end()); expected.insert(expected.end(), b.begin(), b.end());
        }
        for (std::size_t at = 0; at < in.size(); at += 5) CHECK(stream.feed({in.data() + at, std::min<std::size_t>(5, in.size() - at)}, out) == Status::ok);
        CHECK(out == expected && !stream.failed() && stream.buffered() == 0);
        GameplayFilterContext three; three.direction = d; three.participants = 3;
        GameplayStreamFilter closed(three); Bytes o;
        const auto from3 = frame(2, 3, {record(4, 3, 0x14)});
        CHECK(closed.feed({from3.data(), from3.size()}, o) == Status::malformed_record && closed.failed());
    }
}

// Phase 2: the 4-byte QuestNet peer-status vector is forwarded byte for byte (never rewritten);
// PSP-to-native frames are counted, with the 5 (departed) and 6 (failed) entries of participants.
void peer_status_vector() {
    for (std::uint8_t p = 2; p <= 4; ++p) for (const auto d : {P2N, N2P}) {
        auto f = frame(1, 0, {Bytes{4, 0, 3, 0xFF}}, true);
        f[6] = 5; f[7] = 6; f[8] = 6; f[9] = 2;
        Bytes out; GameplayFilterStats st;
        CHECK(run_n(d, p, f, out, st) == Status::ok && out == f && st.frames_forwarded == 1);
        if (d == N2P) { CHECK(st.vectors_to_native == 0 && st.vector_departed_to_native == 0 && st.vector_failed_to_native == 0); continue; }
        CHECK(st.vectors_to_native == 1 && st.vector_departed_to_native == 1 && st.vector_failed_to_native == (p >= 3 ? 2U : 1U));
        // A frame without a vector, and a malformed frame, count nothing.
        st = {}; out.clear();
        CHECK(run_n(d, p, frame(1, 0, {Bytes{4, 0, 3, 0xFF}}), out, st) == Status::ok && st.vectors_to_native == 0);
        auto bad = f; bad.push_back(9); bad[0] = static_cast<std::uint8_t>(bad.size());
        st = {}; out.clear();
        CHECK(run_n(d, p, bad, out, st) == Status::malformed_record && st.vectors_to_native == 0 && st.vector_failed_to_native == 0);
    }
}

void suite() {
    supply_box_family7();
    monster_family8();
    compatible_records_unchanged();
    movement_translation();
    status_translation();
    vitals_translation();
    invalid_and_unresolved();
    stream_reassembly();
    four_hunters();
    peer_status_vector();
}
} // namespace
int main() { return test::run("mhnet.gameplay_filter", suite); }

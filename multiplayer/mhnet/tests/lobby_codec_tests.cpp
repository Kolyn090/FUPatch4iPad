#include "mhnet/lobby_codec.hpp"
#include "mhnet/identity.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <new>
#include <string>

// Isolated allocation fault injection in this test executable only.
namespace { bool fail_next_allocation{}; }
void* operator new(std::size_t size) {
    if (fail_next_allocation) {
        fail_next_allocation = false;
        throw std::bad_alloc();
    }
    if (void* pointer = std::malloc(size == 0 ? 1 : size)) return pointer;
    throw std::bad_alloc();
}
void operator delete(void* pointer) noexcept { std::free(pointer); }
void operator delete(void* pointer, std::size_t) noexcept { std::free(pointer); }

using namespace mhnet;
namespace {
struct Row {
    unsigned number;
    std::uint8_t family;
    std::uint8_t kind;
    std::uint16_t key;
    unsigned identities;
    bool count;
};
constexpr Row enabled[]{
    {0,2,0x10,0x6001,0,false}, {1,2,0x10,0x6002,0,false},
    {2,2,0x10,0x6003,0,false}, {3,2,0x10,0x6004,0,false},
    {7,2,0x10,0x6205,0,false}, {13,1,0x10,0x6601,0,false},
    {16,1,2,0x6603,0,false},
    {18,1,2,0x6604,0,false}, {19,1,1,0x6605,0,false},
    {29,1,2,0x6701,0,false},
    {31,1,0x10,0x6703,0,false}, {37,1,0x10,0x6708,0,false},
    {22,1,0x10,0x6507,1,false}, {24,1,0x10,0x6609,2,false},
    {27,1,0x10,0x660b,1,true},
};
constexpr Row unsupported[]{
    {14,1,0x10,0x6602,0,false}, {21,1,0x10,0x6606,0,false},
    {4,2,0x10,0x6005,0,false}, {5,2,0x10,0x6201,0,false},
    {6,2,0x10,0x6202,0,false}, {8,2,0x10,0x6101,0,false},
    {9,1,0x10,0x6401,0,false}, {10,1,0x10,0x6402,0,false},
    {11,1,0x10,0x6403,0,false}, {12,1,0x10,0x6404,0,false},
    {15,1,1,0x6603,0,false}, {17,1,1,0x6604,0,false},
    {20,1,2,0x6605,0,false}, {23,1,0x10,0x6608,0,false},
    {25,1,1,0x660a,0,false}, {26,1,2,0x660a,0,false},
    {28,1,1,0x6701,0,false}, {30,1,0x10,0x6702,0,false},
    {32,1,0x10,0x6704,0,false}, {33,1,1,0x6705,0,false},
    {34,1,2,0x6705,0,false}, {35,1,0x10,0x6706,0,false},
    {36,1,0x10,0x6707,0,false},
};
constexpr LobbyDirection directions[]{LobbyDirection::psp_to_native, LobbyDirection::native_to_psp};
const LobbyBytes sentinel{0xde,0xad,0xbe,0xef};
PeerConfig peer(std::uint8_t id) {
    return {{2,0x4d,0x48,0,0,id},{10,0,0,id},"peer" + std::to_string(id)};
}
LobbyInput view(const LobbyBytes& bytes) { return {bytes.data(), bytes.size()}; }
std::size_t header(LobbyDirection direction) { return direction == LobbyDirection::psp_to_native ? 20 : 30; }
LobbyDirection opposite(LobbyDirection direction) {
    return direction == LobbyDirection::psp_to_native ? LobbyDirection::native_to_psp : LobbyDirection::psp_to_native;
}
void write16(LobbyBytes& bytes, std::size_t offset, std::size_t value) {
    bytes.at(offset) = static_cast<std::uint8_t>(value >> 8U);
    bytes.at(offset + 1) = static_cast<std::uint8_t>(value & 255U);
}
unsigned read16(const LobbyBytes& bytes, std::size_t offset) {
    return static_cast<unsigned>(bytes.at(offset)) * 256U + bytes.at(offset + 1);
}
LobbyBytes hex(const std::string& text) {
    LobbyBytes bytes;
    int high = -1;
    for (const char ch : text) {
        if (ch == ' ' || ch == '\n') continue;
        const int nibble = ch >= '0' && ch <= '9' ? ch - '0' : ch - 'a' + 10;
        CHECK(nibble >= 0 && nibble <= 15);
        if (high < 0) high = nibble;
        else { bytes.push_back(static_cast<std::uint8_t>(high * 16 + nibble)); high = -1; }
    }
    CHECK(high == -1);
    return bytes;
}
void append(LobbyBytes& to, const LobbyBytes& from) { to.insert(to.end(), from.begin(), from.end()); }
LobbyBytes datagram(const LobbyBytes& record, std::uint32_t sequence = 0x89abcdefU) {
    LobbyBytes out{static_cast<std::uint8_t>(sequence >> 24U), static_cast<std::uint8_t>(sequence >> 16U),
                   static_cast<std::uint8_t>(sequence >> 8U), static_cast<std::uint8_t>(sequence)};
    append(out, record);
    return out;
}
LobbyBytes record(const Row& row, LobbyDirection format, bool broadcast = false) {
    const auto sh = header(format);
    const std::size_t identity_size = sh == 20 ? 10 : 18;
    const auto body = row.identities * identity_size + (row.count ? 1U : 0U);
    LobbyBytes out(sh + body, 0);
    out[0] = row.family; out[1] = row.kind;
    write16(out, 2, row.key); write16(out, 4, body);
    write16(out, 6, 0x9234); write16(out, 8, 0x8afe);
    const auto mac = broadcast ? kBroadcastMac : peer(3).mac;
    if (sh == 20) std::copy(mac.begin(), mac.end(), out.begin() + 10);
    else {
        NativePeerAlias alias{};
        CHECK((broadcast ? encode_broadcast(mac, alias) : encode_unicast(mac, alias)) == Status::ok);
        std::copy(alias.begin(), alias.end(), out.begin() + 10);
    }
    out[sh - 4] = 0xe7; out[sh - 3] = 0xaa; out[sh - 2] = 255; out[sh - 1] = 255;
    for (unsigned slot = 0; slot < row.identities; ++slot) {
        const auto offset = sh + slot * identity_size;
        const auto nested_mac = peer(slot == 0 ? 1 : 3).mac;
        write16(out, offset, sh == 20 ? 8 : 16);
        if (sh == 20) std::copy(nested_mac.begin(), nested_mac.end(), out.begin() + static_cast<std::ptrdiff_t>(offset + 2));
        else {
            NativePeerAlias alias{};
            CHECK(encode_unicast(nested_mac, alias) == Status::ok);
            std::copy(alias.begin(), alias.end(), out.begin() + static_cast<std::ptrdiff_t>(offset + 2));
        }
    }
    if (row.count) out.back() = 4;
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
    LobbyContext context(LobbyDirection direction) const {
        LobbyContext out{}; out.direction = direction; out.generation = generation; out.source = peer(2).mac;
        return out;
    }
    PeerSnapshot snapshot() const {
        PeerSnapshot out; CHECK(registry->snapshot(out) == Status::ok); return out;
    }
};
void failure(Fixture& f, const LobbyContext& context, LobbyInput input, Status expected, bool udp = false) {
    const auto before = f.snapshot();
    LobbyBytes out = sentinel;
    const auto result = udp ? translate_lobby_datagram(*f.registry, context, input, out) :
                              translate_lobby_record(*f.registry, context, input, out);
    CHECK(result.status == expected && result.records == 0);
    CHECK(out == sentinel);
    CHECK(test::same_snapshot(before, f.snapshot()));
}
void supported_rows() {
    Fixture f;
    const auto before = f.snapshot();
    std::array<bool, 38> covered{};
    for (const auto& row : enabled) {
        CHECK(!covered[row.number]); covered[row.number] = true;
        for (const auto direction : directions) {
            const auto context = f.context(direction);
            const auto input = record(row, direction);
            const auto expected = record(row, opposite(direction));
            LobbyBytes out = sentinel;
            const auto result = translate_lobby_record(*f.registry, context, view(input), out);
            CHECK(result.status == Status::ok && result.records == 1 && result.offset == input.size());
            CHECK(out == expected); // Includes every header byte, high bits and non-default repeat.
            CHECK(out.size() == header(opposite(direction)) + read16(out, 4));
            LobbyBytes back;
            CHECK(translate_lobby_record(*f.registry, f.context(opposite(direction)), view(out), back).status == Status::ok);
            CHECK(back == input);
            auto bad = input; write16(bad, 4, read16(bad, 4) + 1);
            failure(f, context, view(bad), Status::malformed_record);
            bad = input; bad.push_back(0); write16(bad, 4, read16(bad, 4) + 1);
            failure(f, context, view(bad), Status::malformed_record);
            bad = input; bad.pop_back(); failure(f, context, view(bad), Status::truncated);
            bad = input; bad.push_back(0); failure(f, context, view(bad), Status::malformed_record);
            for (const std::size_t offset : {std::size_t{0}, std::size_t{1}, std::size_t{2}}) {
                bad = input; bad[offset] = 0x7f;
                failure(f, context, view(bad), Status::unsupported_schema);
            }
            const auto packet = datagram(input);
            CHECK(translate_lobby_datagram(*f.registry, context, view(packet), out).status == Status::ok);
            CHECK(out == datagram(expected));
        }
    }
    for (const auto& row : unsupported) {
        CHECK(!covered[row.number]); covered[row.number] = true;
        for (const auto direction : directions) {
            const auto input = record(row, direction);
            failure(f, f.context(direction), view(input), Status::unsupported_schema);
            const auto udp = datagram(input);
            failure(f, f.context(direction), view(udp), Status::unsupported_schema, true);
        }
    }
    for (const bool found : covered) CHECK(found);
    CHECK(test::same_snapshot(before, f.snapshot()));
}
void golden_vectors() {
    Fixture f;
    const auto p = hex("00000000 01106507000a00010000 ffffffffffff0000ffff 0008024d480000010000");
    const auto n = hex("00000000 01106507001200010000 58585858585858585858585800000000 0000ffff "
                       "001030323464343830303030303100000000");
    CHECK(p.size() == 34 && n.size() == 52);
    LobbyBytes out;
    CHECK(translate_lobby_datagram(*f.registry, f.context(directions[0]), view(p), out).status == Status::ok && out == n);
    CHECK(translate_lobby_datagram(*f.registry, f.context(directions[1]), view(n), out).status == Status::ok && out == p);
    auto auxiliary = p; auxiliary[32] = 0xde; auxiliary[33] = 0xad;
    CHECK(translate_lobby_datagram(*f.registry, f.context(directions[0]), view(auxiliary), out).status == Status::ok && out == n);
    const auto canonical_native = out;
    CHECK(translate_lobby_datagram(*f.registry, f.context(directions[1]), view(canonical_native), out).status == Status::ok);
    CHECK(out == p && out != auxiliary); // Semantic identity preserved, auxiliary bytes canonicalized.

    // Test-only inspection of row28's structural fixture; no production bypass exists.
    const auto structural_p = hex("00000100 01016701000312340000 024d48000001 05aaffff 000203");
    const auto structural_n = hex("00000100 01016701000312340000 30323464343830303030303100000000 05aaffff 000203");
    CHECK(structural_p.size() == 27 && structural_n.size() == 37);
    CHECK(read16(structural_p, 8) == 3 && read16(structural_n, 8) == 3);
    CHECK(std::equal(structural_p.begin(), structural_p.begin() + 14, structural_n.begin()));
    CHECK(std::equal(structural_p.begin() + 20, structural_p.end(), structural_n.begin() + 30));
    NativePeerAlias alias{};
    CHECK(encode_unicast(structural_p.data() + 14, 6, alias) == Status::ok);
    CHECK(std::equal(alias.begin(), alias.end(), structural_n.begin() + 14));
    failure(f, f.context(directions[0]), view(structural_p), Status::unsupported_schema, true);
    failure(f, f.context(directions[1]), view(structural_n), Status::unsupported_schema, true);
}
void identity_and_policy() {
    Fixture f;
    for (const auto row_index : {12U,13U,14U}) {
        const auto& row = enabled[row_index];
        const auto canonical = record(row, directions[0], true);
        auto noncanonical = canonical;
        for (unsigned slot = 0; slot < row.identities; ++slot) {
            noncanonical[20 + slot * 10 + 8] = 0xde;
            noncanonical[20 + slot * 10 + 9] = 0xad;
        }
        LobbyBytes native, back;
        CHECK(translate_lobby_record(*f.registry, f.context(directions[0]), view(noncanonical), native).status == Status::ok);
        CHECK(native == record(row, directions[1], true));
        CHECK(translate_lobby_record(*f.registry, f.context(directions[1]), view(native), back).status == Status::ok);
        CHECK(back == canonical && back != noncanonical);
    }
    for (const auto direction : directions) {
        auto context = f.context(direction);
        auto input = record(enabled[12], direction, true);
        LobbyBytes out;
        CHECK(translate_lobby_record(*f.registry, context, view(input), out).status == Status::ok);
        CHECK(out == record(enabled[12], opposite(direction), true));
        for (const auto width : (direction == directions[0] ? std::initializer_list<unsigned>{6,7,9} :
                                                              std::initializer_list<unsigned>{15,17})) {
            auto bad = input; write16(bad, header(direction), width);
            failure(f, context, view(bad), Status::malformed_record);
        }
        auto bad = input;
        if (direction == directions[0]) {
            const auto unknown = peer(4).mac;
            std::copy(unknown.begin(), unknown.end(), bad.begin() + 10);
        }
        else {
            NativePeerAlias alias{}; CHECK(encode_unicast(peer(4).mac, alias) == Status::ok);
            std::copy(alias.begin(), alias.end(), bad.begin() + 10);
        }
        failure(f, context, view(bad), Status::missing_membership);
        bad = input;
        const auto nested = header(direction) + 2;
        if (direction == directions[0]) {
            const auto unknown = peer(4).mac;
            std::copy(unknown.begin(), unknown.end(), bad.begin() + static_cast<std::ptrdiff_t>(nested));
        } else {
            NativePeerAlias alias{}; CHECK(encode_unicast(peer(4).mac, alias) == Status::ok);
            std::copy(alias.begin(), alias.end(), bad.begin() + static_cast<std::ptrdiff_t>(nested));
        }
        failure(f, context, view(bad), Status::missing_membership);
        bad = input; bad[header(direction) + 2] = 0xff;
        failure(f, context, view(bad), direction == directions[0] ? Status::invalid_mac : Status::invalid_alias);
        if (direction == directions[1]) {
            bad = input; bad[nested] = 'A'; failure(f, context, view(bad), Status::invalid_alias);
            bad = input; bad[nested + 15] = 1; failure(f, context, view(bad), Status::invalid_alias);
            bad = input; bad[25] = 1; failure(f, context, view(bad), Status::invalid_alias);
        }
        auto count = record(enabled[14], direction);
        for (std::uint8_t value = 0; value <= 4; ++value) {
            count.back() = value;
            CHECK(translate_lobby_record(*f.registry, context, view(count), out).status == Status::ok && out.back() == value);
        }
        for (const std::uint8_t value : {std::uint8_t{5}, std::uint8_t{255}}) {
            count.back() = value; failure(f, context, view(count), Status::malformed_record);
        }
        context.source = peer(1).mac;
        failure(f, context, view(input), Status::local_identity);
        context.allow_local_source = true;
        CHECK(translate_lobby_record(*f.registry, context, view(input), out).status == Status::ok);
        context.source = peer(4).mac;
        failure(f, context, view(input), Status::missing_membership);
        context.source = kBroadcastMac;
        failure(f, context, view(input), Status::invalid_mac);
    }
    // Retiring references require an exact per-key, per-slot, per-MAC caller permit.
    CHECK(f.registry->remove(f.generation, peer(3).mac) == Status::ok);
    for (const auto direction : directions) {
        auto context = f.context(direction);
        auto input = record(enabled[12], direction, true);
        const auto offset = header(direction) + 2;
        if (direction == directions[0]) {
            const auto mac = peer(3).mac;
            std::copy(mac.begin(), mac.end(), input.begin() + static_cast<std::ptrdiff_t>(offset));
        } else {
            NativePeerAlias alias{}; CHECK(encode_unicast(peer(3).mac, alias) == Status::ok);
            std::copy(alias.begin(), alias.end(), input.begin() + static_cast<std::ptrdiff_t>(offset));
        }
        failure(f, context, view(input), Status::missing_membership);
        context.retiring_permit_count = 1;
        context.retiring_permits[0] = {0x6609, 1, peer(3).mac};
        failure(f, context, view(input), Status::missing_membership);
        context.retiring_permits[0] = {0x6507, 0, peer(3).mac};
        LobbyBytes out;
        CHECK(translate_lobby_record(*f.registry, context, view(input), out).status == Status::ok);
        context.source = peer(3).mac;
        failure(f, context, view(input), Status::missing_membership); // Source always active.
        context.source = peer(2).mac;
        auto targeted = input;
        const auto mac = peer(3).mac;
        if (direction == directions[0]) std::copy(mac.begin(), mac.end(), targeted.begin() + 10);
        else {
            NativePeerAlias alias{}; CHECK(encode_unicast(mac, alias) == Status::ok);
            std::copy(alias.begin(), alias.end(), targeted.begin() + 10);
        }
        failure(f, context, view(targeted), Status::missing_membership); // Header routing stays active-only.
        context.retiring_permit_count = 3;
        failure(f, context, view(input), Status::invalid_argument);
        context.retiring_permit_count = 1;
        context.retiring_permits[0] = {0x6402, 0, peer(3).mac};
        failure(f, context, view(input), Status::invalid_argument);
        context.retiring_permits[0] = {0x6507, 0, peer(3).mac};
        context.retiring_permits[1] = context.retiring_permits[0];
        context.retiring_permit_count = 2;
        failure(f, context, view(input), Status::invalid_argument);
        context.retiring_permit_count = 1;
        context.retiring_permits[0].mac = kBroadcastMac;
        failure(f, context, view(input), Status::invalid_argument);
        // The second identity of row24 can be permitted independently of the first.
        auto pair = record(enabled[13], direction, true);
        context.retiring_permits[0] = {0x6609, 0, peer(3).mac};
        failure(f, context, view(pair), Status::missing_membership);
        context.retiring_permits[0].identity_slot = 1;
        CHECK(translate_lobby_record(*f.registry, context, view(pair), out).status == Status::ok);
        CHECK(out == record(enabled[13], opposite(direction), true));
        auto counted = record(enabled[14], direction, true);
        std::copy_n(input.data() + header(direction), counted.size() - header(direction) - 1,
                    counted.begin() + static_cast<std::ptrdiff_t>(header(direction)));
        context.retiring_permits[0] = {0x660b, 0, peer(3).mac};
        CHECK(translate_lobby_record(*f.registry, context, view(counted), out).status == Status::ok && out.back() == 4);
    }
}
void bounds_and_transactions() {
    Fixture f;
    for (const auto direction : directions) {
        const auto context = f.context(direction);
        const auto input = record(enabled[0], direction);
        failure(f, context, {nullptr, 1}, Status::invalid_argument);
        failure(f, context, {nullptr, 0}, Status::truncated);
        failure(f, context, {input.data(), std::numeric_limits<std::size_t>::max()}, Status::too_large, true);
        for (std::size_t size = 0; size < 4 + header(direction); ++size) {
            const auto udp = datagram(input);
            failure(f, context, {udp.data(), size}, Status::truncated, true);
        }
        auto bad = input; bad[header(direction) - 1] = 0;
        failure(f, context, view(bad), Status::malformed_record);
        bad = input; write16(bad, 4, 65535); failure(f, context, view(bad), Status::too_large);
        bad = input; write16(bad, 4, 769); failure(f, context, view(bad), Status::too_large);
        bad = input; bad.resize(header(direction) + 768); write16(bad, 4, 768);
        failure(f, context, view(bad), Status::malformed_record);
        bad.push_back(0); failure(f, context, view(bad), Status::too_large);
        auto udp = datagram(input); udp.push_back(0);
        failure(f, context, view(udp), Status::truncated, true);
        udp = datagram(input); append(udp, record(unsupported[0], direction));
        failure(f, context, view(udp), Status::unsupported_schema, true);
        bad = input; bad[header(direction) - 2] = 0;
        udp = datagram(input); append(udp, bad);
        failure(f, context, view(udp), Status::malformed_record, true);
        auto invalid_context = context; invalid_context.direction = static_cast<LobbyDirection>(255);
        failure(f, invalid_context, view(input), Status::invalid_argument);
        for (const std::uint32_t sequence : {0U, 1U, 0x80000000U, 0xfffffffeU, 0xffffffffU, 0U}) {
            const auto packet = datagram(record(enabled[12], direction), sequence);
            LobbyBytes out, repeat;
            CHECK(translate_lobby_datagram(*f.registry, context, view(packet), out).status == Status::ok);
            CHECK(translate_lobby_datagram(*f.registry, context, view(packet), repeat).status == Status::ok);
            CHECK(out == repeat && std::equal(packet.begin(), packet.begin() + 4, out.begin()));
        }
    }
    // Exactly8192 target bytes:260 empty +4 identity +4 identity/count records.
    LobbyBytes psp = datagram({});
    for (unsigned i = 0; i < 260; ++i) append(psp, record(enabled[0], directions[0]));
    for (unsigned i = 0; i < 4; ++i) append(psp, record(enabled[12], directions[0]));
    for (unsigned i = 0; i < 4; ++i) append(psp, record(enabled[14], directions[0]));
    LobbyBytes native;
    auto result = translate_lobby_datagram(*f.registry, f.context(directions[0]), view(psp), native);
    CHECK(result.status == Status::ok && result.records == 268 && native.size() == 8192);
    LobbyBytes back;
    CHECK(translate_lobby_datagram(*f.registry, f.context(directions[1]), view(native), back).status == Status::ok && back == psp);
    auto expanded = psp; append(expanded, record(enabled[0], directions[0]));
    CHECK(expanded.size() < 8192);
    failure(f, f.context(directions[0]), view(expanded), Status::too_large, true);
    native.push_back(0); failure(f, f.context(directions[1]), view(native), Status::too_large, true);
    // In-place caller storage remains safe: input is borrowed until final publish.
    auto in_place = datagram(record(enabled[12], directions[0]));
    CHECK(translate_lobby_datagram(*f.registry, f.context(directions[0]), view(in_place), in_place).status == Status::ok);
    CHECK(in_place == datagram(record(enabled[12], directions[1])));
    const auto context = f.context(directions[0]);
    const auto valid = record(enabled[0], directions[0]);
    const auto before = f.snapshot();
    LobbyBytes out = sentinel;
    fail_next_allocation = true;
    result = translate_lobby_record(*f.registry, context, view(valid), out);
    const bool fault_consumed = !fail_next_allocation;
    fail_next_allocation = false;
    CHECK(fault_consumed && result.status == Status::resource_exhausted);
    CHECK(out == sentinel && test::same_snapshot(before, f.snapshot()));
    const auto packet = datagram(valid);
    fail_next_allocation = true;
    result = translate_lobby_datagram(*f.registry, context, view(packet), out);
    const bool datagram_fault = !fail_next_allocation;
    fail_next_allocation = false;
    CHECK(datagram_fault && result.status == Status::resource_exhausted && out == sentinel);
    SyntheticLobbyRecordStream allocation_stream(*f.registry);
    fail_next_allocation = true;
    result = allocation_stream.feed(context, view(valid), out);
    const bool stream_fault = !fail_next_allocation;
    fail_next_allocation = false;
    CHECK(stream_fault && result.status == Status::resource_exhausted && out == sentinel);
    CHECK(allocation_stream.buffered_bytes() == 0);
    CHECK(test::same_snapshot(before, f.snapshot()));
    CHECK(f.registry->reset(f.generation) == Status::ok);
    failure(f, context, view(valid), Status::stale_generation);
    auto inactive = context; inactive.generation = f.registry->generation();
    failure(f, inactive, view(valid), Status::missing_membership);
}
void stream_harness() {
    Fixture f;
    for (const auto direction : directions) {
        const auto context = f.context(direction);
        for (const auto row_index : {0U,12U,13U,14U}) {
            const auto input = record(enabled[row_index], direction);
            const auto expected = record(enabled[row_index], opposite(direction));
            for (std::size_t split = 0; split <= input.size(); ++split) {
                SyntheticLobbyRecordStream stream(*f.registry);
                LobbyBytes first, second;
                CHECK(stream.feed(context, {input.data(), split}, first).status == Status::ok);
                CHECK(stream.feed(context, {input.data() + split, input.size() - split}, second).status == Status::ok);
                append(first, second); CHECK(first == expected);
                CHECK(stream.buffered_bytes() == 0);
                CHECK(stream.finish(context, second).status == Status::ok && second.empty());
                CHECK(stream.feed(context, {}, second).status == Status::invalid_state);
                if (split > 0 && split < input.size()) {
                    SyntheticLobbyRecordStream partial(*f.registry);
                    CHECK(partial.feed(context, {input.data(), split}, second).status == Status::ok && second.empty());
                    second = sentinel;
                    CHECK(partial.finish(context, second).status == Status::truncated && second == sentinel);
                }
            }
            SyntheticLobbyRecordStream bytewise(*f.registry);
            LobbyBytes all;
            for (std::size_t i = 0; i < input.size(); ++i) {
                LobbyBytes part;
                const auto result = bytewise.feed(context, {input.data() + i, 1}, part);
                CHECK(result.status == Status::ok);
                CHECK(i + 1 == input.size() || part.empty());
                append(all, part);
            }
            CHECK(all == expected);
        }
        const auto one = record(enabled[12], direction);
        const auto two = record(enabled[13], direction);
        const auto target_one = record(enabled[12], opposite(direction));
        const auto target_two = record(enabled[13], opposite(direction));
        auto combined = one; append(combined, two); combined.push_back(one[0]);
        SyntheticLobbyRecordStream stream(*f.registry);
        LobbyBytes out;
        CHECK(stream.feed(context, view(combined), out).status == Status::ok);
        auto expected = target_one; append(expected, target_two);
        CHECK(out == expected && stream.buffered_bytes() == 1);
        out = sentinel;
        CHECK(stream.finish(context, out).status == Status::truncated && out == sentinel);
        CHECK(stream.feed(context, view(one), out).status == Status::invalid_state && out == sentinel);
        stream.reset(context);
        CHECK(stream.feed(context, view(one), out).status == Status::ok && out == target_one);
        stream.reset(); CHECK(stream.stream_count() == 0 && stream.buffered_bytes() == 0);
        combined = one; append(combined, record(unsupported[0], direction)); out = sentinel;
        CHECK(stream.feed(context, view(combined), out).status == Status::unsupported_schema && out == sentinel);
        CHECK(stream.buffered_bytes() == 0);
        stream.reset(context);
        auto bad = two; bad[header(direction) - 1] = 0;
        combined = one; append(combined, bad);
        CHECK(stream.feed(context, view(combined), out).status == Status::malformed_record && out == sentinel);
        stream.reset(context);
        bad = one; write16(bad, 4, 65535);
        CHECK(stream.feed(context, {bad.data(), header(direction)}, out).status == Status::too_large && out == sentinel);
        stream.reset(context);
        LobbyBytes huge(8193, 0);
        CHECK(stream.feed(context, view(huge), out).status == Status::too_large && out == sentinel);
        stream.reset(context);
        CHECK(stream.feed(context, {nullptr, 1}, out).status == Status::invalid_argument && out == sentinel);
    }
    const auto a = f.context(directions[0]);
    auto b = a; b.source = peer(3).mac;
    auto c = f.context(directions[1]);
    const auto pa = record(enabled[12], a.direction);
    const auto pc = record(enabled[13], c.direction);
    SyntheticLobbyRecordStream isolated(*f.registry);
    LobbyBytes out;
    CHECK(isolated.feed(a, {pa.data(), 1}, out).status == Status::ok && out.empty());
    CHECK(isolated.feed(b, {pa.data(), 2}, out).status == Status::ok && out.empty());
    CHECK(isolated.feed(c, {pc.data(), 3}, out).status == Status::ok && out.empty());
    CHECK(isolated.stream_count() == 3 && isolated.buffered_bytes() == 6);
    CHECK(isolated.feed(b, {pa.data() + 2, pa.size() - 2}, out).status == Status::ok);
    CHECK(out == record(enabled[12], opposite(b.direction)));
    CHECK(isolated.feed(c, {pc.data() + 3, pc.size() - 3}, out).status == Status::ok);
    CHECK(out == record(enabled[13], opposite(c.direction)));
    CHECK(isolated.feed(a, {pa.data() + 1, pa.size() - 1}, out).status == Status::ok);
    CHECK(out == record(enabled[12], opposite(a.direction)));
    SyntheticLobbyRecordStream limited(*f.registry, 1);
    CHECK(limited.feed(a, {pa.data(), 1}, out).status == Status::ok);
    out = sentinel;
    CHECK(limited.feed(b, {pa.data(), 1}, out).status == Status::capacity_reached && out == sentinel);
    CHECK(limited.stream_count() == 1 && limited.buffered_bytes() == 1);
    for (const std::size_t limit : {std::size_t{0}, kMaxLobbyStreams + 1}) {
        SyntheticLobbyRecordStream invalid(*f.registry, limit);
        CHECK(invalid.feed(a, {}, out).status == Status::invalid_argument && out == sentinel);
    }
    auto policy = a; policy.allow_local_source = true;
    CHECK(limited.feed(policy, {}, out).status == Status::invalid_state && out == sentinel);
    limited.reset();
    CHECK(limited.feed(a, {pa.data(), 1}, out).status == Status::ok);
    const auto old = a;
    CHECK(f.registry->reset(f.generation) == Status::ok);
    CHECK(f.registry->begin_membership(f.generation) == Status::ok);
    CHECK(f.registry->connect(f.generation, peer(2)) == Status::ok);
    out = sentinel;
    CHECK(limited.feed(old, {}, out).status == Status::stale_generation && out == sentinel);
    CHECK(limited.stream_count() == 0 && limited.buffered_bytes() == 0);
    auto fresh = a; fresh.generation = f.generation;
    CHECK(limited.feed(fresh, view(pa), out).status == Status::missing_membership && out == sentinel);
    CHECK(f.registry->connect(f.generation, peer(3)) == Status::ok);
    limited.reset(fresh);
    CHECK(limited.feed(fresh, view(pa), out).status == Status::ok);
    CHECK(out == record(enabled[12], directions[1]));
    // Aggregate expansion is also bounded for one synthetic feed.
    limited.reset();
    LobbyBytes many;
    for (unsigned i = 0; i < 300; ++i) append(many, record(enabled[0], directions[0]));
    out = sentinel;
    CHECK(limited.feed(fresh, view(many), out).status == Status::too_large && out == sentinel);
    CHECK(limited.buffered_bytes() == 0);
    // Current-generation source removal drops its partial accumulator.
    SyntheticLobbyRecordStream removed(*f.registry);
    auto removed_context = fresh; removed_context.source = peer(3).mac;
    CHECK(removed.feed(removed_context, {pa.data(), 1}, out).status == Status::ok);
    CHECK(f.registry->remove(f.generation, peer(3).mac) == Status::ok);
    out = sentinel;
    CHECK(removed.feed(removed_context, {}, out).status == Status::missing_membership && out == sentinel);
    CHECK(removed.stream_count() == 0 && removed.buffered_bytes() == 0);
}
void suite() {
    static_assert(static_cast<unsigned>(Status::resource_exhausted) == 19);
    supported_rows(); golden_vectors(); identity_and_policy(); bounds_and_transactions(); stream_harness();
}
} // namespace
int main() { return test::run("lobby codec", suite); }

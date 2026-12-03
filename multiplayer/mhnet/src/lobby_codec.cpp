#include "mhnet/lobby_codec.hpp"

#include "mhnet/identity.hpp"

#include <algorithm>
#include <new>
#include <utility>

namespace mhnet {
namespace {
struct Schema {
    std::uint8_t family;
    std::uint8_t kind;
    std::uint16_t key;
    std::uint8_t identities;
    bool count;
};
constexpr std::array<Schema, 17> schemas{{
    {2, 0x10, 0x6001, 0, false}, {2, 0x10, 0x6002, 0, false},
    {2, 0x10, 0x6003, 0, false}, {2, 0x10, 0x6004, 0, false},
    {2, 0x10, 0x6205, 0, false}, {1, 0x10, 0x6601, 0, false},
    {1, 0x10, 0x6602, 0, false}, {1, 0x02, 0x6603, 0, false},
    {1, 0x02, 0x6604, 0, false}, {1, 0x01, 0x6605, 0, false},
    {1, 0x10, 0x6606, 0, false}, {1, 0x02, 0x6701, 0, false},
    {1, 0x10, 0x6703, 0, false}, {1, 0x10, 0x6708, 0, false},
    {1, 0x10, 0x6507, 1, false}, {1, 0x10, 0x6609, 2, false},
    {1, 0x10, 0x660b, 1, true},
}};

// Stage 4B.5 experimental minimum Gathering Hall schemas (STAGE4B_LOBBY_SCHEMAS.md).
// Enabled only by LobbyContext::experimental_hall; each body size is exact per platform.
enum class HallBody : std::uint8_t { participant, minidata, message };
enum class HallDestination : std::uint8_t { broadcast, unicast };
struct HallSchema {
    std::uint16_t key;
    std::uint8_t family;
    std::uint8_t kind;
    std::uint8_t repeat;
    HallBody body;
    HallDestination destination;
    bool hall_full_status; // 0x6202 may carry 0x8072 (hall full) besides 0.
};
constexpr std::array<HallSchema, 6> hall_schemas{{
    {0x6005, 2, 0x10, 2, HallBody::participant, HallDestination::unicast, false},
    {0x6201, 2, 0x10, 2, HallBody::participant, HallDestination::broadcast, false},
    {0x6202, 2, 0x10, 2, HallBody::participant, HallDestination::unicast, true},
    {0x6101, 2, 0x10, 5, HallBody::minidata, HallDestination::broadcast, false},
    {0x6402, 1, 0x10, 0, HallBody::message, HallDestination::broadcast, false},
    {0x6404, 1, 0x10, 0, HallBody::message, HallDestination::unicast, false},
}};
constexpr std::size_t kDescriptorBytes = 18;
constexpr std::size_t kPspMinidata = 0xA0;
constexpr std::size_t kNativeMinidata = 0xBA;
constexpr std::size_t kMinidataGame = 0x79;       // Builder-written game fields 0x00..0x78.
constexpr std::size_t kMinidataCallerEnd = 0x7C;  // 0x79..0x7B: unwritten caller bytes, zero-filled.
constexpr std::size_t kPspSeat = 0x8C;            // PSP hall-seat claim; no native field.
constexpr std::size_t kPspFlag = 0x9E, kPspStatus = 0x9F;
constexpr std::size_t kNativeFlag = 0xB8, kNativeStatus = 0xB9;
constexpr std::uint8_t kMaxLobbyStatus = 5;
constexpr std::uint16_t kHallFull = 0x8072;
constexpr std::size_t kHallPayload = 16;          // Types 10/15 nested payload slot.
// Nested message bodies: D(2+18) + X(2 + header + payload).
constexpr std::size_t message_body(bool psp, std::size_t payload) noexcept {
    return 2 + kDescriptorBytes + 2 + (psp ? 12U : 20U) + payload;
}
std::size_t hall_body(const HallSchema& schema, bool psp, std::size_t payload) noexcept {
    switch (schema.body) {
    case HallBody::participant: return 2 + kDescriptorBytes + 2 + (psp ? kPspMinidata : kNativeMinidata);
    case HallBody::minidata: return 2 + (psp ? kPspMinidata : kNativeMinidata);
    case HallBody::message: return message_body(psp, payload);
    }
    return 0;
}

bool valid_direction(LobbyDirection direction) noexcept {
    return direction == LobbyDirection::psp_to_native || direction == LobbyDirection::native_to_psp;
}
bool from_psp(const LobbyContext& context) noexcept {
    return context.direction == LobbyDirection::psp_to_native;
}
std::size_t source_header(const LobbyContext& context) noexcept { return from_psp(context) ? 20 : 30; }
std::size_t target_header(const LobbyContext& context) noexcept { return from_psp(context) ? 30 : 20; }
std::uint16_t be16(const std::uint8_t* bytes) noexcept {
    return static_cast<std::uint16_t>(static_cast<unsigned>(bytes[0]) * 256U + bytes[1]);
}
void put_be16(std::uint8_t* bytes, std::size_t value) noexcept {
    bytes[0] = static_cast<std::uint8_t>(value >> 8U);
    bytes[1] = static_cast<std::uint8_t>(value & 255U);
}
LobbyResult error(Status status, std::size_t offset = 0) noexcept { return {status, offset, 0}; }
Status member_status(Status status) noexcept {
    return status == Status::not_found || status == Status::invalid_state ? Status::missing_membership : status;
}
Status validate_context(const PeerRegistry& registry, const LobbyContext& context) {
    if (!valid_direction(context.direction) || context.retiring_permit_count > context.retiring_permits.size()) {
        return Status::invalid_argument;
    }
    for (std::size_t i = 0; i < context.retiring_permit_count; ++i) {
        const auto& permit = context.retiring_permits[i];
        if (!is_valid_unicast(permit.mac) ||
            (!((permit.key == 0x6507 || permit.key == 0x660b) && permit.identity_slot == 0) &&
             !(permit.key == 0x6609 && permit.identity_slot < 2))) {
            return Status::invalid_argument;
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (context.retiring_permits[j].key == permit.key &&
                context.retiring_permits[j].identity_slot == permit.identity_slot) return Status::invalid_argument;
        }
    }
    PeerEntry source{};
    const auto status = member_status(registry.lookup_active(context.generation, context.source, source));
    if (status != Status::ok) return status;
    return source.local && !context.allow_local_source ? Status::local_identity : Status::ok;
}
Status input_status(LobbyInput input, std::size_t limit) noexcept {
    if (input.size > limit) return Status::too_large;
    if (input.size != 0 && input.data == nullptr) return Status::invalid_argument;
    return Status::ok;
}
bool same_key(const LobbyContext& a, const LobbyContext& b) noexcept {
    return a.generation == b.generation && a.source == b.source && a.direction == b.direction;
}
bool same_policy(const LobbyContext& a, const LobbyContext& b) noexcept {
    if (a.allow_local_source != b.allow_local_source || a.experimental_hall != b.experimental_hall ||
        a.retiring_permit_count != b.retiring_permit_count) return false;
    for (std::size_t i = 0; i < a.retiring_permit_count; ++i) {
        const auto& x = a.retiring_permits[i];
        const auto& y = b.retiring_permits[i];
        if (x.key != y.key || x.identity_slot != y.identity_slot || x.mac != y.mac) return false;
    }
    return true;
}
struct RecordInfo {
    const Schema* schema{};
    std::size_t source_size{};
    std::size_t target_body{};
    const HallSchema* hall{};
    std::size_t hall_payload{}; // Nested payload bytes for HallBody::message.
};

// Experimental header gate: exact family/kind/key, repeat, status and fixed body size.
LobbyResult inspect_hall_header(const LobbyContext& context, LobbyInput input, std::size_t header,
                                std::size_t body, RecordInfo& info) noexcept {
    const auto key = be16(input.data + 2);
    const auto hall = std::find_if(hall_schemas.begin(), hall_schemas.end(), [&](const HallSchema& candidate) {
        return candidate.family == input.data[0] && candidate.kind == input.data[1] && candidate.key == key;
    });
    if (hall == hall_schemas.end()) return error(Status::unsupported_schema);
    const bool psp = from_psp(context);
    std::size_t payload = 0;
    if (hall->body == HallBody::message) {
        // Type 14 request: one residue byte on either carrier; types 10/15: 16-byte slot.
        if (body == message_body(psp, kHallPayload)) payload = kHallPayload;
        else if (body == message_body(psp, 1)) payload = 1;
        else return error(Status::malformed_record, 4);
    } else if (body != hall_body(*hall, psp, 0)) {
        return error(Status::malformed_record, 4);
    }
    if (input.data[header - 2] != 255 || input.data[header - 1] != 255) return error(Status::malformed_record, header - 2);
    if (input.data[header - 4] != hall->repeat) return error(Status::malformed_record, header - 4);
    const auto status = be16(input.data + 8);
    if (status != 0 && !(hall->hall_full_status && status == kHallFull)) return error(Status::malformed_record, 8);
    info = {nullptr, header + body, hall_body(*hall, !psp, payload), &*hall, payload};
    return {};
}

// Only reads a complete fixed header. Body/schema caps are checked before allocation.
LobbyResult inspect_header(const LobbyContext& context, LobbyInput input, RecordInfo& info) noexcept {
    const auto header = source_header(context);
    if (input.size < header) return error(Status::truncated);
    const auto body = be16(input.data + 4);
    if (body > kMaxLobbyBodyBytes) return error(Status::too_large, 4);
    const auto key = be16(input.data + 2);
    const auto schema = std::find_if(schemas.begin(), schemas.end(), [&](const Schema& candidate) {
        return candidate.family == input.data[0] && candidate.kind == input.data[1] && candidate.key == key;
    });
    if (schema == schemas.end()) {
        if (!context.experimental_hall) return error(Status::unsupported_schema);
        return inspect_hall_header(context, input, header, body, info);
    }
    const std::size_t source_identity = from_psp(context) ? 10 : 18;
    const std::size_t target_identity = from_psp(context) ? 18 : 10;
    const auto expected_body = schema->identities * source_identity + (schema->count ? 1U : 0U);
    if (body != expected_body) return error(Status::malformed_record, 4);
    if (input.data[header - 2] != 255 || input.data[header - 1] != 255) {
        return error(Status::malformed_record, header - 2);
    }
    // header<=30, body<=768: sums below are bounded independently of caller size_t.
    const auto target_body = schema->identities * target_identity + (schema->count ? 1U : 0U);
    if (target_body > kMaxLobbyBodyBytes) return error(Status::too_large, 4);
    info = {&*schema, header + body, target_body};
    return {};
}

Status map_header_identity(const PeerRegistry& registry, const LobbyContext& context,
                           const std::uint8_t* source, std::uint8_t* target) noexcept {
    MacAddress mac{};
    NativePeerAlias alias{};
    if (from_psp(context)) {
        std::copy_n(source, mac.size(), mac.begin());
        if (mac == kBroadcastMac) {
            const auto status = encode_broadcast(mac, alias);
            if (status != Status::ok) return status;
        } else {
            const auto status = member_status(registry.alias_for_unicast(context.generation, mac, alias));
            if (status != Status::ok) return status;
        }
        std::copy(alias.begin(), alias.end(), target);
    } else {
        std::copy_n(source, alias.size(), alias.begin());
        if (alias == kBroadcastAlias) {
            const auto status = decode_broadcast(alias, mac);
            if (status != Status::ok) return status;
        } else {
            const auto status = member_status(registry.mac_for_unicast(context.generation, alias, mac));
            if (status != Status::ok) return status;
        }
        std::copy(mac.begin(), mac.end(), target);
    }
    return Status::ok;
}

Status nested_member(const PeerRegistry& registry, const LobbyContext& context, std::uint16_t key,
                      std::uint8_t slot, const MacAddress& mac, NativePeerAlias& alias) {
    auto status = registry.alias_for_unicast(context.generation, mac, alias);
    if (status != Status::not_found) return member_status(status);
    for (std::size_t i = 0; i < context.retiring_permit_count; ++i) {
        const auto& permit = context.retiring_permits[i];
        if (permit.key == key && permit.identity_slot == slot && permit.mac == mac) {
            PeerEntry reference{};
            status = registry.lookup_reference(context.generation, mac, reference);
            if (status == Status::ok) alias = reference.alias;
            return member_status(status);
        }
    }
    return Status::missing_membership;
}

bool is_broadcast_destination(const LobbyContext& context, const std::uint8_t* destination) noexcept {
    if (from_psp(context)) return std::equal(kBroadcastMac.begin(), kBroadcastMac.end(), destination);
    return std::equal(kBroadcastAlias.begin(), kBroadcastAlias.end(), destination);
}

// Hunter-name descriptor: 9 LE16 units, NUL required within them. Native->PSP accepts only
// printable ASCII before the NUL (PSP repertoire beyond ASCII unknown); never substituted.
// PSP->native additionally requires well-formed UTF-16 before the NUL: each high surrogate
// (D800..DBFF) must be followed by a low surrogate (DC00..DFFF); lone surrogates are rejected.
Status check_descriptor(const LobbyContext& context, const std::uint8_t* descriptor) noexcept {
    bool expect_low = false;
    for (std::size_t unit = 0; unit < kDescriptorBytes / 2; ++unit) {
        const unsigned value = descriptor[unit * 2] + 256U * descriptor[unit * 2 + 1];
        const bool high = value >= 0xd800 && value <= 0xdbff, low = value >= 0xdc00 && value <= 0xdfff;
        if (expect_low) {
            if (!low) return Status::malformed_record; // Also rejects a high surrogate before NUL.
            expect_low = false;
            continue;
        }
        if (value == 0) return Status::ok;
        if (!from_psp(context) && (value < 0x20 || value > 0x7e)) return Status::malformed_record;
        if (low) return Status::malformed_record;
        expect_low = high;
    }
    return Status::malformed_record;
}

// IEEE-754 single precision, little-endian on both builds: reject NaN and infinity only.
bool finite_f32(const std::uint8_t* bytes) noexcept {
    const std::uint32_t bits = static_cast<std::uint32_t>(bytes[0]) | (static_cast<std::uint32_t>(bytes[1]) << 8U) |
                               (static_cast<std::uint32_t>(bytes[2]) << 16U) | (static_cast<std::uint32_t>(bytes[3]) << 24U);
    return (bits & 0x7f800000U) != 0x7f800000U;
}

// Shared 0x6101/participant minidata conversion; source points at the BE16 length.
Status convert_minidata(const LobbyContext& context, const std::uint8_t* source, std::uint8_t* target) noexcept {
    const bool psp = from_psp(context);
    const std::size_t source_size = psp ? kPspMinidata : kNativeMinidata;
    const std::size_t target_size = psp ? kNativeMinidata : kPspMinidata;
    if (be16(source) != source_size) return Status::malformed_record;
    const auto* in = source + 2;
    auto* out = target + 2;
    const std::size_t flag = psp ? kPspFlag : kNativeFlag, status = psp ? kPspStatus : kNativeStatus;
    // Gap between unwritten caller bytes and lobby-owned bytes must be zero; PSP seat excepted.
    for (std::size_t i = kMinidataCallerEnd; i < flag; ++i) {
        if (psp && i == kPspSeat) continue;
        if (in[i] != 0) return Status::malformed_record;
    }
    if (in[status] > kMaxLobbyStatus) return Status::malformed_record;
    put_be16(target, target_size);
    std::fill(out, out + target_size, std::uint8_t{0}); // Includes 0x79..0x7B and PSP seat = 0 (no claim).
    std::copy_n(in, kMinidataGame, out);                 // Game fields incl. the 64-bit save ID at 0x71.
    out[psp ? kNativeFlag : kPspFlag] = in[flag];
    out[psp ? kNativeStatus : kPspStatus] = in[status];
    return Status::ok;
}

LobbyResult convert_hall_record(const PeerRegistry& registry, const LobbyContext& context,
                                LobbyInput input, const RecordInfo& info, LobbyBytes& out) {
    const auto sh = source_header(context);
    const auto th = target_header(context);
    const bool psp = from_psp(context);
    if (input.size < info.source_size) return error(Status::truncated, input.size);
    const auto& hall = *info.hall;
    const bool broadcast = is_broadcast_destination(context, input.data + 10);
    if (broadcast != (hall.destination == HallDestination::broadcast)) return error(Status::malformed_record, 10);
    LobbyBytes result(th + info.target_body, 0);
    std::copy_n(input.data, 10, result.begin());
    put_be16(result.data() + 4, info.target_body);
    auto status = map_header_identity(registry, context, input.data + 10, result.data() + 10);
    if (status != Status::ok) return error(status, 10);
    std::copy_n(input.data + sh - 4, 4, result.begin() + static_cast<std::ptrdiff_t>(th - 4));
    const auto* in = input.data + sh;
    auto* body = result.data() + th;
    if (hall.body == HallBody::minidata) {
        status = convert_minidata(context, in, body);
        if (status != Status::ok) return error(status, sh);
        out = std::move(result);
        return {Status::ok, info.source_size, 1};
    }
    // D: BE16(18) + 18-byte hunter-name descriptor, copied unchanged after validation.
    if (be16(in) != kDescriptorBytes) return error(Status::malformed_record, sh);
    status = check_descriptor(context, in + 2);
    if (status != Status::ok) return error(status, sh + 2);
    std::copy_n(in, 2 + kDescriptorBytes, body);
    in += 2 + kDescriptorBytes;
    body += 2 + kDescriptorBytes;
    const std::size_t read_at = sh + 2 + kDescriptorBytes;
    if (hall.body == HallBody::participant) {
        status = convert_minidata(context, in, body);
        if (status != Status::ok) return error(status, read_at);
        out = std::move(result);
        return {Status::ok, info.source_size, 1};
    }
    // X: BE16 length + type(LE32) + destination (PSP MAC6 + 2 pad / native peer16) + payload.
    const std::size_t sx = psp ? 12 : 20, tx = psp ? 20 : 12;
    if (be16(in) != sx + info.hall_payload) return error(Status::malformed_record, read_at);
    const auto* x = in + 2;
    const std::uint32_t type = static_cast<std::uint32_t>(x[0]) | (static_cast<std::uint32_t>(x[1]) << 8U) |
                               (static_cast<std::uint32_t>(x[2]) << 16U) | (static_cast<std::uint32_t>(x[3]) << 24U);
    const bool allowed = hall.key == 0x6402 ? ((type == 10 && info.hall_payload == kHallPayload) ||
                                               (type == 14 && info.hall_payload == 1))
                                            : ((type == 15 && info.hall_payload == kHallPayload) ||
                                               (type == 14 && info.hall_payload == 1));
    if (!allowed) return error(Status::unsupported_schema, read_at + 2);
    // Nested destination must repeat the outer destination exactly in the source form.
    if (!std::equal(x + 4, x + 4 + (psp ? 6 : 16), input.data + 10)) return error(Status::malformed_record, read_at + 6);
    put_be16(body, tx + info.hall_payload);
    auto* tgt = body + 2;
    std::copy_n(x, 4, tgt);
    std::copy_n(result.data() + 10, psp ? 16 : 6, tgt + 4); // Converted outer identity; PSP pad stays zero.
    const auto* payload = x + sx;
    auto* target_payload = tgt + tx;
    // Types 10/15: X and Z must be finite; finite values are copied bit-exactly (no range or scaling).
    if ((type == 10 || type == 15) && (!finite_f32(payload) || !finite_f32(payload + 4))) {
        return error(Status::malformed_record, read_at + 2 + sx);
    }
    if (type == 10) {
        // f32 X, f32 Z, u16 heading, state, motion: unchanged (units are a runtime assumption).
        // Bytes 0xA, 0xD, 0xE, 0xF are unwritten/unread on both builds: zero-filled.
        std::copy_n(payload, 10, target_payload);
        target_payload[0xB] = payload[0xB];
        target_payload[0xC] = payload[0xC];
    } else if (type == 15) {
        // Adds area byte 0xA and flag 0xD; 0xE..0xF unwritten: zero-filled.
        std::copy_n(payload, 0xE, target_payload);
    }
    // Type 14: single unwritten residue byte, zero-filled (result is zero initialized).
    out = std::move(result);
    return {Status::ok, info.source_size, 1};
}

LobbyResult convert_record(const PeerRegistry& registry, const LobbyContext& context,
                            LobbyInput input, const RecordInfo& info, LobbyBytes& out) {
    if (info.hall != nullptr) return convert_hall_record(registry, context, input, info, out);
    const auto sh = source_header(context);
    const auto th = target_header(context);
    if (input.size < info.source_size) return error(Status::truncated, input.size);
    LobbyBytes result(th + info.target_body, 0);
    std::copy_n(input.data, 10, result.begin());
    put_be16(result.data() + 4, info.target_body);
    auto status = map_header_identity(registry, context, input.data + 10, result.data() + 10);
    if (status != Status::ok) return error(status, 10);
    std::copy_n(input.data + sh - 4, 4, result.begin() + static_cast<std::ptrdiff_t>(th - 4));
    std::size_t read = sh;
    std::size_t write = th;
    for (std::uint8_t slot = 0; slot < info.schema->identities; ++slot) {
        const std::size_t width = from_psp(context) ? 8 : 16;
        if (be16(input.data + read) != width) return error(Status::malformed_record, read);
        MacAddress mac{};
        NativePeerAlias alias{};
        if (from_psp(context)) {
            std::copy_n(input.data + read + 2, mac.size(), mac.begin());
        } else {
            status = decode_unicast(input.data + read + 2, 16, mac);
            if (status != Status::ok) return error(status, read + 2);
        }
        status = nested_member(registry, context, info.schema->key, slot, mac, alias);
        if (status != Status::ok) return error(status, read + 2);
        put_be16(result.data() + write, from_psp(context) ? 16 : 8);
        if (from_psp(context)) {
            std::copy(alias.begin(), alias.end(), result.begin() + static_cast<std::ptrdiff_t>(write + 2));
        } else {
            std::copy(mac.begin(), mac.end(), result.begin() + static_cast<std::ptrdiff_t>(write + 2));
            // Result is zero initialized: canonical PSP auxiliary tail is two zero bytes.
        }
        read += 2 + width;
        write += from_psp(context) ? 18 : 10;
    }
    if (info.schema->count) {
        if (input.data[read] > kMaxPeers) return error(Status::malformed_record, read);
        result[write] = input.data[read];
    }
    out = std::move(result);
    return {Status::ok, info.source_size, 1};
}
} // namespace

LobbyResult translate_lobby_record(const PeerRegistry& registry, const LobbyContext& context,
                                   LobbyInput input, LobbyBytes& out) noexcept {
    try {
        auto status = validate_context(registry, context);
        if (status != Status::ok) return error(status);
        status = input_status(input, source_header(context) + kMaxLobbyBodyBytes);
        if (status != Status::ok) return error(status);
        RecordInfo info{};
        auto result = inspect_header(context, input, info);
        if (result.status != Status::ok) return result;
        if (input.size > info.source_size) return error(Status::malformed_record, info.source_size);
        return convert_record(registry, context, input, info, out);
    } catch (const std::bad_alloc&) {
        return error(Status::resource_exhausted);
    }
}

LobbyResult inspect_lobby_datagram_layout(LobbyDirection direction, LobbyInput input) noexcept {
    if (!valid_direction(direction)) return error(Status::invalid_argument);
    const auto status = input_status(input, kMaxLobbyDatagramBytes);
    if (status != Status::ok) return error(status);
    LobbyContext context; context.direction = direction;
    if (input.size < 4 + source_header(context)) return error(Status::truncated, input.size);
    std::size_t cursor = 4, records = 0;
    while (cursor < input.size) {
        RecordInfo info{};
        auto result = inspect_header(context, {input.data + cursor, input.size - cursor}, info);
        if (result.status != Status::ok) return error(result.status, cursor + result.offset);
        if (info.source_size > input.size - cursor) return error(Status::truncated, input.size);
        cursor += info.source_size; ++records;
    }
    return {Status::ok, input.size, records};
}

LobbyResult inspect_lobby_route(const LobbyContext& context, LobbyInput input, LobbyRoute& out) noexcept {
    if (!valid_direction(context.direction)) return error(Status::invalid_argument);
    const auto status = input_status(input, kMaxLobbyDatagramBytes);
    if (status != Status::ok) return error(status);
    if (input.size < 4 + source_header(context)) return error(Status::truncated, input.size);
    const std::size_t width = from_psp(context) ? 6 : 16;
    LobbyRoute route{};
    std::size_t cursor = 4;
    while (cursor < input.size) {
        RecordInfo info{};
        auto result = inspect_header(context, {input.data + cursor, input.size - cursor}, info);
        if (result.status != Status::ok) return error(result.status, cursor + result.offset);
        if (info.source_size > input.size - cursor) return error(Status::truncated, input.size);
        const auto* destination = input.data + cursor + 10;
        if (is_broadcast_destination(context, destination)) ++route.broadcast;
        else if (route.unicast++ == 0) std::copy_n(destination, width, route.destination.begin());
        else if (!std::equal(destination, destination + width, route.destination.begin())) route.conflicting_unicast = true;
        cursor += info.source_size; ++route.records;
    }
    out = route;
    return {Status::ok, input.size, route.records};
}

Status preflight_outbound_lobby_route(const LobbyContext& context, const MacAddress& outer_destination,
                                      LobbyInput input, LobbyRoute& route) noexcept {
    const auto routed = inspect_lobby_route(context, input, route);
    if (routed.status != Status::ok) return routed.status;
    if (route.conflicting_unicast || (route.broadcast != 0 && route.unicast != 0)) return Status::invalid_endpoint;
    if (outer_destination != kBroadcastMac && route.unicast != 0) {
        // A unicast request must match its records' destination; a broadcast request may carry one
        // unicast destination (PSP-style targeted inner broadcast; receivers filter).
        NativePeerAlias outer{};
        if (encode_unicast(outer_destination, outer) != Status::ok) return Status::invalid_mac;
        if (!std::equal(outer.begin(), outer.end(), route.destination.begin())) return Status::invalid_endpoint;
    }
    return Status::ok;
}

LobbyResult translate_lobby_datagram(const PeerRegistry& registry, const LobbyContext& context,
                                     LobbyInput input, LobbyBytes& out) noexcept {
    try {
        auto status = validate_context(registry, context);
        if (status != Status::ok) return error(status);
        status = input_status(input, kMaxLobbyDatagramBytes);
        if (status != Status::ok) return error(status);
        if (input.size < 4 + source_header(context)) return error(Status::truncated, input.size);
        LobbyBytes staged(input.data, input.data + 4);
        std::size_t cursor = 4;
        std::size_t records = 0;
        while (cursor < input.size) {
            RecordInfo info{};
            auto result = inspect_header(context, {input.data + cursor, input.size - cursor}, info);
            if (result.status != Status::ok) return error(result.status, cursor + result.offset);
            const auto target_size = target_header(context) + info.target_body;
            if (target_size > kMaxLobbyDatagramBytes - staged.size()) return error(Status::too_large, cursor);
            LobbyBytes record{};
            result = convert_record(registry, context, {input.data + cursor, input.size - cursor}, info, record);
            if (result.status != Status::ok) return error(result.status, cursor + result.offset);
            staged.insert(staged.end(), record.begin(), record.end());
            cursor += info.source_size;
            ++records;
        }
        out = std::move(staged);
        return {Status::ok, input.size, records};
    } catch (const std::bad_alloc&) {
        return error(Status::resource_exhausted);
    }
}

SyntheticLobbyRecordStream::SyntheticLobbyRecordStream(const PeerRegistry& registry,
                                                       std::size_t stream_limit) noexcept
    : registry_(registry), stream_limit_(stream_limit) {}

SyntheticLobbyRecordStream::Stream* SyntheticLobbyRecordStream::find(const LobbyContext& context) noexcept {
    for (auto& stream : streams_) {
        if (stream && same_key(stream->context, context)) return &*stream;
    }
    return nullptr;
}
void SyntheticLobbyRecordStream::discard_obsolete() noexcept {
    for (auto& stream : streams_) {
        if (!stream) continue;
        NativePeerAlias alias{};
        if (registry_.alias_for_unicast(stream->context.generation, stream->context.source, alias) != Status::ok) {
            stream.reset();
        }
    }
}
LobbyResult SyntheticLobbyRecordStream::fail(const LobbyContext& context, Status status,
                                            std::size_t offset) noexcept {
    if (auto* stream = find(context)) {
        stream->pending.clear();
        stream->failed = true;
    }
    return error(status, offset);
}

LobbyResult SyntheticLobbyRecordStream::feed(const LobbyContext& context, LobbyInput fragment,
                                            LobbyBytes& out) noexcept {
    discard_obsolete();
    try {
        if (stream_limit_ == 0 || stream_limit_ > streams_.size()) return error(Status::invalid_argument);
        auto status = validate_context(registry_, context);
        if (status != Status::ok) return fail(context, status, 0);
        status = input_status(fragment, kMaxLobbyDatagramBytes);
        if (status != Status::ok) return fail(context, status, 0);
        auto* stream = find(context);
        if (stream == nullptr) {
            if (stream_count() >= stream_limit_) return error(Status::capacity_reached);
            for (auto& candidate : streams_) {
                if (!candidate) {
                    candidate.emplace();
                    candidate->context = context;
                    stream = &*candidate;
                    break;
                }
            }
        }
        if (stream->failed || stream->finished || !same_policy(stream->context, context)) {
            return fail(context, Status::invalid_state, 0);
        }
        LobbyBytes pending = stream->pending;
        pending.reserve(source_header(context) + kMaxLobbyBodyBytes);
        LobbyBytes staged{};
        std::size_t cursor = 0;
        std::size_t records = 0;
        while (cursor < fragment.size || !pending.empty()) {
            const auto header = source_header(context);
            if (pending.size() < header) {
                const auto count = std::min(header - pending.size(), fragment.size - cursor);
                if (count != 0) pending.insert(pending.end(), fragment.data + cursor, fragment.data + cursor + count);
                cursor += count;
                if (pending.size() < header) break;
            }
            RecordInfo info{};
            auto result = inspect_header(context, {pending.data(), pending.size()}, info);
            if (result.status != Status::ok) return fail(context, result.status, cursor);
            if (pending.size() > info.source_size) return fail(context, Status::malformed_record, cursor);
            const auto count = std::min(info.source_size - pending.size(), fragment.size - cursor);
            if (count != 0) pending.insert(pending.end(), fragment.data + cursor, fragment.data + cursor + count);
            cursor += count;
            if (pending.size() < info.source_size) break;
            const auto target_size = target_header(context) + info.target_body;
            if (target_size > kMaxLobbyDatagramBytes - staged.size()) return fail(context, Status::too_large, cursor);
            LobbyBytes record{};
            result = convert_record(registry_, context, {pending.data(), pending.size()}, info, record);
            if (result.status != Status::ok) return fail(context, result.status, cursor);
            staged.insert(staged.end(), record.begin(), record.end());
            pending.clear();
            ++records;
        }
        stream->pending = std::move(pending);
        out = std::move(staged);
        return {Status::ok, fragment.size, records};
    } catch (const std::bad_alloc&) {
        return fail(context, Status::resource_exhausted, 0);
    }
}

LobbyResult SyntheticLobbyRecordStream::finish(const LobbyContext& context, LobbyBytes& out) noexcept {
    LobbyBytes staged{};
    auto result = feed(context, {}, staged);
    if (result.status != Status::ok) return result;
    auto* stream = find(context);
    if (!stream->pending.empty()) return fail(context, Status::truncated, 0);
    stream->finished = true;
    out = std::move(staged);
    return {};
}
void SyntheticLobbyRecordStream::reset() noexcept {
    for (auto& stream : streams_) stream.reset();
}
void SyntheticLobbyRecordStream::reset(const LobbyContext& context) noexcept {
    for (auto& stream : streams_) {
        if (stream && same_key(stream->context, context)) stream.reset();
    }
}
std::size_t SyntheticLobbyRecordStream::stream_count() const noexcept {
    return static_cast<std::size_t>(std::count_if(streams_.begin(), streams_.end(),
        [](const auto& stream) { return stream.has_value(); }));
}
std::size_t SyntheticLobbyRecordStream::buffered_bytes() const noexcept {
    std::size_t count = 0;
    for (const auto& stream : streams_) if (stream) count += stream->pending.size();
    return count;
}
} // namespace mhnet

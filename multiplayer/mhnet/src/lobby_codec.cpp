#include "mhnet/lobby_codec.hpp"

#include "mhnet/identity.hpp"

#include <algorithm>
#include <array>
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
constexpr std::array<Schema, 15> schemas{{
    {2, 0x10, 0x6001, 0, false}, {2, 0x10, 0x6002, 0, false},
    {2, 0x10, 0x6003, 0, false}, {2, 0x10, 0x6004, 0, false},
    {2, 0x10, 0x6205, 0, false}, {1, 0x10, 0x6601, 0, false},
    {1, 0x02, 0x6603, 0, false},
    {1, 0x02, 0x6604, 0, false}, {1, 0x01, 0x6605, 0, false},
    {1, 0x02, 0x6701, 0, false},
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
// Stage 4D.1: the room advertisement is NOT a sendBinary X type. Both resident
// room writers emit I + X(66) + 17 shared scalar/free-data bytes. See STAGE4D1.
enum class QuestBody : std::uint8_t { advertisement, join, leave, roster, participant,
                                      readiness, token, ready_count, indexed_roster };
struct QuestSchema { std::uint16_t key; std::uint8_t kind, repeat; QuestBody body; bool broadcast; };
// Stage 4D.2B readiness/departure rows (ORIGINAL_MULTIPLAYER_LOGIC sections 10/16). Kind,
// repeat and destination come from the native descriptor tables 0x1004BE366..0x1004BE3FE
// (indices 0x1C..0x25) and the constructors' broadcast/unicast selector 0x10000E82C.
// Header-only 6701/02, 6703 and 6708 keep their existing generic rows. 6705 stays unsupported.
constexpr std::array<QuestSchema, 11> quest_schemas{{
    {0x6602, 0x10, 0, QuestBody::advertisement, false},
    {0x6606, 0x10, 0, QuestBody::advertisement, true},
    {0x6603, 1, 5, QuestBody::join, false},
    {0x6604, 1, 5, QuestBody::leave, false},
    {0x6605, 2, 5, QuestBody::roster, false},
    {0x6608, 0x10, 0, QuestBody::participant, true},
    {0x6701, 1, 5, QuestBody::readiness, false},       // BE16 room token + u8 ready flag
    {0x6702, 0x10, 5, QuestBody::token, false},        // start notification: BE16 room token
    {0x6704, 0x10, 0, QuestBody::indexed_roster, false},
    {0x6706, 0x10, 0, QuestBody::ready_count, true},   // u8 ready count
    {0x6707, 0x10, 2, QuestBody::token, false},        // exclusion: BE16 room token
}};
constexpr std::size_t kDescriptorBytes = 18;
constexpr std::size_t kPspMinidata = 0xA0;
constexpr std::size_t kNativeMinidata = 0xBA;
// Stage 4E.2 (section 35): 6605 and 6704 carry 1..4 / 2..4 entries of
// [u8 index or flag, identity (PSP MAC 10 / native peer 18), participant (20 + 2 + minidata)].
// 6605 = 1 + count x stride, 6704 = 2 + count x stride. Only the four-entry bodies exceed the
// generic 768-byte cap (PSP 773/774, native 909/910); they are admitted at their exact size.
constexpr std::size_t roster_stride(bool psp) noexcept {
    return 1 + (psp ? 10U : 18U) + 20 + 2 + (psp ? kPspMinidata : kNativeMinidata);
}
constexpr std::size_t roster_body(std::uint16_t key, bool psp, std::size_t count) noexcept {
    return (key == 0x6704 ? 2U : 1U) + count * roster_stride(psp);
}
static_assert(roster_stride(true) == 193 && roster_stride(false) == 227);
static_assert(roster_body(0x6605, true, 4) == 773 && roster_body(0x6704, true, 4) == 774);
static_assert(roster_body(0x6605, false, 4) == 909 && roster_body(0x6704, false, 4) == kMaxQuestRosterBodyBytes);
static_assert(roster_body(0x6605, false, 3) <= kMaxLobbyBodyBytes && roster_body(0x6704, false, 3) <= kMaxLobbyBodyBytes);
// Header-only: a four-entry 6605 (kind 2) or 6704 (kind 0x10) body at its exact size.
bool four_entry_roster(const std::uint8_t* header, std::size_t body, bool psp) noexcept {
    const auto key = static_cast<std::uint16_t>(static_cast<unsigned>(header[2]) * 256U + header[3]);
    if (header[0] != 1) return false;
    if (key == 0x6605 && header[1] == 2) return body == roster_body(key, psp, 4);
    if (key == 0x6704 && header[1] == 0x10) return body == roster_body(key, psp, 4);
    return false;
}
constexpr std::size_t kMinidataGame = 0x79;       // Builder-written game fields 0x00..0x78.
constexpr std::size_t kMinidataCallerEnd = 0x7C;  // 0x79..0x7B: unwritten caller bytes, zero-filled.
constexpr std::size_t kPspSeat = 0x8C, kNativeSeat = 0x92; // Seat index + 1, zero releases.
constexpr std::size_t kPspFlag = 0x9E, kPspStatus = 0x9F;
constexpr std::size_t kNativeFlag = 0xB8, kNativeStatus = 0xB9;
constexpr std::uint8_t kMaxLobbyStatus = 5;
constexpr std::uint16_t kHallFull = 0x8072;
constexpr std::size_t kHallPayload = 16;          // Types 10/15 nested payload slot.
// Stage 4D.3E.1 exchange payloads (ORIGINAL_MULTIPLAYER_LOGIC section 29), identical on both
// platforms: item offer/accept {u16 item, u16 qty}, item result {+ u32 status}, Felyne token
// (16, the same size as kHallPayload) and Felyne result {0x70 record, 0x12 name, u32 status}.
constexpr std::size_t kItemPayload = 4, kItemResultPayload = 8, kFelyneResultPayload = 0x88;
// Stage 4D.3E.2C Guild Card (section 30): chunk {save id 8, PSP-layout data 0x2E0, u32 aux,
// u32 index} for X types 0/2/16 on both sides (the native side carries MHNet's relay form; the
// game's 748-byte form is converted by GuildCardRelay), acknowledgment {result, aux, index} for
// X types 1/3. Index 0..5 (the native receiver asserts the range; the PSP uses it as an offset).
constexpr std::size_t kCardChunkPayload = 752, kCardAckPayload = 12;
// Directed 0x6404 exchange variants: exact type/size pairs only; payload copied byte for byte.
constexpr bool exchange_variant(std::uint32_t type, std::size_t payload) noexcept {
    return ((type == 6 || type == 7) && payload == kItemPayload) || (type == 8 && payload == kItemResultPayload) ||
           (type == 17 && payload == kHallPayload) || (type == 18 && payload == kFelyneResultPayload);
}
// Nested message bodies: D(2+18) + X(2 + header + payload).
constexpr std::size_t message_body(bool psp, std::size_t payload) noexcept {
    return 2 + kDescriptorBytes + 2 + (psp ? 12U : 20U) + payload;
}
// Directed 0x6404 carries every card record; 0x6402 carries the automatic chunk 0 broadcast
// (type 2, observed) and a type-16 reply whose destination form is not established.
constexpr bool card_variant(std::uint16_t key, std::uint32_t type, std::size_t payload) noexcept {
    if (payload == kCardChunkPayload) return type == 0 ? key == 0x6404 : (type == 2 || type == 16);
    return payload == kCardAckPayload && (type == 1 || type == 3) && key == 0x6404;
}
bool card_body(const std::uint8_t* header, std::size_t body, bool psp) noexcept {
    const auto key = static_cast<unsigned>(header[2]) * 256U + header[3];
    return header[0] == 1 && header[1] == 0x10 && (key == 0x6402 || key == 0x6404) &&
           body == message_body(psp, kCardChunkPayload);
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
    if(a.room_owner_generation!=b.room_owner_generation || a.room_owner_count!=b.room_owner_count ||
       a.room_owner_count>a.room_owner_identities.size())return false;
    for(std::size_t i=0;i<a.room_owner_count;++i)
        if(a.room_owner_identities[i]!=b.room_owner_identities[i])return false;
    return true;
}
struct RecordInfo {
    const Schema* schema{};
    std::size_t source_size{};
    std::size_t target_body{};
    const HallSchema* hall{};
    std::size_t hall_payload{}; // Nested payload bytes for HallBody::message.
    const QuestSchema* quest{};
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
        else if (body == message_body(psp, 2)) payload = 2;
        else if (hall->key == 0x6404 && body == message_body(psp, kItemPayload)) payload = kItemPayload;
        else if (hall->key == 0x6404 && body == message_body(psp, kItemResultPayload)) payload = kItemResultPayload;
        else if (hall->key == 0x6404 && body == message_body(psp, kFelyneResultPayload)) payload = kFelyneResultPayload;
        else if (body == message_body(psp, kCardChunkPayload)) payload = kCardChunkPayload;
        else if (hall->key == 0x6404 && body == message_body(psp, kCardAckPayload)) payload = kCardAckPayload;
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

// Header-only sizing is also used by fragment/routing inspection; never read the
// body here. Counted roster size determines the count before allocation.
LobbyResult inspect_quest_header(const LobbyContext& context, LobbyInput input, std::size_t header,
                                 std::size_t body, const QuestSchema& schema, RecordInfo& info) noexcept {
    const bool psp = from_psp(context);
    const auto status = be16(input.data + 8);
    if (input.data[header - 4] != schema.repeat || input.data[header - 2] != 255 ||
        input.data[header - 1] != 255) return error(Status::malformed_record, header - 4);
    std::size_t target = body;
    const std::size_t identity = psp ? 10U : 18U, other_identity = psp ? 18U : 10U;
    const std::size_t participant = 20 + 2 + (psp ? kPspMinidata : kNativeMinidata);
    const std::size_t other_participant = 20 + 2 + (psp ? kNativeMinidata : kPspMinidata);
    if (schema.body == QuestBody::advertisement && schema.key == 0x6602 && status == 0x8000) {
        if (body != 0) return error(Status::malformed_record, 4);
    } else if (schema.body == QuestBody::roster && status != 0) {
        if ((status & 0x8000U) == 0 || body != 0) return error(Status::malformed_record, 8);
    } else {
        if (status != 0) return error(Status::malformed_record, 8);
        switch (schema.body) {
        case QuestBody::advertisement:
            if (body != identity + 68 + 17) return error(Status::malformed_record, 4);
            target = other_identity + 68 + 17; break;
        case QuestBody::join:
            // Optional room password is absent or the established 18-byte descriptor.
            if (body != participant + 4 && body != participant + 22) return error(Status::malformed_record, 4);
            target = body - participant + other_participant; break;
        case QuestBody::leave:
            if (body != 2) return error(Status::malformed_record, 4);
            break;
        case QuestBody::roster: {
            const auto stride = identity + participant + 1;
            if (body < 1 || (body - 1) % stride != 0) return error(Status::malformed_record, 4);
            const auto count = (body - 1) / stride;
            if (count < 1 || count > 4) return error(Status::malformed_record, 4);
            target = 1 + count * (other_identity + other_participant + 1); break;
        }
        case QuestBody::participant:
            if (body != identity + participant) return error(Status::malformed_record, 4);
            target = other_identity + other_participant; break;
        case QuestBody::readiness:
            if (body != 3) return error(Status::malformed_record, 4);
            break;
        case QuestBody::token:
            if (body != 2) return error(Status::malformed_record, 4);
            break;
        case QuestBody::ready_count:
            if (body != 1) return error(Status::malformed_record, 4);
            break;
        case QuestBody::indexed_roster: {
            // u8 local index, u8 count, count x [u8 index, I, D, B] (native 0x100010F0C).
            const auto stride = 1 + identity + participant;
            if (body < 2 || (body - 2) % stride != 0) return error(Status::malformed_record, 4);
            const auto count = (body - 2) / stride;
            if (count < 2 || count > 4) return error(Status::malformed_record, 4);
            target = 2 + count * (1 + other_identity + other_participant); break;
        }
        }
    }
    const bool four = (schema.body == QuestBody::roster || schema.body == QuestBody::indexed_roster) &&
                      target == roster_body(schema.key, !psp, 4);
    if (target > kMaxLobbyBodyBytes && !four) return error(Status::too_large, 4);
    info = {nullptr, header + body, target, nullptr, 0, &schema};
    return {};
}

// Only reads a complete fixed header. Body/schema caps are checked before allocation.
LobbyResult inspect_header(const LobbyContext& context, LobbyInput input, RecordInfo& info) noexcept {
    const auto header = source_header(context);
    if (input.size < header) return error(Status::truncated);
    const auto body = be16(input.data + 4);
    if (body > kMaxLobbyBodyBytes && !(context.experimental_hall && (card_body(input.data, body, from_psp(context)) ||
                                                                     four_entry_roster(input.data, body, from_psp(context)))))
        return error(Status::too_large, 4);
    const auto key = be16(input.data + 2);
    const auto quest = std::find_if(quest_schemas.begin(), quest_schemas.end(), [&](const QuestSchema& q) {
        return input.data[0] == 1 && input.data[1] == q.kind && key == q.key;
    });
    if (quest != quest_schemas.end()) {
        if (!context.experimental_hall) return error(Status::unsupported_schema);
        return inspect_quest_header(context, input, header, body, *quest, info);
    }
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

// Shared I-field conversion for the original identity-list and quest grammars.
// Caller has proved a complete field and zero-initialized target storage.
LobbyResult convert_identity_field(const PeerRegistry& registry, const LobbyContext& context,
                                  const std::uint8_t* source, std::uint8_t* target,
                                  std::uint16_t key, std::uint8_t slot, std::size_t offset,
                                  MacAddress& mac) {
    const std::size_t width = from_psp(context) ? 8 : 16;
    if (be16(source) != width) return error(Status::malformed_record, offset);
    NativePeerAlias alias{};
    if (from_psp(context)) std::copy_n(source + 2, mac.size(), mac.begin());
    else {
        const auto status = decode_unicast(source + 2, 16, mac);
        if (status != Status::ok) return error(status, offset + 2);
    }
    const auto status = nested_member(registry, context, key, slot, mac, alias);
    if (status != Status::ok) return error(status, offset + 2);
    put_be16(target, from_psp(context) ? 16 : 8);
    if (from_psp(context)) std::copy(alias.begin(), alias.end(), target + 2);
    else std::copy(mac.begin(), mac.end(), target + 2); // Canonical PSP residue stays zero.
    return {};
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

// Exchange-offer fields (ORIGINAL_MULTIPLAYER_LOGIC section 29, Stage 4D.3E.1-r2): the giver publishes
// its offer in its own minidata and resends 0x6101. PSP setters 0889D3FC/0889D504, clear 0889D608;
// native 10022DBB8/10022DC54, clear 10022D8E8 (the clears keep the Felyne token, so it may persist).
struct OfferLayout { std::size_t token, partner, partner_width, item, qty; };
constexpr OfferLayout kPspOffer{0x7C, 0x8D, 6, 0x94, 0x96};
constexpr OfferLayout kNativeOffer{0x82, 0x93, 16, 0xA4, 0xA6};
constexpr std::size_t kOfferToken = 16;
constexpr bool offer_byte(const OfferLayout& o, std::size_t i) noexcept {
    return (i >= o.token && i < o.token + kOfferToken) || (i >= o.partner && i < o.partner + o.partner_width) ||
           (i >= o.item && i < o.item + 2) || (i >= o.qty && i < o.qty + 2);
}

// Resolve metadata references, not packet senders or header destinations. Only a
// generation-bound, caller-attested PRO catalog can supplement the active registry.
Status map_room_owner(const PeerRegistry& registry,const LobbyContext& context,
                      const std::uint8_t* source,std::uint8_t* target) noexcept {
    const auto status=map_header_identity(registry,context,source,target);
    if(status!=Status::missing_membership)return status;
    if(context.room_owner_generation!=context.generation ||
       context.room_owner_count>context.room_owner_identities.size())return status;
    MacAddress mac{};
    if(from_psp(context))std::copy_n(source,mac.size(),mac.begin());
    else {
        const auto decoded=decode_unicast(source,16,mac);
        if(decoded!=Status::ok)return decoded;
    }
    if(!is_valid_unicast(mac))return Status::invalid_mac;
    const auto end=context.room_owner_identities.begin()+static_cast<std::ptrdiff_t>(context.room_owner_count);
    if(std::find(context.room_owner_identities.begin(),end,mac)==end)return status;
    if(from_psp(context)) {
        NativePeerAlias alias{};const auto encoded=encode_unicast(mac,alias);
        if(encoded!=Status::ok)return encoded;
        std::copy(alias.begin(),alias.end(),target);
    } else std::copy(mac.begin(),mac.end(),target);
    return Status::ok;
}

// Shared 0x6101/participant minidata conversion; source points at the BE16 length.
Status convert_minidata(const PeerRegistry& registry, const LobbyContext& context,
                        const std::uint8_t* source, std::uint8_t* target) noexcept {
    const bool psp = from_psp(context);
    const std::size_t source_size = psp ? kPspMinidata : kNativeMinidata;
    const std::size_t target_size = psp ? kNativeMinidata : kPspMinidata;
    if (be16(source) != source_size) return Status::malformed_record;
    const auto* in = source + 2;
    auto* out = target + 2;
    const std::size_t flag = psp ? kPspFlag : kNativeFlag, status = psp ? kPspStatus : kNativeStatus;
    // LobbyNet's room byte and room-owner identity are ABI fields, not padding.
    // PSP setters 0889D008/0889D318; native 10022D254/10022D0CC.
    const std::size_t room_byte = psp ? 0x93 : 0xA3, room_id = psp ? 0x98 : 0xA8;
    const std::size_t room_width = psp ? 6 : 16;
    const OfferLayout& from = psp ? kPspOffer : kNativeOffer;
    const OfferLayout& to = psp ? kNativeOffer : kPspOffer;
    // Remaining unknown bytes (native 0x7C..0x81; none left on PSP) must stay zero.
    for (std::size_t i = kMinidataCallerEnd; i < flag; ++i) {
        if ((i == (psp ? kPspSeat : kNativeSeat)) || i == room_byte || (i >= room_id && i < room_id + room_width) ||
            offer_byte(from, i)) continue;
        if (in[i] != 0) return Status::malformed_record;
    }
    if (in[status] > kMaxLobbyStatus) return Status::malformed_record;
    put_be16(target, target_size);
    std::fill(out, out + target_size, std::uint8_t{0}); // Includes unwritten 0x79..0x7B.
    std::copy_n(in, kMinidataGame, out);                 // Game fields incl. the 64-bit save ID at 0x71.
    out[psp ? kNativeSeat : kPspSeat] = in[psp ? kPspSeat : kNativeSeat];
    out[psp ? 0xA3 : 0x93] = in[room_byte];
    // An unset room is all zero. A set room references an active or verified PRO-discovered identity;
    // never treat this nested reference as a routing destination or a presence source.
    if (std::any_of(in + room_id, in + room_id + room_width, [](std::uint8_t b) { return b != 0; })) {
        if (is_broadcast_destination(context, in + room_id)) return Status::malformed_record;
        const auto mapped = map_room_owner(registry, context, in + room_id, out + (psp ? 0xA8 : 0x98));
        if (mapped != Status::ok) return mapped;
    }
    // Felyne token: identical 16 comrade bytes on both builds; copied even with no partner
    // (the original clear keeps it).
    std::copy_n(in + from.token, kOfferToken, out + to.token);
    // Partner identity through the registry, never a broadcast. A partner that is no longer a
    // current member (departed or unknown) yields an empty offer, never another hunter, so the
    // announcement's status and presence still flow.
    const auto* partner = in + from.partner;
    if (std::any_of(partner, partner + from.partner_width, [](std::uint8_t b) { return b != 0; })) {
        if (is_broadcast_destination(context, partner)) return Status::malformed_record;
        std::array<std::uint8_t, 16> mapped{};
        const auto st = map_header_identity(registry, context, partner, mapped.data());
        if (st == Status::ok) {
            std::copy_n(mapped.data(), to.partner_width, out + to.partner);
            std::copy_n(in + from.item, 2, out + to.item);
            std::copy_n(in + from.qty, 2, out + to.qty);
        } else if (st != Status::missing_membership) {
            return st;
        }
    } else {
        // No partner: copied as-is; the recipient tests partner == self first, so it cannot match.
        std::copy_n(in + from.item, 2, out + to.item);
        std::copy_n(in + from.qty, 2, out + to.qty);
    }
    out[psp ? kNativeFlag : kPspFlag] = in[flag];
    out[psp ? kNativeStatus : kPspStatus] = in[status];
    return Status::ok;
}

// Table-proved shared blocks are copied once. Only I and B need ABI conversion.
// All body accesses below follow exact header sizing and complete-record validation.
LobbyResult convert_quest_record(const PeerRegistry& registry, const LobbyContext& context,
                                 LobbyInput input, const RecordInfo& info, LobbyBytes& out) {
    const auto sh = source_header(context), th = target_header(context);
    if (input.size < info.source_size) return error(Status::truncated, input.size);
    const auto& q = *info.quest;
    if (is_broadcast_destination(context, input.data + 10) != q.broadcast) return error(Status::malformed_record, 10);
    LobbyBytes result(th + info.target_body, 0);
    std::copy_n(input.data, 10, result.data()); put_be16(result.data() + 4, info.target_body);
    auto status = map_header_identity(registry, context, input.data + 10, result.data() + 10);
    if (status != Status::ok) return error(status, 10);
    std::copy_n(input.data + sh - 4, 4, result.data() + th - 4);
    const bool psp = from_psp(context);
    const auto* in = input.data + sh;
    auto* target = result.data() + th;
    const auto copy = [&](std::size_t n) { std::copy_n(in, n, target); in += n; target += n; };
    const auto identity = [&](MacAddress& mac) -> Status {
        const std::size_t source_width = psp ? 8U : 16U, target_width = psp ? 16U : 8U;
        const auto converted = convert_identity_field(registry, context, in, target, q.key, 0,
                                                       static_cast<std::size_t>(in - input.data), mac);
        if (converted.status != Status::ok) return converted.status;
        in += source_width + 2; target += target_width + 2; return Status::ok;
    };
    const auto participant = [&]() -> Status {
        if (be16(in) != 18) return Status::malformed_record;
        auto st = check_descriptor(context, in + 2);
        if (st != Status::ok) return st;
        copy(20);
        st = convert_minidata(registry, context, in, target);
        if (st != Status::ok) return st;
        in += 2 + (psp ? kPspMinidata : kNativeMinidata);
        target += 2 + (psp ? kNativeMinidata : kPspMinidata); return Status::ok;
    };
    if (info.target_body != 0) switch (q.body) {
    case QuestBody::advertisement: {
        MacAddress owner{}; status = identity(owner);
        if (status != Status::ok) return error(status, sh);
        if (owner != context.source) return error(Status::malformed_record, sh);
        if (be16(in) != 66) return error(Status::malformed_record, static_cast<std::size_t>(in - input.data));
        copy(68);
        // BE32 composite quest/state value, lock byte, current/max membership, BE16 room token,
        // eight bytes of quest options/seed. No identities/pointers in this block.
        if (in[4] > 1 || in[5] < 1 || in[5] > in[6] || in[6] > 4) return error(Status::malformed_record, static_cast<std::size_t>(in - input.data));
        copy(17); break;
    }
    case QuestBody::join: {
        copy(2); // Room token is preserved, never assigned by MHNet.
        const auto n = be16(in);
        if (n != 0 && n != 18) return error(Status::malformed_record, static_cast<std::size_t>(in - input.data));
        const auto expected = info.source_size - sh - (20 + 2 + (psp ? kPspMinidata : kNativeMinidata)) - 4;
        if (n != expected) return error(Status::malformed_record, static_cast<std::size_t>(in - input.data));
        copy(2 + n); status = participant(); break;
    }
    case QuestBody::leave: copy(2); break;
    case QuestBody::participant: {
        MacAddress member{}; status = identity(member);
        if (status == Status::ok) status = participant();
        break;
    }
    case QuestBody::readiness:
        if (in[2] > 1) return error(Status::malformed_record, sh + 2); // ready flag 0/1
        copy(3); break;                                                // token preserved
    case QuestBody::token: copy(2); break;
    case QuestBody::ready_count:
        if (in[0] > kMaxPeers) return error(Status::malformed_record, sh);
        copy(1); break;
    case QuestBody::indexed_roster: {
        const auto stride = (psp ? 10U : 18U) + 20 + 2 + (psp ? kPspMinidata : kNativeMinidata) + 1;
        const std::size_t local = in[0], count = in[1];
        if (count < 2 || count > 4 || local >= count || info.source_size - sh != 2 + count * stride) {
            return error(Status::malformed_record, sh);
        }
        // The recipient is the unicast destination; its own record carries the local index.
        MacAddress recipient{};
        if (psp) std::copy_n(input.data + 10, recipient.size(), recipient.begin());
        else if (decode_unicast(input.data + 10, 16, recipient) != Status::ok) return error(Status::malformed_record, 10);
        if (recipient == context.source) return error(Status::malformed_record, 10);
        copy(2);
        std::array<MacAddress, 4> members{};
        bool has_source = false, has_recipient = false;
        for (std::size_t i = 0; i < count; ++i) {
            // Host assigns dense indices in its pruned table order; never permute or renumber.
            if (*in != i) return error(Status::malformed_record, static_cast<std::size_t>(in - input.data));
            copy(1);
            status = identity(members[i]);
            if (status != Status::ok) break;
            if (std::find(members.begin(), members.begin() + static_cast<std::ptrdiff_t>(i), members[i]) != members.begin() + static_cast<std::ptrdiff_t>(i)) return error(Status::malformed_record, sh);
            has_source = has_source || members[i] == context.source;
            if (members[i] == recipient) {
                if (i != local) return error(Status::malformed_record, sh);
                has_recipient = true;
            }
            status = participant();
            if (status != Status::ok) break;
        }
        if (status == Status::ok && (!has_source || !has_recipient)) return error(Status::malformed_record, sh);
        break;
    }
    case QuestBody::roster: {
        const auto count = *in;
        const auto stride = (psp ? 10U : 18U) + 20 + 2 + (psp ? kPspMinidata : kNativeMinidata) + 1;
        if (count < 1 || count > 4 || info.source_size - sh != 1 + count * stride) return error(Status::malformed_record, sh);
        copy(1);
        std::array<MacAddress, 4> members{};
        bool has_source = false;
        for (std::size_t i = 0; i < count; ++i) {
            status = identity(members[i]);
            if (status != Status::ok) break;
            if (std::find(members.begin(), members.begin() + static_cast<std::ptrdiff_t>(i), members[i]) != members.begin() + static_cast<std::ptrdiff_t>(i)) return error(Status::malformed_record, sh);
            has_source = has_source || members[i] == context.source;
            status = participant();
            if (status != Status::ok) break;
            copy(1); // Game-owned per-member flag and order are preserved.
        }
        if (status == Status::ok && !has_source) return error(Status::malformed_record, sh);
        break;
    }
    }
    if (status != Status::ok) return error(status, static_cast<std::size_t>(in - input.data));
    if (in != input.data + info.source_size || target != result.data() + result.size()) return error(Status::malformed_record, sh);
    out = std::move(result); return {Status::ok, info.source_size, 1};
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
        status = convert_minidata(registry, context, in, body);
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
        status = convert_minidata(registry, context, in, body);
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
    const bool allowed = hall.key == 0x6402 ? (((type == 9 || type == 10) && info.hall_payload == kHallPayload) ||
                                               (type == 14 && info.hall_payload == 1) ||
                                               (type == 12 && info.hall_payload == 2))
                                            : ((type == 15 && info.hall_payload == kHallPayload) ||
                                               (type == 14 && info.hall_payload == 1) ||
                                               exchange_variant(type, info.hall_payload) ||
                                               ((type == 11 || type == 12 || type == 13) && info.hall_payload == 2));
    const bool card = card_variant(hall.key, type, info.hall_payload);
    if (!allowed && !card) return error(Status::unsupported_schema, read_at + 2);
    // Nested destination must repeat the outer destination exactly in the source form.
    if (!std::equal(x + 4, x + 4 + (psp ? 6 : 16), input.data + 10)) return error(Status::malformed_record, read_at + 6);
    put_be16(body, tx + info.hall_payload);
    auto* tgt = body + 2;
    std::copy_n(x, 4, tgt);
    std::copy_n(result.data() + 10, psp ? 16 : 6, tgt + 4); // Converted outer identity; PSP pad stays zero.
    const auto* payload = x + sx;
    auto* target_payload = tgt + tx;
    // Pose types: X and Z must be finite; copy finite values bit-exactly (no scaling).
    if ((type == 9 || type == 10 || type == 15) && (!finite_f32(payload) || !finite_f32(payload + 4))) {
        return error(Status::malformed_record, read_at + 2 + sx);
    }
    if (type == 9 || type == 10) {
        // f32 X, f32 Z, u16 heading, state, motion: unchanged (units are a runtime assumption).
        // 0xA and 0xE..0xF are unread residue; movement10 also ignores 0xD.
        std::copy_n(payload, 10, target_payload);
        target_payload[0xB] = payload[0xB];
        target_payload[0xC] = payload[0xC];
        // Target-pose9 has a real flag at 0xD, unlike periodic movement10.
        // Its area/residue byte 0xA and tail remain zero (unread by both9 consumers).
        if (type == 9) target_payload[0xD] = payload[0xD];
    } else if (type == 15) {
        // Adds area byte 0xA and flag 0xD; 0xE..0xF unwritten: zero-filled.
        std::copy_n(payload, 0xE, target_payload);
    } else if ((type == 11 || type == 12 || type == 13) && info.hall_payload == 2) {
        // Original seat reservation/release/reply bytes; do not manufacture decisions.
        std::copy_n(payload, 2, target_payload);
    } else if (card) {
        // Guild Card: PSP-layout chunk or acknowledgment, copied byte for byte. Index range checked;
        // only chunk 0 may be broadcast.
        const auto* index = payload + info.hall_payload - 4;
        const std::uint32_t chunk = static_cast<std::uint32_t>(index[0]) | (static_cast<std::uint32_t>(index[1]) << 8U) |
                                    (static_cast<std::uint32_t>(index[2]) << 16U) | (static_cast<std::uint32_t>(index[3]) << 24U);
        if (chunk > 5 || (broadcast && chunk != 0)) return error(Status::malformed_record, read_at + 2 + sx + info.hall_payload - 4);
        std::copy_n(payload, info.hall_payload, target_payload);
    } else if (hall.key == 0x6404 && exchange_variant(type, info.hall_payload)) {
        // Item 6/7/8 and Felyne 17/18: same bytes on both platforms (item tables byte-identical,
        // Felyne record stride, sanitization and receiver copy identical); no field is rewritten.
        std::copy_n(payload, info.hall_payload, target_payload);
    }
    // Type 14: single unwritten residue byte, zero-filled (result is zero initialized).
    out = std::move(result);
    return {Status::ok, info.source_size, 1};
}

LobbyResult convert_record(const PeerRegistry& registry, const LobbyContext& context,
                            LobbyInput input, const RecordInfo& info, LobbyBytes& out) {
    if (info.quest != nullptr) return convert_quest_record(registry, context, input, info, out);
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
        MacAddress mac{};
        const auto converted = convert_identity_field(registry, context, input.data + read,
                                                      result.data() + write, info.schema->key, slot, read, mac);
        if (converted.status != Status::ok) return converted;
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

bool quest_lobby_record_eligible(LobbyInput input) noexcept {
    if (!input.data || input.size < 30 || input.size > 30 + kMaxQuestRosterBodyBytes) return false;
    LobbyContext context; context.direction = LobbyDirection::native_to_psp; context.experimental_hall = true;
    RecordInfo info{};
    if (inspect_header(context, input, info).status != Status::ok || info.source_size != input.size) return false;
    if (info.quest) return true;
    // The related empty/identity messages were already supported by the codec.
    // Stage 4D.2B also opens the header-only halves of readiness/departure with their exact
    // native kind, repeat and destination. 6705 and every other matching record stay closed.
    const auto key = be16(input.data + 2);
    if (input.data[0] != 1 || input.data[30 - 2] != 255 || input.data[30 - 1] != 255) return false;
    const auto kind = input.data[1], repeat = input.data[26];
    const bool broadcast = std::equal(kBroadcastAlias.begin(), kBroadcastAlias.end(), input.data + 10);
    switch (key) {
    case 0x6601: case 0x6507: case 0x6609: case 0x660b:
        return kind == 0x10 && repeat == 0 && be16(input.data + 8) == 0;
    case 0x6603: case 0x6604: return kind == 2 && repeat == 5;
    case 0x6605: return kind == 1 && repeat == 5 && be16(input.data + 8) == 0;
    case 0x6701: return kind == 2 && repeat == 5 && !broadcast;   // readiness result (status game-owned)
    case 0x6703: return kind == 0x10 && repeat == 5 && !broadcast && be16(input.data + 8) == 0;
    // Start-time room-cache removal only (0x100010E8C); not a loading acknowledgment.
    case 0x6708: return kind == 0x10 && repeat == 2 && broadcast && be16(input.data + 8) == 0;
    default: return false;
    }
}

LobbyResult translate_lobby_record(const PeerRegistry& registry, const LobbyContext& context,
                                   LobbyInput input, LobbyBytes& out) noexcept {
    try {
        auto status = validate_context(registry, context);
        if (status != Status::ok) return error(status);
        const auto header = source_header(context);
        const bool card = context.experimental_hall && input.data && input.size >= header &&
                          card_body(input.data, be16(input.data + 4), from_psp(context));
        const bool roster = context.experimental_hall && input.data && input.size >= header &&
                            four_entry_roster(input.data, be16(input.data + 4), from_psp(context));
        status = input_status(input, header + (card ? kMaxGuildCardBodyBytes : roster ? kMaxQuestRosterBodyBytes : kMaxLobbyBodyBytes));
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

std::uint8_t indexed_roster_count(const LobbyContext& context, LobbyInput input) noexcept {
    if (!valid_direction(context.direction) || input_status(input, kMaxLobbyDatagramBytes) != Status::ok ||
        input.size < 4 + source_header(context)) return 0;
    const auto header = source_header(context);
    std::uint8_t count = 0;
    std::size_t cursor = 4;
    while (cursor < input.size) {
        RecordInfo info{};
        if (inspect_header(context, {input.data + cursor, input.size - cursor}, info).status != Status::ok ||
            info.source_size > input.size - cursor) return 0;
        // Header-validated 6704 with a body: u8 local index, u8 count (2..4, checked by the header).
        if (info.quest && info.quest->body == QuestBody::indexed_roster && info.source_size > header + 1)
            count = input.data[cursor + header + 1];
        cursor += info.source_size;
    }
    return count;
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
        pending.reserve(source_header(context) + kMaxGuildCardBodyBytes);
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

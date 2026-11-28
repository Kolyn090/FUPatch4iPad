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
    if (a.allow_local_source != b.allow_local_source || a.retiring_permit_count != b.retiring_permit_count) return false;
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
};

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
    if (schema == schemas.end()) return error(Status::unsupported_schema);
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

LobbyResult convert_record(const PeerRegistry& registry, const LobbyContext& context,
                            LobbyInput input, const RecordInfo& info, LobbyBytes& out) {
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

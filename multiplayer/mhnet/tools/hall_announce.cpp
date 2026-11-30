#include "hall_announce.hpp"
#include "mhnet/identity.hpp"
#include "mhnet/registry.hpp"
#include <algorithm>
#include <fstream>
#include <new>

namespace mhnet::probe {
namespace {
constexpr std::size_t kPrefix = 4, kNativeHeader = 30, kDescriptor = 18;
void put_be16(TransportBytes& b, std::size_t at, std::uint16_t v) { b[at] = static_cast<std::uint8_t>(v >> 8); b[at + 1] = static_cast<std::uint8_t>(v); }
void put_be32(TransportBytes& b, std::size_t at, std::uint32_t v) {
    for (std::size_t n = 0; n < 4; ++n) b[at + n] = static_cast<std::uint8_t>(v >> (24 - 8 * n));
}
std::uint16_t be16(const TransportBytes& b, std::size_t at) { return static_cast<std::uint16_t>((b[at] << 8) | b[at + 1]); }
void header(TransportBytes& b, std::uint32_t sequence, std::uint16_t key, std::uint16_t body, std::uint16_t transaction, std::uint8_t repeat,
            std::uint8_t family = 2, const NativePeerAlias& destination = kBroadcastAlias) {
    put_be32(b, 0, sequence);
    b[4] = family; b[5] = 0x10; put_be16(b, 6, key); put_be16(b, 8, body); put_be16(b, 10, transaction); put_be16(b, 12, 0);
    std::copy(destination.begin(), destination.end(), b.begin() + 14);
    b[30] = repeat; b[31] = 0; b[32] = 0xff; b[33] = 0xff;
}
// Participant minidata (0xBA bytes) at offset `at`: template 0x00..0x70, save ID, flag 0, status.
void write_minidata(TransportBytes& b, std::size_t at, const MacAddress& local, const TransportBytes* hunter_template, std::uint8_t status) {
    if (hunter_template) std::copy(hunter_template->begin(), hunter_template->end(), b.begin() + static_cast<std::ptrdiff_t>(at));
    b[at + kSaveIdOffset + 0] = local[3]; b[at + kSaveIdOffset + 1] = local[4]; b[at + kSaveIdOffset + 2] = local[5];
    b[at + kNativeLobbyFlagOffset] = 0;
    b[at + kNativeLobbyStatusOffset] = status;
}
void write_descriptor(TransportBytes& b, std::size_t at, std::string_view name) {
    put_be16(b, at, kDescriptor);
    for (std::size_t n = 0; n < name.size(); ++n) b[at + 2 + 2 * n] = static_cast<std::uint8_t>(name[n]);
}
bool finite(const std::uint8_t* p) noexcept {
    const std::uint32_t bits = static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8U) | (static_cast<std::uint32_t>(p[2]) << 16U) | (static_cast<std::uint32_t>(p[3]) << 24U);
    return (bits & 0x7f800000U) != 0x7f800000U;
}
} // namespace

bool valid_hall_name(std::string_view name) noexcept {
    if (name.empty() || name.size() > 8) return false;
    return std::all_of(name.begin(), name.end(), [](char c) { const auto u = static_cast<unsigned char>(c); return u >= 0x20 && u <= 0x7e; });
}

Status validate_hunter_template(const TransportBytes& t, HunterTemplateSummary& out) noexcept {
    if (t.size() != kHunterTemplateBytes) return Status::invalid_length;
    if (t[0x19] || t[0x1A] || t[0x1B]) return Status::malformed_record; // Unwritten builder gap.
    HunterTemplateSummary s;
    for (const auto b : t) if (b) ++s.nonzero;
    if (!s.nonzero) return Status::invalid_argument;
    for (std::size_t slot = 0; slot < 5; ++slot) {
        const std::size_t at = 0x05 + 4 * slot;
        if (t[at] == 0x00 && t[at + 1] == 0xff && t[at + 2] == 0xff && t[at + 3] == 0xff) ++s.empty_armor_slots;
    }
    out = s; return Status::ok;
}

Status load_hunter_template(const std::string& path, TransportBytes& out, HunterTemplateSummary& summary, std::string& error) {
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) { error = "hunter template not readable"; return Status::not_found; }
        TransportBytes bytes(kHunterTemplateBytes + 1, 0);
        in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        bytes.resize(static_cast<std::size_t>(in.gcount()));
        HunterTemplateSummary s; const auto status = validate_hunter_template(bytes, s);
        if (status != Status::ok) {
            error = status == Status::invalid_length ? "hunter template must be exactly 113 bytes (minidata 0x00..0x70)"
                  : status == Status::malformed_record ? "hunter template builder gap 0x19..0x1B must be zero"
                  : "hunter template is all zero; use --accept-unverified-zero-hunter-fields explicitly instead";
            return status;
        }
        out = std::move(bytes); summary = s; return Status::ok;
    } catch (const std::bad_alloc&) { error = "allocation failed"; return Status::resource_exhausted; }
}

Status build_hall_announcement(const MacAddress& local, std::string_view name, TransportBytes& out, const TransportBytes* hunter_template) {
    if (!valid_hall_name(name)) return Status::invalid_nickname;
    if (!is_valid_unicast(local)) return Status::invalid_mac;
    if (hunter_template) { HunterTemplateSummary s; const auto v = validate_hunter_template(*hunter_template, s); if (v != Status::ok) return v; }
    try {
        TransportBytes b(kNativeAnnounceBytes, 0);
        const std::uint16_t body = static_cast<std::uint16_t>(2 + kDescriptor + 2 + kNativeMinidataBytes); // 208
        header(b, kAnnounceSequence, kHallAnnounceKey, body, kAnnounceTransaction, kAnnounceRepeat);
        std::size_t at = kPrefix + kNativeHeader;
        write_descriptor(b, at, name); at += 2 + kDescriptor; // LE16 units; NUL follows.
        put_be16(b, at, static_cast<std::uint16_t>(kNativeMinidataBytes)); at += 2;
        write_minidata(b, at, local, hunter_template, kAnnounceLobbyStatus);
        out = std::move(b); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}

Status build_hall_departure(TransportBytes& out) { return build_hall_departure(kDepartureTransaction, out); }
Status build_hall_departure(std::uint16_t transaction, TransportBytes& out) {
    try {
        TransportBytes b(kNativeDepartureBytes, 0);
        header(b, kDepartureSequence, kHallDepartureKey, 0, transaction, kDepartureRepeat);
        out = std::move(b); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}

Status validate_pose_template(const TransportBytes& p) noexcept {
    if (p.size() != kPoseTemplateBytes) return Status::invalid_length;
    if (!finite(p.data()) || !finite(p.data() + 4)) return Status::malformed_record;
    if (std::all_of(p.begin(), p.end(), [](std::uint8_t b) { return b == 0; })) return Status::invalid_argument;
    if (p[0xA] || p[0xB] || p[0xC] || p[0xD]) return Status::unsupported_profile; // Stationary entrance profile only.
    return Status::ok;
}
Status load_pose_template(const std::string& path, TransportBytes& out, std::string& error) {
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) { error = "pose template not readable"; return Status::not_found; }
        TransportBytes bytes(kPoseTemplateBytes + 1, 0);
        in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        bytes.resize(static_cast<std::size_t>(in.gcount()));
        const auto status = validate_pose_template(bytes);
        if (status != Status::ok) {
            error = status == Status::invalid_length ? "pose template must be exactly 14 bytes (type-15 payload 0x0..0xD)"
                  : status == Status::malformed_record ? "pose template X/Z must be finite"
                  : status == Status::unsupported_profile ? "pose template bytes 0xA..0xD must be 0 (stationary entrance profile)"
                  : "pose template is all zero";
            return status;
        }
        out = std::move(bytes); return Status::ok;
    } catch (const std::bad_alloc&) { error = "allocation failed"; return Status::resource_exhausted; }
}
Status build_hall_presence(std::uint32_t prefix, std::uint16_t transaction, TransportBytes& out) {
    try {
        TransportBytes b(kNativePresenceBytes, 0);
        header(b, prefix, kHallPresenceKey, 0, transaction, kPresenceRepeat);
        out = std::move(b); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status build_hall_minidata(const MacAddress& local, const TransportBytes& hunter_template, std::uint8_t lobby_status,
                           std::uint32_t prefix, std::uint16_t transaction, TransportBytes& out) {
    if (lobby_status != kAnnounceLobbyStatus && lobby_status != kVisibleLobbyStatus) return Status::invalid_argument;
    if (!is_valid_unicast(local)) return Status::invalid_mac;
    HunterTemplateSummary s; const auto v = validate_hunter_template(hunter_template, s); if (v != Status::ok) return v;
    try {
        TransportBytes b(kNativeMinidataRecordBytes, 0);
        header(b, prefix, kHallMinidataKey, static_cast<std::uint16_t>(2 + kNativeMinidataBytes), transaction, kMinidataRepeat);
        const std::size_t at = kPrefix + kNativeHeader;
        put_be16(b, at, static_cast<std::uint16_t>(kNativeMinidataBytes));
        write_minidata(b, at + 2, local, &hunter_template, lobby_status);
        out = std::move(b); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status build_hall_state_reply(std::string_view name, const MacAddress& peer, const TransportBytes& pose,
                              std::uint16_t transaction, TransportBytes& out) {
    if (!valid_hall_name(name)) return Status::invalid_nickname;
    if (validate_pose_template(pose) != Status::ok) return Status::malformed_record;
    NativePeerAlias alias{}; if (encode_unicast(peer, alias) != Status::ok) return Status::invalid_mac;
    try {
        TransportBytes b(kNativeStateReplyBytes, 0);
        constexpr std::size_t x_bytes = 20 + 16;                                      // Native X header + payload slot.
        header(b, 0, kHallUnicastMessageKey, static_cast<std::uint16_t>(2 + kDescriptor + 2 + x_bytes), transaction, kMessageRepeat, 1, alias);
        std::size_t at = kPrefix + kNativeHeader;
        write_descriptor(b, at, name); at += 2 + kDescriptor;
        put_be16(b, at, static_cast<std::uint16_t>(x_bytes)); at += 2;
        b[at] = static_cast<std::uint8_t>(kStateReplyType);                          // LE32 type 15.
        std::copy(alias.begin(), alias.end(), b.begin() + static_cast<std::ptrdiff_t>(at + 4)); // Nested = outer destination.
        std::copy(pose.begin(), pose.end(), b.begin() + static_cast<std::ptrdiff_t>(at + 20)); // 0xE..0xF stay zero.
        out = std::move(b); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}

const char* outbound_name(HallOutbound k) noexcept {
    switch (k) {
    case HallOutbound::announce: return "0x6201_announce";
    case HallOutbound::presence: return "0x6003_presence";
    case HallOutbound::status2: return "0x6101_status2";
    case HallOutbound::state_reply: return "0x6404_type15";
    case HallOutbound::departure: return "0x6205_departure";
    case HallOutbound::status1: return "0x6101_status1";
    default: return "unknown";
    }
}
bool hall_outbound_permitted(bool visibility, HallOutbound k) noexcept {
    if (k == HallOutbound::announce || k == HallOutbound::departure) return true;
    return visibility && k != HallOutbound::count; // Status 2 and the rest exist only in visibility mode.
}
unsigned hall_outbound_cap(bool visibility, HallOutbound k, unsigned announce_copies) noexcept {
    if (!hall_outbound_permitted(visibility, k)) return 0;
    switch (k) {
    case HallOutbound::announce: return std::min(announce_copies, kMaxAnnounceCopies);
    case HallOutbound::presence: return kMaxPresence;
    case HallOutbound::status2: return kMaxStatus2;
    case HallOutbound::state_reply: return kMaxStateReplies;
    case HallOutbound::departure: return kMaxDeparture;
    case HallOutbound::status1: return kMaxStatus1;
    default: return 0;
    }
}

HallConstruction verify_hall_construction(const PeerConfig& local, const PeerConfig& remote,
                                          const TransportBytes& native, std::size_t expected_psp) {
    HallConstruction r; r.native_bytes = native.size();
    try {
        std::unique_ptr<PeerRegistry> registry; MembershipGeneration generation{};
        r.status = PeerRegistry::create(local, registry);
        if (r.status == Status::ok) r.status = registry->begin_membership(generation);
        if (r.status == Status::ok) r.status = registry->connect(generation, remote);
        if (r.status != Status::ok) return r;
        LobbyContext context; context.direction = LobbyDirection::native_to_psp; context.generation = generation;
        context.source = local.mac; context.allow_local_source = true; context.experimental_hall = true;
        LobbyBytes psp;
        r.status = translate_lobby_datagram(*registry, context, {native.data(), native.size()}, psp).status;
        if (r.status != Status::ok) return r;
        r.psp_bytes = psp.size();
        if (psp.size() != expected_psp) { r.status = Status::invalid_length; return r; }
        context.direction = LobbyDirection::psp_to_native;
        LobbyBytes back;
        r.status = translate_lobby_datagram(*registry, context, {psp.data(), psp.size()}, back).status;
        r.round_trip = r.status == Status::ok && back == native;
        if (r.status == Status::ok && !r.round_trip) r.status = Status::malformed_record;
    } catch (const std::bad_alloc&) { r.status = Status::resource_exhausted; }
    return r;
}

Status inspect_native_lobby(const TransportBytes& b, NativeLobbyView& out) noexcept {
    if (b.size() < kPrefix + kNativeHeader) return Status::truncated;
    NativeLobbyView v; v.size = b.size();
    v.sequence = (static_cast<std::uint32_t>(b[0]) << 24) | (static_cast<std::uint32_t>(b[1]) << 16) | (static_cast<std::uint32_t>(b[2]) << 8) | b[3];
    v.key = be16(b, 6); v.body = be16(b, 8); v.transaction = be16(b, 10); v.status = be16(b, 12);
    std::copy(b.begin() + 14, b.begin() + 30, v.destination.begin()); v.repeat = b[30];
    if (kPrefix + kNativeHeader + v.body != b.size()) return Status::malformed_record; // One record per datagram.
    if ((v.key == 0x6005 || v.key == kHallAnnounceKey || v.key == kHallReplyKey) && v.body == 2 + kDescriptor + 2 + kNativeMinidataBytes) {
        const std::size_t d = kPrefix + kNativeHeader + 2, m = d + kDescriptor + 2;
        if (be16(b, d - 2) != kDescriptor || be16(b, m - 2) != kNativeMinidataBytes) return Status::malformed_record;
        v.participant = true;
        for (std::size_t unit = 0; unit < 9; ++unit) if (b[d + 2 * unit] == 0 && b[d + 2 * unit + 1] == 0) { v.descriptor_terminated = true; break; }
        v.lobby_status = b[m + kNativeLobbyStatusOffset];
    }
    if ((v.key == kHallMessageKey || v.key == kHallUnicastMessageKey) && v.body >= 2 + kDescriptor + 2 + 20) {
        const std::size_t d = kPrefix + kNativeHeader, x = d + 2 + kDescriptor;
        if (be16(b, d) != kDescriptor || be16(b, x) < 20 || x + 2 + be16(b, x) != b.size()) return Status::malformed_record;
        v.message = true;
        v.x_type = static_cast<std::uint32_t>(b[x + 2]) | (static_cast<std::uint32_t>(b[x + 3]) << 8U) |
                   (static_cast<std::uint32_t>(b[x + 4]) << 16U) | (static_cast<std::uint32_t>(b[x + 5]) << 24U);
        std::copy(b.begin() + static_cast<std::ptrdiff_t>(x + 6), b.begin() + static_cast<std::ptrdiff_t>(x + 22), v.x_destination.begin());
    }
    out = v; return Status::ok;
}
} // namespace mhnet::probe

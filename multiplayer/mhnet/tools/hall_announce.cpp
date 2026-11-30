#include "hall_announce.hpp"
#include "mhnet/identity.hpp"
#include "mhnet/registry.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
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
    if (pose.size() != kPoseTemplateBytes || !finite(pose.data()) || !finite(pose.data() + 4) || pose[0xA] || pose[0xB] || pose[0xC] > 1 || pose[0xD])
        return Status::malformed_record;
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

namespace {
float f32(const std::uint8_t* p) noexcept { float v; std::memcpy(&v, p, 4); return v; }
std::uint16_t le16(const std::uint8_t* p) noexcept { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }
double heading_degrees(std::uint16_t h) noexcept { return h * 360.0 / 65536.0; }
double angle_between(double a, double b) noexcept { double d = std::fmod(a - b + 540.0, 360.0) - 180.0; return std::fabs(d); }
} // namespace

Status parse_movement_template(const TransportBytes& bytes, const TransportBytes& pose, std::vector<MovementSample>& out) {
    if (validate_pose_template(pose) != Status::ok) return Status::invalid_argument;
    if (bytes.size() % kMovementSampleBytes || bytes.size() / kMovementSampleBytes < 2 || bytes.size() / kMovementSampleBytes > kMaxPathSamples)
        return Status::invalid_length;
    std::vector<MovementSample> samples;
    for (std::size_t at = 0; at < bytes.size(); at += kMovementSampleBytes) {
        if (!finite(bytes.data() + at) || !finite(bytes.data() + at + 4)) return Status::malformed_record;
        samples.push_back({f32(bytes.data() + at), f32(bytes.data() + at + 4), le16(bytes.data() + at + 8), bytes[at + 10], bytes[at + 11]});
    }
    float px = f32(pose.data()), pz = f32(pose.data() + 4); bool stopped = false;
    for (std::size_t n = 0; n < samples.size(); ++n) {
        const auto& s = samples[n];
        if (s.state != 0 || s.motion > 1) return Status::unsupported_profile;      // State 0, walk 1 / stand 0 only.
        if (s.motion == 1 && stopped) return Status::unsupported_profile;          // No walking after standing.
        stopped = stopped || s.motion == 0;
        if (std::hypot(s.x - px, s.z - pz) > kMaxWalkStep) return Status::too_large; // Includes the step from spawn.
        if (s.motion == 0 && n > 0 && s.heading != samples[n - 1].heading) return Status::malformed_record;
        if (s.motion == 1 && n + 1 < samples.size()) {
            const double dx = samples[n + 1].x - s.x, dz = samples[n + 1].z - s.z;
            if (std::hypot(dx, dz) > 1.0 && angle_between(heading_degrees(s.heading), std::atan2(dx, dz) * 180.0 / 3.14159265358979323846) > kMaxWalkHeadingDeg)
                return Status::malformed_record;
        }
        px = s.x; pz = s.z;
    }
    if (samples.front().motion != 1 || samples.back().motion != 0) return Status::unsupported_profile;
    out = std::move(samples); return Status::ok;
}
Status load_movement_template(const std::string& path, const TransportBytes& pose, std::vector<MovementSample>& out, std::string& error) {
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) { error = "movement template not readable"; return Status::not_found; }
        TransportBytes bytes(kMaxPathSamples * kMovementSampleBytes + 1, 0);
        in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        bytes.resize(static_cast<std::size_t>(in.gcount()));
        const auto status = parse_movement_template(bytes, pose, out);
        if (status != Status::ok) {
            error = status == Status::invalid_length ? "movement template must be 2..6 samples of 12 bytes"
                  : status == Status::unsupported_profile ? "movement template allows only state 0, walking (1) then standing (0), ending standing"
                  : status == Status::too_large ? "movement template step exceeds 118 units (largest observed walking step), including from the spawn pose"
                  : status == Status::invalid_argument ? "pose template invalid"
                  : "movement template has non-finite coordinates or an inconsistent heading";
        }
        return status;
    } catch (const std::bad_alloc&) { error = "allocation failed"; return Status::resource_exhausted; }
}
TransportBytes movement_pose(const MovementSample& s) {
    TransportBytes p(kPoseTemplateBytes, 0);
    std::memcpy(p.data(), &s.x, 4); std::memcpy(p.data() + 4, &s.z, 4);
    p[8] = static_cast<std::uint8_t>(s.heading); p[9] = static_cast<std::uint8_t>(s.heading >> 8);
    p[0xB] = s.state; p[0xC] = s.motion; return p;
}
Status build_hall_movement(std::string_view name, const MovementSample& s, std::uint16_t transaction, TransportBytes& out) {
    if (!valid_hall_name(name)) return Status::invalid_nickname;
    if (!std::isfinite(s.x) || !std::isfinite(s.z) || s.state != 0 || s.motion > 1) return Status::malformed_record;
    try {
        TransportBytes b(kNativeMovementBytes, 0);
        constexpr std::size_t x_bytes = 20 + 16;
        header(b, 0, kHallMessageKey, static_cast<std::uint16_t>(2 + kDescriptor + 2 + x_bytes), transaction, kMessageRepeat, 1, kBroadcastAlias);
        std::size_t at = kPrefix + kNativeHeader;
        write_descriptor(b, at, name); at += 2 + kDescriptor;
        put_be16(b, at, static_cast<std::uint16_t>(x_bytes)); at += 2;
        b[at] = static_cast<std::uint8_t>(kMovementType);
        std::copy(kBroadcastAlias.begin(), kBroadcastAlias.end(), b.begin() + static_cast<std::ptrdiff_t>(at + 4));
        const auto pose = movement_pose(s);                       // 0xA and 0xD stay zero (unwritten, unread).
        std::copy(pose.begin(), pose.end(), b.begin() + static_cast<std::ptrdiff_t>(at + 20));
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
    case HallOutbound::walk: return "0x6402_type10_walk";
    case HallOutbound::stationary: return "0x6402_type10_stationary";
    default: return "unknown";
    }
}
bool hall_outbound_permitted(HallMode mode, HallOutbound k) noexcept {
    switch (k) {
    case HallOutbound::announce: case HallOutbound::departure: return true;
    case HallOutbound::presence: case HallOutbound::status2: case HallOutbound::state_reply: case HallOutbound::status1:
        return mode == HallMode::visibility || mode == HallMode::movement;
    case HallOutbound::walk: case HallOutbound::stationary: return mode == HallMode::movement; // Type 10 only in movement mode.
    default: return false;
    }
}
unsigned hall_outbound_cap(HallMode mode, HallOutbound k, unsigned announce_copies) noexcept {
    if (!hall_outbound_permitted(mode, k)) return 0;
    switch (k) {
    case HallOutbound::announce: return std::min(announce_copies, kMaxAnnounceCopies);
    case HallOutbound::presence: return kMaxPresence;
    case HallOutbound::status2: return kMaxStatus2;
    case HallOutbound::state_reply: return kMaxStateReplies;
    case HallOutbound::departure: return kMaxDeparture;
    case HallOutbound::status1: return kMaxStatus1;
    case HallOutbound::walk: return kMaxWalkUpdates;
    case HallOutbound::stationary: return kMaxStationaryUpdates;
    default: return 0;
    }
}
unsigned hall_outbound_total_cap(HallMode mode, unsigned announce_copies) noexcept {
    switch (mode) {
    case HallMode::announce: return std::min(announce_copies, kMaxAnnounceCopies) + kMaxDeparture;
    case HallMode::visibility: return kMaxVisibilityOutbound;
    case HallMode::movement: return kMaxMovementOutbound;
    }
    return 0;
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

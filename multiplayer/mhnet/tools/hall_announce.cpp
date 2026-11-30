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
void header(TransportBytes& b, std::uint32_t sequence, std::uint16_t key, std::uint16_t body, std::uint16_t transaction, std::uint8_t repeat) {
    put_be32(b, 0, sequence);
    b[4] = 2; b[5] = 0x10; put_be16(b, 6, key); put_be16(b, 8, body); put_be16(b, 10, transaction); put_be16(b, 12, 0);
    std::copy(kBroadcastAlias.begin(), kBroadcastAlias.end(), b.begin() + 14);
    b[30] = repeat; b[31] = 0; b[32] = 0xff; b[33] = 0xff;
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
        put_be16(b, at, kDescriptor); at += 2;
        for (std::size_t n = 0; n < name.size(); ++n) b[at + 2 * n] = static_cast<std::uint8_t>(name[n]); // LE16 units; NUL follows.
        at += kDescriptor;
        put_be16(b, at, static_cast<std::uint16_t>(kNativeMinidataBytes)); at += 2;
        if (hunter_template) std::copy(hunter_template->begin(), hunter_template->end(), b.begin() + static_cast<std::ptrdiff_t>(at));
        b[at + kSaveIdOffset + 0] = local[3]; b[at + kSaveIdOffset + 1] = local[4]; b[at + kSaveIdOffset + 2] = local[5];
        b[at + kNativeLobbyFlagOffset] = 0;
        b[at + kNativeLobbyStatusOffset] = kAnnounceLobbyStatus;
        out = std::move(b); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}

Status build_hall_departure(TransportBytes& out) {
    try {
        TransportBytes b(kNativeDepartureBytes, 0);
        header(b, kDepartureSequence, kHallDepartureKey, 0, kDepartureTransaction, kDepartureRepeat);
        out = std::move(b); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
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
    out = v; return Status::ok;
}
} // namespace mhnet::probe

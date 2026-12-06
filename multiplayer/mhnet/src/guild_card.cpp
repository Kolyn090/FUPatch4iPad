// Stage 4D.3E.2C Guild Card converter and relay (ORIGINAL_MULTIPLAYER_LOGIC section 30).
#include "mhnet/guild_card.hpp"
#include "mhnet/identity.hpp"

#include <algorithm>
#include <cstring>

namespace mhnet {
namespace {
// Native record: 30-byte header, D = BE16(18) + 18, X length BE16, X = type LE32 + dest16 + payload.
constexpr std::size_t kHeader = 30, kPrefix = 4, kXType = kHeader + 22, kXPayload = kHeader + 42;
constexpr std::size_t kGameBody = 42 + kNativeCardChunkPayload;  // 790
constexpr std::size_t kRelayBody = 42 + kPspCardChunkPayload;    // 794
constexpr std::size_t kAckBody = 42 + kGuildCardAckPayload;      // 54
constexpr std::size_t kMonsterRecords = 31;
constexpr std::size_t kSnapshotEntries = 13;
constexpr std::size_t kPspMonsters = 0x150, kNativeMonsters = 0x14C;
constexpr std::size_t kPspSnapshot = 0xB90, kNativeSnapshot = 0xB8C;

std::uint32_t le32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8U) |
           (static_cast<std::uint32_t>(p[2]) << 16U) | (static_cast<std::uint32_t>(p[3]) << 24U);
}
void put_le32(std::uint8_t* p, std::uint32_t v) noexcept {
    for (int i = 0; i < 4; ++i) p[i] = static_cast<std::uint8_t>(v >> (8U * static_cast<unsigned>(i)));
}
std::uint16_t le16(const std::uint8_t* p) noexcept { return static_cast<std::uint16_t>(p[0] | (p[1] << 8U)); }
void put_le16(std::uint8_t* p, unsigned v) noexcept { p[0] = static_cast<std::uint8_t>(v); p[1] = static_cast<std::uint8_t>(v >> 8U); }
std::size_t be16(const std::uint8_t* p) noexcept { return static_cast<std::size_t>(p[0]) * 256U + p[1]; }
void put_be16(std::uint8_t* p, std::size_t v) noexcept { p[0] = static_cast<std::uint8_t>(v >> 8U); p[1] = static_cast<std::uint8_t>(v); }

const NativePeerAlias& broadcast_alias() noexcept {
    static const NativePeerAlias alias = [] { NativePeerAlias a{}; (void)encode_broadcast(kBroadcastMac, a); return a; }();
    return alias;
}
bool psp_monster_ok(const std::uint8_t* r) noexcept { return (r[0] & 0xE0U) == 0 && r[1] == 0 && (r[3] & 0xC0U) == 0; }
bool native_monster_ok(const std::uint8_t* r) noexcept { const auto w = le32(r); return (w & 0x60U) == 0 && (w >> 21U) == 0; }

// Source-chunk dependencies (section 30): target chunk -> highest source chunk it needs.
// native k needs PSP {0,1,2,3,5,5}[k]; PSP k needs native {0,2,3,4,4,5}[k].
constexpr std::array<unsigned, 6> kNativeNeedsPsp{0, 1, 2, 3, 5, 5};
constexpr std::array<unsigned, 6> kPspNeedsNative{0, 2, 3, 4, 4, 5};
} // namespace

long guild_card_psp_offset(std::size_t n) noexcept {
    if (n >= kNativeCardBytes) return -1;
    if (n < 0x142) return static_cast<long>(n);
    if (n < 0x144) return -1;
    if (n < kNativeSnapshot) return static_cast<long>(n + 4);
    if (n < kNativeSnapshot + kSnapshotEntries * 0x38) {   // 0xE64
        const auto e = (n - kNativeSnapshot) / 0x38, o = (n - kNativeSnapshot) % 0x38;
        if (o < 0xC) return static_cast<long>(kPspSnapshot + e * 0x40 + o);
        if (o < 0x36) return static_cast<long>(kPspSnapshot + e * 0x40 + o + 4);
        return -1;
    }
    return static_cast<long>(n + 0x6C);
}

bool psp_card_representable(const std::uint8_t* psp) noexcept {
    for (std::size_t i = 0; i < kMonsterRecords; ++i) if (!psp_monster_ok(psp + kPspMonsters + i * 8)) return false;
    return true;
}
bool native_card_representable(const std::uint8_t* native) noexcept {
    for (std::size_t i = 0; i < kMonsterRecords; ++i) if (!native_monster_ok(native + kNativeMonsters + i * 8)) return false;
    return true;
}

bool native_card_to_psp(const std::uint8_t* native, std::uint8_t* psp) noexcept {
    if (!native_card_representable(native)) return false;
    std::memset(psp, 0, kPspCardBytes);
    for (std::size_t n = 0; n < kNativeCardBytes; ++n) {
        if (n >= kNativeMonsters && n < kNativeMonsters + kMonsterRecords * 8) continue;
        const auto p = guild_card_psp_offset(n);
        if (p >= 0) psp[p] = native[n];
    }
    for (std::size_t i = 0; i < kMonsterRecords; ++i) {
        const auto* r = native + kNativeMonsters + i * 8;
        auto* t = psp + kPspMonsters + i * 8;
        const auto w = le32(r);
        t[0] = static_cast<std::uint8_t>(w & 0x1FU);
        put_le16(t + 2, (w >> 7U) & 0x3FFFU);
        std::memcpy(t + 4, r + 4, 4);
    }
    return true;
}

bool psp_card_to_native(const std::uint8_t* psp, std::uint8_t* native) noexcept {
    if (!psp_card_representable(psp)) return false;
    std::memset(native, 0, kNativeCardBytes);
    for (std::size_t n = 0; n < kNativeCardBytes; ++n) {
        if (n >= kNativeMonsters && n < kNativeMonsters + kMonsterRecords * 8) continue;
        const auto p = guild_card_psp_offset(n);
        if (p >= 0) native[n] = psp[p];
    }
    for (std::size_t i = 0; i < kMonsterRecords; ++i) {
        const auto* r = psp + kPspMonsters + i * 8;
        auto* t = native + kNativeMonsters + i * 8;
        put_le32(t, static_cast<std::uint32_t>(r[0] & 0x1FU) | (static_cast<std::uint32_t>(le16(r + 2) & 0x3FFFU) << 7U));
        std::memcpy(t + 4, r + 4, 4);
    }
    return true;
}

GuildCardRecord parse_native_guild_card(const std::uint8_t* d, std::size_t size) noexcept {
    GuildCardRecord r{};
    if (!d || size < kPrefix + kHeader + 26) return r;
    const auto* h = d + kPrefix;
    const auto key = static_cast<std::uint16_t>(be16(h + 2));
    if (h[0] != 1 || h[1] != 0x10 || (key != 0x6402 && key != 0x6404)) return r;
    const auto body = be16(h + 4);
    if (kPrefix + kHeader + body != size) return r;   // Exactly one record.
    if (be16(h + kHeader) != 18) return r;
    const auto type = le32(d + kPrefix + kXType);
    const bool chunk = type == 0 || type == 2 || type == 16, ack = type == 1 || type == 3;
    if (!chunk && !ack) return r;
    GuildCardForm form = GuildCardForm::none;
    if (chunk && body == kGameBody) form = GuildCardForm::game_chunk;
    else if (chunk && body == kRelayBody) form = GuildCardForm::relay_chunk;
    else if (ack && body == kAckBody) form = GuildCardForm::ack;
    else return r;
    if (be16(h + kHeader + 20) != body - 22) return r;
    const auto* payload = d + kPrefix + kXPayload;
    const std::size_t n = form == GuildCardForm::ack ? kGuildCardAckPayload
                        : form == GuildCardForm::game_chunk ? kNativeCardChunkPayload : kPspCardChunkPayload;
    r.form = form; r.key = key; r.type = type; r.payload = kPrefix + kXPayload;
    r.broadcast = std::equal(broadcast_alias().begin(), broadcast_alias().end(), h + 10);
    if (!r.broadcast) r.destination_valid = decode_unicast(h + 10, 16, r.destination) == Status::ok;
    if (form == GuildCardForm::ack) { r.aux = le32(payload + 4); r.index = le32(payload + 8); }
    else { r.aux = le32(payload + n - 8); r.index = le32(payload + n - 4); }
    return r;
}

GuildCardRelay::GuildCardRelay() {
    for (auto& s : slots_) s.source.reserve(kPspCardBytes);
}

GuildCardRelay::Slot* GuildCardRelay::find(Direction d, const MacAddress& peer, std::uint32_t aux) noexcept {
    for (auto& s : slots_) if (s.used && s.direction == d && s.peer == peer && s.aux == aux) return &s;
    return nullptr;
}
GuildCardRelay::Slot* GuildCardRelay::open(Direction d, const MacAddress& peer, std::uint32_t incarnation,
                                           std::uint32_t aux, std::uint64_t now) {
    Slot* s = find(d, peer, aux);
    if (!s) for (auto& c : slots_) if (!c.used) { s = &c; break; }
    if (!s) { ++stats_.capacity; return nullptr; }
    release(*s);
    s->used = true; s->direction = d; s->peer = peer; s->incarnation = incarnation; s->aux = aux; s->last = now;
    s->source.assign(d == Direction::in ? kPspCardBytes : kNativeCardBytes, 0);
    return s;
}
void GuildCardRelay::release(Slot& s) noexcept {
    s.used = s.failed = s.has_result = s.has_route = s.save_known = false; s.have = 0; s.awaiting = -1; s.result = 0;
    s.chunk_template.clear(); s.ack_template.clear(); s.source.clear(); s.save = {}; s.chunk0_type = 0; s.route = {};
}
std::size_t GuildCardRelay::active() const noexcept {
    return static_cast<std::size_t>(std::count_if(slots_.begin(), slots_.end(), [](const Slot& s) { return s.used; }));
}
void GuildCardRelay::reset() noexcept { for (auto& s : slots_) release(s); ++stats_.resets; }
void GuildCardRelay::expire(std::uint64_t now) noexcept {
    for (auto& s : slots_) if (s.used && now - s.last >= kIdleMs) { release(s); ++stats_.expired; }
}
void GuildCardRelay::retain(const native::PeerTicket* peers, std::size_t count) noexcept {
    for (auto& s : slots_) {
        if (!s.used) continue;
        bool keep = false;
        for (std::size_t i = 0; i < count; ++i)
            if (peers[i].mac == s.peer && (s.incarnation == 0 || peers[i].incarnation == s.incarnation)) keep = true;
        if (!keep) { release(s); ++stats_.forgotten; }
    }
}

void GuildCardRelay::store_chunk(Slot& s, const std::uint8_t* payload, unsigned index, bool psp) noexcept {
    const std::size_t chunk = psp ? kPspCardChunk : kNativeCardChunk;
    const std::size_t len = index == 5 ? (psp ? kPspCardLastChunk : kNativeCardLastChunk) : chunk;
    std::memcpy(s.source.data() + index * chunk, payload + 8, len);
    s.have = index + 1;
}

LobbyBytes GuildCardRelay::build_chunk(const Slot& s, const LobbyBytes& tmpl, std::uint32_t type, unsigned index, bool to_psp) const {
    std::array<std::uint8_t, kPspCardBytes> card{};
    if (to_psp) (void)native_card_to_psp(s.source.data(), card.data());
    else (void)psp_card_to_native(s.source.data(), card.data());
    const std::size_t chunk = to_psp ? kPspCardChunk : kNativeCardChunk;
    const std::size_t len = index == 5 ? (to_psp ? kPspCardLastChunk : kNativeCardLastChunk) : chunk;
    const std::size_t payload = 8 + chunk + 8, body = 42 + payload;
    LobbyBytes out(kPrefix + kHeader + body, 0);
    std::copy_n(tmpl.begin(), kPrefix + kHeader + 22, out.begin());          // Prefix, header, D, X length.
    std::copy_n(tmpl.begin() + static_cast<long>(kXType + kPrefix), 20, out.begin() + static_cast<long>(kPrefix + kXType)); // type + dest16
    put_be16(out.data() + kPrefix + 4, body);
    put_be16(out.data() + kPrefix + kHeader + 20, body - 22);
    put_le32(out.data() + kPrefix + kXType, type);
    auto* p = out.data() + kPrefix + kXPayload;
    std::copy(s.save.begin(), s.save.end(), p);
    std::memcpy(p + 8, card.data() + index * chunk, len);   // The rest of the chunk stays zero.
    put_le32(p + 8 + chunk, s.aux);
    put_le32(p + 12 + chunk, index);
    return out;
}
LobbyBytes GuildCardRelay::rewrite_ack(const LobbyBytes& tmpl, std::uint32_t index) {
    LobbyBytes out = tmpl;
    put_le32(out.data() + kPrefix + kXPayload + 8, index);
    return out;
}

GuildCardDisposition GuildCardRelay::outbound(const GuildCardRoute& route, const native::PeerTicket* peers, std::size_t count,
                                              const std::uint8_t* d, std::size_t size,
                                              std::uint64_t now, std::vector<GuildCardAction>& out) {
    const auto rec = parse_native_guild_card(d, size);
    if (rec.form == GuildCardForm::none || rec.form == GuildCardForm::relay_chunk) return GuildCardDisposition::not_card;
    if (rec.index >= kGuildCardChunks) { ++stats_.unexpected; return GuildCardDisposition::dropped; }
    const LobbyBytes bytes(d, d + size);
    const auto* payload = d + rec.payload;
    // Recipient: the record header's destination (section 32). A directed route must agree with
    // it; a broadcast route (sendUDPALL) is the native game's normal transport for every record.
    MacAddress peer = kBroadcastMac;
    std::uint32_t incarnation = 0;
    if (!rec.broadcast) {
        const native::PeerTicket* ticket = nullptr;
        for (std::size_t i = 0; rec.destination_valid && i < count; ++i)
            if (peers[i].mac == rec.destination) ticket = &peers[i];
        if (!ticket || (!route.destination.broadcast && route.destination.mac != rec.destination)) {
            ++stats_.unknown_recipient; return GuildCardDisposition::dropped;
        }
        peer = ticket->mac; incarnation = ticket->incarnation;
    } else if (!route.destination.broadcast) { ++stats_.unknown_recipient; return GuildCardDisposition::dropped; }
    if (rec.form == GuildCardForm::game_chunk) {
        // Native sender -> PSP-format wire.
        if (rec.broadcast) {
            // Automatic chunk 0 (type 2): PSP chunk 0 needs only native chunk 0.
            if (rec.index != 0 || rec.key != 0x6402) { ++stats_.unexpected; return GuildCardDisposition::dropped; }
            Slot tmp{}; tmp.source.assign(kNativeCardBytes, 0); tmp.aux = rec.aux;
            std::copy_n(payload, 8, tmp.save.begin());
            store_chunk(tmp, payload, 0, false);
            if (!native_card_representable(tmp.source.data())) { ++stats_.unrepresentable; return GuildCardDisposition::dropped; }
            out.push_back({GuildCardAction::Kind::to_remote, peer, route, build_chunk(tmp, bytes, rec.type, 0, true), false});
            ++stats_.broadcasts; ++stats_.chunks_out;
            return GuildCardDisposition::consumed;
        }
        Slot* s = nullptr;
        if (rec.index == 0) {
            s = open(Direction::out, peer, incarnation, rec.aux, now);
            if (!s) return GuildCardDisposition::dropped;
            std::copy_n(payload, 8, s->save.begin()); s->save_known = true; s->chunk0_type = rec.type;
        } else {
            s = find(Direction::out, peer, rec.aux);
            if (!s) { ++stats_.no_transfer; return GuildCardDisposition::dropped; }
            if (!s->save_known) { std::copy_n(payload, 8, s->save.begin()); s->save_known = true; }
            if (s->failed || rec.index != s->have || !std::equal(s->save.begin(), s->save.end(), payload)) {
                ++stats_.unexpected; return GuildCardDisposition::dropped;
            }
        }
        store_chunk(*s, payload, rec.index, false);
        s->chunk_template = bytes; s->route = route; s->has_route = true; s->last = now;
        if (rec.index == 0 && !native_card_representable(s->source.data())) {
            s->failed = true; ++stats_.unrepresentable; return GuildCardDisposition::dropped;
        }
        ++stats_.chunks_in;
        if (rec.index == 1) {
            // PSP chunk 1 needs native chunk 2: relay acknowledgment of the validated, buffered
            // native chunk 1, carrying the latest real result from the same recipient.
            if (!s->has_result || s->ack_template.empty()) { ++stats_.unexpected; return GuildCardDisposition::dropped; }
            out.push_back({GuildCardAction::Kind::to_local, peer, {}, rewrite_ack(s->ack_template, 1), true});
            ++stats_.relay_acks;
            return GuildCardDisposition::consumed;
        }
        // Native chunk i completes PSP chunk {0,-,1,2,3,5}[i] (PSP 4 waits for PSP ack 3).
        const unsigned target = rec.index == 0 ? 0U : rec.index == 5 ? 5U : rec.index - 1U;
        if (kPspNeedsNative[target] > rec.index) { ++stats_.unexpected; return GuildCardDisposition::dropped; }
        out.push_back({GuildCardAction::Kind::to_remote, peer, route, build_chunk(*s, bytes, rec.index == 0 ? s->chunk0_type : rec.type, target, true), false});
        s->awaiting = static_cast<int>(target); ++stats_.chunks_out;
        return GuildCardDisposition::consumed;
    }
    // Game acknowledgment: local native receiver of a PSP-format transfer.
    if (rec.broadcast || rec.key != 0x6404) { ++stats_.unexpected; return GuildCardDisposition::dropped; }
    Slot* s = find(Direction::in, peer, rec.aux);
    if (!s) { ++stats_.no_transfer; return GuildCardDisposition::dropped; }
    if (s->awaiting != static_cast<int>(rec.index)) { ++stats_.unexpected; return GuildCardDisposition::dropped; }
    s->ack_template = bytes; s->result = le32(payload); s->has_result = true;
    s->route = route; s->has_route = true; s->last = now; s->awaiting = -1;
    if (rec.index == 4) {
        // Consumed: the PSP sender already advanced on the relay acknowledgment. Deliver native 5.
        ++stats_.acks_consumed;
        if (s->have < 6) { ++stats_.unexpected; return GuildCardDisposition::consumed; }
        out.push_back({GuildCardAction::Kind::to_local, peer, {}, build_chunk(*s, s->chunk_template, le32(s->chunk_template.data() + kPrefix + kXType), 5, false), false});
        s->awaiting = 5; ++stats_.chunks_out;
        return GuildCardDisposition::consumed;
    }
    out.push_back({GuildCardAction::Kind::to_remote, peer, route, bytes, false});
    ++stats_.acks_forwarded;
    if (rec.index == 5) { ++stats_.final_results; release(*s); }
    return GuildCardDisposition::consumed;
}

GuildCardDisposition GuildCardRelay::inbound(const native::PeerTicket& ticket, const std::uint8_t* d, std::size_t size,
                                             std::uint64_t now, std::vector<GuildCardAction>& out) {
    const auto rec = parse_native_guild_card(d, size);
    if (rec.form == GuildCardForm::none) return GuildCardDisposition::not_card;
    if (rec.form == GuildCardForm::game_chunk || rec.index >= kGuildCardChunks) { ++stats_.unexpected; return GuildCardDisposition::dropped; }
    const LobbyBytes bytes(d, d + size);
    const auto* payload = d + rec.payload;
    const auto peer = ticket.mac;
    if (rec.form == GuildCardForm::relay_chunk) {
        // PSP-format sender -> local native receiver. Only automatic chunk 0 is broadcast.
        if (rec.broadcast && (rec.index != 0 || rec.key != 0x6402)) { ++stats_.unexpected; return GuildCardDisposition::dropped; }
        Slot* s = nullptr;
        if (rec.index == 0) {
            s = open(Direction::in, peer, ticket.incarnation, rec.aux, now);
            if (!s) return GuildCardDisposition::dropped;
            std::copy_n(payload, 8, s->save.begin()); s->save_known = true; s->chunk0_type = rec.type;
        } else {
            s = find(Direction::in, peer, rec.aux);
            if (!s) { ++stats_.no_transfer; return GuildCardDisposition::dropped; }
            if (s->failed || rec.index != s->have || !std::equal(s->save.begin(), s->save.end(), payload)) {
                ++stats_.unexpected; return GuildCardDisposition::dropped;
            }
        }
        store_chunk(*s, payload, rec.index, true);
        s->chunk_template = bytes; s->last = now;
        if (rec.index == 0 && !psp_card_representable(s->source.data())) {
            s->failed = true; ++stats_.unrepresentable; return GuildCardDisposition::dropped;
        }
        ++stats_.chunks_in;
        if (rec.index == 4) {
            // Native chunk 4 needs PSP chunk 5: relay acknowledgment of the validated, buffered
            // PSP chunk 4, carrying the latest real result of the local receiver (ack 3).
            if (!s->has_result || s->ack_template.empty() || !s->has_route) { ++stats_.unexpected; return GuildCardDisposition::dropped; }
            out.push_back({GuildCardAction::Kind::to_remote, peer, s->route, rewrite_ack(s->ack_template, 4), true});
            ++stats_.relay_acks;
            return GuildCardDisposition::consumed;
        }
        // PSP chunk j completes native chunk {0,1,2,3,-,4}[j] (native 5 waits for native ack 4).
        const unsigned target = rec.index == 5 ? 4U : rec.index;
        if (kNativeNeedsPsp[target] > rec.index) { ++stats_.unexpected; return GuildCardDisposition::dropped; }
        out.push_back({GuildCardAction::Kind::to_local, peer, {}, build_chunk(*s, bytes, rec.index == 0 ? s->chunk0_type : rec.type, target, false), false});
        s->awaiting = static_cast<int>(target); ++stats_.chunks_out;
        return GuildCardDisposition::consumed;
    }
    // PSP-format acknowledgment to the local native sender.
    if (rec.broadcast || rec.key != 0x6404) { ++stats_.unexpected; return GuildCardDisposition::dropped; }
    Slot* s = find(Direction::out, peer, rec.aux);
    if (!s && rec.index == 0) {
        // First acknowledgment of an automatic broadcast chunk 0: per-recipient transfer starts.
        s = open(Direction::out, peer, ticket.incarnation, rec.aux, now);
        if (!s) return GuildCardDisposition::dropped;
        s->have = 1; s->awaiting = 0;
    }
    if (!s) { ++stats_.no_transfer; return GuildCardDisposition::dropped; }
    if (s->awaiting != static_cast<int>(rec.index)) { ++stats_.unexpected; return GuildCardDisposition::dropped; }
    s->ack_template = bytes; s->result = le32(payload); s->has_result = true; s->last = now; s->awaiting = -1;
    if (s->incarnation == 0) s->incarnation = ticket.incarnation;
    if (rec.index == 3) {
        // Consumed: PSP chunk 4 needs only native chunk 4, already buffered.
        ++stats_.acks_consumed;
        if (s->have < 5 || !s->has_route) { ++stats_.unexpected; return GuildCardDisposition::consumed; }
        out.push_back({GuildCardAction::Kind::to_remote, peer, s->route,
                       build_chunk(*s, s->chunk_template, le32(s->chunk_template.data() + kPrefix + kXType), 4, true), false});
        s->awaiting = 4; ++stats_.chunks_out;
        return GuildCardDisposition::consumed;
    }
    // PSP ack j answers native chunk {0,2,3,-,4,5}[j].
    const std::uint32_t native_index = rec.index == 0 ? 0U : rec.index <= 2 ? rec.index + 1U : rec.index;
    out.push_back({GuildCardAction::Kind::to_local, peer, {}, rewrite_ack(bytes, native_index), false});
    ++stats_.acks_forwarded;
    if (rec.index == 5) { ++stats_.final_results; release(*s); }
    return GuildCardDisposition::consumed;
}

} // namespace mhnet

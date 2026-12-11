#include "mhnet/native_lobby.hpp"
#include "mhnet/identity.hpp"
#include "mhnet/lobby_codec.hpp"
#include <algorithm>
#include <cstring>

namespace mhnet::native {

OutboundLobbyQueue::OutboundLobbyQueue(std::size_t capacity) : slots_(capacity == 0 ? 1 : capacity) {}

OutboundLobbyQueue::Push OutboundLobbyQueue::push(const PeerTicket& destination, const std::uint8_t* data,
                                                  std::size_t size, std::uint64_t now_ms, const OutboundStamp& stamp,
                                                  std::uint16_t port) noexcept {
    if (size > kLobbyEntryBytes || (size != 0 && data == nullptr)) {
        std::lock_guard<std::mutex> l(mutex_); ++stats_.too_large; return Push::too_large;
    }
    std::lock_guard<std::mutex> l(mutex_);
    if (closed_) { ++stats_.closed; return Push::closed; }
    if (count_ == slots_.size()) { ++stats_.full; return Push::full; }
    auto& e = slots_[(head_ + count_) % slots_.size()];
    e.stamp = stamp; e.destination = destination; e.port = port; e.sequence = ++next_sequence_; e.enqueued_ms = now_ms; e.size = size;
    if (size) std::memcpy(e.bytes.data(), data, size);       // Copy before the caller releases its buffer.
    ++count_; ++stats_.pushed; stats_.high_water = std::max(stats_.high_water, count_);
    return Push::ok;
}

bool OutboundLobbyQueue::pop(OutboundLobbyEntry& out) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    if (count_ == 0) return false;
    auto& e = slots_[head_];
    out.stamp = e.stamp; out.destination = e.destination; out.port = e.port; out.sequence = e.sequence; out.enqueued_ms = e.enqueued_ms; out.size = e.size;
    std::memcpy(out.bytes.data(), e.bytes.data(), e.size);
    head_ = (head_ + 1) % slots_.size(); --count_; ++stats_.popped;
    return true;
}

std::size_t OutboundLobbyQueue::flush() noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    const auto n = count_; head_ = 0; count_ = 0; stats_.flushed += n; return n;
}

void OutboundLobbyQueue::close() noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    closed_ = true; stats_.flushed += count_; head_ = 0; count_ = 0;
}

OutboundLobbyStats OutboundLobbyQueue::stats() const noexcept {
    std::lock_guard<std::mutex> l(mutex_); auto s = stats_; s.depth = count_; return s;
}

InboundLobbyQueue::InboundLobbyQueue(std::size_t capacity) : slots_(capacity == 0 ? 1 : capacity) {}

NativeReceiveSnapshot NativeReceiveStats::snapshot() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_); return values_;
}

InboundLobbyQueue::Push InboundLobbyQueue::push(const PeerTicket& source, std::uint16_t port, bool critical,
                                                const std::uint8_t* data, std::size_t size, ReceiveToken context) noexcept {
    if (size > kLobbyEntryBytes || (size != 0 && data == nullptr)) {
        std::lock_guard<std::mutex> l(mutex_); ++stats_.too_large; return Push::too_large;
    }
    std::lock_guard<std::mutex> l(mutex_);
    if (closed_) { ++stats_.closed; return Push::closed; }
    Push result = Push::ok;
    const auto cap = slots_.size();
    if (count_ == cap) {
        // Evict the oldest non-critical entry, keeping order of the rest.
        std::size_t victim = cap;
        for (std::size_t i = 0; i < count_; ++i) if (!slots_[(head_ + i) % cap].critical) { victim = i; break; }
        if (victim == cap) { ++stats_.dropped_critical; return Push::dropped_full_critical; }
        for (std::size_t i = victim; i + 1 < count_; ++i) {
            auto& to = slots_[(head_ + i) % cap]; const auto& from = slots_[(head_ + i + 1) % cap];
            to.context = from.context; to.source = from.source; to.port = from.port; to.critical = from.critical; to.size = from.size;
            std::memcpy(to.bytes.data(), from.bytes.data(), from.size);
        }
        --count_; ++stats_.evicted_normal; result = Push::evicted_oldest_normal;
    }
    auto& e = slots_[(head_ + count_) % cap];
    e.context = context; e.source = source; e.port = port; e.critical = critical; e.size = size;
    if (size) std::memcpy(e.bytes.data(), data, size);
    ++count_; ++stats_.pushed; stats_.high_water = std::max(stats_.high_water, count_);
    return result;
}

bool InboundLobbyQueue::pop(InboundLobbyEntry& out) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    if (count_ == 0) return false;
    auto& e = slots_[head_];
    out.context = e.context; out.source = e.source; out.port = e.port; out.critical = e.critical; out.size = e.size;
    std::memcpy(out.bytes.data(), e.bytes.data(), e.size);
    head_ = (head_ + 1) % slots_.size(); --count_; ++stats_.popped;
    return true;
}

std::size_t InboundLobbyQueue::flush() noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    const auto n = count_; head_ = 0; count_ = 0; stats_.flushed += n; return n;
}

void InboundLobbyQueue::close() noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    closed_ = true; stats_.flushed += count_; head_ = 0; count_ = 0;
}

InboundLobbyStats InboundLobbyQueue::stats() const noexcept {
    std::lock_guard<std::mutex> l(mutex_); auto s = stats_; s.depth = count_; return s;
}

int deliver_native_receive(InboundLobbyQueue& queue, Adapter& adapter, void* buffer, int max_length,
                           char* sender16, unsigned short* port, NativeReceiveStats& stats) noexcept {
    return adapter.deliver_receive(queue, buffer, max_length, sender16, port, stats);
}

// Native-form 0x6404 exchange record header check (h = 30-byte record header; LE32 type at h+52).
static bool native_exchange_record(const std::uint8_t* h, std::size_t body) noexcept {
    if (h[0] != 1 || h[1] != 0x10 || h[2] != 0x64 || h[3] != 0x04 || h[53] || h[54] || h[55]) return false;
    const unsigned type = h[52];
    return ((type == 6 || type == 7) && body == 46) || (type == 8 && body == 50) ||
           (type == 17 && body == 58) || (type == 18 && body == 178);
}

// Stage 4D.3E.2C Guild Card records (section 30). `chunk_body` is 794 for MHNet's relay form
// (transmission) and 790 for the game's own form (delivery). Acknowledgments are 54 on both.
// Chunks: 0x6404 types 0/2/16, 0x6402 types 2/16 (automatic broadcast); acknowledgments 0x6404.
static bool native_card_record(const std::uint8_t* h, std::size_t body, std::size_t chunk_body) noexcept {
    if (h[0] != 1 || h[1] != 0x10 || h[2] != 0x64 || (h[3] != 0x02 && h[3] != 0x04) || h[53] || h[54] || h[55]) return false;
    const unsigned type = h[52];
    if (body == chunk_body) return type == 2 || type == 16 || (type == 0 && h[3] == 0x04);
    return body == 54 && (type == 1 || type == 3) && h[3] == 0x04;
}

// Transmission policy only. Codec and routing validation still run independently over the whole
// datagram. Exact family/kind/body sizes prevent broadening eligibility via a supported key.
bool outbound_lobby_eligible(const std::uint8_t* data, std::size_t size) noexcept {
    if (!data || size <= 4 || size > kLobbyEntryBytes) return false;
    std::size_t at = 4;
    while (at < size) {
        if (size - at < 30) return false;
        const auto* h = data + at;
        const auto key = (static_cast<unsigned>(h[2]) << 8U) | h[3];
        const std::size_t body = (static_cast<unsigned>(h[4]) << 8U) | h[5];
        if (body > size - at - 30) return false;
        bool eligible = h[1] == 0x10 && h[0] == 2 && (((key == 0x6003 || key == 0x6004) && body == 0) ||
            ((key == 0x6005 || key == 0x6201) && body == 208) || (key == 0x6101 && body == 188));
        // Game-owned quest keepalive / acknowledgment. Reuse the header-only codec;
        // identity, routing and send lifetime remain validated by the bridge.
        eligible = eligible || (h[0] == 2 && h[1] == 0x10 &&
            (key == 0x6001 || key == 0x6002) && body == 0 && h[28] == 255 && h[29] == 255);
        // Native message body: D descriptor(20), X length(2), LE32 nested type.
        if (h[1] == 0x10 && h[0] == 1 && (key == 0x6402 || key == 0x6404) && (body == 58 || body == 43)) {
            const unsigned type = h[52];
            eligible = h[53] == 0 && h[54] == 0 && h[55] == 0 &&
                ((body == 43 && type == 14) ||
                 (body == 58 && (type == (key == 0x6402 ? 10U : 15U) ||
                                (key == 0x6402 && type == 9))));
        }
        // Seat messages use exactly two payload bytes (native D/X body 44).
        eligible = eligible || (h[0] == 1 && h[1] == 0x10 && body == 44 &&
            (key == 0x6404 || key == 0x6402) && h[53] == 0 && h[54] == 0 && h[55] == 0 &&
            (h[52] == 12 || (key == 0x6404 && (h[52] == 11 || h[52] == 13))));
        // Stage 4D.3E.1: directed item and Felyne exchange (native body = 42 + payload).
        eligible = eligible || native_exchange_record(h, body);
        eligible = eligible || native_card_record(h, body, 794);
        eligible = eligible || quest_lobby_record_eligible({h, 30 + body});
        if (!eligible) return false;
        at += 30 + body;
    }
    return at == size;
}

std::uint16_t native_lobby_key(const std::uint8_t* data, std::size_t size) noexcept {
    if (!data || size < 8) return 0;
    return static_cast<std::uint16_t>((static_cast<unsigned>(data[6]) << 8U) | data[7]);
}

// ---------------------------------------------------------------- Stage 4E.3 identification gate
namespace {
// Walks native-form records (BE32 prefix, 30-byte header + BE16 body). Header-only 0x6004 and
// D+B 0x6005/0x6201 are matched with the exact family/kind the outbound policy admits.
template <class F> bool walk_native_records(const std::uint8_t* data, std::size_t size, F&& f) noexcept {
    if (!data || size < 4) return false;
    for (std::size_t off = 4; off < size;) {
        if (size - off < 30) return false;
        const auto* r = data + off;
        const std::size_t body = (static_cast<unsigned>(r[4]) << 8U) | r[5];
        if (body > size - off - 30) return false;
        f(r, body);
        off += 30 + body;
    }
    return true;
}
unsigned record_key(const std::uint8_t* r) noexcept { return (static_cast<unsigned>(r[2]) << 8U) | r[3]; }
bool participant_record(const std::uint8_t* r) noexcept { return r[0] == 2 && r[1] == 0x10; }
} // namespace

void IdentifyReplyGate::scope(std::uint64_t generation) noexcept {
    if (generation == generation_) return;
    generation_ = generation; joined_ = false; owed_ = {};
}

void IdentifyReplyGate::inbound(const PeerTicket& source, const std::uint8_t* data, std::size_t size) noexcept {
    if (source.broadcast || source.incarnation == 0) return;
    std::uint32_t requests = 0;
    walk_native_records(data, size, [&](const std::uint8_t* r, std::size_t body) {
        if (participant_record(r) && record_key(r) == 0x6004 && body == 0) ++requests;
    });
    if (!requests) return;
    scope(source.generation);
    Owed* slot = nullptr;
    for (auto& o : owed_) if (o.count && o.ticket.mac == source.mac) { slot = &o; break; }
    if (slot && slot->ticket.incarnation != source.incarnation) *slot = {};   // Re-admitted peer.
    if (!slot) for (auto& o : owed_) if (!o.count) { slot = &o; break; }
    if (!slot) return;                                                      // Bounded: kMaxPeers.
    slot->ticket = source;
    slot->count = std::min<std::uint32_t>(slot->count + requests, 0xFFFFU);
    stats_.requests += requests;
}

bool IdentifyReplyGate::outbound(std::uint64_t generation, const PeerTicket* peers, std::size_t count,
                                 const std::uint8_t* data, std::size_t size) noexcept {
    scope(generation);
    // Owed replies of peers that are no longer current (departed or re-admitted) are dropped.
    for (auto& o : owed_) {
        if (!o.count) continue;
        bool current = false;
        for (std::size_t i = 0; peers && i < count; ++i)
            current = current || (!peers[i].broadcast && peers[i].mac == o.ticket.mac &&
                                  peers[i].incarnation == o.ticket.incarnation && peers[i].generation == o.ticket.generation);
        if (!current) o = {};
    }
    std::array<std::uint32_t, kMaxPeers> use{};
    bool unsolicited = false, any = false;
    const bool walked = walk_native_records(data, size, [&](const std::uint8_t* r, std::size_t) {
        if (!participant_record(r) || record_key(r) != 0x6005) return;
        any = true;
        MacAddress mac{};
        std::size_t slot = owed_.size();
        if (decode_unicast(r + 10, std::tuple_size<NativePeerAlias>::value, mac) == Status::ok)
            for (std::size_t i = 0; i < owed_.size(); ++i)
                if (owed_[i].count > use[i] && owed_[i].ticket.mac == mac) slot = i;
        if (slot == owed_.size()) unsolicited = true; else ++use[slot];
    });
    if (!walked || !any) return true;          // Malformed walks are left to the codec and policy.
    if (unsolicited && !joined_) { ++stats_.suppressed; return false; }
    for (std::size_t i = 0; i < owed_.size(); ++i) {
        owed_[i].count -= use[i]; stats_.answered += use[i];
        if (!owed_[i].count) owed_[i] = {};
    }
    return true;
}

void IdentifyReplyGate::transmitted(std::uint64_t generation, const std::uint8_t* data, std::size_t size) noexcept {
    scope(generation);
    walk_native_records(data, size, [&](const std::uint8_t* r, std::size_t) {
        if (participant_record(r) && record_key(r) == 0x6201) joined_ = true;
    });
}

bool native_lobby_critical(const std::uint8_t* data, std::size_t size) noexcept {
    if (!data || size < 4) return false;
    std::size_t off = 4;                                   // Skip the BE32 datagram prefix.
    while (off + 30 <= size) {
        const std::uint16_t key = static_cast<std::uint16_t>((static_cast<unsigned>(data[off + 2]) << 8U) | data[off + 3]);
        if (key == 0x6201 || key == 0x6202 || key == 0x6005 || key == 0x6205) return true;
        const unsigned body = (static_cast<unsigned>(data[off + 4]) << 8U) | data[off + 5];
        if (body > size - off - 30) return false;          // Malformed walk: conservative false.
        // Stage 4D.3E.1: an exchange record is a single-shot transaction step: never evicted.
        if (body >= 26 && native_exchange_record(data + off, body)) return true;
        // Stage 4D.3E.2C: Guild Card chunks and acknowledgments are paced one at a time.
        if (body >= 26 && native_card_record(data + off, body, 790)) return true;
        off += 30 + body;
    }
    return false;
}

// ---------------------------------------------------------------- Stage 4D.2C stream slots
bool NativeStreamSlots::Ring::push(const std::uint8_t* d, std::size_t n) noexcept {
    if (n > space()) return false;
    for (std::size_t i = 0; i < n; ++i) bytes[(head + size + i) % bytes.size()] = d[i];
    size += n; return true;
}
std::size_t NativeStreamSlots::Ring::peek(std::uint8_t* d, std::size_t n) const noexcept {
    const auto count = std::min(n, size);
    for (std::size_t i = 0; i < count; ++i) d[i] = bytes[(head + i) % bytes.size()];
    return count;
}
void NativeStreamSlots::Ring::drop(std::size_t n) noexcept {
    n = std::min(n, size); head = (head + n) % bytes.size(); size -= n;
}
NativeStreamSlots::NativeStreamSlots() {
    for (auto& s : slots_) { s.out.bytes.assign(kStreamRingBytes, 0); s.in.bytes.assign(kStreamRingBytes, 0); }
}
NativeStreamSlots::Slot* NativeStreamSlots::live(int slot, std::uint64_t incarnation) noexcept {
    if (slot < 0 || static_cast<std::size_t>(slot) >= kStreamSlots) return nullptr;
    auto& s = slots_[static_cast<std::size_t>(slot)];
    return s.state != StreamSlotState::free && s.incarnation == incarnation ? &s : nullptr;
}
const NativeStreamSlots::Slot* NativeStreamSlots::live(int slot, std::uint64_t incarnation) const noexcept {
    return const_cast<NativeStreamSlots*>(this)->live(slot, incarnation);
}
int NativeStreamSlots::claim(std::uint16_t port, std::uint64_t generation, StreamSlotState state) noexcept {
    for (std::size_t i = 0; i < kStreamSlots; ++i) {
        auto& s = slots_[i];
        if (s.state != StreamSlotState::free) continue;
        s.state = state; s.incarnation = ++next_incarnation_; s.generation = generation; s.port = port;
        s.connect_requested = s.accept_reported = s.remote_closed = false; s.peer = {}; s.out.clear(); s.in.clear();
        return static_cast<int>(i);
    }
    return -1;
}
int NativeStreamSlots::open(const char* peer16, std::uint16_t port, std::uint64_t generation) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    const int slot = claim(port, generation, StreamSlotState::connector);
    if (slot >= 0) {
        if (peer16) std::memcpy(slots_[static_cast<std::size_t>(slot)].peer.data(), peer16, 16);
        ++stats_.opened;
    }
    return slot;
}
int NativeStreamSlots::listen(std::uint16_t port, std::uint64_t generation) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    const int slot = claim(port, generation, StreamSlotState::listener);
    if (slot >= 0) ++stats_.listened;
    return slot;
}
int NativeStreamSlots::connect(int slot, bool matching) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    if (slot < 0 || static_cast<std::size_t>(slot) >= kStreamSlots || slots_[static_cast<std::size_t>(slot)].state == StreamSlotState::free) return -1;
    if (!matching) return -2;
    auto& s = slots_[static_cast<std::size_t>(slot)];
    if (s.peer[0] == 0) return -3;
    if (s.state == StreamSlotState::connected) return 1;
    if (s.state == StreamSlotState::connector) s.connect_requested = true;
    return 0;   // Pending; a failed attempt also stays pending until the game's own retry closes it.
}
int NativeStreamSlots::accept(int slot, bool matching, char* sender16, unsigned short* port) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    if (slot < 0 || static_cast<std::size_t>(slot) >= kStreamSlots || slots_[static_cast<std::size_t>(slot)].state == StreamSlotState::free) return -1;
    if (!matching) return -2;
    auto& s = slots_[static_cast<std::size_t>(slot)];
    if (s.state != StreamSlotState::connected || s.accept_reported || !sender16 || !port) return 0;
    std::memcpy(sender16, s.peer.data(), 16); *port = s.port; s.accept_reported = true;
    return 1;
}
int NativeStreamSlots::send(int slot, bool matching, const void* data, int length) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    if (!matching || slot < 0 || static_cast<std::size_t>(slot) >= kStreamSlots) return -1;
    auto& s = slots_[static_cast<std::size_t>(slot)];
    if (s.state == StreamSlotState::free || (s.state != StreamSlotState::connected && s.state != StreamSlotState::broken)) return -1;
    if (s.state == StreamSlotState::broken && s.remote_closed && length > 0 && data) {   // Accepted, discarded.
        stats_.remote_closed_discarded_bytes += static_cast<std::uint64_t>(length); return 0;
    }
    if (s.state == StreamSlotState::broken || length <= 0 || !data ||
        !s.out.push(static_cast<const std::uint8_t*>(data), static_cast<std::size_t>(length))) { ++stats_.send_failures; return 1; }
    stats_.sent_bytes += static_cast<std::uint64_t>(length);
    return 0;
}
int NativeStreamSlots::recv(int slot, bool matching, void* data, int length) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    if (!matching || slot < 0 || static_cast<std::size_t>(slot) >= kStreamSlots) return -1;
    auto& s = slots_[static_cast<std::size_t>(slot)];
    if (s.state != StreamSlotState::connected && s.state != StreamSlotState::broken) return -1;
    if (length <= 0 || !data) return 0;
    const auto n = s.in.peek(static_cast<std::uint8_t*>(data), static_cast<std::size_t>(length));
    s.in.drop(n); stats_.received_bytes += n;
    return static_cast<int>(n);
}
void NativeStreamSlots::close(int slot) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    if (slot < 0 || static_cast<std::size_t>(slot) >= kStreamSlots) return;
    auto& s = slots_[static_cast<std::size_t>(slot)];
    if (s.state == StreamSlotState::free) return;
    s.state = StreamSlotState::free; s.remote_closed = false; s.out.clear(); s.in.clear(); ++stats_.closed;
}
std::size_t NativeStreamSlots::views(std::array<StreamSlotView, kStreamSlots>& out) const noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    std::size_t n = 0;
    for (std::size_t i = 0; i < kStreamSlots; ++i) {
        const auto& s = slots_[i];
        if (s.state == StreamSlotState::free) continue;
        out[n++] = StreamSlotView{static_cast<int>(i), s.incarnation, s.generation, s.state, s.connect_requested, s.port, s.peer, s.out.size, s.in.space(), s.remote_closed};
    }
    return n;
}
void NativeStreamSlots::mark_connected(int slot, std::uint64_t inc, const NativePeerAlias& peer) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    auto* s = live(slot, inc);
    if (!s || (s->state != StreamSlotState::connector && s->state != StreamSlotState::listener)) return;
    if (s->state == StreamSlotState::listener) { s->peer = peer; ++stats_.accepted; } else ++stats_.connected;
    s->state = StreamSlotState::connected;
}
void NativeStreamSlots::mark_broken(int slot, std::uint64_t inc) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    auto* s = live(slot, inc);
    if (s && s->state == StreamSlotState::connected) { s->state = StreamSlotState::broken; s->out.clear(); ++stats_.broken; }
}
void NativeStreamSlots::mark_remote_closed(int slot, std::uint64_t inc) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    auto* s = live(slot, inc);
    if (s && s->state == StreamSlotState::connected) {
        s->state = StreamSlotState::broken; s->remote_closed = true; s->out.clear(); ++stats_.broken; ++stats_.remote_closed;
    }
}
void NativeStreamSlots::mark_peer_lost(int slot, std::uint64_t inc) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    auto* s = live(slot, inc);
    if (s && s->state == StreamSlotState::broken && s->remote_closed) { s->remote_closed = false; ++stats_.remote_closed_peer_lost; }
}
std::size_t NativeStreamSlots::peek_outbound(int slot, std::uint64_t inc, std::uint8_t* out, std::size_t max) const noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    const auto* s = live(slot, inc);
    return s && s->state == StreamSlotState::connected ? s->out.peek(out, max) : 0;
}
void NativeStreamSlots::drop_outbound(int slot, std::uint64_t inc, std::size_t n) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    if (auto* s = live(slot, inc)) { s->out.drop(n); stats_.owner_out_bytes += n; }
}
bool NativeStreamSlots::put_inbound(int slot, std::uint64_t inc, const std::uint8_t* data, std::size_t n) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    auto* s = live(slot, inc);
    if (!s || (s->state != StreamSlotState::connected && s->state != StreamSlotState::broken) || !s->in.push(data, n)) return false;
    stats_.owner_in_bytes += n; return true;
}
void NativeStreamSlots::reset() noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    for (auto& s : slots_) if (s.state != StreamSlotState::free) { s.state = StreamSlotState::free; s.remote_closed = false; s.out.clear(); s.in.clear(); ++stats_.reset; }
}
StreamSlotStats NativeStreamSlots::stats() const noexcept { std::lock_guard<std::mutex> l(mutex_); return stats_; }
} // namespace mhnet::native

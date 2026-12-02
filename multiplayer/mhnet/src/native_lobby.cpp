#include "mhnet/native_lobby.hpp"
#include "mhnet/identity.hpp"
#include <algorithm>
#include <cstring>

namespace mhnet::native {

OutboundLobbyQueue::OutboundLobbyQueue(std::size_t capacity) : slots_(capacity == 0 ? 1 : capacity) {}

OutboundLobbyQueue::Push OutboundLobbyQueue::push(const PeerTicket& destination, const std::uint8_t* data,
                                                  std::size_t size, std::uint64_t now_ms) noexcept {
    if (size > kLobbyEntryBytes || (size != 0 && data == nullptr)) {
        std::lock_guard<std::mutex> l(mutex_); ++stats_.too_large; return Push::too_large;
    }
    std::lock_guard<std::mutex> l(mutex_);
    if (closed_) { ++stats_.closed; return Push::closed; }
    if (count_ == slots_.size()) { ++stats_.full; return Push::full; }
    auto& e = slots_[(head_ + count_) % slots_.size()];
    e.destination = destination; e.sequence = ++next_sequence_; e.enqueued_ms = now_ms; e.size = size;
    if (size) std::memcpy(e.bytes.data(), data, size);       // Copy before the caller releases its buffer.
    ++count_; ++stats_.pushed; stats_.high_water = std::max(stats_.high_water, count_);
    return Push::ok;
}

bool OutboundLobbyQueue::pop(OutboundLobbyEntry& out) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    if (count_ == 0) return false;
    auto& e = slots_[head_];
    out.destination = e.destination; out.sequence = e.sequence; out.enqueued_ms = e.enqueued_ms; out.size = e.size;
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
    return {delivered.load(std::memory_order_relaxed), truncated.load(std::memory_order_relaxed),
            empty.load(std::memory_order_relaxed), invalid_arguments.load(std::memory_order_relaxed),
            stale.load(std::memory_order_relaxed), ref_zero_discard.load(std::memory_order_relaxed)};
}

InboundLobbyQueue::Push InboundLobbyQueue::push(const PeerTicket& source, std::uint16_t port, bool critical,
                                                const std::uint8_t* data, std::size_t size) noexcept {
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
            to.source = from.source; to.port = from.port; to.critical = from.critical; to.size = from.size;
            std::memcpy(to.bytes.data(), from.bytes.data(), from.size);
        }
        --count_; ++stats_.evicted_normal; result = Push::evicted_oldest_normal;
    }
    auto& e = slots_[(head_ + count_) % cap];
    e.source = source; e.port = port; e.critical = critical; e.size = size;
    if (size) std::memcpy(e.bytes.data(), data, size);
    ++count_; ++stats_.pushed; stats_.high_water = std::max(stats_.high_water, count_);
    return result;
}

bool InboundLobbyQueue::pop(InboundLobbyEntry& out) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    if (count_ == 0) return false;
    auto& e = slots_[head_];
    out.source = e.source; out.port = e.port; out.critical = e.critical; out.size = e.size;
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

int InboundLobbyQueue::udp_open(Adapter& adapter) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    const int result = adapter.udp_open();
    if (result > 0) ++udp_epoch_;
    return result;
}

int InboundLobbyQueue::udp_close(Adapter& adapter) noexcept {
    std::lock_guard<std::mutex> l(mutex_);
    const bool was_open = adapter.udp_open_count() != 0;
    const int result = adapter.udp_close();
    if (was_open && result == 0) {
        ++udp_epoch_;
        stats_.flushed += count_;
        head_ = 0;
        count_ = 0;
    }
    return result;
}

InboundLobbyQueue::Push InboundLobbyQueue::push_if_udp_open(Adapter& adapter, const PeerTicket& source,
                                                            std::uint16_t port, bool critical,
                                                            const std::uint8_t* data, std::size_t size) noexcept {
    if (size > kLobbyEntryBytes || (size != 0 && data == nullptr)) {
        std::lock_guard<std::mutex> l(mutex_);
        ++stats_.too_large;
        return Push::too_large;
    }
    std::lock_guard<std::mutex> l(mutex_);
    if (closed_) { ++stats_.closed; return Push::closed; }
    if (adapter.udp_open_count() == 0) return Push::udp_closed_epoch;
    if (!adapter.ticket_valid(source)) return Push::udp_closed_epoch;

    Push result = Push::ok;
    const auto cap = slots_.size();
    if (count_ == cap) {
        std::size_t victim = cap;
        for (std::size_t i = 0; i < count_; ++i)
            if (!slots_[(head_ + i) % cap].critical) { victim = i; break; }
        if (victim == cap) { ++stats_.dropped_critical; return Push::dropped_full_critical; }
        for (std::size_t i = victim; i + 1 < count_; ++i) {
            auto& to = slots_[(head_ + i) % cap]; const auto& from = slots_[(head_ + i + 1) % cap];
            to.source = from.source; to.port = from.port; to.critical = from.critical; to.size = from.size;
            std::memcpy(to.bytes.data(), from.bytes.data(), from.size);
        }
        --count_; ++stats_.evicted_normal; result = Push::evicted_oldest_normal;
    }
    auto& e = slots_[(head_ + count_) % cap];
    e.source = source; e.port = port; e.critical = critical; e.size = size;
    if (size) std::memcpy(e.bytes.data(), data, size);
    ++count_; ++stats_.pushed; stats_.high_water = std::max(stats_.high_water, count_);
    return result;
}

int InboundLobbyQueue::deliver(Adapter& adapter, void* buffer, int max_length,
                               char* sender16, unsigned short* port, NativeReceiveStats& stats) noexcept {
    if (!buffer || !sender16 || !port || max_length <= 0) {
        stats.invalid_arguments.fetch_add(1, std::memory_order_relaxed); return 0;
    }
    for (;;) {
        std::lock_guard<std::mutex> l(mutex_);
        if (adapter.udp_open_count() == 0) {
            if (count_ == 0) { stats.empty.fetch_add(1, std::memory_order_relaxed); return 0; }
            head_ = (head_ + 1) % slots_.size(); --count_; ++stats_.popped;
            stats.ref_zero_discard.fetch_add(1, std::memory_order_relaxed);
            continue;
        }
        if (count_ == 0) { stats.empty.fetch_add(1, std::memory_order_relaxed); return 0; }
        auto& e = slots_[head_];
        if (!adapter.ticket_valid(e.source)) {
            head_ = (head_ + 1) % slots_.size(); --count_; ++stats_.popped;
            stats.stale.fetch_add(1, std::memory_order_relaxed);
            continue;
        }
        NativePeerAlias alias{};
        if (encode_unicast(e.source.mac, alias) != Status::ok) {
            head_ = (head_ + 1) % slots_.size(); --count_; ++stats_.popped;
            stats.stale.fetch_add(1, std::memory_order_relaxed);
            continue;
        }
        const std::size_t limit = static_cast<std::size_t>(max_length);
        const std::size_t n = std::min(e.size, limit);
        if (e.size > limit) stats.truncated.fetch_add(1, std::memory_order_relaxed);
        std::memcpy(buffer, e.bytes.data(), n);
        std::memcpy(sender16, alias.data(), 16);
        *port = e.port;
        head_ = (head_ + 1) % slots_.size(); --count_; ++stats_.popped;
        stats.delivered.fetch_add(1, std::memory_order_relaxed);
        return static_cast<int>(n);
    }
}

InboundLobbyStats InboundLobbyQueue::stats() const noexcept {
    std::lock_guard<std::mutex> l(mutex_); auto s = stats_; s.depth = count_; return s;
}

int deliver_native_receive(InboundLobbyQueue& queue, Adapter& adapter, void* buffer, int max_length,
                           char* sender16, unsigned short* port, NativeReceiveStats& stats) noexcept {
    return queue.deliver(adapter, buffer, max_length, sender16, port, stats);
}

std::uint16_t native_lobby_key(const std::uint8_t* data, std::size_t size) noexcept {
    if (!data || size < 8) return 0;
    return static_cast<std::uint16_t>((static_cast<unsigned>(data[6]) << 8U) | data[7]);
}

bool native_lobby_critical(const std::uint8_t* data, std::size_t size) noexcept {
    if (!data || size < 4) return false;
    std::size_t off = 4;                                   // Skip the BE32 datagram prefix.
    while (off + 30 <= size) {
        const std::uint16_t key = static_cast<std::uint16_t>((static_cast<unsigned>(data[off + 2]) << 8U) | data[off + 3]);
        if (key == 0x6201 || key == 0x6202 || key == 0x6005 || key == 0x6205) return true;
        const unsigned body = (static_cast<unsigned>(data[off + 4]) << 8U) | data[off + 5];
        if (body > size - off - 30) return false;          // Malformed walk: conservative false.
        off += 30 + body;
    }
    return false;
}
} // namespace mhnet::native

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

InboundLobbyStats InboundLobbyQueue::stats() const noexcept {
    std::lock_guard<std::mutex> l(mutex_); auto s = stats_; s.depth = count_; return s;
}

int deliver_native_receive(InboundLobbyQueue& queue, Adapter& adapter, void* buffer, int max_length,
                           char* sender16, unsigned short* port, NativeReceiveStats& stats) noexcept {
    if (!buffer || !sender16 || !port || max_length <= 0) { ++stats.invalid_arguments; return 0; }
    // The entry is large: keep it off the game thread's stack.
    static thread_local InboundLobbyEntry entry;
    for (;;) {
        if (!queue.pop(entry)) { ++stats.empty; return 0; }        // Queue lock released here.
        if (!adapter.ticket_valid(entry.source)) { ++stats.stale; continue; }
        NativePeerAlias alias{};
        if (encode_unicast(entry.source.mac, alias) != Status::ok) { ++stats.stale; continue; }
        const std::size_t limit = static_cast<std::size_t>(max_length);
        const std::size_t n = std::min(entry.size, limit);
        if (entry.size > limit) ++stats.truncated;
        std::memcpy(buffer, entry.bytes.data(), n);
        std::memcpy(sender16, alias.data(), 16);                    // 12 hex + 4 NUL: zeroed tail included.
        *port = entry.port;
        ++stats.delivered;
        return static_cast<int>(n);
    }
}

std::uint16_t native_lobby_key(const std::uint8_t* data, std::size_t size) noexcept {
    if (!data || size < 8) return 0;
    return static_cast<std::uint16_t>((static_cast<unsigned>(data[6]) << 8U) | data[7]);
}
} // namespace mhnet::native

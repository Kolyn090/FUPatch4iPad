#include "mhnet/gameplay_framer.hpp"
#include <algorithm>
#include <new>
#include <utility>
namespace mhnet {
bool GameplayDiagnosticFramer::matches(GameplayStreamKey key) const noexcept {
    return same_handle(key.connection, key_.connection) && key.source == key_.source;
}
Status GameplayDiagnosticFramer::fail(Status status) noexcept { buffered_ = 0; closed_ = true; pending_.fill(0); return status; }
Status GameplayDiagnosticFramer::feed(GameplayStreamKey key, TransportInput input, std::vector<TransportBytes>& out) noexcept {
    if (!matches(key)) return Status::stale_operation;
    if (closed_) return Status::invalid_state;
    if (key.connection.generation == 0 || key.connection.incarnation == 0 || limits_.feed_bytes == 0 || limits_.feed_bytes > 8192 || limits_.records == 0 || limits_.records > 64) return fail(Status::invalid_argument);
    if (input.size > limits_.feed_bytes) return fail(Status::too_large);
    if (input.size != 0 && !input.data) return Status::invalid_argument;
    try {
        auto pending = pending_; auto size = buffered_; std::size_t cursor = 0;
        std::vector<TransportBytes> records;
        while (cursor < input.size) {
            if (size == 0) pending[size++] = input.data[cursor++];
            const auto total = static_cast<std::size_t>(pending[0]);
            if (total < 6) return fail(Status::malformed_record);
            const auto take = std::min(total - size, input.size - cursor);
            if (take) std::copy_n(input.data + cursor, take, pending.begin() + static_cast<std::ptrdiff_t>(size));
            size += take; cursor += take;
            // The flag denotes four bytes, independent of current participant count.
            if (size >= 2 && (pending[1] & 0x10U) != 0 && total < 10) return fail(Status::malformed_record);
            if (size < total) break;
            if (records.size() >= limits_.records) return fail(Status::capacity_reached);
            records.emplace_back(pending.begin(), pending.begin() + static_cast<std::ptrdiff_t>(total)); size = 0;
        }
        pending_ = pending; buffered_ = size; out = std::move(records); return Status::ok;
    } catch (const std::bad_alloc&) { return fail(Status::resource_exhausted); }
}
Status GameplayDiagnosticFramer::finish(GameplayStreamKey key) noexcept {
    if (!matches(key)) return Status::stale_operation;
    if (closed_) return Status::invalid_state;
    return fail(buffered_ == 0 ? Status::ok : Status::truncated);
}
void GameplayDiagnosticFramer::reset(GameplayStreamKey key) noexcept { key_ = key; pending_.fill(0); buffered_ = 0; closed_ = false; }
} // namespace mhnet

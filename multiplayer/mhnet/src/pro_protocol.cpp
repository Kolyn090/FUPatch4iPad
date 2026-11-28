#include "mhnet/pro_protocol.hpp"

#include "mhnet/identity.hpp"
#include "mhnet/room.hpp"

#include <algorithm>
#include <new>
#include <type_traits>
#include <utility>

namespace mhnet {
namespace {
Status text_status(std::string_view text, std::size_t maximum, bool empty) noexcept {
    if ((!empty && text.empty()) || text.size() > maximum) return Status::invalid_length;
    if (!text.empty() && text.data() == nullptr) return Status::invalid_argument;
    for (const char ch : text) {
        const auto byte = static_cast<unsigned char>(ch);
        if (byte < 0x20 || byte > 0x7e) return Status::invalid_argument;
    }
    return Status::ok;
}
void write_text(ProBytes& bytes, std::size_t offset, std::string_view text) noexcept {
    for (std::size_t i = 0; i < text.size(); ++i) bytes[offset + i] = static_cast<std::uint8_t>(text[i]);
}
std::string read_text(const std::uint8_t* bytes, std::size_t width) {
    std::string result;
    for (std::size_t i = 0; i < width && bytes[i] != 0; ++i) result.push_back(static_cast<char>(bytes[i]));
    return result;
}
} // namespace

Status encode_pro_command(ProCommand command, ProBytes& out) noexcept {
    if (command != ProCommand::ping && command != ProCommand::disconnect && command != ProCommand::scan) {
        return Status::unsupported_opcode;
    }
    try { ProBytes result{static_cast<std::uint8_t>(command)}; out = std::move(result); return Status::ok; }
    catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status encode_pro_login(const MacAddress& mac, std::string_view nickname,
                         const ProductIdentifier& product, ProBytes& out) noexcept {
    NativePeerAlias ignored_alias{};
    auto status = encode_unicast(mac, ignored_alias);
    if (status != Status::ok) return status;
    ProductIdentifier validated{};
    status = validate_product(product.data(), product.size(), validated);
    if (status != Status::ok) return status;
    status = text_status(nickname, kMaxNicknameBytes, false);
    if (status != Status::ok) return Status::invalid_nickname;
    try {
        ProBytes result(144, 0); result[0] = 1;
        std::copy(mac.begin(), mac.end(), result.begin() + 1);
        write_text(result, 7, nickname);
        std::copy(product.begin(), product.end(), result.begin() + 135);
        out = std::move(result); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status encode_pro_connect(const RoomSelection& room, ProBytes& out) noexcept {
    GroupName group{}; const auto status = format_room(room, group);
    if (status != Status::ok) return status;
    try {
        ProBytes result(9, 0); result[0] = 2;
        std::copy(group.begin(), group.end(), result.begin() + 1);
        out = std::move(result); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status encode_pro_chat(std::string_view message, ProBytes& out) noexcept {
    // Explicit initial text policy: do not silently lose the server-truncated 64th byte.
    const auto status = text_status(message, 63, true);
    if (status != Status::ok) return status;
    try {
        ProBytes result(65, 0); result[0] = 7; write_text(result, 1, message);
        out = std::move(result); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
std::size_t pro_server_record_size(std::uint8_t opcode) noexcept {
    switch (opcode) {
    case 2: return 139; case 3: return 5; case 4: return 15;
    case 5: return 1; case 6: return 7; case 7: return 193;
    default: return 0;
    }
}
ProParseResult decode_pro_server_record(ProInput input, ProServerRecord& out) noexcept {
    if (input.size > kMaxProRecordBytes) return {Status::too_large, 0, 0};
    if (input.size != 0 && input.data == nullptr) return {Status::invalid_argument, 0, 0};
    if (input.size == 0) return {Status::truncated, 0, 0};
    const auto size = pro_server_record_size(input.data[0]);
    if (size == 0) return {Status::unsupported_opcode, 0, 0};
    if (input.size < size) return {Status::truncated, input.size, 0};
    if (input.size != size) return {Status::malformed_record, size, 0};
    static_assert(std::is_nothrow_move_assignable_v<ProServerRecord>);
    try {
        ProServerRecord result{};
        switch (input.data[0]) {
        case 2: {
            ProPeerConnect peer{}; peer.peer.nickname = read_text(input.data + 1, 128);
            std::copy_n(input.data + 129, 6, peer.peer.mac.begin());
            std::copy_n(input.data + 135, 4, peer.peer.ipv4.begin());
            result = std::move(peer); break;
        }
        case 3: {
            ProPeerDisconnect peer{}; std::copy_n(input.data + 1, 4, peer.ipv4.begin()); result = peer; break;
        }
        case 4: {
            ProScanResult scan{}; std::copy_n(input.data + 1, 8, scan.group.begin());
            std::copy_n(input.data + 9, 6, scan.bssid.begin()); result = scan; break;
        }
        case 5: result = ProScanComplete{}; break;
        case 6: {
            ProConnectBssid bssid{}; std::copy_n(input.data + 1, 6, bssid.bssid.begin()); result = bssid; break;
        }
        case 7: result = ProChat{read_text(input.data + 1, 64), read_text(input.data + 65, 128)}; break;
        default: return {Status::unsupported_opcode, 0, 0};
        }
        out = std::move(result); return {Status::ok, size, 1};
    } catch (const std::bad_alloc&) { return {Status::resource_exhausted, 0, 0}; }
}

ProParseResult ProServerParser::fail(Status status, std::size_t offset) noexcept {
    failed_ = true; buffered_ = 0; pending_.fill(0); return {status, offset, 0};
}
ProParseResult ProServerParser::feed(ProInput input, std::vector<ProServerRecord>& out) noexcept {
    if (failed_ || finished_) return {Status::invalid_state, 0, 0};
    if (limits_.feed_bytes == 0 || limits_.feed_bytes > kMaxProFeedBytes || limits_.events == 0 ||
        limits_.events > kMaxProRecordsPerFeed) return fail(Status::invalid_argument, 0);
    if (input.size > limits_.feed_bytes) return fail(Status::too_large, 0);
    if (input.size != 0 && input.data == nullptr) return fail(Status::invalid_argument, 0);
    try {
        auto pending = pending_; auto buffered = buffered_;
        std::vector<ProServerRecord> staged;
        std::size_t cursor = 0;
        while (cursor < input.size) {
            if (buffered == 0) pending[buffered++] = input.data[cursor++];
            const auto required = pro_server_record_size(pending[0]);
            if (required == 0) return fail(Status::unsupported_opcode, cursor - 1);
            const auto count = std::min(required - buffered, input.size - cursor);
            if (count != 0) std::copy_n(input.data + cursor, count, pending.begin() + static_cast<std::ptrdiff_t>(buffered));
            buffered += count; cursor += count;
            if (buffered < required) break;
            if (staged.size() >= limits_.events) return fail(Status::capacity_reached, cursor);
            ProServerRecord record{};
            const auto result = decode_pro_server_record({pending.data(), required}, record);
            if (result.status != Status::ok) return fail(result.status, cursor);
            staged.push_back(std::move(record)); buffered = 0;
        }
        pending_ = pending; buffered_ = buffered;
        const auto count = staged.size(); out = std::move(staged); return {Status::ok, input.size, count};
    } catch (const std::bad_alloc&) { return fail(Status::resource_exhausted, 0); }
}
Status ProServerParser::finish() noexcept {
    if (failed_ || finished_) return Status::invalid_state;
    if (buffered_ != 0) { fail(Status::truncated, 0); return Status::truncated; }
    finished_ = true; return Status::ok;
}
void ProServerParser::reset() noexcept { pending_.fill(0); buffered_ = 0; failed_ = false; finished_ = false; }
} // namespace mhnet

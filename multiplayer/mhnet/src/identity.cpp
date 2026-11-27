#include "mhnet/identity.hpp"

#include <algorithm>

namespace mhnet {
namespace {
int hex_value(std::uint8_t byte) noexcept {
    if (byte >= '0' && byte <= '9') return byte - '0';
    if (byte >= 'a' && byte <= 'f') return byte - 'a' + 10;
    return -1;
}

Status input_status(const std::uint8_t* bytes, std::size_t size, std::size_t expected) noexcept {
    if (size != expected) return Status::invalid_length;
    return bytes == nullptr ? Status::invalid_argument : Status::ok;
}
} // namespace

bool is_valid_unicast(const MacAddress& mac) noexcept {
    return (mac[0] & 1U) == 0U &&
           std::any_of(mac.begin(), mac.end(), [](std::uint8_t byte) { return byte != 0; });
}

bool same_last_five(const MacAddress& lhs, const MacAddress& rhs) noexcept {
    return std::equal(lhs.begin() + 1, lhs.end(), rhs.begin() + 1);
}

Status encode_unicast(const std::uint8_t* bytes, std::size_t size, NativePeerAlias& out) noexcept {
    const auto status = input_status(bytes, size, MacAddress{}.size());
    if (status != Status::ok) return status;
    MacAddress mac{};
    std::copy_n(bytes, mac.size(), mac.begin());
    if (!is_valid_unicast(mac)) return Status::invalid_mac;
    constexpr char hex[] = "0123456789abcdef";
    NativePeerAlias result{};
    for (std::size_t i = 0; i < mac.size(); ++i) {
        result[2 * i] = static_cast<std::uint8_t>(hex[mac[i] >> 4U]);
        result[2 * i + 1] = static_cast<std::uint8_t>(hex[mac[i] & 15U]);
    }
    out = result;
    return Status::ok;
}

Status decode_unicast(const std::uint8_t* bytes, std::size_t size, MacAddress& out) noexcept {
    const auto status = input_status(bytes, size, NativePeerAlias{}.size());
    if (status != Status::ok) return status;
    for (std::size_t i = 12; i < size; ++i) {
        if (bytes[i] != 0) return Status::invalid_alias;
    }
    MacAddress result{};
    for (std::size_t i = 0; i < result.size(); ++i) {
        const int high = hex_value(bytes[2 * i]);
        const int low = hex_value(bytes[2 * i + 1]);
        if (high < 0 || low < 0) return Status::invalid_alias;
        result[i] = static_cast<std::uint8_t>(high * 16 + low);
    }
    if (!is_valid_unicast(result)) return Status::invalid_mac;
    out = result;
    return Status::ok;
}

Status encode_broadcast(const std::uint8_t* bytes, std::size_t size, NativePeerAlias& out) noexcept {
    const auto status = input_status(bytes, size, kBroadcastMac.size());
    if (status != Status::ok) return status;
    if (!std::equal(kBroadcastMac.begin(), kBroadcastMac.end(), bytes)) return Status::invalid_mac;
    out = kBroadcastAlias;
    return Status::ok;
}

Status decode_broadcast(const std::uint8_t* bytes, std::size_t size, MacAddress& out) noexcept {
    const auto status = input_status(bytes, size, kBroadcastAlias.size());
    if (status != Status::ok) return status;
    if (!std::equal(kBroadcastAlias.begin(), kBroadcastAlias.end(), bytes)) return Status::invalid_alias;
    out = kBroadcastMac;
    return Status::ok;
}
} // namespace mhnet

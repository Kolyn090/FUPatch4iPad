#pragma once

#include "mhnet/types.hpp"

namespace mhnet {

inline constexpr MacAddress kBroadcastMac{255, 255, 255, 255, 255, 255};
inline constexpr NativePeerAlias kBroadcastAlias{
    'X', 'X', 'X', 'X', 'X', 'X', 'X', 'X', 'X', 'X', 'X', 'X', 0, 0, 0, 0};

bool is_valid_unicast(const MacAddress& mac) noexcept;
bool same_last_five(const MacAddress& lhs, const MacAddress& rhs) noexcept;

// Failed conversion leaves the output unchanged. Raw input lengths are exact.
Status encode_unicast(const std::uint8_t* bytes, std::size_t size, NativePeerAlias& out) noexcept;
Status decode_unicast(const std::uint8_t* bytes, std::size_t size, MacAddress& out) noexcept;
Status encode_broadcast(const std::uint8_t* bytes, std::size_t size, NativePeerAlias& out) noexcept;
Status decode_broadcast(const std::uint8_t* bytes, std::size_t size, MacAddress& out) noexcept;

inline Status encode_unicast(const MacAddress& mac, NativePeerAlias& out) noexcept {
    return encode_unicast(mac.data(), mac.size(), out);
}
inline Status decode_unicast(const NativePeerAlias& alias, MacAddress& out) noexcept {
    return decode_unicast(alias.data(), alias.size(), out);
}
inline Status encode_broadcast(const MacAddress& mac, NativePeerAlias& out) noexcept {
    return encode_broadcast(mac.data(), mac.size(), out);
}
inline Status decode_broadcast(const NativePeerAlias& alias, MacAddress& out) noexcept {
    return decode_broadcast(alias.data(), alias.size(), out);
}

} // namespace mhnet

#include "mhnet/lan_policy.hpp"

namespace mhnet {
Status parse_ipv4(std::string_view text, Ipv4Address& out) noexcept {
    Ipv4Address result{};
    std::size_t at = 0;
    for (std::size_t octet = 0; octet < 4; ++octet) {
        if (octet != 0) {
            if (at >= text.size() || text[at] != '.') return Status::invalid_endpoint;
            ++at;
        }
        const std::size_t begin = at;
        unsigned value = 0;
        while (at < text.size() && text[at] >= '0' && text[at] <= '9') {
            value = value * 10U + static_cast<unsigned>(text[at] - '0');
            ++at;
            if (at - begin > 3) return Status::invalid_endpoint;
        }
        const std::size_t digits = at - begin;
        if (digits == 0 || value > 255U || (digits > 1 && text[begin] == '0')) return Status::invalid_endpoint;
        result[octet] = static_cast<std::uint8_t>(value);
    }
    if (at != text.size()) return Status::invalid_endpoint;
    out = result;
    return Status::ok;
}

Ipv4Class classify_ipv4(const Ipv4Address& ip) noexcept {
    const auto a = ip[0], b = ip[1];
    if (ip == Ipv4Address{255, 255, 255, 255}) return Ipv4Class::broadcast;
    if (a == 0) return Ipv4Class::unspecified;
    if (a == 127) return Ipv4Class::loopback;
    if (a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168)) return Ipv4Class::private_net;
    if (a == 169 && b == 254) return Ipv4Class::link_local;
    if (a >= 224 && a <= 239) return Ipv4Class::multicast;
    if (a >= 240) return Ipv4Class::reserved;
    return Ipv4Class::public_net;
}

bool lan_unicast_address(const Ipv4Address& ip) noexcept {
    const auto c = classify_ipv4(ip);
    if (c != Ipv4Class::private_net && c != Ipv4Class::link_local) return false;
    if (ip[3] == 0 || ip[3] == 255) return false;
    if (c == Ipv4Class::link_local && (ip[2] == 0 || ip[2] == 255)) return false;
    return true;
}

namespace {
Status validate(const LanPolicy& p, bool local_required) noexcept {
    const bool automatic = !local_required && p.local == Ipv4Address{};
    if ((!automatic && !lan_unicast_address(p.local)) || !lan_unicast_address(p.server.ipv4) || p.server.port == 0) return Status::invalid_endpoint;
    if (!automatic && p.server.ipv4 == p.local) return Status::endpoint_conflict;
    if (p.peer_count > kMaxLanPeers) return Status::invalid_argument;
    for (std::size_t i = 0; i < p.peer_count; ++i) {
        if (!lan_unicast_address(p.peers[i])) return Status::invalid_endpoint;
        if (!automatic && p.peers[i] == p.local) return Status::endpoint_conflict;
        for (std::size_t j = 0; j < i; ++j) if (p.peers[j] == p.peers[i]) return Status::endpoint_conflict;
    }
    return Status::ok;
}
} // namespace
Status validate_lan_policy(const LanPolicy& p) noexcept { return validate(p, true); }
Status validate_lan_template(const LanPolicy& p) noexcept { return validate(p, false); }

bool lan_peer_allowed(const LanPolicy& p, const Ipv4Address& ip) noexcept {
    if (!lan_unicast_address(ip) || p.peer_count > kMaxLanPeers || ip == p.local) return false;
    if (p.peer_count == 0) return true;                          // Discovery: PRO membership decides.
    for (std::size_t i = 0; i < p.peer_count; ++i) if (p.peers[i] == ip) return true;
    return false;
}
} // namespace mhnet

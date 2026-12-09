#include "mhnet/internet_policy.hpp"

namespace mhnet {
namespace {
bool routable(const Ipv4Address& ip) noexcept {
    const auto c = classify_ipv4(ip);
    return c == Ipv4Class::private_net || c == Ipv4Class::public_net;
}
} // namespace
bool internet_server_address(const Ipv4Address& ip) noexcept { return routable(ip); }
bool internet_local_address(const Ipv4Address& ip) noexcept { return routable(ip); }

Status validate_internet_policy(const InternetPolicy& p) noexcept {
    if (!internet_local_address(p.local) || !internet_server_address(p.server.ipv4) || p.server.port == 0) return Status::invalid_endpoint;
    if (p.server.ipv4 == p.local) return Status::endpoint_conflict;
    return Status::ok;
}
} // namespace mhnet

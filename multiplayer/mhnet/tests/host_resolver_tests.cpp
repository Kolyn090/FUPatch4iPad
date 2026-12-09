// I5: the POSIX host resolver. Offline only: "localhost" and numeric names, which getaddrinfo
// answers without the network. Lookups run on workers; polling never blocks.
#include "mhnet/host_resolver.hpp"
#include "test_support.hpp"

#include <chrono>
#include <string>
#include <thread>

using namespace mhnet;
namespace {
ResolveResult wait(HostResolver& r, std::uint64_t ticket) {
    for (int n = 0; n < 5000; ++n) {
        const auto out = r.poll(ticket);
        if (out.state != ResolveState::pending) return out;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(false); return {};
}
void posix() {
    HostResolver& r = posix_host_resolver();
    CHECK(r.start("") == 0);
    CHECK(r.start(std::string(kMaxResolverHost + 1, 'a')) == 0);
    const auto a = r.start("localhost"); CHECK(a != 0);
    const auto got = wait(r, a);
    CHECK(got.state == ResolveState::resolved && got.status == Status::ok && got.ipv4_count >= 1);
    CHECK((got.address == Ipv4Address{127, 0, 0, 1}));
    const auto again = r.poll(a);                                           // Consumed once.
    CHECK(again.state == ResolveState::failed && again.status == Status::invalid_argument);
    const auto b = r.start("192.0.2.5"); CHECK(b != 0 && b != a);
    const auto lit = wait(r, b);
    CHECK(lit.state == ResolveState::resolved && (lit.address == Ipv4Address{192, 0, 2, 5}) && lit.ipv4_count == 1);
    const auto c = r.start("localhost"); CHECK(c != 0);
    r.cancel(c);                                                            // Abandoned: never reported.
    CHECK(r.poll(c).status == Status::invalid_argument);
    r.cancel(0); r.cancel(999999);                                          // Unknown tickets ignored.
    CHECK(r.poll(0).status == Status::invalid_argument);
    // Workers end on their own; the capacity is free again afterwards.
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    std::uint64_t t[kMaxResolverLookups]{};
    for (auto& x : t) { x = r.start("localhost"); CHECK(x != 0); }
    for (auto x : t) CHECK(wait(r, x).state == ResolveState::resolved);
}
void suite() { posix(); }
} // namespace
int main() { return test::run("host_resolver", suite); }

#include "mhnet/registry.hpp"
#include "mhnet/identity.hpp"
#include "test_support.hpp"

#include <memory>
#include <type_traits>

using namespace mhnet;

namespace {
PeerConfig peer(std::uint8_t id) {
    return {{2, 0x4d, 0x48, 0, 0, id}, {10, 0, 0, id}, "peer" + std::to_string(id)};
}
PeerSnapshot snapshot(const PeerRegistry& registry) {
    PeerSnapshot result{};
    CHECK(registry.snapshot(result) == Status::ok);
    return result;
}
std::unique_ptr<PeerRegistry> registry() {
    std::unique_ptr<PeerRegistry> result;
    CHECK(PeerRegistry::create(peer(1), result) == Status::ok);
    return result;
}
template <typename Operation>
void unchanged(PeerRegistry& registry, Status expected, Operation operation) {
    const auto before = snapshot(registry);
    CHECK(operation() == expected);
    CHECK(test::same_snapshot(before, snapshot(registry)));
}

void suite() {
    static_assert(!std::is_copy_constructible_v<PeerRegistry>);
    static_assert(!std::is_copy_assignable_v<PeerRegistry>);
    auto r = registry();
    CHECK(r->generation() == 0 && !r->membership_active());
    std::array<MacAddress,kMaxPeers> macs{}; std::array<Ipv4Address,kMaxPeers> ips{}; std::size_t count=77;
    CHECK(!r->copy_active_identities(0,macs,ips,count) && count==77);
    { auto copy=registry(); MembershipGeneration g; CHECK(copy->begin_membership(g)==Status::ok);
      CHECK(copy->connect(g,peer(2))==Status::ok); const auto before=snapshot(*copy);
      CHECK(copy->copy_active_identities(g,macs,ips,count) && count==2 && macs[0]==peer(1).mac && ips[1]==peer(2).ipv4);
      CHECK(test::same_snapshot(before,snapshot(*copy))); CHECK(!copy->copy_active_identities(g+1,macs,ips,count)); }
    const auto initial = snapshot(*r);
    CHECK(initial.peers.size() == 1 && initial.retiring.empty());
    CHECK(initial.peers[0].local && initial.peers[0].membership == PeerMembership::reserved);
    CHECK(initial.peers[0].peer.mac == peer(1).mac);
    unchanged(*r, Status::invalid_state, [&] { return r->connect(0, peer(2)); });
    unchanged(*r, Status::invalid_state, [&] { return r->leave(0); });
    // Invalid factory inputs cannot replace an existing valid instance.
    const auto* identity = r.get();
    auto config = peer(1);
    config.mac = {};
    CHECK(PeerRegistry::create(config, r) == Status::invalid_mac && r.get() == identity);
    CHECK(test::same_snapshot(initial, snapshot(*r)));
    config = peer(1);
    config.nickname.assign(kMaxNicknameBytes + 1, 'n');
    CHECK(PeerRegistry::create(config, r) == Status::invalid_nickname && r.get() == identity);
    config = peer(1);
    config.ipv4[0] = 0;
    CHECK(PeerRegistry::create(config, r) == Status::invalid_endpoint && r.get() == identity);

    MembershipGeneration generation = 999;
    CHECK(r->begin_membership(generation) == Status::ok && generation == 1);
    CHECK(r->membership_active());
    MembershipGeneration untouched = 999;
    unchanged(*r, Status::invalid_state, [&] { return r->begin_membership(untouched); });
    CHECK(untouched == 999);
    CHECK(r->connect(generation, peer(2)) == Status::ok);
    unchanged(*r, Status::ok, [&] { return r->connect(generation, peer(2)); });

    config = peer(2);
    config.nickname = "changed";
    unchanged(*r, Status::identity_conflict, [&] { return r->connect(generation, config); });
    config = peer(2);
    config.ipv4[3] = 8;
    unchanged(*r, Status::identity_conflict, [&] { return r->connect(generation, config); });
    config = peer(3);
    config.mac = peer(2).mac;
    config.mac[0] = 4;
    unchanged(*r, Status::mac_collision, [&] { return r->connect(generation, config); });
    config = peer(3);
    config.mac = peer(1).mac;
    config.mac[0] = 4;
    unchanged(*r, Status::mac_collision, [&] { return r->connect(generation, config); });
    config = peer(3);
    config.ipv4 = peer(2).ipv4;
    unchanged(*r, Status::endpoint_conflict, [&] { return r->connect(generation, config); });
    config.ipv4 = peer(1).ipv4;
    unchanged(*r, Status::endpoint_conflict, [&] { return r->connect(generation, config); });
    config = peer(1);
    config.nickname = "replace-local";
    unchanged(*r, Status::local_identity, [&] { return r->connect(generation, config); });
    unchanged(*r, Status::local_identity, [&] { return r->connect(generation, peer(1)); });
    unchanged(*r, Status::local_identity, [&] { return r->remove(generation, peer(1).mac); });
    unchanged(*r, Status::local_identity, [&] { return r->release_retiring(generation, peer(1).mac); });

    for (const auto& bad_mac : {MacAddress{}, kBroadcastMac, MacAddress{3,0,0,0,0,7}}) {
        config = peer(3);
        config.mac = bad_mac;
        unchanged(*r, Status::invalid_mac, [&] { return r->connect(generation, config); });
        unchanged(*r, Status::invalid_mac, [&] { return r->remove(generation, bad_mac); });
    }
    for (const auto& nickname : {std::string{}, std::string(128, 'x'), std::string("a\0b", 3),
                                 std::string("bad\n"), std::string(1, static_cast<char>(0xff))}) {
        config = peer(3);
        config.nickname = nickname;
        unchanged(*r, Status::invalid_nickname, [&] { return r->connect(generation, config); });
    }
    for (const std::uint8_t first : {std::uint8_t{0}, std::uint8_t{224}, std::uint8_t{255}}) {
        config = peer(3);
        config.ipv4[0] = first;
        unchanged(*r, Status::invalid_endpoint, [&] { return r->connect(generation, config); });
    }
    config = peer(3);
    config.nickname.assign(127, '~');
    CHECK(r->connect(generation, config) == Status::ok);
    CHECK(r->connect(generation, peer(4)) == Status::ok);
    CHECK(snapshot(*r).peers.size() == kMaxPeers);
    unchanged(*r, Status::capacity_reached, [&] { return r->connect(generation, peer(5)); });
    unchanged(*r, Status::ok, [&] { return r->connect(generation, peer(2)); });

    NativePeerAlias expected_alias{};
    CHECK(encode_unicast(peer(2).mac, expected_alias) == Status::ok);
    NativePeerAlias alias{};
    CHECK(r->alias_for_unicast(generation, peer(2).mac, alias) == Status::ok && alias == expected_alias);
    MacAddress mac{};
    CHECK(r->mac_for_unicast(generation, alias, mac) == Status::ok && mac == peer(2).mac);
    PeerEntry entry{};
    CHECK(r->lookup_active(generation, peer(1).mac, entry) == Status::ok && entry.local);
    const auto entry_sentinel = entry;
    CHECK(r->lookup_active(generation, peer(9).mac, entry) == Status::not_found);
    CHECK(test::same_entry(entry, entry_sentinel));
    CHECK(encode_unicast(peer(9).mac, alias) == Status::ok);
    mac = peer(1).mac;
    CHECK(r->mac_for_unicast(generation, alias, mac) == Status::not_found && mac == peer(1).mac);
    alias = expected_alias;
    CHECK(r->alias_for_unicast(generation, peer(9).mac, alias) == Status::not_found);
    CHECK(alias == expected_alias);
    CHECK(r->mac_for_unicast(generation, kBroadcastAlias, mac) == Status::invalid_alias);
    CHECK(mac == peer(1).mac);
    CHECK(r->alias_for_unicast(generation, kBroadcastMac, alias) == Status::invalid_mac);
    CHECK(alias == expected_alias);

    CHECK(r->remove(generation, peer(2).mac) == Status::ok);
    CHECK(snapshot(*r).peers.size() == 3 && snapshot(*r).retiring.size() == 1);
    CHECK(r->lookup_active(generation, peer(2).mac, entry) == Status::not_found);
    CHECK(test::same_entry(entry, entry_sentinel));
    CHECK(r->alias_for_unicast(generation, peer(2).mac, alias) == Status::not_found);
    CHECK(alias == expected_alias);
    CHECK(r->mac_for_unicast(generation, expected_alias, mac) == Status::not_found);
    CHECK(mac == peer(1).mac);
    CHECK(r->lookup_reference(generation, peer(2).mac, entry) == Status::ok);
    CHECK(entry.membership == PeerMembership::retiring && entry.alias == expected_alias);
    unchanged(*r, Status::retiring_identity, [&] { return r->connect(generation, peer(2)); });
    unchanged(*r, Status::not_found, [&] { return r->remove(generation, peer(2).mac); });
    config = peer(5);
    config.mac = peer(2).mac;
    config.mac[0] = 4;
    unchanged(*r, Status::mac_collision, [&] { return r->connect(generation, config); });
    config = peer(5);
    config.ipv4 = peer(2).ipv4;
    unchanged(*r, Status::endpoint_conflict, [&] { return r->connect(generation, config); });

    auto changed = snapshot(*r);
    const auto intact = snapshot(*r);
    changed.peers[0].peer.nickname = "mutated-copy";
    changed.peers[0].peer.mac.fill(255);
    changed.peers[0].alias.fill(0);
    changed.retiring[0].peer.ipv4.fill(0);
    changed.retiring.clear();
    CHECK(test::same_snapshot(intact, snapshot(*r)));
    // Return entries are also owned copies.
    entry.peer.nickname = "mutated-output";
    CHECK(test::same_snapshot(intact, snapshot(*r)));
    CHECK(r->release_retiring(generation, peer(2).mac) == Status::ok);
    unchanged(*r, Status::not_found, [&] { return r->lookup_reference(generation, peer(2).mac, entry); });
    config = peer(2);
    config.ipv4[3] = 22;
    CHECK(r->connect(generation, config) == Status::ok);
    CHECK(r->lookup_active(generation, config.mac, entry) == Status::ok && entry.alias == expected_alias);

    const auto saved_local = snapshot(*r).peers[0];
    CHECK(r->leave(generation) == Status::ok);
    CHECK(r->generation() == generation + 1 && !r->membership_active());
    CHECK(snapshot(*r).peers.size() == 1 && snapshot(*r).retiring.empty());
    CHECK(snapshot(*r).peers[0].peer.mac == saved_local.peer.mac);
    CHECK(snapshot(*r).peers[0].alias == saved_local.alias);
    unchanged(*r, Status::stale_generation, [&] { return r->connect(generation, peer(2)); });
    unchanged(*r, Status::stale_generation, [&] { return r->remove(generation, peer(2).mac); });
    unchanged(*r, Status::stale_generation, [&] { return r->release_retiring(generation, peer(2).mac); });
    unchanged(*r, Status::stale_generation, [&] { return r->leave(generation); });
    unchanged(*r, Status::stale_generation, [&] { return r->reset(generation); });
    CHECK(r->lookup_active(generation, peer(1).mac, entry) == Status::stale_generation);
    CHECK(r->lookup_reference(generation, peer(2).mac, entry) == Status::stale_generation);
    alias = expected_alias;
    CHECK(r->alias_for_unicast(generation, peer(2).mac, alias) == Status::stale_generation);
    CHECK(alias == expected_alias);
    mac = peer(1).mac;
    CHECK(r->mac_for_unicast(generation, expected_alias, mac) == Status::stale_generation);
    CHECK(mac == peer(1).mac);
    unchanged(*r, Status::invalid_state, [&] { return r->connect(r->generation(), peer(2)); });
    const auto previous = generation;
    CHECK(r->begin_membership(generation) == Status::ok && generation > previous + 1);
    CHECK(r->connect(generation, peer(2)) == Status::ok);
    CHECK(r->alias_for_unicast(generation, peer(2).mac, alias) == Status::ok && alias == expected_alias);
    CHECK(r->remove(generation, peer(2).mac) == Status::ok);
    CHECK(r->reset(generation) == Status::ok);
    CHECK(!r->membership_active() && snapshot(*r).retiring.empty());
    CHECK(r->reset(r->generation()) == Status::ok); // Inactive reset also invalidates generations.
    CHECK(snapshot(*r).peers[0].peer.nickname == peer(1).nickname);

    // Retiring references are bounded and cannot silently evict an outstanding reference.
    auto bounded = registry();
    CHECK(bounded->begin_membership(generation) == Status::ok);
    for (const std::uint8_t id : {std::uint8_t{2}, std::uint8_t{3}, std::uint8_t{4}}) {
        CHECK(bounded->connect(generation, peer(id)) == Status::ok);
        CHECK(bounded->remove(generation, peer(id).mac) == Status::ok);
    }
    CHECK(snapshot(*bounded).retiring.size() == kMaxRetiringPeers);
    CHECK(bounded->connect(generation, peer(5)) == Status::ok);
    unchanged(*bounded, Status::capacity_reached, [&] { return bounded->remove(generation, peer(5).mac); });
    CHECK(bounded->lookup_active(generation, peer(5).mac, entry) == Status::ok);
    CHECK(bounded->release_retiring(generation, peer(2).mac) == Status::ok);
    CHECK(bounded->remove(generation, peer(5).mac) == Status::ok);
    CHECK(snapshot(*bounded).retiring.size() == kMaxRetiringPeers);
}
} // namespace

int main() { return test::run("registry", suite); }

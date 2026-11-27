#include "mhnet/identity.hpp"
#include "test_support.hpp"

using namespace mhnet;

namespace {
void round_trip(const MacAddress& mac) {
    NativePeerAlias alias{};
    CHECK(encode_unicast(mac, alias) == Status::ok);
    for (std::size_t i = 12; i < alias.size(); ++i) CHECK(alias[i] == 0);
    MacAddress decoded{};
    CHECK(decode_unicast(alias, decoded) == Status::ok);
    CHECK(decoded == mac);
}

void suite() {
    static_assert(sizeof(MacAddress) == 6 && sizeof(NativePeerAlias) == 16);
    const MacAddress golden_mac{2, 0x4d, 0x48, 0, 0, 1};
    const NativePeerAlias golden_alias{
        0x30, 0x32, 0x34, 0x64, 0x34, 0x38, 0x30, 0x30, 0x30, 0x30, 0x30, 0x31, 0, 0, 0, 0};
    NativePeerAlias alias{};
    CHECK(encode_unicast(golden_mac, alias) == Status::ok);
    CHECK(alias == golden_alias);
    MacAddress mac{};
    CHECK(decode_unicast(golden_alias, mac) == Status::ok);
    CHECK(mac == golden_mac);

    for (std::size_t position = 1; position < golden_mac.size(); ++position) {
        for (unsigned value = 0; value <= 255; ++value) {
            auto input = golden_mac;
            input[position] = static_cast<std::uint8_t>(value);
            round_trip(input);
        }
    }
    for (unsigned first = 0; first <= 255; ++first) {
        auto input = golden_mac;
        input[0] = static_cast<std::uint8_t>(first);
        if ((first & 1U) == 0) {
            round_trip(input);
        } else {
            alias = golden_alias;
            CHECK(encode_unicast(input, alias) == Status::invalid_mac);
            CHECK(alias == golden_alias);
        }
    }
    for (const auto& input : {MacAddress{}, kBroadcastMac}) {
        alias = golden_alias;
        CHECK(encode_unicast(input, alias) == Status::invalid_mac);
        CHECK(alias == golden_alias);
    }
    for (const auto& input : {NativePeerAlias{'0','0','0','0','0','0','0','0','0','0','0','0',0,0,0,0},
                              NativePeerAlias{'f','f','f','f','f','f','f','f','f','f','f','f',0,0,0,0},
                              NativePeerAlias{'0','1','4','d','4','8','0','0','0','0','0','1',0,0,0,0}}) {
        mac = golden_mac;
        CHECK(decode_unicast(input, mac) == Status::invalid_mac);
        CHECK(mac == golden_mac);
    }
    for (unsigned byte = 0; byte <= 255; ++byte) {
        if ((byte >= '0' && byte <= '9') || (byte >= 'a' && byte <= 'f')) continue;
        auto input = golden_alias;
        input[5] = static_cast<std::uint8_t>(byte);
        mac = golden_mac;
        CHECK(decode_unicast(input, mac) == Status::invalid_alias);
        CHECK(mac == golden_mac);
    }
    for (std::size_t position = 12; position < golden_alias.size(); ++position) {
        for (unsigned byte = 1; byte <= 255; ++byte) {
            auto input = golden_alias;
            input[position] = static_cast<std::uint8_t>(byte);
            mac = golden_mac;
            CHECK(decode_unicast(input, mac) == Status::invalid_alias);
            CHECK(mac == golden_mac);
        }
    }
    const NativePeerAlias gamekit{'G','K',':','1','2','3','4','5','6','7','8','9',0,0,0,0};
    mac = golden_mac;
    CHECK(decode_unicast(gamekit, mac) == Status::invalid_alias);
    CHECK(mac == golden_mac);
    for (const std::size_t size : {std::size_t{0}, std::size_t{5}, std::size_t{7}}) {
        alias = golden_alias;
        CHECK(encode_unicast(golden_mac.data(), size, alias) == Status::invalid_length);
        CHECK(encode_broadcast(kBroadcastMac.data(), size, alias) == Status::invalid_length);
        CHECK(alias == golden_alias);
    }
    for (const std::size_t size : {std::size_t{0}, std::size_t{12}, std::size_t{15}, std::size_t{17}}) {
        mac = golden_mac;
        CHECK(decode_unicast(golden_alias.data(), size, mac) == Status::invalid_length);
        CHECK(decode_broadcast(kBroadcastAlias.data(), size, mac) == Status::invalid_length);
        CHECK(mac == golden_mac);
    }
    CHECK(encode_unicast(nullptr, 6, alias) == Status::invalid_argument);
    CHECK(decode_unicast(nullptr, 16, mac) == Status::invalid_argument);
    CHECK(encode_broadcast(nullptr, 6, alias) == Status::invalid_argument);
    CHECK(decode_broadcast(nullptr, 16, mac) == Status::invalid_argument);
    CHECK(alias == golden_alias && mac == golden_mac);
    CHECK(encode_broadcast(kBroadcastMac, alias) == Status::ok);
    CHECK(alias == kBroadcastAlias);
    CHECK(decode_broadcast(alias, mac) == Status::ok);
    CHECK(mac == kBroadcastMac);
    mac = golden_mac;
    CHECK(decode_unicast(kBroadcastAlias, mac) == Status::invalid_alias);
    CHECK(mac == golden_mac);
    alias = golden_alias;
    CHECK(encode_broadcast(golden_mac, alias) == Status::invalid_mac);
    CHECK(alias == golden_alias);
    CHECK(decode_broadcast(golden_alias, mac) == Status::invalid_alias);
    auto bad_broadcast = kBroadcastAlias;
    bad_broadcast[15] = 1;
    CHECK(decode_broadcast(bad_broadcast, mac) == Status::invalid_alias);
    CHECK(mac == golden_mac);
    auto collision = golden_mac;
    collision[0] = 4;
    CHECK(same_last_five(golden_mac, collision));
    CHECK(encode_unicast(collision, alias) == Status::ok);
    CHECK(alias != golden_alias); // Pure encoding is injective; registry rejects backend collision.
    collision[5] = 2;
    CHECK(!same_last_five(golden_mac, collision));
}
} // namespace

int main() { return test::run("identity", suite); }

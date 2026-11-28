#include "mhnet/pro_protocol.hpp"
#include "mhnet/room.hpp"
#include "test_support.hpp"

#include <algorithm>

using namespace mhnet;
namespace {
constexpr MacAddress mac{2, 0x4d, 0x48, 1, 2, 3};
constexpr Ipv4Address ip{192, 168, 1, 200};
ProInput input(const ProBytes& bytes) { return {bytes.data(), bytes.size()}; }
std::vector<ProBytes> records() {
    ProBytes peer(139, 0); peer[0] = 2; peer[1] = 'A'; peer[2] = 'B';
    std::copy(mac.begin(), mac.end(), peer.begin() + 129);
    std::copy(ip.begin(), ip.end(), peer.begin() + 135);
    ProBytes scan{4, 'M', 'H', 'P', '2', 'Q', '0', '2', '3'};
    scan.insert(scan.end(), mac.begin(), mac.end());
    ProBytes chat(193, 0); chat[0] = 7; chat[1] = 'H'; chat[65] = 'N';
    return {peer, {3, 192, 168, 1, 200}, scan, {5}, {6, 2, 0x4d, 0x48, 1, 2, 3}, chat};
}
void encoding() {
    static_assert(static_cast<unsigned>(Status::too_large) == 24);
    ProBytes out{99};
    CHECK(encode_pro_login(mac, "Hunter", kInitialProduct, out) == Status::ok);
    ProBytes golden(144, 0); golden[0] = 1;
    const ProBytes prefix{1, 2, 0x4d, 0x48, 1, 2, 3, 'H', 'u', 'n', 't', 'e', 'r'};
    std::copy(prefix.begin(), prefix.end(), golden.begin());
    const ProBytes product{'U', 'L', 'U', 'S', '1', '0', '3', '9', '1'};
    std::copy(product.begin(), product.end(), golden.begin() + 135);
    CHECK(out == golden);
    for (const auto& nickname : std::vector<std::string>{"", std::string(128, 'N'), "x\ny", std::string("x\0y", 3), std::string(1, '\x80')}) {
        CHECK(encode_pro_login(mac, nickname, kInitialProduct, out) == Status::invalid_nickname);
        CHECK(out == golden);
    }
    CHECK(encode_pro_login(MacAddress{}, "H", kInitialProduct, out) == Status::invalid_mac);
    auto wrong = kInitialProduct; wrong[8] = '2';
    CHECK(encode_pro_login(mac, "H", wrong, out) == Status::unsupported_product);
    CHECK(out == golden);
    CHECK(encode_pro_login(mac, std::string(127, 'N'), kInitialProduct, out) == Status::ok);
    CHECK(out.size() == 144 && out[133] == 'N' && out[134] == 0 && out[135] == 'U');
    for (const auto family : {RoomFamily::q, RoomFamily::a}) {
        for (std::uint32_t n = 0; n < 24; ++n) {
            CHECK(encode_pro_connect({kInitialProduct, family, n}, out) == Status::ok);
            ProBytes expected{2, 'M', 'H', 'P', '2', static_cast<std::uint8_t>(family == RoomFamily::q ? 'Q' : 'A'), '0',
                              static_cast<std::uint8_t>('0' + n / 10), static_cast<std::uint8_t>('0' + n % 10)};
            CHECK(out == expected);
        }
    }
    const auto previous = out;
    CHECK(encode_pro_connect({kInitialProduct, RoomFamily::q, 24}, out) == Status::invalid_room);
    CHECK(encode_pro_connect({kInitialProduct, static_cast<RoomFamily>(2), 0}, out) == Status::invalid_room);
    CHECK(encode_pro_connect({wrong, RoomFamily::q, 0}, out) == Status::unsupported_product);
    CHECK(out == previous);
    for (const auto command : {ProCommand::ping, ProCommand::disconnect, ProCommand::scan}) {
        CHECK(encode_pro_command(command, out) == Status::ok);
        CHECK(out == ProBytes{static_cast<std::uint8_t>(command)});
    }
    CHECK(encode_pro_command(static_cast<ProCommand>(2), out) == Status::unsupported_opcode);
    CHECK(out == ProBytes{4});
    CHECK(encode_pro_chat("Hi", out) == Status::ok);
    golden.assign(65, 0); golden[0] = 7; golden[1] = 'H'; golden[2] = 'i';
    CHECK(out == golden);
    CHECK(encode_pro_chat(std::string(64, 'X'), out) == Status::invalid_length);
    CHECK(encode_pro_chat("\n", out) == Status::invalid_argument && out == golden);
    CHECK(encode_pro_chat(std::string(63, 'X'), out) == Status::ok);
    CHECK(out.size() == 65 && out[63] == 'X' && out[64] == 0);
    CHECK(encode_pro_chat("", out) == Status::ok);
    CHECK(out.size() == 65 && out[0] == 7 && out[1] == 0);
}
void decoding() {
    const auto wire = records(); ProServerRecord out{};
    for (const auto& record : wire) {
        const auto result = decode_pro_server_record(input(record), out);
        CHECK(result.status == Status::ok && result.offset == record.size() && result.records == 1);
    }
    CHECK(decode_pro_server_record(input(wire[0]), out).status == Status::ok);
    auto peer = std::get<ProPeerConnect>(out).peer;
    CHECK(peer.mac == mac && peer.ipv4 == ip && peer.nickname == "AB");
    auto raw = wire[0]; std::fill(raw.begin() + 1, raw.begin() + 129, 'Z');
    std::fill(raw.begin() + 129, raw.end(), 0);
    CHECK(decode_pro_server_record(input(raw), out).status == Status::ok);
    CHECK(std::get<ProPeerConnect>(out).peer.nickname == std::string(128, 'Z'));
    CHECK(std::get<ProPeerConnect>(out).peer.mac == MacAddress{}); // Admission is separate.
    raw[1] = 0; raw[2] = 0xff;
    CHECK(decode_pro_server_record(input(raw), out).status == Status::ok);
    CHECK(std::get<ProPeerConnect>(out).peer.nickname.empty());
    CHECK(decode_pro_server_record(input(wire[1]), out).status == Status::ok);
    CHECK(std::get<ProPeerDisconnect>(out).ipv4 == ip);
    CHECK(decode_pro_server_record(input(wire[2]), out).status == Status::ok);
    GroupName group{'M', 'H', 'P', '2', 'Q', '0', '2', '3'};
    CHECK(std::get<ProScanResult>(out).group == group && std::get<ProScanResult>(out).bssid == mac);
    raw = wire[2]; raw[1] = '!';
    CHECK(decode_pro_server_record(input(raw), out).status == Status::ok); // Unrelated scan group.
    CHECK(decode_pro_server_record(input(wire[4]), out).status == Status::ok);
    CHECK(std::get<ProConnectBssid>(out).bssid == mac);
    CHECK(decode_pro_server_record(input(wire[5]), out).status == Status::ok);
    CHECK(std::get<ProChat>(out).message == "H" && std::get<ProChat>(out).nickname == "N");
    raw = wire[5]; std::fill(raw.begin() + 1, raw.begin() + 65, 'M'); std::fill(raw.begin() + 65, raw.end(), 'N');
    CHECK(decode_pro_server_record(input(raw), out).status == Status::ok);
    CHECK(std::get<ProChat>(out).message.size() == 64 && std::get<ProChat>(out).nickname.size() == 128);
    for (unsigned op = 0; op < 256; ++op) {
        const auto b = static_cast<std::uint8_t>(op);
        if (op >= 2 && op <= 7) continue;
        CHECK(pro_server_record_size(b) == 0);
        CHECK(decode_pro_server_record({&b, 1}, out).status == Status::unsupported_opcode);
        CHECK(std::get<ProChat>(out).message.size() == 64); // Output unchanged.
    }
    for (const auto& record : wire) {
        for (std::size_t size = 0; size < record.size(); ++size)
            CHECK(decode_pro_server_record({record.data(), size}, out).status == Status::truncated);
        auto extra = record; extra.push_back(0);
        CHECK(decode_pro_server_record(input(extra), out).status == (extra.size() > 193 ? Status::too_large : Status::malformed_record));
    }
    CHECK(decode_pro_server_record({nullptr, 1}, out).status == Status::invalid_argument);
    CHECK(decode_pro_server_record({nullptr, 194}, out).status == Status::too_large);
}
void parsing() {
    const auto wire = records(); std::vector<ProServerRecord> out;
    for (const auto& record : wire) {
        for (std::size_t split = 0; split <= record.size(); ++split) {
            ProServerParser parser;
            auto first = parser.feed({record.data(), split}, out);
            CHECK(first.status == Status::ok && first.records == (split == record.size() ? 1U : 0U));
            CHECK(parser.buffered_bytes() == (split == record.size() ? 0 : split));
            auto second = parser.feed({record.data() + split, record.size() - split}, out);
            CHECK(second.status == Status::ok && second.records == (split == record.size() ? 0U : 1U));
            CHECK(parser.finish() == Status::ok);
            CHECK(parser.feed({}, out).status == Status::invalid_state);
        }
        ProServerParser parser; std::size_t emitted = 0;
        for (const auto byte : record) {
            CHECK(parser.feed({&byte, 1}, out).status == Status::ok);
            emitted += out.size();
        }
        CHECK(emitted == 1 && parser.buffered_bytes() == 0);
        for (std::size_t size = 1; size < record.size(); ++size) {
            ProServerParser incomplete;
            CHECK(incomplete.feed({record.data(), size}, out).status == Status::ok && out.empty());
            CHECK(incomplete.finish() == Status::truncated);
        }
    }
    ProBytes combined; for (const auto& record : wire) combined.insert(combined.end(), record.begin(), record.end());
    ProServerParser parser;
    CHECK(parser.feed(input(combined), out).status == Status::ok && out.size() == 6);
    for (std::size_t i = 0; i < 6; ++i) {
        ProServerRecord expected{}; CHECK(decode_pro_server_record(input(wire[i]), expected).status == Status::ok);
        CHECK(out[i].index() == expected.index());
    }
    CHECK(std::get<ProPeerConnect>(out[0]).peer.nickname == "AB");
    std::get<ProPeerConnect>(out[0]).peer.nickname = "owned";
    combined.push_back(7); combined.push_back('x');
    parser.reset(); CHECK(parser.feed(input(combined), out).status == Status::ok && out.size() == 6);
    CHECK(parser.buffered_bytes() == 2 && std::get<ProPeerConnect>(out[0]).peer.nickname == "AB");
    CHECK(parser.finish() == Status::truncated);
    CHECK(parser.feed({}, out).status == Status::invalid_state);
    parser.reset(); CHECK(parser.feed({}, out).status == Status::ok && out.empty());
    CHECK(parser.feed({nullptr, 1}, out).status == Status::invalid_argument);
    parser.reset(); const ProBytes unknown{5, 8}; out = {ProChat{"unchanged", ""}};
    CHECK(parser.feed(input(unknown), out).status == Status::unsupported_opcode);
    CHECK(out.size() == 1 && std::get<ProChat>(out[0]).message == "unchanged");
    CHECK(parser.buffered_bytes() == 0 && parser.finish() == Status::invalid_state);
    parser.reset(); ProBytes many(64, 5);
    CHECK(parser.feed(input(many), out).status == Status::ok && out.size() == 64);
    many.push_back(5); CHECK(parser.feed(input(many), out).status == Status::capacity_reached && out.size() == 64);
    parser.reset(); many.assign(4097, 5);
    CHECK(parser.feed(input(many), out).status == Status::too_large);
    // Exact feed bound with 21 chat records and a partial suffix: 4096 bytes, <=64 events.
    parser.reset(); many.clear();
    for (int i = 0; i < 21; ++i) many.insert(many.end(), wire[5].begin(), wire[5].end());
    many.insert(many.end(), wire[5].begin(), wire[5].begin() + 43);
    CHECK(many.size() == 4096 && parser.feed(input(many), out).status == Status::ok);
    CHECK(out.size() == 21 && parser.buffered_bytes() == 43);
    ProServerParser small({1, 1}); CHECK(small.feed(input(wire[4]), out).status == Status::too_large);
    ProServerParser invalid({0, 1}); CHECK(invalid.feed({}, out).status == Status::invalid_argument);
    ProServerParser invalid_events({1, 65}); CHECK(invalid_events.feed({}, out).status == Status::invalid_argument);
    ProServerParser one({4096, 1}); const ProBytes two{5, 5};
    CHECK(one.feed(input(two), out).status == Status::capacity_reached);
    one.reset(); CHECK(one.feed({two.data(), 1}, out).status == Status::ok && out.size() == 1);
    CHECK(one.finish() == Status::ok);
}
void suite() { encoding(); decoding(); parsing(); }
} // namespace
int main() { return test::run("pro_protocol", suite); }

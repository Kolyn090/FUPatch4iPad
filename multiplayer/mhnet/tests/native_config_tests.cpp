// Stage 4C.2.1: strict native adapter configuration (mhnet.json schema 1).
#include "mhnet/native_config.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <cstdio>
#include <string>
#include <unistd.h>

using namespace mhnet;
using namespace mhnet::native;
namespace {
const std::string kValid =
    "{\n  \"schema\": 1,\n  \"server\": \"192.168.1.10\",\n  \"port\": 27312,\n  \"local\": \"192.168.1.20\",\n"
    "  \"peers\": [\"192.168.1.10\", \"192.168.1.30\"],\n  \"mac\": \"02:4d:48:00:00:01\",\n"
    "  \"nickname\": \"Probe Hunter\",\n  \"halls\": { \"24000\": \"MHP2Q000\" }\n}\n";

std::string with(const std::string& from, const std::string& to) {
    std::string s = kValid; const auto at = s.find(from); CHECK(at != std::string::npos); s.replace(at, from.size(), to); return s;
}
ConfigStatus parse(const std::string& text) { NativeConfig out; return parse_native_config(text, out); }

void valid() {
    NativeConfig hunter; CHECK(!hunter.hunter_diagnostic);
    CHECK(parse_native_config(with("\"schema\": 1", "\"schema\": 1, \"hunter_diagnostic\": true"),hunter)==ConfigStatus::ok && hunter.hunter_diagnostic);
    CHECK(parse_native_config(with("\"schema\": 1", "\"schema\": 1, \"hunter_diagnostic\": false"),hunter)==ConfigStatus::ok && !hunter.hunter_diagnostic);
    for(const char* bad:{"1","null","\"true\"","[]","{}"}) CHECK(parse(with("\"schema\": 1",std::string("\"schema\": 1, \"hunter_diagnostic\": ")+bad))==ConfigStatus::wrong_type);
    CHECK(parse(with("\"schema\": 1", "\"schema\": 1, \"hunter_diagnostic\": true, \"hunter_diagnostic\": false"))==ConfigStatus::duplicate_key);
    NativeConfig send; CHECK(!send.lobby_send_fidelity);
    CHECK(parse_native_config(with("\"schema\": 1", "\"schema\": 1, \"lobby_send_fidelity\": true"),send)==ConfigStatus::ok && send.lobby_send_fidelity);
    CHECK(parse(with("\"schema\": 1", "\"schema\": 1, \"lobby_send_fidelity\": 1"))==ConfigStatus::wrong_type);
    CHECK(parse(with("\"schema\": 1", "\"schema\": 1, \"lobby_send_fidelity\": true, \"lobby_send_fidelity\": false"))==ConfigStatus::duplicate_key);
    // Stage 4D.2C: "questnet" is optional, boolean, and valid only with bidirectional lobby UDP.
    NativeConfig q; CHECK(!q.questnet);
    CHECK(parse_native_config(with("\"schema\": 1", "\"schema\": 1, \"lobby_udp\": \"bidirectional\", \"questnet\": true"),q)==ConfigStatus::ok && q.questnet);
    CHECK(parse(with("\"schema\": 1", "\"schema\": 1, \"lobby_udp\": \"receive_only\", \"questnet\": true"))==ConfigStatus::invalid_lobby_udp);
    CHECK(parse(with("\"schema\": 1", "\"schema\": 1, \"questnet\": true"))==ConfigStatus::ok);   // Default lobby is bidirectional.
    CHECK(parse(with("\"schema\": 1", "\"schema\": 1, \"lobby_udp\": \"disabled\", \"questnet\": true"))==ConfigStatus::invalid_lobby_udp);
    CHECK(parse(with("\"schema\": 1", "\"schema\": 1, \"lobby_udp\": \"bidirectional\", \"questnet\": 1"))==ConfigStatus::wrong_type);
    CHECK(parse(with("\"schema\": 1", "\"schema\": 1, \"questnet\": false"))==ConfigStatus::ok);
    NativeConfig c; CHECK(parse_native_config(kValid, c) == ConfigStatus::ok);
    CHECK((c.lan.server.ipv4 == Ipv4Address{192,168,1,10}) && c.lan.server.port == 27312);
    CHECK((c.lan.local == Ipv4Address{192,168,1,20}) && c.lan.peer_count == 2);
    CHECK((c.lan.peers[1] == Ipv4Address{192,168,1,30}));
    CHECK((c.mac == MacAddress{0x02,0x4d,0x48,0,0,1}) && c.nickname == "Probe Hunter");
    CHECK(c.hall.hall == 24000 && std::string(c.hall.group.begin(), c.hall.group.end()) == "MHP2Q000");
    CHECK(c.hall.room.family == RoomFamily::q && c.hall.room.index == 0);
    // Key order and whitespace are irrelevant; uppercase MAC hex accepted.
    CHECK(parse("{\"halls\":{\"24000\":\"MHP2Q000\"},\"nickname\":\"N\",\"mac\":\"0A:00:00:00:00:01\",\"peers\":[\"10.0.0.2\"],"
                "\"local\":\"10.0.0.1\",\"port\":1,\"server\":\"10.0.0.3\",\"schema\":1}") == ConfigStatus::ok);
    // Automatic network configuration: only schema and server are required.
    NativeConfig a; CHECK(parse_native_config("{\"schema\":1,\"server\":\"192.168.1.10\"}", a) == ConfigStatus::ok);
    CHECK((a.lan.local == Ipv4Address{}) && a.lan.peer_count == 0 && a.lan.server.port == kDefaultProPort && a.mac_auto);
    CHECK(a.nickname == kDefaultNickname && a.hall.hall == kDefaultHall && a.hall.room.family == RoomFamily::q && a.hall.room.index == 0);
    CHECK(std::string(a.hall.group.begin(), a.hall.group.end()) == kDefaultGroup);
    CHECK(a.lobby_udp == LobbyUdpMode::bidirectional && a.questnet && !a.lobby_capture && !a.hunter_diagnostic);
    std::string autos = with("\"local\": \"192.168.1.20\"", "\"local\": \"auto\"");
    autos.replace(autos.find("\"02:4d:48:00:00:01\""), 19, "\"auto\"");
    NativeConfig b; CHECK(parse_native_config(autos, b) == ConfigStatus::ok);
    CHECK((b.lan.local == Ipv4Address{}) && b.mac_auto && b.lan.peer_count == 2);
    CHECK(parse("{\"server\":\"192.168.1.10\"}") == ConfigStatus::missing_field);
    CHECK(parse("{\"schema\":1}") == ConfigStatus::missing_field);
    CHECK(parse("{\"schema\":1,\"server\":\"192.168.1.10\",\"local\":\"Auto\"}") == ConfigStatus::invalid_address);
    CHECK(parse("{\"schema\":1,\"server\":\"192.168.1.10\",\"mac\":\"AUTO\"}") == ConfigStatus::invalid_mac);
    CHECK(!c.mac_auto);                                            // Explicit values are kept unchanged.
    // A failed parse leaves the output untouched.
    NativeConfig untouched; untouched.nickname = "keep";
    CHECK(parse_native_config(with("\"port\": 27312", "\"port\": 0"), untouched) == ConfigStatus::invalid_address && untouched.nickname == "keep");
}

void descriptor_formula() {
    RoomSelection r{};
    CHECK(native_custom_descriptor(24000, r) && r.family == RoomFamily::q && r.index == 0);
    CHECK(native_custom_descriptor(12345, r) && r.index == 9);
    CHECK(native_custom_descriptor(1, r) && r.index == 1);
    CHECK(native_custom_descriptor(25, r) && r.index == 1);            // Collision documented.
    CHECK(native_custom_descriptor(999999999, r) && r.index == 999999999 % 24);
    CHECK(!native_custom_descriptor(0, r));
    for (std::uint32_t rank : {1000000000u, 1000000001u, 1000000002u, 1000000003u}) CHECK(!native_custom_descriptor(rank, r));
    CHECK(!native_custom_descriptor(24000u | 0x40000000u, r));         // Alternate (A) path.
}

void hall_rules() {
    CHECK(parse(with("\"24000\": \"MHP2Q000\"", "\"12345\": \"MHP2Q009\"")) == ConfigStatus::ok);
    CHECK(parse(with("\"24000\": \"MHP2Q000\"", "\"24000\": \"MHP2Q001\"")) == ConfigStatus::invalid_hall);  // Wrong index.
    CHECK(parse(with("\"24000\": \"MHP2Q000\"", "\"24000\": \"MHP2A000\"")) == ConfigStatus::invalid_hall);  // A family.
    CHECK(parse(with("\"24000\": \"MHP2Q000\"", "\"1000000000\": \"MHP2Q016\"")) == ConfigStatus::invalid_hall); // Rank key.
    CHECK(parse(with("\"24000\": \"MHP2Q000\"", "\"0\": \"MHP2Q000\"")) == ConfigStatus::invalid_hall);
    CHECK(parse(with("\"24000\": \"MHP2Q000\"", "\"024000\": \"MHP2Q000\"")) == ConfigStatus::invalid_hall);
    CHECK(parse(with("\"24000\": \"MHP2Q000\"", "\"24 000\": \"MHP2Q000\"")) == ConfigStatus::invalid_hall);
    CHECK(parse(with("\"24000\": \"MHP2Q000\"", "\"24000\": \"MHP2Q00\"")) == ConfigStatus::invalid_hall);
    CHECK(parse(with("\"24000\": \"MHP2Q000\"", "\"24000\": \"MHP2Q024\"")) == ConfigStatus::invalid_hall);
    CHECK(parse(with("\"24000\": \"MHP2Q000\"", "\"24000\": \"mhp2q000\"")) == ConfigStatus::invalid_hall);
    CHECK(parse(with("\"24000\": \"MHP2Q000\"", "\"24000\": 0")) == ConfigStatus::wrong_type);
    // Exactly one hall: none, two (even both consistent) and duplicates are refused.
    CHECK(parse(with("{ \"24000\": \"MHP2Q000\" }", "{}")) == ConfigStatus::ambiguous_hall);
    CHECK(parse(with("\"24000\": \"MHP2Q000\"", "\"24000\": \"MHP2Q000\", \"48000\": \"MHP2Q000\"")) == ConfigStatus::ambiguous_hall);
    CHECK(parse(with("\"24000\": \"MHP2Q000\"", "\"24000\": \"MHP2Q000\", \"24001\": \"MHP2Q001\"")) == ConfigStatus::ambiguous_hall);
    CHECK(parse(with("\"24000\": \"MHP2Q000\"", "\"24000\": \"MHP2Q000\", \"24000\": \"MHP2Q000\"")) == ConfigStatus::duplicate_key);
}

void field_rules() {
    CHECK(parse(with("\"schema\": 1", "\"schema\": 3")) == ConfigStatus::unsupported_schema);
    CHECK(parse(with("\"schema\": 1", "\"schema\": 0")) == ConfigStatus::unsupported_schema);
    CHECK(parse(with("\"schema\": 1", "\"schema\": \"1\"")) == ConfigStatus::wrong_type);
    CHECK(parse(with("\"schema\": 1,", "")) == ConfigStatus::missing_field);
    CHECK(parse(with("\"schema\": 1,", "\"schema\": 1, \"extra\": 1,")) == ConfigStatus::unknown_key);
    CHECK(parse(with("\"schema\": 1,", "\"schema\": 1, \"schema\": 1,")) == ConfigStatus::duplicate_key);
    // Addresses (strict, LAN policy reused).
    for (const char* bad : {"\"localhost\"", "\"192.168.1.256\"", "\"192.168.01.10\"", "\" 192.168.1.10\"", "\"8.8.8.8\"", "\"127.0.0.1\""}) {
        const auto st = parse(with("\"server\": \"192.168.1.10\"", std::string("\"server\": ") + bad));
        CHECK(st == ConfigStatus::invalid_address || st == ConfigStatus::invalid_policy);
    }
    CHECK(parse(with("\"server\": \"192.168.1.10\"", "\"server\": 3232235786")) == ConfigStatus::wrong_type);
    CHECK(parse(with("\"local\": \"192.168.1.20\"", "\"local\": \"192.168.1.10\"")) == ConfigStatus::invalid_policy); // == server
    CHECK(parse(with("\"port\": 27312", "\"port\": 65536")) == ConfigStatus::invalid_address);
    CHECK(parse(with("\"port\": 27312", "\"port\": -1")) == ConfigStatus::malformed);
    CHECK(parse(with("\"port\": 27312", "\"port\": 27312.0")) == ConfigStatus::malformed);
    CHECK(parse(with("\"port\": 27312", "\"port\": 2.7e4")) == ConfigStatus::malformed);
    CHECK(parse(with("\"port\": 27312", "\"port\": 027312")) == ConfigStatus::malformed);
    CHECK(parse(with("\"port\": 27312", "\"port\": true")) == ConfigStatus::wrong_type);
    // Peers.
    CHECK(parse(with("[\"192.168.1.10\", \"192.168.1.30\"]", "[]")) == ConfigStatus::ok);   // Discovery.
    CHECK(parse(with("[\"192.168.1.10\", \"192.168.1.30\"]", "\"192.168.1.30\"")) == ConfigStatus::wrong_type);
    CHECK(parse(with("[\"192.168.1.10\", \"192.168.1.30\"]", "[\"192.168.1.30\", \"192.168.1.30\"]")) == ConfigStatus::invalid_policy);
    CHECK(parse(with("[\"192.168.1.10\", \"192.168.1.30\"]", "[\"192.168.1.20\"]")) == ConfigStatus::invalid_policy);   // local
    CHECK(parse(with("[\"192.168.1.10\", \"192.168.1.30\"]", "[\"127.0.0.1\"]")) == ConfigStatus::invalid_policy);
    CHECK(parse(with("[\"192.168.1.10\", \"192.168.1.30\"]", "[30]")) == ConfigStatus::wrong_type);
    std::string nine = "["; for (int i = 1; i <= 9; ++i) nine += std::string(i > 1 ? "," : "") + "\"10.1.1." + std::to_string(i) + "\""; nine += "]";
    CHECK(parse(with("[\"192.168.1.10\", \"192.168.1.30\"]", nine)) == ConfigStatus::invalid_policy);
    // MAC.
    for (const char* bad : {"\"03:4d:48:00:00:01\"", "\"00:4d:48:00:00:01\"", "\"02:00:00:00:00:0\"", "\"02-4d-48-00-00-01\"",
                            "\"02:4d:48:00:00:0g\"", "\"02:4d:48:00:00:01:\"", "\"ff:ff:ff:ff:ff:ff\"", "\"00:00:00:00:00:00\""}) {
        CHECK(parse(with("\"mac\": \"02:4d:48:00:00:01\"", std::string("\"mac\": ") + bad)) == ConfigStatus::invalid_mac);
    }
    // Nickname.
    CHECK(parse(with("\"nickname\": \"Probe Hunter\"", "\"nickname\": \"\"")) == ConfigStatus::invalid_nickname);
    CHECK(parse(with("\"nickname\": \"Probe Hunter\"", "\"nickname\": \"" + std::string(33, 'x') + "\"")) == ConfigStatus::invalid_nickname);
    CHECK(parse(with("\"nickname\": \"Probe Hunter\"", "\"nickname\": \"" + std::string(32, 'x') + "\"")) == ConfigStatus::ok);
    CHECK(parse(with("\"nickname\": \"Probe Hunter\"", "\"nickname\": \"a\\\"b\"")) == ConfigStatus::ok);
    CHECK(parse(with("\"nickname\": \"Probe Hunter\"", "\"nickname\": \"caf\\u00e9\"")) == ConfigStatus::malformed);
    CHECK(parse(with("\"nickname\": \"Probe Hunter\"", "\"nickname\": \"a\tb\"")) == ConfigStatus::malformed);
}

void syntax_and_bounds() {
    for (const char* bad : {"", "   ", "[]", "\"x\"", "1", "null", "{", "}", "{\"schema\":1", "{\"schema\":1,}",
                            "{\"schema\" 1}", "{schema:1}", "{'schema':1}", "{\"schema\":1}}", "{\"schema\":1} x",
                            "{\"a\":[1,]}", "{\"a\":nul}", "{\"a\":01}", "{\"a\":1.5}", "{\"a\":+1}", "{\"a\":\"\\x\"}",
                            "/* c */{}", "\xEF\xBB\xBF{}", "{\"a\":{\"b\":{\"c\":{\"d\":{\"e\":1}}}}}", "{\"a\":12345678901}"}) {
        CHECK(parse(bad) == ConfigStatus::malformed);
    }
    CHECK(parse(std::string("{\"a\":\"\0\"}", 9)) == ConfigStatus::malformed);
    CHECK(parse("{}") == ConfigStatus::missing_field);
    std::string big = kValid; big.insert(big.size() - 2, std::string(kMaxConfigBytes, ' '));
    CHECK(parse(big) == ConfigStatus::too_large);
    std::string at_limit = kValid; at_limit.insert(at_limit.size() - 2, std::string(kMaxConfigBytes - kValid.size(), ' '));
    CHECK(at_limit.size() == kMaxConfigBytes && parse(at_limit) == ConfigStatus::ok);
}

void file_loading() {
    char dir[] = "/tmp/mhnet-config-test-XXXXXX"; CHECK(mkdtemp(dir) != nullptr);
    const std::string path = std::string(dir) + "/mhnet.json";
    NativeConfig c;
    CHECK(load_native_config((std::string(dir) + "/absent.json").c_str(), c) == ConfigStatus::missing);
    CHECK(load_native_config(nullptr, c) == ConfigStatus::missing);
    CHECK(load_native_config(dir, c) != ConfigStatus::ok);                          // A directory.
    auto write = [&](const std::string& text) { FILE* f = std::fopen(path.c_str(), "wb"); CHECK(f != nullptr); std::fwrite(text.data(), 1, text.size(), f); std::fclose(f); };
    write(kValid); CHECK(load_native_config(path.c_str(), c) == ConfigStatus::ok && c.hall.hall == 24000);
    write(std::string(kMaxConfigBytes + 10, ' ')); CHECK(load_native_config(path.c_str(), c) == ConfigStatus::too_large);
    write("{\"schema\":3}"); NativeConfig keep; keep.nickname = "keep";
    CHECK(load_native_config(path.c_str(), keep) != ConfigStatus::ok && keep.nickname == "keep");
    std::remove(path.c_str()); rmdir(dir);
}

// Stage 4C.3B optional lobby UDP fields. Absent: bidirectional (automatic configuration), no capture. An
// invalid value refuses the whole configuration (pass-through), so it can never enable UDP.
void lobby_fields() {
    NativeConfig c; CHECK(parse_native_config(kValid, c) == ConfigStatus::ok);
    CHECK(c.lobby_udp == LobbyUdpMode::bidirectional && c.questnet && !c.lobby_capture);
    const std::string at = "\"schema\": 1,";
    struct { const char* text; LobbyUdpMode mode; } ok[] = {{"\"disabled\"", LobbyUdpMode::disabled}, {"\"dry_run\"", LobbyUdpMode::dry_run},
                                                         {"\"receive_only\"", LobbyUdpMode::receive_only}, {"\"bidirectional\"", LobbyUdpMode::bidirectional}};
    for (const auto& v : ok) {
        NativeConfig x; CHECK(parse_native_config(with(at, at + " \"lobby_udp\": " + v.text + ","), x) == ConfigStatus::ok && x.lobby_udp == v.mode);
    }
    for (const char* bad : {"\"DRY_RUN\"", "\"dry-run\"", "\"\"", "\"on\"", "\"dry_run \"", "\"send\""})
        CHECK(parse(with(at, at + " \"lobby_udp\": " + bad + ",")) == ConfigStatus::invalid_lobby_udp);
    for (const char* bad : {"1", "true", "null", "[\"dry_run\"]"}) {
        const auto st = parse(with(at, at + " \"lobby_udp\": " + bad + ","));
        CHECK(st == ConfigStatus::wrong_type || st == ConfigStatus::malformed);
    }
    CHECK(parse(with(at, at + " \"lobby_udp\": \"dry_run\", \"lobby_udp\": \"disabled\",")) == ConfigStatus::duplicate_key);
    NativeConfig x;
    CHECK(parse_native_config(with(at, at + " \"lobby_capture\": true,"), x) == ConfigStatus::ok && x.lobby_capture && x.lobby_udp == LobbyUdpMode::bidirectional);
    CHECK(parse_native_config(with(at, at + " \"lobby_capture\": false,"), x) == ConfigStatus::ok && !x.lobby_capture);
    for (const char* bad : {"1", "\"true\"", "null"}) {
        const auto st = parse(with(at, at + " \"lobby_capture\": " + bad + ","));
        CHECK(st == ConfigStatus::wrong_type || st == ConfigStatus::malformed);
    }
    CHECK(std::string(lobby_udp_mode_name(LobbyUdpMode::dry_run)) == "dry_run");
    CHECK(std::string(config_status_name(ConfigStatus::invalid_lobby_udp)) == "invalid_lobby_udp");
}

void fidelity_fields() {
    const std::string at="\"schema\": 1,"; NativeConfig c;
    CHECK(parse_native_config(kValid,c)==ConfigStatus::ok && !c.lobby_receive_fidelity);
    CHECK(parse_native_config(with(at,at+" \"lobby_receive_fidelity\": true,"),c)==ConfigStatus::ok && c.lobby_receive_fidelity);
    CHECK(parse_native_config(with(at,at+" \"lobby_receive_fidelity\": false,"),c)==ConfigStatus::ok && !c.lobby_receive_fidelity);
    for(const char* bad : {"1","\"true\"","null"}) CHECK(parse(with(at,at+" \"lobby_receive_fidelity\": "+bad+","))==ConfigStatus::wrong_type);
    CHECK(parse(with(at,at+" \"lobby_receive_fidelity\": true, \"lobby_receive_fidelity\": false,"))==ConfigStatus::duplicate_key);
}
// I1 backward compatibility: every schema 1 file yields the legacy LAN profile with exactly the
// LAN values it always had; schema 2 is schema 1 with "server" optional.
void server_profiles() {
    NativeConfig c; CHECK(parse_native_config(kValid, c) == ConfigStatus::ok);
    CHECK(c.has_lan_server && c.profile.id == kLegacyLanProfileId && c.profile.source == ProfileSource::legacy_lan);
    CHECK(c.profile.transport == ServerTransport::lan && c.profile.host == "192.168.1.10" && c.profile.pro_port == 27312 && c.profile.port_offset == 0);
    NativeConfig a; CHECK(parse_native_config("{\"schema\":1,\"server\":\"10.0.0.3\",\"port\":1}", a) == ConfigStatus::ok);
    CHECK(a.profile.host == "10.0.0.3" && a.profile.pro_port == 1 && (a.lan.server.ipv4 == Ipv4Address{10,0,0,3}));
    // The example shipped with the native integration still parses once filled in.
    CHECK(parse("{\n  \"schema\": 1,\n  \"server\": \"192.168.0.2\"\n}") == ConfigStatus::ok);
    // Schema 1 keeps "server" required, whatever else is wrong.
    CHECK(parse("{\"schema\":1}") == ConfigStatus::missing_field && parse("{\"schema\":\"1\"}") == ConfigStatus::missing_field);
    CHECK(parse("{\"schema\":3}") == ConfigStatus::missing_field);
    // Profile keys are not mhnet.json keys (they live in servers.json).
    CHECK(parse(with("\"schema\": 1,", "\"schema\": 1, \"selected\": \"lan\",")) == ConfigStatus::unknown_key);
    CHECK(parse(with("\"schema\": 1,", "\"schema\": 1, \"relay_port\": 27313,")) == ConfigStatus::unknown_key);
    // Schema 2: identical to schema 1 with a server; without one, no LAN profile and no LAN fields.
    NativeConfig two; CHECK(parse_native_config(with("\"schema\": 1", "\"schema\": 2"), two) == ConfigStatus::ok);
    CHECK(two.has_lan_server && two.profile == c.profile && two.lan.peer_count == c.lan.peer_count && two.nickname == c.nickname);
    NativeConfig bare; CHECK(parse_native_config("{\"schema\":2,\"nickname\":\"Remote\"}", bare) == ConfigStatus::ok);
    CHECK(!bare.has_lan_server && bare.profile.id.empty() && bare.nickname == "Remote" && bare.mac_auto && bare.lan.server.port == 0);
    for (const char* lan_only : {"\"port\":27312", "\"local\":\"auto\"", "\"peers\":[]"})
        CHECK(parse(std::string("{\"schema\":2,") + lan_only + "}") == ConfigStatus::missing_field);
    CHECK(parse("{\"schema\":2,\"server\":\"8.8.8.8\"}") == ConfigStatus::invalid_policy);   // LAN rules unchanged.
    CHECK(parse("{\"schema\":2,\"server\":\"socom.cc\"}") == ConfigStatus::invalid_address); // No host names in mhnet.json.
}
void suite() { server_profiles(); fidelity_fields(); lobby_fields(); valid(); descriptor_formula(); hall_rules(); field_rules(); syntax_and_bounds(); file_loading(); }
}
int main() { return test::run("native_config", suite); }

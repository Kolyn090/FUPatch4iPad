// I1: server-profile configuration (PPSSPP server list, MHNet profile store, selection, gating).
#include "mhnet/server_profile.hpp"
#include "test_support.hpp"

#include <cstdio>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

using namespace mhnet;
using namespace mhnet::native;
namespace {
// Shaped like metadata.ppsspp.org/adhoc-servers.json: extra members, UTF-8 and \u escapes.
const std::string kList = R"({
  "servers": [
    {"name": "Socom Adhoc Server", "host": "socom.cc", "web": "https://socom.cc", "ip": "",
     "location": "France", "description": "Caf\u00e9 \ud83c\udfae relay", "data_mode": "AemuPostoffice",
     "status_data_json": "https://socom.cc/data.json", "icon": null, "discord": "x"},
    {"name": "Relay Brasileiro", "host": "JPA36A7.glddns.com", "location": "São Paulo", "data_mode": "AemuPostoffice"},
    {"name": "Plain P2P", "host": "10.20.30.40", "data_mode": "P2P"},
    {"name": "No mode", "host": "nomode.example"},
    {"name": "Hidden", "host": "hidden.example", "hidden": true, "data_mode": "AemuPostoffice"},
    {"name": "Bad host", "host": "bad_host.example"},
    {"name": "Duplicate", "host": "SOCOM.cc"},
    {"name": 7, "host": "badname.example"},
    "not an object",
    {"name": "Numbers", "host": "numbers.example", "rank": -1.5e3, "hidden": false}
  ]
})";

ConfigStatus list(const std::string& text) { OfficialServerList out; return parse_ppsspp_server_list(text, out); }
ConfigStatus store(const std::string& text) { ProfileStore out; return parse_profile_store(text, out); }

NativeConfig legacy() {
    NativeConfig c;
    CHECK(parse_native_config("{\"schema\":1,\"server\":\"192.168.1.10\",\"port\":27400,\"local\":\"192.168.1.20\",\"peers\":[\"192.168.1.30\"]}", c) == ConfigStatus::ok);
    return c;
}

void hosts() {
    for (const char* ok : {"socom.cc", "psp.mgn.pub", "a", "localhost", "relay-sa.arenaanywhere.site", "185.183.157.234",
                           "xn--bcher-kva.example", "A1.EXAMPLE"}) CHECK(valid_server_host(ok));
    const std::string label63(63, 'a'), label64(64, 'a');
    CHECK(valid_server_host(label63 + ".com") && !valid_server_host(label64 + ".com"));
    std::string longest; while (longest.size() + 2 <= kMaxHostName) longest += "a."; longest += "a";
    CHECK(longest.size() <= kMaxHostName && valid_server_host(longest) && !valid_server_host(longest + "aa"));
    for (const char* bad : {"", ".", "a.", ".a", "a..b", "-a.com", "a-.com", "a_b.com", "a b", "1.2.3", "1.2.3.256", "01.2.3.4",
                            "::1", "[::1]", "host:27312", "http://socom.cc", "socom.cc/", "caf\xc3\xa9.example"}) CHECK(!valid_server_host(bad));
    CHECK(official_profile_id("JPA36A7.glddns.com") == "official:jpa36a7.glddns.com");
}

void ppsspp_list() {
    OfficialServerList l; CHECK(parse_ppsspp_server_list(kList, l) == ConfigStatus::ok);
    CHECK(l.servers.size() == 5 && l.skipped == 5);   // hidden, bad host, duplicate, bad name, non-object.
    const auto& s = l.servers[0];
    CHECK(s.id == "official:socom.cc" && s.name == "Socom Adhoc Server" && s.host == "socom.cc" && s.source == ProfileSource::official);
    CHECK(s.transport == ServerTransport::relay && s.pro_port == 27312 && s.relay_port == 27313 && s.port_offset == 10000);
    CHECK(l.servers[1].id == "official:jpa36a7.glddns.com" && l.servers[1].host == "JPA36A7.glddns.com" && l.servers[1].transport == ServerTransport::relay);
    CHECK(l.servers[2].transport == ServerTransport::direct && l.servers[2].port_offset == 10000);   // PPSSPP Auto: not relay.
    CHECK(l.servers[3].transport == ServerTransport::direct && l.servers[4].name == "Numbers");
    // Whole-list failures leave the output untouched.
    OfficialServerList keep; keep.skipped = 99;
    CHECK(parse_ppsspp_server_list("{\"servers\":[]}", keep) == ConfigStatus::invalid_server_list && keep.skipped == 99);
    CHECK(list("{\"servers\":[{\"name\":\"x\",\"host\":\"-bad\"}]}") == ConfigStatus::invalid_server_list);
    CHECK(list("{\"other\":[]}") == ConfigStatus::missing_field);
    CHECK(list("{\"servers\":{}}") == ConfigStatus::wrong_type);
    for (const char* bad : {"", "[]", "{\"servers\":[}", "{\"servers\":[]} x", "{\"a\":\"\\ud800\"}", "{\"a\":\"\\udc00\"}",
                            "{\"a\":\"\xff\"}", "{\"a\":\"\xc0\xaf\"}", "{\"a\":\"\xed\xa0\x80\"}", "{\"a\":\"\\u0000\"}",
                            "{\"a\":01}", "{\"a\":1.}", "{\"a\":-}", "{\"a\":\"x\ty\"}", "{\"a\":1,\"a\":2}"})
        CHECK(list(bad) == ConfigStatus::malformed || list(bad) == ConfigStatus::duplicate_key);
    std::string deep = "{\"servers\":[{\"host\":\"a.b\",\"x\":"; for (int i = 0; i < 8; ++i) deep += "["; for (int i = 0; i < 8; ++i) deep += "]"; deep += "}]}";
    CHECK(list(deep) == ConfigStatus::malformed);
    CHECK(list("{\"servers\":[{\"host\":\"a.b\"}]," + std::string("\"pad\":\"") + std::string(kMaxServerListBytes, 'x') + "\"}") == ConfigStatus::too_large);
    // At most kMaxOfficialServers entries are kept; the rest count as skipped.
    std::string many = "{\"servers\":[";
    for (std::size_t i = 0; i < kMaxOfficialServers + 3; ++i) many += (i ? "," : "") + std::string("{\"host\":\"s") + std::to_string(i) + ".example\"}";
    many += "]}";
    OfficialServerList m; CHECK(parse_ppsspp_server_list(many, m) == ConfigStatus::ok && m.servers.size() == kMaxOfficialServers && m.skipped == 3);
}

void profile_store() {
    ProfileStore s;
    CHECK(parse_profile_store("{\"schema\":1}", s) == ConfigStatus::ok && s.selected.empty() && s.custom.empty());
    const std::string full = R"({"schema":1,"selected":"custom:home","custom":[
        {"id":"home","name":"Home relay \u2014 ok","host":"relay.example.org"},
        {"id":"lan-box","host":"192.168.1.50","transport":"lan","pro_port":27400},
        {"id":"p2p","name":"Direct","host":"203.0.113.9","transport":"direct","port_offset":0,"pro_port":1},
        {"id":"own","host":"own.example","transport":"relay","pro_port":27000,"relay_port":27001,"port_offset":20000}]})";
    CHECK(parse_profile_store(full, s) == ConfigStatus::ok && s.selected == "custom:home" && s.custom.size() == 4);
    const auto& h = s.custom[0];
    CHECK(h.id == "custom:home" && h.name == "Home relay \xe2\x80\x94 ok" && h.source == ProfileSource::custom);
    CHECK(h.transport == ServerTransport::relay && h.pro_port == 27312 && h.relay_port == 27313 && h.port_offset == 10000);
    CHECK(s.custom[1].transport == ServerTransport::lan && s.custom[1].port_offset == 0 && s.custom[1].pro_port == 27400 && s.custom[1].name == "192.168.1.50");
    CHECK(s.custom[2].transport == ServerTransport::direct && s.custom[2].port_offset == 0 && s.custom[2].pro_port == 1);
    CHECK(s.custom[3].pro_port == 27000 && s.custom[3].relay_port == 27001 && s.custom[3].port_offset == 20000);
    CHECK(store("{\"schema\":1,\"selected\":\"lan\"}") == ConfigStatus::ok);
    CHECK(store("{\"schema\":1,\"selected\":\"official:socom.cc\"}") == ConfigStatus::ok);
    // Refusals (the output stays untouched).
    ProfileStore keep; keep.selected = "keep";
    CHECK(parse_profile_store("{\"schema\":1,\"selected\":\"custom:none\"}", keep) == ConfigStatus::unknown_profile && keep.selected == "keep");
    const std::string one = "{\"schema\":1,\"custom\":[{\"id\":\"a\",\"host\":\"a.example\"";
    struct { std::string text; ConfigStatus status; } bad[] = {
        {"{}", ConfigStatus::missing_field}, {"{\"schema\":2}", ConfigStatus::unsupported_schema}, {"{\"schema\":\"1\"}", ConfigStatus::wrong_type},
        {"{\"schema\":1.0}", ConfigStatus::unsupported_schema}, {"{\"schema\":1,\"extra\":1}", ConfigStatus::unknown_key},
        {"{\"schema\":1,\"selected\":\"official:SOCOM.cc\"}", ConfigStatus::invalid_profile}, {"{\"schema\":1,\"selected\":\"official:bad_host\"}", ConfigStatus::invalid_profile},
        {"{\"schema\":1,\"selected\":\"socom.cc\"}", ConfigStatus::invalid_profile}, {"{\"schema\":1,\"selected\":1}", ConfigStatus::wrong_type},
        {"{\"schema\":1,\"custom\":{}}", ConfigStatus::wrong_type}, {"{\"schema\":1,\"custom\":[1]}", ConfigStatus::wrong_type},
        {one + "}],\"x\":1}", ConfigStatus::unknown_key}, {one + ",\"color\":1}]}", ConfigStatus::unknown_key},
        {"{\"schema\":1,\"custom\":[{\"host\":\"a.example\"}]}", ConfigStatus::missing_field}, {"{\"schema\":1,\"custom\":[{\"id\":\"a\"}]}", ConfigStatus::missing_field},
        {"{\"schema\":1,\"custom\":[{\"id\":\"A\",\"host\":\"a.example\"}]}", ConfigStatus::invalid_profile},
        {"{\"schema\":1,\"custom\":[{\"id\":\"a b\",\"host\":\"a.example\"}]}", ConfigStatus::invalid_profile},
        {"{\"schema\":1,\"custom\":[{\"id\":\"" + std::string(kMaxProfileSlug + 1, 'a') + "\",\"host\":\"a.example\"}]}", ConfigStatus::invalid_profile},
        {"{\"schema\":1,\"custom\":[{\"id\":\"a\",\"host\":\"a.example\"},{\"id\":\"a\",\"host\":\"b.example\"}]}", ConfigStatus::invalid_profile},
        {one + ",\"host2\":1}]}", ConfigStatus::unknown_key},
        {"{\"schema\":1,\"custom\":[{\"id\":\"a\",\"host\":\"a..example\"}]}", ConfigStatus::invalid_profile},
        {one + ",\"name\":\"\"}]}", ConfigStatus::invalid_profile}, {one + ",\"name\":\"a\\nb\"}]}", ConfigStatus::invalid_profile},
        {one + ",\"name\":3}]}", ConfigStatus::wrong_type},
        {one + ",\"transport\":\"relay_udp\"}]}", ConfigStatus::invalid_profile}, {one + ",\"transport\":\"Relay\"}]}", ConfigStatus::invalid_profile},
        {one + ",\"transport\":1}]}", ConfigStatus::wrong_type},
        {one + ",\"pro_port\":0}]}", ConfigStatus::invalid_profile}, {one + ",\"relay_port\":65536}]}", ConfigStatus::invalid_profile},
        {one + ",\"port_offset\":65536}]}", ConfigStatus::invalid_profile}, {one + ",\"pro_port\":-1}]}", ConfigStatus::invalid_profile},
        {one + ",\"pro_port\":2.5}]}", ConfigStatus::invalid_profile}, {one + ",\"pro_port\":\"27312\"}]}", ConfigStatus::wrong_type},
        // LAN profiles keep the legacy LAN rules: private IPv4 literal, offset 0.
        {one + ",\"transport\":\"lan\"}]}", ConfigStatus::invalid_profile},
        {"{\"schema\":1,\"custom\":[{\"id\":\"a\",\"host\":\"8.8.8.8\",\"transport\":\"lan\"}]}", ConfigStatus::invalid_profile},
        {"{\"schema\":1,\"custom\":[{\"id\":\"a\",\"host\":\"192.168.1.5\",\"transport\":\"lan\",\"port_offset\":10000}]}", ConfigStatus::invalid_profile},
    };
    for (const auto& b : bad) { const auto st = store(b.text); if (st != b.status) std::fprintf(stderr, "store case: %s -> %s\n", b.text.c_str(), config_status_name(st)); CHECK(st == b.status); }
    std::string many = "{\"schema\":1,\"custom\":[";
    for (std::size_t i = 0; i <= kMaxCustomProfiles; ++i) many += (i ? "," : "") + std::string("{\"id\":\"p") + std::to_string(i) + "\",\"host\":\"h.example\"}";
    CHECK(store(many + "]}") == ConfigStatus::invalid_profile);
    CHECK(store("{\"schema\":1,\"pad\":\"" + std::string(kMaxProfileStoreBytes, 'x') + "\"}") == ConfigStatus::too_large);
}

void round_trip_and_persistence() {
    ProfileStore s;
    CHECK(parse_profile_store(R"({"schema":1,"selected":"custom:q","custom":[{"id":"q","name":"Quote \" back\\slash \u00e9","host":"q.example","transport":"direct","port_offset":7}]})", s) == ConfigStatus::ok);
    ProfileStore back; CHECK(parse_profile_store(serialize_profile_store(s), back) == ConfigStatus::ok);
    CHECK(back.selected == s.selected && back.custom.size() == 1 && back.custom[0] == s.custom[0]);
    ProfileStore empty; ProfileStore e2; CHECK(parse_profile_store(serialize_profile_store(empty), e2) == ConfigStatus::ok && e2.selected.empty() && e2.custom.empty());

    char dir[] = "/tmp/mhnet-profile-test-XXXXXX"; CHECK(mkdtemp(dir) != nullptr);
    const std::string path = std::string(dir) + "/servers.json";
    ProfileStore loaded;
    CHECK(load_profile_store(path.c_str(), loaded) == ConfigStatus::missing);
    CHECK(save_profile_store(path.c_str(), s) == ConfigStatus::ok);
    CHECK(load_profile_store(path.c_str(), loaded) == ConfigStatus::ok && loaded.selected == "custom:q" && loaded.custom[0] == s.custom[0]);
    struct stat st{}; CHECK(::stat((path + ".new").c_str(), &st) != 0);           // Temporary renamed away.
    // A later selection replaces the store as a whole; custom profiles are preserved.
    s.selected = "official:socom.cc";
    CHECK(save_profile_store(path.c_str(), s) == ConfigStatus::ok);
    CHECK(load_profile_store(path.c_str(), loaded) == ConfigStatus::ok && loaded.selected == "official:socom.cc" && loaded.custom.size() == 1);
    // A store that would not read back is refused and the file on disk is unchanged.
    ProfileStore broken = s; broken.custom[0].host = "bad host";
    CHECK(save_profile_store(path.c_str(), broken) == ConfigStatus::invalid_profile);
    broken = s; broken.selected = "custom:missing";
    CHECK(save_profile_store(path.c_str(), broken) == ConfigStatus::unknown_profile);
    CHECK(load_profile_store(path.c_str(), loaded) == ConfigStatus::ok && loaded.selected == "official:socom.cc");
    CHECK(save_profile_store((std::string(dir) + "/no/such/dir/servers.json").c_str(), s) == ConfigStatus::io_error);
    // The official list cache loads from its own file.
    const std::string list_path = std::string(dir) + "/official-servers.json";
    OfficialServerList l; CHECK(load_ppsspp_server_list(list_path.c_str(), l) == ConfigStatus::missing);
    FILE* f = std::fopen(list_path.c_str(), "wb"); CHECK(f != nullptr); std::fwrite(kList.data(), 1, kList.size(), f); std::fclose(f);
    CHECK(load_ppsspp_server_list(list_path.c_str(), l) == ConfigStatus::ok && l.servers.size() == 5);
    std::remove(list_path.c_str()); std::remove(path.c_str()); rmdir(dir);
}

void selection() {
    OfficialServerList cached; CHECK(parse_ppsspp_server_list(kList, cached) == ConfigStatus::ok);
    OfficialServerList bundled; CHECK(parse_ppsspp_server_list(R"({"servers":[{"name":"Bundled only","host":"bundled.example","data_mode":"AemuPostoffice"},{"name":"Old name","host":"socom.cc","data_mode":"AemuPostoffice"}]})", bundled) == ConfigStatus::ok);
    ProfileStore s; CHECK(parse_profile_store(R"({"schema":1,"custom":[{"id":"home","host":"relay.example.org"},{"id":"box","host":"10.0.0.7","transport":"lan","pro_port":27400}]})", s) == ConfigStatus::ok);

    // No store, or an explicit "lan" selection: the legacy configuration is used exactly as parsed.
    const NativeConfig base = legacy();
    CHECK(base.has_lan_server && base.profile.id == "lan" && base.profile.source == ProfileSource::legacy_lan && base.profile.transport == ServerTransport::lan);
    CHECK(base.profile.host == "192.168.1.10" && base.profile.pro_port == 27400 && base.profile.port_offset == 0 && session_supported(base.profile));
    for (const ProfileStore* st : {static_cast<const ProfileStore*>(nullptr), static_cast<const ProfileStore*>(&s)}) {
        NativeConfig c = base;
        CHECK(apply_server_selection(c, st, &cached, &bundled) == ConfigStatus::ok);
        CHECK(c.profile == base.profile && c.lan.server.ipv4 == base.lan.server.ipv4 && c.lan.server.port == 27400);
        CHECK(c.lan.local == base.lan.local && c.lan.peer_count == 1 && c.lan.peers[0] == base.lan.peers[0]);
    }
    ProfileStore lan = s; lan.selected = "lan";
    { NativeConfig c = base; CHECK(apply_server_selection(c, &lan, nullptr, nullptr) == ConfigStatus::ok && c.profile == base.profile); }
    // Custom LAN profile: replaces the LAN server, automatic local address, PRO-discovered peers.
    ProfileStore box = s; box.selected = "custom:box";
    { NativeConfig c = base; CHECK(apply_server_selection(c, &box, nullptr, nullptr) == ConfigStatus::ok);
      CHECK(c.profile.id == "custom:box" && (c.lan.server.ipv4 == Ipv4Address{10,0,0,7}) && c.lan.server.port == 27400);
      CHECK(c.lan.local == Ipv4Address{} && c.lan.peer_count == 0 && session_supported(c.profile)); }
    // Custom relay profile with a host name: selected, and (I5) supported; the owner resolves it.
    ProfileStore home = s; home.selected = "custom:home";
    { NativeConfig c = base; CHECK(apply_server_selection(c, &home, nullptr, nullptr) == ConfigStatus::ok);
      CHECK(c.profile.transport == ServerTransport::relay && c.profile.host == "relay.example.org" && session_supported(c.profile));
      CHECK(c.lan.server.ipv4 == base.lan.server.ipv4); }                       // LAN settings untouched.
    // Official: the cache wins over the bundled list; the bundled list fills gaps.
    ProfileStore off = s; off.selected = "official:socom.cc";
    { NativeConfig c = base; CHECK(apply_server_selection(c, &off, &cached, &bundled) == ConfigStatus::ok && c.profile.name == "Socom Adhoc Server"); }
    { NativeConfig c = base; CHECK(apply_server_selection(c, &off, nullptr, &bundled) == ConfigStatus::ok && c.profile.name == "Old name"); }
    off.selected = "official:bundled.example";
    { NativeConfig c = base; CHECK(apply_server_selection(c, &off, &cached, &bundled) == ConfigStatus::ok && c.profile.name == "Bundled only" && c.profile.relay_port == 27313); }
    // Unresolvable selections refuse and leave the configuration untouched.
    off.selected = "official:unknown.example";
    { NativeConfig c = base; c.nickname = "keep"; CHECK(apply_server_selection(c, &off, &cached, &bundled) == ConfigStatus::unknown_profile && c.nickname == "keep" && c.profile == base.profile); }
    ProfileStore ghost = s; ghost.selected = "custom:ghost";
    { NativeConfig c = base; CHECK(apply_server_selection(c, &ghost, &cached, &bundled) == ConfigStatus::unknown_profile && c.profile == base.profile); }
    ghost.selected = "weird";
    { NativeConfig c = base; CHECK(apply_server_selection(c, &ghost, &cached, &bundled) == ConfigStatus::invalid_profile); }
    // Schema 2 without a LAN server: a profile must be selected.
    NativeConfig bare; CHECK(parse_native_config("{\"schema\":2}", bare) == ConfigStatus::ok && !bare.has_lan_server && bare.profile.id.empty());
    { NativeConfig c = bare; CHECK(apply_server_selection(c, nullptr, &cached, nullptr) == ConfigStatus::no_profile); }
    { NativeConfig c = bare; CHECK(apply_server_selection(c, &lan, &cached, nullptr) == ConfigStatus::no_profile); }
    off.selected = "official:socom.cc";
    { NativeConfig c = bare; CHECK(apply_server_selection(c, &off, &cached, nullptr) == ConfigStatus::ok && c.profile.transport == ServerTransport::relay && session_supported(c.profile)); }   // I5: official relay by name.
    { NativeConfig c = bare; CHECK(apply_server_selection(c, &box, nullptr, nullptr) == ConfigStatus::ok && c.lan.server.port == 27400 && session_supported(c.profile)); }
}

void gating() {
    ServerProfile p;
    CHECK(validate_transport_profile(transport_profile(p)) == Status::ok && session_supported(p));
    p.transport = ServerTransport::relay; p.port_offset = 10000;
    const TransportProfile r = transport_profile(p);
    CHECK(r.relay && !r.direct_ipv4 && r.local_offset == 10000 && r.remote_offset == 10000);
    // I5: a relay session needs a host name (resolved per session) or an IPv4 literal the internet
    // policy accepts: private or public, never loopback, link-local, multicast or reserved.
    CHECK(validate_transport_profile(r) == Status::ok && !session_supported(p));          // No host.
    p.host = "relay.example.org"; CHECK(session_supported(p));                           // Host name.
    p.host = "203.0.113.7"; CHECK(session_supported(p));                                 // Public literal.
    p.host = "100.64.1.2"; CHECK(session_supported(p));                                  // CGNAT space.
    for (const char* bad : {"127.0.0.1", "0.0.0.0", "169.254.1.1", "224.0.0.1", "255.255.255.255", "240.1.2.3", "bad_host", "-x.example"}) {
        p.host = bad; CHECK(!session_supported(p));
    }
    p.host = "192.168.1.10"; CHECK(session_supported(p));
    p.relay_port = 0; CHECK(!session_supported(p)); p.relay_port = kDefaultRelayPort;
    p.pro_port = 0; CHECK(!session_supported(p)); p.pro_port = kDefaultProPort;
    p.port_offset = 0; CHECK(validate_transport_profile(transport_profile(p)) == Status::ok && session_supported(p));
    { TransportProfile skew = transport_profile(p); skew.remote_offset = 1; CHECK(validate_transport_profile(skew) == Status::unsupported_profile); }
    { TransportProfile both = transport_profile(p); both.direct_ipv4 = true; CHECK(validate_transport_profile(both) == Status::unsupported_profile); }
    p.host.clear(); p.port_offset = 10000;
    p.transport = ServerTransport::direct;
    CHECK(validate_transport_profile(transport_profile(p)) == Status::unsupported_profile && !session_supported(p));
    p.port_offset = 0; CHECK(validate_transport_profile(transport_profile(p)) == Status::ok && !session_supported(p));   // Still not LAN.
    CHECK(std::string(server_transport_name(ServerTransport::relay)) == "relay" && std::string(profile_source_name(ProfileSource::official)) == "official");
    CHECK(std::string(config_status_name(ConfigStatus::no_profile)) == "no_profile" && std::string(config_status_name(ConfigStatus::invalid_server_list)) == "invalid_server_list");
}

void suite() { hosts(); ppsspp_list(); profile_store(); round_trip_and_persistence(); selection(); gating(); }
} // namespace
int main() { return test::run("server_profile", suite); }

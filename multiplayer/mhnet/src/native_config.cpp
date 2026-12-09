#include "mhnet/native_config.hpp"
#include "mhnet/identity.hpp"
#include "json_subset.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <memory>
#include <utility>
#include <vector>

namespace mhnet::native {
namespace {
using Value = detail::JsonValue;
using detail::json_member;

const Value* member(const Value& object, std::string_view key) { return json_member(object, key); }

ConfigStatus address(const Value* v, Ipv4Address& out) {
    if (!v) return ConfigStatus::missing_field;
    if (v->kind != Value::Kind::string) return ConfigStatus::wrong_type;
    return parse_ipv4(v->text, out) == Status::ok ? ConfigStatus::ok : ConfigStatus::invalid_address;
}

std::string ipv4_text(const Ipv4Address& ip) {
    return std::to_string(ip[0]) + "." + std::to_string(ip[1]) + "." + std::to_string(ip[2]) + "." + std::to_string(ip[3]);
}

int hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
} // namespace

const char* config_status_name(ConfigStatus s) noexcept {
    switch (s) {
        case ConfigStatus::ok: return "ok"; case ConfigStatus::missing: return "missing";
        case ConfigStatus::io_error: return "io_error"; case ConfigStatus::too_large: return "too_large";
        case ConfigStatus::malformed: return "malformed"; case ConfigStatus::duplicate_key: return "duplicate_key";
        case ConfigStatus::unknown_key: return "unknown_key"; case ConfigStatus::missing_field: return "missing_field";
        case ConfigStatus::invalid_lobby_udp: return "invalid_lobby_udp";
        case ConfigStatus::wrong_type: return "wrong_type"; case ConfigStatus::unsupported_schema: return "unsupported_schema";
        case ConfigStatus::invalid_address: return "invalid_address"; case ConfigStatus::invalid_policy: return "invalid_policy";
        case ConfigStatus::invalid_mac: return "invalid_mac"; case ConfigStatus::invalid_nickname: return "invalid_nickname";
        case ConfigStatus::invalid_hall: return "invalid_hall"; case ConfigStatus::ambiguous_hall: return "ambiguous_hall";
        case ConfigStatus::invalid_profile: return "invalid_profile"; case ConfigStatus::unknown_profile: return "unknown_profile";
        case ConfigStatus::invalid_server_list: return "invalid_server_list"; case ConfigStatus::no_profile: return "no_profile";
    }
    return "unknown";
}

bool parse_virtual_mac(std::string_view text, MacAddress& out) noexcept {
    MacAddress m{};
    if (text.size() != 17) return false;
    for (std::size_t i = 0; i < 6; ++i) {
        const int hi = hex(text[i * 3]), lo = hex(text[i * 3 + 1]);
        if (hi < 0 || lo < 0 || (i < 5 && text[i * 3 + 2] != ':')) return false;
        m[i] = static_cast<std::uint8_t>(hi * 16 + lo);
    }
    // Unicast, nonzero and locally administered (never a real vendor address).
    if (!is_valid_unicast(m) || (m[0] & 0x02U) == 0) return false;
    out = m; return true;
}

bool native_custom_descriptor(std::uint32_t hall, RoomSelection& out) noexcept {
    if (hall == 0 || hall > kMaxCustomHall) return false;
    out = RoomSelection{kInitialProduct, RoomFamily::q, (hall & 0xBFFFFFFFU) % 24U};
    return true;
}

ConfigStatus parse_native_config(std::string_view text, NativeConfig& out) {
    if (text.size() > kMaxConfigBytes) return ConfigStatus::too_large;
    Value root; detail::JsonReader parser(text, detail::JsonMode{});
    auto st = parser.document(root); if (st != ConfigStatus::ok) return st;
    // Required: schema, server. Everything else has a default (automatic network configuration):
    // port 27312, local = route to the server (resolved per session), peers = PRO membership,
    // mac = persistent per installation (filled by the loader), nickname "MHNet", hall 24000.
    // I1: schema 2 is schema 1 with "server" optional. Without it there is no legacy LAN profile,
    // and the server comes from the selected profile (servers.json, server_profile.hpp).
    static constexpr std::string_view kKeys[] = {"schema"};
    static constexpr std::string_view kOptional[] = {"server", "port", "local", "peers", "mac", "nickname", "halls",
        "lobby_udp", "lobby_capture", "lobby_receive_fidelity", "lobby_send_fidelity", "hunter_diagnostic", "questnet"};
    for (const auto& m : root.members) {
        if (std::find(std::begin(kKeys), std::end(kKeys), m.first) == std::end(kKeys) &&
            std::find(std::begin(kOptional), std::end(kOptional), m.first) == std::end(kOptional)) return ConfigStatus::unknown_key;
    }
    for (const auto key : kKeys) if (!member(root, key)) return ConfigStatus::missing_field;

    const Value* schema = member(root, "schema");
    const bool has_server = member(root, "server") != nullptr;
    // Without "server", only schema 2 continues; every other case keeps schema 1's missing_field.
    if (!has_server && !(schema->kind == Value::Kind::number && schema->number == kConfigSchemaProfiles)) return ConfigStatus::missing_field;
    if (schema->kind != Value::Kind::number) return ConfigStatus::wrong_type;
    if (schema->number != kConfigSchema && schema->number != kConfigSchemaProfiles) return ConfigStatus::unsupported_schema;
    if (!has_server && (member(root, "port") || member(root, "local") || member(root, "peers"))) return ConfigStatus::missing_field;

    NativeConfig cfg;
    if (has_server) { st = address(member(root, "server"), cfg.lan.server.ipv4); if (st != ConfigStatus::ok) return st; }
    const auto is_auto = [](const Value* v) { return v && v->kind == Value::Kind::string && v->text == "auto"; };
    if (const Value* local = member(root, "local"); local && !is_auto(local)) {
        st = address(local, cfg.lan.local); if (st != ConfigStatus::ok) return st;
    }
    cfg.lan.server.port = kDefaultProPort;
    if (const Value* port = member(root, "port")) {
        if (port->kind != Value::Kind::number) return ConfigStatus::wrong_type;
        if (port->number == 0 || port->number > 65535) return ConfigStatus::invalid_address;
        cfg.lan.server.port = static_cast<std::uint16_t>(port->number);
    }
    if (const Value* peers = member(root, "peers")) {          // Optional explicit allowlist; [] = discovery.
        if (peers->kind != Value::Kind::array) return ConfigStatus::wrong_type;
        if (peers->items.size() > kMaxLanPeers) return ConfigStatus::invalid_policy;
        for (std::size_t i = 0; i < peers->items.size(); ++i) {
            st = address(&peers->items[i], cfg.lan.peers[i]); if (st != ConfigStatus::ok) return st;
        }
        cfg.lan.peer_count = peers->items.size();
    }
    if (has_server) {
        if (validate_lan_template(cfg.lan) != Status::ok) return ConfigStatus::invalid_policy;
        // The legacy LAN profile: exactly today's LAN behaviour (direct transport, offset 0).
        cfg.has_lan_server = true;
        cfg.profile = ServerProfile{};
        cfg.profile.id = kLegacyLanProfileId; cfg.profile.name = "LAN";
        cfg.profile.host = ipv4_text(cfg.lan.server.ipv4); cfg.profile.pro_port = cfg.lan.server.port;
    } else {
        cfg.lan.server.port = 0;                 // No LAN server; a profile must be selected.
        cfg.profile = ServerProfile{}; cfg.profile.id.clear();
    }

    if (const Value* mac = member(root, "mac"); mac && !is_auto(mac)) {
        if (mac->kind != Value::Kind::string) return ConfigStatus::wrong_type;
        if (!parse_virtual_mac(mac->text, cfg.mac)) return ConfigStatus::invalid_mac;
    } else cfg.mac_auto = true;

    cfg.nickname = kDefaultNickname;
    if (const Value* nick = member(root, "nickname")) {
        if (nick->kind != Value::Kind::string) return ConfigStatus::wrong_type;
        if (nick->text.empty() || nick->text.size() > kMaxConfigNickname) return ConfigStatus::invalid_nickname;
        for (const char ch : nick->text) {
            const auto b = static_cast<unsigned char>(ch); if (b < 0x20 || b > 0x7e) return ConfigStatus::invalid_nickname;
        }
        cfg.nickname = nick->text;
    }

    const Value* halls = member(root, "halls");
    if (!halls) {
        cfg.hall.hall = kDefaultHall; (void)native_custom_descriptor(kDefaultHall, cfg.hall.room);
        std::copy(std::begin(kDefaultGroup), std::begin(kDefaultGroup) + 8, cfg.hall.group.begin());
    } else {
        if (halls->kind != Value::Kind::object) return ConfigStatus::wrong_type;
        if (halls->members.size() != 1) return ConfigStatus::ambiguous_hall;     // Exactly one (experimental).
        const auto& entry = halls->members.front();
        if (entry.second.kind != Value::Kind::string) return ConfigStatus::wrong_type;
        const std::string& key = entry.first;
        if (key.empty() || key.size() > 9 || key[0] == '0') return ConfigStatus::invalid_hall;
        std::uint32_t hall = 0;
        for (const char ch : key) {
            if (ch < '0' || ch > '9') return ConfigStatus::invalid_hall;
            hall = hall * 10U + static_cast<std::uint32_t>(ch - '0');
        }
        RoomSelection derived{};
        if (!native_custom_descriptor(hall, derived)) return ConfigStatus::invalid_hall;
        const std::string& group = entry.second.text;
        if (group.size() != GroupName{}.size()) return ConfigStatus::invalid_hall;
        RoomSelection listed{};
        if (parse_room(kInitialProduct, reinterpret_cast<const std::uint8_t*>(group.data()), group.size(), listed) != Status::ok) return ConfigStatus::invalid_hall;
        // Explicit mapping must equal the game's own descriptor: Q family, index = hall % 24.
        if (listed.family != RoomFamily::q || listed.index != derived.index) return ConfigStatus::invalid_hall;
        cfg.hall.hall = hall; cfg.hall.room = listed;
        std::copy(group.begin(), group.end(), cfg.hall.group.begin());
    }

    cfg.lobby_udp = LobbyUdpMode::bidirectional;               // Default: normal multiplayer.
    if (const Value* mode = member(root, "lobby_udp")) {
        if (mode->kind != Value::Kind::string) return ConfigStatus::wrong_type;
        if (mode->text == "disabled") cfg.lobby_udp = LobbyUdpMode::disabled;
        else if (mode->text == "dry_run") cfg.lobby_udp = LobbyUdpMode::dry_run;
        else if (mode->text == "receive_only") cfg.lobby_udp = LobbyUdpMode::receive_only;
        else if (mode->text == "bidirectional") cfg.lobby_udp = LobbyUdpMode::bidirectional;
        else return ConfigStatus::invalid_lobby_udp;
    }
    if (const Value* capture = member(root, "lobby_capture")) {
        if (capture->kind != Value::Kind::literal || (capture->text != "true" && capture->text != "false")) return ConfigStatus::wrong_type;
        cfg.lobby_capture = capture->text == "true";
    }

    if (const Value* fidelity = member(root, "lobby_receive_fidelity")) {
        if (fidelity->kind != Value::Kind::literal || (fidelity->text != "true" && fidelity->text != "false")) return ConfigStatus::wrong_type;
        cfg.lobby_receive_fidelity = fidelity->text == "true";
    }
    if (const Value* f = member(root, "hunter_diagnostic")) {
        if (f->kind != Value::Kind::literal || (f->text != "true" && f->text != "false")) return ConfigStatus::wrong_type;
        cfg.hunter_diagnostic = f->text == "true";
    }
    if (const Value* f = member(root, "lobby_send_fidelity")) {
        if (f->kind != Value::Kind::literal || (f->text != "true" && f->text != "false")) return ConfigStatus::wrong_type;
        cfg.lobby_send_fidelity = f->text == "true";
    }
    cfg.questnet = cfg.lobby_udp == LobbyUdpMode::bidirectional;   // Default with bidirectional lobby.
    if (const Value* f = member(root, "questnet")) {
        if (f->kind != Value::Kind::literal || (f->text != "true" && f->text != "false")) return ConfigStatus::wrong_type;
        cfg.questnet = f->text == "true";
        if (cfg.questnet && cfg.lobby_udp != LobbyUdpMode::bidirectional) return ConfigStatus::invalid_lobby_udp;
    }
    out = std::move(cfg);
    return ConfigStatus::ok;
}

const char* lobby_udp_mode_name(LobbyUdpMode m) noexcept {
    switch (m) {
    case LobbyUdpMode::disabled: return "disabled"; case LobbyUdpMode::dry_run: return "dry_run";
    case LobbyUdpMode::receive_only: return "receive_only"; case LobbyUdpMode::bidirectional: return "bidirectional";
    }
    return "unknown";
}

ConfigStatus load_native_config(const char* path, NativeConfig& out) {
    if (!path) return ConfigStatus::missing;
    std::unique_ptr<std::FILE, int (*)(std::FILE*)> file(std::fopen(path, "rb"), &std::fclose);
    if (!file) return errno == ENOENT ? ConfigStatus::missing : ConfigStatus::io_error;
    std::string text(kMaxConfigBytes + 1, '\0');
    const std::size_t n = std::fread(&text[0], 1, text.size(), file.get());
    if (std::ferror(file.get())) return ConfigStatus::io_error;
    if (n > kMaxConfigBytes) return ConfigStatus::too_large;
    text.resize(n);
    return parse_native_config(text, out);
}
} // namespace mhnet::native

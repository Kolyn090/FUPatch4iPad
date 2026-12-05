#include "mhnet/native_config.hpp"
#include "mhnet/identity.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <memory>
#include <utility>
#include <vector>

namespace mhnet::native {
namespace {
// Minimal strict JSON subset: objects, arrays, ASCII strings, non-negative integers and the
// literals true/false/null. Depth-limited; duplicate keys rejected.
struct Value {
    enum class Kind : std::uint8_t { object, array, string, number, literal } kind{Kind::literal};
    std::vector<std::pair<std::string, Value>> members{};
    std::vector<Value> items{};
    std::string text{};
    std::uint64_t number{};
};

class Parser {
public:
    explicit Parser(std::string_view s) : s_(s) {}
    ConfigStatus document(Value& out) {
        skip();
        if (at_ >= s_.size() || s_[at_] != '{') return ConfigStatus::malformed;
        auto st = value(out, 0); if (st != ConfigStatus::ok) return st;
        skip();
        return at_ == s_.size() ? ConfigStatus::ok : ConfigStatus::malformed;
    }
private:
    static constexpr int kMaxDepth = 4;
    std::string_view s_; std::size_t at_{};
    void skip() { while (at_ < s_.size() && (s_[at_] == ' ' || s_[at_] == '\t' || s_[at_] == '\n' || s_[at_] == '\r')) ++at_; }
    bool eat(char c) { skip(); if (at_ < s_.size() && s_[at_] == c) { ++at_; return true; } return false; }
    ConfigStatus string(std::string& out) {
        if (at_ >= s_.size() || s_[at_] != '"') return ConfigStatus::malformed;
        ++at_; std::string r;
        while (at_ < s_.size()) {
            const auto c = static_cast<unsigned char>(s_[at_++]);
            if (c == '"') { out = std::move(r); return ConfigStatus::ok; }
            if (c == '\\') {
                if (at_ >= s_.size()) return ConfigStatus::malformed;
                const char e = s_[at_++];
                if (e == '"' || e == '\\' || e == '/') { r.push_back(e); continue; }
                return ConfigStatus::malformed;            // \u, \n, ... not accepted (ASCII only).
            }
            if (c < 0x20 || c > 0x7e) return ConfigStatus::malformed;
            r.push_back(static_cast<char>(c));
            if (r.size() > kMaxConfigBytes) return ConfigStatus::malformed;
        }
        return ConfigStatus::malformed;
    }
    ConfigStatus value(Value& out, int depth) {
        if (depth > kMaxDepth) return ConfigStatus::malformed;
        skip(); if (at_ >= s_.size()) return ConfigStatus::malformed;
        const char c = s_[at_];
        if (c == '{') {
            ++at_; out.kind = Value::Kind::object;
            if (eat('}')) return ConfigStatus::ok;
            for (;;) {
                skip(); std::string key; auto st = string(key); if (st != ConfigStatus::ok) return st;
                for (const auto& m : out.members) if (m.first == key) return ConfigStatus::duplicate_key;
                if (!eat(':')) return ConfigStatus::malformed;
                Value v; st = value(v, depth + 1); if (st != ConfigStatus::ok) return st;
                out.members.emplace_back(std::move(key), std::move(v));
                if (eat(',')) continue;
                return eat('}') ? ConfigStatus::ok : ConfigStatus::malformed;
            }
        }
        if (c == '[') {
            ++at_; out.kind = Value::Kind::array;
            if (eat(']')) return ConfigStatus::ok;
            for (;;) {
                Value v; auto st = value(v, depth + 1); if (st != ConfigStatus::ok) return st;
                out.items.push_back(std::move(v));
                if (eat(',')) continue;
                return eat(']') ? ConfigStatus::ok : ConfigStatus::malformed;
            }
        }
        if (c == '"') { out.kind = Value::Kind::string; return string(out.text); }
        if (c >= '0' && c <= '9') {
            const std::size_t begin = at_; std::uint64_t n = 0;
            while (at_ < s_.size() && s_[at_] >= '0' && s_[at_] <= '9') {
                if (at_ - begin >= 10) return ConfigStatus::malformed;
                n = n * 10U + static_cast<std::uint64_t>(s_[at_] - '0'); ++at_;
            }
            if (at_ - begin > 1 && s_[begin] == '0') return ConfigStatus::malformed;
            if (at_ < s_.size() && (s_[at_] == '.' || s_[at_] == 'e' || s_[at_] == 'E')) return ConfigStatus::malformed;
            out.kind = Value::Kind::number; out.number = n; return ConfigStatus::ok;
        }
        for (const char* lit : {"true", "false", "null"}) {
            const std::string_view l(lit);
            if (s_.substr(at_, l.size()) == l) { at_ += l.size(); out.kind = Value::Kind::literal; out.text = lit; return ConfigStatus::ok; }
        }
        return ConfigStatus::malformed;   // Signs, fractions, NaN, comments, BOM, ...
    }
};

const Value* member(const Value& object, std::string_view key) {
    for (const auto& m : object.members) if (m.first == key) return &m.second;
    return nullptr;
}

ConfigStatus address(const Value* v, Ipv4Address& out) {
    if (!v) return ConfigStatus::missing_field;
    if (v->kind != Value::Kind::string) return ConfigStatus::wrong_type;
    return parse_ipv4(v->text, out) == Status::ok ? ConfigStatus::ok : ConfigStatus::invalid_address;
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
    Value root; Parser parser(text);
    auto st = parser.document(root); if (st != ConfigStatus::ok) return st;
    // Required: schema, server. Everything else has a default (automatic network configuration):
    // port 27312, local = route to the server (resolved per session), peers = PRO membership,
    // mac = persistent per installation (filled by the loader), nickname "MHNet", hall 24000.
    static constexpr std::string_view kKeys[] = {"schema", "server"};
    static constexpr std::string_view kOptional[] = {"port", "local", "peers", "mac", "nickname", "halls",
        "lobby_udp", "lobby_capture", "lobby_receive_fidelity", "lobby_send_fidelity", "hunter_diagnostic", "questnet"};
    for (const auto& m : root.members) {
        if (std::find(std::begin(kKeys), std::end(kKeys), m.first) == std::end(kKeys) &&
            std::find(std::begin(kOptional), std::end(kOptional), m.first) == std::end(kOptional)) return ConfigStatus::unknown_key;
    }
    for (const auto key : kKeys) if (!member(root, key)) return ConfigStatus::missing_field;

    const Value* schema = member(root, "schema");
    if (schema->kind != Value::Kind::number) return ConfigStatus::wrong_type;
    if (schema->number != kConfigSchema) return ConfigStatus::unsupported_schema;

    NativeConfig cfg;
    st = address(member(root, "server"), cfg.lan.server.ipv4); if (st != ConfigStatus::ok) return st;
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
    if (validate_lan_template(cfg.lan) != Status::ok) return ConfigStatus::invalid_policy;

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

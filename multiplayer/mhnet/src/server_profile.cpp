#include "mhnet/server_profile.hpp"
#include "mhnet/internet_policy.hpp"
#include "mhnet/lan_policy.hpp"
#include "json_subset.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <memory>
#include <utility>
#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

namespace mhnet::native {
namespace {
using detail::JsonValue;
using detail::json_member;
constexpr detail::JsonMode kLenient{true, 8, kMaxServerListBytes};

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

bool valid_slug(std::string_view s) {
    if (s.empty() || s.size() > kMaxProfileSlug) return false;
    return std::all_of(s.begin(), s.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-'; });
}

// Display names: non-empty UTF-8 (already validated by the reader), no control characters.
bool valid_name(std::string_view s) {
    if (s.empty() || s.size() > kMaxProfileName) return false;
    return std::none_of(s.begin(), s.end(), [](char c) { const auto b = static_cast<unsigned char>(c); return b < 0x20 || b == 0x7f; });
}

ConfigStatus port_value(const JsonValue* v, std::uint16_t& out, bool allow_zero) {
    if (!v) return ConfigStatus::ok;                      // Keep the default.
    if (v->kind != JsonValue::Kind::number) return ConfigStatus::wrong_type;
    if (!v->integer || v->number > 65535 || (!allow_zero && v->number == 0)) return ConfigStatus::invalid_profile;
    out = static_cast<std::uint16_t>(v->number); return ConfigStatus::ok;
}

ConfigStatus read_file(const char* path, std::size_t limit, std::string& out) {
    if (!path) return ConfigStatus::missing;
    std::unique_ptr<std::FILE, int (*)(std::FILE*)> file(std::fopen(path, "rb"), &std::fclose);
    if (!file) return errno == ENOENT ? ConfigStatus::missing : ConfigStatus::io_error;
    std::string text(limit + 1, '\0');
    const std::size_t n = std::fread(&text[0], 1, text.size(), file.get());
    if (std::ferror(file.get())) return ConfigStatus::io_error;
    if (n > limit) return ConfigStatus::too_large;
    text.resize(n); out = std::move(text); return ConfigStatus::ok;
}

void json_string(std::string& out, std::string_view s) {
    out.push_back('"');
    for (const char c : s) {
        const auto b = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') { out.push_back('\\'); out.push_back(c); }
        else if (b < 0x20) { char buf[8]; std::snprintf(buf, sizeof buf, "\\u%04x", b); out += buf; }
        else out.push_back(c);                             // UTF-8 bytes pass through.
    }
    out.push_back('"');
}

const ServerProfile* find(const std::vector<ServerProfile>& v, std::string_view id) {
    for (const auto& p : v) if (p.id == id) return &p;
    return nullptr;
}
} // namespace

const char* server_transport_name(ServerTransport t) noexcept {
    switch (t) { case ServerTransport::lan: return "lan"; case ServerTransport::direct: return "direct"; case ServerTransport::relay: return "relay"; }
    return "unknown";
}
const char* profile_source_name(ProfileSource s) noexcept {
    switch (s) { case ProfileSource::legacy_lan: return "legacy_lan"; case ProfileSource::official: return "official"; case ProfileSource::custom: return "custom"; }
    return "unknown";
}
bool operator==(const ServerProfile& a, const ServerProfile& b) noexcept {
    return a.id == b.id && a.name == b.name && a.host == b.host && a.transport == b.transport && a.pro_port == b.pro_port &&
           a.relay_port == b.relay_port && a.port_offset == b.port_offset && a.source == b.source;
}

bool valid_server_host(std::string_view host) noexcept {
    if (host.empty() || host.size() > kMaxHostName) return false;
    if (std::all_of(host.begin(), host.end(), [](char c) { return (c >= '0' && c <= '9') || c == '.'; })) {
        Ipv4Address ip{}; return parse_ipv4(host, ip) == Status::ok;
    }
    std::size_t label = 0; char prev = '.';
    for (const char c : host) {
        if (c == '.') {
            if (label == 0 || prev == '-') return false;
            label = 0;
        } else {
            const bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
            if (!alnum && c != '-') return false;
            if (c == '-' && label == 0) return false;
            if (++label > 63) return false;
        }
        prev = c;
    }
    return label != 0 && prev != '-';                     // No empty last label (trailing dot).
}

std::string official_profile_id(std::string_view host) {
    std::string id = "official:"; for (const char c : host) id.push_back(lower(c)); return id;
}

ConfigStatus parse_ppsspp_server_list(std::string_view text, OfficialServerList& out) {
    if (text.size() > kMaxServerListBytes) return ConfigStatus::too_large;
    JsonValue root; detail::JsonReader reader(text, kLenient);
    if (const auto st = reader.document(root); st != ConfigStatus::ok) return st;
    const JsonValue* servers = json_member(root, "servers");
    if (!servers) return ConfigStatus::missing_field;
    if (servers->kind != JsonValue::Kind::array) return ConfigStatus::wrong_type;
    OfficialServerList list;
    for (const auto& e : servers->items) {
        const auto skip = [&list]() { ++list.skipped; };
        if (e.kind != JsonValue::Kind::object) { skip(); continue; }
        bool hidden = false;
        if (const JsonValue* h = json_member(e, "hidden"); h && (!detail::json_bool(*h, hidden))) { skip(); continue; }
        if (hidden) { skip(); continue; }
        const JsonValue* host = json_member(e, "host");
        if (!host || host->kind != JsonValue::Kind::string || !valid_server_host(host->text)) { skip(); continue; }
        ServerProfile p;
        p.source = ProfileSource::official; p.host = host->text; p.id = official_profile_id(host->text);
        p.name = host->text;
        if (const JsonValue* n = json_member(e, "name")) {
            if (n->kind != JsonValue::Kind::string || !valid_name(n->text)) { skip(); continue; }
            p.name = n->text;
        }
        p.transport = ServerTransport::direct;
        if (const JsonValue* m = json_member(e, "data_mode")) {
            if (m->kind != JsonValue::Kind::string) { skip(); continue; }
            if (m->text == kPpssppRelayDataMode) p.transport = ServerTransport::relay;
        }
        p.pro_port = kDefaultProPort; p.relay_port = kDefaultRelayPort; p.port_offset = kDefaultInternetOffset;
        if (find(list.servers, p.id) || list.servers.size() >= kMaxOfficialServers) { skip(); continue; }
        list.servers.push_back(std::move(p));
    }
    if (list.servers.empty()) return ConfigStatus::invalid_server_list;
    out = std::move(list);
    return ConfigStatus::ok;
}

ConfigStatus load_ppsspp_server_list(const char* path, OfficialServerList& out) {
    std::string text; const auto st = read_file(path, kMaxServerListBytes, text);
    return st == ConfigStatus::ok ? parse_ppsspp_server_list(text, out) : st;
}

ConfigStatus parse_profile_store(std::string_view text, ProfileStore& out) {
    if (text.size() > kMaxProfileStoreBytes) return ConfigStatus::too_large;
    JsonValue root; detail::JsonReader reader(text, detail::JsonMode{true, 4, kMaxProfileStoreBytes});
    if (const auto st = reader.document(root); st != ConfigStatus::ok) return st;
    for (const auto& m : root.members)
        if (m.first != "schema" && m.first != "selected" && m.first != "custom") return ConfigStatus::unknown_key;
    const JsonValue* schema = json_member(root, "schema");
    if (!schema) return ConfigStatus::missing_field;
    if (schema->kind != JsonValue::Kind::number) return ConfigStatus::wrong_type;
    if (!schema->integer || schema->number != kProfileStoreSchema) return ConfigStatus::unsupported_schema;
    ProfileStore store;
    if (const JsonValue* custom = json_member(root, "custom")) {
        if (custom->kind != JsonValue::Kind::array) return ConfigStatus::wrong_type;
        if (custom->items.size() > kMaxCustomProfiles) return ConfigStatus::invalid_profile;
        for (const auto& e : custom->items) {
            if (e.kind != JsonValue::Kind::object) return ConfigStatus::wrong_type;
            static constexpr std::string_view kFields[] = {"id", "name", "host", "transport", "pro_port", "relay_port", "port_offset"};
            for (const auto& m : e.members)
                if (std::find(std::begin(kFields), std::end(kFields), m.first) == std::end(kFields)) return ConfigStatus::unknown_key;
            const JsonValue* id = json_member(e, "id"); const JsonValue* host = json_member(e, "host");
            if (!id || !host) return ConfigStatus::missing_field;
            if (id->kind != JsonValue::Kind::string || host->kind != JsonValue::Kind::string) return ConfigStatus::wrong_type;
            if (!valid_slug(id->text) || !valid_server_host(host->text)) return ConfigStatus::invalid_profile;
            ServerProfile p;
            p.source = ProfileSource::custom; p.id = "custom:" + id->text; p.host = host->text; p.name = host->text;
            if (find(store.custom, p.id)) return ConfigStatus::invalid_profile;
            if (const JsonValue* n = json_member(e, "name")) {
                if (n->kind != JsonValue::Kind::string) return ConfigStatus::wrong_type;
                if (!valid_name(n->text)) return ConfigStatus::invalid_profile;
                p.name = n->text;
            }
            p.transport = ServerTransport::relay;
            if (const JsonValue* t = json_member(e, "transport")) {
                if (t->kind != JsonValue::Kind::string) return ConfigStatus::wrong_type;
                if (t->text == "lan") p.transport = ServerTransport::lan;
                else if (t->text == "direct") p.transport = ServerTransport::direct;
                else if (t->text == "relay") p.transport = ServerTransport::relay;
                else return ConfigStatus::invalid_profile;         // e.g. "relay_udp": ENet is deferred.
            }
            p.port_offset = p.transport == ServerTransport::lan ? 0 : kDefaultInternetOffset;
            ConfigStatus st = port_value(json_member(e, "pro_port"), p.pro_port, false); if (st != ConfigStatus::ok) return st;
            st = port_value(json_member(e, "relay_port"), p.relay_port, false); if (st != ConfigStatus::ok) return st;
            st = port_value(json_member(e, "port_offset"), p.port_offset, true); if (st != ConfigStatus::ok) return st;
            if (p.transport == ServerTransport::lan) {
                // Same rules as the legacy LAN server: LAN-policy IPv4 literal, offset 0 (the
                // direct LAN transport does not apply offsets).
                LanPolicy lan{}; if (parse_ipv4(p.host, lan.server.ipv4) != Status::ok) return ConfigStatus::invalid_profile;
                lan.server.port = p.pro_port;
                if (validate_lan_template(lan) != Status::ok || p.port_offset != 0) return ConfigStatus::invalid_profile;
            }
            store.custom.push_back(std::move(p));
        }
    }
    if (const JsonValue* sel = json_member(root, "selected")) {
        if (sel->kind != JsonValue::Kind::string) return ConfigStatus::wrong_type;
        const std::string& s = sel->text;
        if (s == kLegacyLanProfileId) store.selected = s;
        else if (s.rfind("custom:", 0) == 0) {
            if (!find(store.custom, s)) return ConfigStatus::unknown_profile;
            store.selected = s;
        } else if (s.rfind("official:", 0) == 0) {
            const std::string_view host = std::string_view(s).substr(9);
            if (!valid_server_host(host) || official_profile_id(host) != s) return ConfigStatus::invalid_profile;
            store.selected = s;
        } else return ConfigStatus::invalid_profile;
    }
    out = std::move(store);
    return ConfigStatus::ok;
}

std::string serialize_profile_store(const ProfileStore& store) {
    std::string o = "{\n  \"schema\": 1";
    if (!store.selected.empty()) { o += ",\n  \"selected\": "; json_string(o, store.selected); }
    o += ",\n  \"custom\": [";
    for (std::size_t i = 0; i < store.custom.size(); ++i) {
        const auto& p = store.custom[i];
        o += i ? ",\n    {" : "\n    {";
        o += "\"id\": "; json_string(o, p.id.rfind("custom:", 0) == 0 ? std::string_view(p.id).substr(7) : std::string_view(p.id));
        o += ", \"name\": "; json_string(o, p.name);
        o += ", \"host\": "; json_string(o, p.host);
        o += ", \"transport\": "; json_string(o, server_transport_name(p.transport));
        o += ", \"pro_port\": " + std::to_string(p.pro_port);
        o += ", \"relay_port\": " + std::to_string(p.relay_port);
        o += ", \"port_offset\": " + std::to_string(p.port_offset) + "}";
    }
    o += store.custom.empty() ? "]\n}\n" : "\n  ]\n}\n";
    return o;
}

ConfigStatus load_profile_store(const char* path, ProfileStore& out) {
    std::string text; const auto st = read_file(path, kMaxProfileStoreBytes, text);
    return st == ConfigStatus::ok ? parse_profile_store(text, out) : st;
}

ConfigStatus save_profile_store(const char* path, const ProfileStore& store) {
    if (!path) return ConfigStatus::io_error;
    const std::string text = serialize_profile_store(store);
    ProfileStore check;                                     // Never persist what cannot be read back.
    if (const auto st = parse_profile_store(text, check); st != ConfigStatus::ok) return st;
    if (!(check.selected == store.selected) || check.custom.size() != store.custom.size()) return ConfigStatus::invalid_profile;
    for (std::size_t i = 0; i < check.custom.size(); ++i) if (!(check.custom[i] == store.custom[i])) return ConfigStatus::invalid_profile;
    const std::string temp = std::string(path) + ".new";
    std::FILE* f = std::fopen(temp.c_str(), "wb");
    if (!f) return ConfigStatus::io_error;
    bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size() && std::fflush(f) == 0;
#if defined(__unix__) || defined(__APPLE__)
    ok = ok && ::fsync(::fileno(f)) == 0;
#endif
    ok = std::fclose(f) == 0 && ok;
    if (!ok || std::rename(temp.c_str(), path) != 0) { std::remove(temp.c_str()); return ConfigStatus::io_error; }
    return ConfigStatus::ok;
}

ConfigStatus apply_server_selection(NativeConfig& cfg, const ProfileStore* store,
                                    const OfficialServerList* cached, const OfficialServerList* bundled) {
    const std::string selected = store && !store->selected.empty() ? store->selected : std::string(kLegacyLanProfileId);
    NativeConfig next = cfg;
    if (selected == kLegacyLanProfileId) {
        if (!cfg.has_lan_server) return ConfigStatus::no_profile;     // Schema 2 without "server".
        // cfg.profile already describes the legacy LAN server (parse_native_config).
    } else if (selected.rfind("custom:", 0) == 0) {
        const ServerProfile* p = store ? find(store->custom, selected) : nullptr;
        if (!p) return ConfigStatus::unknown_profile;
        next.profile = *p;
        if (p->transport == ServerTransport::lan) {
            LanPolicy lan{};
            if (parse_ipv4(p->host, lan.server.ipv4) != Status::ok) return ConfigStatus::invalid_profile;
            lan.server.port = p->pro_port;                  // Local automatic, peers from PRO membership.
            if (validate_lan_template(lan) != Status::ok) return ConfigStatus::invalid_policy;
            next.lan = lan;
        }
    } else if (selected.rfind("official:", 0) == 0) {
        const ServerProfile* p = cached ? find(cached->servers, selected) : nullptr;
        if (!p && bundled) p = find(bundled->servers, selected);
        if (!p) return ConfigStatus::unknown_profile;
        next.profile = *p;
    } else {
        return ConfigStatus::invalid_profile;
    }
    cfg = std::move(next);
    return ConfigStatus::ok;
}

TransportProfile transport_profile(const ServerProfile& p) noexcept {
    TransportProfile t{};
    switch (p.transport) {
    case ServerTransport::lan: break;                                   // Direct IPv4, offset 0.
    case ServerTransport::direct: t.local_offset = t.remote_offset = p.port_offset; break;
    case ServerTransport::relay: t.direct_ipv4 = false; t.relay = true; t.local_offset = t.remote_offset = p.port_offset; break;
    }
    return t;
}

bool session_supported(const ServerProfile& p) noexcept {
    if (validate_transport_profile(transport_profile(p)) != Status::ok) return false;
    if (p.transport == ServerTransport::lan) return true;
    // I4/I5: the TCP relay under the internet address policy. The host is a host name (resolved by
    // the owner for each session) or an IPv4 literal the policy accepts (private or public). The
    // direct internet transport is not implemented and stays refused (a direct profile with offset
    // 0 still differs from LAN): there is no silent substitution of another transport.
    if (p.transport == ServerTransport::relay) {
        if (p.pro_port == 0 || p.relay_port == 0 || !valid_server_host(p.host)) return false;
        Ipv4Address host{};
        return parse_ipv4(p.host, host) != Status::ok || internet_server_address(host);
    }
    return false;
}
} // namespace mhnet::native

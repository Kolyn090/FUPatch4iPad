#pragma once
// Stage 4C.2.1 native adapter configuration: Documents/MHNetConfig/mhnet.json (schema 1).
// Strict and all-or-nothing: any problem leaves the output untouched and the caller selects
// original pass-through behaviour. No DNS. Only "schema" and "server" are required; omitted (or
// "auto") values take automatic defaults: local address per session from the route to the server,
// peers from PRO membership, a persistent per-installation virtual MAC (filled by the loader).
#include "mhnet/lan_policy.hpp"
#include "mhnet/room.hpp"
#include <cstdint>
#include <string>
#include <string_view>

namespace mhnet::native {
inline constexpr std::size_t kMaxConfigBytes = 4096;
inline constexpr std::uint64_t kConfigSchema = 1;
// I1: schema 2 = schema 1 with "server" optional (the server then comes from the selected profile).
inline constexpr std::uint64_t kConfigSchemaProfiles = 2;
inline constexpr std::uint32_t kMaxCustomHall = 999999999; // Game's Play with Friends range.
inline constexpr std::size_t kMaxConfigNickname = 32;
inline constexpr std::uint16_t kDefaultProPort = 27312;
inline constexpr char kDefaultNickname[] = "MHNet";
inline constexpr std::uint32_t kDefaultHall = 24000;            // Q index 24000 % 24 = 0.
inline constexpr char kDefaultGroup[] = "MHP2Q000";
// I1 server profiles (see server_profile.hpp).
inline constexpr std::uint16_t kDefaultRelayPort = 27313;        // aemu_postoffice (AEMU_POSTOFFICE_PORT).
inline constexpr std::uint16_t kDefaultInternetOffset = 10000;   // PPSSPP's default iPortOffset.
inline constexpr char kLegacyLanProfileId[] = "lan";

enum class ConfigStatus : std::uint8_t {
    ok, missing, io_error, too_large, malformed, duplicate_key, unknown_key, missing_field,
    wrong_type, unsupported_schema, invalid_address, invalid_policy, invalid_mac,
    invalid_nickname, invalid_hall, ambiguous_hall, invalid_lobby_udp,
    // I1 server profiles (appended: earlier numeric values are logged and stay unchanged).
    invalid_profile, unknown_profile, invalid_server_list, no_profile,
};
const char* config_status_name(ConfigStatus status) noexcept;

struct HallMapping {
    std::uint32_t hall{};      // Play with Friends number, 1..999,999,999.
    GroupName group{};         // Exact 8-byte PRO group, e.g. MHP2Q000.
    RoomSelection room{};      // MHNet room for that group.
};
// Stage 4C.3 optional lobby UDP mode (`"lobby_udp"`). Absent = disabled = 4C.2 behaviour. These are
// the architectural modes; runtime diagnostics and queue setup gate experimental activation. An unknown value refuses the whole configuration (never a transmission).
enum class LobbyUdpMode : std::uint8_t { disabled, dry_run, receive_only, bidirectional };
const char* lobby_udp_mode_name(LobbyUdpMode mode) noexcept;

// I1 server profile model. Configuration only: no transport, UI or networking code depends on
// anything here except the effective values a session copies at its start.
//   lan    - today's direct LAN transport: private IPv4 literal, LanPolicy, offset 0.
//   direct - PPSSPP P2P over the internet (port offset applies). Modelled, not implemented.
//   relay  - aemu_postoffice relay over TCP (PRO port + relay port). Modelled, not implemented.
enum class ServerTransport : std::uint8_t { lan, direct, relay };
enum class ProfileSource : std::uint8_t { legacy_lan, official, custom };
const char* server_transport_name(ServerTransport transport) noexcept;
const char* profile_source_name(ProfileSource source) noexcept;

struct ServerProfile {
    std::string id{};               // "lan", "official:<host>" or "custom:<slug>".
    std::string name{};             // Display name (UTF-8), for the future selector only.
    std::string host{};             // Host name or IPv4 literal (lan: IPv4 literal only). Never resolved here.
    ServerTransport transport{ServerTransport::lan};
    std::uint16_t pro_port{kDefaultProPort};
    std::uint16_t relay_port{kDefaultRelayPort};   // Used by the relay transport only.
    std::uint16_t port_offset{0};                   // Added to PSP ports (PPSSPP offset_port_simple).
    ProfileSource source{ProfileSource::legacy_lan};
};
bool operator==(const ServerProfile& a, const ServerProfile& b) noexcept;

struct NativeConfig {
    LanPolicy lan{};           // server endpoint; local 0.0.0.0 = automatic (resolved per session);
                               // peer_count 0 = admit peers from PRO membership (no allowlist).
    MacAddress mac{};          // Locally administered unicast virtual MAC.
    bool mac_auto{};           // "mac" omitted/"auto": the loader assigns the persistent installation MAC.
    std::string nickname{};    // Printable ASCII, 1..32 bytes, PRO nickname.
    HallMapping hall{};        // Exactly one explicit custom hall (experimental).
    LobbyUdpMode lobby_udp{LobbyUdpMode::disabled};   // Optional "lobby_udp".
    bool hunter_diagnostic{}; // Bounded game loader/binding/deletion observation, default off.
    bool lobby_send_fidelity{}; // One-shot outgoing evidence, default off.
    bool lobby_receive_fidelity{}; // Optional, one-shot receive evidence; default off.
    bool lobby_capture{};      // Optional "lobby_capture": explicit opt-in raw capture (bounded, local).
    // Stage 4D.2C optional "questnet": QuestNet gameplay transport (PTP + PDP 20001, verified record
    // subset only). Default off; valid only with lobby_udp "bidirectional".
    bool questnet{};
    // I1: the effective server profile for every session started with this configuration. Each
    // session copies the whole configuration at its start, so a profile never changes during a
    // session. `has_lan_server` is false only for a schema 2 file without "server".
    bool has_lan_server{};
    ServerProfile profile{};
};

// The game's own retained-descriptor formula on the standard (Q) task path, CONFIRMED in
// Stage 4C.1C: MHP2Q0 + (group & 0xBFFFFFFF) % 24. Returns false for values outside the custom
// hall range (rank keys 1,000,000,000..3 and bit-30 alternate values are refused).
bool native_custom_descriptor(std::uint32_t hall, RoomSelection& out) noexcept;

// Locally administered, unicast, nonzero "xx:xx:xx:xx:xx:xx".
bool parse_virtual_mac(std::string_view text, MacAddress& out) noexcept;
ConfigStatus parse_native_config(std::string_view text, NativeConfig& out);
// Reads at most kMaxConfigBytes + 1 bytes from `path`; missing file -> ConfigStatus::missing.
ConfigStatus load_native_config(const char* path, NativeConfig& out);
} // namespace mhnet::native

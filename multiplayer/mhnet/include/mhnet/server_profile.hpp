#pragma once
// I1 server-profile configuration (INTERNET_MULTIPLAYER_INVESTIGATION.md §11, §12 I1, §14).
//
// Three independent files in <documents>/MHNetConfig, all separate from the game saves:
//   mhnet.json            - game and diagnostic settings, plus the legacy LAN server (schema 1/2).
//   servers.json          - MHNet's profile store: the selected profile id and the user's custom
//                           profiles. Written atomically; the future selector UI is its only writer.
//   official-servers.json - cached copy of PPSSPP's official server list (PPSSPP schema), fetched
//                           later by the selector (I8). A list bundled with the app is the fallback.
//
// Selection precedence: no store, or selected "lan" -> the legacy LAN profile from mhnet.json
// (exactly today's behaviour); "custom:<slug>" -> the store's custom profile; "official:<host>" ->
// the cached list, else the bundled list. Every function is all-or-nothing: on failure the output
// is untouched. Nothing here resolves names, opens sockets or knows about UIKit.
#include "mhnet/native_config.hpp"
#include "mhnet/transport_types.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace mhnet::native {
inline constexpr std::uint64_t kProfileStoreSchema = 1;
inline constexpr std::size_t kMaxProfileStoreBytes = 64 * 1024;
inline constexpr std::size_t kMaxServerListBytes = 256 * 1024;
inline constexpr std::size_t kMaxCustomProfiles = 32;
inline constexpr std::size_t kMaxOfficialServers = 128;
inline constexpr std::size_t kMaxProfileSlug = 32;
inline constexpr std::size_t kMaxProfileName = 128;
inline constexpr std::size_t kMaxHostName = 253;
inline constexpr char kPpssppRelayDataMode[] = "AemuPostoffice";

struct ProfileStore {
    std::string selected{};                     // Empty = no selection = legacy LAN profile.
    std::vector<ServerProfile> custom{};        // source custom, ids "custom:<slug>", unique.
};
struct OfficialServerList {
    std::vector<ServerProfile> servers{};       // source official, in list order, unique ids.
    std::size_t skipped{};                      // Hidden, invalid, duplicate or excess entries.
};

// Host name (RFC 1123 labels: letters, digits, '-', 1..63 bytes each, no leading/trailing '-',
// at most 253 bytes, an optional single trailing dot is refused) or a strict IPv4 literal. A
// name made only of digits and dots must be a valid IPv4 literal. IPv6 literals are not accepted
// yet (the PPSSPP list and the PRO protocol use names and IPv4).
bool valid_server_host(std::string_view host) noexcept;
// "official:" + ASCII-lowercased host.
std::string official_profile_id(std::string_view host);

// PPSSPP's server list: {"servers":[{"name","host","data_mode","hidden",...},...]} (PPSSPP
// Core/HLE/sceNetAdhoc.cpp AdhocServerListEntry). Unknown members are ignored. data_mode
// "AemuPostoffice" -> relay; anything else or absent -> direct (PPSSPP's Auto rule). Defaults:
// PRO 27312, relay 27313, offset 10000. A list with no usable entry is invalid_server_list.
ConfigStatus parse_ppsspp_server_list(std::string_view text, OfficialServerList& out);
ConfigStatus load_ppsspp_server_list(const char* path, OfficialServerList& out);

// MHNet profile store, schema 1:
// {"schema":1,"selected":"custom:home","custom":[{"id":"home","name":"Home","host":"example.org",
//   "transport":"relay","pro_port":27312,"relay_port":27313,"port_offset":10000}]}
// Only "schema" is required. Custom defaults: transport relay, ports 27312/27313, offset 10000
// (0 for lan). transport "lan" needs a LAN-policy IPv4 literal. A selected "custom:" id must exist
// in the store; "lan" and "official:" ids are checked by apply_server_selection.
ConfigStatus parse_profile_store(std::string_view text, ProfileStore& out);
std::string serialize_profile_store(const ProfileStore& store);   // Canonical, parseable form.
ConfigStatus load_profile_store(const char* path, ProfileStore& out);   // Absent -> missing.
// Writes `<path>.new`, flushes it to storage and renames it over `path`: a reader sees either the
// old or the new store, never a partial one. Refuses a store that would not parse back.
ConfigStatus save_profile_store(const char* path, const ProfileStore& store);

// Applies the selection to a parsed mhnet.json configuration. `store`, `cached` and `bundled` may
// each be null. Sets cfg.profile; a custom "lan" profile also replaces cfg.lan (automatic local
// address, peers from PRO membership). relay/direct profiles leave cfg.lan alone: a relay session
// uses the internet policy instead (I5), and direct profiles are refused (session_supported).
ConfigStatus apply_server_selection(NativeConfig& cfg, const ProfileStore* store,
                                    const OfficialServerList* cached, const OfficialServerList* bundled);

// The transport requirements a profile implies, for the existing validate_transport_profile gate:
// lan -> direct IPv4 with offset 0; direct -> direct with the offset on both sides (refused: not
// implemented); relay -> relay with the offset. session_supported: lan, and relay profiles whose
// host is a name or an internet_server_address literal (I5).
TransportProfile transport_profile(const ServerProfile& profile) noexcept;
bool session_supported(const ServerProfile& profile) noexcept;
} // namespace mhnet::native

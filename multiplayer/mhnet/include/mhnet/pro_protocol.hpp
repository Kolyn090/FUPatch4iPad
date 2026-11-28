#pragma once

#include "mhnet/types.hpp"

#include <string_view>
#include <variant>

namespace mhnet {
using ProBytes = std::vector<std::uint8_t>;
struct ProInput { const std::uint8_t* data{}; std::size_t size{}; };
enum class ProCommand : std::uint8_t { ping = 0, disconnect = 3, scan = 4 };

struct ProPeerConnect { PeerConfig peer{}; }; // Wire metadata, not yet admitted to registry.
struct ProPeerDisconnect { Ipv4Address ipv4{}; };
struct ProScanResult { GroupName group{}; MacAddress bssid{}; };
struct ProScanComplete {};
struct ProConnectBssid { MacAddress bssid{}; };
struct ProChat { std::string message{}; std::string nickname{}; };
using ProServerRecord = std::variant<ProScanComplete, ProPeerConnect, ProPeerDisconnect,
                                   ProScanResult, ProConnectBssid, ProChat>;

inline constexpr std::size_t kMaxProRecordBytes = 193;
inline constexpr std::size_t kMaxProFeedBytes = 4096;
inline constexpr std::size_t kMaxProRecordsPerFeed = 64;
struct ProParseResult { Status status{Status::ok}; std::size_t offset{}; std::size_t records{}; };

Status encode_pro_command(ProCommand command, ProBytes& out) noexcept;
Status encode_pro_login(const MacAddress& mac, std::string_view nickname,
                         const ProductIdentifier& product, ProBytes& out) noexcept;
Status encode_pro_connect(const RoomSelection& room, ProBytes& out) noexcept;
Status encode_pro_chat(std::string_view message, ProBytes& out) noexcept;
std::size_t pro_server_record_size(std::uint8_t opcode) noexcept;
ProParseResult decode_pro_server_record(ProInput input, ProServerRecord& out) noexcept;

struct ProParserLimits {
    std::size_t feed_bytes{kMaxProFeedBytes};
    std::size_t events{kMaxProRecordsPerFeed};
};
// A failed feed publishes no events from that feed and poisons the parser until reset.
class ProServerParser {
public:
    explicit ProServerParser(ProParserLimits limits = {}) noexcept : limits_(limits) {}
    ProParseResult feed(ProInput input, std::vector<ProServerRecord>& out) noexcept;
    Status finish() noexcept;
    void reset() noexcept;
    std::size_t buffered_bytes() const noexcept { return buffered_; }
private:
    ProParseResult fail(Status status, std::size_t offset) noexcept;
    ProParserLimits limits_{};
    std::array<std::uint8_t, kMaxProRecordBytes> pending_{};
    std::size_t buffered_{};
    bool failed_{};
    bool finished_{};
};
} // namespace mhnet

#pragma once
// I2: independent aemu_postoffice relay packet codec (TCP mode), written from the verified wire
// contract in INTERNET_MULTIPLAYER_INVESTIGATION.md §14 (protocol target aemu_postoffice 5605688f,
// wire-identical to PPSSPP 1.20.4's 530fee54 for TCP). No upstream code is copied or linked.
//
// Pure byte handling: no sockets, server profiles, game state or PRO membership. Every length is
// validated before memory is touched or allocated; decoders hold at most one frame and become
// permanently failed after a protocol violation (the caller closes that relay session).
//
// Wire records (packed, all integers little-endian, MACs as 6 bytes plus 2 padding bytes):
//   init      24 bytes  i32 type | src_mac[6] pad[2] | u16 sport | dst_mac[6] pad[2] | u16 dport
//   pdp hdr   14 bytes  mac[6] pad[2] | u16 port | u32 size      then `size` payload bytes
//   ptp note  10 bytes  mac[6] pad[2] | u16 port   (listener notice, connect/accept acknowledgement)
//   ptp block  4 bytes  u32 size                     then `size` payload bytes
// Ports on the wire are relay ports: PSP port + group port offset (offset_port below).
#include "mhnet/types.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mhnet::relay {
inline constexpr std::uint16_t kRelayPort = 27313;          // AEMU_POSTOFFICE_PORT.
inline constexpr std::size_t kInitSize = 24;
inline constexpr std::size_t kPdpHeaderSize = 14;
inline constexpr std::size_t kPtpNoticeSize = 10;
inline constexpr std::size_t kPtpBlockHeaderSize = 4;
inline constexpr std::uint32_t kPdpBlockMax = 10 * 1024;    // AEMU_POSTOFFICE_PDP_BLOCK_MAX.
inline constexpr std::uint32_t kPtpBlockMax = 50 * 1024;    // AEMU_POSTOFFICE_PTP_BLOCK_MAX.

// Session kinds. pdp_unreliable (4) exists only on ENet sessions (deferred): it decodes, but the
// TCP encoder refuses it.
enum class InitType : std::int32_t { pdp = 0, ptp_listen = 1, ptp_connect = 2, ptp_accept = 3, pdp_unreliable = 4 };

enum class CodecStatus : std::uint8_t {
    ok,
    need_more,        // Incomplete input; nothing is lost, feed more bytes.
    invalid_type,     // Unknown init type.
    too_large,        // A size above the protocol maximum (fatal for a stream decoder).
    empty_block,      // A zero-length PTP block: never sent; skipped when received (contract §14.11).
    unsupported,      // Valid on the wire but not in TCP mode (pdp_unreliable).
    failed,           // The decoder already saw a protocol violation.
};
const char* codec_status_name(CodecStatus status) noexcept;

struct Init {
    InitType type{InitType::pdp};
    MacAddress src_mac{};
    std::uint16_t sport{};
    MacAddress dst_mac{};         // PTP connect/accept only; zero otherwise.
    std::uint16_t dport{};        // PTP connect/accept only; zero otherwise.
};
using InitBytes = std::array<std::uint8_t, kInitSize>;
using NoticeBytes = std::array<std::uint8_t, kPtpNoticeSize>;

struct Endpoint {                 // A relay address: MAC plus relay port (PSP port + offset).
    MacAddress mac{};
    std::uint16_t port{};
};
inline bool operator==(const Endpoint& a, const Endpoint& b) noexcept { return a.mac == b.mac && a.port == b.port; }

// PPSSPP offset_port_simple / reverse_port_simple: port 0 stays 0; a sum that wraps to 0 becomes
// 65535; the reverse is plain modular subtraction.
std::uint16_t offset_port(std::uint16_t psp_port, std::uint16_t offset) noexcept;
std::uint16_t reverse_port(std::uint16_t relay_port, std::uint16_t offset) noexcept;

// --- Fixed records. Encoders write zero padding and zero unused fields (pdp/listen dst). Decoders
// ignore padding (the reference client leaves it uninitialised on connect/accept).
CodecStatus encode_init(const Init& init, InitBytes& out) noexcept;
CodecStatus decode_init(const std::uint8_t* data, std::size_t size, Init& out) noexcept;
void encode_notice(const Endpoint& endpoint, NoticeBytes& out) noexcept;
CodecStatus decode_notice(const std::uint8_t* data, std::size_t size, Endpoint& out) noexcept;

// --- Data frames (append to `out`; on refusal `out` is unchanged).
// PDP: 0..kPdpBlockMax payload bytes (an empty datagram is legal). `to` is the destination.
CodecStatus encode_pdp(const Endpoint& to, const std::uint8_t* payload, std::size_t size, std::vector<std::uint8_t>& out);
// PTP: 1..kPtpBlockMax bytes per block; empty blocks are refused (never sent).
CodecStatus encode_ptp_block(const std::uint8_t* payload, std::size_t size, std::vector<std::uint8_t>& out);
// A PTP send of any length as consecutive blocks of at most kPtpBlockMax (none for size 0).
CodecStatus encode_ptp_stream(const std::uint8_t* payload, std::size_t size, std::vector<std::uint8_t>& out);

// --- Incremental decoders. feed() consumes bytes up to the end of at most one record and
// reports how many it used in `consumed`; call again with the rest. Returns ok when a record is
// complete (read it, then keep feeding), need_more when all input was used without completing
// one, or a fatal status, after which every call returns failed and consumes nothing.

// 10-byte records on a PTP listen socket (one notice per incoming connect) or the single
// acknowledgement on a connect/accept socket.
class NoticeDecoder {
public:
    CodecStatus feed(const std::uint8_t* data, std::size_t size, std::size_t& consumed) noexcept;
    const Endpoint& notice() const noexcept { return notice_; }
private:
    NoticeBytes buf_{}; std::size_t have_{}; Endpoint notice_{};
};

// PDP frames delivered by the relay: the header names the source. Sizes above kPdpBlockMax are
// fatal (the reference client closes the session); zero-size datagrams are delivered.
class PdpDecoder {
public:
    struct Frame { Endpoint from{}; std::vector<std::uint8_t> payload{}; };
    CodecStatus feed(const std::uint8_t* data, std::size_t size, std::size_t& consumed);
    Frame& frame() noexcept { return frame_; }
    bool failed() const noexcept { return failed_; }
private:
    std::array<std::uint8_t, kPdpHeaderSize> hdr_{}; std::size_t have_hdr_{};
    std::uint32_t want_{}; bool in_payload_{}, failed_{}; Frame frame_{};
};

// PTP blocks after the connect/accept acknowledgement. Sizes above kPtpBlockMax are fatal; a
// zero-size block is skipped and reported once as empty_block (not fatal), so peers whose older
// client emits empty blocks stay connected.
class PtpDecoder {
public:
    CodecStatus feed(const std::uint8_t* data, std::size_t size, std::size_t& consumed);
    std::vector<std::uint8_t>& block() noexcept { return block_; }
    bool failed() const noexcept { return failed_; }
    std::uint64_t empty_blocks() const noexcept { return empty_blocks_; }
private:
    std::array<std::uint8_t, kPtpBlockHeaderSize> hdr_{}; std::size_t have_hdr_{};
    std::uint32_t want_{}; bool in_payload_{}, failed_{}; std::uint64_t empty_blocks_{};
    std::vector<std::uint8_t> block_{};
};
} // namespace mhnet::relay

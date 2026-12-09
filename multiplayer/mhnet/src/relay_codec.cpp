#include "mhnet/relay_codec.hpp"

#include <algorithm>

namespace mhnet::relay {
namespace {
void put16(std::uint8_t* p, std::uint16_t v) noexcept { p[0] = static_cast<std::uint8_t>(v); p[1] = static_cast<std::uint8_t>(v >> 8); }
void put32(std::uint8_t* p, std::uint32_t v) noexcept {
    p[0] = static_cast<std::uint8_t>(v); p[1] = static_cast<std::uint8_t>(v >> 8);
    p[2] = static_cast<std::uint8_t>(v >> 16); p[3] = static_cast<std::uint8_t>(v >> 24);
}
std::uint16_t get16(const std::uint8_t* p) noexcept { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }
std::uint32_t get32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}
// MAC field: 6 bytes, then 2 padding bytes (written as zero, ignored when read).
void put_mac(std::uint8_t* p, const MacAddress& m) noexcept { std::copy(m.begin(), m.end(), p); p[6] = 0; p[7] = 0; }
MacAddress get_mac(const std::uint8_t* p) noexcept { MacAddress m{}; std::copy(p, p + 6, m.begin()); return m; }

// Copies up to `want - have` bytes into a fixed buffer; returns bytes taken.
template <std::size_t N>
std::size_t fill(std::array<std::uint8_t, N>& buf, std::size_t& have, std::size_t want, const std::uint8_t* data, std::size_t size) noexcept {
    const std::size_t take = std::min(want - have, size);
    std::copy(data, data + take, buf.begin() + static_cast<std::ptrdiff_t>(have));
    have += take; return take;
}
} // namespace

const char* codec_status_name(CodecStatus s) noexcept {
    switch (s) {
    case CodecStatus::ok: return "ok"; case CodecStatus::need_more: return "need_more";
    case CodecStatus::invalid_type: return "invalid_type"; case CodecStatus::too_large: return "too_large";
    case CodecStatus::empty_block: return "empty_block"; case CodecStatus::unsupported: return "unsupported";
    case CodecStatus::failed: return "failed";
    }
    return "unknown";
}

std::uint16_t offset_port(std::uint16_t port, std::uint16_t offset) noexcept {
    if (port == 0) return 0;
    const auto shifted = static_cast<std::uint16_t>(port + offset);
    return shifted == 0 ? 65535 : shifted;
}
std::uint16_t reverse_port(std::uint16_t port, std::uint16_t offset) noexcept { return static_cast<std::uint16_t>(port - offset); }

CodecStatus encode_init(const Init& init, InitBytes& out) noexcept {
    const bool pair = init.type == InitType::ptp_connect || init.type == InitType::ptp_accept;
    if (init.type == InitType::pdp_unreliable) return CodecStatus::unsupported;
    if (!pair && init.type != InitType::pdp && init.type != InitType::ptp_listen) return CodecStatus::invalid_type;
    InitBytes b{};
    put32(b.data(), static_cast<std::uint32_t>(init.type));
    put_mac(b.data() + 4, init.src_mac); put16(b.data() + 12, init.sport);
    put_mac(b.data() + 14, pair ? init.dst_mac : MacAddress{}); put16(b.data() + 22, pair ? init.dport : 0);
    out = b; return CodecStatus::ok;
}

CodecStatus decode_init(const std::uint8_t* d, std::size_t size, Init& out) noexcept {
    if (!d || size < kInitSize) return CodecStatus::need_more;
    const auto raw = static_cast<std::int32_t>(get32(d));
    if (raw < 0 || raw > 4) return CodecStatus::invalid_type;
    Init i; i.type = static_cast<InitType>(raw);
    i.src_mac = get_mac(d + 4); i.sport = get16(d + 12); i.dst_mac = get_mac(d + 14); i.dport = get16(d + 22);
    out = i; return CodecStatus::ok;
}

void encode_notice(const Endpoint& e, NoticeBytes& out) noexcept {
    NoticeBytes b{}; put_mac(b.data(), e.mac); put16(b.data() + 8, e.port); out = b;
}
CodecStatus decode_notice(const std::uint8_t* d, std::size_t size, Endpoint& out) noexcept {
    if (!d || size < kPtpNoticeSize) return CodecStatus::need_more;
    out = Endpoint{get_mac(d), get16(d + 8)}; return CodecStatus::ok;
}

CodecStatus encode_pdp(const Endpoint& to, const std::uint8_t* payload, std::size_t size, std::vector<std::uint8_t>& out) {
    if (size > kPdpBlockMax) return CodecStatus::too_large;
    if (size != 0 && !payload) return CodecStatus::too_large;
    std::uint8_t h[kPdpHeaderSize]{};
    put_mac(h, to.mac); put16(h + 8, to.port); put32(h + 10, static_cast<std::uint32_t>(size));
    out.reserve(out.size() + kPdpHeaderSize + size);          // May throw before any change.
    out.insert(out.end(), h, h + kPdpHeaderSize);
    if (size) out.insert(out.end(), payload, payload + size);
    return CodecStatus::ok;
}

CodecStatus encode_ptp_block(const std::uint8_t* payload, std::size_t size, std::vector<std::uint8_t>& out) {
    if (size == 0) return CodecStatus::empty_block;
    if (size > kPtpBlockMax || !payload) return CodecStatus::too_large;
    std::uint8_t h[kPtpBlockHeaderSize]{}; put32(h, static_cast<std::uint32_t>(size));
    out.reserve(out.size() + kPtpBlockHeaderSize + size);
    out.insert(out.end(), h, h + kPtpBlockHeaderSize);
    out.insert(out.end(), payload, payload + size);
    return CodecStatus::ok;
}

CodecStatus encode_ptp_stream(const std::uint8_t* payload, std::size_t size, std::vector<std::uint8_t>& out) {
    if (size == 0) return CodecStatus::ok;                      // Nothing to send; no empty block.
    if (!payload) return CodecStatus::too_large;
    const std::size_t blocks = (size + kPtpBlockMax - 1) / kPtpBlockMax;
    std::vector<std::uint8_t> staged;
    staged.reserve(size + blocks * kPtpBlockHeaderSize);
    for (std::size_t at = 0; at < size; at += kPtpBlockMax)
        (void)encode_ptp_block(payload + at, std::min<std::size_t>(kPtpBlockMax, size - at), staged);
    out.insert(out.end(), staged.begin(), staged.end());
    return CodecStatus::ok;
}

CodecStatus NoticeDecoder::feed(const std::uint8_t* data, std::size_t size, std::size_t& consumed) noexcept {
    consumed = 0;
    if (!data) size = 0;
    consumed = fill(buf_, have_, kPtpNoticeSize, data, size);
    if (have_ < kPtpNoticeSize) return CodecStatus::need_more;
    (void)decode_notice(buf_.data(), buf_.size(), notice_); have_ = 0;
    return CodecStatus::ok;
}

CodecStatus PdpDecoder::feed(const std::uint8_t* data, std::size_t size, std::size_t& consumed) {
    consumed = 0;
    if (failed_) return CodecStatus::failed;
    if (!data) size = 0;
    if (!in_payload_) {
        consumed += fill(hdr_, have_hdr_, kPdpHeaderSize, data, size);
        if (have_hdr_ < kPdpHeaderSize) return CodecStatus::need_more;
        want_ = get32(hdr_.data() + 10);
        if (want_ > kPdpBlockMax) { failed_ = true; return CodecStatus::too_large; }   // Checked before allocating.
        frame_.from = Endpoint{get_mac(hdr_.data()), get16(hdr_.data() + 8)};
        frame_.payload.clear(); frame_.payload.reserve(want_);
        in_payload_ = true; have_hdr_ = 0;
    }
    const std::size_t take = std::min<std::size_t>(want_ - frame_.payload.size(), size - consumed);
    frame_.payload.insert(frame_.payload.end(), data + consumed, data + consumed + take);
    consumed += take;
    if (frame_.payload.size() < want_) return CodecStatus::need_more;
    in_payload_ = false;
    return CodecStatus::ok;
}

CodecStatus PtpDecoder::feed(const std::uint8_t* data, std::size_t size, std::size_t& consumed) {
    consumed = 0;
    if (failed_) return CodecStatus::failed;
    if (!data) size = 0;
    if (!in_payload_) {
        consumed += fill(hdr_, have_hdr_, kPtpBlockHeaderSize, data, size);
        if (have_hdr_ < kPtpBlockHeaderSize) return CodecStatus::need_more;
        have_hdr_ = 0;
        want_ = get32(hdr_.data());
        if (want_ > kPtpBlockMax) { failed_ = true; return CodecStatus::too_large; }
        if (want_ == 0) { ++empty_blocks_; block_.clear(); return CodecStatus::empty_block; }   // Skipped, not fatal.
        block_.clear(); block_.reserve(want_);
        in_payload_ = true;
    }
    const std::size_t take = std::min<std::size_t>(want_ - block_.size(), size - consumed);
    block_.insert(block_.end(), data + consumed, data + consumed + take);
    consumed += take;
    if (block_.size() < want_) return CodecStatus::need_more;
    in_payload_ = false;
    return CodecStatus::ok;
}
} // namespace mhnet::relay

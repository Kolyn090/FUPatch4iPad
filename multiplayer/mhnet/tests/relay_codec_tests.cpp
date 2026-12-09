// I2 relay codec tests. Byte fixtures below are written by hand from the documented wire layout
// (INTERNET_MULTIPLAYER_INVESTIGATION.md §14: packed, little-endian, MAC + 2 pad bytes), not
// produced by the encoder, so encoder and decoder are each checked against an independent oracle.
#include "mhnet/relay_codec.hpp"
#include "test_support.hpp"

#include <cstring>
#include <vector>

using namespace mhnet;
using namespace mhnet::relay;

namespace {
using Bytes = std::vector<std::uint8_t>;
const MacAddress kMacA{0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0x01};
const MacAddress kMacB{0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC};

// PTP_CONNECT from A:30001 to B:30000 (relay ports after a 10000 offset of 20001/20000).
const Bytes kInitConnect{
    0x02, 0x00, 0x00, 0x00,                                  // i32 type = 2 (PTP_CONNECT)
    0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0x01, 0x00, 0x00,          // src mac + pad
    0x31, 0x75,                                              // sport 30001 = 0x7531
    0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0x00, 0x00,          // dst mac + pad
    0x30, 0x75};                                             // dport 30000 = 0x7530
// PDP init from A:10000 (PSP port 0 is never offset, but a bound PDP port is; 10000 here is the
// relay port). Destination fields must be zero.
const Bytes kInitPdp{
    0x00, 0x00, 0x00, 0x00, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0x01, 0x00, 0x00, 0x10, 0x27,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
// PDP frame to/from B:65535 carrying "MH" (size 2).
const Bytes kPdpFrame{
    0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0x00, 0x00,          // mac + pad
    0xFF, 0xFF,                                              // port 65535
    0x02, 0x00, 0x00, 0x00,                                  // u32 size 2
    0x4D, 0x48};                                             // "MH"
// Listener notice / ack naming A:513 (0x0201, distinguishes byte order).
const Bytes kNotice{0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0x01, 0x00, 0x00, 0x01, 0x02};
// PTP block of three bytes.
const Bytes kPtpBlock{0x03, 0x00, 0x00, 0x00, 0x01, 0x02, 0x03};

void ports() {
    CHECK(offset_port(0, 10000) == 0);              // Port 0 means "any" and is never shifted.
    CHECK(offset_port(10000, 10000) == 20000);
    CHECK(offset_port(20001, 10000) == 30001);
    CHECK(offset_port(55536, 10000) == 65535);      // Wraps to 0, which is reserved: 65535.
    CHECK(offset_port(60000, 10000) == 4464);       // Ordinary wrap.
    CHECK(offset_port(1, 0) == 1);
    CHECK(offset_port(65535, 1) == 65535);          // 65535+1 wraps to 0 -> 65535.
    CHECK(reverse_port(30001, 10000) == 20001);
    CHECK(reverse_port(4464, 10000) == 60000);
    CHECK(reverse_port(0, 10000) == 55536);         // Plain modular subtraction, no special case.
    CHECK(reverse_port(offset_port(20000, 10000), 10000) == 20000);
}

void init_records() {
    InitBytes out{};
    Init connect{InitType::ptp_connect, kMacA, 30001, kMacB, 30000};
    CHECK(encode_init(connect, out) == CodecStatus::ok);
    CHECK(Bytes(out.begin(), out.end()) == kInitConnect);

    // PDP and listen sessions carry no destination; stray values must not leak onto the wire.
    Init pdp{InitType::pdp, kMacA, 10000, kMacB, 777};
    CHECK(encode_init(pdp, out) == CodecStatus::ok);
    CHECK(Bytes(out.begin(), out.end()) == kInitPdp);
    Init listen{InitType::ptp_listen, kMacA, 10000, kMacB, 777};
    CHECK(encode_init(listen, out) == CodecStatus::ok);
    Bytes listen_bytes = kInitPdp; listen_bytes[0] = 0x01;
    CHECK(Bytes(out.begin(), out.end()) == listen_bytes);
    Init accept{InitType::ptp_accept, kMacA, 30001, kMacB, 30000};
    CHECK(encode_init(accept, out) == CodecStatus::ok);
    CHECK(out[0] == 0x03 && out[1] == 0 && out[2] == 0 && out[3] == 0);

    // ENet-only type is refused in TCP mode; unknown types are refused; output left untouched.
    InitBytes sentinel{}; sentinel.fill(0x5A);
    Init enet{InitType::pdp_unreliable, kMacA, 1, {}, 0};
    CHECK(encode_init(enet, sentinel) == CodecStatus::unsupported);
    Init bogus{static_cast<InitType>(9), kMacA, 1, {}, 0};
    CHECK(encode_init(bogus, sentinel) == CodecStatus::invalid_type);
    CHECK(sentinel[0] == 0x5A && sentinel[23] == 0x5A);

    Init in{};
    CHECK(decode_init(kInitConnect.data(), kInitConnect.size(), in) == CodecStatus::ok);
    CHECK(in.type == InitType::ptp_connect && in.src_mac == kMacA && in.sport == 30001 &&
          in.dst_mac == kMacB && in.dport == 30000);
    // Padding is ignored (the reference client sends uninitialised pad bytes on connect/accept).
    Bytes dirty = kInitConnect; dirty[10] = 0xEE; dirty[11] = 0x77; dirty[20] = 0x99; dirty[21] = 0x01;
    Init dirty_in{};
    CHECK(decode_init(dirty.data(), dirty.size(), dirty_in) == CodecStatus::ok);
    CHECK(dirty_in.src_mac == kMacA && dirty_in.dst_mac == kMacB && dirty_in.sport == 30001);
    CHECK(decode_init(kInitConnect.data(), 23, in) == CodecStatus::need_more);
    CHECK(decode_init(nullptr, 24, in) == CodecStatus::need_more);
    Bytes enet_init = kInitPdp; enet_init[0] = 0x04;
    CHECK(decode_init(enet_init.data(), enet_init.size(), in) == CodecStatus::ok && in.type == InitType::pdp_unreliable);
    Bytes neg = kInitPdp; neg[0] = 0xFF; neg[1] = 0xFF; neg[2] = 0xFF; neg[3] = 0xFF;   // -1
    CHECK(decode_init(neg.data(), neg.size(), in) == CodecStatus::invalid_type);
    Bytes big = kInitPdp; big[0] = 0x05;
    CHECK(decode_init(big.data(), big.size(), in) == CodecStatus::invalid_type);
    Bytes high = kInitPdp; high[0] = 0x00; high[3] = 0x01;   // 0x01000000: type lives in all 4 bytes.
    CHECK(decode_init(high.data(), high.size(), in) == CodecStatus::invalid_type);
}

void notices() {
    NoticeBytes out{};
    encode_notice(Endpoint{kMacA, 513}, out);
    CHECK(Bytes(out.begin(), out.end()) == kNotice);
    Endpoint e{};
    CHECK(decode_notice(kNotice.data(), kNotice.size(), e) == CodecStatus::ok);
    CHECK(e.mac == kMacA && e.port == 513);
    CHECK(decode_notice(kNotice.data(), 9, e) == CodecStatus::need_more);

    // Two notices split at awkward points: byte-at-a-time, then both at once.
    Bytes two = kNotice; Bytes second{0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0xFF, 0xFF, 0x30, 0x75};
    two.insert(two.end(), second.begin(), second.end());
    NoticeDecoder d; std::size_t used{}; int got = 0;
    for (std::size_t i = 0; i < two.size(); ++i) {
        const auto s = d.feed(&two[i], 1, used);
        CHECK(used == 1);
        if (s == CodecStatus::ok) {
            ++got;
            if (got == 1) CHECK(d.notice() == (Endpoint{kMacA, 513}));
            if (got == 2) CHECK(d.notice() == (Endpoint{kMacB, 30000}));   // Garbage pad ignored.
        } else CHECK(s == CodecStatus::need_more);
    }
    CHECK(got == 2);
    NoticeDecoder whole;
    CHECK(whole.feed(two.data(), two.size(), used) == CodecStatus::ok && used == 10);
    CHECK(whole.feed(two.data() + 10, two.size() - 10, used) == CodecStatus::ok && used == 10);
    CHECK(whole.feed(two.data(), 0, used) == CodecStatus::need_more && used == 0);
}

void pdp_encode() {
    Bytes out{0xEE};                                          // Appends after existing bytes.
    CHECK(encode_pdp(Endpoint{kMacB, 65535}, kPdpFrame.data() + 14, 2, out) == CodecStatus::ok);
    CHECK(out.size() == 1 + kPdpFrame.size());
    CHECK(Bytes(out.begin() + 1, out.end()) == kPdpFrame);

    Bytes empty;                                              // A zero-length datagram is legal.
    CHECK(encode_pdp(Endpoint{kMacB, 1}, nullptr, 0, empty) == CodecStatus::ok);
    CHECK((empty == Bytes{0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0, 0, 0x01, 0x00, 0, 0, 0, 0}));

    Bytes max_payload(kPdpBlockMax, 0x42), at_max;
    CHECK(encode_pdp(Endpoint{kMacB, 1}, max_payload.data(), max_payload.size(), at_max) == CodecStatus::ok);
    CHECK(at_max.size() == kPdpHeaderSize + kPdpBlockMax);
    CHECK(at_max[10] == 0x00 && at_max[11] == 0x28 && at_max[12] == 0 && at_max[13] == 0);   // 10240 = 0x2800.

    Bytes refused{0x01};
    Bytes over(kPdpBlockMax + 1, 0);
    CHECK(encode_pdp(Endpoint{kMacB, 1}, over.data(), over.size(), refused) == CodecStatus::too_large);
    CHECK(encode_pdp(Endpoint{kMacB, 1}, nullptr, 5, refused) == CodecStatus::too_large);
    CHECK(refused == Bytes{0x01});
}

void pdp_decode() {
    PdpDecoder d; std::size_t used{};
    CHECK(d.feed(kPdpFrame.data(), kPdpFrame.size(), used) == CodecStatus::ok);
    CHECK(used == kPdpFrame.size());
    CHECK(d.frame().from == (Endpoint{kMacB, 65535}));
    CHECK((d.frame().payload == Bytes{0x4D, 0x48}));

    // Byte at a time, including a split inside the size field.
    PdpDecoder slow; int frames = 0;
    for (std::size_t i = 0; i < kPdpFrame.size(); ++i) {
        const auto s = slow.feed(&kPdpFrame[i], 1, used);
        CHECK(used == 1);
        if (s == CodecStatus::ok) ++frames; else CHECK(s == CodecStatus::need_more);
    }
    CHECK(frames == 1 && slow.frame().payload.size() == 2);

    // Three consecutive frames in one buffer: data, empty datagram, data. One frame per feed.
    Bytes stream = kPdpFrame;
    const Bytes empty{0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0x01, 0x7F, 0x7F, 0x34, 0x12, 0, 0, 0, 0};   // Dirty pad.
    stream.insert(stream.end(), empty.begin(), empty.end());
    stream.insert(stream.end(), kPdpFrame.begin(), kPdpFrame.end());
    PdpDecoder multi; std::size_t at = 0; std::vector<PdpDecoder::Frame> seen;
    while (at < stream.size()) {
        const auto s = multi.feed(stream.data() + at, stream.size() - at, used);
        at += used;
        if (s == CodecStatus::ok) seen.push_back(multi.frame()); else CHECK(s == CodecStatus::need_more);
    }
    CHECK(seen.size() == 3);
    CHECK(seen[1].from == (Endpoint{kMacA, 0x1234}) && seen[1].payload.empty());
    CHECK(seen[2].payload == seen[0].payload);

    // Exactly the maximum is accepted.
    Bytes max_hdr{0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0, 0, 1, 0, 0x00, 0x28, 0x00, 0x00};
    Bytes max_frame = max_hdr; max_frame.resize(max_hdr.size() + kPdpBlockMax, 0x33);
    PdpDecoder maxd;
    CHECK(maxd.feed(max_frame.data(), max_frame.size(), used) == CodecStatus::ok && used == max_frame.size());
    CHECK(maxd.frame().payload.size() == kPdpBlockMax);

    // One over the maximum is fatal as soon as the header completes, with no payload consumed,
    // and the decoder stays failed.
    Bytes over{0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0, 0, 1, 0, 0x01, 0x28, 0x00, 0x00, 0x99, 0x99};
    PdpDecoder bad;
    CHECK(bad.feed(over.data(), over.size(), used) == CodecStatus::too_large);
    CHECK(used == kPdpHeaderSize && bad.failed());
    CHECK(bad.feed(kPdpFrame.data(), kPdpFrame.size(), used) == CodecStatus::failed && used == 0);
    // A hostile 4 GiB length is rejected without allocating.
    Bytes huge{0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0, 0, 1, 0, 0xFF, 0xFF, 0xFF, 0xFF};
    PdpDecoder hostile;
    CHECK(hostile.feed(huge.data(), huge.size(), used) == CodecStatus::too_large);
    CHECK(hostile.frame().payload.capacity() == 0);
    // Truncated input simply waits.
    PdpDecoder part;
    CHECK(part.feed(kPdpFrame.data(), 13, used) == CodecStatus::need_more && used == 13);
    CHECK(part.feed(kPdpFrame.data() + 13, 2, used) == CodecStatus::need_more && used == 2);
    CHECK(part.feed(nullptr, 5, used) == CodecStatus::need_more && used == 0);
    CHECK(part.feed(kPdpFrame.data() + 15, 1, used) == CodecStatus::ok && used == 1);
}

void ptp_encode() {
    Bytes out;
    CHECK(encode_ptp_block(kPtpBlock.data() + 4, 3, out) == CodecStatus::ok);
    CHECK(out == kPtpBlock);
    Bytes untouched{0x07};
    CHECK(encode_ptp_block(kPtpBlock.data() + 4, 0, untouched) == CodecStatus::empty_block);
    Bytes over(kPtpBlockMax + 1, 0);
    CHECK(encode_ptp_block(over.data(), over.size(), untouched) == CodecStatus::too_large);
    CHECK(encode_ptp_block(nullptr, 4, untouched) == CodecStatus::too_large);
    CHECK(untouched == Bytes{0x07});

    Bytes at_max;
    CHECK(encode_ptp_block(over.data(), kPtpBlockMax, at_max) == CodecStatus::ok);
    CHECK(at_max[0] == 0x00 && at_max[1] == 0xC8 && at_max[2] == 0x00 && at_max[3] == 0x00);   // 51200 = 0xC800.

    // A long send is split into maximum-size blocks; an empty send produces no bytes at all.
    Bytes big(kPtpBlockMax * 2 + 5);
    for (std::size_t i = 0; i < big.size(); ++i) big[i] = static_cast<std::uint8_t>(i * 7);
    Bytes framed;
    CHECK(encode_ptp_stream(big.data(), big.size(), framed) == CodecStatus::ok);
    CHECK(framed.size() == big.size() + 3 * kPtpBlockHeaderSize);
    const std::size_t third = 2 * (kPtpBlockHeaderSize + kPtpBlockMax);
    CHECK(framed[third] == 0x05 && framed[third + 1] == 0 && framed[third + 2] == 0 && framed[third + 3] == 0);
    CHECK(std::memcmp(framed.data() + third + 4, big.data() + 2 * kPtpBlockMax, 5) == 0);
    Bytes none;
    CHECK(encode_ptp_stream(big.data(), 0, none) == CodecStatus::ok && none.empty());
}

void ptp_decode() {
    PtpDecoder d; std::size_t used{};
    CHECK(d.feed(kPtpBlock.data(), kPtpBlock.size(), used) == CodecStatus::ok && used == kPtpBlock.size());
    CHECK((d.block() == Bytes{0x01, 0x02, 0x03}));

    // Block, empty block, block in one buffer. The empty block is reported and skipped, the
    // stream stays healthy.
    Bytes stream = kPtpBlock;
    stream.insert(stream.end(), {0x00, 0x00, 0x00, 0x00});
    stream.insert(stream.end(), {0x01, 0x00, 0x00, 0x00, 0xFE});
    PtpDecoder multi; std::size_t at = 0; std::vector<Bytes> blocks; int empties = 0;
    while (at < stream.size()) {
        const auto s = multi.feed(stream.data() + at, stream.size() - at, used);
        at += used;
        if (s == CodecStatus::ok) blocks.push_back(multi.block());
        else if (s == CodecStatus::empty_block) ++empties;
        else CHECK(s == CodecStatus::need_more);
    }
    CHECK(blocks.size() == 2 && empties == 1 && multi.empty_blocks() == 1 && !multi.failed());
    CHECK((blocks[1] == Bytes{0xFE}));

    // Byte at a time over the same stream gives the same result.
    PtpDecoder slow; blocks.clear(); empties = 0;
    for (std::size_t i = 0; i < stream.size(); ++i) {
        const auto s = slow.feed(&stream[i], 1, used);
        CHECK(used == 1);
        if (s == CodecStatus::ok) blocks.push_back(slow.block());
        else if (s == CodecStatus::empty_block) ++empties;
    }
    CHECK(blocks.size() == 2 && empties == 1);

    // Maximum accepted, one over fatal and sticky, hostile length not allocated.
    Bytes max_block{0x00, 0xC8, 0x00, 0x00}; max_block.resize(4 + kPtpBlockMax, 0x11);
    PtpDecoder maxd;
    CHECK(maxd.feed(max_block.data(), max_block.size(), used) == CodecStatus::ok && maxd.block().size() == kPtpBlockMax);
    Bytes over{0x01, 0xC8, 0x00, 0x00, 0xAB};
    PtpDecoder bad;
    CHECK(bad.feed(over.data(), over.size(), used) == CodecStatus::too_large && used == 4 && bad.failed());
    CHECK(bad.feed(kPtpBlock.data(), kPtpBlock.size(), used) == CodecStatus::failed && used == 0);
    Bytes huge{0xFF, 0xFF, 0xFF, 0x7F};
    PtpDecoder hostile;
    CHECK(hostile.feed(huge.data(), huge.size(), used) == CodecStatus::too_large && hostile.block().capacity() == 0);

    // Round trip of a split stream through the decoder reassembles the original bytes.
    Bytes big(kPtpBlockMax + 100);
    for (std::size_t i = 0; i < big.size(); ++i) big[i] = static_cast<std::uint8_t>(i ^ 0x5A);
    Bytes framed; CHECK(encode_ptp_stream(big.data(), big.size(), framed) == CodecStatus::ok);
    PtpDecoder rt; Bytes joined; at = 0;
    while (at < framed.size()) {
        const std::size_t chunk = std::min<std::size_t>(997, framed.size() - at);   // Arbitrary TCP segmenting.
        std::size_t off = 0;
        while (off < chunk) {
            const auto s = rt.feed(framed.data() + at + off, chunk - off, used);
            off += used;
            if (s == CodecStatus::ok) joined.insert(joined.end(), rt.block().begin(), rt.block().end());
        }
        at += chunk;
    }
    CHECK(joined == big);
}

// Deterministic garbage: decoders must never read out of bounds, never consume more than given,
// and never hold a payload larger than the protocol maximum (run under ASan/UBSan too).
void garbage() {
    std::uint32_t seed = 0x13579BDFu;
    auto next = [&seed] { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
    for (int round = 0; round < 200; ++round) {
        Bytes junk(4 + next() % 300);
        for (auto& b : junk) b = static_cast<std::uint8_t>(next());
        if (round % 2) { junk[0] = static_cast<std::uint8_t>(next() % 8); junk[1] = junk[2] = junk[3] = 0; }
        PdpDecoder pdp; PtpDecoder ptp; NoticeDecoder note;
        for (int which = 0; which < 3; ++which) {
            std::size_t at = 0, used = 0;
            while (at < junk.size()) {
                const std::size_t chunk = 1 + next() % 17;
                const std::size_t n = std::min(chunk, junk.size() - at);
                CodecStatus s{};
                if (which == 0) { s = pdp.feed(junk.data() + at, n, used); CHECK(pdp.frame().payload.size() <= kPdpBlockMax); }
                else if (which == 1) { s = ptp.feed(junk.data() + at, n, used); CHECK(ptp.block().size() <= kPtpBlockMax); }
                else s = note.feed(junk.data() + at, n, used);
                CHECK(used <= n);
                if (s == CodecStatus::failed) { CHECK(used == 0); break; }
                at += used;
            }
        }
        Init in{}; Endpoint e{};
        (void)decode_init(junk.data(), junk.size(), in);
        (void)decode_notice(junk.data(), junk.size(), e);
    }
}

void status_names() {
    CHECK(std::strcmp(codec_status_name(CodecStatus::empty_block), "empty_block") == 0);
    CHECK(std::strcmp(codec_status_name(CodecStatus::failed), "failed") == 0);
    CHECK(kRelayPort == 27313);
}

void suite() {
    ports();
    init_records();
    notices();
    pdp_encode();
    pdp_decode();
    ptp_encode();
    ptp_decode();
    garbage();
    status_names();
}
} // namespace

int main() { return test::run("relay_codec", suite); }

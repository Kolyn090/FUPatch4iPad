#include "mhnet/gameplay_filter.hpp"
#include <algorithm>
#include <new>

namespace mhnet {
namespace {
// Player payload sizes per subtype 1..15 from native Player::netSend 1002B328C and PSP 09A70A30.
// Only subtype 10 differs (native 0x14, PSP 0x18).
constexpr std::array<std::uint8_t, 16> kPlayerPayload{{0, 0x2C, 0x1C, 0x14, 0x14, 0x14, 0x1C, 0x04, 0x04,
                                                       0x10, 0x00, 0x18, 0x18, 0x18, 0x18, 0x10}};
constexpr std::uint8_t kNativeMovement = 0x14, kPspMovement = 0x18;
constexpr std::size_t kSupplyPayload = 12;   // Family 7 subtypes 1, 2 (native 1002C1C40, PSP 088AB6D0).
// Family 8 (enemy) payload sizes per subtype 1..5 (native sender 1001E397C, PSP 09ACD858). Byte
// compatible on both platforms including bitfields (ORIGINAL_MULTIPLAYER_LOGIC section 24).
constexpr std::array<std::uint8_t, 6> kEnemyPayload{{0, 0x3C, 0x38, 0x3C, 0x3C, 0x14}};
constexpr std::uint8_t kEnemySlots = 20;     // Native EM+0x1438 / PSP +0x1220 tables.
// Family 10 (receiveSystem) subtypes whose receivers match field for field on both platforms.
// 7 and 10 assert in native receiveSystem (1002C18A0); 0 and >13 are outside both tables.
constexpr std::array<std::uint8_t, 14> kSystemPayload{{0, 1, 8, 8, 1, 8, 12, 0, 1, 1, 0, 1, 1, 1}};
constexpr std::array<bool, 14> kSystemAllowed{{false, true, true, true, true, true, true, false, true, true, false, true, true, true}};

std::uint32_t le32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8U |
           static_cast<std::uint32_t>(p[2]) << 16U | static_cast<std::uint32_t>(p[3]) << 24U;
}
void put32(std::uint8_t* p, std::uint32_t v) noexcept {
    p[0] = static_cast<std::uint8_t>(v); p[1] = static_cast<std::uint8_t>(v >> 8U);
    p[2] = static_cast<std::uint8_t>(v >> 16U); p[3] = static_cast<std::uint8_t>(v >> 24U);
}
// Player subtype 2 tail (ORIGINAL_MULTIPLAYER_LOGIC section 21), record-relative offsets, LE:
//   native: +0x18 u32 quest value (Quest 1002B8354, whole word); +0x1C u32 A[0:3] B[4:7] C[8:11]
//           area[12:15] D[16:31] (sender 1002B34D8 asserts B < 8; receiver 1002B4844..884)
//   PSP:    +0x18 u32 quest[0:16] A[17:20] B[21:23] C[24:27] area[28:31]; +0x1C u16 D; +0x1E..0x1F
//           unwritten (sender 09A70E90, receiver 09A71F48..FDC)
// Bytes 0..0x17 are common. Returns false when the target layout cannot hold a value.
bool translate_status(const std::uint8_t* r, std::uint8_t* out, bool to_native) noexcept {
    std::copy_n(r, 0x18, out);
    if (to_native) {
        const auto w = le32(r + 0x18);
        const std::uint32_t a = (w >> 17U) & 0xFU, b = (w >> 21U) & 0x7U, c = (w >> 24U) & 0xFU, area = (w >> 28U) & 0xFU;
        const std::uint32_t d = static_cast<std::uint32_t>(r[0x1C]) | static_cast<std::uint32_t>(r[0x1D]) << 8U;
        put32(out + 0x18, w & 0x1FFFFU);
        put32(out + 0x1C, a | b << 4U | c << 8U | area << 12U | d << 16U);
        return true;
    }
    const auto q = le32(r + 0x18), v = le32(r + 0x1C);
    // PSP's field is 17 bits wide and B is 3 bits (native's own sender asserts B < 8).
    if (q > 0x1FFFFU || ((v >> 4U) & 0xFU) > 7U) return false;
    put32(out + 0x18, q | (v & 0xFU) << 17U | ((v >> 4U) & 0x7U) << 21U | ((v >> 8U) & 0xFU) << 24U | ((v >> 12U) & 0xFU) << 28U);
    out[0x1C] = static_cast<std::uint8_t>(v >> 16U); out[0x1D] = static_cast<std::uint8_t>(v >> 24U);
    out[0x1E] = out[0x1F] = 0;
    return true;
}
// Player subtype 14 tail (ORIGINAL_MULTIPLAYER_LOGIC section 31), record-relative offsets, LE:
//   native: +0x17 area[0:3] tame[4:7] (sender asserts tame < 8); +0x18 u16 F[0] V[1:15];
//           +0x1A u8 H (current vital, player +0x3D4); +0x1B u8 R (red vital, +0x526)
//           (sender case 0xE ending 1002B3EEC, receiver netRecv case 0xE)
//   PSP:    +0x17 area[0:3] tame[4:6] F[7]; +0x18 u32 V[0:14] H[15:22] R[23:30], bit 31 unwritten
//           (sender 09A71900..A48, receiver 09A72CD4..D28)
// V (native +0x51C / PSP +0x414) is read only when F is set; it is carried either way. Bytes
// 0..0x16 are common. Returns false when the target layout cannot hold a value.
bool translate_vitals(const std::uint8_t* r, std::uint8_t* out, bool to_native) noexcept {
    std::copy_n(r, 0x17, out);
    const std::uint32_t area = r[0x17] & 0xFU;
    if (to_native) {
        const auto w = le32(r + 0x18);
        const std::uint32_t tame = (r[0x17] >> 4U) & 0x7U, flag = r[0x17] >> 7U, value = w & 0x7FFFU;
        out[0x17] = static_cast<std::uint8_t>(area | tame << 4U);
        const std::uint32_t u = flag | value << 1U;
        out[0x18] = static_cast<std::uint8_t>(u); out[0x19] = static_cast<std::uint8_t>(u >> 8U);
        out[0x1A] = static_cast<std::uint8_t>(w >> 15U); out[0x1B] = static_cast<std::uint8_t>(w >> 23U);
        return true;   // PSP bit 31 is never written by the sender nor read by either receiver.
    }
    const std::uint32_t tame = r[0x17] >> 4U, u = static_cast<std::uint32_t>(r[0x18]) | static_cast<std::uint32_t>(r[0x19]) << 8U;
    if (tame > 7U) return false;   // PSP holds 3 bits.
    out[0x17] = static_cast<std::uint8_t>(area | tame << 4U | (u & 1U) << 7U);
    put32(out + 0x18, (u >> 1U) | static_cast<std::uint32_t>(r[0x1A]) << 15U | static_cast<std::uint32_t>(r[0x1B]) << 23U);
    return true;
}
bool translate_tail(const std::uint8_t* r, std::uint8_t* out, bool to_native) noexcept {
    return r[2] == 2 ? translate_status(r, out, to_native) : translate_vitals(r, out, to_native);
}
bool control_record(const std::uint8_t* r, std::size_t n) noexcept {
    if (r[1] != 0 || r[3] != 0xFF) return false;
    if (n == 4) return r[2] == 1 || r[2] == 3 || r[2] == 4;
    return n == 5 && r[2] == 2;
}
} // namespace

Status filter_gameplay_frame(const GameplayFilterContext& c, TransportInput frame, TransportBytes& out,
                             GameplayFilterStats& stats) noexcept {
    ++stats.frames;
    const auto bad = [&]() { ++stats.frames_malformed; return Status::malformed_record; };
    if ((c.direction != LobbyDirection::psp_to_native && c.direction != LobbyDirection::native_to_psp) ||
        c.participants < 2 || c.participants > kGameplayHunters) return Status::invalid_argument;
    const auto* f = frame.data;
    if (!f || frame.size < 6 || frame.size > kGameplayFrameMax || f[0] != frame.size) return bad();
    const unsigned category = f[1] & 0x0FU, flags = f[1] & 0xF0U;
    if ((flags != 0 && flags != 0x10) || category < 1 || category > 3 || f[2] >= c.participants) return bad();
    const std::size_t head = flags ? 10 : 6;
    if (frame.size < head) return bad();
    const bool to_native = c.direction == LobbyDirection::psp_to_native;
    std::array<std::uint8_t, 4> vector{}; const bool has_vector = flags != 0 && to_native;
    if (has_vector) std::copy_n(f + 6, 4, vector.begin());
    // Records: [start, size) pairs of what to emit, plus whether a movement record changes size.
    struct Emit { std::size_t at, size; bool movement, status; };
    std::array<Emit, 64> keep{}; std::size_t kept = 0;
    for (std::size_t at = head; at < frame.size;) {
        const std::size_t n = f[at];
        if (n < 4 || n > frame.size - at) return bad();
        ++stats.records;
        const auto* r = f + at;
        bool forward = false, movement = false, status = false;
        if (category == 1) forward = control_record(r, n);
        else if (r[1] <= 1) {
            const unsigned subtype = r[2], family = r[3];
            if (family >= 1 && family <= 4 && family == f[2] + 1U && subtype >= 1 && subtype <= 15) {
                if (subtype == 10) movement = forward = n == 4U + (to_native ? kPspMovement : kNativeMovement);
                else forward = n == 4U + kPlayerPayload[subtype];
                if (forward && (subtype == 2 || subtype == 14)) {   // Sections 21 and 31.
                    std::array<std::uint8_t, 0x20> probe{};
                    status = true;
                    if (!translate_tail(r, probe.data(), to_native)) { forward = false; ++stats.records_unrepresentable; }
                }
            } else if (family == 7 && (subtype == 1 || subtype == 2)) {
                // Stage 4D.3A supply box (section 23): take request / host reply with the taken mask.
                // Identical layout on both platforms; forwarded unchanged at the verified size only.
                // r[4] is the requester's player index (both receivers index the player table with it).
                forward = n == 4U + kSupplyPayload && r[4] < c.participants;
            } else if (family == 8 && subtype >= 1 && subtype <= 5) {
                // Stage 4D.3B monster sync: original state and authority handover records, unchanged.
                // r[4] is the enemy slot; subtype 4 carries the new controller's player index at +0x3B.
                forward = r[1] == 0 && n == 4U + kEnemyPayload[subtype] && r[4] < kEnemySlots &&
                          (subtype != 4 || r[0x3B] < c.participants);
            } else if (family == 10 && subtype < kSystemAllowed.size() && kSystemAllowed[subtype]) {
                forward = n == 4U + kSystemPayload[subtype];
            }
        }
        if (forward) {
            if (kept == keep.size()) return bad();
            keep[kept++] = {at, n, movement, status};
        } else ++stats.records_dropped;
        at += n;
    }
    std::size_t total = head;
    for (std::size_t i = 0; i < kept; ++i)
        total += keep[i].movement ? (to_native ? 4U + kNativeMovement : 4U + kPspMovement) : keep[i].size;
    // PSP movement is 4 bytes longer. Never exceed the shared 255-byte frame: drop movement
    // records from the end (they are periodic) rather than split or truncate a frame.
    while (total > kGameplayFrameMax) {
        std::size_t i = kept;
        while (i > 0 && !keep[i - 1].movement) --i;
        if (i == 0) return bad();
        total -= 4U + kPspMovement;
        std::copy(keep.begin() + static_cast<std::ptrdiff_t>(i), keep.begin() + static_cast<std::ptrdiff_t>(kept),
                  keep.begin() + static_cast<std::ptrdiff_t>(i - 1));
        --kept; ++stats.records_oversize;
    }
    try {
        TransportBytes result;
        if (kept == 0 && head == 6) { out.clear(); ++stats.frames_emptied; return Status::ok; }
        result.reserve(total);
        result.insert(result.end(), f, f + head);
        for (std::size_t i = 0; i < kept; ++i) {
            const auto* r = f + keep[i].at;
            if (keep[i].status) {
                std::array<std::uint8_t, 0x20> t{};
                (void)translate_tail(r, t.data(), to_native);   // Representability checked above.
                result.insert(result.end(), t.begin(), t.begin() + static_cast<std::ptrdiff_t>(keep[i].size));
                ++stats.records_translated; continue;
            }
            if (!keep[i].movement) { result.insert(result.end(), r, r + keep[i].size); ++stats.records_forwarded; continue; }
            // Subtype 10: f32 x3 at +4, u16 heading at +0x10, u32 bitfield word at +0x14 are shared.
            // Flags u16: native +0x12, PSP +0x18 (PSP +0x12 and +0x1A are padding, written as zero).
            std::array<std::uint8_t, 4 + kPspMovement> m{};
            if (to_native) {
                std::copy_n(r, 0x12, m.begin()); m[0x12] = r[0x18]; m[0x13] = r[0x19];
                std::copy_n(r + 0x14, 4, m.begin() + 0x14); m[0] = 4 + kNativeMovement;
                result.insert(result.end(), m.begin(), m.begin() + 4 + kNativeMovement);
            } else {
                std::copy_n(r, 0x12, m.begin()); std::copy_n(r + 0x14, 4, m.begin() + 0x14);
                m[0x18] = r[0x12]; m[0x19] = r[0x13]; m[0] = 4 + kPspMovement;
                result.insert(result.end(), m.begin(), m.end());
            }
            ++stats.records_translated;
        }
        result[0] = static_cast<std::uint8_t>(result.size());
        if (has_vector) {
            ++stats.vectors_to_native;
            for (std::size_t i = 0; i < c.participants && i < vector.size(); ++i) {
                if (vector[i] == 5) ++stats.vector_departed_to_native;
                if (vector[i] == 6) ++stats.vector_failed_to_native;
            }
        }
        out = std::move(result); ++stats.frames_forwarded;
        return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}

Status GameplayStreamFilter::feed(TransportInput input, TransportBytes& out) noexcept {
    if (failed_) return Status::invalid_state;
    if (input.size != 0 && !input.data) return Status::invalid_argument;
    for (std::size_t cursor = 0; cursor < input.size;) {
        if (size_ == 0) {
            pending_[size_++] = input.data[cursor++];
            if (pending_[0] < 6) { failed_ = true; ++stats_.frames_malformed; return Status::malformed_record; }
        }
        const std::size_t total = pending_[0];
        const auto take = std::min(total - size_, input.size - cursor);
        std::copy_n(input.data + cursor, take, pending_.begin() + static_cast<std::ptrdiff_t>(size_));
        size_ += take; cursor += take;
        if (size_ < total) break;
        size_ = 0;
        if (total == 6) { ++stats_.frames; ++stats_.frames_emptied; continue; } // Parsers skip empty frames.
        TransportBytes frame;
        const auto s = filter_gameplay_frame(context_, {pending_.data(), total}, frame, stats_);
        if (s != Status::ok) { failed_ = true; return s; }
        try { out.insert(out.end(), frame.begin(), frame.end()); }
        catch (const std::bad_alloc&) { failed_ = true; return Status::resource_exhausted; }
    }
    return Status::ok;
}
} // namespace mhnet

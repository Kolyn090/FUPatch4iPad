#pragma once
// Stage 4D.2C QuestNet gameplay frame/record filter (ORIGINAL_MULTIPLAYER_LOGIC sections 16, 19, 20).
// Frames: [0] total length, [1] flags (low nibble category, 0x10 = 4-byte peer vector), [2] sender
// game index, [3] epoch, [4..5] BE16 sequence, optional vector, then AQ_USR_HEAD records
// [0] size+4, [1] queue selector, [2] subtype, [3] family. Header bytes 1..5 and the vector are
// never changed; only records are forwarded, translated (player subtype 10) or removed, and byte 0
// is recomputed. Both original receivers accept frames with removed records or removed frames.
#include "mhnet/transport_types.hpp"
#include "mhnet/lobby_codec.hpp"
#include <array>

namespace mhnet {
inline constexpr std::size_t kGameplayFrameMax = 255;
// Stage 4E.2 (section 35): QuestNet runs for 2..4 participants on both platforms (indices 0..3).
// The count comes from the indexed quest roster 0x6704; before one is seen the Stage 4D.2C
// two-hunter scope applies.
inline constexpr std::uint8_t kGameplayHunters = 4;
inline constexpr std::uint8_t kGameplayDefaultHunters = 2;

struct GameplayFilterStats {
    std::uint64_t frames{}, frames_forwarded{}, frames_emptied{}, frames_malformed{};
    std::uint64_t records{}, records_forwarded{}, records_translated{}, records_dropped{}, records_oversize{};
    std::uint64_t records_unrepresentable{};   // Subtype 2/14 values the target layout cannot hold (dropped).
    // Phase 2 decision diagnostics (never change a byte): peer vectors in well-formed frames toward a
    // native, and their entries for game indices < participants equal to 5 (departed) or 6 (failed).
    std::uint64_t vectors_to_native{}, vector_departed_to_native{}, vector_failed_to_native{};
};
struct GameplayFilterContext {
    LobbyDirection direction{LobbyDirection::psp_to_native};
    std::uint8_t participants{kGameplayDefaultHunters};       // Game participant count from the 6704 roster.
};

// One complete frame. ok with empty `out` means "drop the whole frame" (nothing forwardable).
// malformed_record means the frame violates the shared framing; it is never forwarded.
// `out` is written only on ok.
Status filter_gameplay_frame(const GameplayFilterContext& context, TransportInput frame,
                             TransportBytes& out, GameplayFilterStats& stats) noexcept;

// Per-connection stream reassembly in front of filter_gameplay_frame. A malformed frame closes the
// filter (the stream cannot resynchronise); the caller must then close the connection.
class GameplayStreamFilter {
public:
    explicit GameplayStreamFilter(GameplayFilterContext context = {}) noexcept : context_(context) {}
    // Appends forwardable rebuilt frames to `out` (never clears it). Partial frames are retained.
    Status feed(TransportInput input, TransportBytes& out) noexcept;
    bool failed() const noexcept { return failed_; }
    std::size_t buffered() const noexcept { return size_; }
    const GameplayFilterStats& stats() const noexcept { return stats_; }
    void reset(GameplayFilterContext context) noexcept { context_ = context; size_ = 0; failed_ = false; stats_ = {}; }
private:
    GameplayFilterContext context_{};
    std::array<std::uint8_t, kGameplayFrameMax> pending_{};
    std::size_t size_{};
    bool failed_{};
    GameplayFilterStats stats_{};
};
} // namespace mhnet

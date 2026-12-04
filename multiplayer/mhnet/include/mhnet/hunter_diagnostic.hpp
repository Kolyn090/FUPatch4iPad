#pragma once
// Experimental game observation only. Never calls game functions or changes game memory.
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
namespace mhnet::native {
struct HunterRegisters { std::uint64_t x[31], sp; }; // Trampoline prefix, rest is opaque preserved SIMD/system state.
struct HunterMemory {
    virtual ~HunterMemory() = default;
    virtual bool read(std::uint64_t address, void* out, std::size_t size) noexcept = 0;
};
enum class HunterEvent : unsigned { visit=1, visit_end, resources, equipment, allocation,
    binding_input, binding_store, initialized, timeout, deletion, acknowledgment, deletion_all, acknowledgment_dispatch, game_removal, notification };
enum class HunterResult : unsigned { observation, resource_pending, resource_ready, allocation_failed,
    allocated, binding_missing, binding_matches_store, binding_differs, binding_unattributed, timeout_deletion, other_deletion };
struct HunterRecord {
    std::uint64_t ms{}, sequence{}, generation{}, caller{}, object{}, resource{}, bound{}, store{}, record{};
    std::array<std::uint8_t,16> identity{}, source{};
    std::array<std::uint8_t,66> acknowledgment{};
    std::uint32_t event{}, result{}, slot{0xffffffffU}, phase{}, resource_phase{}, ready{}, flags{}, reads{};
    std::int32_t counter{};
    std::uint32_t status{};
    std::array<std::uint8_t,18> notification_name{};
    std::uint32_t notification_kind{}, identity_resolution{}, presence_observation{}, presence_flags{}, silence{};
    std::uint64_t notification_lr{}, peer_generation{}, incarnation{}, receive_generation{}, receive_epoch{}, receive_revision{};
    // identity_resolution:0 unknown caller,1 unique verified producer roster,2 unavailable/invalid,3 ambiguous.
    // presence_observation:0 unavailable/lock busy,1 current peer,2 no current identity/lifetime.

};
// Captures at most one remote slot/identity, once per launch. try-lock only; a collision is
// counted and makes the evidence incomplete. No heap allocation, I/O or waits in observe().
class HunterDiagnostic {
public:
    static constexpr std::size_t capacity=1024;
    static constexpr std::uint64_t window_ms=120000;
    enum State : unsigned { disabled, armed, acquiring, complete };
    void arm(bool enabled) noexcept;
    void poll(std::uint64_t now, std::uint64_t generation, bool matched) noexcept;
    void observe(HunterEvent event, const HunterRegisters& regs, HunterMemory& memory,
                 std::uint64_t slide, std::uint64_t now) noexcept;
    void (*presence_observer)(void*,HunterRecord&) noexcept = nullptr;
    void* presence_context{};
    std::atomic<unsigned> state{disabled};
    std::atomic<unsigned> collisions{0}, read_failures{0};
    std::array<HunterRecord,capacity> records{}; // Immutable after complete is release-published.
    std::size_t count{};
    std::uint64_t start{}, generation{};
    unsigned finish_reason{}; // 1=window, 2=session ended/changed, 3=capacity, 4=allocation failure.
private:
    std::atomic_flag lock_=ATOMIC_FLAG_INIT;
    std::uint32_t slot_{0xffffffffU};
    std::array<std::uint8_t,16> identity_{};
    std::array<std::uint64_t,15> keys_{}, sampled_{};
    std::array<bool,15> seen_{};
    std::uint64_t allocated_{}, stored_{}, timeout_sequence_{};
    bool stored_valid_{};
    void finish(unsigned reason) noexcept;
};
const char* hunter_result_name(unsigned result) noexcept;
} // namespace mhnet::native

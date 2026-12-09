// Phase 1 harness: one hunter = one game build running its original QuestNet code.
#pragma once
#include "guest.hpp"
#include "simnet.hpp"
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace og {

// I3: how the PSPs' PPSSPP reaches the others. Off: direct P2P (the Phase 1/2 model). On: the
// aemu_postoffice relay at `server`, as PPSSPP's RelayTransport does it. `auto_accept` is master's
// background accept queue; false models 1.20.4, which accepts only inside the game's PtpAccept.
struct RelayMode { bool enabled{}; Addr server{}; std::uint16_t offset{10000}; bool auto_accept{true}; };

struct World {
    SimNet net;
    ProServer pro;
    RelayMode relay;
    std::uint64_t now_us{10'000'000};
    std::vector<std::string> log;          // Harness event log (also printed with --verbose).
    bool verbose{};
    // The 16-byte player id an iOS game uses for a MAC (MHNet's unicast alias, getMatchPlayers:).
    std::function<std::array<std::uint8_t, 16>(const Mac&)> native_alias;
    void note(const std::string& s);
};

struct StatusEvent { std::uint64_t us{}, caller{}; unsigned index{}, before{}, after{}; };

struct Hunter { std::string name; Mac mac{}; Ip ip{}; bool psp{}; };

// Original QuestNet of one build. Addresses are listed in HARNESS.md.
class QuestNode {
public:
    virtual ~QuestNode() = default;
    const Hunter& self() const { return self_; }
    virtual void start_quest(const std::vector<Hunter>& order) = 0;   // Game's QuestNet initialization.
    virtual void tick() = 0;                                          // One game frame of the QuestNet wrapper.
    virtual void leave_quest() = 0;                                   // Game's QuestNet exit (teardown).
    virtual std::vector<std::uint8_t> statuses() = 0;                 // Controller status per participant index.
    virtual std::uint8_t controller_state() = 0;
    virtual std::uint8_t failure_bits() = 0;                          // Wrapper bits set by the status-6 callback.
    virtual std::uint8_t departure_bits() = 0;                        // Wrapper bits set by the status-5 callback.
    virtual Guest& guest() = 0;
    std::vector<StatusEvent> status_events;  // Observed original setter calls, never injected.
    std::vector<std::vector<std::uint8_t>> vectors; // Original native vector apply inputs.
    bool in_quest() const { return in_quest_; }
    int self_index() const { return self_index_; }
protected:
    QuestNode(World& w, Hunter self) : world_(w), self_(std::move(self)) {}
    World& world_;
    Hunter self_;
    bool in_quest_{};
    int self_index_{-1};
    std::uint64_t object_{};               // The game's QuestNet wrapper object (harness memory).
};

// GameCenterSupport receiver seen by the iOS game. The subject forwards to the installed MHNet
// hooks; other native hunters use the peer edge (HARNESS.md). Arguments are read from the guest.
class GameCenterBackend {
public:
    virtual ~GameCenterBackend() = default;
    // Returns true and sets the result when the selector is handled.
    virtual bool message(class NativeNode& node, const std::string& selector, std::uint64_t& result) = 0;
};

class NativeNode final : public QuestNode {
public:
    NativeNode(std::shared_ptr<const MachImage> image, World& w, Hunter self, GameCenterBackend& backend);
    void start_quest(const std::vector<Hunter>& order) override;
    void tick() override;
    void leave_quest() override;
    std::vector<std::uint8_t> statuses() override;
    std::uint8_t controller_state() override;
    std::uint8_t failure_bits() override { return guest_.get<std::uint8_t>(object_ + 0x179); }
    std::uint8_t departure_bits() override { return guest_.get<std::uint8_t>(object_ + 0x17B); }
    Guest& guest() override { return guest_; }
    void emit_roster(const std::vector<Hunter>& order, std::size_t recipient);
    NativeGuest& native() { return guest_; }
    // Foundation objects the GameKit wrappers create (NSMutableData, NSString), kept by the harness.
    struct Object { std::string kind; std::uint64_t buffer{}; std::uint64_t length{}; std::string text; };
    std::map<std::uint64_t, Object> objects;
    std::map<std::string, std::uint64_t> selectors;   // Selector -> times sent (diagnostics).
private:
    std::uint64_t objc_message();
    NativeGuest guest_;
    GameCenterBackend& backend_;
    std::uint64_t next_object_{0x600000000};
    std::uint32_t rand_state_{1};
};

class PpssppAdhoc;
class PspNode final : public QuestNode {
public:
    PspNode(std::shared_ptr<const std::vector<std::uint8_t>> ram, World& w, Hunter self);
    ~PspNode() override;
    void start_quest(const std::vector<Hunter>& order) override;
    void tick() override;
    void leave_quest() override;
    std::vector<std::uint8_t> statuses() override;
    std::uint8_t controller_state() override;
    std::uint8_t failure_bits() override { return guest_.get<std::uint8_t>(object_ + 0x171); }
    std::uint8_t departure_bits() override { return guest_.get<std::uint8_t>(object_ + 0x173); }
    Guest& guest() override { return guest_; }
    PpssppAdhoc& adhoc() { return *adhoc_; }
private:
    PspGuest guest_;
    std::unique_ptr<PpssppAdhoc> adhoc_;
};

// Controller globals (both builds use the same offsets from different bases; V, see HARNESS.md).
constexpr std::uint64_t kNativeController = 0x10074C9C0, kPspController = 0x09A1D710;

} // namespace og

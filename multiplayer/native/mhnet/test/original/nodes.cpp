#include "nodes.hpp"
#include "ppsspp_adhoc.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace og {

void World::note(const std::string& s) {
    char b[32]; std::snprintf(b, sizeof b, "%10.3f ", static_cast<double>(now_us) / 1e6);
    log.push_back(b + s);
    if (verbose) std::printf("  %s\n", log.back().c_str());
}

// ------------------------------------------------------------------ iOS build
namespace {
// Game functions and globals (MH Unite, decrypted; ORIGINAL_MULTIPLAYER_LOGIC.md and HARNESS.md).
constexpr std::uint64_t kSocketBackendInit = 0x100217408;   // LobbyNet calls it with 0: GameKit facade (global 0x100742910 = 1).
constexpr std::uint64_t kQuestInit = 0x1002C1014, kQuestTick = 0x1002C12F4, kQuestExit = 0x1002C129C;
constexpr std::uint64_t kDataCallback = 0x1002C1118;        // Delivers game records to game objects: replaced.
constexpr std::uint64_t kSystemSingleton = 0x100618350, kLobbyNetSingleton = 0x1006183C0;   // __got slots.
constexpr std::uint64_t kSystemOnlineOffset = 0x58B19E4;    // Bit 0: online (tick 1002C1310).
constexpr std::uint64_t kGameCenterToken = 0x500000000;     // [GameCenterSupport sharedManager].
constexpr std::size_t kNativeEntryStride = 0xEC;            // Upper roster entry (1002C1048).
} // namespace

NativeNode::NativeNode(std::shared_ptr<const MachImage> image, World& w, Hunter self, GameCenterBackend& backend)
    : QuestNode(w, std::move(self)), guest_(std::move(image), self_.name), backend_(backend) {
    auto& g = guest_;
    g.hook_range(g.image().stubs_lo, g.image().stubs_hi);
    auto copy = [](Guest& g, std::uint64_t d, std::uint64_t s, std::uint64_t n) { if (!n) return; std::vector<std::uint8_t> b(n); g.read(s, b.data(), n); g.write(d, b.data(), n); };
    g.replace_import("_memcpy", [copy](Guest& g) { copy(g, g.arg(0), g.arg(1), g.arg(2)); g.set_result(g.arg(0)); });
    g.replace_import("_memmove", [copy](Guest& g) { copy(g, g.arg(0), g.arg(1), g.arg(2)); g.set_result(g.arg(0)); });
    g.replace_import("_memset", [](Guest& g) { std::vector<std::uint8_t> b(g.arg(2), static_cast<std::uint8_t>(g.arg(1))); if (!b.empty()) g.write(g.arg(0), b.data(), b.size()); g.set_result(g.arg(0)); });
    g.replace_import("_bzero", [](Guest& g) { std::vector<std::uint8_t> b(g.arg(1), 0); if (!b.empty()) g.write(g.arg(0), b.data(), b.size()); });
    g.replace_import("_memcmp", [](Guest& g) {
        std::vector<std::uint8_t> a(g.arg(2)), b(g.arg(2)); int r = 0;
        if (!a.empty()) { g.read(g.arg(0), a.data(), a.size()); g.read(g.arg(1), b.data(), b.size()); r = std::memcmp(a.data(), b.data(), a.size()); }
        g.set_result(static_cast<std::uint64_t>(static_cast<std::int64_t>(r))); });
    g.replace_import("_rand", [this](Guest& g) { rand_state_ = rand_state_ * 1103515245u + 12345u; g.set_result((rand_state_ >> 16) & 0x7fff); });
    g.replace_import("_gettimeofday", [this](Guest& g) {
        if (const auto tv = g.arg(0)) { g.put<std::int64_t>(tv, static_cast<std::int64_t>(world_.now_us / 1000000)); g.put<std::int32_t>(tv + 8, static_cast<std::int32_t>(world_.now_us % 1000000)); }
        g.set_result(0); });
    g.replace_import("___stack_chk_fail", [](Guest&) { throw GuestError("stack protector failure"); });
    g.replace_import("___assert_rtn", [](Guest& g) { throw GuestError("assertion " + g.cstr(g.arg(3)) + " in " + g.cstr(g.arg(0))); });
    g.replace_import("_objc_msgSend", [this](Guest& g) { g.set_result(objc_message()); });
    for (const auto& s : g.image().stubs) {   // Every other import fails loudly.
        static const char* modelled[] = {"_memcpy", "_memmove", "_memset", "_bzero", "_memcmp", "_rand", "_gettimeofday", "___stack_chk_fail", "___assert_rtn", "_objc_msgSend"};
        bool known = false; for (auto* m : modelled) known |= s.first == m;
        if (!known) { const auto name = s.first; g.replace(s.second, name, [name](Guest&) { throw GuestError("iOS import not modelled: " + name); }); }
    }
    const auto guard = g.alloc(8); g.put<std::uint64_t>(guard, 0x2f8a6c1d5e9b3047ull);
    g.put<std::uint64_t>(g.image().got.at("___stack_chk_guard"), guard);
    g.replace(kDataCallback, "quest.data_callback", [this](Guest& g) {
        char b[64]; std::snprintf(b, sizeof b, "%s game record from index %llu (not applied)", self_.name.c_str(), static_cast<unsigned long long>(g.arg(0) & 0xff));
        world_.note(b); g.set_result(0); });
    // Singletons the QuestNet wrapper touches: System (online bit) and LobbyNet (+0xC cleared by init).
    const auto online_page = g.alloc(0x1000);
    g.put<std::uint64_t>(g.global_slot(kSystemSingleton), online_page - kSystemOnlineOffset);
    g.put<std::uint8_t>(online_page, 1);
    g.put<std::uint64_t>(g.global_slot(kLobbyNetSingleton), g.alloc(0x200));
    g.observe(0x100007FB4, "quest.status", [this](Guest& cpu) {
        const unsigned i = cpu.arg(0) & 0xff, value = cpu.arg(1) & 0xff;
        if (i >= 4) throw GuestError("status setter index out of range");
        const auto before = cpu.get<std::uint8_t>(kNativeController + 0x68 + i);
        status_events.push_back({world_.now_us, cpu.caller(), i, before, value});
        world_.note(self_.name + " status[" + std::to_string(i) + "] " + std::to_string(before) + " -> " + std::to_string(value) + " caller=" + std::to_string(cpu.caller()));
    });
    g.observe(0x1000099AC, "quest.vector", [this](Guest& cpu) {
        const auto count = cpu.get<std::uint8_t>(kNativeController + 0x22);
        std::vector<std::uint8_t> v(count); if (count) cpu.read(cpu.arg(0), v.data(), count);
        vectors.push_back(v);
        if (std::find(v.begin(), v.end(), 6) != v.end()) {
            std::string text = self_.name + " original vector apply:";
            for (auto value : v) text += " " + std::to_string(value);
            world_.note(text);
        }
    });
    g.call(kSocketBackendInit, {0, 0});
    if (g.get<std::uint32_t>(0x100742910) != 1) throw GuestError("socket backend did not select GameKit");
}

std::uint64_t NativeNode::objc_message() {
    auto& g = guest_;
    const auto receiver = g.arg(0);
    const std::string sel = g.cstr(g.arg(1));
    selectors[sel] += 1;
    if (sel == "sharedManager") return kGameCenterToken;
    if (receiver == kGameCenterToken) {
        std::uint64_t result = 0;
        if (backend_.message(*this, sel, result)) return result;
        throw GuestError("GameCenterSupport selector not modelled: " + sel);
    }
    // Foundation objects created by the GameKit wrappers (100455F7C, 100456D44): a minimal shim.
    auto object = [&](const std::string& kind) { const auto id = next_object_; next_object_ += 0x10; objects[id].kind = kind; return id; };
    if (sel == "alloc") return object("allocated");
    auto it = objects.find(receiver);
    if (sel == "initWithLength:" && it != objects.end()) {
        it->second.kind = "NSMutableData"; it->second.length = g.arg(2); it->second.buffer = g.alloc(g.arg(2) ? g.arg(2) : 1); return receiver;
    }
    if ((sel == "mutableBytes" || sel == "bytes") && it != objects.end()) return it->second.buffer;
    if (sel == "length" && it != objects.end()) return it->second.length;
    if ((sel == "release" || sel == "autorelease" || sel == "retain") && it != objects.end()) return receiver;
    if (sel == "stringWithUTF8String:" || sel == "stringWithCString:encoding:") { const auto id = object("NSString"); objects[id].text = g.cstr(g.arg(2), 64); return id; }
    if ((sel == "initWithUTF8String:" || sel == "initWithCString:encoding:") && it != objects.end()) { it->second.kind = "NSString"; it->second.text = g.cstr(g.arg(2), 64); return receiver; }
    if (sel == "UTF8String" && it != objects.end()) {
        const auto a = g.alloc(it->second.text.size() + 1); g.write(a, it->second.text.c_str(), it->second.text.size() + 1); return a;
    }
    char b[64]; std::snprintf(b, sizeof b, " (receiver %llx)", static_cast<unsigned long long>(receiver));
    throw GuestError("Objective-C message not modelled: " + sel + b);
}

void NativeNode::start_quest(const std::vector<Hunter>& order) {
    auto& g = guest_;
    self_index_ = -1;
    for (std::size_t i = 0; i < order.size(); ++i) if (order[i].mac == self_.mac) self_index_ = static_cast<int>(i);
    if (self_index_ < 0) throw GuestError(self_.name + " is not in the quest roster");
    const auto desc = g.alloc(4 + kNativeEntryStride * order.size());
    g.put<std::uint8_t>(desc, static_cast<std::uint8_t>(self_index_)); g.put<std::uint8_t>(desc + 1, static_cast<std::uint8_t>(order.size()));
    for (std::size_t i = 0; i < order.size(); ++i) { const auto a = world_.native_alias(order[i].mac); g.write(desc + 4 + kNativeEntryStride * i, a.data(), a.size()); }
    object_ = g.alloc(0x400);
    g.call(kQuestInit, {object_, desc});
    in_quest_ = true;
}
void NativeNode::emit_roster(const std::vector<Hunter>& order, std::size_t recipient) {
    if (recipient == 0 || recipient >= order.size() || order.size() > 4) throw GuestError("invalid roster recipient");
    auto& g = guest_;
    const auto local = world_.native_alias(self_.mac), dest = world_.native_alias(order[recipient].mac);
    const auto alias = g.alloc(16); g.write(alias, local.data(), 16);
    g.call(0x100218374, {alias}); // Original lobby send-queue initialization.
    g.put<std::int32_t>(0x10074CB40 + 0x694, 1); // LobbyNet's open UDP handle (hall setup is modelled).
    const auto target = g.alloc(16); g.write(target, dest.data(), 16);
    const auto meta = g.alloc(4); g.put<std::uint8_t>(meta, recipient); g.put<std::uint8_t>(meta + 1, order.size());
    const auto entries = g.alloc(kNativeEntryStride * order.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        const auto e = entries + kNativeEntryStride * i;
        const auto id = world_.native_alias(order[i].mac);
        g.write(e, id.data(), 16);
        // Controlled synthetic D/B profiles: UTF16 name, fixed verified lengths, zero offers,
        // zero room/owner and reserved bytes, status4 (ready). No game profile fidelity claim.
        for (std::size_t c = 0; c < order[i].name.size() && c < 8; ++c) g.put<std::uint16_t>(e + 0x10 + c * 2, order[i].name[c]);
        g.put<std::uint16_t>(e + 0x22, 18);
        g.put<std::uint16_t>(e + 0x28 + 0xBA, 0xBA);
        g.put<std::uint8_t>(e + 0x28 + 0xB9, 4);
        g.put<std::uint8_t>(e + 0xE6, i);
    }
    const auto result = g.alloc(30);
    g.call_struct(0x100010F0C, {target, meta, entries}, result);
    if (!g.get<std::uint32_t>(0x100745EA0 + 0x10)) throw GuestError("original6704 builder did not enqueue");
    if (static_cast<std::int32_t>(g.call(0x100218814, {1})) != 0) throw GuestError("original lobby flush failed");
}

void NativeNode::tick() { if (object_) guest_.call(kQuestTick, {object_}); }
void NativeNode::leave_quest() { guest_.call(kQuestExit, {object_}); in_quest_ = false; }
std::vector<std::uint8_t> NativeNode::statuses() {
    std::vector<std::uint8_t> s(guest_.get<std::uint8_t>(kNativeController + 0x22));
    if (!s.empty()) guest_.read(kNativeController + 0x68, s.data(), s.size());
    return s;
}
std::uint8_t NativeNode::controller_state() { return guest_.get<std::uint8_t>(kNativeController + 0x21); }

// ------------------------------------------------------------------ PSP build
namespace {
constexpr std::uint64_t kPspSocketBackendInit = 0x088AA304;   // LobbyNet (088AC6B0) calls it with 0: adhoc (global 0x09A1D868 = 1).
constexpr std::uint64_t kPspQuestInit = 0x088AB068, kPspQuestTick = 0x088AB1CC, kPspQuestExit = 0x088AB1A0;
constexpr std::uint64_t kPspDataCallback = 0x088AB35C;
constexpr std::uint64_t kPspSystemSingleton = 0x08A632C0, kPspSystemOnlineOffset = 0xF7A57C;   // Tick 088AB1DC.
constexpr std::size_t kPspEntryStride = 0xC8;
std::string psp_elf_path() { const char* p = std::getenv("MHNET_ORIGINAL_PSP_ELF"); return p ? p : ""; }
} // namespace

PspNode::PspNode(std::shared_ptr<const std::vector<std::uint8_t>> ram, World& w, Hunter self)
    : QuestNode(w, std::move(self)), guest_(std::move(ram), self_.name), adhoc_(std::make_unique<PpssppAdhoc>(guest_, w, self_)) {
    static const auto stubs = psp_import_stubs(psp_elf_path());
    std::uint32_t lo = ~0u, hi = 0; for (const auto& s : stubs) { lo = std::min(lo, s.first); hi = std::max(hi, s.first + 8); }
    guest_.hook_range(lo, hi);
    adhoc_->install(stubs);
    guest_.replace(kPspDataCallback, "quest.data_callback", [this](Guest& g) {
        char b[64]; std::snprintf(b, sizeof b, "%s game record from index %llu (not applied)", self_.name.c_str(), static_cast<unsigned long long>(g.arg(0) & 0xff));
        world_.note(b); g.set_result(0); });
    const auto system = guest_.get<std::uint32_t>(kPspSystemSingleton);
    guest_.put<std::uint32_t>(system + kPspSystemOnlineOffset, guest_.get<std::uint32_t>(system + kPspSystemOnlineOffset) | 1);
    guest_.observe(0x088A84B4, "quest.status", [this](Guest& cpu) {
        const unsigned i = cpu.arg(1) & 0xff, value = cpu.arg(2) & 0xff;
        if (i >= 4) throw GuestError("PSP status setter index out of range");
        const auto before = cpu.get<std::uint8_t>(kPspController + 0x68 + i);
        status_events.push_back({world_.now_us, cpu.caller(), i, before, value});
        world_.note(self_.name + " status[" + std::to_string(i) + "] " + std::to_string(before) + " -> " + std::to_string(value) + " caller=" + std::to_string(cpu.caller()));
    });
    guest_.call(kPspSocketBackendInit, {0});
    if (guest_.get<std::uint32_t>(0x09A1D868) != 1) throw GuestError("PSP socket backend did not select adhoc");
}
PspNode::~PspNode() = default;

void PspNode::start_quest(const std::vector<Hunter>& order) {
    self_index_ = -1;
    for (std::size_t i = 0; i < order.size(); ++i) if (order[i].mac == self_.mac) self_index_ = static_cast<int>(i);
    if (self_index_ < 0) throw GuestError(self_.name + " is not in the quest roster");
    const auto desc = guest_.alloc(4 + kPspEntryStride * order.size());
    guest_.put<std::uint8_t>(desc, static_cast<std::uint8_t>(self_index_)); guest_.put<std::uint8_t>(desc + 1, static_cast<std::uint8_t>(order.size()));
    for (std::size_t i = 0; i < order.size(); ++i) guest_.write(desc + 4 + kPspEntryStride * i, order[i].mac.data(), 6);
    object_ = guest_.alloc(0x200);
    guest_.call(kPspQuestInit, {object_, desc});
    in_quest_ = true;
}
void PspNode::tick() { if (object_) guest_.call(kPspQuestTick, {object_}); }
void PspNode::leave_quest() { guest_.call(kPspQuestExit, {object_}); in_quest_ = false; }
std::vector<std::uint8_t> PspNode::statuses() {
    std::vector<std::uint8_t> s(guest_.get<std::uint8_t>(kPspController + 0x22));
    if (!s.empty()) guest_.read(kPspController + 0x68, s.data(), s.size());
    return s;
}
std::uint8_t PspNode::controller_state() { return guest_.get<std::uint8_t>(kPspController + 0x21); }

} // namespace og

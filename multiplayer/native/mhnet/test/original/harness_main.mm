// Phase 1 original-game behavioural harness: the iPad runs the real MHNet runtime, every hunter
// runs its own game's original QuestNet code under Unicorn. What is executed, replaced and modelled
// is listed in HARNESS.md. Test-only: built with -DMHNET_NATIVE_TESTING -DMHNET_NATIVE_NO_CONSTRUCTOR.
#import <Foundation/Foundation.h>
#include <objc/runtime.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>

#include "../../mhnet_native.h"
#include "../../mhnet_native_testing.h"
#include "../../../probe/probe_log.h"
#include "mhnet/identity.hpp"
#include "mhnet/gameplay_filter.hpp"
#include "nodes.hpp"
#include "ppsspp_adhoc.hpp"

using namespace og;
namespace mn = mhnet::native;

// ------------------------------------------------------------------ GameCenterSupport fixture
// The class the MHNet hooks are installed on: the 37 hooked selectors with the identified binary's
// type encodings (same declarations as native_host_test.mm). A call that reaches a body here was
// passed through to the "original" GameKit implementation, which does not exist on the host.
typedef struct gcPersonInfo { char name[16]; } gcPersonInfo;
typedef struct gcMatchingInfo { gcPersonInfo persons[4]; unsigned int count; } gcMatchingInfo;
static std::map<std::string, int> g_passed_through;
static void called(const char* s) { g_passed_through[s] += 1; }
@interface GameCenterSupport : NSObject
@end
@implementation GameCenterSupport
- (void)authenticatePlayer { called("authenticatePlayer"); }
- (bool)authenticated { called("authenticated"); return false; }
- (bool)isAuthenticatePlayer { called("isAuthenticatePlayer"); return false; }
- (void)localPlayerDidChange:(id)arg { (void)arg; called("localPlayerDidChange:"); }
- (int)matchMaking:(int)mode { (void)mode; called("matchMaking:"); return 0; }
- (void)matchAdditional { called("matchAdditional"); }
- (void)setPlayerGroup:(unsigned int)group { (void)group; called("setPlayerGroup:"); }
- (void)setMatchProc:(int)proc { (void)proc; called("setMatchProc:"); }
- (void)setMatchOnline:(bool)online { (void)online; called("setMatchOnline:"); }
- (int)update { called("update"); return 0; }
- (int)isFirstMatchMaking { called("isFirstMatchMaking"); return 0; }
- (void)match:(id)match player:(id)player didChangeState:(long long)state { (void)match; (void)player; (void)state; called("match:player:didChangeState:"); }
- (void)match:(id)match didFailWithError:(id)error { (void)match; (void)error; called("match:didFailWithError:"); }
- (void)deletePlayer:(const char*)name { (void)name; called("deletePlayer:"); }
- (void)deleteAllPlayerPerson { called("deleteAllPlayerPerson"); }
- (int)UdpOpen { called("UdpOpen"); return 0; }
- (void)UdpClose:(int)handle { (void)handle; called("UdpClose:"); }
- (int)sendUDP:(id)data playerID:(id)player { (void)data; (void)player; called("sendUDP:playerID:"); return 0; }
- (int)sendUDPALL:(id)data { (void)data; called("sendUDPALL:"); return 0; }
- (void)match:(id)match didReceiveData:(id)data fromPlayer:(id)player { (void)match; (void)data; (void)player; called("match:didReceiveData:fromPlayer:"); }
- (int)receiveUDP:(void*)buffer maxLength:(int)max sender:(char*)sender recvPort:(unsigned short*)port { (void)buffer; (void)max; (void)sender; (void)port; called("receiveUDP:maxLength:sender:recvPort:"); return 0; }
- (void)matchEnd { called("matchEnd"); }
- (void)matchCancel { called("matchCancel"); }
- (void)disconnect { called("disconnect"); }
- (void)setForceDisconnectFlg:(bool)value { (void)value; called("setForceDisconnectFlg:"); }
- (void)initMatchMaking { called("initMatchMaking"); }
- (void)setFirstMatchMakingFlg:(int)flag { (void)flag; called("setFirstMatchMakingFlg:"); }
- (bool)matchOnline { called("matchOnline"); return false; }
- (void)getMatchPlayers:(gcMatchingInfo*)out { called("getMatchPlayers:"); if (out) std::memset(out, 0, sizeof(*out)); }
- (bool)matchingFlg { called("matchingFlg"); return false; }
- (int)TcpOpen:(const char*)peer port:(unsigned short)port { (void)peer; (void)port; called("TcpOpen:port:"); return -1; }
- (void)TcpClose:(int)slot { (void)slot; called("TcpClose:"); }
- (int)TcpConnect:(int)slot { (void)slot; called("TcpConnect:"); return -1; }
- (int)TcpListen:(unsigned short)port { (void)port; called("TcpListen:"); return -1; }
- (int)TcpAccept:(int)slot sender:(char*)sender port:(unsigned short*)port { (void)slot; (void)sender; (void)port; called("TcpAccept:sender:port:"); return -1; }
- (int)TcpSend:(int)slot senddata:(const void*)data sendlen:(int)len { (void)slot; (void)data; (void)len; called("TcpSend:senddata:sendlen:"); return -1; }
- (int)TcpRecv:(int)slot recvdata:(void*)data recvlen:(int)len { (void)slot; (void)data; (void)len; called("TcpRecv:recvdata:recvlen:"); return -1; }
@end

namespace {

std::string hex(const void* p, std::size_t n) {
    std::string s; char b[4]; for (std::size_t i = 0; i < n; ++i) { std::snprintf(b, sizeof b, "%02x", static_cast<const std::uint8_t*>(p)[i]); s += b; }
    return s;
}
std::array<std::uint8_t, 16> alias_of(const Mac& mac) {
    mhnet::NativePeerAlias a{}; if (mhnet::encode_unicast(mac, a) != mhnet::Status::ok) throw GuestError("no alias for " + mac_text(mac));
    return a;
}
bool mac_of(const std::uint8_t* alias16, Mac& out) { return mhnet::decode_unicast(alias16, 16, out) == mhnet::Status::ok; }
int host_errno(long simnet) {
    switch (simnet) {
    case SimNet::kAgain: return EAGAIN; case SimNet::kRefused: return ECONNREFUSED; case SimNet::kReset: return ECONNRESET;
    case SimNet::kPipe: return EPIPE; case SimNet::kNotConn: return ENOTCONN; case SimNet::kInUse: return EADDRINUSE; default: return EBADF;
    }
}

// ------------------------------------------------------------------ deterministic owner stepping
// The MHNet owner runs on its own thread, exactly as in production. Its clock is the harness clock,
// and the first clock read of every owner step (BackendOwner::step reads it before anything else)
// waits for a permit from the frame loop. The owner therefore runs only while the game thread waits,
// for an exact number of steps per frame, and never concurrently with guest code or SimNet use by
// the other hunters. Game-thread clock reads (hooks) are never gated.
class GatedClock final : public mn::Clock {
public:
    explicit GatedClock(World& w) : w_(w), main_(std::this_thread::get_id()) {}
    std::uint64_t now_ms() noexcept override {
        if (std::this_thread::get_id() == main_) return w_.now_us / 1000;
        std::unique_lock<std::mutex> l(m_);
        if (released_) return w_.now_us / 1000;
        const auto done = owner_ ? owner_->stats().steps : ~0ull;
        if (!seen_ || done != last_done_) {
            cv_.wait(l, [&] { return permits_ > 0 || released_; });
            if (!released_) --permits_;
            last_done_ = owner_ ? owner_->stats().steps : 0; seen_ = true;
        }
        return w_.now_us / 1000;
    }
    // Lets the owner run `n` complete steps (none if it has not been created yet).
    void run(unsigned n) {
        if (!owner_) { auto* o = mhnet_native_test_owner(); if (!o) return; std::lock_guard<std::mutex> l(m_); owner_ = o; }
        const auto target = owner_->stats().steps + n;
        { std::lock_guard<std::mutex> l(m_); permits_ += n; }
        cv_.notify_all();
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        while (owner_->stats().steps < target) {
            owner_->wake(); std::this_thread::sleep_for(std::chrono::microseconds(20));
            if (std::chrono::steady_clock::now() > deadline) throw GuestError("MHNet owner did not complete its steps");
        }
    }
    void release() { { std::lock_guard<std::mutex> l(m_); released_ = true; } cv_.notify_all(); }
private:
    World& w_;
    std::thread::id main_;
    std::mutex m_; std::condition_variable cv_;
    mn::OwnerThread* owner_{};
    unsigned permits_{}; bool released_{}, seen_{};
    std::uint64_t last_done_{};
};

// ------------------------------------------------------------------ the iPad's OS seams on SimNet
class TcpSeam final : public mhnet::PtpSocketSyscalls {
public:
    TcpSeam(World& w, Ip host) : w_(w), host_(host) {}
    mhnet::PtpSocketCall open() noexcept override { return {w_.net.tcp_open(host_), 0}; }
    mhnet::PtpSocketCall configure(int) noexcept override { return {0, 0}; }
    mhnet::PtpSocketCall bind(int fd, mhnet::TransportEndpoint l) noexcept override { return wrap(w_.net.tcp_bind(fd, l.port)); }
    mhnet::PtpSocketCall listen(int fd) noexcept override { return wrap(w_.net.tcp_listen(fd)); }
    // A nonblocking connect() on a LAN reports EINPROGRESS; SO_ERROR then gives the result.
    mhnet::PtpSocketCall connect(int fd, mhnet::TransportEndpoint r) noexcept override {
        if (w_.net.tcp_connect(fd, {r.ipv4, r.port}) == SimNet::kRefused) refused_.insert(fd);
        return {-1, EINPROGRESS};
    }
    mhnet::PtpSocketCall connected(int fd) noexcept override {
        if (refused_.count(fd)) return {-1, ECONNREFUSED};
        return {w_.net.tcp_established(fd) ? 1 : 0, 0};
    }
    mhnet::PtpSocketCall accept(int fd, mhnet::TransportEndpoint& r) noexcept override {
        Addr a{}; const int s = w_.net.tcp_accept(fd, a); if (s < 0) return {-1, host_errno(s)};
        r = {a.ip, a.port}; return {s, 0};
    }
    mhnet::PtpSocketCall send(int fd, const std::uint8_t* d, std::size_t n) noexcept override {
        const long k = w_.net.tcp_send(fd, d, n); return k < 0 ? mhnet::PtpSocketCall{-1, host_errno(k)} : mhnet::PtpSocketCall{k, 0};
    }
    mhnet::PtpSocketCall receive(int fd, std::uint8_t* d, std::size_t cap) noexcept override {
        const long k = w_.net.tcp_recv(fd, d, cap); return k < 0 ? mhnet::PtpSocketCall{-1, host_errno(k)} : mhnet::PtpSocketCall{k, 0};
    }
    mhnet::PtpSocketCall close(int fd) noexcept override { refused_.erase(fd); return wrap(w_.net.tcp_close(fd)); }
private:
    static mhnet::PtpSocketCall wrap(int r) { return r < 0 ? mhnet::PtpSocketCall{-1, host_errno(r)} : mhnet::PtpSocketCall{0, 0}; }
    World& w_; Ip host_; std::set<int> refused_;
};

class UdpSeam final : public mhnet::PdpSocketSyscalls {
public:
    UdpSeam(World& w, Ip host) : w_(w), host_(host) {}
    mhnet::PdpSocketCall open() noexcept override { return {w_.net.udp_open(host_), 0}; }
    mhnet::PdpSocketCall configure(int) noexcept override { return {0, 0}; }
    mhnet::PdpSocketCall bind(int fd, mhnet::TransportEndpoint l) noexcept override { const int r = w_.net.udp_bind(fd, l.port); return r < 0 ? mhnet::PdpSocketCall{-1, host_errno(r)} : mhnet::PdpSocketCall{0, 0}; }
    mhnet::PdpSocketCall local(int fd, mhnet::TransportEndpoint& out) noexcept override {
        const auto a = w_.net.udp_local(fd); if (!a) return {-1, EBADF}; out = {a->ip, a->port}; return {0, 0};
    }
    mhnet::PdpSocketCall send(int fd, mhnet::TransportEndpoint r, const std::uint8_t* d, std::size_t n) noexcept override {
        const long k = w_.net.udp_send(fd, {r.ipv4, r.port}, d, n); return k < 0 ? mhnet::PdpSocketCall{-1, host_errno(k)} : mhnet::PdpSocketCall{k, 0};
    }
    mhnet::PdpSocketRead receive(int fd, std::uint8_t* d, std::size_t cap) noexcept override {
        auto g = w_.net.udp_recv(fd); if (!g) return {{-1, EAGAIN}, {}, false, false};
        const auto k = std::min(cap, g->bytes.size()); std::copy_n(g->bytes.begin(), k, d);
        return {{static_cast<std::int64_t>(k), 0}, {g->from.ip, g->from.port}, true, k < g->bytes.size()};
    }
    mhnet::PdpSocketCall close(int fd) noexcept override { const int r = w_.net.udp_close(fd); return r < 0 ? mhnet::PdpSocketCall{-1, host_errno(r)} : mhnet::PdpSocketCall{0, 0}; }
private:
    World& w_; Ip host_;
};

// The PRO server as seen by the iPad's MHNet client: the protocol as PPSSPP's adhoc server speaks it
// (login 144 B, connect 9 B, ping/disconnect 1 B; server connect 139 B, disconnect 5 B, BSSID 7 B).
// Membership is the shared World PRO group, so the PSPs and the iPad see the same changes.
class ProSeam final : public mhnet::ControlSocketSyscalls {
public:
    ProSeam(World& w, Hunter self, Ip server) : w_(w), self_(std::move(self)), server_(server) {}
    mhnet::SocketCall open() noexcept override { Conn c; c.fd = next_fd_; c.open = true; conns_.push_back(c); return {next_fd_++, 0}; }
    mhnet::SocketCall nonblocking(int) noexcept override { return {0, 0}; }
    mhnet::SocketCall close_on_exec(int) noexcept override { return {0, 0}; }
    mhnet::SocketCall no_sigpipe(int) noexcept override { return {0, 0}; }
    mhnet::SocketCall bind(int, mhnet::TransportEndpoint) noexcept override { return {0, 0}; }
    mhnet::SocketCall connect(int, mhnet::TransportEndpoint) noexcept override { return {-1, EINPROGRESS}; }
    mhnet::SocketCall poll(int fd, bool read, bool write, mhnet::SocketReady& out) noexcept override {
        auto* c = find(fd); if (!c || !c->open) return {-1, EBADF};
        sync(*c); out = {read && !c->in.empty(), write, false, false}; return {1, 0};
    }
    mhnet::SocketCall socket_error(int) noexcept override { return {0, 0}; }
    mhnet::SocketCall peer(int, mhnet::TransportEndpoint& out) noexcept override { out = {server_, 27312}; return {0, 0}; }
    mhnet::SocketCall local(int fd, mhnet::TransportEndpoint& out) noexcept override { out = {self_.ip, static_cast<std::uint16_t>(50000 + fd)}; return {0, 0}; }
    mhnet::SocketCall send(int fd, const std::uint8_t* d, std::size_t n) noexcept override {
        auto* c = find(fd); if (!c || !c->open) return {-1, EBADF};
        c->out.insert(c->out.end(), d, d + n);
        while (!c->out.empty()) {
            const auto op = c->out[0]; const std::size_t need = op == 1 ? 144 : op == 2 ? 9 : 1;
            if (c->out.size() < need) break;
            if (op == 2 && !c->joined) { c->joined = true; w_.pro.join({self_.name, self_.mac, self_.ip}); w_.note(self_.name + " PRO connect (MHNet)"); }
            if (op == 3) depart(*c, "PRO disconnect (MHNet)");
            c->out.erase(c->out.begin(), c->out.begin() + static_cast<std::ptrdiff_t>(need));
        }
        return {static_cast<std::int64_t>(n), 0};
    }
    mhnet::SocketCall receive(int fd, std::uint8_t* d, std::size_t n) noexcept override {
        auto* c = find(fd); if (!c || !c->open) return {-1, EBADF};
        sync(*c); if (c->in.empty()) return {-1, EAGAIN};
        const auto k = std::min(n, c->in.size()); std::copy_n(c->in.begin(), k, d);
        c->in.erase(c->in.begin(), c->in.begin() + static_cast<std::ptrdiff_t>(k)); return {static_cast<std::int64_t>(k), 0};
    }
    mhnet::SocketCall close(int fd) noexcept override {
        auto* c = find(fd); if (!c || !c->open) return {-1, EBADF};
        depart(*c, "PRO socket closed (MHNet)"); c->open = false; return {0, 0};
    }
    std::uint64_t announcements{};
private:
    struct Conn { int fd{}; bool open{}; bool joined{}, bssid{}; std::vector<std::uint8_t> out, in; std::map<Mac, Ip> announced; };
    Conn* find(int fd) { for (auto& c : conns_) if (c.fd == fd) return &c; return nullptr; }
    void depart(Conn& c, const char* why) { if (!c.joined) return; c.joined = false; w_.pro.leave(self_.mac, w_.now_us); w_.note(self_.name + " " + why); }
    void sync(Conn& c) {
        if (!c.joined) return;
        for (const auto& m : w_.pro.members) {
            if (m.mac == self_.mac || c.announced.count(m.mac)) continue;
            std::vector<std::uint8_t> b(139, 0); b[0] = 2; std::copy_n(m.nickname.begin(), std::min<std::size_t>(m.nickname.size(), 127), b.begin() + 1);
            std::copy(m.mac.begin(), m.mac.end(), b.begin() + 129); std::copy(m.ip.begin(), m.ip.end(), b.begin() + 135);
            c.in.insert(c.in.end(), b.begin(), b.end()); c.announced[m.mac] = m.ip; ++announcements;
        }
        for (auto it = c.announced.begin(); it != c.announced.end();) {
            if (w_.pro.by_mac(it->first)) { ++it; continue; }
            const std::uint8_t b[5] = {3, it->second[0], it->second[1], it->second[2], it->second[3]};
            c.in.insert(c.in.end(), b, b + 5); it = c.announced.erase(it); ++announcements;
        }
        if (!c.bssid) { const std::uint8_t b[7] = {6, 2, 0x4d, 0x48, 0, 0, 9}; c.in.insert(c.in.end(), b, b + 7); c.bssid = true; }
    }
    World& w_; Hunter self_; Ip server_; std::vector<Conn> conns_; int next_fd_{100};
};

class Interfaces final : public mhnet::LocalInterfaceSource {
public:
    explicit Interfaces(Ip ip) : ip_(ip) {}
    mhnet::Status list(mhnet::LocalInterfaceList& out) noexcept override {
        mhnet::LocalInterfaceList l{}; l.entries[0] = {{127, 0, 0, 1}, true, true, true}; l.entries[1] = {ip_, true, true, false}; l.count = 2;
        out = l; return mhnet::Status::ok;
    }
private:
    Ip ip_;
};

// ------------------------------------------------------------------ GameKit receivers
// The iPad: every GameCenterSupport message from the game is sent to the hooked class, so the real
// MHNet hook, adapter, stream slots and owner handle it. Pointer arguments are copied between guest
// and host memory; nothing is interpreted here.
class SubjectBackend final : public GameCenterBackend {
public:
    explicit SubjectBackend(GameCenterSupport* g) : g_(g) {}
    std::vector<std::string> deletions;   // deletePlayer: names, as hex.
    bool message(NativeNode& node, const std::string& sel, std::uint64_t& r) override {
        auto& G = node.guest();
        const auto a2 = G.arg(2), a3 = G.arg(3), a4 = G.arg(4);
        auto ret = [&](long long v) { r = static_cast<std::uint64_t>(v); return true; };
        if (sel == "getMatchPlayers:") { gcMatchingInfo info{}; [g_ getMatchPlayers:&info]; if (a2) G.write(a2, &info, sizeof info); return ret(0); }
        if (sel == "deletePlayer:") { char name[16]{}; if (a2) G.read(a2, name, 16); deletions.push_back(hex(name, 12)); [g_ deletePlayer:a2 ? name : nullptr]; return ret(0); }
        if (sel == "TcpOpen:port:") { char peer[16]{}; if (a2) G.read(a2, peer, 16); return ret([g_ TcpOpen:a2 ? peer : nullptr port:static_cast<unsigned short>(a3)]); }
        if (sel == "TcpListen:") return ret([g_ TcpListen:static_cast<unsigned short>(a2)]);
        if (sel == "TcpConnect:") return ret([g_ TcpConnect:static_cast<int>(a2)]);
        if (sel == "TcpClose:") { [g_ TcpClose:static_cast<int>(a2)]; return ret(0); }
        if (sel == "TcpAccept:sender:port:") {
            char sender[16]{}; unsigned short port{};
            const int k = [g_ TcpAccept:static_cast<int>(a2) sender:a3 ? sender : nullptr port:a4 ? &port : nullptr];
            if (a3) G.write(a3, sender, 16);
            if (a4) G.put<std::uint16_t>(a4, port);
            return ret(k);
        }
        if (sel == "TcpSend:senddata:sendlen:") {
            const int len = static_cast<int>(a4); std::vector<std::uint8_t> b(len > 0 ? static_cast<std::size_t>(len) : 0);
            if (!b.empty() && a3) G.read(a3, b.data(), b.size());
            return ret([g_ TcpSend:static_cast<int>(a2) senddata:a3 ? b.data() : nullptr sendlen:len]);
        }
        if (sel == "TcpRecv:recvdata:recvlen:") {
            const int len = static_cast<int>(a4); std::vector<std::uint8_t> b(len > 0 ? static_cast<std::size_t>(len) : 0);
            const int k = [g_ TcpRecv:static_cast<int>(a2) recvdata:a3 ? b.data() : nullptr recvlen:len];
            if (k > 0 && a3) G.write(a3, b.data(), static_cast<std::size_t>(k));
            return ret(k);
        }
        if (sel == "UdpOpen") return ret([g_ UdpOpen]);
        if (sel == "UdpClose:") { [g_ UdpClose:static_cast<int>(a2)]; return ret(0); }
        if (sel == "sendUDP:playerID:") return ret([g_ sendUDP:data(node, a2) playerID:text(node, a3)]);
        if (sel == "sendUDPALL:") return ret([g_ sendUDPALL:data(node, a2)]);
        if (sel == "receiveUDP:maxLength:sender:recvPort:") {
            const int max = static_cast<int>(a3); std::vector<std::uint8_t> b(max > 0 ? static_cast<std::size_t>(max) : 0); char sender[16]{}; unsigned short port{};
            const auto a5 = G.arg(5);
            const int k = [g_ receiveUDP:a2 ? b.data() : nullptr maxLength:max sender:a4 ? sender : nullptr recvPort:a5 ? &port : nullptr];
            if (k > 0 && a2) G.write(a2, b.data(), static_cast<std::size_t>(std::min(k, max)));
            if (a4) G.write(a4, sender, 16);
            if (a5) G.put<std::uint16_t>(a5, port);
            return ret(k);
        }
        if (sel == "matchingFlg") return ret([g_ matchingFlg] ? 1 : 0);
        if (sel == "matchOnline") return ret([g_ matchOnline] ? 1 : 0);
        if (sel == "isFirstMatchMaking") return ret([g_ isFirstMatchMaking]);
        return false;
    }
private:
    // Real Foundation objects for the hooks, built from the guest's NSData/NSString objects.
    static NSData* data(NativeNode& n, std::uint64_t id) {
        auto it = n.objects.find(id); if (it == n.objects.end() || it->second.kind != "NSMutableData") throw GuestError("sendUDP without guest NSData");
        std::vector<std::uint8_t> b(it->second.length); if (!b.empty()) n.guest().read(it->second.buffer, b.data(), b.size());
        return [NSData dataWithBytes:b.data() length:b.size()];
    }
    static NSString* text(NativeNode& n, std::uint64_t id) {
        auto it = n.objects.find(id); if (it == n.objects.end() || it->second.kind != "NSString") throw GuestError("sendUDP without guest NSString");
        return [NSString stringWithUTF8String:it->second.text.c_str()];
    }
    GameCenterSupport* g_;
};

// Other iOS hunters. One process holds one MHNet runtime, so the other iPhones/iPads do not run
// MHNet: this edge gives their game the same GameKit contract (NativeStreamSlots semantics and the
// original selector return values, ORIGINAL_MULTIPLAYER_LOGIC.md) directly on SimNet. It is a MODEL
// of MHNet's game-facing behaviour (HARNESS.md, "Peer edge"); their QuestNet code is original.
class PeerEdge final : public GameCenterBackend {
public:
    PeerEdge(World& w, Hunter self) : w_(w), self_(std::move(self)) {}
    std::vector<std::string> deletions;
    // Phase 2 MHNet contract (modelled): the hall roster is PRO membership. The game's deletePlayer:
    // is advisory for a PRO member; the adapter's 0x6205-departure exception is not modelled here
    // because this edge has no hall (lobby) path.
    std::vector<Mac> roster() {
        std::vector<Mac> r{self_.mac};
        for (const auto& m : w_.pro.members) if (m.mac != self_.mac && r.size() < 4) r.push_back(m.mac);
        return r;
    }
    bool message(NativeNode& node, const std::string& sel, std::uint64_t& r) override {
        auto& G = node.guest();
        const auto a2 = G.arg(2), a3 = G.arg(3), a4 = G.arg(4);
        auto ret = [&](long long v) { r = static_cast<std::uint64_t>(v); return true; };
        if (sel == "getMatchPlayers:") {
            gcMatchingInfo info{}; const auto ro = roster();
            for (std::size_t i = 0; i < ro.size(); ++i) { const auto a = alias_of(ro[i]); std::memcpy(info.persons[i].name, a.data(), 16); }
            info.count = static_cast<unsigned>(ro.size()); if (a2) G.write(a2, &info, sizeof info); return ret(0);
        }
        if (sel == "deletePlayer:") {
            std::uint8_t name[16]{}; if (a2) G.read(a2, name, 16); Mac m{};
            deletions.push_back(hex(name, 12)); (void)mac_of(name, m);
            w_.note(self_.name + " game deletePlayer: " + hex(name, 12) + " (advisory: PRO decides)"); return ret(0);
        }
        if (sel == "matchingFlg") return ret(1);
        if (sel == "UdpOpen") { const int s = w_.net.udp_open(self_.ip); if (w_.net.udp_bind(s, 20001)) throw GuestError("peer UDP bind failed"); udp_ = s; return ret(2); }
        if (sel == "UdpClose:") { if (udp_ >= 0) w_.net.udp_close(udp_); udp_ = -1; return ret(0); }
        if (sel == "TcpListen:") { const int s = claim(1, static_cast<std::uint16_t>(a2)); if (s >= 0) { auto& t = slots_[s]; t.listen = w_.net.tcp_open(self_.ip); if (w_.net.tcp_bind(t.listen, t.port) == 0) w_.net.tcp_listen(t.listen); } return ret(s); }
        if (sel == "TcpOpen:port:") { const int s = claim(2, static_cast<std::uint16_t>(a3)); if (s >= 0 && a2) { G.read(a2, slots_[s].peer.data(), 16); slots_[s].has_peer = true; } return ret(s); }
        if (sel == "receiveUDP:maxLength:sender:recvPort:") {
            if (udp_ < 0) return ret(0);
            auto d = w_.net.udp_recv(udp_); if (!d) return ret(0);
            const auto* peer = w_.pro.by_ip(d->from.ip); if (!peer) return ret(0);
            mhnet::TransportBytes native; mhnet::GameplayFilterStats stats;
            const mhnet::GameplayFilterContext context{mhnet::LobbyDirection::psp_to_native, static_cast<std::uint8_t>(w_.pro.members.size())};
            if (mhnet::filter_gameplay_frame(context, {d->bytes.data(), d->bytes.size()}, native, stats) != mhnet::Status::ok) throw GuestError("peer UDP filter rejected frame");
            const auto n = std::min<std::size_t>(a3, native.size());
            if (n && a2) G.write(a2, native.data(), n);
            const auto alias = alias_of(peer->mac);
            if (a4) G.write(a4, alias.data(), 16);
            if (G.arg(5)) G.put<std::uint16_t>(G.arg(5), d->from.port);
            return ret(n);
        }
        if (sel == "sendUDPALL:" || sel == "sendUDP:playerID:") {
            const auto it = node.objects.find(a2);
            if (it == node.objects.end() || it->second.length < 4 || udp_ < 0) throw GuestError("peer invalid UDP envelope");
            std::vector<std::uint8_t> b(it->second.length); G.read(it->second.buffer, b.data(), b.size());
            if (b[0] || (b[2] | (unsigned(b[3]) << 8)) != 20001) throw GuestError("peer UDP port/type not modelled");
            mhnet::TransportBytes wire; mhnet::GameplayFilterStats stats;
            const mhnet::GameplayFilterContext context{mhnet::LobbyDirection::native_to_psp, static_cast<std::uint8_t>(w_.pro.members.size())};
            if (mhnet::filter_gameplay_frame(context, {b.data() + 4, b.size() - 4}, wire, stats) != mhnet::Status::ok) throw GuestError("peer UDP filter rejected output");
            if (wire.empty()) return ret(0);
            Ip dest{255, 255, 255, 255};
            if (sel == "sendUDP:playerID:") {
                const auto text = node.objects.find(a3); if (text == node.objects.end()) throw GuestError("peer missing UDP destination");
                std::array<std::uint8_t, 16> alias{}; std::copy_n(text->second.text.begin(), std::min<std::size_t>(12, text->second.text.size()), alias.begin());
                Mac mac{}; const auto* peer = mac_of(alias.data(), mac) ? w_.pro.by_mac(mac) : nullptr;
                if (!peer) throw GuestError("peer unknown UDP destination");
                dest = peer->ip;
            }
            return ret(w_.net.udp_send(udp_, {dest, 20001}, wire.data(), wire.size()) < 0 ? 1 : 0);
        }
        Slot* t = slot(static_cast<int>(a2));
        if (sel == "TcpClose:") { if (t) { if (t->sock >= 0) w_.net.tcp_close(t->sock); if (t->listen >= 0) w_.net.tcp_close(t->listen); *t = Slot{}; } return ret(0); }
        if (sel == "TcpConnect:") {
            if (!t) return ret(-1);
            if (!t->has_peer) return ret(-3);
            if (t->state == 3) return ret(1);
            if (t->state == 2 && t->sock < 0) {
                Mac m{}; const ProMember* p = mac_of(t->peer.data(), m) ? w_.pro.by_mac(m) : nullptr;
                if (p) { t->sock = w_.net.tcp_open(self_.ip); if (w_.net.tcp_connect(t->sock, {p->ip, t->port}) == 0) t->state = 3; else { w_.net.tcp_close(t->sock); t->sock = -1; } }
            }
            return ret(0);   // MHNet: pending until the owner reports the connection.
        }
        if (sel == "TcpAccept:sender:port:") {
            if (!t) return ret(-1);
            if (t->state == 1 && t->listen >= 0) {
                Addr peer{}; const int s = w_.net.tcp_accept(t->listen, peer);
                const ProMember* p = s >= 0 ? w_.pro.by_ip(peer.ip) : nullptr;
                if (p) { t->sock = s; t->peer = alias_of(p->mac); t->has_peer = true; t->state = 3; } else if (s >= 0) w_.net.tcp_close(s);
            }
            if (t->state != 3 || t->accept_reported || !a3 || !a4) return ret(0);
            G.write(a3, t->peer.data(), 16); G.put<std::uint16_t>(a4, t->port); t->accept_reported = true; return ret(1);
        }
        if (sel == "TcpSend:senddata:sendlen:") {
            if (!t || (t->state != 3 && t->state != 4)) return ret(-1);
            const int len = static_cast<int>(a4);
            // Phase 2 liveness contract (modelled): an ended stream to a current PRO member accepts
            // and discards (0); failure (1) only once PRO no longer lists the peer.
            const bool member = peer_member(*t);
            if (t->state == 4) return ret(member && len > 0 ? 0 : 1);
            if (len <= 0 || !a3) return ret(1);
            std::vector<std::uint8_t> b(static_cast<std::size_t>(len)); G.read(a3, b.data(), b.size());
            const long k = w_.net.tcp_send(t->sock, b.data(), b.size());
            if (k < 0 && k != SimNet::kAgain) { t->state = 4; t->remote_closed = true; return ret(member ? 0 : 1); }
            return ret(k < 0 ? 1 : 0);
        }
        if (sel == "TcpRecv:recvdata:recvlen:") {
            if (!t || (t->state != 3 && t->state != 4)) return ret(-1);
            const int len = static_cast<int>(a4); if (len <= 0 || !a3 || t->sock < 0) return ret(0);
            std::vector<std::uint8_t> b(static_cast<std::size_t>(len)); const long k = w_.net.tcp_recv(t->sock, b.data(), b.size());
            if (k > 0) { G.write(a3, b.data(), static_cast<std::size_t>(k)); return ret(k); }
            if ((k == 0 || k == SimNet::kReset) && t->state == 3) { t->state = 4; t->remote_closed = true; w_.note(self_.name + " stream to " + hex(t->peer.data(), 12) + (k == 0 ? " ended (FIN)" : " reset")); }
            return ret(0);
        }
        return false;
    }
private:
    struct Slot { int state{}; std::uint16_t port{}; std::array<std::uint8_t, 16> peer{}; bool has_peer{}, accept_reported{}, remote_closed{}; int sock{-1}, listen{-1}; };
    int claim(int state, std::uint16_t port) { for (int i = 0; i < 16; ++i) if (!slots_[i].state) { slots_[i] = Slot{}; slots_[i].state = state; slots_[i].port = port; return i; } return -1; }
    Slot* slot(int s) { return s >= 0 && s < 16 && slots_[s].state ? &slots_[s] : nullptr; }
    bool peer_member(const Slot& t) const { Mac m{}; return t.has_peer && mac_of(t.peer.data(), m) && w_.pro.by_mac(m); }
    World& w_; Hunter self_; std::array<Slot, 16> slots_{}; int udp_{-1};
};

// ------------------------------------------------------------------ scenario runner
struct Images {
    std::shared_ptr<const MachImage> ios;
    std::shared_ptr<const std::vector<std::uint8_t>> psp;
};

std::string g_artifacts;
int g_failures = 0;
std::vector<std::string> g_summary;
void expect(bool ok, const std::string& what) { if (!ok) ++g_failures; g_summary.push_back(std::string(ok ? "PASS " : "FAIL ") + what); std::printf("  %s %s\n", ok ? "PASS" : "FAIL", what.c_str()); }

struct Member { std::string name; bool psp{}; };

class Run {
public:
    Run(const Images& img, const std::vector<Member>& members, GameCenterSupport* g, bool verbose) : img_(img), g_(g) {
        w_.verbose = verbose;
        w_.native_alias = [](const Mac& m) { return alias_of(m); };
        for (std::size_t i = 0; i < members.size(); ++i) {
            Hunter h{members[i].name, {0x02, 0x4d, 0x48, 0x00, 0x00, static_cast<std::uint8_t>(0x10 + i)}, {10, 0, 0, static_cast<std::uint8_t>(20 + i)}, members[i].psp};
            w_.net.add_host(h.ip); hunters_.push_back(h);
        }
        if (hunters_[0].psp) throw GuestError("the first hunter is the iPad running MHNet");
        clock_ = new GatedClock(w_);                     // Leaked with the runtime that references it.
        subject_backend_ = std::make_unique<SubjectBackend>(g_);
        for (std::size_t i = 0; i < hunters_.size(); ++i) {
            const auto& h = hunters_[i];
            if (h.psp) { nodes_.push_back(std::make_unique<PspNode>(img_.psp, w_, h)); continue; }
            GameCenterBackend* b = subject_backend_.get();
            if (i) { edges_.push_back(std::make_unique<PeerEdge>(w_, h)); b = edges_.back().get(); }
            nodes_.push_back(std::make_unique<NativeNode>(img_.ios, w_, h, *b));
        }
        for (std::size_t i = 1; i < hunters_.size(); ++i) w_.pro.join({hunters_[i].name, hunters_[i].mac, hunters_[i].ip});
    }
    ~Run() {
        // Stop while World and its socket seams still exist (the runtime retains references).
        clock_->release();
        if (auto* owner = mhnet_native_test_owner()) (void)owner->stop();
        mhnet_probe::flush_wait(1000);
        const auto path = g_artifacts + "/events.txt";
        if (FILE* f = std::fopen(path.c_str(), "wx")) { for (const auto& e : w_.log) std::fprintf(f, "%s\n", e.c_str()); std::fclose(f); }
    }
    World& world() { return w_; }
    QuestNode& node(std::size_t i) { return *nodes_[i]; }
    const Hunter& hunter(std::size_t i) const { return hunters_[i]; }
    std::size_t size() const { return hunters_.size(); }
    PeerEdge* edge(std::size_t i) { std::size_t k = 0; for (std::size_t j = 1; j < hunters_.size(); ++j) if (!hunters_[j].psp) { if (j == i) return edges_[k].get(); ++k; } return nullptr; }
    SubjectBackend& subject() { return *subject_backend_; }

    // The iPad's MHNet runtime, configured as an installed IPA would be (questnet on).
    void start_mhnet() {
        const auto& me = hunters_[0];
        char cfg[512];
        std::snprintf(cfg, sizeof cfg, "{ \"schema\": 1, \"lobby_udp\": \"bidirectional\", \"questnet\": true, \"server\": \"10.0.0.1\", \"port\": 27312, \"local\": \"%s\","
                      " \"mac\": \"%02x:%02x:%02x:%02x:%02x:%02x\", \"nickname\": \"%s\", \"halls\": { \"24000\": \"MHP2Q000\" } }",
                      ip_text(me.ip).c_str(), me.mac[0], me.mac[1], me.mac[2], me.mac[3], me.mac[4], me.mac[5], me.name.c_str());
        const auto path = g_artifacts + "/mhnet-" + me.name + ".json";
        FILE* f = std::fopen(path.c_str(), "wb"); std::fputs(cfg, f); std::fclose(f);
        tcp_ = new TcpSeam(w_, me.ip); udp_ = new UdpSeam(w_, me.ip); pro_ = new ProSeam(w_, me, {10, 0, 0, 1}); ifs_ = new Interfaces(me.ip);   // Leaked with the runtime.
        MHNetNativeTestEnvironment e;
        e.config_path = path; e.calls = pro_; e.interfaces = ifs_; e.clock = clock_;
        e.thread.busy_interval_ms = 1000; e.thread.idle_interval_ms = 1000;   // Maximum allowed; a timed wake-up still waits at the clock gate.
        e.lobby_mode = mn::LobbyUdpMode::bidirectional; e.udp_calls = udp_; e.questnet = true; e.tcp_calls = tcp_;
        if (!mhnet_native_test_reset_runtime(e)) throw GuestError("MHNet runtime reset failed");
        [g_ authenticatePlayer];
    }
    // Hall entry as the game's wrapper 0x100456A58 performs it, then the hall task's polling.
    bool enter_hall() {
        [g_ setPlayerGroup:24000]; [g_ setMatchOnline:true]; [g_ setFirstMatchMakingFlg:0]; [g_ setMatchProc:1];
        for (int f = 0; f < 600; ++f) {
            frame(false);
            (void)[g_ update];
            if ([g_ isFirstMatchMaking] == mn::kFlagSuccess) {
                // LobbyNet opens its hall UDP endpoint before QuestNet starts. The owner services
                // streams only after that endpoint's receive-ready barrier has activated.
                if ([g_ UdpOpen] != 1) throw GuestError("hall UdpOpen failed");
                for (int step = 0; step < 20; ++step) {
                    frame(false);
                    mn::ReceiveContext c;
                    auto* a = mhnet_native_test_adapter();
                    if (a->receive_request(c) && a->receive_ready(c)) {
                        w_.note(hunters_[0].name + " hall matched and receive-ready (MHNet)"); return true;
                    }
                }
                throw GuestError("hall receive-ready barrier did not activate");
            }
        }
        auto* a = mhnet_native_test_adapter(); auto* o = mhnet_native_test_owner();
        std::printf("     hall entry failed: adapter mode=%d attempt=%d owner=%s steps=%llu phase=%d\n", a ? static_cast<int>(a->mode()) : -1,
                    a ? static_cast<int>(a->attempt_state()) : -1, o ? "yes" : "no", o ? static_cast<unsigned long long>(o->stats().steps) : 0ull, o ? static_cast<int>(o->view().phase) : -1);
        return false;
    }
    std::vector<Mac> subject_roster() {
        gcMatchingInfo info{}; [g_ getMatchPlayers:&info]; std::vector<Mac> r;
        for (unsigned i = 1; i < info.count && i < 4; ++i) { Mac m{}; if (mac_of(reinterpret_cast<const std::uint8_t*>(info.persons[i].name), m)) r.push_back(m); }
        return r;
    }
    void start_quest() {
        // Execute the original native producer and original lobby flush into the real MHNet
        // hooks/codec/owner. Other nodes' LobbyNet remains modelled; inspect the actual PSP wire
        // output before supplying the independently assembled controller descriptors.
        auto& native = static_cast<NativeNode&>(*nodes_[0]);
        for (std::size_t i = 1; i < hunters_.size(); ++i) {
            const int udp = w_.net.udp_open(hunters_[i].ip);
            if (w_.net.udp_bind(udp, 10000)) throw GuestError("roster receiver bind failed");
            native.emit_roster(hunters_, i);
            for (int n = 0; n < 4; ++n) frame(false);
            auto d = w_.net.udp_recv(udp); w_.net.udp_close(udp);
            const std::size_t expected = 24 + 2 + 193 * hunters_.size();
            expect(d && d->bytes.size() == expected && d->bytes[6] == 0x67 && d->bytes[7] == 4 &&
                   d->bytes[24] == i && d->bytes[25] == hunters_.size(),
                   "original6704 through MHNet reaches " + hunters_[i].name + " with indexed PSP roster");
            if (!d) throw GuestError("no translated6704 output");
            const auto path = g_artifacts + "/6704-" + hunters_[i].name + ".bin";
            if (FILE* f = std::fopen(path.c_str(), "wx")) { std::fwrite(d->bytes.data(), 1, d->bytes.size(), f); std::fclose(f); }
        }
        expect(mhnet_native_test_owner()->stats().quest_participants == hunters_.size(), "MHNet participant count comes from original6704");
        for (auto& n : nodes_) n->start_quest(hunters_);
        w_.note("quest started: " + std::to_string(hunters_.size()) + " hunters");
    }
    // One game frame: every hunter's QuestNet tick, then two MHNet owner iterations.
    void frame(bool quest = true) {
        w_.now_us += 16667;
        if (quest) for (auto& n : nodes_) if (n->in_quest() && !(suspend_psp_ticks && n->self().psp)) n->tick();
        clock_->run(2);
    }
    bool suspend_psp_ticks{}; // Negative control: withhold PSP execution, never rewrite a vector.
    void frames(int n) { for (int i = 0; i < n; ++i) frame(); }
    std::string name_of(const Mac& m) const { for (const auto& h : hunters_) if (h.mac == m) return h.name; return mac_text(m); }
    std::string name_of_alias(const std::string& hex12) const { for (const auto& h : hunters_) if (hex(alias_of(h.mac).data(), 12) == hex12) return h.name; return hex12; }
    void report(const char* title) {
        std::printf("  -- %s (t=%.3f s)\n", title, static_cast<double>(w_.now_us) / 1e6);
        std::string pro = "     PRO group:"; for (const auto& m : w_.pro.members) pro += " " + m.nickname; std::printf("%s\n", pro.c_str());
        std::string hall = "     iPad hall roster (getMatchPlayers:):"; for (const auto& m : subject_roster()) hall += " " + name_of(m); std::printf("%s\n", hall.c_str());
        for (std::size_t i = 0; i < nodes_.size(); ++i) {
            auto& n = *nodes_[i]; std::string s;
            if (n.in_quest()) { const auto st = n.statuses(); for (std::size_t k = 0; k < st.size(); ++k) s += " " + hunters_[k].name + "=" + std::to_string(st[k]); }
            std::printf("     %-7s %s quest=%s state=%u fail=%02x depart=%02x%s\n", hunters_[i].name.c_str(), hunters_[i].psp ? "PSP " : "iOS ",
                        n.in_quest() ? "in" : "out", n.in_quest() ? n.controller_state() : 0, n.in_quest() ? n.failure_bits() : 0, n.in_quest() ? n.departure_bits() : 0, s.c_str());
        }
    }
private:
    const Images& img_;
    GameCenterSupport* g_;
    World w_;
    std::vector<Hunter> hunters_;
    std::vector<std::unique_ptr<QuestNode>> nodes_;
    std::vector<std::unique_ptr<PeerEdge>> edges_;
    std::unique_ptr<SubjectBackend> subject_backend_;
    GatedClock* clock_{};
    TcpSeam* tcp_{}; UdpSeam* udp_{}; ProSeam* pro_{}; Interfaces* ifs_{};
};

// Phase 2 property: PRO membership is authoritative for the iPad's hall roster. getMatchPlayers:
// lists exactly the PRO members other than the iPad, whatever the games decided about a quest.
bool hall_matches_pro(Run& run) {
    const auto r = run.subject_roster(); std::set<Mac> hall(r.begin(), r.end()), pro;
    for (const auto& m : run.world().pro.members) if (m.mac != run.hunter(0).mac) pro.insert(m.mac);
    return hall == pro && r.size() == pro.size();
}
bool edges_match_pro(Run& run) {
    for (std::size_t i = 1; i < run.size(); ++i) if (auto* e = run.edge(i)) {
        const auto r = e->roster(); std::set<Mac> seen(r.begin(), r.end()), pro;
        for (const auto& m : run.world().pro.members) pro.insert(m.mac);
        if (seen != pro) return false;
    }
    return true;
}
bool quest_connected(Run& run, std::size_t i) {
    const auto st = run.node(i).statuses();
    return run.node(i).controller_state() == 4 && st.size() == run.size() && std::all_of(st.begin(), st.end(), [](auto v) { return v == 3 || v == 4; });
}
void connect_quest(Run& run, const std::string& label) {
    run.start_quest();
    run.frames(600);
    run.report((label + ": 10 s after quest start").c_str());
    for (std::size_t i = 0; i < run.size(); ++i)
        expect(quest_connected(run, i), label + ": " + run.hunter(i).name + " original quest connected without failed participants");
    expect(hall_matches_pro(run), label + ": iPad hall roster equals PRO membership");
}
// One hunter returns to the hall (original QuestNet exit); its PRO membership stays.
void return_to_hall(Run& run, std::size_t who, const std::string& label) {
    run.node(who).leave_quest();
    run.world().note(run.hunter(who).name + " original QuestNet exit; PRO membership unchanged");
    run.frames(180);
    run.report((label + ": 3 s after " + run.hunter(who).name + " quest exit").c_str());
    expect(run.world().pro.members.size() == run.size(), label + ": all hunters remain PRO members after " + run.hunter(who).name + " quest exit");
    expect(hall_matches_pro(run), label + ": iPad hall roster equals PRO membership after " + run.hunter(who).name + " quest exit");
    expect(edges_match_pro(run), label + ": iOS peer edges list every PRO member after " + run.hunter(who).name + " quest exit");
}
// Every hunter back in the hall: the hall rosters agree with PRO again (hall resynchronization).
void hall_resync(Run& run, const std::string& label) {
    for (std::size_t i = 0; i < run.size(); ++i) expect(!run.node(i).in_quest(), label + ": " + run.hunter(i).name + " back in the hall");
    run.frames(60);
    expect(hall_matches_pro(run) && run.subject_roster().size() + 1 == run.world().pro.members.size(), label + ": iPad hall roster resynchronized with PRO");
    expect(edges_match_pro(run), label + ": iOS peer edges resynchronized with PRO");
}
// Genuine disconnection: the hunter's game tears down QuestNet (sockets closed) and it leaves PRO.
// Then it rejoins PRO. MHNet must remove it, report the stream failure, and list it again.
void disconnect_and_rejoin(Run& run, std::size_t who, const std::string& label) {
    auto* owner = mhnet_native_test_owner();
    const auto broken = owner->stats().stream_broken;
    const auto& h = run.hunter(who);
    run.node(who).leave_quest();
    run.world().pro.leave(h.mac, run.world().now_us);
    run.world().note(h.name + " genuine disconnect: QuestNet teardown and PRO leave");
    run.frames(180);
    run.report((label + ": 3 s after " + h.name + " disconnect").c_str());
    const auto roster = run.subject_roster();
    expect(std::find(roster.begin(), roster.end(), h.mac) == roster.end() && hall_matches_pro(run), label + ": " + h.name + " removed from iPad hall roster by PRO");
    expect(owner->stats().stream_broken > broken, label + ": iPad stream to " + h.name + " ended");
    const auto st = run.node(0).statuses();
    expect(st.size() == run.size() && st[who] != 3 && st[who] != 4, label + ": iPad original quest no longer counts " + h.name + " as connected");
    for (std::size_t i = 0; i < run.size(); ++i) if (i != who && i != 0 && run.node(i).in_quest())
        expect(run.node(i).controller_state() == 4, label + ": " + run.hunter(i).name + " quest continues");
    run.world().pro.join({h.name, h.mac, h.ip});
    run.world().note(h.name + " rejoins PRO");
    run.frames(60);
    expect(hall_matches_pro(run) && run.subject_roster().size() + 1 == run.size(), label + ": " + h.name + " listed again after rejoin");
    expect(edges_match_pro(run), label + ": iOS peer edges list " + h.name + " again");
}

void scenario(const Images& img, GameCenterSupport* g, bool verbose, const std::string& name) {
    const bool four = name == "four" || name == "control" || name == "psp_first" || name == "ipad_first" || name == "disconnect";
    const std::vector<Member> members = name == "native" ? std::vector<Member>{{"iPad", false}, {"iPhone", false}} :
        four ? std::vector<Member>{{"iPad", false}, {"iPhone", false}, {"PSP1", true}, {"PSP2", true}} :
        name == "three" ? std::vector<Member>{{"iPad", false}, {"iPhone", false}, {"PSP1", true}} :
        std::vector<Member>{{"iPad", false}, {"PSP1", true}};
    std::printf("\n== %s: original QuestNet connection\n", name.c_str());
    Run run(img, members, g, verbose);
    run.start_mhnet();
    expect(run.enter_hall(), "iPad enters hall and receive-ready barrier through MHNet");
    expect(run.subject_roster().size() == run.size() - 1, "iPad hall roster lists all peers");
    connect_quest(run, "quest 1");
    // Return orders (indices into the member list). The first iPhone exit of three/four/control is
    // the 4E.4 case and keeps its original-behaviour assertions.
    std::vector<std::size_t> order;
    if (name == "two") order = {1, 0};                 // PSP first.
    if (name == "native") order = {0, 1};              // iPad first.
    if (name == "three") order = {1, 2, 0};            // iPhone, PSP, iPad.
    if (name == "four") order = {1, 0, 2, 3};          // iPhone, iPad, PSPs.
    if (name == "psp_first") order = {2, 1, 3, 0};     // PSP, iPhone, PSP, iPad.
    if (name == "ipad_first") order = {0, 3, 1, 2};    // iPad, PSP, iPhone, PSP.
    if (name == "three" || name == "four" || name == "control") {
        const auto at = run.world().now_us;
        if (name == "control") run.suspend_psp_ticks = true;
        run.node(1).leave_quest(); // Original iPhone wrapper exit; its PRO/hall membership stays active.
        run.world().note("iPhone original QuestNet exit; PRO membership unchanged");
        run.frames(180);
        run.report("3 s after iPhone quest exit");
        const auto& events = run.node(0).status_events;
        bool via_vector = false;
        for (const auto& e : events) if (e.us >= at && e.index == 1 && e.after == 6 && e.caller == 0x1000099FC) via_vector = true;
        expect(run.world().pro.members.size() == run.size(), "all hunters remain PRO members after quest-only exit");
        expect(name == "control" ? !via_vector : via_vector, name == "control" ?
               "negative control: no propagated status6 when PSP ticks withheld" :
               "native original vector apply calls status6 for departed iPhone");
        expect(name == "control" ? run.subject().deletions.empty() : run.subject().deletions.size() == 1,
               name == "control" ? "negative control: the iPad game issues no deletePlayer:" :
               "original iPad game issues exactly one deletePlayer: for the iPhone (4E.4 decision)");
        expect(hall_matches_pro(run), "PRO membership invariant: iPhone stays in the iPad hall roster after quest-only exit");
        expect(edges_match_pro(run), "iPhone peer edge lists every hall member");
        for (std::size_t i = 2; i < run.size(); ++i) {
            bool failed = false;
            for (const auto& e : run.node(i).status_events) if (e.us >= at && e.index == 1 && e.after == 6) failed = true;
            expect(name == "control" ? !failed : failed, run.hunter(i).name + (name == "control" ? " withheld (negative control)" : " original game marks iPhone failed after PTP closes"));
        }
        if (name == "control") return;
        order.erase(order.begin());
    }
    if (name == "disconnect") {
        disconnect_and_rejoin(run, 3, "quest 1");          // A PSP disconnects mid-quest and rejoins.
        order = {1, 2, 0};
    }
    for (auto who : order) return_to_hall(run, who, "quest 1");
    hall_resync(run, "after quest 1");
    // Repeated quest with the same hall group.
    connect_quest(run, "quest 2");
    if (name == "disconnect") disconnect_and_rejoin(run, 1, "quest 2");   // The iPhone disconnects and rejoins.
    std::vector<std::size_t> second;
    for (std::size_t i = run.size(); i-- > 0;) if (run.node(i).in_quest()) second.push_back(i);   // Reverse order.
    for (auto who : second) return_to_hall(run, who, "quest 2");
    hall_resync(run, "after quest 2");
}

} // namespace

int main(int argc, char** argv) {
    bool verbose = false; std::string only;
    for (int i = 1; i < argc; ++i) { if (!std::strcmp(argv[i], "--verbose")) verbose = true; else only = argv[i]; }
    const char* ios = std::getenv("MHNET_ORIGINAL_IOS_IMAGE"); const char* ram = std::getenv("MHNET_ORIGINAL_PSP_RAM");
    const char* out = std::getenv("MHNET_ORIGINAL_ARTIFACTS");
    if (!ios || !ram || !std::getenv("MHNET_ORIGINAL_PSP_ELF") || !out) { std::fprintf(stderr, "set MHNET_ORIGINAL_IOS_IMAGE, MHNET_ORIGINAL_PSP_RAM, MHNET_ORIGINAL_PSP_ELF, MHNET_ORIGINAL_ARTIFACTS\n"); return 2; }
    @autoreleasepool {
        char stamp[32]; const std::time_t t = std::time(nullptr); std::strftime(stamp, sizeof stamp, "%Y%m%dT%H%M%SZ", std::gmtime(&t));
        ::mkdir(out, 0755);
        std::string pattern = std::string(out) + "/" + stamp + "-XXXXXX";
        std::vector<char> directory(pattern.begin(), pattern.end()); directory.push_back(0);
        if (!::mkdtemp(directory.data())) { std::perror("artifact directory"); return 1; }
        g_artifacts = directory.data();
        if (!mhnet_native_test_open_log(g_artifacts.c_str())) std::fprintf(stderr, "MHNet diagnostic log unavailable\n");
        const auto installed = mhnet_native_install("GameCenterSupport");
        if (installed != MHNetNativeInstalled && installed != MHNetNativeAlreadyInstalled) { std::fprintf(stderr, "hook installation failed: %d\n", static_cast<int>(installed)); return 1; }
        Images img;
        try {
            img.ios = MachImage::load(ios);
            auto dump = std::make_shared<std::vector<std::uint8_t>>(read_file(ram)); img.psp = dump;
            GameCenterSupport* g = [[GameCenterSupport alloc] init];
            if (only.empty()) only = "two";
            static const std::set<std::string> known{"two", "native", "three", "four", "psp_first", "ipad_first", "disconnect", "control"};
            if (!known.count(only)) throw GuestError("unknown scenario: " + only);
            scenario(img, g, verbose, only);
        } catch (const std::exception& e) {
            std::printf("  ERROR %s\n", e.what()); ++g_failures;
        }
        std::printf("\nartifacts: %s\n%d failure(s)\n", g_artifacts.c_str(), g_failures);
    }
    return g_failures ? 1 : 0;
}

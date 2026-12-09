#include <fstream>
// Stage 4C.2.3 host (macOS) integration tests for the native MHNet dylib.
//
// A fixture class named GameCenterSupport declares all 37 hooked selectors with the identified
// binary's type encodings; each method records its call. The real Adapter, BackendOwner,
// OwnerThread, ControlSocket and Session run behind a scripted PRO server (ControlSocketSyscalls)
// and an injected interface list: no real socket is opened. These tests do not establish iOS
// runtime compatibility. Built with -DMHNET_NATIVE_TESTING -DMHNET_NATIVE_NO_CONSTRUCTOR
// -fno-objc-arc.
#import <Foundation/Foundation.h>
#include <objc/message.h>
#include <objc/runtime.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <numeric>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>
#include <dirent.h>
#include <vector>

#include "../mhnet_native.h"
#include "../mhnet_native_testing.h"
#include "mhnet/identity.hpp"
#include "../local_network_probe_apple.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include "../../probe/probe_log.h"

using namespace mhnet;
using namespace mhnet::native;

static int g_failures = 0;
static std::atomic<int> g_checks{0};
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

// ---------------------------------------------------------------- fixture class
static std::mutex g_calls_lock;
static std::map<std::string, int> g_calls;
static long long g_arg[4];
static const void* g_ptr[4];
static int g_return_int = 0;
static bool g_return_bool = false;
static void called(const char* name) { std::lock_guard<std::mutex> l(g_calls_lock); g_calls[name] += 1; }
static int calls_total() { std::lock_guard<std::mutex> l(g_calls_lock); int n = 0; for (auto& c : g_calls) n += c.second; return n; }
static int calls_of(const char* name) { std::lock_guard<std::mutex> l(g_calls_lock); auto it = g_calls.find(name); return it == g_calls.end() ? 0 : it->second; }
static void clear_calls() { std::lock_guard<std::mutex> l(g_calls_lock); g_calls.clear(); }

typedef struct gcPersonInfo { char name[16]; } gcPersonInfo;
typedef struct gcMatchingInfo { gcPersonInfo persons[4]; unsigned int count; } gcMatchingInfo;
static_assert(sizeof(gcMatchingInfo) == sizeof(MatchingInfo), "fixture roster layout");

@interface GameCenterSupport : NSObject
@end
@implementation GameCenterSupport
- (void)authenticatePlayer { called("authenticatePlayer"); }
- (bool)authenticated { called("authenticated"); return g_return_bool; }
- (bool)isAuthenticatePlayer { called("isAuthenticatePlayer"); return g_return_bool; }
- (void)localPlayerDidChange:(id)arg { called("localPlayerDidChange:"); g_ptr[0] = arg; }
- (int)matchMaking:(int)mode { called("matchMaking:"); g_arg[0] = mode; return g_return_int; }
- (void)matchAdditional { called("matchAdditional"); }
- (void)setPlayerGroup:(unsigned int)group { called("setPlayerGroup:"); g_arg[0] = group; }
- (void)setMatchProc:(int)proc { called("setMatchProc:"); g_arg[0] = proc; }
- (void)setMatchOnline:(bool)online { called("setMatchOnline:"); g_arg[0] = online; }
- (int)update { called("update"); return g_return_int; }
- (int)isFirstMatchMaking { called("isFirstMatchMaking"); return g_return_int; }
- (void)match:(id)match player:(id)player didChangeState:(long long)state { called("match:player:didChangeState:"); g_arg[0] = state; }
- (void)match:(id)match didFailWithError:(id)error { called("match:didFailWithError:"); }
- (void)deletePlayer:(const char*)name { called("deletePlayer:"); g_ptr[0] = name; }
- (void)deleteAllPlayerPerson { called("deleteAllPlayerPerson"); }
- (int)UdpOpen { called("UdpOpen"); return g_return_int; }
- (void)UdpClose:(int)handle { called("UdpClose:"); g_arg[0] = handle; }
- (int)sendUDP:(id)data playerID:(id)player { called("sendUDP:playerID:"); g_ptr[0] = data; g_ptr[1] = player; return g_return_int; }
- (int)sendUDPALL:(id)data { called("sendUDPALL:"); g_ptr[0] = data; return g_return_int; }
- (void)match:(id)match didReceiveData:(id)data fromPlayer:(id)player { called("match:didReceiveData:fromPlayer:"); }
- (int)receiveUDP:(void*)buffer maxLength:(int)max sender:(char*)sender recvPort:(unsigned short*)port {
    called("receiveUDP:maxLength:sender:recvPort:"); g_ptr[0] = buffer; g_arg[1] = max; g_ptr[2] = sender; g_ptr[3] = port;
    if (g_return_int > 0 && port) *port = 10000;
    return g_return_int;
}
- (void)matchEnd { called("matchEnd"); }
- (void)matchCancel { called("matchCancel"); }
- (void)disconnect { called("disconnect"); }
- (void)setForceDisconnectFlg:(bool)value { called("setForceDisconnectFlg:"); g_arg[0] = value; }
- (void)initMatchMaking { called("initMatchMaking"); }
- (void)setFirstMatchMakingFlg:(int)flag { called("setFirstMatchMakingFlg:"); g_arg[0] = flag; }
- (bool)matchOnline { called("matchOnline"); return g_return_bool; }
- (void)getMatchPlayers:(gcMatchingInfo*)out { called("getMatchPlayers:"); if (out) { std::memset(out, 0x11, sizeof(*out)); out->count = 3; } }
- (bool)matchingFlg { called("matchingFlg"); return g_return_bool; }
- (int)TcpOpen:(const char*)peer port:(unsigned short)port { called("TcpOpen:port:"); g_ptr[0] = peer; g_arg[0] = port; return g_return_int; }
- (void)TcpClose:(int)slot { called("TcpClose:"); g_arg[0] = slot; }
- (int)TcpConnect:(int)slot { called("TcpConnect:"); g_arg[0] = slot; return g_return_int; }
- (int)TcpListen:(unsigned short)port { called("TcpListen:"); g_arg[0] = port; return g_return_int; }
- (int)TcpAccept:(int)slot sender:(char*)sender port:(unsigned short*)port {
    called("TcpAccept:sender:port:"); g_arg[0] = slot; if (sender) sender[0] = 'S'; if (port) *port = 7; return g_return_int;
}
- (int)TcpSend:(int)slot senddata:(const void*)data sendlen:(int)len { called("TcpSend:senddata:sendlen:"); g_arg[0] = slot; g_arg[1] = len; g_ptr[0] = data; return g_return_int; }
- (int)TcpRecv:(int)slot recvdata:(void*)data recvlen:(int)len {
    called("TcpRecv:recvdata:recvlen:"); g_arg[0] = slot; g_arg[1] = len; if (data && len > 0) static_cast<char*>(data)[0] = 'R'; return g_return_int;
}
@end

@interface GCSMissing : NSObject @end
@implementation GCSMissing @end
@interface GCSWrongType : NSObject @end
@implementation GCSWrongType @end
@interface GCSRollback : NSObject @end
@implementation GCSRollback @end

static void copy_methods(Class from, Class to, const char* skip, const char* retype_sel, const char* retype) {
    unsigned count = 0;
    Method* list = class_copyMethodList(from, &count);
    for (unsigned i = 0; i < count; ++i) {
        const char* name = sel_getName(method_getName(list[i]));
        if (skip && std::strcmp(name, skip) == 0) continue;
        const char* types = (retype_sel && std::strcmp(name, retype_sel) == 0) ? retype : method_getTypeEncoding(list[i]);
        class_addMethod(to, method_getName(list[i]), method_getImplementation(list[i]), types);
    }
    std::free(list);
}
static IMP imp_of(Class cls, const char* sel) { return method_getImplementation(class_getInstanceMethod(cls, sel_registerName(sel))); }

// ---------------------------------------------------------------- scripted PRO server
class Interfaces final : public LocalInterfaceSource {
public:
    Status list(LocalInterfaceList& out) noexcept override {
        LocalInterfaceList l{}; l.entries[0] = {{127,0,0,1}, true, true, true}; l.entries[1] = {{192,168,1,20}, true, true, false}; l.count = 2;
        out = l; return Status::ok;
    }
};
// Auto-answering PRO server: CONNECT is answered with the configured members and a BSSID.
class FakePro final : public ControlSocketSyscalls {
public:
    struct Conn { int fd{}; bool open{true}; std::vector<std::uint8_t> sent, inbound; std::size_t parsed{}; bool disconnect{}; bool joined{}; };
    mutable std::mutex m;
    std::vector<Conn> conns;
    std::vector<PeerConfig> members;
    int close_error{};
    int connect_error{EINPROGRESS};
    std::atomic<int> socket_calls_off_worker{0};
    std::thread::id main_thread{std::this_thread::get_id()};
    std::size_t opened() const { std::lock_guard<std::mutex> l(m); return conns.size(); }
    std::size_t live() const { std::lock_guard<std::mutex> l(m); std::size_t n = 0; for (auto& c : conns) if (c.open) ++n; return n; }
    bool last_disconnect() const { std::lock_guard<std::mutex> l(m); return !conns.empty() && conns.back().disconnect; }
    void seen() { if (std::this_thread::get_id() == main_thread) ++socket_calls_off_worker; }   // Test thread = game/main thread.
    Conn* find(int fd) { for (auto& c : conns) if (c.fd == fd) return &c; return nullptr; }
    SocketCall open() noexcept override { seen(); std::lock_guard<std::mutex> l(m); Conn c; c.fd = 100 + static_cast<int>(conns.size()); conns.push_back(c); return {c.fd, 0}; }
    SocketCall nonblocking(int) noexcept override { return {0,0}; }
    SocketCall close_on_exec(int) noexcept override { return {0,0}; }
    SocketCall no_sigpipe(int) noexcept override { return {0,0}; }
    SocketCall bind(int, TransportEndpoint) noexcept override { return {0,0}; }
    TransportEndpoint last_connect{{192,168,1,10}, 27312};
    SocketCall connect(int, TransportEndpoint e) noexcept override { seen(); std::lock_guard<std::mutex> l(m); last_connect = e; return {-1, connect_error}; }
    SocketCall poll(int fd, bool read, bool write, SocketReady& out) noexcept override {
        std::lock_guard<std::mutex> l(m); auto* c = find(fd); if (!c) return {-1, EBADF};
        out = {read && !c->inbound.empty(), write, false, false}; return {1,0};
    }
    SocketCall socket_error(int) noexcept override { return {0,0}; }
    SocketCall peer(int, TransportEndpoint& out) noexcept override { std::lock_guard<std::mutex> l(m); out = last_connect; return {0,0}; }
    SocketCall local(int, TransportEndpoint& out) noexcept override { out = {{192,168,1,20}, 50000}; return {0,0}; }
    SocketCall send(int fd, const std::uint8_t* d, std::size_t n) noexcept override {
        seen(); std::lock_guard<std::mutex> l(m); auto* c = find(fd); if (!c || !c->open) return {-1, EBADF};
        c->sent.insert(c->sent.end(), d, d + n);
        while (c->parsed < c->sent.size()) {
            const auto op = c->sent[c->parsed]; const std::size_t need = op == 1 ? 144 : op == 2 ? 9 : 1;
            if (c->sent.size() - c->parsed < need) break;
            if (op == 3) c->disconnect = true;
            if (op == 2) {
                c->joined = true;
                for (const auto& p : members) {
                    std::vector<std::uint8_t> b(139, 0); b[0] = 2; std::copy(p.nickname.begin(), p.nickname.end(), b.begin() + 1);
                    std::copy(p.mac.begin(), p.mac.end(), b.begin() + 129); std::copy(p.ipv4.begin(), p.ipv4.end(), b.begin() + 135);
                    c->inbound.insert(c->inbound.end(), b.begin(), b.end());
                }
                const std::uint8_t bssid[] = {6,2,0x4d,0x48,0,0,9}; c->inbound.insert(c->inbound.end(), bssid, bssid + 7);
            }
            c->parsed += need;
        }
        return {static_cast<std::int64_t>(n), 0};
    }
    SocketCall receive(int fd, std::uint8_t* d, std::size_t n) noexcept override {
        seen(); std::lock_guard<std::mutex> l(m); auto* c = find(fd); if (!c || !c->open) return {-1, EBADF};
        if (c->inbound.empty()) return {-1, EAGAIN};
        const std::size_t k = std::min(n, c->inbound.size()); std::copy(c->inbound.begin(), c->inbound.begin() + static_cast<std::ptrdiff_t>(k), d);
        c->inbound.erase(c->inbound.begin(), c->inbound.begin() + static_cast<std::ptrdiff_t>(k)); return {static_cast<std::int64_t>(k), 0};
    }
    SocketCall close(int fd) noexcept override {
        seen(); std::lock_guard<std::mutex> l(m); auto* c = find(fd); if (!c || !c->open) return {-1, EBADF};
        if (close_error) return {-1, close_error};
        c->open = false; return {0,0};
    }
};

class FakeUdp final : public PdpSocketSyscalls {
public:
    mutable std::mutex m;
    int next_fd{200}, bind_error{}, bind_error_after{-1}, close_error{}, recv_error{}, send_error{};
    std::uint16_t recv_error_port{};
    std::map<int, TransportEndpoint> bound;
    std::map<int, std::deque<PdpSocketRead>> reads;
    std::map<int, std::deque<std::vector<std::uint8_t>>> payloads;
    std::vector<std::vector<std::uint8_t>> sent;
    std::vector<int> closed;
    std::function<void(int)> close_observer;
    std::thread::id main_thread{std::this_thread::get_id()};
    std::atomic<int> socket_calls_off_worker{0};
    void seen() { if (std::this_thread::get_id() == main_thread) ++socket_calls_off_worker; }
    PdpSocketCall open() noexcept override {
        seen(); std::lock_guard<std::mutex> l(m); return {next_fd++, 0};
    }
    PdpSocketCall configure(int) noexcept override { return {0, 0}; }
    PdpSocketCall bind(int fd, TransportEndpoint endpoint) noexcept override {
        seen(); std::lock_guard<std::mutex> l(m);
        if (bind_error) return {-1, bind_error};
        if (bind_error_after == 0) return {-1, EADDRINUSE};
        if (bind_error_after > 0) --bind_error_after;
        bound[fd] = endpoint; return {0, 0};
    }
    PdpSocketCall local(int fd, TransportEndpoint& endpoint) noexcept override {
        std::lock_guard<std::mutex> l(m); auto it = bound.find(fd); if (it == bound.end()) return {-1, EBADF};
        endpoint = it->second; return {0, 0};
    }
    PdpSocketCall send(int, TransportEndpoint, const std::uint8_t* data, std::size_t size) noexcept override {
        seen(); std::lock_guard<std::mutex> l(m);
        if (send_error) return {-1, send_error};
        sent.emplace_back(data, data + size); return {static_cast<std::int64_t>(size), 0};
    }
    PdpSocketRead receive(int fd, std::uint8_t* data, std::size_t capacity) noexcept override {
        seen(); std::lock_guard<std::mutex> l(m);
        if (recv_error && (recv_error_port == 0 || bound.at(fd).port == recv_error_port))
            return {{-1, recv_error}, {}, false, false};
        auto& q = reads[fd];
        if (q.empty()) return {{-1, EAGAIN}, {}, false, false};
        PdpSocketRead r = q.front(); q.pop_front();
        auto& bytes = payloads[fd].front();
        std::copy_n(bytes.begin(), std::min(bytes.size(), capacity), data);
        payloads[fd].pop_front();
        return r;
    }
    PdpSocketCall close(int fd) noexcept override {
        seen(); std::function<void(int)> observer; int error;
        { std::lock_guard<std::mutex> l(m); closed.push_back(fd); error = close_error; observer = close_observer; }
        if (observer) observer(fd); // Test synchronization outside the fixture mutex.
        return error ? PdpSocketCall{-1, error} : PdpSocketCall{0, 0};
    }
    void observe_close(std::function<void(int)> observer) {
        std::lock_guard<std::mutex> l(m); close_observer = std::move(observer);
    }
    void receive_error(std::uint16_t port, int error, bool uncertain) {
        std::lock_guard<std::mutex> l(m); recv_error_port = port; recv_error = error; close_error = uncertain ? EIO : 0;
    }
    int fd_for_locked(std::uint16_t port) const {
        for (const auto& entry : bound) if (entry.second.port == port &&
            std::find(closed.begin(), closed.end(), entry.first) == closed.end()) return entry.first;
        return -1;
    }
    int fd_for(std::uint16_t port) const {
        std::lock_guard<std::mutex> l(m);
        return fd_for_locked(port);
    }
    void inject(std::uint16_t port, Ipv4Address source, std::uint16_t source_port,
                const std::vector<std::uint8_t>& bytes, bool truncated = false) {
        std::lock_guard<std::mutex> l(m);
        const int fd = fd_for_locked(port);
        CHECK(fd >= 0);
        reads[fd].push_back({{static_cast<std::int64_t>(bytes.size()), 0}, {source, source_port}, true, truncated});
        payloads[fd].push_back(bytes);
    }
};

// ---------------------------------------------------------------- helpers
template <typename P> static bool wait_for(P pred, int ms = 5000) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (std::chrono::steady_clock::now() < end) { if (pred()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    return pred();
}
static std::string g_dir;
static std::string write_config(const char* name, const char* text) {
    const std::string path = g_dir + "/" + name;
    FILE* f = std::fopen(path.c_str(), "wb"); std::fputs(text, f); std::fclose(f); return path;
}
#define MHNET_TEST_CONFIG_BODY \
    " \"server\": \"192.168.1.10\", \"port\": 27312, \"local\": \"192.168.1.20\"," \
    " \"peers\": [\"192.168.1.30\"], \"mac\": \"02:4d:48:00:00:01\", \"nickname\": \"Probe\"," \
    " \"halls\": { \"24000\": \"MHP2Q000\" } }"
// Explicit (pre-automatic) configuration; lobby UDP explicitly disabled keeps the 4C.2 behaviour
// these tests assert. kBaseConfig omits lobby_udp (automatic default: bidirectional).
static const char* kValidConfig = "{ \"schema\": 1, \"lobby_udp\": \"disabled\"," MHNET_TEST_CONFIG_BODY;
static const char* kBaseConfig = "{ \"schema\": 1," MHNET_TEST_CONFIG_BODY;
class SteadyClockForTest final : public Clock {
public:
    std::uint64_t now_ms() noexcept override {
        return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    }
};
static SteadyClockForTest g_test_clock;
static PeerConfig remote() { return {{2,0x4d,0x48,0,0,2}, {192,168,1,30}, "Peer"}; }

static Interfaces g_ifs;
// I5: thread-safe scripted resolver (the owner polls it on its worker). Answers at once from a table;
// unknown names fail with not_found. Records each requested name and the polling thread.
class TableResolver final : public HostResolver {
public:
    mutable std::mutex m;
    std::map<std::string, Ipv4Address> table;
    std::vector<std::string> requested;
    std::atomic<int> calls_on_main{0};
    std::thread::id main_thread{std::this_thread::get_id()};
    std::uint64_t start(std::string_view host) noexcept override {
        if (std::this_thread::get_id() == main_thread) ++calls_on_main;
        std::lock_guard<std::mutex> l(m); requested.emplace_back(host); return requested.size();
    }
    ResolveResult poll(std::uint64_t t) noexcept override {
        std::lock_guard<std::mutex> l(m); ResolveResult r{}; r.state = ResolveState::failed;
        if (t == 0 || t > requested.size()) { r.status = Status::invalid_argument; return r; }
        const auto it = table.find(requested[t - 1]);
        if (it == table.end()) { r.status = Status::not_found; r.error = 8; return r; }
        r.state = ResolveState::resolved; r.status = Status::ok; r.address = it->second; r.ipv4_count = 1; return r;
    }
    void cancel(std::uint64_t) noexcept override {}
    std::size_t lookups() const { std::lock_guard<std::mutex> l(m); return requested.size(); }
};
static TableResolver* g_resolver = nullptr;     // Set by tests that need host names (per reset).

static void reset(FakePro& pro, const std::string& config, bool fail_owner = false, std::function<void()> before_start = nullptr) {
    MHNetNativeTestEnvironment e;
    e.config_path = config; e.calls = &pro; e.interfaces = &g_ifs; e.fail_owner_start = fail_owner; e.resolver = g_resolver;
    e.before_owner_start = std::move(before_start);
    e.thread.busy_interval_ms = 1; e.thread.idle_interval_ms = 5;
    CHECK(mhnet_native_test_reset_runtime(e));
    clear_calls();
}
static void enter(GameCenterSupport* g) {             // Wrapper 0x100456A58 after setPlayerGroup.
    [g setPlayerGroup:24000]; [g setMatchOnline:true]; [g setFirstMatchMakingFlg:0]; [g setMatchProc:1];
}
static void cancel_wrapper(GameCenterSupport* g, bool force) {   // Wrapper 0x100456BC4.
    [g setMatchProc:29]; [g setFirstMatchMakingFlg:-2]; [g matchCancel]; [g setForceDisconnectFlg:force];
}
static int poll_first(GameCenterSupport* g, int want) {          // Hall task polling with update.
    int v = 0;
    wait_for([&] { (void)[g update]; v = [g isFirstMatchMaking]; return v == want; });
    return v;
}
static std::size_t slots_in(Adapter* a, SlotState s) {
    std::size_t n = 0; for (const auto& e : a->ledger()) if (e.state == s) ++n; return n;
}
static std::string read_file(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb"); if (!f) return {};
    std::string out; char buf[4096]; std::size_t n; while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    std::fclose(f); return out;
}

// ---------------------------------------------------------------- tests
static void test_installation(Class gcs) {
    CHECK(mhnet_native_selector_count() == 37);
    for (unsigned i = 0; i < mhnet_native_selector_count(); ++i) {
        Method m = class_getInstanceMethod(gcs, sel_registerName(mhnet_native_selector_name(i)));
        CHECK(m != nullptr);
        if (m && std::strcmp(method_getTypeEncoding(m), mhnet_native_selector_types(i)) != 0) {
            std::fprintf(stderr, "encoding %s: fixture %s table %s\n", mhnet_native_selector_name(i), method_getTypeEncoding(m), mhnet_native_selector_types(i));
            ++g_failures;
        }
    }
    copy_methods(gcs, objc_getClass("GCSMissing"), "TcpRecv:recvdata:recvlen:", nullptr, nullptr);
    copy_methods(gcs, objc_getClass("GCSWrongType"), nullptr, "getMatchPlayers:", "v24@0:8^v16");
    copy_methods(gcs, objc_getClass("GCSRollback"), nullptr, nullptr, nullptr);
    CHECK(mhnet_native_install("NoSuchClassMHNet") == MHNetNativeClassUnavailable);
    CHECK(mhnet_native_install(nullptr) == MHNetNativeClassUnavailable);
    CHECK(mhnet_native_install("GCSMissing") == MHNetNativeSelectorUnavailable);
    CHECK(mhnet_native_install("GCSWrongType") == MHNetNativeSignatureMismatch);
    // Rollback: a failure after 20 swapped hooks restores every original.
    Class rb = objc_getClass("GCSRollback");
    std::vector<IMP> before;
    for (unsigned i = 0; i < 37; ++i) before.push_back(imp_of(rb, mhnet_native_selector_name(i)));
    mhnet_native_test_fail_install_at(20);
    CHECK(mhnet_native_install("GCSRollback") == MHNetNativeInstallFailed);
    for (unsigned i = 0; i < 37; ++i) CHECK(imp_of(rb, mhnet_native_selector_name(i)) == before[i]);
    // The rollback restored every implementation; the real installation happens afterwards,
    // through the production initialization path with a refused logger
    // (test_startup_diagnostics, Stage 4C.3B.3), which also asserts the AlreadyInstalled retry.
}

// Every selector forwards exactly once with unchanged arguments and results.
static void check_forwarding(GameCenterSupport* g) {
    clear_calls();
    g_return_int = -7; g_return_bool = true;
    [g authenticatePlayer]; CHECK(calls_of("authenticatePlayer") == 1);
    CHECK([g authenticated] == true && [g isAuthenticatePlayer] == true && [g matchOnline] == true && [g matchingFlg] == true);
    NSObject* tok = [[NSObject alloc] init];
    [g localPlayerDidChange:tok]; CHECK(g_ptr[0] == tok);
    CHECK([g matchMaking:3] == -7 && g_arg[0] == 3);
    [g matchAdditional]; [g disconnect];
    [g setPlayerGroup:4000000000u]; CHECK(g_arg[0] == 4000000000LL);
    [g setMatchProc:18]; CHECK(g_arg[0] == 18);
    [g setMatchOnline:false]; CHECK(g_arg[0] == 0);
    CHECK([g update] == -7 && [g isFirstMatchMaking] == -7);
    [g setFirstMatchMakingFlg:-2]; CHECK(g_arg[0] == -2);
    [g initMatchMaking];
    [g match:tok player:tok didChangeState:2]; CHECK(g_arg[0] == 2);
    [g match:tok didFailWithError:nil]; [g match:tok didReceiveData:nil fromPlayer:nil];
    const char name[16] = "abcdefabcdef"; [g deletePlayer:name]; CHECK(g_ptr[0] == name);
    [g deleteAllPlayerPerson];
    gcMatchingInfo roster; std::memset(&roster, 0, sizeof roster); [g getMatchPlayers:&roster]; CHECK(roster.count == 3);
    CHECK([g UdpOpen] == -7); [g UdpClose:5]; CHECK(g_arg[0] == 5);
    NSData* d = [NSData dataWithBytes:"abcd" length:4];
    CHECK([g sendUDP:d playerID:tok] == -7 && g_ptr[0] == d && g_ptr[1] == tok);
    CHECK([g sendUDPALL:d] == -7);
    char buf[32]; char sender[16]; unsigned short port = 0;
    g_return_int = 5; CHECK([g receiveUDP:buf maxLength:32 sender:sender recvPort:&port] == 5 && port == 10000 && g_arg[1] == 32);
    g_return_int = -7;
    [g matchEnd]; [g matchCancel]; [g setForceDisconnectFlg:true]; CHECK(g_arg[0] == 1);
    CHECK([g TcpOpen:"peer" port:20001] == -7 && g_arg[0] == 20001);
    [g TcpClose:2]; CHECK(g_arg[0] == 2);
    CHECK([g TcpConnect:1] == -7 && [g TcpListen:20001] == -7);
    char s16[16] = {}; unsigned short p = 0;
    CHECK([g TcpAccept:1 sender:s16 port:&p] == -7 && s16[0] == 'S' && p == 7);
    CHECK([g TcpSend:1 senddata:"xy" sendlen:2] == -7 && g_arg[1] == 2);
    char r[4] = {}; CHECK([g TcpRecv:1 recvdata:r recvlen:4] == -7 && r[0] == 'R');
    CHECK(calls_total() == 37);
    { std::lock_guard<std::mutex> l(g_calls_lock); CHECK(g_calls.size() == 37); }
    [tok release];
}

static void test_undecided_and_pass_through(GameCenterSupport* g) {
    FakePro pro;
    // Before the first authenticatePlayer every call reaches the original (e.g. the singleton's
    // init calls initMatchMaking).
    reset(pro, write_config("valid0.json", kValidConfig));
    [g initMatchMaking]; [g setPlayerGroup:24000]; CHECK(calls_of("initMatchMaking") == 1 && calls_of("setPlayerGroup:") == 1);
    CHECK(mhnet_native_test_adapter()->mode() == BackendMode::undecided && pro.opened() == 0);
    // Missing configuration: pass-through for the process lifetime, original authentication runs.
    for (const char* text : {(const char*)nullptr, "{ not json", "{ \"schema\": 1 }"}) {
        reset(pro, text ? write_config("bad.json", text) : g_dir + "/missing/mhnet.json");
        check_forwarding(g);
        CHECK(mhnet_native_test_adapter()->mode() == BackendMode::pass_through && mhnet_native_test_owner() == nullptr && pro.opened() == 0);
        check_forwarding(g);                                            // Never re-decided.
        CHECK(mhnet_native_test_adapter()->stats().config_loads == 1);
    }
    // The shipped example (placeholders) is refused as is: pass-through.
    { std::string example = __FILE__; example = example.substr(0, example.rfind('/')) + "/../mhnet.example.json";
      reset(pro, example); check_forwarding(g);
      CHECK(mhnet_native_test_adapter()->mode() == BackendMode::pass_through && mhnet_native_test_adapter()->config_status() == ConfigStatus::invalid_address); }
    // Owner cannot start: the configuration is refused, MHNet is not partially active.
    reset(pro, write_config("valid1.json", kValidConfig), true);
    check_forwarding(g);
    CHECK(mhnet_native_test_adapter()->mode() == BackendMode::pass_through && mhnet_native_test_owner() == nullptr && pro.opened() == 0);
}

static void test_reachability_gate(GameCenterSupport* g) {
    // Usable configuration: the legacy Capcom check decides MHNet and reports reachable, no Internet needed.
    FakePro pro;
    reset(pro, write_config("gate0.json", kValidConfig));
    std::uint32_t flags = 0xFFFF; unsigned before = 0, after = 0;
    CHECK(mhnet_native_test_reachability("example.invalid", &flags, &before) >= 0);  // Other hosts: real result.
    CHECK(mhnet_native_test_adapter()->mode() == BackendMode::undecided);
    flags = 0xFFFF;
    CHECK(mhnet_native_test_reachability("www.capcom.co.jp", &flags, &after) == 1 && flags == 2u && after == before + 1);
    CHECK(mhnet_native_test_adapter()->mode() == BackendMode::mhnet && mhnet_native_test_owner() != nullptr);
    [g authenticatePlayer];                                              // The same decision, loaded once.
    CHECK(calls_of("authenticatePlayer") == 0 && mhnet_native_test_adapter()->stats().config_loads == 1);
    // No usable configuration: original result, pass-through, original authentication still runs.
    reset(pro, g_dir + "/missing/mhnet.json");
    flags = 0xFFFF;
    CHECK(mhnet_native_test_reachability("www.capcom.co.jp", &flags, &before) >= 0 && before == after);
    CHECK(mhnet_native_test_adapter()->mode() == BackendMode::pass_through && mhnet_native_test_owner() == nullptr && pro.opened() == 0);
    [g authenticatePlayer]; CHECK(calls_of("authenticatePlayer") == 1);
}

static void test_mhnet_dispatch(GameCenterSupport* g, const std::string& log_path) {
    FakePro pro; pro.members = {remote()};
    reset(pro, write_config("valid2.json", kValidConfig));
    g_return_int = 99; g_return_bool = false;
    [g authenticatePlayer];
    CHECK(calls_total() == 0 && mhnet_native_test_adapter()->mode() == BackendMode::mhnet && mhnet_native_test_owner() != nullptr);
    CHECK([g authenticated] == true && [g isAuthenticatePlayer] == true);
    // Process lifetime: no second owner on the adapter.
    { std::unique_ptr<OwnerThread> other;
      CHECK(OwnerThread::create(*mhnet_native_test_adapter(), g_test_clock, {}, {}, {}, other) == Status::invalid_state); }
    // Hall entry -> PRO join on the owner thread -> success with one remote.
    enter(g);
    CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
    CHECK([g matchingFlg] == true && [g matchOnline] == true && [g update] == 0);
    unsigned char roster[sizeof(gcMatchingInfo) + 12]; std::memset(roster, 0xEE, sizeof roster);
    [g getMatchPlayers:reinterpret_cast<gcMatchingInfo*>(roster)];
    gcMatchingInfo info; std::memcpy(&info, roster, sizeof info);
    CHECK(info.count == 2 && std::string(info.persons[0].name, 16) == std::string("024d48000001\0\0\0\0", 16));
    CHECK(std::string(info.persons[1].name, 16) == std::string("024d48000002\0\0\0\0", 16));
    for (std::size_t i = sizeof(gcMatchingInfo); i < sizeof roster; ++i) CHECK(roster[i] == 0xEE);   // Exactly 68 bytes.
    [g getMatchPlayers:nullptr];
    // Transport: UDP accepted and dropped, receive 0 with nothing written, Tcp* unsupported.
    NSData* d = [NSData dataWithBytes:"abcd" length:4];
    CHECK([g sendUDP:d playerID:nil] == 0 && [g sendUDPALL:d] == 0);
    char buf[8]; std::memset(buf, 0x5A, sizeof buf); char sender[16]; std::memset(sender, 0x5A, 16); unsigned short port = 0x5A5A;
    CHECK([g receiveUDP:buf maxLength:8 sender:sender recvPort:&port] == 0 && buf[0] == 0x5A && sender[0] == 0x5A && port == 0x5A5A);
    CHECK([g UdpOpen] == 1 && [g UdpOpen] == 2); [g UdpClose:0];
    char s16[16]; std::memset(s16, 0x5A, 16); unsigned short p = 0x5A5A; char r4[4] = {0x5A};
    CHECK([g TcpOpen:"x" port:20001] == -1 && [g TcpListen:20001] == -1 && [g TcpConnect:0] == -2);
    CHECK([g TcpAccept:0 sender:s16 port:&p] == -2 && s16[0] == 0x5A && p == 0x5A5A);
    CHECK([g TcpSend:0 senddata:"x" sendlen:1] == -1 && [g TcpRecv:0 recvdata:r4 recvlen:4] == -1 && r4[0] == 0x5A);
    [g TcpClose:0];
    CHECK([g matchMaking:2] == 0); [g matchAdditional]; [g disconnect];
    NSObject* tok = [[NSObject alloc] init];
    [g localPlayerDidChange:tok]; [g match:tok player:tok didChangeState:1]; [g match:tok didFailWithError:nil];
    [g match:tok didReceiveData:d fromPlayer:tok];
    [tok release];
    CHECK(info.count == 2 && [g isFirstMatchMaking] == kFlagSuccess);    // Dropped callbacks changed nothing.
    // Native roster edits (original semantics).
    const char stranger[16] = "024d48000009";                         // Not a member: nothing changes.
    [g deletePlayer:stranger];
    CHECK(mhnet_native_test_adapter()->roster_count() == 2);
    // Background cancel through the game's own wrapper (force NO): attempt cancelled, owner kept.
    OwnerThread* owner = mhnet_native_test_owner();
    cancel_wrapper(g, false);
    CHECK(wait_for([&] { return pro.live() == 0 && mhnet_native_test_adapter()->outstanding() == 0; }));
    CHECK(pro.last_disconnect() && mhnet_native_test_owner() == owner && owner->running());
    [g matchEnd];
    CHECK([g isFirstMatchMaking] == 0 && [g matchOnline] == false && mhnet_native_test_adapter()->roster_count() == 0);
    // Re-entry on the same owner, then background with force YES: -10000 once.
    enter(g);
    CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess && pro.opened() == 2);
    cancel_wrapper(g, true);
    CHECK([g update] == kUpdateForcedDisconnect && [g update] == kUpdateOffline);
    CHECK(wait_for([&] { return pro.live() == 0 && mhnet_native_test_adapter()->outstanding() == 0; }));
    [g matchEnd];
    CHECK(calls_total() == 0);                                        // No original (GameKit) call in MHNet mode.
    CHECK(pro.socket_calls_off_worker == 0);                          // No socket call on the game/main thread.
    mhnet_native_test_monitor();
    // Permanent shutdown: no further backend attempt, the adapter refuses a replacement owner.
    mhnet_native_shutdown();
    CHECK(!owner->running() && pro.live() == 0);
    enter(g);                                                          // Refused at once, nothing queued.
    CHECK([g isFirstMatchMaking] == kFlagFailure && mhnet_native_test_adapter()->outstanding() == 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(pro.opened() == 2 && mhnet_native_test_adapter()->stats().refusals_disabled == 1);
    [g matchEnd];
    { std::unique_ptr<OwnerThread> other;
      CHECK(OwnerThread::create(*mhnet_native_test_adapter(), g_test_clock, {}, {}, {}, other) == Status::invalid_state); }
    mhnet_native_shutdown();                                           // Idempotent.
    mhnet_probe::flush();
    const std::string log = read_file(log_path);
    for (const char* needle : {"backend.selected", "mhnet", "config", "backend.owner_started", "setPlayerGroup group=24000",
                               "adapter", "owner ", "owner.joins", "owner.closes", "matchCancel", "backend.shutdown", "resolve family=4"})
        if (log.find(needle) == std::string::npos) { std::fprintf(stderr, "log lacks %s\n", needle); ++g_failures; }
    for (const char* secret : {"192.168.", "02:4d:48", "024d48", "Probe", "Peer", "relay.example", "missing.example", "198.51.100"})
        if (log.find(secret) != std::string::npos) { std::fprintf(stderr, "log leaks %s\n", secret); ++g_failures; }
}

static void test_uncertain_close(GameCenterSupport* g) {
    FakePro pro; pro.members = {remote()};
    reset(pro, write_config("valid3.json", kValidConfig));
    [g authenticatePlayer];
    enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
    { std::lock_guard<std::mutex> l(pro.m); pro.close_error = EIO; }
    cancel_wrapper(g, false); [g matchEnd];
    CHECK(wait_for([&] { return mhnet_native_test_owner()->view().phase == OwnerPhase::blocked; }));
    enter(g);                                                          // Refused without a socket.
    CHECK(poll_first(g, kFlagFailure) == kFlagFailure && pro.opened() == 1);
    CHECK(mhnet_native_test_adapter()->outstanding() == 1);
    [g matchEnd];
    mhnet_native_test_monitor();
}

static void test_concurrent_selection(GameCenterSupport* g) {
    FakePro pro; pro.members = {remote()};
    reset(pro, write_config("valid4.json", kValidConfig));
    std::atomic<bool> go{false};
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t) threads.emplace_back([&, t] {
        while (!go.load()) std::this_thread::yield();
        if (t % 2 == 0) [g authenticatePlayer];
        for (int i = 0; i < 200; ++i) { (void)[g update]; (void)[g isFirstMatchMaking]; (void)[g matchingFlg]; }
        [g authenticatePlayer];
    });
    go = true;
    for (auto& th : threads) th.join();
    // Exactly one decision, one configuration load, one owner; the original never ran after it.
    CHECK(mhnet_native_test_adapter()->mode() == BackendMode::mhnet && mhnet_native_test_adapter()->stats().config_loads == 1);
    CHECK(calls_of("authenticatePlayer") == 0);
    CHECK(mhnet_native_test_owner() != nullptr && mhnet_native_test_owner()->running());
    // Concurrent game threads around an entry and a cancel.
    std::atomic<bool> stop{false}; std::atomic<unsigned> max_count{0};
    std::vector<std::thread> game;
    for (int t = 0; t < 3; ++t) game.emplace_back([&] {
        gcMatchingInfo info;
        while (!stop.load()) {
            (void)[g update]; [g getMatchPlayers:&info]; (void)[g matchingFlg];
            unsigned seen = max_count.load(); while (info.count > seen && !max_count.compare_exchange_weak(seen, info.count)) {}
            std::this_thread::yield();
        }
    });
    enter(g); (void)poll_first(g, kFlagSuccess);
    cancel_wrapper(g, false); [g matchEnd];
    CHECK(wait_for([&] { return pro.live() == 0 && mhnet_native_test_adapter()->outstanding() == 0; }));
    stop = true; for (auto& th : game) th.join();
    CHECK(max_count.load() >= 1 && max_count.load() <= 4);              // Roster bounds under concurrency.
    CHECK(pro.socket_calls_off_worker == 0);
    mhnet_native_shutdown();
    CHECK(!mhnet_native_test_owner()->running());
}

// Permanent shutdown overlapping initialization, repeated shutdown, concurrent entry/shutdown.
static void test_shutdown_lifecycle(GameCenterSupport* g) {
    // (1) Shutdown requested while the owner is being started: it waits for publication, then
    // stops that owner. MHNet stays selected (no GameKit fallback) and every entry is refused.
    {
        FakePro pro; pro.members = {remote()};
        std::thread shutter; std::atomic<bool> shut_returned{false}; bool returned_early = true;
        reset(pro, write_config("valid5.json", kValidConfig), false, [&] {
            shutter = std::thread([&] { mhnet_native_shutdown(); shut_returned = true; });
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            returned_early = shut_returned.load();                    // Blocked on the lifecycle lock.
        });
        [g authenticatePlayer];
        shutter.join();
        CHECK(!returned_early && shut_returned.load());
        Adapter* a = mhnet_native_test_adapter();
        CHECK(a->mode() == BackendMode::mhnet && a->backend_disabled() && calls_total() == 0);
        CHECK(mhnet_native_test_owner() != nullptr && !mhnet_native_test_owner()->running());
        enter(g);
        CHECK([g isFirstMatchMaking] == kFlagFailure && a->outstanding() == 0);
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        CHECK(pro.opened() == 0 && calls_total() == 0);
        [g matchEnd];
        mhnet_native_shutdown(); mhnet_native_shutdown();              // Repeated: no effect.
        CHECK(a->backend_disabled() && !mhnet_native_test_owner()->running());
    }
    // (2) Shutdown completed before the first authenticatePlayer: no owner is ever created; the
    // configuration is refused, so the original (pass-through) behaviour runs.
    {
        FakePro pro;
        reset(pro, write_config("valid6.json", kValidConfig));
        mhnet_native_shutdown();
        [g authenticatePlayer];
        CHECK(calls_of("authenticatePlayer") == 1 && mhnet_native_test_owner() == nullptr && pro.opened() == 0);
        CHECK(mhnet_native_test_adapter()->mode() == BackendMode::pass_through);
    }
    // (3) Concurrent entries and cancels on game threads while two threads shut down.
    {
        FakePro pro; pro.members = {remote()};
        reset(pro, write_config("valid7.json", kValidConfig));
        [g authenticatePlayer];
        std::atomic<bool> stop{false};
        std::vector<std::thread> game;
        for (int t = 0; t < 4; ++t) game.emplace_back([&, t] {
            for (unsigned n = 0; !stop.load(); ++n) {
                if ((n + static_cast<unsigned>(t)) % 5 == 0) enter(g);
                if ((n + static_cast<unsigned>(t)) % 7 == 0) cancel_wrapper(g, n % 2 == 0);
                (void)[g update]; (void)[g isFirstMatchMaking];
                std::this_thread::sleep_for(std::chrono::microseconds(200));
            }
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
        std::thread s1([] { mhnet_native_shutdown(); });
        std::thread s2([] { mhnet_native_shutdown(); });
        s1.join(); s2.join();
        const std::size_t opened_at_shutdown = pro.opened();
        CHECK(!mhnet_native_test_owner()->running() && pro.live() == 0);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));     // Entries keep arriving.
        stop = true; for (auto& th : game) th.join();
        Adapter* a = mhnet_native_test_adapter();
        CHECK(pro.opened() == opened_at_shutdown && a->stats().refusals_disabled > 0);
        enter(g); CHECK([g isFirstMatchMaking] == kFlagFailure);
        CHECK(slots_in(a, SlotState::queued) == 0 && slots_in(a, SlotState::taken) == 0 &&
              slots_in(a, SlotState::retire_requested) == 0 && slots_in(a, SlotState::leave_sent) == 0);
        CHECK(calls_total() == 0 && pro.socket_calls_off_worker == 0);
        [g matchEnd];
    }
}

// Stage 4C.2.4A: startup failure record, separated refusal counters, Info.plist flags.
static void test_startup_diagnostics(GameCenterSupport* g, const std::string& log_path) {
    FakePro pro; pro.members = {remote()};
    { std::lock_guard<std::mutex> l(pro.m); pro.connect_error = EHOSTUNREACH; }
    reset(pro, write_config("valid8.json", kValidConfig));
    [g authenticatePlayer];
    enter(g);
    CHECK(poll_first(g, kFlagFailure) == kFlagFailure);
    const auto gen = mhnet_native_test_adapter()->generation();
    CHECK(wait_for([&] { return mhnet_native_test_owner()->stats().start_failure_records == 1; }));
    const auto sf = mhnet_native_test_owner()->stats().last_start_failure;
    CHECK(sf.generation == gen && sf.operation == StartOperation::connect && sf.error == EHOSTUNREACH);
    CHECK(pro.opened() == 1 && pro.live() == 0);
    mhnet_native_test_monitor();
    [g matchEnd];
    // Info.plist flags: values only.
    NSDictionary* good = @{@"CFBundleIdentifier": @"local.fupatch.mhfu.mhnet", @"NSLocalNetworkUsageDescription": @"text"};
    NSDictionary* suffixed = @{@"CFBundleIdentifier": @"local.fupatch.mhfu.mhnet.ABCDE12345", @"NSLocalNetworkUsageDescription": @""};
    NSDictionary* none = @{@"CFBundleIdentifier": @"jp.example.other"};
    mhnet_native_test_log_info(good); mhnet_native_test_log_info(suffixed); mhnet_native_test_log_info(none);
    mhnet_native_test_log_info(nullptr);
    mhnet_native_shutdown();
    mhnet_probe::flush();
    const std::string log = read_file(log_path);
    char want[160];
    std::snprintf(want, sizeof want, "owner.start_failure gen=%llu op=7 status=%d errno=%d records=1 missed=0 \"connect\"",
                  static_cast<unsigned long long>(gen), static_cast<int>(Status::transport_failure), EHOSTUNREACH);
    for (const char* needle : {"owner.refusals blocked=0 busy=0 create=0 start=1 total=1",
                               "info local_network_usage=1 bundle_id=0 bundle_id_prefix=1",
                               "info local_network_usage=2 bundle_id=1 bundle_id_prefix=1",
                               "info local_network_usage=0 bundle_id=1 bundle_id_prefix=0",
                               "info local_network_usage=0 bundle_id=2 bundle_id_prefix=0"})
        if (log.find(needle) == std::string::npos) { std::fprintf(stderr, "log lacks %s\n", needle); ++g_failures; }
    if (log.find(want) == std::string::npos) {
        const auto at = log.find("owner.start_failure");
        std::fprintf(stderr, "log lacks [%s]; found [%s]\n", want, at == std::string::npos ? "" : log.substr(at, 90).c_str());
        ++g_failures;
    }
    for (const char* secret : {"local.fupatch", "jp.example", "ABCDE12345", "192.168."})
        if (log.find(secret) != std::string::npos) { std::fprintf(stderr, "log leaks %s\n", secret); ++g_failures; }
}

// Stage 4C.2.4B: local network diagnostic. (1) The real Network framework backend on loopback
// (macOS: loopback is not a local network, so no permission is involved): lifecycle, timeout,
// cancellation and release. (2) Integration with a scripted backend: opt-in, foreground, logging.
class ScriptedProbeBackend final : public mhnet_native::ProbeBackend {
public:
    std::mutex m; std::vector<std::uint64_t> runs, cancels; std::vector<unsigned long long> run_gens;
    bool available() noexcept override { return true; }
    bool reason_api() noexcept override { return true; }
    bool run(std::uint64_t probe, const TransportEndpoint&, std::uint64_t, mhnet_native::ProbeSink&) noexcept override { std::lock_guard<std::mutex> l(m); runs.push_back(probe); return true; }
    void cancel(std::uint64_t probe) noexcept override { std::lock_guard<std::mutex> l(m); cancels.push_back(probe); }
    std::size_t run_count() { std::lock_guard<std::mutex> l(m); return runs.size(); }
    std::size_t cancel_count() { std::lock_guard<std::mutex> l(m); return cancels.size(); }
};
static int loopback_listener(std::uint16_t& port) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0); if (fd < 0) return -1;
    sockaddr_in a{}; a.sin_len = sizeof a; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || ::listen(fd, 4) != 0) { const int error = errno; ::close(fd); errno = error; return -1; }
    socklen_t n = sizeof a; ::getsockname(fd, reinterpret_cast<sockaddr*>(&a), &n); port = ntohs(a.sin_port); return fd;
}
static void test_local_network_probe(GameCenterSupport* g, const std::string& log_path) {
    // (1) Real backend.
    {
        std::uint16_t port = 0; const int listener = loopback_listener(port);
        if (listener < 0 && (errno == EPERM || errno == EACCES)) {
            std::fprintf(stderr, "SKIP native-host real loopback: bind denied (%d); scripted tests still run\n", errno);
        } else {
            CHECK(listener >= 0);
            std::mutex m; std::vector<mhnet_native::ProbeRecord> records;
            auto* backend = new mhnet_native::NetworkFrameworkProbeBackend();
            mhnet_native::ProbeOptions o; o.timeout_ms = 1500;
            mhnet_native::LocalNetworkProbe probe(*backend, g_test_clock, [&](const mhnet_native::ProbeRecord& r) { std::lock_guard<std::mutex> l(m); records.push_back(r); }, o);
            probe.set_enabled(true);
            CHECK(backend->available() && backend->reason_api());
            CHECK(probe.begin(1, {{127,0,0,1}, port}, true));
            CHECK(wait_for([&] { return !probe.active(); }, 4000));
            CHECK(wait_for([&] { return backend->live() == 0; }, 2000));          // Connection released.
            mhnet_native::ProbeRecord end{}; int trigger = -1; bool saw_ready = false;
            { std::lock_guard<std::mutex> l(m);
              for (auto& r : records) {
                  if (r.kind == mhnet_native::ProbeRecord::Kind::end) end = r;
                  if (r.kind == mhnet_native::ProbeRecord::Kind::trigger) trigger = r.error;
                  if (r.kind == mhnet_native::ProbeRecord::Kind::state && r.observation.state == mhnet_native::kNwReady) saw_ready = true;
              } }
            CHECK(trigger == 0 && saw_ready && end.outcome == mhnet_native::ProbeOutcome::ready && end.observation.state == mhnet_native::kNwCancelled);
            ::close(listener);
            // Closed port: refused -> waiting (or failed) -> cancelled at the timeout; released.
            { std::lock_guard<std::mutex> l(m); records.clear(); }
            CHECK(probe.begin(2, {{127,0,0,1}, port}, true));
            CHECK(wait_for([&] { probe.poll(); return !probe.active(); }, 6000));
            CHECK(wait_for([&] { return backend->live() == 0; }, 2000));
            { std::lock_guard<std::mutex> l(m);
              for (auto& r : records) if (r.kind == mhnet_native::ProbeRecord::Kind::end) end = r; }
            CHECK(end.probe == 2 && (end.outcome == mhnet_native::ProbeOutcome::waiting_timeout || end.outcome == mhnet_native::ProbeOutcome::failed));
            CHECK(end.observation.state == mhnet_native::kNwCancelled && end.observation.error_domain == 1 && end.observation.error_code == ECONNREFUSED);
            // Cancellation while running (shutdown), then destruction drains the queue.
            std::uint16_t port2 = 0; const int l2 = loopback_listener(port2);
            ::close(l2);
            CHECK(probe.begin(3, {{127,0,0,1}, port2}, true));
            probe.shutdown();
            CHECK(wait_for([&] { return !probe.active(); }, 3000));
            CHECK(wait_for([&] { return backend->live() == 0; }, 2000));
            { std::lock_guard<std::mutex> l(m); for (auto& r : records) if (r.kind == mhnet_native::ProbeRecord::Kind::end) end = r; }
            CHECK(end.probe == 3 && end.outcome == mhnet_native::ProbeOutcome::shutdown);
            delete backend;
        }
    }
    // (2) Integration with a scripted backend.
    ::mkdir((g_dir + "/probe").c_str(), 0700);
    for (int pass = 0; pass < 3; ++pass) {
        FakePro pro; pro.members = {remote()};
        ScriptedProbeBackend scripted;
        const std::string flag = g_dir + "/probe/lnprobe";
        if (pass == 0) { FILE* f = std::fopen(flag.c_str(), "w"); std::fclose(f); } else if (pass == 2) ::unlink(flag.c_str());
        MHNetNativeTestEnvironment e;
        e.config_path = write_config("probe/valid9.json", kValidConfig); e.calls = &pro; e.interfaces = &g_ifs;
        e.thread.busy_interval_ms = 1; e.thread.idle_interval_ms = 5; e.probe_backend = &scripted;
        e.foreground = pass != 1;                                          // pass 1: opted in, background.
        CHECK(mhnet_native_test_reset_runtime(e)); clear_calls();
        [g authenticatePlayer];
        CHECK(mhnet_native_test_probe()->enabled() == (pass != 2));
        enter(g);
        CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);                // POSIX transport unaffected.
        CHECK(scripted.run_count() == (pass == 0 ? 1u : 0u));
        if (pass == 0) {
            CHECK(mhnet_native_test_probe()->active());
            cancel_wrapper(g, false); [g matchEnd];
            enter(g); (void)poll_first(g, kFlagSuccess);
            CHECK(scripted.run_count() == 1);                                // Still running: busy, no second run.
            mhnet_native_test_set_foreground(false);
            cancel_wrapper(g, false); [g matchEnd];
            enter(g); (void)poll_first(g, kFlagSuccess);
            CHECK(scripted.run_count() == 1);                                // Background: skipped.
            mhnet_native_shutdown();
            CHECK(scripted.cancel_count() == 1);                             // Shutdown cancels the running probe.
        } else {
            cancel_wrapper(g, false); [g matchEnd];
            mhnet_native_shutdown();
        }
        CHECK(calls_total() == 0);
    }
    mhnet_probe::flush();
    const std::string log = read_file(log_path);
    for (const char* needle : {"lnprobe.enabled value=1", "lnprobe.enabled value=0", "lnprobe.start probe=1", "lnprobe.skip", "\"background\"", "\"busy\""})
        if (log.find(needle) == std::string::npos) { std::fprintf(stderr, "log lacks %s\n", needle); ++g_failures; }
    for (const char* secret : {"192.168.", "127.0.0.1"})
        if (log.find(secret) != std::string::npos) { std::fprintf(stderr, "log leaks %s\n", secret); ++g_failures; }
}

// ---------------------------------------------------------------- Stage 4C.3B lobby dry run
static std::string config_with(const char* extra) {
    std::string s = kBaseConfig; const auto at = s.find("\"schema\": 1,"); s.insert(at + 12, std::string(" ") + extra + ","); return s;
}
static std::vector<std::uint8_t> lobby_record(std::uint16_t key, std::uint8_t family, const char* alias16) {
    std::vector<std::uint8_t> d(34, 0);
    d[0] = 0x11; d[1] = 0x22; d[2] = 0x33; d[3] = 0x44;               // BE32 datagram sequence.
    d[4] = family; d[5] = 0x10; d[6] = static_cast<std::uint8_t>(key >> 8); d[7] = static_cast<std::uint8_t>(key);
    d[10] = 0x92; d[11] = 0x34; d[12] = 0x8a; d[13] = 0xfe;
    std::memcpy(d.data() + 14, alias16, 16);
    d[30] = 0xe7; d[31] = 0xaa; d[32] = 0xff; d[33] = 0xff;
    return d;
}
static std::vector<std::uint8_t> psp_lobby_record(std::uint16_t key) {
    std::vector<std::uint8_t> d(24, 0);
    d[0] = 0x11; d[1] = 0x22; d[2] = 0x33; d[3] = 0x44;
    d[4] = 2; d[5] = 0x10; d[6] = static_cast<std::uint8_t>(key >> 8); d[7] = static_cast<std::uint8_t>(key);
    d[12] = 0x01; d[13] = 0x23;
    d[14] = 0xff; d[15] = 0xff; d[16] = 0xff; d[17] = 0xff; d[18] = 0xff; d[19] = 0xff;
    d[20] = 2; d[22] = 0xff; d[23] = 0xff;
    return d;
}
// Multi-record native lobby datagram (Stage 4C.3B.1): BE32 sequence + `count` 30-byte records,
// every record addressed to `alias16`.
static std::vector<std::uint8_t> lobby_records(std::uint16_t key, std::uint8_t family, const char* alias16, int count) {
    std::vector<std::uint8_t> d{0x11, 0x22, 0x33, 0x44};
    for (int i = 0; i < count; ++i) {
        std::uint8_t h[30] = {};
        h[0] = family; h[1] = 0x10; h[2] = static_cast<std::uint8_t>(key >> 8); h[3] = static_cast<std::uint8_t>(key);
        h[6] = 0x92; h[7] = 0x34; h[8] = 0x8a; h[9] = 0xfe;
        std::memcpy(h + 10, alias16, 16);
        h[26] = 0xe7; h[27] = 0xaa; h[28] = 0xff; h[29] = 0xff;
        d.insert(d.end(), h, h + 30);
    }
    return d;
}
// Envelope written by the game's send wrapper 0x100456D44: [type][unwritten][port LE] + payload.
static NSData* envelope(const std::vector<std::uint8_t>& payload, std::uint8_t type = 0, unsigned port = 10000) {
    std::vector<std::uint8_t> b{type, 0xAB, static_cast<std::uint8_t>(port & 0xFF), static_cast<std::uint8_t>(port >> 8)};
    b.insert(b.end(), payload.begin(), payload.end());
    return [NSData dataWithBytes:b.data() length:b.size()];
}
static std::string broadcast_alias() {
    NativePeerAlias a{}; CHECK(encode_broadcast(kBroadcastMac, a) == Status::ok); return std::string(a.begin(), a.end());
}
static void reset_lobby(FakePro& pro, const std::string& config, const std::string& capture_dir = {},
                        std::function<void()> tap_hook = nullptr,
                        LobbyUdpMode lobby_mode = LobbyUdpMode::disabled,
                        PdpSocketSyscalls* udp_calls = nullptr) {
    MHNetNativeTestEnvironment e;
    e.config_path = config; e.calls = &pro; e.interfaces = &g_ifs;
    e.thread.busy_interval_ms = 1; e.thread.idle_interval_ms = 5;
    e.capture_directory = capture_dir; e.lobby_tap_hook = std::move(tap_hook);
    e.lobby_mode = lobby_mode; e.udp_calls = udp_calls;
    CHECK(mhnet_native_test_reset_runtime(e));
    clear_calls();
}
static std::size_t files_in(const std::string& dir) {
    std::size_t n = 0; if (DIR* d = opendir(dir.c_str())) { while (dirent* e = readdir(d)) if (e->d_name[0] != '.') ++n; closedir(d); } return n;
}
static std::string only_capture(const std::string& dir) {
    std::string found;
    if (DIR* d = opendir(dir.c_str())) { while (dirent* e = readdir(d)) if (std::strncmp(e->d_name, "mhnet-lobby-", 12) == 0) found = dir + "/" + e->d_name; closedir(d); }
    return found;
}
static void test_receive_fidelity(GameCenterSupport* g) {
    // Real hooks -> threaded owner -> bridge -> Session/codec, scripted TCP/UDP only.
    for (int scenario=0;scenario<8;++scenario) {
        FakePro pro; pro.members={remote()}; FakeUdp udp;
        const auto base=std::string(g_dir)+"/fidelity-"+std::to_string(scenario);
        MHNetNativeTestEnvironment e; e.calls=&pro; e.interfaces=&g_ifs;
        e.capture_directory=base; e.lobby_mode=LobbyUdpMode::receive_only; e.udp_calls=&udp;
        e.thread.busy_interval_ms=1; e.thread.idle_interval_ms=5;
        const bool enabled=scenario!=0;
        e.config_path=write_config(("fidelity-"+std::to_string(scenario)+".json").c_str(),
            config_with(enabled ? "\"lobby_udp\": \"receive_only\", \"lobby_receive_fidelity\": true" : "\"lobby_udp\": \"receive_only\"").c_str());
        std::atomic<bool> writer_entered{false}, writer_release{false};
        if(scenario==2) e.fidelity_output_hook=[](void* p,int&,char* alias,unsigned short* port) {
            static_cast<unsigned char*>(p)[0]=0xEE; alias[0]='z'; *port=12345;
        };
        unsigned writes=0;
        if(scenario==3) e.fidelity_write=[&](int fd,const void* b,std::size_t n)->ssize_t {
            if(writes++==0) return ::write(fd,b,std::min<std::size_t>(n,8)); errno=EIO; return -1;
        };
        if(scenario==4) { // Existing files never limit, delete or overwrite a new record (standing requirement).
            CHECK(::mkdir((base+"Fidelity").c_str(),0700)==0);
            for(int i=0;i<8;++i) { FILE* f=std::fopen((base+"Fidelity/mhnet-rxfidelity-old"+std::to_string(i)).c_str(),"wb"); CHECK(f); if(f) std::fclose(f); }
        }
        if(scenario==5) e.fidelity_before_write=[&] {
            writer_entered.store(true); (void)wait_for([&]{ return writer_release.load(); });
        };
        if(scenario==6) e.fidelity_output_hook=[](void*,int& n,char*,unsigned short*) { n=0; };
        CHECK(mhnet_native_test_reset_runtime(e)); [g authenticatePlayer]; [g setPlayerGroup:24000];
        [g setMatchOnline:YES]; [g setFirstMatchMakingFlg:0]; [g setMatchProc:1];
        auto* owner=mhnet_native_test_owner(); CHECK(owner);
        CHECK(wait_for([&]{ return owner && owner->view().joined; })); CHECK([g UdpOpen]==1);
        CHECK(wait_for([&]{ ReceiveContext c; return mhnet_native_test_adapter()->receive_request(c) && mhnet_native_test_adapter()->receive_ready(c); }));
        auto* fidelity=mhnet_native_test_fidelity(); CHECK(bool(fidelity)==enabled);
        const auto psp=psp_lobby_record(0x6003); udp.inject(10000,remote().ipv4,10000,psp);
        CHECK(wait_for([&]{ return owner->stats().lobby_rx_enqueued==1; }));
        char data[64]{},alias[16]{}; unsigned short port=0;
        const int n=[g receiveUDP:data maxLength:64 sender:scenario==7?data:alias recvPort:&port];
        CHECK(n==(scenario==6?0:34));
        if(scenario==2) CHECK(data[0]==static_cast<char>(0xEE) && alias[0]=='z' && port==12345);
        if(scenario==0) CHECK(files_in(base+"Fidelity")==0);
        else if(scenario==6 || scenario==7) CHECK(fidelity->state.load()==FidelityState::inconclusive && fidelity->output_copies==0);
        else {
            if(scenario==5) {
                CHECK(wait_for([&]{ return writer_entered.load(); }));
                // A blocked diagnostic writer is not a prerequisite for networking settlement.
                CHECK(owner->stop()==Status::ok); writer_release.store(true);
            }
            CHECK(wait_for([&]{ const auto state=fidelity->state.load(); return state==FidelityState::written || state==FidelityState::write_failed; }));
            const bool failure=scenario==3;
            CHECK(fidelity->state.load()==(failure?FidelityState::write_failed:FidelityState::written));
            if(scenario==4) CHECK(files_in(base+"Fidelity")==9);   // All 8 earlier files kept, new record added.
            else {
                const auto directory=base+"Fidelity"; DIR* d=::opendir(directory.c_str()); CHECK(d); std::string path;
                if(d) { while(auto* entry=::readdir(d)) if(std::strncmp(entry->d_name,"mhnet-rxfidelity-",17)==0) path=directory+"/"+entry->d_name; ::closedir(d); }
                CHECK(!path.empty()); std::vector<std::uint8_t> bytes; FILE* f=std::fopen(path.c_str(),"rb"); CHECK(f);
                if(f) { int ch; while((ch=std::fgetc(f))!=EOF) bytes.push_back(static_cast<std::uint8_t>(ch)); std::fclose(f); }
                FidelityRecord record; const bool decoded=decode_fidelity(bytes.data(),bytes.size(),record); CHECK(decoded==!failure);
                if(decoded) {
                    CHECK(record.returned==34 && record.max_length==64); CHECK(record.input.original_size==psp.size());
                    CHECK(std::equal(psp.begin(),psp.end(),record.input.original.begin())); CHECK(compare_fidelity(record)==(scenario!=2));
                    if(scenario==2) CHECK(record.actual[0]==0xEE && record.actual_sender[0]=='z' && record.actual_port==12345);
                    struct stat st{}; CHECK(::stat(path.c_str(),&st)==0 && (st.st_mode&0777)==0600);
                    CHECK(::stat(directory.c_str(),&st)==0 && (st.st_mode&0777)==0700);
                }
            }
        }
        CHECK(mhnet_native_test_lobby().inbound->stats().depth==0);
        if(scenario!=5) CHECK(owner->stop()==Status::ok);
        CHECK(udp.sent.empty()); CHECK(mhnet_native_test_lobby().rx_delivered==1);
        [g matchEnd];
    }
}

static void test_lobby_receive(GameCenterSupport* g) {
    FakePro pro; pro.members = {remote()};
    FakeUdp udp;
    reset_lobby(pro, write_config("lobby-receive.json", config_with("\"lobby_udp\": \"receive_only\"").c_str()),
                {}, nullptr, LobbyUdpMode::receive_only, &udp);
    g_return_int = 99;
    [g authenticatePlayer];
    enter(g);
    CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
    OwnerThread* o = mhnet_native_test_owner();
    CHECK(o);
    auto ready_current = [&] {
        ReceiveContext c;
        if (!mhnet_native_test_adapter()->receive_request(c)) return false;
        const auto v = o->view();
        return v.udp_receive_ready && same_receive_token(v.udp_receive_token, c.token) &&
               mhnet_native_test_adapter()->receive_ready(c);
    };
    CHECK(wait_for([&] { return o->view().udp_data_plane && o->view().udp_bridge_open; }));
    CHECK(udp.fd_for(10000) >= 0 && udp.fd_for(20001) >= 0);
    CHECK([g UdpOpen] == 1);
    CHECK(wait_for([&] { return ready_current(); }));

    const auto psp = psp_lobby_record(0x6003);
    udp.inject(10000, remote().ipv4, 10000, psp);
    CHECK(wait_for([&] { return o->stats().lobby_rx_enqueued == 1; }));
    char buf[64]; char sender[20]; unsigned short port = 0;
    std::memset(buf, 0x5A, sizeof buf); std::memset(sender, 0x5A, sizeof sender);
    CHECK([g receiveUDP:buf maxLength:64 sender:sender recvPort:&port] == 34);
    CHECK(port == 10000);
    NativePeerAlias alias{}; CHECK(encode_unicast(remote().mac, alias) == Status::ok);
    CHECK(std::memcmp(sender, alias.data(), 16) == 0);
    CHECK(buf[0] == 0x11 && buf[3] == 0x44 && buf[4] == 2 && buf[7] == 3);

    udp.inject(10000, remote().ipv4, 10000, psp);
    CHECK(wait_for([&] { return o->stats().lobby_rx_enqueued == 2; }));
    std::memset(buf, 0x5A, sizeof buf);
    CHECK([g receiveUDP:buf maxLength:10 sender:sender recvPort:&port] == 10);
    CHECK(buf[10] == 0x5A && port == 10000);
    CHECK(mhnet_native_test_lobby().rx_truncated == 1);

    char empty_sender[16]; std::memset(empty_sender, 0x5A, 16);
    CHECK([g receiveUDP:buf maxLength:64 sender:empty_sender recvPort:&port] == 0);
    CHECK(mhnet_native_test_lobby().rx_empty >= 1);
    CHECK([g receiveUDP:nil maxLength:64 sender:empty_sender recvPort:&port] == 0);
    CHECK([g receiveUDP:buf maxLength:64 sender:nil recvPort:&port] == 0);
    CHECK([g receiveUDP:buf maxLength:0 sender:empty_sender recvPort:&port] == 0);

    [g UdpClose:0];
    const auto before_closed = o->stats();
    const auto discarded = before_closed.barrier_socket_discarded + before_closed.barrier_staged_discarded + before_closed.lobby_rx_udp_closed;
    udp.inject(10000, remote().ipv4, 10000, psp);
    CHECK([g receiveUDP:buf maxLength:64 sender:sender recvPort:&port] == 0);
    CHECK([g UdpOpen] == 1);
    CHECK(wait_for([&] { return ready_current(); }));
    CHECK([g receiveUDP:buf maxLength:64 sender:sender recvPort:&port] == 0);
    const auto after_closed = o->stats();
    // An already-in-flight old pump can consume it before the barrier. Both paths must
    // discard exactly once; neither may deliver or credit a new context.
    CHECK(after_closed.barrier_socket_discarded + after_closed.barrier_staged_discarded + after_closed.lobby_rx_udp_closed == discarded + 1);

    // Native hooks, real owner/codec, scripted UDP: nested refs and competing receive/close.
    for (int schedule = 0; schedule < 3; ++schedule) {
        CHECK(wait_for([&] { return ready_current(); }));
        const auto enqueued = o->stats().lobby_rx_enqueued;
        udp.inject(10000, remote().ipv4, 10000, psp);
        CHECK(wait_for([&] { return o->stats().lobby_rx_enqueued == enqueued + 1; }));
        const auto activations = o->stats().barrier_activated;
        CHECK([g UdpOpen] == 2); [g UdpClose:0];
        CHECK(ready_current() && o->stats().barrier_activated == activations);
        const auto flushes = mhnet_native_test_lobby().rx_closed_flushed;
        std::memset(buf, 0x5A, sizeof buf); std::memset(sender, 0x5A, sizeof sender); port = 77;
        int copied = -1;
        auto receive = [&] { copied = [g receiveUDP:buf maxLength:64 sender:sender recvPort:&port]; };
        if (schedule == 0) { receive(); [g UdpClose:0]; }
        if (schedule == 1) { [g UdpClose:0]; receive(); }
        if (schedule == 2) {
            std::atomic<int> ready{0}; std::atomic<bool> go{false};
            std::thread receiver([&] { ++ready; while (!go.load()) std::this_thread::yield(); receive(); });
            std::thread closer([&] { ++ready; while (!go.load()) std::this_thread::yield(); [g UdpClose:0]; });
            while (ready.load() != 2) std::this_thread::yield(); go = true;
            receiver.join(); closer.join();
        }
        const auto flushed = mhnet_native_test_lobby().rx_closed_flushed - flushes;
        CHECK((copied == 34 && flushed == 0 && port == 10000 && std::memcmp(sender, alias.data(), 16) == 0) ||
              (copied == 0 && flushed == 1 && port == 77 && buf[0] == 0x5A && sender[0] == 0x5A));
        CHECK([g UdpOpen] == 1);
    }
    CHECK(wait_for([&] { return ready_current(); }));

    const std::vector<std::uint8_t> malformed{0x11, 0x22};
    udp.inject(10000, remote().ipv4, 10000, malformed);
    const std::vector<std::uint8_t> too_large(8193, 1);
    udp.inject(10000, remote().ipv4, 10000, too_large);
    udp.inject(10000, {192,168,1,99}, 10000, psp);
    udp.inject(20001, remote().ipv4, 20001, psp);
    CHECK(wait_for([&] { return o->stats().lobby_rx_rejected +
                               o->stats().lobby_rx_no_peer +
                               o->stats().lobby_rx_bridge > 0; }));

    cancel_wrapper(g, false);
    CHECK(wait_for([&] { return pro.live() == 0 && mhnet_native_test_adapter()->outstanding() == 0; }));
    CHECK(udp.closed.size() >= 2);
    CHECK(udp.sent.empty());
    [g matchEnd];
    mhnet_native_shutdown();
}

static void test_lobby_receive_bind_failure(GameCenterSupport* g) {
    FakePro pro; pro.members = {remote()};
    FakeUdp udp; udp.bind_error_after = 1;
    reset_lobby(pro, write_config("lobby-receive-bind.json", config_with("\"lobby_udp\": \"receive_only\"").c_str()),
                {}, nullptr, LobbyUdpMode::receive_only, &udp);
    [g authenticatePlayer];
    enter(g);
    CHECK(wait_for([&] { return mhnet_native_test_owner() &&
                               mhnet_native_test_owner()->stats().udp_open_failures >= 1; }));
    CHECK([g isFirstMatchMaking] == kFlagFailure);
    CHECK(!mhnet_native_test_owner()->view().udp_bridge_open);
    CHECK(udp.sent.empty());
    mhnet_native_shutdown();
}
static void test_lobby_receive_transport_failure(GameCenterSupport* g) {
    for (std::uint16_t port : {std::uint16_t{10000}, std::uint16_t{20001}}) {
        for (bool uncertain : {false, true}) {
            FakePro pro; pro.members = {remote()}; FakeUdp udp;
            reset_lobby(pro, write_config("lobby-transport-failure.json", config_with("\"lobby_udp\": \"receive_only\"").c_str()),
                        {}, nullptr, LobbyUdpMode::receive_only, &udp);
            [g authenticatePlayer]; enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
            OwnerThread* o = mhnet_native_test_owner(); Adapter* a = mhnet_native_test_adapter(); CHECK(o && a);
            CHECK([g UdpOpen] == 1);
            CHECK(wait_for([&] {
                ReceiveContext c; if (!a->receive_request(c)) return false;
                const auto v = o->view(); return v.udp_receive_ready && same_receive_token(v.udp_receive_token, c.token) && a->receive_ready(c);
            }));
            udp.inject(10000, remote().ipv4, 10000, psp_lobby_record(0x6003));
            CHECK(wait_for([&] { return o->stats().lobby_rx_enqueued == 1; }));
            auto* inbound = mhnet_native_test_lobby().inbound;
            CHECK(inbound->stats().depth == 1);
            ReceiveContext active; CHECK(a->receive_request(active)); const int failed_fd = udp.fd_for(port);
            std::mutex receive_mutex; std::condition_variable receive_cv;
            bool start_receive = false, receive_done = false, failed_boundary = false;
            std::atomic<bool> receive_timeout{false}; int copied = -1; unsigned short concurrent_port = 77;
            std::uint8_t concurrent_bytes[64]; std::memset(concurrent_bytes, 0x5A, sizeof concurrent_bytes);
            char concurrent_sender[16]; std::memset(concurrent_sender, 0x5A, sizeof concurrent_sender);
            std::thread native_receiver([&] {
                std::unique_lock<std::mutex> lock(receive_mutex);
                if (!receive_cv.wait_for(lock, std::chrono::seconds(2), [&] { return start_receive; })) {
                    receive_timeout = true; return;
                }
                lock.unlock();
                copied = [g receiveUDP:concurrent_bytes maxLength:64 sender:concurrent_sender recvPort:&concurrent_port];
                lock.lock(); receive_done = true; receive_cv.notify_one();
            });
            udp.observe_close([&](int fd) {
                CHECK(!a->receive_ready(active) && inbound->stats().depth == 0);
                if (fd == failed_fd) {
                    CHECK(!failed_boundary); failed_boundary = true;
                    std::unique_lock<std::mutex> lock(receive_mutex);
                    start_receive = true; receive_cv.notify_one();
                    CHECK(receive_cv.wait_for(lock, std::chrono::seconds(2), [&] { return receive_done; }));
                }
            });
            udp.receive_error(port, EIO, uncertain);
            CHECK(wait_for([&] { return o->view().phase == (uncertain ? OwnerPhase::blocked : OwnerPhase::idle); }));
            native_receiver.join();
            CHECK(failed_boundary && !receive_timeout.load() && copied == 0 && concurrent_port == 77);
            CHECK(std::all_of(std::begin(concurrent_bytes), std::end(concurrent_bytes), [](std::uint8_t v) { return v == 0x5A; }));
            CHECK(std::all_of(std::begin(concurrent_sender), std::end(concurrent_sender), [](char v) { return v == 0x5A; }));
            CHECK(!o->view().udp_receive_ready && ![g matchingFlg] && [g matchOnline]);   // §34: matchOnline kept.
            CHECK([g update] == kUpdateConnectionLost && [g update] == kUpdateConnectionLost);
            std::uint8_t buffer[64]; std::memset(buffer, 0x5A, sizeof buffer);
            char sender[16]; std::memset(sender, 0x5A, sizeof sender); unsigned short source_port = 77;
            CHECK([g receiveUDP:buffer maxLength:64 sender:sender recvPort:&source_port] == 0);
            CHECK(buffer[0] == 0x5A && sender[0] == 0x5A && source_port == 77);
            CHECK(mhnet_native_test_lobby().inbound->stats().depth == 0 && o->stats().lobby_in_flushed == 1);
            CHECK(pro.live() == 0 && udp.fd_for(10000) < 0 && udp.fd_for(20001) < 0);
            CHECK(o->stats().lobby_rx_bridge == 1 && o->stats().lobby_rx_rejected == 0);
            CHECK(o->stats().closed_sent == (uncertain ? 0U : 1U) && o->stats().lost_sent == (uncertain ? 1U : 0U));
            if (uncertain) {
                enter(g); // No replacement connection may bypass the uncertain UDP close.
                CHECK(wait_for([&] { return o->stats().joins_refused_blocked >= 1; }));
                CHECK(pro.opened() == 1 && o->view().phase == OwnerPhase::blocked);
            }
            mhnet_native_shutdown();
            CHECK(udp.closed.size() == 2 && udp.closed[0] != udp.closed[1]);
            CHECK(udp.sent.empty() && udp.socket_calls_off_worker == 0);
            CHECK(o->stats().lobby_rx_bridge == 1 && o->stats().lobby_rx_rejected == 0);
            udp.observe_close({});
        }
    }
}

static void test_barrier_close_diagnostic(GameCenterSupport* g) {
    // Fresh normal-limit logger: prior suites may have consumed this channel's token bucket.
    // Isolate the diagnostic fixture rather than bypass production rate limiting.
    mhnet_probe::shutdown();
    const auto directory = g_dir + "/ledger-diagnostic-log";
    CHECK(::mkdir(directory.c_str(), 0700) == 0);
    CHECK(mhnet_native_test_open_log(directory.c_str()));
    FakePro pro; pro.members = {remote()}; FakeUdp udp;
    reset_lobby(pro, write_config("ledger-diagnostic.json", config_with("\"lobby_udp\": \"receive_only\"").c_str()),
                {}, nullptr, LobbyUdpMode::receive_only, &udp);
    [g authenticatePlayer]; enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
    auto* o = mhnet_native_test_owner(); auto* a = mhnet_native_test_adapter();
    CHECK([g UdpOpen] == 1);
    CHECK(wait_for([&] { ReceiveContext c; return a->receive_request(c) && a->receive_ready(c); }));
    udp.inject(10000, remote().ipv4, 10000, psp_lobby_record(0x6003));
    CHECK(wait_for([&] { return o->stats().lobby_rx_enqueued == 1; }));
    mhnet_native_test_monitor(); mhnet_probe::flush();
    const auto before = o->stats(); const auto path = mhnet_probe::log_path();
    const auto old_log = read_file(path);
    [g UdpClose:0];
    mhnet_native_test_monitor(); mhnet_probe::flush();
    const auto after = o->stats(); const auto appended = read_file(path).substr(old_log.size());
    CHECK(before.barrier_attempts == after.barrier_attempts && before.barrier_activated == after.barrier_activated &&
          before.barrier_failures == after.barrier_failures && before.barrier_socket_calls == after.barrier_socket_calls);
    CHECK(appended.find("lobby.barrier") != std::string::npos);
    CHECK(appended.find("lifetime_flushed=1 ready=0 generation=") != std::string::npos);
    CHECK(appended.find(" epoch=") != std::string::npos && appended.find(" revision=") != std::string::npos);
    // Every post fits the logger's eight-field limit; do not rely on silent truncation.
    // The repeated token correlates records, but does not make owner metrics transactional
    // with Adapter state or make the two independently posted records an atomic pair.
    for (const auto& record : {std::make_pair(" lobby.barrier ", 8), std::make_pair(" lobby.barrier.io ", 7)}) {
        const auto at = appended.find(record.first); CHECK(at != std::string::npos);
        if (at == std::string::npos) continue;
        const auto line = appended.substr(at, appended.find('\n', at) - at);
        CHECK(std::count(line.begin(), line.end(), '=') == record.second);
        CHECK(line.find("generation=") != std::string::npos && line.find("epoch=") != std::string::npos && line.find("revision=") != std::string::npos);
    }
    const auto length = read_file(path).size(); mhnet_native_test_monitor(); mhnet_probe::flush();
    CHECK(read_file(path).substr(length).find("lobby.barrier") == std::string::npos);
    // Real hooks + threaded owner: consume inbound and complete outbound translation,
    // leaving both queues empty before terminal retirement.
    CHECK([g UdpOpen] == 1);
    CHECK(wait_for([&] { ReceiveContext c; return a->receive_request(c) && a->receive_ready(c); }));
    udp.inject(10000, remote().ipv4, 10000, psp_lobby_record(0x6003));
    CHECK(wait_for([&] { return o->stats().lobby_rx_enqueued == 2; }));
    char buffer[128], sender[16]; unsigned short port{};
    CHECK([g receiveUDP:buffer maxLength:128 sender:sender recvPort:&port] == 34);
    const auto all = lobby_record(0x6003, 2, broadcast_alias().c_str());
    CHECK([g sendUDPALL:envelope(all)] == 0);
    CHECK(wait_for([&] { return o->stats().lobby_translated == 1; }));
    mhnet_native_test_monitor(); mhnet_probe::flush();
    const auto terminal_start = read_file(path).size(); const auto prior = o->stats();
    CHECK(o->stop() == Status::ok); // Real owner terminal shutdown, no queued packets to flush.
    mhnet_native_test_monitor(); mhnet_probe::flush();
    const auto terminal_log = read_file(path).substr(terminal_start); const auto settled = o->stats();
    CHECK(prior.lobby_dequeued == settled.lobby_dequeued && prior.lobby_translated == settled.lobby_translated &&
          prior.lobby_rejected == settled.lobby_rejected && prior.lobby_flushed == settled.lobby_flushed &&
          prior.lobby_rx_bridge == settled.lobby_rx_bridge && prior.lobby_rx_enqueued == settled.lobby_rx_enqueued &&
          prior.lobby_rx_rejected == settled.lobby_rx_rejected);
    CHECK(terminal_log.find("lobby.receive.owner rx_rejected=0 bridge_open=0") != std::string::npos);
    CHECK(terminal_log.find("high_water=1 data_plane=0") != std::string::npos);
    auto* out = mhnet_native_test_lobby().outbound;
    CHECK(out->stats().depth == 0 && mhnet_native_test_lobby().inbound->stats().depth == 0);
    // Stopped owner leaves the queue open. Isolate high_water alone using real queue
    // operations; pushed/popped are not displayed by lobby.owner. No socket work occurs.
    const auto high_start = read_file(path).size(); const std::uint8_t byte = 1;
    CHECK(out->push(PeerTicket{}, &byte, 1, 0) == OutboundLobbyQueue::Push::ok);
    CHECK(out->push(PeerTicket{}, &byte, 1, 0) == OutboundLobbyQueue::Push::ok);
    auto entry = std::make_unique<OutboundLobbyEntry>(); CHECK(out->pop(*entry) && out->pop(*entry));
    mhnet_native_test_monitor(); mhnet_probe::flush();
    CHECK(read_file(path).substr(high_start).find("high_water=2 data_plane=0") != std::string::npos);
    CHECK(out->stats().depth == 0); mhnet_native_shutdown();
}

static void test_send_fidelity(GameCenterSupport* g) {
    for(const char* mode:{"disabled","dry_run","receive_only"}) {
        FakePro pro; FakeUdp udp;
        reset_lobby(pro,write_config((std::string("send-inactive-")+mode+".json").c_str(),
            config_with((std::string("\"lobby_udp\": \"")+mode+"\", \"lobby_send_fidelity\": true").c_str()).c_str()),{},nullptr,LobbyUdpMode::disabled,&udp);
        [g authenticatePlayer]; CHECK(!mhnet_native_test_send_fidelity()); mhnet_native_shutdown();
    }
    for(int scenario=0;scenario<4;++scenario) {
        FakePro pro; pro.members={remote()}; FakeUdp udp;
        const auto base=std::string(g_dir)+"/send-fidelity-"+std::to_string(scenario);
        MHNetNativeTestEnvironment e;
        e.config_path=write_config(("send-fidelity-"+std::to_string(scenario)+".json").c_str(),
            config_with(scenario==0 ? "\"lobby_udp\": \"bidirectional\"" : "\"lobby_udp\": \"bidirectional\", \"lobby_send_fidelity\": true").c_str());
        e.calls=&pro; e.interfaces=&g_ifs; e.capture_directory=base; e.lobby_mode=LobbyUdpMode::bidirectional; e.udp_calls=&udp;
        if(scenario==2) e.send_fidelity_write=[](int,const void*,std::size_t)->ssize_t { errno=EIO; return -1; };
        if(scenario==3) { ::mkdir((base+"SendFidelity").c_str(),0700);
            for(int i=0;i<8;++i) { FILE* f=std::fopen((base+"SendFidelity/mhnet-txfidelity-old"+std::to_string(i)).c_str(),"wb"); CHECK(f); if(f) std::fclose(f); } }
        CHECK(mhnet_native_test_reset_runtime(e)); [g authenticatePlayer];
        auto* fidelity=mhnet_native_test_send_fidelity(); CHECK(bool(fidelity)==(scenario!=0));
        enter(g); CHECK(poll_first(g,kFlagSuccess)==kFlagSuccess); CHECK([g UdpOpen]==1);
        auto* adapter=mhnet_native_test_adapter();
        CHECK(wait_for([&] { ReceiveContext c; return adapter->receive_request(c) && adapter->receive_ready(c); }));
        const auto packet=lobby_record(0x6003,2,broadcast_alias().c_str()); CHECK([g sendUDPALL:envelope(packet)]==0);
        CHECK(wait_for([&] { std::lock_guard<std::mutex> lock(udp.m); return udp.sent.size()==1; }));
        if(fidelity) {
            CHECK(wait_for([&] { (void)[g update]; return fidelity->state.load()==FidelityState::written || fidelity->state.load()==FidelityState::write_failed; }));
            CHECK(fidelity->state.load()==(scenario==2 ? FidelityState::write_failed : FidelityState::written));
            if(scenario==3) CHECK(files_in(base+"SendFidelity")==9);   // No file-count limit; earlier files kept.
            CHECK(compare_send_fidelity(fidelity->record));
            if(scenario==1) {
                const auto directory=base+"SendFidelity"; DIR* d=::opendir(directory.c_str()); CHECK(d); std::string path;
                if(d) { while(auto* entry=::readdir(d)) if(std::strncmp(entry->d_name,"mhnet-txfidelity-",17)==0) path=directory+"/"+entry->d_name; ::closedir(d); }
                std::ifstream input(path,std::ios::binary); std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)),{});
                SendFidelityRecord record; CHECK(decode_send_fidelity(bytes.data(),bytes.size(),record)); CHECK(compare_send_fidelity(record));
            }
        }
        // Diagnostic absence/failure never suppresses the next actual send.
        CHECK([g sendUDPALL:envelope(packet)]==0);
        CHECK(wait_for([&] { std::lock_guard<std::mutex> lock(udp.m); return udp.sent.size()==2; }));
        cancel_wrapper(g,false); CHECK(wait_for([&] { return adapter->outstanding()==0 && pro.live()==0; })); mhnet_native_shutdown();
    }
}

// I1 server profiles: servers.json next to mhnet.json selects the session's profile. No store keeps
// the legacy LAN profile (every other test); a custom LAN profile runs the unchanged LAN path; a
// relay profile with a host name is resolved on the owner's side (I5) and its PRO connection goes to
// the resolved public address; an unresolvable name fails without any connection; a direct profile
// is refused; a broken store refuses the configuration (pass-through), never guesses.
static void test_server_profiles(GameCenterSupport* g) {
    const auto profile_dir = [](const char* name, const char* store) {
        const std::string dir = g_dir + "/" + name; mkdir(dir.c_str(), 0700);
        if (store) { FILE* f = std::fopen((dir + "/servers.json").c_str(), "wb"); std::fputs(store, f); std::fclose(f); }
        return std::string(name) + "/mhnet.json";
    };
    { FakePro pro; pro.members = {remote()};
      reset(pro, write_config(profile_dir("profile-lan", "{\"schema\":1,\"selected\":\"custom:box\",\"custom\":[{\"id\":\"box\",\"host\":\"192.168.1.10\",\"transport\":\"lan\"}]}").c_str(), kValidConfig));
      [g authenticatePlayer];
      auto* a = mhnet_native_test_adapter();
      CHECK(a->mode() == BackendMode::mhnet && a->config().profile.id == "custom:box" && a->config().profile.transport == ServerTransport::lan);
      CHECK((a->config().lan.local == Ipv4Address{}) && a->config().lan.peer_count == 0);   // Automatic local, PRO peers.
      enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess && pro.opened() == 1);
      cancel_wrapper(g, false);
      CHECK(wait_for([&] { return mhnet_native_test_owner()->view().phase == OwnerPhase::idle; })); }
    { TableResolver dns; dns.table["relay.example.org"] = Ipv4Address{198,51,100,7}; g_resolver = &dns;
      FakePro pro; pro.members = {remote()};
      reset(pro, write_config(profile_dir("profile-relay", "{\"schema\":1,\"selected\":\"custom:home\",\"custom\":[{\"id\":\"home\",\"host\":\"relay.example.org\"}]}").c_str(), kValidConfig));
      [g authenticatePlayer];
      auto* a = mhnet_native_test_adapter();
      CHECK(a->mode() == BackendMode::mhnet && a->config().profile.transport == ServerTransport::relay && a->config().profile.port_offset == 10000);
      enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
      { std::lock_guard<std::mutex> l(pro.m); CHECK((pro.last_connect.ipv4 == Ipv4Address{198,51,100,7}) && pro.last_connect.port == 27312); }
      CHECK(wait_for([&] { return mhnet_native_test_owner()->stats().resolve_resolved == 1; }));
      const auto st = mhnet_native_test_owner()->stats();
      CHECK(pro.opened() == 1 && dns.lookups() == 1 && dns.calls_on_main == 0 && st.resolve_resolved == 1 && st.relay_sessions == 1);
      cancel_wrapper(g, false);
      CHECK(wait_for([&] { return mhnet_native_test_owner()->view().phase == OwnerPhase::idle; }));
      mhnet_native_shutdown(); g_resolver = nullptr; }
    { TableResolver dns; g_resolver = &dns;                          // Unresolvable: no connection, no fallback.
      FakePro pro; pro.members = {remote()};
      reset(pro, write_config(profile_dir("profile-relay-missing", "{\"schema\":1,\"selected\":\"custom:home\",\"custom\":[{\"id\":\"home\",\"host\":\"missing.example.org\"}]}").c_str(), kValidConfig));
      [g authenticatePlayer];
      enter(g); CHECK(poll_first(g, kFlagFailure) == kFlagFailure);
      // Owner statistics are published after the step that delivered the result.
      CHECK(wait_for([&] { return mhnet_native_test_owner()->stats().resolve_failed == 1; }));
      const auto st = mhnet_native_test_owner()->stats();
      CHECK(pro.opened() == 0 && dns.lookups() == 1 && st.resolve_failed == 1 && st.last_start_failure.operation == StartOperation::resolve);
      mhnet_native_shutdown(); g_resolver = nullptr; }
    { FakePro pro; pro.members = {remote()};                         // Direct (internet P2P) stays refused.
      reset(pro, write_config(profile_dir("profile-direct", "{\"schema\":1,\"selected\":\"custom:p2p\",\"custom\":[{\"id\":\"p2p\",\"host\":\"198.51.100.7\",\"transport\":\"direct\"}]}").c_str(), kValidConfig));
      [g authenticatePlayer];
      enter(g); CHECK(poll_first(g, kFlagFailure) == kFlagFailure);
      CHECK(wait_for([&] { return mhnet_native_test_owner()->stats().profiles_refused == 1; }) && pro.opened() == 0); }
    { FakePro pro;
      reset(pro, write_config(profile_dir("profile-broken", "{\"schema\":1,\"selected\":\"custom:none\"}").c_str(), kValidConfig));
      check_forwarding(g);
      CHECK(mhnet_native_test_adapter()->mode() == BackendMode::pass_through && mhnet_native_test_adapter()->config_status() == ConfigStatus::unknown_profile && pro.opened() == 0); }
    { FakePro pro;                                                   // Schema 2 without a server needs a profile.
      reset(pro, write_config(profile_dir("profile-none", nullptr).c_str(), "{ \"schema\": 2, \"lobby_udp\": \"disabled\" }"));
      check_forwarding(g);
      CHECK(mhnet_native_test_adapter()->mode() == BackendMode::pass_through && mhnet_native_test_adapter()->config_status() == ConfigStatus::no_profile); }
}

// Automatic network configuration: a configuration with only schema and server. The installation
// MAC is generated once next to the configuration and reused; the local address comes from the
// interfaces and PRO membership admits the (unlisted) remote peer.
static void test_automatic_configuration(GameCenterSupport* g) {
    const char* minimal = "{ \"schema\": 1, \"server\": \"192.168.1.10\" }";
    const std::string dir = g_dir + "/auto-config"; mkdir(dir.c_str(), 0700);
    const std::string mac_path = dir + "/mhnet-mac";
    std::string first;
    for (int round = 0; round < 2; ++round) {
        FakePro pro; pro.members = {remote()}; FakeUdp udp;   // Default lobby UDP: bidirectional.
        reset_lobby(pro, write_config("auto-config/mhnet.json", minimal), {}, nullptr, LobbyUdpMode::bidirectional, &udp);
        [g authenticatePlayer];
        auto* a = mhnet_native_test_adapter();
        CHECK(a->mode() == BackendMode::mhnet && a->config_status() == ConfigStatus::ok && calls_of("authenticatePlayer") == 0);
        const std::string stored = read_file(mac_path);
        MacAddress parsed{}; CHECK(stored.size() == 18 && stored.back() == '\n' && parse_virtual_mac(stored.substr(0, 17), parsed));
        CHECK((parsed[0] & 0x03) == 0x02 && a->config().mac == parsed && a->config().mac_auto);
        CHECK((a->config().lan.local == Ipv4Address{}) && a->config().lan.peer_count == 0 && a->config().nickname == "MHNet");
        struct stat st{}; CHECK(stat(mac_path.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
        if (round == 0) first = stored; else CHECK(stored == first);   // Persistent per installation.
        enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
        gcMatchingInfo info{}; [g getMatchPlayers:&info]; CHECK(info.count == 2);
        CHECK(mhnet_native_test_owner()->stats().local_auto_selected == 1);
        CHECK(mhnet_native_test_lobby().effective_mode == LobbyUdpMode::bidirectional);
        cancel_wrapper(g, false);
        CHECK(wait_for([&] { return mhnet_native_test_owner()->view().phase == OwnerPhase::idle; }));
    }
    // An existing but invalid MAC file is never replaced: the configuration is refused (pass-through).
    { const std::string bad = g_dir + "/auto-bad"; mkdir(bad.c_str(), 0700);
      FILE* f = std::fopen((bad + "/mhnet-mac").c_str(), "wb"); std::fputs("not-a-mac\n", f); std::fclose(f);
      FakePro pro; reset(pro, write_config("auto-bad/mhnet.json", minimal)); check_forwarding(g);
      CHECK(mhnet_native_test_adapter()->mode() == BackendMode::pass_through && mhnet_native_test_adapter()->config_status() == ConfigStatus::invalid_mac);
      CHECK(read_file(bad + "/mhnet-mac") == "not-a-mac\n"); }
    // Explicit MAC: used unchanged, no installation file is created.
    { const std::string ex = g_dir + "/explicit"; mkdir(ex.c_str(), 0700);
      FakePro pro; reset(pro, write_config("explicit/mhnet.json", kValidConfig)); [g authenticatePlayer];
      CHECK(mhnet_native_test_adapter()->mode() == BackendMode::mhnet && !mhnet_native_test_adapter()->config().mac_auto);
      CHECK((mhnet_native_test_adapter()->config().mac == MacAddress{2,0x4d,0x48,0,0,1}));
      struct stat st{}; CHECK(stat((ex + "/mhnet-mac").c_str(), &st) != 0); }
}

static void test_lobby_bidirectional(GameCenterSupport* g) {
    FakePro pro; pro.members={remote()}; FakeUdp udp;
    reset_lobby(pro,write_config("bidirectional.json",config_with("\"lobby_udp\": \"bidirectional\", \"questnet\": false").c_str()),
                {},nullptr,LobbyUdpMode::bidirectional,&udp);
    [g authenticatePlayer];
    auto view=mhnet_native_test_lobby(); CHECK(view.effective_mode==LobbyUdpMode::bidirectional && view.outbound && view.inbound);
    const auto packet=lobby_record(0x6003,2,broadcast_alias().c_str());
    CHECK([g sendUDPALL:envelope(packet)]==-1);
    enter(g); CHECK(poll_first(g,kFlagSuccess)==kFlagSuccess);
    auto* owner=mhnet_native_test_owner(); auto* adapter=mhnet_native_test_adapter();
    CHECK([g sendUDPALL:envelope(packet)]==1); // Matched, but native UDP is still closed.
    CHECK([g UdpOpen]==1);
    CHECK(wait_for([&] { ReceiveContext c; return adapter->receive_request(c) && adapter->receive_ready(c); }));
    CHECK([g sendUDPALL:envelope(packet)]==0);
    CHECK(wait_for([&] { std::lock_guard<std::mutex> lock(udp.m); return udp.sent.size()==1; }));
    { std::lock_guard<std::mutex> lock(udp.m); CHECK(udp.sent[0].size()==24 && std::equal(packet.begin(),packet.begin()+4,udp.sent[0].begin())); }
    CHECK([g sendUDP:envelope(packet) playerID:@"024d48000001"]==1);
    CHECK([g sendUDPALL:envelope(packet,0,20001)]==1);
    udp.inject(10000,remote().ipv4,10000,psp_lobby_record(0x6003));
    CHECK(wait_for([&] { return owner->stats().lobby_rx_enqueued==1; }));
    char data[64],sender[16]; unsigned short port{};
    CHECK([g receiveUDP:data maxLength:64 sender:sender recvPort:&port]==34 && port==10000);
    const auto departure=lobby_record(0x6205,2,broadcast_alias().c_str());
    CHECK([g sendUDPALL:envelope(departure)]==0);
    CHECK(wait_for([&] { return owner->stats().lobby_eligibility_suppressed==1; }));
    [g UdpClose:0]; CHECK([g sendUDPALL:envelope(packet)]==1);
    CHECK([g UdpOpen]==1);
    CHECK(wait_for([&] { ReceiveContext c; return adapter->receive_request(c) && adapter->receive_ready(c); }));
    CHECK([g sendUDPALL:envelope(packet)]==0);
    CHECK(wait_for([&] { return owner->view().receive_accounting.io.send_success==2; }));
    cancel_wrapper(g,false); CHECK(wait_for([&] { return adapter->outstanding()==0 && pro.live()==0; }));
    const auto account=owner->view().receive_accounting;
    CHECK(account.io.send_attempts==2 && account.bridge.native_destinations==2 && account.bridge.sends_completed==2);
    CHECK(account.bridge.pending==0 && account.io.live==0 && udp.socket_calls_off_worker==0);
    CHECK(calls_total()==0); mhnet_native_shutdown();
}

// Stage 4E.3 (section 36): through the real hooks, a pre-join 0x6005 leaves only as the reply to
// its addressee's 0x6004; after the local 0x6201 the game's announcements pass unchanged.
static void test_lobby_identify_gate(GameCenterSupport* g) {
    FakePro pro; pro.members={remote()}; FakeUdp udp;
    reset_lobby(pro,write_config("identify-gate.json",config_with("\"lobby_udp\": \"bidirectional\", \"questnet\": false").c_str()),
                {},nullptr,LobbyUdpMode::bidirectional,&udp);
    [g authenticatePlayer]; enter(g); CHECK(poll_first(g,kFlagSuccess)==kFlagSuccess);
    auto* owner=mhnet_native_test_owner(); auto* adapter=mhnet_native_test_adapter();
    CHECK([g UdpOpen]==1);
    CHECK(wait_for([&] { ReceiveContext c; return adapter->receive_request(c) && adapter->receive_ready(c); }));
    auto sent=[&] { std::lock_guard<std::mutex> lock(udp.m); return udp.sent.size(); };
    // Hall participant record (status 0, repeat 2): BE16(18) hunter-name descriptor + BE16(0xBA) zeroed minidata.
    auto participant=[](std::uint16_t key, const char* alias16) {
        auto d=lobby_record(key,2,alias16); d[9]=208; d[12]=d[13]=0; d[30]=2;
        std::vector<std::uint8_t> body(208,0); body[1]=18; body[2]='A'; body[21]=0xBA;
        d.insert(d.end(),body.begin(),body.end()); return d;
    };
    const auto identify=participant(0x6005,"024d48000002\0\0\0\0");
    CHECK([g sendUDPALL:envelope(identify)]==0);                       // Unsolicited announcement.
    CHECK(wait_for([&] { return owner->stats().lobby_identify_suppressed==1; }) && sent()==0);
    udp.inject(10000,remote().ipv4,10000,psp_lobby_record(0x6004));    // The peer asks.
    CHECK(wait_for([&] { return owner->stats().lobby_identify_requests==1; }));
    char data[64],sender[16]; unsigned short port{};
    CHECK([g receiveUDP:data maxLength:64 sender:sender recvPort:&port]==34);
    CHECK([g sendUDPALL:envelope(identify)]==0);                       // The reply leaves once.
    CHECK(wait_for([&] { return sent()==1; }) && owner->stats().lobby_identify_answered==1);
    CHECK([g sendUDPALL:envelope(identify)]==0);
    CHECK(wait_for([&] { return owner->stats().lobby_identify_suppressed==2; }) && sent()==1);
    CHECK([g sendUDPALL:envelope(participant(0x6201,broadcast_alias().c_str()))]==0);
    CHECK(wait_for([&] { return sent()==2; }));
    CHECK([g sendUDPALL:envelope(identify)]==0);                       // Joined: native behaviour.
    CHECK(wait_for([&] { return sent()==3; }) && owner->stats().lobby_identify_suppressed==2);
    // Stage 4E.4: all ten lobby.tx.policy fields reach the log (the probe used to keep eight).
    CHECK(wait_for([&] { (void)[g update]; mhnet_probe::flush();
        const auto log = read_file(mhnet_probe::log_path());
        return log.find("identify_answered=1 identify_suppressed=2") != std::string::npos; }));
    CHECK(mhnet_probe::stats().truncated_fields == 0 && mhnet_probe::stats().truncated_lines == 0);
    cancel_wrapper(g,false); CHECK(wait_for([&] { return adapter->outstanding()==0 && pro.live()==0; }));
    CHECK(calls_total()==0); mhnet_native_shutdown();
}

// Stage 4D.1: independent synthetic layouts exercise the installed hook/owner/permit path.
static std::vector<std::uint8_t> quest_test_wire(bool psp, unsigned key, unsigned kind,
        const MacAddress& destination, const std::vector<std::uint8_t>& body) {
    std::vector<std::uint8_t> packet{0x11,0x22,0x33,0x44,1,static_cast<std::uint8_t>(kind),
        static_cast<std::uint8_t>(key >> 8),static_cast<std::uint8_t>(key),
        static_cast<std::uint8_t>(body.size() >> 8),static_cast<std::uint8_t>(body.size()),0x12,0x34,0,0};
    if (psp) packet.insert(packet.end(), destination.begin(), destination.end());
    else {
        NativePeerAlias alias{};
        CHECK((destination == kBroadcastMac ? encode_broadcast(destination, alias) : encode_unicast(destination, alias)) == Status::ok);
        packet.insert(packet.end(), alias.begin(), alias.end());
    }
    const bool retry = key == 0x6603 || key == 0x6604 || key == 0x6605;
    packet.insert(packet.end(), {static_cast<std::uint8_t>(retry ? 5 : 0),0,255,255});
    packet.insert(packet.end(), body.begin(), body.end()); return packet;
}
static std::vector<std::uint8_t> quest_test_identity(bool psp, const MacAddress& mac) {
    std::vector<std::uint8_t> body{0,static_cast<std::uint8_t>(psp ? 8 : 16)};
    if (psp) { body.insert(body.end(),mac.begin(),mac.end()); body.insert(body.end(),{0,0}); }
    else { NativePeerAlias a{}; CHECK(encode_unicast(mac,a)==Status::ok); body.insert(body.end(),a.begin(),a.end()); }
    return body;
}
static std::vector<std::uint8_t> quest_test_ad(bool psp, const MacAddress& owner) {
    auto body=quest_test_identity(psp,owner); body.insert(body.end(),{0,66}); body.resize(body.size()+66,0);
    body.insert(body.end(),{0,0,0x27,0x11,0,1,4,0x12,0x34,1,2,3,4,5,6,7,8});
    return quest_test_wire(psp,0x6606,0x10,kBroadcastMac,body);
}
static std::vector<std::uint8_t> quest_test_participant(bool psp) {
    std::vector<std::uint8_t> body(20,0); body[1]=18; body[2]='A'; body[4]='B';
    const std::size_t n=psp?0xa0:0xba;
    body.push_back(0); body.push_back(static_cast<std::uint8_t>(n)); body.resize(body.size()+n,0);
    body[22+(psp?0x9f:0xb9)]=2; return body;
}
// Stage 4D.2C: QuestNet gameplay through the installed hooks, owner thread and scripted sockets.
class FakeTcp final : public PtpSocketSyscalls {
public:
    mutable std::mutex m;
    int next_fd{400}; std::map<int, TransportEndpoint> connected_to; std::map<int, std::vector<std::uint8_t>> sent;
    std::map<int, std::deque<std::vector<std::uint8_t>>> inbox; std::vector<int> closed; bool connect_done{}; std::map<int, int> fail_receive, fail_send;
    PtpSocketCall open() noexcept override { std::lock_guard<std::mutex> l(m); return {next_fd++, 0}; }
    PtpSocketCall configure(int) noexcept override { return {0, 0}; }
    PtpSocketCall bind(int, TransportEndpoint) noexcept override { return {0, 0}; }
    PtpSocketCall listen(int) noexcept override { return {0, 0}; }
    PtpSocketCall connect(int fd, TransportEndpoint e) noexcept override { std::lock_guard<std::mutex> l(m); connected_to[fd] = e; return {0, 0}; }
    PtpSocketCall connected(int) noexcept override { std::lock_guard<std::mutex> l(m); return {connect_done ? 1 : 0, 0}; }
    PtpSocketCall accept(int, TransportEndpoint&) noexcept override { return {-1, EAGAIN}; }
    PtpSocketCall send(int fd, const std::uint8_t* d, std::size_t n) noexcept override {
        std::lock_guard<std::mutex> l(m); if (fail_send.count(fd)) return {-1, fail_send[fd]};
        sent[fd].insert(sent[fd].end(), d, d + n); return {static_cast<std::int64_t>(n), 0};
    }
    PtpSocketCall receive(int fd, std::uint8_t* d, std::size_t cap) noexcept override {
        std::lock_guard<std::mutex> l(m); auto& q = inbox[fd];
        if (q.empty() && fail_receive.count(fd)) return {-1, fail_receive[fd]};   // Error after queued bytes.
        if (q.empty()) return {-1, EAGAIN};
        if (q.front().empty()) { q.pop_front(); return {0, 0}; }           // Empty entry = orderly EOF.
        const auto k = std::min(cap, q.front().size()); std::copy_n(q.front().begin(), k, d);
        q.front().erase(q.front().begin(), q.front().begin() + static_cast<std::ptrdiff_t>(k)); if (q.front().empty()) q.pop_front();
        return {static_cast<std::int64_t>(k), 0};
    }
    PtpSocketCall close(int fd) noexcept override { std::lock_guard<std::mutex> l(m); closed.push_back(fd); return {0, 0}; }
};
static std::vector<std::uint8_t> qn_record(unsigned family, unsigned subtype, std::size_t payload) {
    std::vector<std::uint8_t> r(4 + payload); r[0] = static_cast<std::uint8_t>(4 + payload); r[2] = static_cast<std::uint8_t>(subtype); r[3] = static_cast<std::uint8_t>(family);
    for (std::size_t i = 4; i < r.size(); ++i) r[i] = static_cast<std::uint8_t>(0x20 + i); return r;
}
static std::vector<std::uint8_t> qn_movement(bool psp) {
    auto r = qn_record(2, 10, psp ? 0x18 : 0x14); r[1] = 1;
    if (psp) { r[0x12] = r[0x13] = 0; r[0x18] = 0x5A; r[0x19] = 0xA5; r[0x1A] = r[0x1B] = 0; } else { r[0x12] = 0x5A; r[0x13] = 0xA5; }
    return r;
}
static std::vector<std::uint8_t> qn_frame(unsigned category, std::initializer_list<std::vector<std::uint8_t>> records) {
    std::vector<std::uint8_t> f{0, static_cast<std::uint8_t>(category), 1, 2, 0, 7};   // Sender: game index 1.
    for (const auto& r : records) f.insert(f.end(), r.begin(), r.end());
    f[0] = static_cast<std::uint8_t>(f.size()); return f;
}
static void test_questnet_transport(GameCenterSupport* g) {
    FakePro pro; pro.members={remote()}; FakeUdp udp; FakeTcp tcp;
    MHNetNativeTestEnvironment e;
    e.config_path = write_config("questnet.json", config_with("\"lobby_udp\": \"bidirectional\", \"questnet\": true").c_str());
    e.calls = &pro; e.interfaces = &g_ifs; e.thread.busy_interval_ms = 1; e.thread.idle_interval_ms = 5;
    e.lobby_mode = LobbyUdpMode::bidirectional; e.udp_calls = &udp; e.questnet = true; e.tcp_calls = &tcp;
    CHECK(mhnet_native_test_reset_runtime(e)); clear_calls();
    [g authenticatePlayer];
    NativePeerAlias alias{}; CHECK(encode_unicast(remote().mac, alias) == Status::ok);
    CHECK([g TcpConnect:0] == -1);                                      // No slot yet.
    enter(g); CHECK(poll_first(g,kFlagSuccess)==kFlagSuccess);
    auto* owner=mhnet_native_test_owner(); auto* adapter=mhnet_native_test_adapter();
    CHECK([g UdpOpen]==1);
    CHECK(wait_for([&] { ReceiveContext c; return adapter->receive_request(c) && adapter->receive_ready(c); }));
    // PDP 20001 native -> PSP: subtype-10 movement translated, monster record removed.
    const auto native_dgram = qn_frame(3, {qn_movement(false), qn_record(8, 1, 6)});
    CHECK([g sendUDPALL:envelope(native_dgram,0,20001)]==0);
    CHECK(wait_for([&] { std::lock_guard<std::mutex> lock(udp.m); return udp.sent.size()==1; }));
    { std::lock_guard<std::mutex> lock(udp.m); CHECK(udp.sent[0] == qn_frame(3, {qn_movement(true)})); }
    // PSP -> native on 20001.
    udp.inject(20001, remote().ipv4, 20001, qn_frame(3, {qn_movement(true), qn_record(7, 1, 2)}));
    CHECK(wait_for([&] { return owner->stats().gameplay_rx_enqueued==1; }));
    std::uint8_t data[256]; char sender[16]; unsigned short port{};
    const auto expected = qn_frame(3, {qn_movement(false)});
    CHECK([g receiveUDP:data maxLength:256 sender:sender recvPort:&port]==static_cast<int>(expected.size()) && port==20001);
    CHECK(std::equal(expected.begin(), expected.end(), data) && std::memcmp(sender, alias.data(), 16) == 0);
    {   // Stage 4D.3A supply box: family 7 subtype 2 (host reply + mask) PSP -> native unchanged,
        // subtype 1 (take request) native -> PSP unchanged; other family-7 subtypes removed.
        std::vector<std::uint8_t> reply{16, 0, 2, 7, 1, 17, 0, 0, 0x01, 0x00, 0x02, 0x80, 0x03, 0x00, 0x00, 0x40};
        std::vector<std::uint8_t> request{16, 0, 1, 7, 0, 17, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        const auto from_psp = qn_frame(3, {reply, qn_record(7, 3, 8)}), to_native = qn_frame(3, {reply});
        udp.inject(20001, remote().ipv4, 20001, from_psp);
        CHECK(wait_for([&] { return owner->stats().gameplay_rx_enqueued==2; }));
        CHECK([g receiveUDP:data maxLength:256 sender:sender recvPort:&port]==static_cast<int>(to_native.size()) && port==20001);
        CHECK(std::equal(to_native.begin(), to_native.end(), data));
        const auto from_native = qn_frame(3, {request});
        CHECK([g sendUDPALL:envelope(from_native,0,20001)]==0);
        CHECK(wait_for([&] { std::lock_guard<std::mutex> lock(udp.m); return udp.sent.size()==2; }));
        { std::lock_guard<std::mutex> lock(udp.m); CHECK(udp.sent[1] == from_native); }
    }
    {   // Stage 4D.3B monster sync: family 8 subtypes 1-5 unchanged both ways at exact sizes;
        // slot >= 20 and handover index >= participants removed.
        auto enemy = [](std::uint8_t sub, std::size_t payload, std::uint8_t slot) {
            std::vector<std::uint8_t> r(4 + payload);
            r[0] = static_cast<std::uint8_t>(4 + payload); r[2] = sub; r[3] = 8; r[4] = slot;
            for (std::size_t i = 5; i < r.size(); ++i) r[i] = static_cast<std::uint8_t>(0x30 + i);
            return r;
        };
        const auto state = enemy(1, 0x3C, 3), snap = enemy(5, 0x14, 3), bad_slot = enemy(5, 0x14, 20);
        auto handover = enemy(4, 0x3C, 3); handover[0x3B] = 1;
        auto bad_handover = enemy(4, 0x3C, 3); bad_handover[0x3B] = 2;
        const auto from_psp = qn_frame(3, {state, bad_slot, snap}), to_native = qn_frame(3, {state, snap});
        udp.inject(20001, remote().ipv4, 20001, from_psp);
        CHECK(wait_for([&] { return owner->stats().gameplay_rx_enqueued==3; }));
        CHECK([g receiveUDP:data maxLength:256 sender:sender recvPort:&port]==static_cast<int>(to_native.size()) && port==20001);
        CHECK(std::equal(to_native.begin(), to_native.end(), data));
        const auto from_native = qn_frame(3, {handover, bad_handover}), to_psp = qn_frame(3, {handover});
        CHECK([g sendUDPALL:envelope(from_native,0,20001)]==0);
        CHECK(wait_for([&] { std::lock_guard<std::mutex> lock(udp.m); return udp.sent.size()==3; }));
        { std::lock_guard<std::mutex> lock(udp.m); CHECK(udp.sent[2] == to_psp); }
    }
    // Native TcpOpen/Connect -> real TCP connect to the peer at 20000 + index; original return values.
    const int slot = [g TcpOpen:reinterpret_cast<const char*>(alias.data()) port:20001];
    CHECK(slot == 0 && [g TcpConnect:slot] == 0);
    CHECK(wait_for([&] { std::lock_guard<std::mutex> l(tcp.m); return tcp.connected_to.count(400) == 1; }));
    { std::lock_guard<std::mutex> l(tcp.m); CHECK(tcp.connected_to[400].port == 20001 && tcp.connected_to[400].ipv4 == remote().ipv4); tcp.connect_done = true; }
    CHECK(wait_for([&] { return [g TcpConnect:slot] == 1; }));
    const auto stream_native = qn_frame(2, {qn_record(2, 1, 0x2C), qn_movement(false)});
    CHECK([g TcpSend:slot senddata:stream_native.data() sendlen:static_cast<int>(stream_native.size())] == 0);
    const auto stream_wire = qn_frame(2, {qn_record(2, 1, 0x2C), qn_movement(true)});
    CHECK(wait_for([&] { std::lock_guard<std::mutex> l(tcp.m); return tcp.sent[400] == stream_wire; }));
    { std::lock_guard<std::mutex> l(tcp.m); tcp.inbox[400].push_back(std::vector<std::uint8_t>(stream_wire.begin(), stream_wire.begin() + 9));
      tcp.inbox[400].push_back(std::vector<std::uint8_t>(stream_wire.begin() + 9, stream_wire.end())); }
    std::vector<std::uint8_t> got;
    CHECK(wait_for([&] { int n = [g TcpRecv:slot recvdata:data recvlen:256]; if (n > 0) got.insert(got.end(), data, data + n); return got.size() >= stream_native.size(); }));
    CHECK(got == stream_native);
    // Session end retires the slots and closes the TCP descriptor.
    cancel_wrapper(g,false); CHECK(wait_for([&] { return adapter->outstanding()==0 && pro.live()==0; }));
    CHECK(wait_for([&] { std::lock_guard<std::mutex> l(tcp.m); return std::find(tcp.closed.begin(), tcp.closed.end(), 400) != tcp.closed.end(); }));
    CHECK([g TcpConnect:slot] == -1 && [g TcpRecv:slot recvdata:data recvlen:8] == -1);
    CHECK(owner->stats().stream_connected == 1 && owner->stats().gameplay_tx_sent == 3);   // Movement, supply request, monster handover.
    CHECK(calls_total()==0); mhnet_native_shutdown();
}
// Stage 4D.2F / 4E.4: bytes received before the peer ends the stream reach the native receive path
// exactly once, before the slot breaks; the native's later TcpRecv still drains them; then cleanup.
// Peer-side ends while the peer is a PRO member follow the original remote-close semantics: later
// TcpSend returns 0 and writes nothing; failure (1) returns once PRO removes the peer. Path and
// local failures stay failures (1) immediately.
//   0: frame + EOF in one read burst (PSP orderly close), then PRO removes the peer.
//   1: frame split over reads, then EOF; the next quest reuses the slot; a later path error is 1.
//   2: EOF with no data.  3: two frames, the second split, EOF queued behind it.
//   4: frame, then the peer's reset on receive (ECONNRESET; native-to-native quest departure, 4E.4).
//   5: frame already received, then the peer's reset seen by a send (EPIPE).
//   6: path failure on receive (ETIMEDOUT).  7: path failure on send (EHOSTUNREACH).
//   8: PRO removes the peer first, then its reset arrives: genuine departure, failure.
//   9: the local native closes first (leaves the quest before the peer): plain local close.
static void test_questnet_eof_drain(GameCenterSupport* g) {
    for (int scenario = 0; scenario < 10; ++scenario) {
        FakePro pro; pro.members={remote()}; FakeUdp udp; FakeTcp tcp;
        MHNetNativeTestEnvironment e;
        e.config_path = write_config("questnet-eof.json", config_with("\"lobby_udp\": \"bidirectional\", \"questnet\": true").c_str());
        e.calls = &pro; e.interfaces = &g_ifs; e.thread.busy_interval_ms = 1; e.thread.idle_interval_ms = 5;
        e.lobby_mode = LobbyUdpMode::bidirectional; e.udp_calls = &udp; e.questnet = true; e.tcp_calls = &tcp;
        CHECK(mhnet_native_test_reset_runtime(e)); clear_calls();
        [g authenticatePlayer];
        NativePeerAlias alias{}; CHECK(encode_unicast(remote().mac, alias) == Status::ok);
        enter(g); CHECK(poll_first(g,kFlagSuccess)==kFlagSuccess);
        auto* owner=mhnet_native_test_owner(); auto* adapter=mhnet_native_test_adapter();
        auto roster = [&] { gcMatchingInfo info{}; [g getMatchPlayers:&info]; return info.count; };
        CHECK([g UdpOpen]==1);
        CHECK(wait_for([&] { ReceiveContext c; return adapter->receive_request(c) && adapter->receive_ready(c); }));
        const int slot = [g TcpOpen:reinterpret_cast<const char*>(alias.data()) port:20001];
        CHECK(slot == 0 && [g TcpConnect:slot] == 0);
        CHECK(wait_for([&] { std::lock_guard<std::mutex> l(tcp.m); return tcp.connected_to.count(400) == 1; }));
        { std::lock_guard<std::mutex> l(tcp.m); tcp.connect_done = true; }
        CHECK(wait_for([&] { return [g TcpConnect:slot] == 1; }));
        CHECK(roster() == 2);
        const auto keep = qn_frame(1, {std::vector<std::uint8_t>{4, 0, 1, 0xFF}});              // Keepalive control.
        const auto last = qn_frame(1, {std::vector<std::uint8_t>{4, 0, 4, 0xFF}, std::vector<std::uint8_t>{4, 0, 1, 0xFF}});
        std::uint8_t data[256];
        if (scenario == 9) {   // Local close first: one socket close, no break, no termination recorded.
            [g TcpClose:slot];
            CHECK(wait_for([&] { return owner->stats().stream_closed == 1; }));
            { std::lock_guard<std::mutex> l(tcp.m); CHECK(std::count(tcp.closed.begin(), tcp.closed.end(), 400) == 1); }
            CHECK(owner->stats().stream_broken == 0 && owner->stats().stream_remote_closed == 0 && roster() == 2);
            CHECK([g TcpRecv:slot recvdata:data recvlen:8] == -1);
            cancel_wrapper(g,false); CHECK(wait_for([&] { return adapter->outstanding()==0 && pro.live()==0; }));
            { std::lock_guard<std::mutex> l(tcp.m); CHECK(std::count(tcp.closed.begin(), tcp.closed.end(), 400) == 1); }
            CHECK(calls_total()==0); mhnet_native_shutdown(); continue;
        }
        auto pro_leave = [&] {
            std::lock_guard<std::mutex> l(pro.m); for (auto& c : pro.conns) if (c.open && c.joined) {
                const std::uint8_t leave[] = {3, remote().ipv4[0], remote().ipv4[1], remote().ipv4[2], remote().ipv4[3]};
                c.inbound.insert(c.inbound.end(), leave, leave + 5); }
        };
        std::vector<std::uint8_t> expected;
        if (scenario == 5) {   // The frame is received first; then the peer's reset surfaces on a send.
            { std::lock_guard<std::mutex> l(tcp.m); tcp.inbox[400].push_back(last); } expected = last;
            CHECK(wait_for([&] { return owner->stats().stream_in_bytes == last.size(); }));
        }
        if (scenario == 8) { pro_leave(); CHECK(wait_for([&] { return roster() == 1; })); }
        {
            std::lock_guard<std::mutex> l(tcp.m); auto& q = tcp.inbox[400];
            if (scenario == 0 || scenario == 4) { q.push_back(last); expected = last; }
            if (scenario == 1) { q.push_back({last.begin(), last.begin() + 3}); q.push_back({last.begin() + 3, last.begin() + 8});
                                 q.push_back({last.begin() + 8, last.end()}); expected = last; }
            if (scenario == 3) { auto both = keep; both.insert(both.end(), last.begin(), last.begin() + 5);
                                 q.push_back(both); q.push_back({last.begin() + 5, last.end()});
                                 expected = keep; expected.insert(expected.end(), last.begin(), last.end()); }
            if (scenario <= 3) q.push_back({});                                                  // Orderly EOF.
            if (scenario == 4 || scenario == 8) tcp.fail_receive[400] = ECONNRESET;
            if (scenario == 6) tcp.fail_receive[400] = ETIMEDOUT;
            if (scenario == 5) tcp.fail_send[400] = EPIPE;
            if (scenario == 7) tcp.fail_send[400] = EHOSTUNREACH;
        }
        if (scenario == 5 || scenario == 7) CHECK([g TcpSend:slot senddata:keep.data() sendlen:static_cast<int>(keep.size())] == 0);   // Queued.
        // The slot breaks only after the drain; the native has not read yet, so its data must survive.
        CHECK(wait_for([&] { return owner->stats().stream_broken == 1; }));
        CHECK(owner->stats().stream_in_bytes == expected.size());
        std::vector<std::uint8_t> got;
        for (int i = 0; i < 8; ++i) { const int n = [g TcpRecv:slot recvdata:data recvlen:256]; CHECK(n >= 0); if (n > 0) got.insert(got.end(), data, data + n); }
        CHECK(got == expected);                                                                  // Exactly once, in order.
        CHECK([g TcpRecv:slot recvdata:data recvlen:256] == 0);                                  // Drained: would block.
        // Phase 2 liveness contract (documented change from 4E.4): any end while the peer is still a PRO
        // member is a remote close, including the path failures of scenarios 6 and 7; only PRO loss (8)
        // reports failure. The termination class stays a diagnostic.
        const bool remote_close = scenario <= 7;
        const auto before = [&] { std::lock_guard<std::mutex> l(tcp.m); return tcp.sent[400].size(); }();
        for (int i = 0; i < 3; ++i) CHECK([g TcpSend:slot senddata:keep.data() sendlen:static_cast<int>(keep.size())] == (remote_close ? 0 : 1));
        CHECK(wait_for([&] { return owner->stats().stream_remote_closed == (remote_close ? 1u : 0u); }));
        for (int i = 0; i < 3; ++i) { (void)[g update]; }
        { std::lock_guard<std::mutex> l(tcp.m); CHECK(tcp.sent[400].size() == before); }         // Discarded, never written.
        // Termination reason recorded once (PtpTermination order); removal by PRO is counted apart.
        const auto& t = owner->stats().stream_terminations;
        const std::size_t reason = scenario <= 3 ? 1 : scenario == 4 ? 2 : scenario == 5 ? 3 : scenario == 6 ? 4 : 5;
        if (scenario == 8) CHECK(owner->stats().stream_end_removed == 1 && std::accumulate(t.begin(), t.end(), std::uint64_t{}) == 0);
        else CHECK(t[reason] == 1 && std::accumulate(t.begin(), t.end(), std::uint64_t{}) == 1 && owner->stats().stream_last_termination == reason);
        CHECK(owner->stats().stream_peer_reset_closed == (scenario == 4 || scenario == 5 ? 1u : 0u));
        CHECK(owner->stats().stream_member_closed == (scenario == 6 || scenario == 7 ? 1u : 0u));
        CHECK(roster() == (scenario == 8 ? 1u : 2u));                                            // Membership kept unless PRO left.
        if (scenario == 4) CHECK(wait_for([&] { (void)[g update]; mhnet_probe::flush();       // Reason is in the log.
            const auto log = read_file(mhnet_probe::log_path());
            return log.find("peer_reset_closed=1") != std::string::npos && log.find("\"peer_reset_receive\"") != std::string::npos &&
                   log.find("quest.stream.end none=0 orderly_eof=0 reset_rx=1") != std::string::npos; }));
        if (scenario == 0 || scenario == 4) {   // PRO removes the peer: the tolerance ends, sends fail as for a lost peer.
            pro_leave();
            CHECK(wait_for([&] { return [g TcpSend:slot senddata:keep.data() sendlen:static_cast<int>(keep.size())] == 1; }));
            CHECK(wait_for([&] { return roster() == 1; }));
        }
        { std::lock_guard<std::mutex> l(tcp.m); CHECK(std::count(tcp.closed.begin(), tcp.closed.end(), 400) == 1); }
        [g TcpClose:slot];
        CHECK(wait_for([&] { return owner->stats().stream_closed == 1; }));
        CHECK([g TcpRecv:slot recvdata:data recvlen:8] == -1);
        if (scenario == 1 || scenario == 5) {   // Next quest reuses the slot: no remote-close state survives.
            const int next = [g TcpOpen:reinterpret_cast<const char*>(alias.data()) port:20001];
            CHECK(next == slot && [g TcpConnect:next] == 0);
            CHECK(wait_for([&] { return [g TcpConnect:next] == 1; }));
            { std::lock_guard<std::mutex> l(tcp.m); tcp.fail_send.erase(400); }
            CHECK([g TcpSend:next senddata:keep.data() sendlen:static_cast<int>(keep.size())] == 0);
            CHECK(wait_for([&] { std::lock_guard<std::mutex> l(tcp.m); return tcp.sent[401] == keep; }));
            { std::lock_guard<std::mutex> l(tcp.m); tcp.fail_receive[401] = ETIMEDOUT; }        // A path failure on a member: still 0.
            CHECK(wait_for([&] { return owner->stats().stream_remote_closed == 2 && owner->stats().stream_member_closed == 1; }));
            CHECK([g TcpSend:next senddata:keep.data() sendlen:static_cast<int>(keep.size())] == 0);
            pro_leave();                                                                         // PRO loss ends the tolerance.
            CHECK(wait_for([&] { return [g TcpSend:next senddata:keep.data() sendlen:static_cast<int>(keep.size())] == 1; }));
            CHECK(wait_for([&] { return roster() == 1; }));
            [g TcpClose:next];
        }
        cancel_wrapper(g,false); CHECK(wait_for([&] { return adapter->outstanding()==0 && pro.live()==0; }));
        { std::lock_guard<std::mutex> l(tcp.m); CHECK(std::count(tcp.closed.begin(), tcp.closed.end(), 400) == 1); }   // Exactly-once close.
        CHECK(calls_total()==0); mhnet_native_shutdown();
    }
}
static void test_quest_workflow(GameCenterSupport* g) {
    const MacAddress local{2,0x4d,0x48,0,0,1};
    for (bool writer_failure : {false,true}) {
        FakePro pro; pro.members={remote()}; FakeUdp udp;
        reset_lobby(pro,write_config("quest.json",config_with("\"lobby_udp\": \"bidirectional\", \"questnet\": false").c_str()),
                    {},nullptr,LobbyUdpMode::bidirectional,&udp);
        [g authenticatePlayer]; enter(g); CHECK(poll_first(g,kFlagSuccess)==kFlagSuccess); CHECK([g UdpOpen]==1);
        auto* adapter=mhnet_native_test_adapter(); auto* owner=mhnet_native_test_owner();
        CHECK(wait_for([&] { ReceiveContext c; return adapter->receive_request(c)&&adapter->receive_ready(c); }));
        mhnet_probe::test_inject_write_failure(writer_failure);
        const auto advertisement=quest_test_ad(false,local), expected=quest_test_ad(true,local);
        CHECK([g sendUDPALL:envelope(advertisement)]==0);
        CHECK(wait_for([&] { std::lock_guard<std::mutex> lock(udp.m); return udp.sent.size()==1; }));
        { std::lock_guard<std::mutex> lock(udp.m); CHECK(udp.sent[0]==expected); }
        // PSP join reaches native intact after structural conversion.
        std::vector<std::uint8_t> pbody{0x12,0x34,0,0}, nbody=pbody;
        auto pp=quest_test_participant(true), np=quest_test_participant(false);
        pbody.insert(pbody.end(),pp.begin(),pp.end()); nbody.insert(nbody.end(),np.begin(),np.end());
        udp.inject(10000,remote().ipv4,10000,quest_test_wire(true,0x6603,1,local,pbody));
        CHECK(wait_for([&] { return owner->stats().lobby_rx_enqueued==1; }));
        std::vector<char> buffer(1024); char sender[16]{}; unsigned short port{};
        const auto joined=quest_test_wire(false,0x6603,1,local,nbody);
        CHECK([g receiveUDP:buffer.data() maxLength:1024 sender:sender recvPort:&port]==static_cast<int>(joined.size()));
        CHECK(port==10000 && std::memcmp(buffer.data(),joined.data(),joined.size())==0);
        // The accepted room roster carries status-3 participants and a nested owner.
        pp[22+0x9f]=np[22+0xb9]=3;
        pp[22+0x93]=np[22+0xa3]=4;
        std::copy(local.begin(),local.end(),pp.begin()+22+0x98);
        NativePeerAlias room_owner{}; CHECK(encode_unicast(local,room_owner)==Status::ok);
        std::copy(room_owner.begin(),room_owner.end(),np.begin()+22+0xa8);
        // Native acknowledges, supplies the game-owned member order, then cancels posting.
        const auto result=quest_test_wire(false,0x6603,2,remote().mac,{});
        CHECK([g sendUDP:envelope(result) playerID:@"024d48000002"]==0);
        std::vector<std::uint8_t> nb{2},pb{2};
        for(const auto& mac:{local,remote().mac}) {
            const auto ni=quest_test_identity(false,mac), pi=quest_test_identity(true,mac);
            nb.insert(nb.end(),ni.begin(),ni.end()); nb.insert(nb.end(),np.begin(),np.end()); nb.push_back(0);
            pb.insert(pb.end(),pi.begin(),pi.end()); pb.insert(pb.end(),pp.begin(),pp.end()); pb.push_back(0);
        }
        const auto roster=quest_test_wire(false,0x6605,2,remote().mac,nb);
        CHECK([g sendUDPALL:envelope(roster)]==0); // Broadcast API, explicit inner recipient.
        auto one_native=quest_test_identity(false,local), one_psp=quest_test_identity(true,local);
        one_native.insert(one_native.end(),np.begin(),np.end()); one_native.push_back(0);
        one_psp.insert(one_psp.end(),pp.begin(),pp.end()); one_psp.push_back(0);
        one_native.insert(one_native.begin(),1); one_psp.insert(one_psp.begin(),1);
        const auto details=quest_test_wire(false,0x6605,2,remote().mac,one_native);
        CHECK(details.size()==262 && details[30]==5);
        CHECK([g sendUDPALL:envelope(details)]==0);
        const auto cancel=quest_test_wire(false,0x6507,0x10,kBroadcastMac,quest_test_identity(false,local));
        CHECK([g sendUDPALL:envelope(cancel)]==0);
        CHECK(wait_for([&] { std::lock_guard<std::mutex> lock(udp.m); return udp.sent.size()==5; }));
        { std::lock_guard<std::mutex> lock(udp.m);
          CHECK(udp.sent[1]==quest_test_wire(true,0x6603,2,remote().mac,{}));
          CHECK(udp.sent[2]==quest_test_wire(true,0x6605,2,remote().mac,pb));
          CHECK(udp.sent[3]==quest_test_wire(true,0x6605,2,remote().mac,one_psp));
          CHECK(udp.sent[4]==quest_test_wire(true,0x6507,0x10,kBroadcastMac,quest_test_identity(true,local))); }
        const auto quest_refreshes=adapter->stats().presence_refreshes;
        for(unsigned phase=0;phase<3;++phase) {
            const auto announcement=[&](bool psp) {
                const auto& participant=psp?pp:np;
                std::vector<std::uint8_t> body(participant.begin()+20,participant.end());
                body[2+(psp?0x9f:0xb9)]=phase==2?2:3;
                body[2+(psp?0x9e:0xb8)]=phase==0?1:0;
                auto p=quest_test_wire(psp,0x6101,0x10,kBroadcastMac,body);
                p[4]=2;p[psp?20:30]=5;p[3]=static_cast<std::uint8_t>(0x45+phase);p[11]=static_cast<std::uint8_t>(0x35+phase);
                return p;
            };
            const auto native=announcement(false), psp=announcement(true);
            CHECK([g sendUDPALL:envelope(native)]==0);
            CHECK(wait_for([&] { std::lock_guard<std::mutex> lock(udp.m); return udp.sent.size()==6+phase; }));
            {std::lock_guard<std::mutex> lock(udp.m);CHECK(udp.sent[5+phase]==psp);}
            udp.inject(10000,remote().ipv4,10000,psp);
            CHECK(wait_for([&] {return owner->stats().lobby_rx_enqueued==2+phase;}));
            CHECK([g receiveUDP:buffer.data() maxLength:1024 sender:sender recvPort:&port]==static_cast<int>(native.size()));
            CHECK(std::memcmp(buffer.data(),native.data(),native.size())==0);
            PresenceTick game;game.valid=true;game.count=1;CHECK(encode_unicast(remote().mac,game.peers[0])==Status::ok);
            adapter->presence_tick(game);CHECK(adapter->stats().presence_refreshes==quest_refreshes+phase+1);
        }
        CHECK([g sendUDPALL:envelope(advertisement,0,20001)]==1);
        [g UdpClose:0]; CHECK([g sendUDPALL:envelope(advertisement)]==1);
        cancel_wrapper(g,false); CHECK(wait_for([&] { return adapter->outstanding()==0&&pro.live()==0; }));
        mhnet_probe::flush(); mhnet_probe::test_inject_write_failure(false); mhnet_native_shutdown();
    }
}

static void test_lobby_modes(GameCenterSupport* g) {
    const auto rec = lobby_record(0x6003, 2, "024d48000002\0\0\0\0");
    // Explicitly disabled (4C.2 behaviour):
    // effective disabled, no queue, 4C.2 send/receive results. Receive-only is exercised by
    // the dedicated test_lobby_receive suite below.
    for (const std::string& cfg : {std::string(kValidConfig), config_with("\"lobby_udp\": \"disabled\""),
                                   config_with("\"lobby_udp\": \"disabled\", \"lobby_capture\": true")}) {
        FakePro pro; pro.members = {remote()};
        const std::string cap = g_dir + "/cap-off"; mkdir(cap.c_str(), 0700);
        reset_lobby(pro, write_config("lobby-mode.json", cfg.c_str()), cap);
        g_return_int = 99;
        [g authenticatePlayer];
        CHECK(mhnet_native_test_adapter()->mode() == BackendMode::mhnet);
        const auto v = mhnet_native_test_lobby();
        CHECK(v.effective_mode == LobbyUdpMode::disabled && v.outbound == nullptr && v.inbound == nullptr);
        CHECK([g sendUDP:envelope(rec) playerID:@"024d48000002"] == 0 && [g sendUDPALL:envelope(rec)] == 0);   // Before matching: 4C.2.
        enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
        CHECK([g sendUDP:envelope(rec) playerID:@"024d48000002"] == 0 && [g sendUDPALL:envelope(rec)] == 0);
        char buf[8]; std::memset(buf, 0x5A, 8); char sender[16]; std::memset(sender, 0x5A, 16); unsigned short port = 0x5A5A;
        CHECK([g receiveUDP:buf maxLength:8 sender:sender recvPort:&port] == 0 && buf[0] == 0x5A && sender[0] == 0x5A && port == 0x5A5A);
        OwnerThread* o = mhnet_native_test_owner();
        CHECK(!o->view().lobby_dry_run && !o->view().udp_data_plane && o->stats().lobby_dequeued == 0);
        CHECK(calls_total() == 0 && pro.opened() == 1 && files_in(cap) == 0);
        cancel_wrapper(g, false);
        CHECK(wait_for([&] { return pro.live() == 0 && mhnet_native_test_adapter()->outstanding() == 0; }));
        [g matchEnd];
        mhnet_native_shutdown();
    }
    // An invalid mode refuses the whole configuration: pass-through, original GameKit behaviour.
    for (const char* bad : {"\"lobby_udp\": \"send\"", "\"lobby_udp\": 1", "\"lobby_capture\": \"yes\""}) {
        FakePro pro;
        reset_lobby(pro, write_config("lobby-bad.json", config_with(bad).c_str()));
        g_return_int = -7;
        [g authenticatePlayer];
        CHECK(mhnet_native_test_adapter()->mode() == BackendMode::pass_through && mhnet_native_test_owner() == nullptr);
        CHECK([g sendUDPALL:envelope(rec)] == -7 && calls_of("sendUDPALL:") == 1);
        CHECK(mhnet_native_test_lobby().outbound == nullptr && pro.opened() == 0);
        mhnet_native_shutdown();
    }
}

static void test_lobby_dry_run(GameCenterSupport* g, const std::string& log_path) {
    FakePro pro; pro.members = {remote()};
    const std::string cap = g_dir + "/cap-default"; mkdir(cap.c_str(), 0700);
    std::mutex gate_m; std::condition_variable gate_cv; bool gate_closed = false; std::atomic<int> tapped{0};
    reset_lobby(pro, write_config("lobby-dry.json", config_with("\"lobby_udp\": \"dry_run\"").c_str()), cap, [&] {
        ++tapped;
        std::unique_lock<std::mutex> l(gate_m); gate_cv.wait(l, [&] { return !gate_closed; });
    });
    const std::string ball = broadcast_alias();
    const auto uni = lobby_record(0x6003, 2, "024d48000002\0\0\0\0");
    const auto all = lobby_record(0x6003, 2, ball.c_str());
    g_return_int = 99;
    [g authenticatePlayer];
    auto v = mhnet_native_test_lobby();
    CHECK(v.effective_mode == LobbyUdpMode::dry_run && v.outbound && v.inbound && v.outbound->capacity() == 32);
    // Not matched: -1 (original "not matching"), nothing queued.
    CHECK([g sendUDP:envelope(uni) playerID:@"024d48000002"] == -1 && [g sendUDPALL:envelope(all)] == -1);
    enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
    OwnerThread* o = mhnet_native_test_owner();
    CHECK(wait_for([&] { return o->view().lobby_dry_run; }) && !o->view().udp_data_plane);
    const auto opened = pro.opened();
    // Accepted: 0 (copied into the queue).
    CHECK([g sendUDP:envelope(uni) playerID:@"024d48000002"] == 0);
    CHECK([g sendUDPALL:envelope(all)] == 0);
    // Rejected with 1: envelope, port, size.
    CHECK([g sendUDPALL:envelope(all, 1)] == 1);                                  // Non-zero type.
    CHECK([g sendUDPALL:envelope(all, 0, 20001)] == 1);                           // Gameplay port.
    CHECK([g sendUDPALL:envelope(all, 0, 0)] == 1);
    CHECK([g sendUDPALL:[NSData dataWithBytes:"\0\0\x10" length:3]] == 1);       // Shorter than the envelope.
    CHECK([g sendUDPALL:envelope({})] == 1);                                       // Envelope only.
    CHECK([g sendUDPALL:envelope(std::vector<std::uint8_t>(8193, 1))] == 1);      // Oversized.
    CHECK([g sendUDPALL:envelope(std::vector<std::uint8_t>(8192, 1))] == 0);      // Exactly the limit.
    CHECK([g sendUDPALL:nil] == 1);
    CHECK([g sendUDPALL:(NSData*)@"not data"] == 1);
    // Rejected with 1: destinations.
    CHECK([g sendUDP:envelope(uni) playerID:nil] == 1);
    CHECK([g sendUDP:envelope(uni) playerID:@"024d48000001"] == 1);              // Self.
    CHECK([g sendUDP:envelope(uni) playerID:@"024d48000009"] == 1);              // Not admitted.
    CHECK([g sendUDP:envelope(uni) playerID:@"024d4800000"] == 1);               // 11 characters.
    CHECK([g sendUDP:envelope(uni) playerID:@"024d480000022"] == 1);             // 13 characters.
    CHECK([g sendUDP:envelope(uni) playerID:@"XXXXXXXXXXXX"] == 1);              // Broadcast sentinel is ALL only.
    CHECK([g sendUDP:envelope(uni) playerID:(NSString*)@12] == 1);
    CHECK(calls_total() == 0);                                                     // GameKit never called.
    CHECK(wait_for([&] { return o->stats().lobby_dequeued == 3; }));
    auto s = o->stats();
    CHECK(s.lobby_translated == 2 && s.lobby_rejected == 1);                      // Oversize-limit datagram: codec rejects.
    v = mhnet_native_test_lobby();
    CHECK(v.accepted == 3 && v.unmatched == 2 && v.unsupported_type == 1 && v.unsupported_port == 2);
    CHECK(v.malformed == 4 && v.too_large == 1 && v.bad_destination == 7 && v.full == 0);
    // Receive stays 0 in dry run: nothing fabricated, nothing written.
    char buf[8]; std::memset(buf, 0x5A, 8); char sender[16]; std::memset(sender, 0x5A, 16); unsigned short port = 0x5A5A;
    CHECK([g receiveUDP:buf maxLength:8 sender:sender recvPort:&port] == 0 && buf[0] == 0x5A && sender[0] == 0x5A && port == 0x5A5A);
    // Overflow and ownership: the owner is held inside the tap; the queue fills to 32 and the
    // next datagram gets 1. The caller's buffer is changed and released right after each send.
    { std::lock_guard<std::mutex> l(gate_m); gate_closed = true; }
    const int before = tapped.load();
    CHECK([g sendUDPALL:envelope(all)] == 0);
    CHECK(wait_for([&] { return tapped.load() == before + 1; }));                 // Owner blocked holding one entry.
    int accepted = 0, full = 0;
    for (int i = 0; i < 40; ++i) {
        NSMutableData* m = [[NSMutableData alloc] initWithData:envelope(all)];
        const int r = [g sendUDPALL:m];
        std::memset([m mutableBytes], 0xEE, [m length]); [m release];
        if (r == 0) ++accepted; else if (r == 1) ++full;
    }
    CHECK(accepted == 32 && full == 8 && mhnet_native_test_lobby().full == 8);
    CHECK(v.outbound->stats().depth == 32 && v.outbound->stats().high_water == 32);
    { std::lock_guard<std::mutex> l(gate_m); gate_closed = false; } gate_cv.notify_all();
    CHECK(wait_for([&] { return o->stats().lobby_dequeued == 3 + 1 + 32; }));
    s = o->stats();
    CHECK(s.lobby_translated == 2 + 33 && s.lobby_rejected == 1);                // Copies intact: all translated.
    CHECK(pro.opened() == opened && pro.socket_calls_off_worker == 0);           // No new socket for lobby traffic.
    // Capture is off by default: no file, no counters.
    v = mhnet_native_test_lobby();
    CHECK(files_in(cap) == 0 && v.capture_records == 0 && v.capture_bytes == 0);
    // Cancel: queued datagrams are flushed with the session; later sends see "not matching".
    cancel_wrapper(g, false);
    CHECK([g sendUDPALL:envelope(all)] == -1);
    CHECK(wait_for([&] { return pro.live() == 0 && mhnet_native_test_adapter()->outstanding() == 0; }));
    [g matchEnd];
    // Shutdown closes the queue for good.
    mhnet_native_shutdown();
    CHECK(v.outbound->push(PeerTicket{}, all.data(), all.size(), 0) == OutboundLobbyQueue::Push::closed);
    mhnet_native_test_monitor();
    mhnet_probe::flush();
    const std::string log = read_file(log_path);
    for (const char* needle : {"lobby_udp requested=1 effective=1 capture=0 \"dry_run\"", "lobby_udp requested=3 effective=3",
                               "lobby.out", "\"translated\"", "\"rejected\"", "lobby.send accepted=", "data_plane=0"})
        if (log.find(needle) == std::string::npos) { std::fprintf(stderr, "log lacks %s\n", needle); ++g_failures; }
    for (const char* secret : {"192.168.", "024d48", "02:4d:48"})
        if (log.find(secret) != std::string::npos) { std::fprintf(stderr, "log leaks %s\n", secret); ++g_failures; }
}

static void test_lobby_capture(GameCenterSupport* g) {
    const std::string ball = broadcast_alias();
    const auto all = lobby_record(0x6003, 2, ball.c_str());
    // Opt-in, no size cap. Header 16 + one record (40 + 34 native + 24 PSP = 98) = 114 bytes.
    {
        FakePro pro; pro.members = {remote()};
        const std::string cap = g_dir + "/cap-on";
        reset_lobby(pro, write_config("lobby-cap.json", config_with("\"lobby_udp\": \"dry_run\", \"lobby_capture\": true").c_str()), cap);
        [g authenticatePlayer];
        enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
        OwnerThread* o = mhnet_native_test_owner();
        for (int i = 0; i < 4; ++i) {
            NSMutableData* m = [[NSMutableData alloc] initWithData:envelope(all)];
            CHECK([g sendUDPALL:m] == 0);
            std::memset([m mutableBytes], 0xEE, [m length]); [m release];   // Released at once: capture must hold the copy.
        }
        CHECK(wait_for([&] { return o->stats().lobby_dequeued == 4; }));
        const auto v = mhnet_native_test_lobby();
        CHECK(v.capture_records == 4 && v.capture_dropped == 0 && v.capture_bytes == 16 + 4 * 98);
        const std::string path = only_capture(cap);
        CHECK(!path.empty());
        struct stat st{}; CHECK(stat(path.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600 && st.st_size == 16 + 4 * 98);
        struct stat ds{}; CHECK(stat(cap.c_str(), &ds) == 0 && (ds.st_mode & 0777) == 0700);
        const std::string bytes = read_file(path);
        CHECK(bytes.size() == 16 + 4 * 98 && bytes.compare(0, 8, "MHNLCAP1") == 0);
        CHECK(static_cast<unsigned char>(bytes[16]) == 98 && static_cast<unsigned char>(bytes[16 + 30]) == 1);   // Size, kind (outbound).
        CHECK(bytes.compare(16 + 40, 34, std::string(all.begin(), all.end())) == 0);                         // Native copy intact.
        CHECK(static_cast<unsigned char>(bytes[16 + 40 + 34]) == 0x11 && static_cast<unsigned char>(bytes[16 + 40 + 34 + 4]) == 2);  // PSP record.
        cancel_wrapper(g, false);
        CHECK(wait_for([&] { return pro.live() == 0 && mhnet_native_test_adapter()->outstanding() == 0; }));
        [g matchEnd];
        mhnet_native_shutdown();
    }
    // No file-count limit: with 8 capture files present, a new file is still created and the old ones are kept.
    {
        FakePro pro; pro.members = {remote()};
        const std::string cap = g_dir + "/cap-full"; mkdir(cap.c_str(), 0700);
        for (int i = 0; i < 8; ++i) write_config(("cap-full/mhnet-lobby-old" + std::to_string(i) + ".cap").c_str(), "x");
        reset_lobby(pro, write_config("lobby-cap2.json", config_with("\"lobby_udp\": \"dry_run\", \"lobby_capture\": true").c_str()), cap);
        [g authenticatePlayer];
        enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
        OwnerThread* o = mhnet_native_test_owner();
        CHECK([g sendUDPALL:envelope(all)] == 0 && [g sendUDPALL:envelope(all)] == 0);
        CHECK(wait_for([&] { return o->stats().lobby_dequeued == 2; }));
        CHECK(files_in(cap) == 9 && mhnet_native_test_lobby().capture_records == 2 && o->stats().lobby_translated == 2);
        cancel_wrapper(g, false);
        CHECK(wait_for([&] { return pro.live() == 0; }));
        [g matchEnd];
        mhnet_native_shutdown();
    }
}

// Capture has no size cap (standing requirement, AGENTS.md): 360 large multi-record datagrams,
// record = 40 + native (4 + 240*30 = 7204) + psp (4 + 240*20 = 4804) = 12048 bytes, total past
// the former 4 MiB limit. Every record is captured, none dropped.
static void test_lobby_capture_unbounded(GameCenterSupport* g) {
    FakePro pro; pro.members = {remote()};
    const std::string cap = g_dir + "/cap-limit";
    reset_lobby(pro, write_config("lobby-limit.json", config_with("\"lobby_udp\": \"dry_run\", \"lobby_capture\": true").c_str()), cap);
    const std::string ball = broadcast_alias();
    const auto big = lobby_records(0x6003, 2, ball.c_str(), 240);   // 7204 bytes: under the 8192 cap.
    [g authenticatePlayer];
    enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
    OwnerThread* o = mhnet_native_test_owner();
    for (int i = 1; i <= 360; ++i) {
        CHECK([g sendUDPALL:envelope(big)] == 0);
        if (i % 8 == 0) CHECK(wait_for([&] { return o->stats().lobby_dequeued >= static_cast<unsigned long long>(i); }));
    }
    CHECK(wait_for([&] { return o->stats().lobby_dequeued == 360; }));
    const auto v = mhnet_native_test_lobby();
    const unsigned long long record_bytes = 40 + big.size() + (4 + 240 * 20);
    CHECK(v.capture_records == 360 && v.capture_dropped == 0);
    CHECK(v.capture_bytes == 16 + 360 * record_bytes);
    const std::string path = only_capture(cap);
    struct stat st{}; CHECK(!path.empty() && stat(path.c_str(), &st) == 0);
    CHECK(st.st_size == static_cast<off_t>(16 + 360 * record_bytes) && (st.st_mode & 0777) == 0600);
    CHECK(o->stats().lobby_translated == 360 && o->stats().lobby_rejected == 0);   // Capture never affects translation.
    cancel_wrapper(g, false);
    CHECK(wait_for([&] { return pro.live() == 0 && mhnet_native_test_adapter()->outstanding() == 0; }));
    [g matchEnd];
    mhnet_native_shutdown();
}

// Stage 4C.3B.1 (review L2/L5): injected capture storage failures. Full writes are single calls:
// the header is call 1, then three calls per record (40-byte header, native bytes, psp bytes).
// The injected write fully replaces ::write, so passing calls write for real; a partial write
// writes one byte and a later call fails, leaving a partial record. The capture must cut the
// file back to the last complete record, and if even that truncation fails, the file keeps an
// incomplete final record that readers must tolerate.
static void test_lobby_capture_failures(GameCenterSupport* g) {
    const std::string ball = broadcast_alias();
    const auto all = lobby_record(0x6003, 2, ball.c_str());
    const unsigned long long record_bytes = 40 + all.size() + 24;   // 98, as in the bounded test.
    // (1) A write failure during the first record: nothing but the header remains.
    {
        FakePro pro; pro.members = {remote()};
        const std::string cap = g_dir + "/cap-fail1";
        int call = 0;
        mhnet_native_test_inject_capture_write([&](int fd, const void* p, std::size_t n) -> ssize_t {
            return ++call == 2 ? -1 : ::write(fd, p, n);          // Fail record 1's header write.
        });
        reset_lobby(pro, write_config("lobby-fail1.json", config_with("\"lobby_udp\": \"dry_run\", \"lobby_capture\": true").c_str()), cap);
        [g authenticatePlayer];
        enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
        OwnerThread* o = mhnet_native_test_owner();
        CHECK([g sendUDPALL:envelope(all)] == 0 && [g sendUDPALL:envelope(all)] == 0);
        CHECK(wait_for([&] { return o->stats().lobby_dequeued == 2; }));
        auto v = mhnet_native_test_lobby();
        CHECK(v.capture_records == 0 && v.capture_bytes == 16);
        CHECK(o->stats().lobby_translated == 2);                   // Translation is never affected.
        const std::string path = only_capture(cap);
        struct stat st{}; CHECK(!path.empty() && stat(path.c_str(), &st) == 0 && st.st_size == 16);
        // Capture is disabled for the launch; a later datagram writes nothing.
        CHECK([g sendUDPALL:envelope(all)] == 0);
        CHECK(wait_for([&] { return o->stats().lobby_dequeued == 3; }));
        v = mhnet_native_test_lobby();
        CHECK(v.capture_records == 0 && stat(path.c_str(), &st) == 0 && st.st_size == 16);
        cancel_wrapper(g, false);
        CHECK(wait_for([&] { return pro.live() == 0; }));
        [g matchEnd];
        mhnet_native_shutdown();
        mhnet_native_test_inject_capture_write({});
    }
    // (2) A partial write mid-record then a failure: the file is truncated back to record 1.
    {
        FakePro pro; pro.members = {remote()};
        const std::string cap = g_dir + "/cap-fail2";
        int call = 0;
        mhnet_native_test_inject_capture_write([&](int fd, const void* p, std::size_t n) -> ssize_t {
            ++call;
            if (call == 6) return ::write(fd, p, 1);              // One real byte of record 2's native bytes.
            if (call == 7) return -1;
            return ::write(fd, p, n);
        });
        reset_lobby(pro, write_config("lobby-fail2.json", config_with("\"lobby_udp\": \"dry_run\", \"lobby_capture\": true").c_str()), cap);
        [g authenticatePlayer];
        enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
        OwnerThread* o = mhnet_native_test_owner();
        for (int i = 0; i < 4; ++i) CHECK([g sendUDPALL:envelope(all)] == 0);
        CHECK(wait_for([&] { return o->stats().lobby_dequeued == 4; }));
        auto v = mhnet_native_test_lobby();
        CHECK(v.capture_records == 1 && v.capture_bytes == 16 + record_bytes);
        const std::string path = only_capture(cap);
        struct stat st{}; CHECK(!path.empty() && stat(path.c_str(), &st) == 0);
        CHECK(st.st_size == static_cast<off_t>(16 + record_bytes));  // Cut back to the complete record.
        const std::string bytes = read_file(path);                  // The truncated file reads back whole.
        CHECK(bytes.size() == 16 + record_bytes && bytes.compare(0, 8, "MHNLCAP1") == 0);
        CHECK(static_cast<unsigned char>(bytes[16]) == record_bytes);
        cancel_wrapper(g, false);
        CHECK(wait_for([&] { return pro.live() == 0; }));
        [g matchEnd];
        mhnet_native_shutdown();
        mhnet_native_test_inject_capture_write({});
    }
    // (3) The truncation itself fails: the file ends with an incomplete final record (41 bytes
    // of record 2: its 40-byte header plus one native byte) and capture stays disabled.
    {
        FakePro pro; pro.members = {remote()};
        const std::string cap = g_dir + "/cap-fail3";
        int call = 0;
        mhnet_native_test_inject_capture_write([&](int fd, const void* p, std::size_t n) -> ssize_t {
            ++call;
            if (call == 6) return ::write(fd, p, 1);
            if (call == 7) return -1;
            return ::write(fd, p, n);
        });
        mhnet_native_test_inject_capture_truncate([](int, off_t) -> int { return -1; });
        reset_lobby(pro, write_config("lobby-fail3.json", config_with("\"lobby_udp\": \"dry_run\", \"lobby_capture\": true").c_str()), cap);
        [g authenticatePlayer];
        enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
        OwnerThread* o = mhnet_native_test_owner();
        for (int i = 0; i < 4; ++i) CHECK([g sendUDPALL:envelope(all)] == 0);
        CHECK(wait_for([&] { return o->stats().lobby_dequeued == 4; }));
        auto v = mhnet_native_test_lobby();
        CHECK(v.capture_records == 1 && v.capture_bytes == 16 + record_bytes);   // `written` is the complete-record boundary.
        const std::string path = only_capture(cap);
        struct stat st{}; CHECK(!path.empty() && stat(path.c_str(), &st) == 0);
        CHECK(st.st_size == static_cast<off_t>(16 + record_bytes + 41));         // Incomplete final record kept.
        const std::string bytes = read_file(path);                              // A reader stops at the partial tail.
        CHECK(bytes.size() == 16 + record_bytes + 41 && bytes.compare(0, 8, "MHNLCAP1") == 0);
        CHECK(static_cast<unsigned char>(bytes[16]) == record_bytes);            // Record 1 is complete and readable.
        cancel_wrapper(g, false);
        CHECK(wait_for([&] { return pro.live() == 0; }));
        [g matchEnd];
        mhnet_native_shutdown();
        mhnet_native_test_inject_capture_write({});
        mhnet_native_test_inject_capture_truncate({});
    }
}

// Stage 4C.3B.1 (review L1): the outbound lobby queue is closed inside the shutdown critical
// section, immediately after the backend is disabled. Concurrent senders during shutdown never
// crash, no entry is accepted after permanent shutdown, and every accepted entry is accounted
// (entries already dequeued by the owner complete on the owner thread; entries still queued are
// discarded by the close and counted as flushed).
static void test_lobby_shutdown_race(GameCenterSupport* g) {
    FakePro pro; pro.members = {remote()};
    reset_lobby(pro, write_config("lobby-race.json", config_with("\"lobby_udp\": \"dry_run\"").c_str()));
    [g authenticatePlayer];
    enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
    const std::string ball = broadcast_alias();
    const auto all = lobby_record(0x6003, 2, ball.c_str());
    std::atomic<bool> go{true}; std::atomic<int> odd{0};
    std::vector<std::thread> senders;
    for (int t = 0; t < 4; ++t) senders.emplace_back([&] {
        while (go) {
            @autoreleasepool {
                const int r = [g sendUDPALL:envelope(all)];
                if (r < -1 || r > 1) ++odd;
            }
        }
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    mhnet_native_shutdown();
    // After permanent shutdown returns, no new entry is accepted: the attempt is failed, so the
    // hook answers -1 (not matching), and the closed queue refuses even a raw push.
    CHECK([g sendUDPALL:envelope(all)] == -1);
    auto v = mhnet_native_test_lobby();
    PeerTicket bc{};
    CHECK(v.outbound->push(bc, all.data(), all.size(), 0) == OutboundLobbyQueue::Push::closed);
    const auto q = v.outbound->stats();
    CHECK(q.pushed == q.popped + q.flushed && q.depth == 0);       // Every accepted entry is accounted.
    go = false; for (auto& th : senders) th.join();
    CHECK(odd == 0 && calls_total() == 0 && pro.live() == 0 && pro.socket_calls_off_worker == 0);
    const auto s = mhnet_native_test_owner()->stats();
    CHECK(s.lobby_dequeued == q.popped);
    CHECK(s.lobby_dequeued == s.lobby_translated + s.lobby_rejected + s.lobby_stale_generation + s.lobby_stale_peer);
    [g matchEnd];
}

static void test_lobby_concurrency(GameCenterSupport* g) {
    // Game threads sending while the hall is cancelled and the runtime shut down: every result
    // is -1, 0 or 1; no crash, no GameKit call, every accepted datagram is translated or flushed.
    FakePro pro; pro.members = {remote()};
    reset_lobby(pro, write_config("lobby-conc.json", config_with("\"lobby_udp\": \"dry_run\"").c_str()));
    [g authenticatePlayer];
    enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
    const std::string ball = broadcast_alias();
    const auto all = lobby_record(0x6003, 2, ball.c_str());
    const auto uni = lobby_record(0x6003, 2, "024d48000002\0\0\0\0");
    std::atomic<bool> go{true}; std::atomic<int> odd{0};
    std::vector<std::thread> senders;
    for (int t = 0; t < 3; ++t) senders.emplace_back([&, t] {
        while (go) {
            @autoreleasepool {
                const int r = (t == 0) ? [g sendUDP:envelope(uni) playerID:@"024d48000002"] : [g sendUDPALL:envelope(all)];
                if (r < -1 || r > 1) ++odd;
                char buf[64]; char sender[16]; unsigned short port;
                if ([g receiveUDP:buf maxLength:64 sender:sender recvPort:&port] != 0) ++odd;
            }
        }
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
    cancel_wrapper(g, false);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    enter(g);
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
    mhnet_native_shutdown();
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    go = false; for (auto& th : senders) th.join();
    CHECK(odd == 0 && calls_total() == 0 && pro.live() == 0);
    const auto v = mhnet_native_test_lobby();
    const auto q = v.outbound->stats();
    const auto s = mhnet_native_test_owner()->stats();
    CHECK(q.depth == 0 && q.pushed == v.accepted && q.pushed == q.popped + q.flushed && s.lobby_dequeued == q.popped);
    CHECK(s.lobby_dequeued == s.lobby_translated + s.lobby_rejected + s.lobby_stale_generation + s.lobby_stale_peer);
    [g matchEnd];
}

// Stage 4C.3B.3: diagnostic startup reliability. Drives the PRODUCTION initialization
// decision path (mhnet_native_initialize) with a refused logger — the old code returned
// MHNetNativeLogUnavailable before any hook existed; the new code installs hooks, creates the
// runtime, selects MHNet, and refuses only the experimental modes. Refinement 3: this is not
// a reset_runtime-only test.
static void test_startup_diagnostics() {
 GameCenterSupport* g=[[GameCenterSupport alloc] init];
 for(unsigned count:{8U,16U,100U}) {
  const std::string base=g_dir+"/retention-"+std::to_string(count);mkdir(base.c_str(),0755);mkdir((base+"/MHNetDiagnostics").c_str(),0755);
  for(unsigned i=0;i<count;++i){FILE* f=fopen((base+"/MHNetDiagnostics/mhnet-native-old"+std::to_string(i)).c_str(),"w");CHECK(f!=nullptr);if(f){fputs("preserved",f);fclose(f);}}
  const auto status=mhnet_native_initialize(base.c_str());CHECK(status==MHNetNativeInstalled||status==MHNetNativeAlreadyInstalled);
  CHECK(mhnet_native_test_diagnostics_available());mhnet_probe::post("retention.success");mhnet_probe::flush();CHECK(mhnet_probe::stats().written>0);
  for(unsigned i=0;i<count;++i){std::ifstream f(base+"/MHNetDiagnostics/mhnet-native-old"+std::to_string(i));std::string v;f>>v;CHECK(v=="preserved");}
  mhnet_probe::shutdown();
 }
 for(bool creation:{false,true}) {
  const std::string base=g_dir+(creation?"/createfail":"/baddir");mkdir(base.c_str(),0755);
  if(creation)mkdir((base+"/MHNetDiagnostics").c_str(),0755);else {FILE* f=fopen((base+"/MHNetDiagnostics").c_str(),"w");CHECK(f!=nullptr);if(f)fclose(f);}
  mhnet_probe::test_inject_open_failure(creation);CHECK(mhnet_native_initialize(base.c_str())==MHNetNativeDiagnosticsUnavailable);CHECK(!mhnet_probe::is_open());mhnet_probe::test_inject_open_failure(false);
  for(const char* mode:{"receive_only","bidirectional"}) {
   FakePro pro;const std::string extra=std::string("\"lobby_udp\":\"")+mode+"\"";
   reset_lobby(pro,write_config("no-log.json",config_with(extra.c_str()).c_str()));[g authenticatePlayer];const auto v=mhnet_native_test_lobby();
   CHECK(v.effective_mode==(strcmp(mode,"bidirectional")==0?LobbyUdpMode::bidirectional:LobbyUdpMode::receive_only));CHECK(v.outbound&&v.inbound);CHECK(mhnet_native_test_adapter()->mode()==BackendMode::mhnet);mhnet_native_shutdown();
  }
 }
 CHECK(mhnet_native_test_open_log((g_dir+"/MHNetDiagnostics").c_str()));
 mhnet_probe::test_inject_write_failure(true);
 {FakePro pro;reset_lobby(pro,write_config("writefail-bidir.json",config_with("\"lobby_udp\":\"bidirectional\"").c_str()));[g authenticatePlayer];mhnet_probe::post("forced.write.failure");mhnet_probe::flush();CHECK(mhnet_probe::stats().dropped_file_limit>0);CHECK(mhnet_native_test_lobby().effective_mode==LobbyUdpMode::bidirectional);mhnet_native_shutdown();}
 mhnet_probe::test_inject_write_failure(false);[g release];
}

static void test_mid_session_write_failure(GameCenterSupport* g) {
    FakePro pro; pro.members = {remote()};
    reset_lobby(pro, write_config("lobby-writefail.json", config_with("\"lobby_udp\": \"dry_run\"").c_str()));
    [g authenticatePlayer];
    CHECK(mhnet_native_test_diagnostics_available());          // Startup capability: available.
    enter(g); CHECK(poll_first(g, kFlagSuccess) == kFlagSuccess);
    OwnerThread* o = mhnet_native_test_owner();
    CHECK(wait_for([&] { return o->view().lobby_dry_run; }));
    const auto before = mhnet_probe::stats();
    const std::string path = mhnet_probe::log_path();
    struct stat st{};
    mhnet_probe::test_inject_write_failure(true);
    const auto rec = lobby_record(0x6003, 2, broadcast_alias().c_str());
    for (int i = 0; i < 4; ++i) CHECK([g sendUDPALL:envelope(rec)] == 0);
    CHECK(wait_for([&] { return o->stats().lobby_dequeued == 4 && o->stats().lobby_translated == 4; }));   // Session unaffected.
    CHECK([g update] == 0);                                     // Hooks safe with a failing writer.
    mhnet_probe::flush();                                       // Drain the backlog: every write fails, counted.
    const auto mid = mhnet_probe::stats();
    CHECK(mid.dropped_file_limit > before.dropped_file_limit);
    CHECK(!path.empty() && stat(path.c_str(), &st) == 0);
    const auto size_mid = st.st_size;
    CHECK([g sendUDPALL:envelope(rec)] == 0);                   // More activity under the failure.
    CHECK(wait_for([&] { return o->stats().lobby_dequeued == 5; }));
    mhnet_probe::flush();
    CHECK(stat(path.c_str(), &st) == 0 && st.st_size == size_mid);             // Nothing reached the file.
    CHECK(mhnet_probe::is_open() && mhnet_native_test_diagnostics_available());  // Flag untouched by write failures.
    mhnet_probe::test_inject_write_failure(false);
    CHECK([g sendUDPALL:envelope(rec)] == 0);                   // Evidence collection resumes.
    CHECK(wait_for([&] { return o->stats().lobby_dequeued == 6; }));
    mhnet_probe::flush();
    const auto after = mhnet_probe::stats();
    CHECK(after.written > mid.written);
    CHECK(stat(path.c_str(), &st) == 0 && st.st_size > size_mid);
    cancel_wrapper(g, false);
    CHECK(wait_for([&] { return pro.live() == 0 && mhnet_native_test_adapter()->outstanding() == 0; }));
    [g matchEnd];
    mhnet_native_shutdown();
}

int main(int argc, char** argv) {
    const bool diagnostics_only = argc == 2 && strcmp(argv[1], "--diagnostics") == 0;
    const bool send_only = argc == 2 && std::strcmp(argv[1], "--send-fidelity") == 0;
    const bool transport_only = argc == 2 && std::strcmp(argv[1], "--lobby-transport") == 0;
    @autoreleasepool {
        const char* artifact_root = std::getenv("MHNET_TEST_ARTIFACTS");
        const auto pattern = std::string(artifact_root ? artifact_root : "/tmp") + "/mhnet-native-test-XXXXXX";
        std::vector<char> templ(pattern.begin(),pattern.end()); templ.push_back(0);
        const char* dir = mkdtemp(templ.data());
        CHECK(dir != nullptr);
        g_dir = dir;
        Class gcs = objc_getClass("GameCenterSupport");
        test_installation(gcs);            // Negative paths and rollback first: install state must be fresh.
        // Stage 4C.3B.3: the production initialization path, with a refused logger, performs
        // the real installation and then opens the suite log in its recovery step.
        test_startup_diagnostics();
        GameCenterSupport* g = [[GameCenterSupport alloc] init];
        // Stage 4C.3B.3 (refinement 6): with diagnostics available, mid-session write failure.
        if(diagnostics_only) { test_mid_session_write_failure(g); } else if(send_only) { test_send_fidelity(g); } else {
        test_mid_session_write_failure(g);
        test_undecided_and_pass_through(g);
        test_reachability_gate(g);
        test_automatic_configuration(g);
        test_server_profiles(g);
        test_mhnet_dispatch(g, mhnet_probe::log_path());
        test_uncertain_close(g);
        test_concurrent_selection(g);
        test_shutdown_lifecycle(g);
        test_startup_diagnostics(g, mhnet_probe::log_path());
        test_local_network_probe(g, mhnet_probe::log_path());
        if (!transport_only) test_receive_fidelity(g); // Accepted evidence-format tests are independently scoped.
        test_lobby_receive(g);
        test_lobby_receive_bind_failure(g);
        test_lobby_receive_transport_failure(g);
        test_barrier_close_diagnostic(g);
        test_lobby_modes(g);
        test_lobby_bidirectional(g);
        test_lobby_identify_gate(g);
        test_quest_workflow(g);
        test_questnet_transport(g);
        test_questnet_eof_drain(g);
        test_lobby_dry_run(g, mhnet_probe::log_path());
        test_lobby_capture(g);
        test_lobby_capture_unbounded(g);
        test_lobby_capture_failures(g);
        test_lobby_concurrency(g);
        test_lobby_shutdown_race(g);
        }
        [g release];
        mhnet_probe::shutdown();
    }
    if (g_failures) { std::fprintf(stderr, "native_host_test: %d failure(s)\n", g_failures); return 1; }
    std::printf("native_host_test: %d checks passed\n", g_checks.load());
    return 0;
}

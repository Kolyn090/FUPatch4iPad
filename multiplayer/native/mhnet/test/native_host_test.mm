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
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

#include "../mhnet_native.h"
#include "../mhnet_native_testing.h"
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
    SocketCall connect(int, TransportEndpoint) noexcept override { seen(); std::lock_guard<std::mutex> l(m); return {-1, connect_error}; }
    SocketCall poll(int fd, bool read, bool write, SocketReady& out) noexcept override {
        std::lock_guard<std::mutex> l(m); auto* c = find(fd); if (!c) return {-1, EBADF};
        out = {read && !c->inbound.empty(), write, false, false}; return {1,0};
    }
    SocketCall socket_error(int) noexcept override { return {0,0}; }
    SocketCall peer(int, TransportEndpoint& out) noexcept override { out = {{192,168,1,10}, 27312}; return {0,0}; }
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
static const char* kValidConfig =
    "{ \"schema\": 1, \"server\": \"192.168.1.10\", \"port\": 27312, \"local\": \"192.168.1.20\","
    " \"peers\": [\"192.168.1.30\"], \"mac\": \"02:4d:48:00:00:01\", \"nickname\": \"Probe\","
    " \"halls\": { \"24000\": \"MHP2Q000\" } }";
class SteadyClockForTest final : public Clock {
public:
    std::uint64_t now_ms() noexcept override {
        return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    }
};
static SteadyClockForTest g_test_clock;
static PeerConfig remote() { return {{2,0x4d,0x48,0,0,2}, {192,168,1,30}, "Peer"}; }

static Interfaces g_ifs;
static void reset(FakePro& pro, const std::string& config, bool fail_owner = false, std::function<void()> before_start = nullptr) {
    MHNetNativeTestEnvironment e;
    e.config_path = config; e.calls = &pro; e.interfaces = &g_ifs; e.fail_owner_start = fail_owner;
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
    // Real installation.
    const IMP update_before = imp_of(gcs, "update");
    CHECK(mhnet_native_install("GameCenterSupport") == MHNetNativeInstalled);
    CHECK(imp_of(gcs, "update") != update_before);
    CHECK(mhnet_native_install("GameCenterSupport") == MHNetNativeAlreadyInstalled);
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
                               "adapter", "owner ", "owner.joins", "owner.closes", "matchCancel", "backend.shutdown"})
        if (log.find(needle) == std::string::npos) { std::fprintf(stderr, "log lacks %s\n", needle); ++g_failures; }
    for (const char* secret : {"192.168.", "02:4d:48", "024d48", "Probe", "Peer"})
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
    if (::bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || ::listen(fd, 4) != 0) { ::close(fd); return -1; }
    socklen_t n = sizeof a; ::getsockname(fd, reinterpret_cast<sockaddr*>(&a), &n); port = ntohs(a.sin_port); return fd;
}
static void test_local_network_probe(GameCenterSupport* g, const std::string& log_path) {
    // (1) Real backend.
    {
        std::uint16_t port = 0; const int listener = loopback_listener(port);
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

int main() {
    @autoreleasepool {
        char templ[] = "/tmp/mhnet-native-test-XXXXXX";
        const char* dir = mkdtemp(templ);
        CHECK(dir != nullptr);
        g_dir = dir;
        Class gcs = objc_getClass("GameCenterSupport");
        test_installation(gcs);
        CHECK(mhnet_native_test_open_log((g_dir + "/MHNetDiagnostics").c_str()));
        GameCenterSupport* g = [[GameCenterSupport alloc] init];
        test_undecided_and_pass_through(g);
        test_mhnet_dispatch(g, mhnet_probe::log_path());
        test_uncertain_close(g);
        test_concurrent_selection(g);
        test_shutdown_lifecycle(g);
        test_startup_diagnostics(g, mhnet_probe::log_path());
        test_local_network_probe(g, mhnet_probe::log_path());
        [g release];
        mhnet_probe::shutdown();
    }
    if (g_failures) { std::fprintf(stderr, "native_host_test: %d failure(s)\n", g_failures); return 1; }
    std::printf("native_host_test: %d checks passed\n", g_checks.load());
    return 0;
}

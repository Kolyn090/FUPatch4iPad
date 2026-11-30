// Host (macOS) Objective-C runtime fixture tests for the Stage 4C.1B probe.
//
// A fixture class named GameCenterSupport declares the selected selectors with the same type
// encodings as the identified binary. Each fixture method records its call count and
// arguments and returns a known value, so the tests can prove that every hook forwards
// exactly once, unchanged. Built with -DMHNET_PROBE_NO_CONSTRUCTOR -fno-objc-arc.
#import <Foundation/Foundation.h>
#include <objc/message.h>
#include <objc/runtime.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <map>
#include <mutex>
#include <thread>
#include <vector>
#include <string>

#include "../mhnet_probe.h"
#include "../probe_log.h"

static int g_failures = 0;
#define CHECK(cond) do { if (!(cond)) { ++g_failures; std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

static std::map<std::string, int> g_calls;
static long long g_arg[4];
static const void* g_ptr[4];
static int g_return_int = 0;
static bool g_return_bool = false;
static std::string g_received_text;
static int g_recv_forced = 0;     // Nonzero: receiveUDP returns this without writing anything.

static std::mutex g_calls_lock;   // Concurrent-caller tests.
static void called(const char* name) { std::lock_guard<std::mutex> l(g_calls_lock); g_calls[name] += 1; }

// Native lobby datagram used for framing tests: BE32 prefix + one 30-byte header with a
// 2-byte body (key 0x6101 is illustrative; only header structure matters here).
static NSData* native_datagram(bool envelope) {
    unsigned char bytes[4 + 4 + 30 + 2] = {};
    unsigned char* p = bytes;
    if (envelope) { p[0] = 0; p[1] = 0xEE; p[2] = 0x10; p[3] = 0x27; p += 4; }   // type 0, port 10000
    p[0] = 0; p[1] = 0; p[2] = 1; p[3] = 0;           // prefix
    unsigned char* h = p + 4;
    h[0] = 0x05; h[1] = 0x10; h[2] = 0x61; h[3] = 0x01; h[4] = 0; h[5] = 2;
    h[28] = 0xFF; h[29] = 0xFF;
    h[30] = 0xAA; h[31] = 0xBB;
    const std::size_t size = (envelope ? 4 : 0) + 4 + 30 + 2;
    return [NSData dataWithBytes:bytes length:size];
}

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
- (void)match:(id)match player:(id)player didChangeState:(long long)state {
    called("match:player:didChangeState:"); g_ptr[0] = match; g_ptr[1] = player; g_arg[0] = state;
}
- (void)match:(id)match didFailWithError:(id)error {
    called("match:didFailWithError:"); g_ptr[0] = match; g_ptr[1] = error;
}
- (void)deletePlayer:(const char*)name { called("deletePlayer:"); g_ptr[0] = name; }
- (void)deleteAllPlayerPerson { called("deleteAllPlayerPerson"); }
- (int)UdpOpen { called("UdpOpen"); return g_return_int; }
- (void)UdpClose:(int)handle { called("UdpClose:"); g_arg[0] = handle; }
- (int)sendUDP:(id)data playerID:(id)player {
    called("sendUDP:playerID:"); g_ptr[0] = data; g_ptr[1] = player; return g_return_int;
}
- (int)sendUDPALL:(id)data { called("sendUDPALL:"); g_ptr[0] = data; return g_return_int; }
- (void)match:(id)match didReceiveData:(id)data fromPlayer:(id)player {
    called("match:didReceiveData:fromPlayer:"); g_ptr[0] = match; g_ptr[1] = data; g_ptr[2] = player;
}
- (int)receiveUDP:(void*)buffer maxLength:(int)max sender:(char*)sender recvPort:(unsigned short*)port {
    called("receiveUDP:maxLength:sender:recvPort:");
    g_ptr[0] = buffer; g_arg[1] = max; g_ptr[2] = sender; g_ptr[3] = port;
    if (g_recv_forced) return g_recv_forced;
    if (g_return_int <= 0) return g_return_int;
    NSData* d = native_datagram(false);
    const int n = (int)[d length] < max ? (int)[d length] : max;
    std::memcpy(buffer, [d bytes], n);
    std::memcpy(sender, "peer-not-logged\0", 16);
    *port = 10000;
    return n;
}
- (void)matchEnd { called("matchEnd"); static int depth = 0; if (g_return_int == 77 && depth == 0) { ++depth; [self matchEnd]; --depth; } }
- (void)matchCancel { called("matchCancel"); if (g_return_int == 78) [self disconnect]; }
- (void)disconnect { called("disconnect"); }
- (void)setForceDisconnectFlg:(bool)value { called("setForceDisconnectFlg:"); std::lock_guard<std::mutex> l(g_calls_lock); g_arg[0] = value; }
@end

// Same selectors, but `disconnect` is missing.
@interface GCSMissing : NSObject @end
@implementation GCSMissing
@end

// Same selectors with one wrong encoding (update returns long long: "q16@0:8").
@interface GCSWrongType : NSObject @end
@implementation GCSWrongType
@end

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

static std::string read_file(const char* path) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return {};
    std::string out;
    char buf[4096];
    std::size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    std::fclose(f);
    return out;
}

static int count_of(const std::string& text, const std::string& needle) {
    int n = 0;
    for (std::size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1)) ++n;
    return n;
}

static IMP imp_of(Class cls, const char* sel) {
    return method_getImplementation(class_getInstanceMethod(cls, sel_registerName(sel)));
}

int main() {
    @autoreleasepool {
        Class gcs = objc_getClass("GameCenterSupport");
        copy_methods(gcs, objc_getClass("GCSMissing"), "disconnect", nullptr, nullptr);
        copy_methods(gcs, objc_getClass("GCSWrongType"), nullptr, "update", "q16@0:8");

        // Fixture encodings equal the probe's table (proves the fixture models the binary).
        CHECK(mhnet_probe_selector_count() == 25);
        for (unsigned i = 0; i < mhnet_probe_selector_count(); ++i) {
            Method m = class_getInstanceMethod(gcs, sel_registerName(mhnet_probe_selector_name(i)));
            CHECK(m != nullptr);
            if (m && std::strcmp(method_getTypeEncoding(m), mhnet_probe_selector_types(i)) != 0) {
                std::fprintf(stderr, "encoding %s: fixture %s probe %s\n", mhnet_probe_selector_name(i),
                             method_getTypeEncoding(m), mhnet_probe_selector_types(i));
                ++g_failures;
            }
        }

        // Unavailable class / selector / signature: nothing installed, IMPs unchanged.
        const IMP wrong_before = imp_of(objc_getClass("GCSWrongType"), "matchEnd");
        const IMP missing_before = imp_of(objc_getClass("GCSMissing"), "update");
        CHECK(mhnet_probe_install("NoSuchClassMHNet") == MHNetProbeClassUnavailable);
        CHECK(mhnet_probe_install(nullptr) == MHNetProbeClassUnavailable);
        CHECK(mhnet_probe_install("GCSMissing") == MHNetProbeSelectorUnavailable);
        CHECK(mhnet_probe_install("GCSWrongType") == MHNetProbeSignatureMismatch);
        CHECK(imp_of(objc_getClass("GCSWrongType"), "matchEnd") == wrong_before);
        CHECK(imp_of(objc_getClass("GCSMissing"), "update") == missing_before);

        // Log unavailable (directory path is a regular file): no hooks.
        char dir_template[] = "/tmp/mhnet-probe-test-XXXXXX";
        const char* dir = mkdtemp(dir_template);
        CHECK(dir != nullptr);
        std::string not_dir = std::string(dir) + "/file";
        std::fclose(std::fopen(not_dir.c_str(), "w"));
        const IMP update_before = imp_of(gcs, "update");
        CHECK(mhnet_probe_initialize(not_dir.c_str()) == MHNetProbeLogUnavailable);
        CHECK(imp_of(gcs, "update") == update_before);

        // Real initialization path on the fixture.
        std::string log_dir = std::string(dir) + "/MHNetDiagnostics";
        CHECK(mhnet_probe_initialize(log_dir.c_str()) == MHNetProbeInstalled);
        CHECK(imp_of(gcs, "update") != update_before);
        CHECK(mhnet_probe_install("GameCenterSupport") == MHNetProbeAlreadyInstalled);
        const std::string path = mhnet_probe::log_path();
        CHECK(path.find("/MHNetDiagnostics/mhnet-probe-") != std::string::npos);

        GameCenterSupport* obj = [[GameCenterSupport alloc] init];
        NSObject* token = [[NSObject alloc] init];
        NSError* error = [NSError errorWithDomain:@"GKErrorDomain" code:15 userInfo:nil];
        g_calls.clear();

        // Exactly-once forwarding with unchanged arguments and results.
        g_return_int = -10000; g_return_bool = true;
        [obj authenticatePlayer];
        CHECK([obj authenticated] == true);
        CHECK([obj isAuthenticatePlayer] == true);
        [obj localPlayerDidChange:token]; CHECK(g_ptr[0] == token);
        g_return_int = 3;
        CHECK([obj matchMaking:1] == 3); CHECK(g_arg[0] == 1);
        [obj matchAdditional];
        [obj setPlayerGroup:0x7B9ACA01u]; CHECK(g_arg[0] == 0x7B9ACA01LL);
        [obj setMatchProc:18]; CHECK(g_arg[0] == 18);
        [obj setMatchOnline:true]; CHECK(g_arg[0] == 1);
        g_return_int = 10001;
        CHECK([obj update] == 10001);
        g_return_int = -2;
        CHECK([obj isFirstMatchMaking] == -2);
        [obj match:token player:token didChangeState:2]; CHECK(g_ptr[0] == token && g_ptr[1] == token && g_arg[0] == 2);
        [obj match:token didFailWithError:error]; CHECK(g_ptr[1] == error);
        const char* name = "aaaaaaaaaaaa";
        [obj deletePlayer:name]; CHECK(g_ptr[0] == name);
        [obj deleteAllPlayerPerson];
        g_return_int = 1;
        CHECK([obj UdpOpen] == 1);
        [obj UdpClose:1]; CHECK(g_arg[0] == 1);
        NSData* outgoing = native_datagram(true);
        g_return_int = 0;
        CHECK([obj sendUDP:outgoing playerID:@"x"] == 0); CHECK(g_ptr[0] == outgoing);
        g_return_int = -1;
        CHECK([obj sendUDPALL:outgoing] == -1); CHECK(g_ptr[0] == outgoing);
        [obj match:token didReceiveData:outgoing fromPlayer:token]; CHECK(g_ptr[1] == outgoing);
        unsigned char buffer[256]; char sender[16]; unsigned short port = 0;
        g_return_int = 1;
        const int got = [obj receiveUDP:buffer maxLength:sizeof buffer sender:sender recvPort:&port];
        CHECK(got == 36); CHECK(port == 10000); CHECK(g_ptr[0] == buffer && g_arg[1] == 256);
        g_return_int = 0;
        CHECK([obj receiveUDP:buffer maxLength:sizeof buffer sender:sender recvPort:&port] == 0);
        [obj matchEnd];
        [obj matchCancel];
        [obj disconnect];
        [obj setForceDisconnectFlg:true]; CHECK(g_arg[0] == 1);
        for (unsigned i = 0; i < mhnet_probe_selector_count(); ++i) {
            const char* sel = mhnet_probe_selector_name(i);
            const int expected = std::strcmp(sel, "receiveUDP:maxLength:sender:recvPort:") == 0 ? 2 : 1;
            if (g_calls[sel] != expected) {
                std::fprintf(stderr, "calls %s = %d (expected %d)\n", sel, g_calls[sel], expected);
                ++g_failures;
            }
        }

        // Reentrancy: same selector nested -> forwarded twice, logged once; a different
        // hooked selector called from inside another is logged.
        g_calls.clear();
        g_return_int = 77; [obj matchEnd];
        CHECK(g_calls["matchEnd"] == 2);
        g_return_int = 78; [obj matchCancel];
        CHECK(g_calls["matchCancel"] == 1 && g_calls["disconnect"] == 1);

        mhnet_probe::flush();
        std::string text = read_file(path.c_str());
        CHECK(count_of(text, " loaded ") == 1);
        CHECK(text.find("\"4C.2.0-1\"") != std::string::npos);
        CHECK(text.find(" install status=0 hooks=25 \"GameCenterSupport\"") != std::string::npos);
        CHECK(text.find("setPlayerGroup group=2073741825") != std::string::npos);
        CHECK(text.find("update.result value=10001 previous=-1 \"first\"") != std::string::npos);
        CHECK(text.find("isFirstMatchMaking value=-2") != std::string::npos);
        CHECK(text.find("match.didChangeState state=2 player=1") != std::string::npos);
        CHECK(text.find("match.didFailWithError code=15") != std::string::npos);
        CHECK(text.find("\"GKErrorDomain\"") != std::string::npos);
        CHECK(text.find("send.unicast len=40 result=0 env=0 port=10000 family=5 kind=16 key=24833 records=1 \"native_lobby\"") != std::string::npos);
        CHECK(text.find("send.broadcast len=40 result=-1 env=0 port=10000") != std::string::npos);
        CHECK(text.find("recv.framework len=40 result=0 env=0 port=10000 family=5") != std::string::npos);
        CHECK(text.find("recv.game len=36 result=36 env=-1 port=10000 family=5 kind=16 key=24833 records=1 \"native_lobby\"") != std::string::npos);
        CHECK(count_of(text, "recv.game") == 1);                  // r == 0 is not logged
        CHECK(count_of(text, "matchEnd") == 2);                   // outermost only, twice called
        CHECK(text.find("disconnect") != std::string::npos);
        CHECK(text.find("peer-not-logged") == std::string::npos);  // sender never read
        CHECK(text.find("aaaaaaaaaaaa") == std::string::npos);     // deletePlayer name never logged
        CHECK(text.find("deletePlayer named=1") != std::string::npos);
        CHECK(text.find("localPlayerDidChange.begin") != std::string::npos);

        // Rate limiting and change-only logging of a frequently called method.
        for (int i = 0; i < 5000; ++i) { g_return_int = i & 1; [obj update]; }
        g_return_int = 0;
        for (int i = 0; i < 5000; ++i) [obj receiveUDP:buffer maxLength:sizeof buffer sender:sender recvPort:&port];
        mhnet_probe::flush();
        const mhnet_probe::Stats st = mhnet_probe::stats();
        CHECK(st.suppressed > 2000);      // Every differing poll while the bucket is empty.
        text = read_file(path.c_str());
        CHECK(count_of(text, "update.result") < 64);

        // D: a suppressed transition followed by a stable value is recorded once the
        // bucket refills (8/s), marked "gap"; then nothing more while the value is stable.
        g_return_int = 555;
        CHECK([obj update] == 555);               // Bucket empty: suppressed.
        bool recorded = false;
        for (int i = 0; i < 40 && !recorded; ++i) {
            usleep(50 * 1000);
            CHECK([obj update] == 555);
            mhnet_probe::flush();
            recorded = read_file(path.c_str()).find("update.result value=555") != std::string::npos;
        }
        CHECK(recorded);
        text = read_file(path.c_str());
        CHECK(text.find("update.result value=555 previous=") != std::string::npos);
        CHECK(text.find("value=555 previous=1 \"gap\"") != std::string::npos
              || text.find("value=555 previous=0 \"gap\"") != std::string::npos);
        for (int i = 0; i < 100; ++i) [obj update];
        mhnet_probe::flush();
        CHECK(count_of(read_file(path.c_str()), "update.result value=555") == 1);

        // A: receive-buffer safety. A heap buffer of exactly max(capacity, 1) bytes lets
        // ASan catch any inspection beyond min(result, capacity).
        usleep(600 * 1000);                       // Refill the receive bucket.
        struct Case { int capacity; int forced; bool null_buffer; const char* expect; };
        const Case cases[] = {
            {0, 36, false, "max_length=0 buffer=1 \"not_inspected\""},
            {-5, 36, false, "max_length=-5 buffer=1 \"not_inspected\""},
            {64, 36, true, "max_length=64 buffer=0 \"not_inspected\""},
            {8, 100, false, "max_length=8 buffer=1 \"truncated\""},
        };
        for (const Case& c : cases) {
            const std::size_t bytes = c.capacity > 0 ? static_cast<std::size_t>(c.capacity) : 1;
            unsigned char* heap = static_cast<unsigned char*>(std::malloc(bytes));
            std::memset(heap, 0xEE, bytes);
            unsigned short p = 7;
            g_recv_forced = c.forced;
            const int r = [obj receiveUDP:(c.null_buffer ? nullptr : heap) maxLength:c.capacity
                                   sender:sender recvPort:&p];
            CHECK(r == c.forced);                                  // Return value unchanged.
            CHECK(g_arg[1] == c.capacity);                          // Arguments unchanged.
            CHECK(g_ptr[0] == (c.null_buffer ? nullptr : heap));
            std::free(heap);
        }
        g_recv_forced = 0;
        mhnet_probe::flush();
        text = read_file(path.c_str());
        for (const Case& c : cases) {
            if (text.find(std::string("recv.game.inconsistent_length result=") + std::to_string(c.forced) + " " + c.expect)
                    == std::string::npos) {
                std::fprintf(stderr, "missing inconsistent-length line for capacity %d\n", c.capacity);
                ++g_failures;
            }
        }
        CHECK(text.find("recv.game len=8 result=100") != std::string::npos);   // Inspected min(r, cap).
        CHECK(text.find("recv.game len=0 result=36") != std::string::npos);    // Not inspected.

        // Malformed and truncated packets are classified without overreading.
        g_return_int = 0;
        for (std::size_t n = 0; n < 48; ++n) {
            NSData* full = native_datagram(true);
            [obj sendUDPALL:[full subdataWithRange:NSMakeRange(0, n < [full length] ? n : [full length])]];
        }
        [obj sendUDPALL:nil];
        [obj sendUDPALL:(id)token];   // not NSData: forwarded, length 0
        CHECK(g_ptr[0] == token);

        // Stage 4C.2.0: setForceDisconnectFlg is change-only. The earlier call above recorded the
        // first value (YES). Repeated unchanged values add no lines; transitions are recorded;
        // every call is still forwarded exactly once and counted in the summary.
        usleep(600 * 1000);                       // Refill the channel bucket.
        g_calls.clear();
        for (int i = 0; i < 1000; ++i) { [obj setForceDisconnectFlg:true]; }
        mhnet_probe::flush();
        CHECK(g_calls["setForceDisconnectFlg:"] == 1000);
        CHECK(count_of(read_file(path.c_str()), "setForceDisconnectFlg value=") == 1);   // first YES only
        CHECK(read_file(path.c_str()).find("setForceDisconnectFlg value=1 previous=-1 \"first\"") != std::string::npos);
        [obj setForceDisconnectFlg:false];
        for (int i = 0; i < 1000; ++i) { [obj setForceDisconnectFlg:false]; }
        [obj setForceDisconnectFlg:true];
        [obj setForceDisconnectFlg:false];
        mhnet_probe::flush();
        text = read_file(path.c_str());
        CHECK(count_of(text, "setForceDisconnectFlg value=") == 4);
        CHECK(text.find("setForceDisconnectFlg value=0 previous=1") != std::string::npos);
        CHECK(text.find("setForceDisconnectFlg value=1 previous=0") != std::string::npos);
        // Concurrent callers: forwarding count exact, log lines bounded by actual transitions.
        g_calls.clear();
        {
            std::vector<std::thread> threads;
            for (int t = 0; t < 4; ++t) {
                threads.emplace_back([obj] { for (int i = 0; i < 2000; ++i) [obj setForceDisconnectFlg:false]; });
            }
            for (auto& th : threads) th.join();
        }
        CHECK(g_calls["setForceDisconnectFlg:"] == 8000);
        mhnet_probe::flush();
        CHECK(count_of(read_file(path.c_str()), "setForceDisconnectFlg value=") == 4);   // value stayed NO
        // Suppression accounting: rapid YES/NO alternation exhausts the channel bucket. Every call
        // is forwarded; logged lines stay bounded; suppressions are counted; once tokens return,
        // the current value is recorded with a "gap" marker.
        g_calls.clear();
        const unsigned long long suppressed_before = mhnet_probe::stats().suppressed;
        for (int i = 0; i < 400; ++i) [obj setForceDisconnectFlg:(i & 1) != 0];   // ends on YES
        CHECK(g_calls["setForceDisconnectFlg:"] == 400);
        mhnet_probe::flush();
        const int lines_after_burst = count_of(read_file(path.c_str()), "setForceDisconnectFlg value=");
        CHECK(lines_after_burst - 4 <= 33);                       // At most the burst (32) + refill.
        // Calls equal to the last recorded value return early, so about half the burst reaches
        // the bucket; all but the burst allowance of those are counted as suppressed.
        CHECK(mhnet_probe::stats().suppressed - suppressed_before >= 150);
        usleep(600 * 1000);                                       // Tokens return.
        const std::string before_gap = read_file(path.c_str());
        [obj setForceDisconnectFlg:false];
        mhnet_probe::flush();
        if (read_file(path.c_str()) == before_gap) {              // Recorded value was already NO.
            [obj setForceDisconnectFlg:true];
            mhnet_probe::flush();
        }
        const std::string after_gap = read_file(path.c_str());
        CHECK(after_gap.size() > before_gap.size());
        const std::string added = after_gap.substr(before_gap.size());
        CHECK(added.find("setForceDisconnectFlg value=") != std::string::npos && added.find("\"gap\"") != std::string::npos);

        // Orderly shutdown writes a final summary; later posts are ignored safely.
        mhnet_probe::shutdown();
        CHECK(!mhnet_probe::is_open());
        mhnet_probe::post("after.shutdown");
        CHECK([obj update] == 0);    // Hooks keep forwarding with the log closed.
        text = read_file(path.c_str());
        CHECK(text.find(" summary ") != std::string::npos);
        CHECK(text.find("update=") != std::string::npos);
        CHECK(text.find("after.shutdown") == std::string::npos);

        [token release];
        [obj release];
        std::string cleanup = "rm -rf '" + std::string(dir) + "'";
        std::system(cleanup.c_str());
    }
    if (g_failures) {
        std::fprintf(stderr, "%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("probe_host_test: OK\n");
    return 0;
}

#include "mhnet/registration_diagnostic.hpp"
// Stage 4C.2.3 native MHNet integration for MHFU iOS 1.00.11.
//
// Hooks the GameCenterSupport selector surface (37 selectors, encodings verified against the
// identified binary's Objective-C metadata) and routes it to the portable native Adapter
// (4C.2.1) and the process-lifetime BackendOwner (4C.2.2). Control plane only: no UDP, PdpBridge,
// lobby, movement or gameplay transport, and no save or identity changes.
//
// Mode (decided exactly once, at the first authenticatePlayer, by the Adapter):
//   * before the decision and in pass-through mode every hook calls the saved original with
//     unchanged arguments and returns its result unchanged;
//   * in MHNet mode no original is ever called (no GameKit, no fallback): every hook answers
//     from the Adapter. The backend owner is created and started while the configuration is
//     being accepted; if that fails the configuration is refused, so MHNet is never partially
//     active (pass-through for the process lifetime).
//
// Threads: hooks run on the game, main and background threads. They take only the Adapter's
// short lock (never across an Objective-C call or a socket operation) and wake the owner. All
// sockets live on the owner's worker thread. Built with -fno-objc-arc.
#import <Foundation/Foundation.h>
#include "settings_panel.hpp"
#include "provision.hpp"
#include <objc/runtime.h>
#include <mach-o/dyld.h>
#include <mach/mach.h>
#include <os/log.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <dlfcn.h>
#include <sys/stat.h>
#include <ctime>

#include <atomic>
#include <chrono>
#include <functional>
#include <cstring>
#include <cctype>
#include <memory>
#include <mutex>
#include <new>
#include <string>

#include "mhnet_native.h"
#include "mhnet/hunter_diagnostic.hpp"
#include "hunter/hunter_runtime.hpp"
#include "local_network_probe.hpp"
#include "local_network_probe_apple.h"
#include "mhnet/native_owner.hpp"
#include "mhnet/server_profile.hpp"
#include "mhnet/native_lobby.hpp"
#include "mhnet/native_receive_fidelity.hpp"
#include "mhnet/native_send_fidelity.hpp"
#include <dispatch/dispatch.h>
#include "../probe/probe_log.h"
#ifdef MHNET_NATIVE_TESTING
#include "mhnet_native_testing.h"
#endif

#if __has_feature(objc_arc)
#error "mhnet_native.mm must be compiled with -fno-objc-arc"
#endif

using mhnet_probe::Field;
using namespace mhnet;
using namespace mhnet::native;

namespace {

// Uses the existing asynchronous probe directly, never its sampling buckets.
void registration_log(const mhnet::RegistrationObservation& o) noexcept {
    auto mac=[](const mhnet::MacAddress& a) { unsigned long long v=0; for(auto b:a)v=(v<<8)|b; return static_cast<long long>(v); };
    const bool core=std::strcmp(o.stage,"registration.transport_read")==0 ||
        std::strcmp(o.stage,"registration.transport_admit")==0 || std::strcmp(o.stage,"registration.codec")==0 ||
        std::strcmp(o.stage,"registration.recipient_rejected")==0 || std::strcmp(o.stage,"registration.recipient_accepted")==0;
    const char* generation_key=core?"core_gen":"native_gen";
    const mhnet_probe::Field f[]={{generation_key,static_cast<long long>(o.generation)},
        {"inc",static_cast<long long>(o.incarnation)},{"op",static_cast<long long>(o.operation)},
        {"epoch",static_cast<long long>(o.epoch)},{"revision",static_cast<long long>(o.revision)},
        {"peer",mac(o.peer)},{"dest",mac(o.destination)},{"key",o.key},
        {"offset",static_cast<long long>(o.offset)},{"bytes",static_cast<long long>(o.bytes)},
        {"status",o.status},{"errno",o.error}};
    mhnet_probe::post(o.stage,f);
    const mhnet_probe::Field ports[]={{generation_key,static_cast<long long>(o.generation)},
        {"op",static_cast<long long>(o.operation)},{"key",o.key},{"peer",mac(o.peer)},
        {"source_port",o.source_port},{"destination_port",o.destination_port},{"wire_seq",o.sequence}};
    mhnet_probe::post("registration.ports",ports,o.stage);
}
[[maybe_unused]] const bool registration_logging=[] {
    mhnet::registration_observer.store(registration_log); return true;
}();
constexpr const char* kVersion = "public-membership-diagnostic-8";
constexpr const char* kExpectedBundleId = "local.fupatch.mhfu.mhnet";   // Compared only; never logged.

// Diagnostic channels (rate limiting and call summaries); at most mhnet_probe::kChannels.
enum Channel : unsigned {
    cAuthenticatePlayer, cAuthenticated, cIsAuthenticatePlayer, cLocalPlayerDidChange, cInert,
    cSetPlayerGroup, cSetMatchProc, cSetMatchOnline, cMatchOnline, cUpdate, cIsFirstMatchMaking,
    cSetFirstMatchMakingFlg, cInitMatchMaking, cGameKitCallback, cDeletePlayer, cDeleteAll,
    cGetMatchPlayers, cMatchingFlg, cUdpOpen, cUdpClose, cSend, cReceive, cMatchEnd, cMatchCancel,
    cSetForceDisconnect, cTcp, cMonitorAdapter, cMonitorOwner, cMonitorStats, cMonitorRefusals, cMonitorStartFailure, cProbe,
    cChannelCount
};
static_assert(cChannelCount <= mhnet_probe::kChannels, "too many channels");

// ------------------------------------------------------------------------------- runtime
class SteadyClock final : public Clock {
public:
    std::uint64_t now_ms() noexcept override {
        return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
    }
};

struct Runtime;
// Configuration source used by the Adapter's single-flight mode decision. Accepting the
// configuration also brings the backend owner up; if the owner cannot be created or started the
// configuration is refused (pass-through), so MHNet is never partially active.
class Bootstrap final : public ConfigSource {
public:
    Runtime* runtime{};
    ConfigStatus load(NativeConfig& out) override;
};

// ------------------------------------------------------------------------------- lobby (4C.3B)
// Opt-in raw capture of outbound native lobby datagrams (dry run). Payloads contain the hunter's
// name, persistent save ID and other character data: local only (app Documents/MHNetCapture),
// never logged, exclusive create, no file-count or size limit (standing requirement). Written only
// on the owner thread (from the lobby tap).
#ifdef MHNET_NATIVE_TESTING
// Stage 4C.3B.1 (review L2/L5) host-test fault injection for capture storage. Empty functions
// select the real syscalls. `write` may return a short count (a partial write; write_all retries,
// and a later failure leaves a partial record) or -1. `ftruncate` failing simulates a truncation
// that cannot be completed.
struct CaptureInject {
    std::function<ssize_t(int, const void*, std::size_t)> write;
    std::function<int(int, off_t)> ftruncate;
};
CaptureInject g_capture_inject;
#endif
class LobbyCapture {
public:
    bool enabled{};
    std::string directory;
    std::uint64_t written{}, records{}, dropped{};
    bool failed{}, limit_logged{};
    ~LobbyCapture() { if (fd_ >= 0) ::close(fd_); }
    void write(const LobbyTranslation& t, std::uint64_t now_ms) noexcept {
        if (!enabled || failed) return;
        if (fd_ < 0 && !open_file()) { failed = true; mhnet_probe::post("lobby.capture", "unavailable"); return; }
        // Record (little-endian): u32 size, u64 ms, u64 generation, u64 sequence, u16 key, u8 kind
        // (1 = native outbound), u8 status, u32 native size, u32 psp size, native bytes, psp bytes.
        // A reader must stop at the first record whose size exceeds the remaining bytes: after a
        // write failure the file is cut back to the last complete record, but if that truncation
        // itself fails (logged), the file can end with an incomplete final record.
        const std::uint64_t size = 40 + t.native_size + t.psp_size;
        std::uint8_t h[40] = {};
        put(h, 0, static_cast<std::uint32_t>(size)); put64(h, 4, now_ms); put64(h, 12, t.generation); put64(h, 20, t.sequence);
        h[28] = static_cast<std::uint8_t>(t.key & 0xFF); h[29] = static_cast<std::uint8_t>(t.key >> 8);
        h[30] = 1; h[31] = static_cast<std::uint8_t>(t.status);
        put(h, 32, static_cast<std::uint32_t>(t.native_size)); put(h, 36, static_cast<std::uint32_t>(t.psp_size));
        if (!write_all(h, sizeof h) || !write_all(t.native, t.native_size) || !write_all(t.psp, t.psp_size)) {
            failed = true; mhnet_probe::post("lobby.capture", "write failed");
            // Stage 4C.3B.1 (review L2): cut the file back to the last complete record boundary
            // (`written` advances only after a full record). If the truncation also fails, the
            // failure is logged and capture stays disabled; the file then ends with a partial
            // record, which readers must tolerate.
            if (!truncate_to(written)) mhnet_probe::post("lobby.capture", "truncate failed");
            return;
        }
        written += size; ++records;
    }
private:
    int fd_ = -1;
    static void put(std::uint8_t* p, int at, std::uint32_t v) { for (int i = 0; i < 4; ++i) p[at + i] = static_cast<std::uint8_t>(v >> (8 * i)); }
    static void put64(std::uint8_t* p, int at, std::uint64_t v) { for (int i = 0; i < 8; ++i) p[at + i] = static_cast<std::uint8_t>(v >> (8 * i)); }
    bool write_all(const std::uint8_t* p, std::size_t n) noexcept {
        while (n) {
#ifdef MHNET_NATIVE_TESTING
            const ssize_t w = g_capture_inject.write ? g_capture_inject.write(fd_, p, n) : ::write(fd_, p, n);
#else
            const ssize_t w = ::write(fd_, p, n);
#endif
            if (w <= 0) { if (w < 0 && errno == EINTR) continue; return false; }
            p += w; n -= static_cast<std::size_t>(w);
        }
        return true;
    }
    bool truncate_to(std::uint64_t size) noexcept {
        if (fd_ < 0) return true;
#ifdef MHNET_NATIVE_TESTING
        if (g_capture_inject.ftruncate) return g_capture_inject.ftruncate(fd_, static_cast<off_t>(size)) == 0;
#endif
        return ::ftruncate(fd_, static_cast<off_t>(size)) == 0;
    }
    bool open_file() noexcept {
        if (directory.empty()) return false;
        // Existing captures are never deleted or rewritten and there is no file-count or size limit
        // (standing requirement). mkdir is create-only; new directories 0700, new files 0600.
        ::mkdir(directory.c_str(), 0700);
        char stamp[32]; const std::time_t now = std::time(nullptr); std::tm tm{}; gmtime_r(&now, &tm);
        std::strftime(stamp, sizeof stamp, "%Y%m%dT%H%M%SZ", &tm);
        const std::string path = directory + "/mhnet-lobby-" + stamp + "-" + std::to_string(getpid()) + ".cap";
        fd_ = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        if (fd_ < 0) return false;
        const std::uint8_t header[16] = {'M','H','N','L','C','A','P','1', 1,0,0,0, 0,0,0,0};
        if (!write_all(header, sizeof header)) {
            if (!truncate_to(0)) mhnet_probe::post("lobby.capture", "truncate failed");
            ::close(fd_); fd_ = -1; return false;
        }
        written = sizeof header;
        mhnet_probe::post("lobby.capture", "opened (contains hunter data; local only)");
        return true;
    }
};

// One asynchronous job owns the completed immutable record and its file. Runtime is intentionally
// process-lifetime; no networking stop/settlement waits for this writer. Termination may leave an
// incomplete file, which the bounded decoder rejects. No automatic retries/deletion/rearming.
class FidelityWriter {
public:
    ReceiveFidelity capture;
    explicit FidelityWriter(std::string directory) : directory_(std::move(directory)),
        queue_(dispatch_queue_create("local.mhnet.receive-fidelity", DISPATCH_QUEUE_SERIAL)) {
        if (!queue_) capture.state.store(FidelityState::inconclusive);
    }
    void publish() noexcept {
        auto expected = FidelityState::complete;
        if (capture.state.compare_exchange_strong(expected, FidelityState::writing, std::memory_order_acq_rel))
            dispatch_async_f(queue_, this, &FidelityWriter::run);
    }
#ifdef MHNET_NATIVE_TESTING
    std::function<ssize_t(int, const void*, std::size_t)> test_write;
    std::function<void()> before_write;
#endif
private:
    std::string directory_;
    dispatch_queue_t queue_;
    static void run(void* object) { static_cast<FidelityWriter*>(object)->write(); }
    void write() noexcept {
#ifdef MHNET_NATIVE_TESTING
        if (before_write) before_write();
#endif
        const bool ok = write_file();
        capture.state.store(ok ? FidelityState::written : FidelityState::write_failed, std::memory_order_release);
        mhnet_probe::post("lobby.fidelity", ok ? "complete; private binary evidence" : "write failed; evidence inconclusive");
    }
    bool write_file() noexcept {
        // No C++ allocations on the writer or caller paths. Names and encoded bytes are bounded.
        if (directory_.empty() || (::mkdir(directory_.c_str(),0700)!=0 && errno!=EEXIST)) return false;
        // No file-count limit (standing requirement); exclusive create never overwrites.
        std::array<std::uint8_t,kFidelityFileLimit> bytes{}; std::size_t size=0;
        if (!encode_fidelity(capture.record,bytes.data(),bytes.size(),size)) return false;
        char stamp[32], path[1024]; const std::time_t now=std::time(nullptr); std::tm tm{};
        if (!gmtime_r(&now,&tm) || !std::strftime(stamp,sizeof stamp,"%Y%m%dT%H%M%SZ",&tm)) return false;
        const int n=std::snprintf(path,sizeof path,"%s/mhnet-rxfidelity-%s-%d.bin",directory_.c_str(),stamp,getpid());
        if (n<0 || static_cast<std::size_t>(n)>=sizeof path) return false;
        const int fd=::open(path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600); if (fd<0) return false;
        std::size_t done=0; bool ok=true; unsigned attempts=0;
        while (done<size) {
            if (++attempts>64) { ok=false; break; }
#ifdef MHNET_NATIVE_TESTING
            const ssize_t nwrite=test_write ? test_write(fd,bytes.data()+done,size-done) : ::write(fd,bytes.data()+done,size-done);
#else
            const ssize_t nwrite=::write(fd,bytes.data()+done,size-done);
#endif
            if (nwrite<0 && errno==EINTR) continue;
            if (nwrite<=0 || static_cast<std::size_t>(nwrite)>size-done) { ok=false; break; }
            done+=static_cast<std::size_t>(nwrite);
        }
        if (!ok) (void)::ftruncate(fd,0); // Even if truncation fails, an incomplete file is never success.
        const int closed=::close(fd); // Exactly once; an ambiguous close is not retried.
        return ok && closed==0;
    }
};

class SendFidelityWriter {
public:
    SendFidelity capture;
    explicit SendFidelityWriter(std::string directory) : directory_(std::move(directory)),
        queue_(dispatch_queue_create("local.mhnet.send-fidelity", DISPATCH_QUEUE_SERIAL)) {
        if (!queue_) capture.state.store(FidelityState::inconclusive);
    }
    void publish() noexcept {
        if(capture.state.load(std::memory_order_acquire)==FidelityState::inconclusive && !inconclusive_reported_.exchange(true))
            mhnet_probe::post("lobby.send_fidelity", "inconclusive; no replacement candidate");
        auto expected = FidelityState::complete;
        if (capture.state.compare_exchange_strong(expected, FidelityState::writing, std::memory_order_acq_rel))
            dispatch_async_f(queue_, this, &SendFidelityWriter::run);
    }
#ifdef MHNET_NATIVE_TESTING
    std::function<ssize_t(int, const void*, std::size_t)> test_write;
    std::function<void()> before_write;
#endif
private:
    std::atomic<bool> inconclusive_reported_{false};
    std::string directory_;
    dispatch_queue_t queue_;
    static void run(void* object) { static_cast<SendFidelityWriter*>(object)->write(); }
    void write() noexcept {
#ifdef MHNET_NATIVE_TESTING
        if (before_write) before_write();
#endif
        const bool ok = write_file();
        capture.state.store(ok ? FidelityState::written : FidelityState::write_failed, std::memory_order_release);
        mhnet_probe::post("lobby.send_fidelity", ok ? "complete; private binary evidence" : "write failed; evidence inconclusive");
    }
    bool write_file() noexcept {
        // No C++ allocations on the writer or caller paths. Names and encoded bytes are bounded.
        if (directory_.empty() || (::mkdir(directory_.c_str(),0700)!=0 && errno!=EEXIST)) return false;
        // No file-count limit (standing requirement); exclusive create never overwrites.
        std::array<std::uint8_t,kFidelityFileLimit> bytes{}; std::size_t size=0;
        if (!encode_send_fidelity(capture.record,bytes.data(),bytes.size(),size)) return false;
        char stamp[32], path[1024]; const std::time_t now=std::time(nullptr); std::tm tm{};
        if (!gmtime_r(&now,&tm) || !std::strftime(stamp,sizeof stamp,"%Y%m%dT%H%M%SZ",&tm)) return false;
        const int n=std::snprintf(path,sizeof path,"%s/mhnet-txfidelity-%s-%d.bin",directory_.c_str(),stamp,getpid());
        if (n<0 || static_cast<std::size_t>(n)>=sizeof path) return false;
        const int fd=::open(path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600); if (fd<0) return false;
        std::size_t done=0; bool ok=true; unsigned attempts=0;
        while (done<size) {
            if (++attempts>64) { ok=false; break; }
#ifdef MHNET_NATIVE_TESTING
            const ssize_t nwrite=test_write ? test_write(fd,bytes.data()+done,size-done) : ::write(fd,bytes.data()+done,size-done);
#else
            const ssize_t nwrite=::write(fd,bytes.data()+done,size-done);
#endif
            if (nwrite<0 && errno==EINTR) continue;
            if (nwrite<=0 || static_cast<std::size_t>(nwrite)>size-done) { ok=false; break; }
            done+=static_cast<std::size_t>(nwrite);
        }
        if (!ok) (void)::ftruncate(fd,0); // Even if truncation fails, an incomplete file is never success.
        const int closed=::close(fd); // Exactly once; an ambiguous close is not retried.
        return ok && closed==0;
    }
};

// Game-thread send-hook counters (atomics; read by the monitor).
struct LobbyHookStats {
    std::atomic<unsigned long long> accepted{0}, unmatched{0}, malformed{0}, unsupported_type{0}, unsupported_port{0};
    std::atomic<unsigned long long> bad_destination{0}, full{0}, closed{0}, too_large{0};
};

// Owner-thread tap: metadata log (values only, rate-limited) and optional capture.
class NativeLobbyTap final : public LobbyTap {
public:
    LobbyCapture capture;
    Clock* clock{};
#ifdef MHNET_NATIVE_TESTING
    std::function<void()> test_hook;               // Host tests: runs first, on the owner thread.
#endif
    void outbound(const LobbyTranslation& t) noexcept override {
#ifdef MHNET_NATIVE_TESTING
        if (test_hook) test_hook();
#endif
        if (mhnet::registration_key(t.key) || (t.key >> 8) == 0x66 || (t.key >> 8) == 0x67 || mhnet_probe::allow(cSend)) {
            const Field f[] = {{"gen", static_cast<long long>(t.generation)}, {"seq", static_cast<long long>(t.sequence)},
                               {"key", t.key}, {"records", static_cast<long long>(t.records)},
                               {"in", static_cast<long long>(t.native_size)}, {"out", static_cast<long long>(t.psp_size)},
                               {"status", static_cast<long long>(t.status)}, {"bcast", t.broadcast ? 1 : 0}};
            mhnet_probe::post("lobby.out", f, t.status == Status::ok ? "translated" : "rejected");
        }
        if (t.native) for (std::size_t off = 4; off + 4 <= t.native_size;) {
            const auto* b = t.native + off;
            const unsigned length = (static_cast<unsigned>(b[0]) << 8) | b[1];
            const unsigned key = (static_cast<unsigned>(b[2]) << 8) | b[3];
            if ((key >> 8) == 0x66 || (key >> 8) == 0x67) {
                const Field f[] = {{"gen", static_cast<long long>(t.generation)}, {"seq", static_cast<long long>(t.sequence)},
                    {"key", key}, {"bytes", length}, {"offset", static_cast<long long>(off)}, {"status", static_cast<long long>(t.status)}};
                mhnet_probe::post("questboard.out", f, "translation observation; not delivery confirmation");
            }
            if (length < 4 || length > t.native_size - off) break;
            off += length;
        }
        capture.write(t, clock ? clock->now_ms() : 0);
    }
};

// Process-lifetime state. Allocated once and never destroyed: the owner thread, the hooks and
// lifecycle observers may reference it until the process exits. Member order guarantees that
// everything the Adapter and owner borrow is constructed first.
struct Runtime {
    std::string config_path;
    std::string bundled_server_list_path;   // I1: <app bundle>/mhnet-official-servers.json, if present.
    Clock* clock{};
    OwnerEnvironment environment{};
    OwnerOptions owner_options{};
    OwnerThreadOptions thread_options{};
    bool fail_owner_start{};                       // Host tests only.
    std::function<void()> before_owner_start;      // Host tests only: runs inside the lifecycle lock.
    Bootstrap bootstrap;
    Adapter adapter;
    // Lifecycle lock: serializes owner creation, start and publication against permanent
    // shutdown. Never the Adapter's state lock; held across thread creation but never across a
    // socket operation or a worker join. Order: Adapter init mutex (during the configuration
    // load) -> lifecycle; shutdown takes only lifecycle (and the Adapter's short state lock).
    std::mutex lifecycle;
    std::atomic<OwnerThread*> owner{nullptr};      // Written once, under `lifecycle`.
    std::atomic<bool> shut_down{false};            // Written under `lifecycle`; never cleared.
    std::atomic<bool> mode_logged{false};
    // Stage 4C.2.4B opt-in local network permission diagnostic. `app_active` follows the UIKit
    // active/resign/background notifications (no UIKit linkage); it starts false.
    std::atomic<bool> app_active{false};
    mhnet_native::ProbeBackend* probe_backend{};             // Borrowed (tests) or owned_backend.
    std::unique_ptr<mhnet_native::NetworkFrameworkProbeBackend> owned_backend;
    std::unique_ptr<mhnet_native::LocalNetworkProbe> probe;   // Created once by init_probe().
    Runtime(std::string path, Clock& c) : config_path(std::move(path)), clock(&c), adapter(bootstrap, c) { bootstrap.runtime = this; }
    std::string probe_flag_path() const {
        const auto slash = config_path.rfind('/');
        return (slash == std::string::npos ? std::string(".") : config_path.substr(0, slash)) + "/lnprobe";
    }
    void init_probe(mhnet_native::ProbeOptions options = {});
    // Stage 4C.3C lobby receive. `lobby_mode` is the *effective* mode (this build: disabled,
    // dry_run or receive_only); queues and tap exist in dry_run and receive_only, created once
    // while the configuration is accepted. `lobby_rx` holds the native delivery statistics.
    std::atomic<int> lobby_mode{static_cast<int>(LobbyUdpMode::disabled)};
    std::unique_ptr<OutboundLobbyQueue> lobby_out;
    std::unique_ptr<InboundLobbyQueue> lobby_in;
    // Stage 4D.2C QuestNet gameplay: separate datagram queue (port 20001) and the Tcp* slots.
    std::atomic<bool> questnet{false};
    std::unique_ptr<OutboundLobbyQueue> gameplay_out;
    std::unique_ptr<NativeStreamSlots> streams;
    NativeLobbyTap lobby_tap;
    LobbyHookStats lobby_hooks;
    std::unique_ptr<SendFidelityWriter> send_fidelity_writer;
    std::unique_ptr<FidelityWriter> fidelity_writer; // Process-lifetime, including pending async work.
#ifdef MHNET_NATIVE_TESTING
    std::function<ssize_t(int, const void*, std::size_t)> send_fidelity_test_write;
    std::function<void()> send_fidelity_before_write;
    std::function<void(void*, int&, char*, unsigned short*)> fidelity_output_hook;
    std::function<ssize_t(int, const void*, std::size_t)> fidelity_test_write;
    std::function<void()> fidelity_before_write;
#endif
    NativeReceiveStats lobby_rx;                  // Written by the delivery hook (game threads).
    std::atomic<unsigned long long> lobby_rx_closed_flushed{0};   // UdpClose-to-zero queue discards.
    std::string capture_directory;
    // Stage 4C.3B.3: startup diagnostic capability, decided once by mhnet_native_initialize.
    // It says the log FILE was opened; it does not prove later storage writes succeed (those
    // failures are already counted, non-blocking drops in the writer). Experimental modes and
    // the lnprobe require it; the control plane does not.
    bool diagnostics_available{};
    int diagnostics_status{-1};                   // mhnet_probe::OpenStatus at the startup attempt.
};

// Values only: probe id, generation, Network framework enums, errno, durations. Never an address.
void post_probe_record(const mhnet_native::ProbeRecord& r) {
    using K = mhnet_native::ProbeRecord::Kind;
    const auto& o = r.observation;
    switch (r.kind) {
    case K::enabled: { const Field f[] = {{"value", r.flag ? 1 : 0}}; mhnet_probe::post("lnprobe.enabled", f); break; }
    case K::skip:
        if (mhnet_probe::allow(cProbe)) { const Field f[] = {{"gen", static_cast<long long>(r.generation)}}; mhnet_probe::post("lnprobe.skip", f, mhnet_native::probe_skip_name(r.skip)); }
        break;
    case K::start: {
        const Field f[] = {{"probe", static_cast<long long>(r.probe)}, {"gen", static_cast<long long>(r.generation)}, {"reason_api", r.flag ? 1 : 0}};
        mhnet_probe::post("lnprobe.start", f); break; }
    case K::trigger: {
        const Field f[] = {{"probe", static_cast<long long>(r.probe)}, {"errno", r.error}};
        mhnet_probe::post("lnprobe.trigger", f, "udp_connect"); break; }
    case K::state: {
        const Field f[] = {{"probe", static_cast<long long>(r.probe)}, {"state", o.state}, {"path", o.path_status},
                           {"reason", o.reason}, {"domain", o.error_domain}, {"code", o.error_code}};
        mhnet_probe::post("lnprobe.state", f, mhnet_native::nw_state_name(o.state)); break; }
    case K::end: {
        const Field f[] = {{"probe", static_cast<long long>(r.probe)}, {"gen", static_cast<long long>(r.generation)},
                           {"state", o.state}, {"path", o.path_status}, {"reason", o.reason}, {"domain", o.error_domain},
                           {"code", o.error_code}, {"ms", static_cast<long long>(r.elapsed_ms)}};
        mhnet_probe::post("lnprobe.end", f, mhnet_native::probe_outcome_name(r.outcome)); break; }
    }
}

void Runtime::init_probe(mhnet_native::ProbeOptions options) {
    if (probe) return;
    if (!probe_backend) { owned_backend.reset(new mhnet_native::NetworkFrameworkProbeBackend()); probe_backend = owned_backend.get(); }
    probe.reset(new mhnet_native::LocalNetworkProbe(*probe_backend, *clock, post_probe_record, options));
}

SteadyClock* g_steady = nullptr;                   // Leaked, process lifetime.
std::atomic<Runtime*> g_runtime{nullptr};

Runtime* runtime() noexcept { return g_runtime.load(std::memory_order_acquire); }

// Persistent per-installation virtual MAC (MHNetConfig/mhnet-mac): read when valid, otherwise
// generated once (random, locally administered, unicast) and stored with exclusive create. It never
// overwrites an existing file; an unreadable/invalid existing file refuses the configuration.
bool installation_mac(const std::string& config_path, MacAddress& out, bool& created) noexcept {
    created = false;
    const auto slash = config_path.rfind('/');
    const std::string path = (slash == std::string::npos ? std::string(".") : config_path.substr(0, slash)) + "/mhnet-mac";
    const auto read_existing = [&]() {
        char text[32]{}; const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC); if (fd < 0) return -1;
        const ssize_t n = ::read(fd, text, sizeof text - 1); ::close(fd);
        std::size_t len = n > 0 ? static_cast<std::size_t>(n) : 0;
        while (len && (text[len - 1] == '\n' || text[len - 1] == '\r' || text[len - 1] == ' ')) --len;
        return parse_virtual_mac(std::string_view(text, len), out) ? 1 : 0;
    };
    const int existing = read_existing();
    if (existing >= 0) return existing == 1;
    MacAddress m{};
    do { arc4random_buf(m.data(), m.size()); m[0] = static_cast<std::uint8_t>((m[0] & 0xFCU) | 0x02U); } while (!is_valid_unicast(m));
    char text[19];
    std::snprintf(text, sizeof text, "%02x:%02x:%02x:%02x:%02x:%02x\n", m[0], m[1], m[2], m[3], m[4], m[5]);
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) return errno == EEXIST && read_existing() == 1;          // Lost a race: use the stored one.
    const bool written = ::write(fd, text, 18) == 18 && ::fsync(fd) == 0; ::close(fd);
    if (!written) { ::unlink(path.c_str()); return false; }               // Only a stored MAC is used.
    out = m; created = true;
    return true;
}

ConfigStatus Bootstrap::load(NativeConfig& out) {
    ConfigStatus s = load_native_config(runtime->config_path.c_str(), out);
    bool mac_created = false;
    if (s == ConfigStatus::ok && out.mac_auto && !installation_mac(runtime->config_path, out.mac, mac_created)) s = ConfigStatus::invalid_mac;
    // I1 server profile: servers.json (selection + custom profiles) and the official-list cache sit
    // next to mhnet.json, separate from the game saves; a list bundled with the app is the fallback.
    // Read once with the configuration (process lifetime); every session copies the result at its
    // start, so a selection never changes during a session. No store = legacy LAN profile.
    int list_state = 0;   // Bit 0: cached list usable, bit 1: bundled list usable.
    if (s == ConfigStatus::ok) {
        const auto slash = runtime->config_path.rfind('/');
        const std::string dir = slash == std::string::npos ? std::string(".") : runtime->config_path.substr(0, slash);
        ProfileStore store; const ConfigStatus ss = load_profile_store((dir + "/servers.json").c_str(), store);
        OfficialServerList cached, bundled;
        // An unusable cache is ignored (the bundled list or a later refresh replaces it).
        if (load_ppsspp_server_list((dir + "/official-servers.json").c_str(), cached) == ConfigStatus::ok) list_state |= 1;
        if (!runtime->bundled_server_list_path.empty() &&
            load_ppsspp_server_list(runtime->bundled_server_list_path.c_str(), bundled) == ConfigStatus::ok) list_state |= 2;
        if (ss != ConfigStatus::ok && ss != ConfigStatus::missing) s = ss;   // A broken store refuses, never guesses.
        else s = apply_server_selection(out, ss == ConfigStatus::ok ? &store : nullptr,
                                        (list_state & 1) ? &cached : nullptr, (list_state & 2) ? &bundled : nullptr);
    }
    {
        // Only the acceptance result and the room selection; no address, MAC or nickname.
        const bool ok = s == ConfigStatus::ok;
        const Field f[] = {{"status", static_cast<long long>(s)}, {"hall", ok ? out.hall.hall : 0},
                           {"room", ok ? static_cast<long long>(out.hall.room.index) : -1},
                           {"peers", ok ? static_cast<long long>(out.lan.peer_count) : 0},
                           {"local_auto", ok && out.lan.local == Ipv4Address{} ? 1 : 0},
                           {"mac_auto", ok && out.mac_auto ? (mac_created ? 2 : 1) : 0},
                           // Profile kind, transport and offset only; never the host or a MAC.
                           {"profile", ok ? static_cast<long long>(out.profile.source) : -1},
                           {"transport", ok ? static_cast<long long>(out.profile.transport) : -1},
                           {"offset", ok ? static_cast<long long>(out.profile.port_offset) : -1},
                           {"lists", list_state}};
        mhnet_probe::post("config", f, config_status_name(s));
    }
    if (s != ConfigStatus::ok) return s;
    // Diagnostic initialization failure never changes configuration/effective transport mode.
    if (out.lobby_receive_fidelity && out.lobby_udp == LobbyUdpMode::receive_only && runtime->diagnostics_available) {
        try {
            runtime->fidelity_writer.reset(new FidelityWriter(runtime->capture_directory + "Fidelity"));
#ifdef MHNET_NATIVE_TESTING
            runtime->fidelity_writer->test_write = runtime->fidelity_test_write;
            runtime->fidelity_writer->before_write = runtime->fidelity_before_write;
#endif
        }
        catch (...) { mhnet_probe::post("lobby.fidelity", "initialization failed; inconclusive"); }
    }
    // Startup and publication are one step against permanent shutdown: a shutdown either
    // completes before (the owner is never created) or waits until the owner is published (and
    // then stops it). No owner can start after a completed shutdown.
    std::lock_guard<std::mutex> lifecycle(runtime->lifecycle);
    if (runtime->shut_down.load()) { mhnet_probe::post("backend.init_refused", "permanently shut down"); return ConfigStatus::io_error; }
    if (runtime->before_owner_start) runtime->before_owner_start();
    // Stage 4C.3D: all named modes are implemented; diagnostics never gate transport.
    {
        LobbyUdpMode effective = (out.lobby_udp == LobbyUdpMode::dry_run || out.lobby_udp == LobbyUdpMode::receive_only || out.lobby_udp == LobbyUdpMode::bidirectional)
                                     ? out.lobby_udp : LobbyUdpMode::disabled;
        if (effective != LobbyUdpMode::disabled) {
            try {
                runtime->lobby_out.reset(new OutboundLobbyQueue(32));
                runtime->lobby_in.reset(new InboundLobbyQueue(64));
            } catch (...) { runtime->lobby_out.reset(); runtime->lobby_in.reset(); effective = LobbyUdpMode::disabled; }
        }
        if (effective != LobbyUdpMode::disabled) {
            runtime->lobby_tap.clock = runtime->clock;
            runtime->lobby_tap.capture.enabled = out.lobby_capture;
            runtime->lobby_tap.capture.directory = runtime->capture_directory;
            runtime->environment.lobby_outbound = runtime->lobby_out.get();
            runtime->environment.lobby_inbound = runtime->lobby_in.get();
            runtime->environment.lobby_tap = &runtime->lobby_tap;
            // Stage 4C.3C: the owner learns the EFFECTIVE mode (receive_only creates the data
            // plane and the transmit-disabled bridge). udp_calls stays null: production uses
            // the POSIX PDP sockets; host tests inject the seam through the test environment.
            runtime->environment.lobby_mode = effective;
            if (effective == LobbyUdpMode::bidirectional && out.lobby_send_fidelity) {
                try {
                    runtime->send_fidelity_writer.reset(new SendFidelityWriter(runtime->capture_directory + "SendFidelity"));
                    runtime->send_fidelity_writer->capture.clock = runtime->clock;
                    mhnet_probe::post("lobby.send_fidelity", "enabled; one candidate; 30-second acquisition");
#ifdef MHNET_NATIVE_TESTING
                    runtime->send_fidelity_writer->test_write = runtime->send_fidelity_test_write;
                    runtime->send_fidelity_writer->before_write = runtime->send_fidelity_before_write;
#endif
                    runtime->environment.send_fidelity = &runtime->send_fidelity_writer->capture;
                } catch (...) { mhnet_probe::post("lobby.send_fidelity", "initialization failed; inconclusive"); }
            }
            if (effective == LobbyUdpMode::receive_only && runtime->fidelity_writer)
                runtime->environment.fidelity = &runtime->fidelity_writer->capture;
            if (effective == LobbyUdpMode::bidirectional && out.questnet) {
                try {
                    runtime->gameplay_out.reset(new OutboundLobbyQueue(32));
                    runtime->streams.reset(new NativeStreamSlots());
                    runtime->environment.questnet = true;
                    runtime->environment.gameplay_outbound = runtime->gameplay_out.get();
                    runtime->environment.streams = runtime->streams.get();
                    runtime->questnet.store(true);
                    mhnet_probe::post("questnet", "enabled; verified gameplay record subset, 2-4 hunters from the 0x6704 roster");
                } catch (...) { runtime->gameplay_out.reset(); runtime->streams.reset(); mhnet_probe::post("questnet", "initialization failed; disabled"); }
            }
        } else {
            runtime->environment.lobby_mode = LobbyUdpMode::disabled;
        }
        runtime->lobby_mode.store(static_cast<int>(effective));
        const Field f[] = {{"requested", static_cast<long long>(out.lobby_udp)}, {"effective", static_cast<long long>(effective)},
                           {"capture", effective != LobbyUdpMode::disabled && out.lobby_capture ? 1 : 0}};
        mhnet_probe::post("lobby_udp", f, lobby_udp_mode_name(effective));
    }
    std::unique_ptr<OwnerThread> thread;
    Status st = OwnerThread::create(runtime->adapter, *runtime->clock, runtime->environment, runtime->owner_options,
                                    runtime->thread_options, thread);
    if (st == Status::ok) st = runtime->fail_owner_start ? Status::resource_exhausted : thread->start();
    if (st != Status::ok) {
        // `thread` (never started) is destroyed here: nothing was connected. The adapter stays
        // attached to no running owner and the mode becomes pass-through.
        runtime->lobby_mode.store(static_cast<int>(LobbyUdpMode::disabled));
        runtime->environment.lobby_outbound = nullptr; runtime->environment.lobby_inbound = nullptr; runtime->environment.lobby_tap = nullptr;
        const Field f[] = {{"status", static_cast<long long>(st)}};
        mhnet_probe::post("backend.init_failed", f, "configuration refused; original behaviour");
        return ConfigStatus::io_error;
    }
    runtime->owner.store(thread.release(), std::memory_order_release);   // Process lifetime.
    mhnet_probe::post("backend.owner_started");
    mhnet_hunter::configure(out.hunter_diagnostic && runtime->diagnostics_available &&
        runtime->lobby_mode.load() == static_cast<int>(LobbyUdpMode::bidirectional),
        (runtime->capture_directory + "Hunter").c_str(),
        [](void* context,HunterRecord& record) noexcept {static_cast<Adapter*>(context)->observe_presence(record);}, &runtime->adapter);
    // Stage 4C.2.4B: operator opt-in for the local network diagnostic, decided once (file
    // presence). Stage 4C.3B.3: the probe's evidence is log-only, so it also requires
    // diagnostics; without them the marker is ignored.
    if (runtime->probe) runtime->probe->set_enabled(runtime->diagnostics_available && ::access(runtime->probe_flag_path().c_str(), F_OK) == 0);
    return ConfigStatus::ok;
}

// MHNet adapter for this call, or nullptr when the original must run (no runtime, undecided,
// pass-through). forward_to_original() waits for an in-flight decision: never a temporary
// pass-through while the first authenticatePlayer is loading the configuration.
Adapter* mhnet_mode() noexcept {
    Runtime* r = runtime();
    if (!r) return nullptr;
    return r->adapter.forward_to_original() ? nullptr : &r->adapter;
}

void wake_owner() noexcept {
    Runtime* r = runtime();
    if (!r) return;
    if (OwnerThread* o = r->owner.load(std::memory_order_acquire)) o->wake();
}

// Both facades restore their incoming LR and tail-branch to objc_msgSend in the exact
// target. Inspect only immutable dyld metadata; never walk the stack or infer a caller by name.
template <typename Check> bool presence_target_call(const void* address, Check check) noexcept {
    struct Target {std::uintptr_t base{};std::array<std::uint8_t,16> uuid{};};
    static const Target target=[] {
        Target t{};const auto* h=_dyld_get_image_header(0);
        if (!h || h->magic!=MH_MAGIC_64 || h->cputype!=CPU_TYPE_ARM64) return t;
        const auto* mh=reinterpret_cast<const mach_header_64*>(h);
        if (mh->sizeofcmds>65536 || mh->ncmds>256) return t;
        const auto* p=reinterpret_cast<const std::uint8_t*>(mh+1);const auto* end=p+mh->sizeofcmds;
        for (unsigned i=0;i<mh->ncmds;++i) {
            if (end-p<8) return Target{};
            const auto* c=reinterpret_cast<const load_command*>(p);
            if (c->cmdsize<8 || c->cmdsize>static_cast<std::size_t>(end-p)) return Target{};
            if (c->cmd==LC_UUID && c->cmdsize==sizeof(uuid_command)) {
                const auto* u=reinterpret_cast<const uuid_command*>(p);std::copy_n(u->uuid,16,t.uuid.begin());
                t.base=reinterpret_cast<std::uintptr_t>(h);
            }
            p+=c->cmdsize;
        }
        return t;
    }();
    return check(target.uuid,target.base,reinterpret_cast<std::uintptr_t>(address));
}
bool presence_caller(const void* address, PresenceCall call) noexcept {
    return presence_target_call(address,[call](const std::array<std::uint8_t,16>& uuid,std::uintptr_t base,std::uintptr_t a){return native_presence_callsite(uuid,base,a,call);});
}

DeleteCaller delete_caller(const void* address) noexcept {
    for (auto c:{DeleteCaller::quest_status,DeleteCaller::hall_timeout,DeleteCaller::quest_loop})
        if (presence_target_call(address,[c](const std::array<std::uint8_t,16>& uuid,std::uintptr_t base,std::uintptr_t a){return native_delete_callsite(uuid,base,a,c);})) return c;
    return DeleteCaller::unknown;
}

PresenceTick game_presence_tick() noexcept {
    struct Memory final:HunterMemory {
        bool read(std::uint64_t a,void* out,std::size_t n) noexcept override {
            if(a<4096||a>UINT64_MAX-n||n>16)return false;
            vm_size_t size=0;
            return vm_read_overwrite(mach_task_self(),static_cast<vm_address_t>(a),static_cast<vm_size_t>(n),
                reinterpret_cast<vm_address_t>(out),&size)==KERN_SUCCESS&&size==n;
        }
    } memory;
    const auto base=reinterpret_cast<std::uintptr_t>(_dyld_get_image_header(0));
    return base>=0x100000000ULL?native_presence_tick(memory,base-0x100000000ULL):PresenceTick{};
}

// Stage 4D.2F hall-return diagnostic: change-only snapshot of the lobby re-entry state (read only,
// update thread). Only on the UUID-verified executable; all reads go through vm_read_overwrite.
// The accepted MHNet executable (LC_UUID CCC8302E-...), the same on the iPad and iPhone builds: only
// there are the fixed game addresses below valid.
bool expected_executable() noexcept {
    static const bool expected=[] {
        const auto* h=_dyld_get_image_header(0);
        if (!h || h->magic!=MH_MAGIC_64 || h->cputype!=CPU_TYPE_ARM64) return false;
        const auto* mh=reinterpret_cast<const mach_header_64*>(h);
        if (mh->sizeofcmds>65536 || mh->ncmds>256) return false;
        constexpr std::uint8_t want[16]={0xcc,0xc8,0x30,0x2e,0x3f,0xac,0x5c,0x3f,0xa2,0xbe,0xe2,0x3d,0xd4,0xed,0x32,0x4a};
        const auto* p=reinterpret_cast<const std::uint8_t*>(mh+1);const auto* end=p+mh->sizeofcmds;
        for (unsigned i=0;i<mh->ncmds;++i) {
            if (end-p<8) return false;
            const auto* c=reinterpret_cast<const load_command*>(p);
            if (c->cmdsize<8 || c->cmdsize>static_cast<std::size_t>(end-p)) return false;
            if (c->cmd==LC_UUID && c->cmdsize==sizeof(uuid_command)) return std::memcmp(reinterpret_cast<const uuid_command*>(p)->uuid,want,16)==0;
            p+=c->cmdsize;
        }
        return false;
    }();
    return expected;
}

void hall_state_poll() noexcept {
    if (!expected_executable()) return;
    struct Memory final:HunterMemory {
        bool read(std::uint64_t a,void* out,std::size_t n) noexcept override {
            if(a<4096||a>UINT64_MAX-n||n>16)return false;
            vm_size_t size=0;
            return vm_read_overwrite(mach_task_self(),static_cast<vm_address_t>(a),static_cast<vm_size_t>(n),
                reinterpret_cast<vm_address_t>(out),&size)==KERN_SUCCESS&&size==n;
        }
    } memory;
    static HallState last{};
    static bool have=false;
    const auto base=reinterpret_cast<std::uintptr_t>(_dyld_get_image_header(0));
    if (base<0x100000000ULL) return;
    const HallState now=native_hall_state(memory,base-0x100000000ULL);
    if (have && same_hall_state(now,last)) return;
    last=now; have=true;
    char text[160]; std::size_t at=0;
    auto alias=[&](char tag,const std::array<NativePeerAlias,4>& list){
        at+=static_cast<std::size_t>(std::snprintf(text+at,sizeof text-at,"%c=",tag));
        for (const auto& a:list) {
            char id[13]{}; std::memcpy(id,a.data(),12);
            for (char& ch:id) if (ch && !std::isxdigit(static_cast<unsigned char>(ch))) ch='?';
            at+=static_cast<std::size_t>(std::snprintf(text+at,sizeof text-at,"%s,",id[0]?id:"-"));
            if (at>=sizeof text) { at=sizeof text-1; break; }
        }
    };
    alias('T',now.table); if (at<sizeof text-2) alias('P',now.platform);
    const Field f[]={{"valid",now.valid},{"room",now.room_state},{"status",now.status},{"lb_scene",now.lb_scene},
                     {"quest_index",now.quest_index},{"platform_count",static_cast<long long>(now.platform_count)}};
    mhnet_probe::post("hall.state", f,text);
}

// ------------------------------------------------------------------------------- diagnostics
constexpr int kUnset = 0x7fffffff;
struct StateTrack { std::atomic<int> recorded{kUnset}; std::atomic<bool> gap{false}; };
StateTrack g_update, g_first, g_proc, g_force, g_auth;

void note_change(StateTrack& t, int value, const char* name, unsigned channel) {
    int previous = t.recorded.load();
    if (previous == value) return;
    if (!mhnet_probe::allow(channel)) { t.gap.store(true); return; }
    if (!t.recorded.compare_exchange_strong(previous, value)) return;
    const bool gap = t.gap.exchange(false);
    const Field f[] = {{"value", value}, {"previous", previous == kUnset ? -1 : previous}};
    mhnet_probe::post(name, f, previous == kUnset ? "first" : (gap ? "gap" : nullptr));
}
void post_value(const char* name, const char* key, long long value) { const Field f[] = {{key, value}}; mhnet_probe::post(name, f); }

// Change-only monitor of adapter and owner state. Runs on hook threads (try-lock: a concurrent
// caller skips), reads only snapshots: the adapter's getters (each its short lock) and the owner
// thread's published view. A rate-limited record is retried on the next call.
// Stage 4C.3C helper forward declarations (defined with the lobby hooks, below).
bool lobby_receive_mode(Runtime* r) noexcept;
bool lobby_outbound_active(Runtime* r) noexcept;

struct Monitor {
    long long attempt = -1, gen = -1, roster = -1, matching = -1, outstanding = -1;
    long long phase = -1, active = -1, pending = -1, uncertain = -1, joined = -1, rejected = -1, blocked = -1;
    long long started = -1, withdrawn = -1, refused = -1, joined_sent = -1, roster_sent = -1;
    long long refused_blocked = -1, refused_busy = -1, refused_create = -1, refused_start = -1;
    unsigned long long start_records = 0;
    long long quest_participants = -1;
    long long graceful = -1, forced = -1, closes = -1, uncertain_closes = -1, terminal = -1, lost = -1, unknown = -1;
    std::array<long long,7> presence_state{};bool presence_recorded{};
    std::array<long long,4> vector_state{};bool vector_recorded{};
    std::array<long long,10> relay_state{};bool relay_recorded{};
    std::array<long long,7> relay_data_state{};bool relay_data_recorded{};
    std::array<long long,10> relay_io_state{}; bool relay_io_recorded{};
    std::array<long long,10> relay_links_state{}; bool relay_links_recorded{};
    std::array<long long,12> gameplay_state{}; bool gameplay_recorded{};
    std::array<long long,10> server_state{}; bool server_recorded{};
    std::array<long long,11> resolve_state{};bool resolve_recorded{};
    std::array<long long, 9> lobby_send_state{};
    std::array<long long, 8> lobby_owner_state{};
    std::array<long long, 10> lobby_receive_state{};
    bool lobby_send_recorded{}, lobby_owner_recorded{}, lobby_receive_recorded{};
    std::array<long long, 10> tx_policy_state{}; bool tx_policy_recorded{};
    std::array<long long, 12> stream_state{}; std::array<long long, 12> stream_end_state{};   // Stage 4E.4.
    bool stream_recorded{}, stream_end_recorded{};
    std::array<long long, 8> tx_io_state{}, tx_bridge_state{}, tx_outcome_state{}, tx_queue_state{};
    bool tx_io_recorded{}, tx_bridge_recorded{}, tx_outcome_recorded{}, tx_queue_recorded{};
    std::array<long long, 8> card_flow_state{}, card_fault_state{}; bool card_flow_recorded{}, card_fault_recorded{};
    std::array<unsigned long long, 12> barrier_state{}; bool barrier_recorded{};
};
// Compare exactly the emitted fields. This is change detection, not a transaction
// across separately sampled operational metrics. Cache only after the existing rate gate.
template <std::size_t N>
bool lobby_changed(std::array<long long, N>& previous, bool& recorded, const Field (&fields)[N]) {
    std::array<long long, N> current{};
    for (std::size_t i = 0; i < N; ++i) current[i] = fields[i].value;
    if ((recorded && current == previous) || !mhnet_probe::allow(cMonitorStats)) return false;
    previous = current; recorded = true; return true;
}
std::mutex g_monitor_mutex;
Monitor g_monitor;

void monitor() noexcept {
    if (Runtime* r=runtime(); r && r->send_fidelity_writer) r->send_fidelity_writer->publish();
    Runtime* r = runtime();
    if (!r || r->adapter.mode() != BackendMode::mhnet) return;
    std::unique_lock<std::mutex> lock(g_monitor_mutex, std::try_to_lock);
    if (!lock.owns_lock()) return;
    Monitor& m = g_monitor;
    Adapter& a = r->adapter;
    const long long attempt = static_cast<long long>(a.attempt_state()), gen = static_cast<long long>(a.generation());
    const long long roster = a.roster_count(), matching = a.matching_flg() ? 1 : 0, outstanding = static_cast<long long>(a.outstanding());
    if ((attempt != m.attempt || gen != m.gen || roster != m.roster || matching != m.matching || outstanding != m.outstanding) &&
        mhnet_probe::allow(cMonitorAdapter)) {
        const Field f[] = {{"attempt", attempt}, {"gen", gen}, {"roster", roster}, {"matching", matching},
                           {"first", a.is_first_match_making()}, {"outstanding", outstanding},
                           {"identity_preserved", static_cast<long long>(a.stats().identity_preserved)}};
        mhnet_probe::post("adapter", f);
        m.attempt = attempt; m.gen = gen; m.roster = roster; m.matching = matching; m.outstanding = outstanding;
    }
    const auto ps=a.stats();
    // Phase 2: game deletions per original caller that left a PRO member listed, honored hall
    // departures, and deletions of peers that were not listed (already removed by PRO).
    const auto& kept=ps.deletes_kept;
    const Field presence[]={{"refreshes",static_cast<long long>(ps.presence_refreshes)},
        {"kept_quest_status",static_cast<long long>(kept[static_cast<std::size_t>(DeleteCaller::quest_status)])},
        {"kept_hall_timeout",static_cast<long long>(kept[static_cast<std::size_t>(DeleteCaller::hall_timeout)])},
        {"kept_quest_loop",static_cast<long long>(kept[static_cast<std::size_t>(DeleteCaller::quest_loop)])},
        {"kept_unknown",static_cast<long long>(kept[static_cast<std::size_t>(DeleteCaller::unknown)])},
        {"honored",static_cast<long long>(ps.deletes_honored)}, {"not_listed",static_cast<long long>(ps.deletes_not_listed)}};
    const bool deletions=ps.deletes_honored || ps.deletes_not_listed || kept[0] || kept[1] || kept[2] || kept[3];
    if ((r->lobby_mode.load()==static_cast<int>(LobbyUdpMode::bidirectional) || ps.presence_refreshes || deletions) &&
        lobby_changed(m.presence_state,m.presence_recorded,presence)) mhnet_probe::post("lobby.presence", presence);
    OwnerThread* o = r->owner.load(std::memory_order_acquire);
    if (!o) return;
    const OwnerView v = o->view();
    const OwnerStats s = o->stats();
    const long long phase = static_cast<long long>(v.phase), active = static_cast<long long>(v.active_generation);
    const long long pending = static_cast<long long>(v.pending_generation), uncertain = static_cast<long long>(v.uncertain_generation);
    const long long joined = v.health.backend_joined ? 1 : 0, rejected = static_cast<long long>(v.health.rejected_peers + s.rejected_peers);
    const long long blocked = (v.uncertain_generation ? 1 : 0) | (v.inherited_unretired ? 2 : 0) | (v.unknown_generation ? 4 : 0);
    if ((phase != m.phase || active != m.active || pending != m.pending || uncertain != m.uncertain || joined != m.joined ||
         rejected != m.rejected || blocked != m.blocked) && mhnet_probe::allow(cMonitorOwner)) {
        const Field f[] = {{"phase", phase}, {"active", active}, {"pending", pending}, {"uncertain", uncertain},
                           {"pro_joined", joined}, {"rejected_peers", rejected}, {"blocked", blocked}};
        mhnet_probe::post("owner", f);
        m.phase = phase; m.active = active; m.pending = pending; m.uncertain = uncertain; m.joined = joined; m.rejected = rejected; m.blocked = blocked;
    }
    const long long started = static_cast<long long>(s.joins_started);
    const long long withdrawn = static_cast<long long>(s.joins_not_wanted + s.joins_withdrawn_at_start);
    const long long refused = static_cast<long long>(s.joins_refused_blocked + s.joins_refused_busy + s.create_failures + s.start_failures);
    const long long joined_sent = static_cast<long long>(s.joined_sent), roster_sent = static_cast<long long>(s.roster_sent);
    if ((started != m.started || withdrawn != m.withdrawn || refused != m.refused || joined_sent != m.joined_sent || roster_sent != m.roster_sent) &&
        mhnet_probe::allow(cMonitorStats)) {
        const Field f[] = {{"started", started}, {"withdrawn", withdrawn}, {"refused", refused},
                           {"joined", joined_sent}, {"roster", roster_sent}};
        mhnet_probe::post("owner.joins", f);
        m.started = started; m.withdrawn = withdrawn; m.refused = refused; m.joined_sent = joined_sent; m.roster_sent = roster_sent;
    }
    // Stage 4C.2.4A: the components of `refused` (their sum is the aggregate above).
    const long long rb = static_cast<long long>(s.joins_refused_blocked), ru = static_cast<long long>(s.joins_refused_busy);
    const long long rc = static_cast<long long>(s.create_failures), rs = static_cast<long long>(s.start_failures);
    if ((rb != m.refused_blocked || ru != m.refused_busy || rc != m.refused_create || rs != m.refused_start) &&
        mhnet_probe::allow(cMonitorRefusals)) {
        const Field f[] = {{"blocked", rb}, {"busy", ru}, {"create", rc}, {"start", rs}, {"total", rb + ru + rc + rs}};
        mhnet_probe::post("owner.refusals", f);
        m.refused_blocked = rb; m.refused_busy = ru; m.refused_create = rc; m.refused_start = rs;
    }
    // Stage 4E.2: QuestNet participant count taken from the indexed roster (0 = none this generation).
    const long long qp = static_cast<long long>(s.quest_participants);
    if (qp != m.quest_participants && mhnet_probe::allow(cMonitorStats)) {
        const Field f[] = {{"participants", qp}, {"gen", active}};
        mhnet_probe::post("questnet.roster", f);
        m.quest_participants = qp;
    }
    // Stage 4E.4: QuestNet stream lifecycle (change-only). quest.stream: how slots ended and what the
    // game saw (send_failures = TcpSend returned 1); last_reason is a PtpTermination ordinal, named in
    // the text. quest.stream.end: classified ends per PtpTermination, in enum order.
    if (r->streams) {
        const StreamSlotStats ss = r->streams->stats();
        const auto last = static_cast<PtpTermination>(s.stream_last_termination);
        const Field sf[] = {{"connected", static_cast<long long>(s.stream_connected + s.stream_accepted)},
            {"remote_closed", static_cast<long long>(s.stream_remote_closed)}, {"peer_reset_closed", static_cast<long long>(s.stream_peer_reset_closed)},
            {"member_closed", static_cast<long long>(s.stream_member_closed)},
            {"broken", static_cast<long long>(s.stream_broken)}, {"removed", static_cast<long long>(s.stream_end_removed)},
            {"peer_lost", static_cast<long long>(ss.remote_closed_peer_lost)}, {"send_failures", static_cast<long long>(ss.send_failures)},
            {"discarded", static_cast<long long>(ss.remote_closed_discarded_bytes)}, {"closed", static_cast<long long>(s.stream_closed)},
            {"last_reason", static_cast<long long>(s.stream_last_termination)}, {"last_errno", static_cast<long long>(s.stream_last_error)}};
        if (lobby_changed(m.stream_state, m.stream_recorded, sf)) mhnet_probe::post("quest.stream", sf, ptp_termination_name(last));
        // Phase 2: what the native game is told about peer status (change-only).
        const Field vf[] = {{"vectors", static_cast<long long>(s.vectors_to_native)}, {"departed", static_cast<long long>(s.vector_departed_to_native)},
                            {"failed", static_cast<long long>(s.vector_failed_to_native)}, {"participants", static_cast<long long>(s.quest_participants)}};
        if (lobby_changed(m.vector_state, m.vector_recorded, vf)) mhnet_probe::post("quest.vector", vf);
        const auto& t = s.stream_terminations;
        const Field ef[] = {{"none", static_cast<long long>(t[0])}, {"orderly_eof", static_cast<long long>(t[1])},
            {"reset_rx", static_cast<long long>(t[2])}, {"reset_tx", static_cast<long long>(t[3])}, {"rx_error", static_cast<long long>(t[4])},
            {"tx_error", static_cast<long long>(t[5])}, {"fault", static_cast<long long>(t[6])}, {"timeout", static_cast<long long>(t[7])},
            {"connect_failed", static_cast<long long>(t[8])}, {"local", static_cast<long long>(t[9])}, {"removed", static_cast<long long>(t[10])},
            {"membership", static_cast<long long>(t[11])}};
        if (lobby_changed(m.stream_end_state, m.stream_end_recorded, ef)) mhnet_probe::post("quest.stream.end", ef);
    }
    // I4 relay transport (change-only): connection lifecycle (relay) and routing/limit counters
    // (relay.data) of the current (or last) relay backend. Counts and the path state only; never a
    // MAC, address or port.
    if (s.relay_sessions) {
        const RelayIoStats& rs = s.relay;
        const Field rf[] = {{"sessions", static_cast<long long>(s.relay_sessions)}, {"path", static_cast<long long>(rs.path)},
            {"losses", static_cast<long long>(rs.relay_losses)}, {"recoveries", static_cast<long long>(rs.relay_recoveries)},
            {"links", static_cast<long long>(rs.links)}, {"failed", static_cast<long long>(rs.links_failed + rs.links_timed_out)},
            {"closed_remote", static_cast<long long>(rs.links_closed_remote)}, {"reopens", static_cast<long long>(rs.pdp_reopens + rs.listen_reopens)},
            {"uncertain", static_cast<long long>(rs.uncertain_closes)},
            {"shared_departures", static_cast<long long>(v.health.shared_token_departures)}};   // Current session's PRO departures with a shared token.
        if (lobby_changed(m.relay_state, m.relay_recorded, rf)) mhnet_probe::post("relay", rf, relay_path_name(rs.path));
        const Field df[] = {{"pdp_out", static_cast<long long>(rs.pdp_frames_out)}, {"pdp_in", static_cast<long long>(rs.pdp_frames_in)},
            {"oversize", static_cast<long long>(rs.pdp_oversize_discarded)}, {"protocol", static_cast<long long>(rs.pdp_protocol_errors + rs.ptp_protocol_errors)},
            {"bonded", static_cast<long long>(rs.connects_bonded + rs.accepts_bonded)},
            {"refused", static_cast<long long>(rs.connects_refused + rs.connects_mismatched + rs.accepts_mismatched)},
            {"notices_refused", static_cast<long long>(rs.notices_refused + rs.notices_dropped)}};
        if (lobby_changed(m.relay_data_state, m.relay_data_recorded, df)) mhnet_probe::post("relay.data", df);
    }
    // I6: passive stage accounting. Successful socket writes, queued blocks, decoded input
    // and native delivery are separate observations; none proves remote game consumption.
    if (s.relay_sessions) {
        const auto& rs = s.relay;
        const Field io[] = {{"sessions", static_cast<long long>(s.relay_sessions)},
            {"tcp_tx_bytes", static_cast<long long>(rs.tcp_sent_bytes)}, {"tcp_rx_bytes", static_cast<long long>(rs.tcp_received_bytes)},
            {"ptp_queued_blocks", static_cast<long long>(rs.ptp_blocks_out)}, {"ptp_queued_bytes", static_cast<long long>(rs.ptp_bytes_out)},
            {"ptp_decoded_bytes", static_cast<long long>(rs.ptp_bytes_in)}, {"empty_blocks", static_cast<long long>(rs.ptp_empty_blocks_in)},
            {"pdp_protocol", static_cast<long long>(rs.pdp_protocol_errors)}, {"ptp_protocol", static_cast<long long>(rs.ptp_protocol_errors)},
            {"errno", rs.last_error}};
        if (lobby_changed(m.relay_io_state, m.relay_io_recorded, io)) mhnet_probe::post("relay.io", io);
        const Field links[] = {{"sessions", static_cast<long long>(s.relay_sessions)},
            {"opened", static_cast<long long>(rs.links_opened)}, {"connected", static_cast<long long>(rs.links_connected)},
            {"failed", static_cast<long long>(rs.links_failed)}, {"timeouts", static_cast<long long>(rs.links_timed_out)},
            {"connect_bonded", static_cast<long long>(rs.connects_bonded)}, {"accept_bonded", static_cast<long long>(rs.accepts_bonded)},
            {"remote_closed", static_cast<long long>(rs.links_closed_remote)}, {"live", static_cast<long long>(rs.live)},
            {"uncertain", static_cast<long long>(rs.uncertain_closes)}};
        if (lobby_changed(m.relay_links_state, m.relay_links_recorded, links)) mhnet_probe::post("relay.links", links);
    }
    // Separate PRO discovery from game-roster projection; names/MACs never logged.
    {
        const auto& health = v.socket_present ? v.health : s.terminal_health;
        const std::array<long long, 6> current{{static_cast<long long>(health.pro_known),
            static_cast<long long>(health.pro_overflow), static_cast<long long>(health.pro_limit),
            static_cast<long long>(health.pro_promotions), static_cast<long long>(health.pro_opaque_names), gen}};
        static std::array<long long, 6> previous{};
        if (current != previous) {
            const Field f[] = {{"known", current[0]}, {"waiting_announcements", current[1]}, {"catalog_limit", current[2]},
                {"promotions", current[3]}, {"opaque_names", current[4]}, {"gen", gen}};
            mhnet_probe::post("pro.membership", f); previous=current;
        }
    }
    // Terminal snapshots survive socket destruction and bypass shared counter sampling.
    static std::uint64_t terminal_logged = 0;
    if (s.terminal_records != terminal_logged) {
        const auto& t = s.terminal_socket;
        const Field f[] = {{"records", static_cast<long long>(s.terminal_records)},
            {"gen", static_cast<long long>(s.terminal_generation)}, {"status", static_cast<long long>(t.status)},
            {"errno", t.error}, {"reason", static_cast<long long>(s.terminal_health.last_failure)},
            {"layer", static_cast<long long>(s.terminal_health.failure_layer)},
            {"tx_bytes", static_cast<long long>(t.sent)}, {"rx_bytes", static_cast<long long>(t.received)}};
        mhnet_probe::post("server.terminal", f);
        terminal_logged = s.terminal_records;
    }
    if (s.relay_sessions || s.resolve_started || s.resolve_unavailable) {
        const auto& cs = v.socket;
        const Field server[] = {{"gen", gen}, {"phase", static_cast<long long>(cs.phase)},
            {"status", static_cast<long long>(cs.status)}, {"errno", cs.error},
            {"opened", static_cast<long long>(cs.opened)}, {"tx_bytes", static_cast<long long>(cs.sent)},
            {"rx_bytes", static_cast<long long>(cs.received)}, {"close_calls", static_cast<long long>(cs.close_calls)},
            {"closed", static_cast<long long>(cs.confirmed_closes)}, {"uncertain", cs.phase == ControlSocketPhase::closure_uncertain ? 1 : 0}};
        if (lobby_changed(m.server_state, m.server_recorded, server)) mhnet_probe::post("server.connection", server);
    }
    if (r->questnet.load()) {
        const Field gameplay[] = {{"gen", gen},
            {"tx_dequeued", static_cast<long long>(s.gameplay_tx_dequeued)}, {"tx_stale", static_cast<long long>(s.gameplay_tx_stale)},
            {"tx_expired", static_cast<long long>(s.gameplay_tx_expired)}, {"tx_submitted", static_cast<long long>(s.gameplay_tx_sent)},
            {"tx_filtered", static_cast<long long>(s.gameplay_tx_filtered)}, {"tx_failed", static_cast<long long>(s.gameplay_tx_failed)},
            {"tx_flushed", static_cast<long long>(s.gameplay_tx_flushed)}, {"rx_enqueued", static_cast<long long>(s.gameplay_rx_enqueued)},
            {"rx_no_peer", static_cast<long long>(s.gameplay_rx_no_peer)}, {"rx_closed", static_cast<long long>(s.gameplay_rx_closed)},
            {"rx_rejected", static_cast<long long>(s.gameplay_rx_rejected)}};
        if (lobby_changed(m.gameplay_state, m.gameplay_recorded, gameplay)) mhnet_probe::post("quest.gameplay", gameplay);
    }
    // I5 host-name resolution (change-only): lookup counts, the last lookup's duration, IPv4 result
    // count and resolver code. Only IPv4 is requested (family 4); never the name or an address.
    if (s.resolve_started || s.resolve_unavailable) {
        const Field qf[] = {{"family", 4}, {"started", static_cast<long long>(s.resolve_started)},
            {"resolved", static_cast<long long>(s.resolve_resolved)}, {"failed", static_cast<long long>(s.resolve_failed)},
            {"refused", static_cast<long long>(s.resolve_refused)}, {"timeouts", static_cast<long long>(s.resolve_timeouts)},
            {"cancelled", static_cast<long long>(s.resolve_cancelled)}, {"unavailable", static_cast<long long>(s.resolve_unavailable)},
            {"last_ms", static_cast<long long>(s.resolve_last_ms)}, {"last_count", static_cast<long long>(s.resolve_last_count)},
            {"last_error", static_cast<long long>(s.resolve_last_error)}};
        if (lobby_changed(m.resolve_state, m.resolve_recorded, qf)) mhnet_probe::post("resolve", qf);
    }
    // One record per failed startup attempt (bounded by the number of attempts; the most recent
    // failure is reported if several happened between two monitor passes, with their count).
    if (s.start_failure_records != m.start_records && mhnet_probe::allow(cMonitorStartFailure)) {
        const StartFailure& sf = s.last_start_failure;
        const Field f[] = {{"gen", static_cast<long long>(sf.generation)}, {"op", static_cast<long long>(sf.operation)},
                           {"status", static_cast<long long>(sf.status)}, {"errno", sf.error},
                           {"records", static_cast<long long>(s.start_failure_records)},
                           {"missed", static_cast<long long>(s.start_failure_records - m.start_records - 1)}};
        mhnet_probe::post("owner.start_failure", f, start_operation_name(sf.operation));
        m.start_records = s.start_failure_records;
    }
    const long long graceful = static_cast<long long>(s.graceful_leaves), forced = static_cast<long long>(s.forced_closes);
    const long long closes = static_cast<long long>(s.confirmed_closes), uncertain_closes = static_cast<long long>(s.uncertain_closes);
    const long long terminal = static_cast<long long>(s.closed_sent + s.failed_sent), lost = static_cast<long long>(s.lost_sent);
    const long long unknown = static_cast<long long>(s.leaves_unknown);
    if ((graceful != m.graceful || forced != m.forced || closes != m.closes || uncertain_closes != m.uncertain_closes ||
         terminal != m.terminal || lost != m.lost || unknown != m.unknown) && mhnet_probe::allow(cMonitorStats)) {
        // closes = confirmed LOCAL closes; server-side membership removal is never acknowledged.
        const Field f[] = {{"graceful", graceful}, {"forced", forced}, {"local_closes", closes},
                           {"uncertain", uncertain_closes}, {"terminal", terminal}, {"lost", lost}, {"unknown_leaves", unknown}};
        mhnet_probe::post("owner.closes", f);
        m.graceful = graceful; m.forced = forced; m.closes = closes; m.uncertain_closes = uncertain_closes;
        m.terminal = terminal; m.lost = lost; m.unknown = unknown;
    }
    // Stage 4C.3B lobby dry run (values only; change-only). Hook results and owner translation.
    if (r->lobby_out) {
        const LobbyHookStats& h = r->lobby_hooks;
        const unsigned long long acc = h.accepted.load(), unm = h.unmatched.load(), mal = h.malformed.load();
        const unsigned long long typ = h.unsupported_type.load(), prt = h.unsupported_port.load(), dst = h.bad_destination.load();
        const unsigned long long ful = h.full.load(), clo = h.closed.load(), big = h.too_large.load();
        const Field f[] = {{"accepted", static_cast<long long>(acc)}, {"unmatched", static_cast<long long>(unm)},
                               {"malformed", static_cast<long long>(mal)}, {"type", static_cast<long long>(typ)},
                               {"port", static_cast<long long>(prt)}, {"destination", static_cast<long long>(dst)},
                               {"full", static_cast<long long>(ful)}, {"closed", static_cast<long long>(clo)},
                               {"too_large", static_cast<long long>(big)}};
        if (lobby_changed(m.lobby_send_state, m.lobby_send_recorded, f)) {
            mhnet_probe::post("lobby.send", f, 8); mhnet_probe::post("lobby.send.limit", f + 8, 1);
        }
        const OutboundLobbyStats q = r->lobby_out->stats();
        const Field owner_fields[] = {{"dequeued", static_cast<long long>(s.lobby_dequeued)}, {"translated", static_cast<long long>(s.lobby_translated)},
                               {"rejected", static_cast<long long>(s.lobby_rejected)}, {"stale_gen", static_cast<long long>(s.lobby_stale_generation)},
                               {"stale_peer", static_cast<long long>(s.lobby_stale_peer)}, {"flushed", static_cast<long long>(q.flushed)},
                               {"high_water", static_cast<long long>(q.high_water)},
                               {"data_plane", v.udp_data_plane ? 1 : 0}};
        if (lobby_changed(m.lobby_owner_state, m.lobby_owner_recorded, owner_fields)) {
            mhnet_probe::post("lobby.owner", owner_fields);
        }
    }
    if (r->lobby_mode.load() == static_cast<int>(LobbyUdpMode::bidirectional)) {
        const auto& account = v.receive_accounting;
        const auto& io = account.io; const auto& bridge = account.bridge;
        const auto q = r->lobby_out->stats();
        const Field policy[] = {{"submitted", static_cast<long long>(s.lobby_submitted)},
            {"mode", static_cast<long long>(s.lobby_mode_suppressed)}, {"eligibility", static_cast<long long>(s.lobby_eligibility_suppressed)},
            {"routing_refused", static_cast<long long>(s.lobby_routing_refused)}, {"expired", static_cast<long long>(s.lobby_expired)},
            {"generation", static_cast<long long>(account.native_generation)}, {"data_plane", v.udp_data_plane ? 1 : 0},
            {"identify_requests", static_cast<long long>(s.lobby_identify_requests)},
            {"identify_answered", static_cast<long long>(s.lobby_identify_answered)},
            {"identify_suppressed", static_cast<long long>(s.lobby_identify_suppressed)}};
        if (lobby_changed(m.tx_policy_state,m.tx_policy_recorded,policy)) mhnet_probe::post("lobby.tx.policy", policy);
        const Field calls[] = {{"generation", static_cast<long long>(account.native_generation)},
            {"attempts", static_cast<long long>(io.send_attempts)}, {"success", static_cast<long long>(io.send_success)},
            {"would_block", static_cast<long long>(io.send_would_block)}, {"eintr", static_cast<long long>(io.send_interrupted)},
            {"destination_error", static_cast<long long>(io.send_destination_error)}, {"short", static_cast<long long>(io.send_short)},
            {"terminal", static_cast<long long>(io.send_terminal)}};
        if (lobby_changed(m.tx_io_state,m.tx_io_recorded,calls)) mhnet_probe::post("lobby.tx.io", calls);
        const Field operations[] = {{"generation", static_cast<long long>(account.native_generation)},
            {"parents", static_cast<long long>(bridge.native_parents)}, {"destinations", static_cast<long long>(bridge.native_destinations)},
            {"pending", static_cast<long long>(bridge.pending)}, {"committed", static_cast<long long>(bridge.permits_committed)},
            {"in_flight", static_cast<long long>(bridge.in_flight)}, {"success", static_cast<long long>(bridge.sends_completed)},
            {"failed", static_cast<long long>(bridge.sends_failed)}};
        if (lobby_changed(m.tx_bridge_state,m.tx_bridge_recorded,operations)) mhnet_probe::post("lobby.tx.operations", operations);
        const Field outcomes[] = {{"generation", static_cast<long long>(account.native_generation)},
            {"finalized", static_cast<long long>(bridge.sends_finalized)}, {"refused", static_cast<long long>(bridge.native_refused)},
            {"expired", static_cast<long long>(bridge.native_expired)}, {"stale", static_cast<long long>(bridge.native_stale)},
            {"flushed", static_cast<long long>(bridge.native_flushed)}, {"socket_refused", static_cast<long long>(io.send_refused)},
            {"completions", static_cast<long long>(bridge.completions)}};
        if (lobby_changed(m.tx_outcome_state,m.tx_outcome_recorded,outcomes)) mhnet_probe::post("lobby.tx.outcomes", outcomes);
        const Field queue[] = {{"pushed", static_cast<long long>(q.pushed)}, {"popped", static_cast<long long>(q.popped)},
            {"flushed", static_cast<long long>(q.flushed)}, {"depth", static_cast<long long>(q.depth)},
            {"full", static_cast<long long>(q.full)}, {"closed", static_cast<long long>(q.closed)},
            {"too_large", static_cast<long long>(q.too_large)}, {"high_water", static_cast<long long>(q.high_water)}};
        if (lobby_changed(m.tx_queue_state,m.tx_queue_recorded,queue)) mhnet_probe::post("lobby.tx.queue", queue);
        // Stage 4D.3E.2C Guild Card relay (existing change-only probe lines).
        const auto& g = s.guild_card;
        const Field card_flow[] = {{"chunks_in", static_cast<long long>(g.chunks_in)}, {"chunks_out", static_cast<long long>(g.chunks_out)},
            {"acks_forwarded", static_cast<long long>(g.acks_forwarded)}, {"relay_acks", static_cast<long long>(g.relay_acks)},
            {"acks_consumed", static_cast<long long>(g.acks_consumed)}, {"final", static_cast<long long>(g.final_results)},
            {"broadcasts", static_cast<long long>(g.broadcasts)}, {"rx_records", static_cast<long long>(s.lobby_rx_card)}};
        if (lobby_changed(m.card_flow_state,m.card_flow_recorded,card_flow)) mhnet_probe::post("lobby.guildcard", card_flow);
        const Field card_fault[] = {{"unrepresentable", static_cast<long long>(g.unrepresentable)}, {"unexpected", static_cast<long long>(g.unexpected)},
            {"no_transfer", static_cast<long long>(g.no_transfer)}, {"capacity", static_cast<long long>(g.capacity)},
            {"expired", static_cast<long long>(g.expired)}, {"forgotten", static_cast<long long>(g.forgotten)},
            {"stale", static_cast<long long>(s.card_stale)}, {"refused", static_cast<long long>(s.card_rx_refused + s.card_no_peer + g.unknown_recipient)}};
        if (lobby_changed(m.card_fault_state,m.card_fault_recorded,card_fault)) mhnet_probe::post("lobby.guildcard.fault", card_fault);
    }
    // Stage 4C.3C receive-only (values only; change-only). Owner reception and native delivery.
    if (lobby_receive_mode(r)) {
        const auto ledger = a.receive_ledger(r->lobby_rx);
        // Operational owner metrics are sampled separately; native token/readiness/flushes
        // come from one coherent ledger. Compare every emitted field, never a lossy sum.
        const std::array<unsigned long long, 12> state{{s.barrier_attempts, s.barrier_activated,
            s.barrier_failures, s.barrier_restarts, s.barrier_socket_calls, s.barrier_socket_discarded,
            s.barrier_staged_discarded, ledger.lifetime_flushed, ledger.ready ? 1ULL : 0ULL,
            ledger.token.generation, ledger.token.epoch, ledger.token.revision}};
        if ((!m.barrier_recorded || state != m.barrier_state) && mhnet_probe::allow(cMonitorStats)) {
            // Logger has an eight-key ceiling. Keep the coherent state together and emit
            // separately sampled IO metrics in a second bounded record. Its repeated token is
            // correlation metadata only: the two records are NOT one transaction across domains.
            const Field f[] = {{"lifetime_flushed", static_cast<long long>(ledger.lifetime_flushed)},
                {"ready", ledger.ready ? 1 : 0}, {"generation", static_cast<long long>(ledger.token.generation)},
                {"epoch", static_cast<long long>(ledger.token.epoch)}, {"revision", static_cast<long long>(ledger.token.revision)},
                {"attempts", static_cast<long long>(s.barrier_attempts)}, {"activated", static_cast<long long>(s.barrier_activated)},
                {"failed", static_cast<long long>(s.barrier_failures)}};
            const Field io[] = {{"restarts", static_cast<long long>(s.barrier_restarts)},
                {"calls", static_cast<long long>(s.barrier_socket_calls)}, {"socket_discarded", static_cast<long long>(s.barrier_socket_discarded)},
                {"staged_discarded", static_cast<long long>(s.barrier_staged_discarded)},
                {"generation", static_cast<long long>(ledger.token.generation)}, {"epoch", static_cast<long long>(ledger.token.epoch)},
                {"revision", static_cast<long long>(ledger.token.revision)}};
            mhnet_probe::post("lobby.barrier", f); mhnet_probe::post("lobby.barrier.io", io);
            m.barrier_state = state; m.barrier_recorded = true;
        }
        const NativeReceiveSnapshot rx = ledger.receive;
        const unsigned long long closed_flushed = r->lobby_rx_closed_flushed.load();
        const Field f[] = {{"delivered", static_cast<long long>(rx.delivered)}, {"truncated", static_cast<long long>(rx.truncated)},
                               {"empty", static_cast<long long>(rx.empty)}, {"stale", static_cast<long long>(rx.stale)},
                               {"ref_zero", static_cast<long long>(rx.ref_zero_discard)},
                               {"closed_flushed", static_cast<long long>(closed_flushed)},
                               {"rx_bridge", static_cast<long long>(s.lobby_rx_bridge)},
                               {"rx_enqueued", static_cast<long long>(s.lobby_rx_enqueued)},
                               {"rx_rejected", static_cast<long long>(s.lobby_rx_rejected)},
                               {"bridge_open", v.udp_bridge_open ? 1 : 0}};
        if (lobby_changed(m.lobby_receive_state, m.lobby_receive_recorded, f)) {
            mhnet_probe::post("lobby.receive", f, 8); mhnet_probe::post("lobby.receive.owner", f + 8, 2);
        }
    }
}

// Stage 4C.2.4A: Info.plist facts that decide whether iOS can show the local-network prompt.
// Only flags are logged, never the identifier or the description text.
//   local_network_usage: 0 absent, 1 nonempty string, 2 present but empty or not a string
//   bundle_id: 0 equals the expected experimental identifier, 1 differs, 2 absent
//   bundle_id_prefix: 1 when it starts with the expected identifier (re-signer suffix), else 0
void log_info_flags(NSDictionary* info) {
    long long usage = 0, bundle = 2, prefix = 0;
    id text = info ? [info objectForKey:@"NSLocalNetworkUsageDescription"] : nil;
    if (text) usage = ([text isKindOfClass:[NSString class]] && [static_cast<NSString*>(text) length] > 0) ? 1 : 2;
    id ident = info ? [info objectForKey:@"CFBundleIdentifier"] : nil;
    if (ident && [ident isKindOfClass:[NSString class]]) {
        const char* s = [static_cast<NSString*>(ident) UTF8String];
        bundle = (s && std::strcmp(s, kExpectedBundleId) == 0) ? 0 : 1;
        prefix = (s && std::strncmp(s, kExpectedBundleId, std::strlen(kExpectedBundleId)) == 0) ? 1 : 0;
    }
    const Field f[] = {{"local_network_usage", usage}, {"bundle_id", bundle}, {"bundle_id_prefix", prefix}};
    mhnet_probe::post("info", f);
}

// After a state change that may produce an owner command.
void kick() noexcept { wake_owner(); monitor(); }

// Legacy Capcom reachability gate (ORIGINAL_MULTIPLAYER_LOGIC section 25). Before
// authenticatePlayer the game's Online Gathering Hall state machine (0x100217D18) calls
// 0x100457198, which asks SCNetworkReachability for "www.capcom.co.jp" and continues only when it
// is reachable over Wi-Fi. MHNet needs only the LAN PRO server, so for that one reference the
// MHNet mode is decided here (the same single-flight configuration load authenticatePlayer
// performs) and, only when MHNet is selected, the host is reported reachable. Without a usable
// configuration the real result is returned: original behaviour. Every other host is untouched.
// Binding: the two lazy symbol pointers of the accepted executable's __DATA,__la_symbol_ptr.
using ScCreateWithName = void* (*)(const void*, const char*);
using ScGetFlags = unsigned char (*)(void*, std::uint32_t*);
std::atomic<ScCreateWithName> g_sc_create{nullptr};
std::atomic<ScGetFlags> g_sc_flags{nullptr};
std::atomic<void*> g_legacy_ref{nullptr};
std::atomic<unsigned> g_gate_overrides{0};
constexpr char kLegacyHost[] = "www.capcom.co.jp";
constexpr std::uint64_t kScCreateSlot = 0x1006187D0, kScFlagsSlot = 0x1006187D8;
constexpr std::uint32_t kReachable = 1U << 1;   // kSCNetworkReachabilityFlagsReachable.

void* h_sc_create(const void* allocator, const char* name) {
    const auto real = g_sc_create.load();
    void* ref = real ? real(allocator, name) : nullptr;
    if (ref && name && std::strcmp(name, kLegacyHost) == 0) g_legacy_ref.store(ref);
    else if (ref && ref == g_legacy_ref.load()) g_legacy_ref.store(nullptr);   // Address reused.
    return ref;
}
unsigned char h_sc_flags(void* target, std::uint32_t* flags) {
    if (target && flags && target == g_legacy_ref.load()) {
        if (Runtime* r = runtime()) {
            r->adapter.authenticate_player();                           // Single-flight, once per process.
            const bool mhnet = r->adapter.mode() == BackendMode::mhnet;
            const Field f[] = {{"mode", static_cast<long long>(r->adapter.mode())}, {"config", static_cast<long long>(r->adapter.config_status())}};
            mhnet_probe::post("reachability.gate", f, mhnet ? "mhnet: legacy Capcom check bypassed" : "original");
            if (mhnet) { *flags = kReachable; g_gate_overrides.fetch_add(1); return 1; }
        }
    }
    const auto real = g_sc_flags.load();
    return real ? real(target, flags) : 0;
}
bool resolve_sc() noexcept {
    if (!g_sc_create.load()) g_sc_create.store(reinterpret_cast<ScCreateWithName>(::dlsym(RTLD_DEFAULT, "SCNetworkReachabilityCreateWithName")));
    if (!g_sc_flags.load()) g_sc_flags.store(reinterpret_cast<ScGetFlags>(::dlsym(RTLD_DEFAULT, "SCNetworkReachabilityGetFlags")));
    return g_sc_create.load() && g_sc_flags.load();
}
void install_reachability_gate() noexcept {
    if (!expected_executable()) { mhnet_probe::post("reachability.gate", "not installed: unexpected executable"); return; }
    const auto base = reinterpret_cast<std::uintptr_t>(_dyld_get_image_header(0));
    if (base < 0x100000000ULL || !resolve_sc()) { mhnet_probe::post("reachability.gate", "not installed: unresolved"); return; }
    const std::uintptr_t slide = base - 0x100000000ULL;
    // __DATA is writable; aligned pointer-sized stores. Installed before the hall can be entered.
    __atomic_store_n(reinterpret_cast<void**>(kScCreateSlot + slide), reinterpret_cast<void*>(&h_sc_create), __ATOMIC_RELEASE);
    __atomic_store_n(reinterpret_cast<void**>(kScFlagsSlot + slide), reinterpret_cast<void*>(&h_sc_flags), __ATOMIC_RELEASE);
    mhnet_probe::post("reachability.gate", "installed");
}

// ------------------------------------------------------------------------------- hooks
// C signatures follow the verified encodings: 'v' void, 'i' int, 'I' unsigned int, 'B' C99
// bool, 'q' long long, '@' id, '^v' void*, '*' char*, 'r*' const char*, 'S' unsigned short,
// '^S' unsigned short*, 'r^v' const void*, '^{gcMatchingInfo=...}' MatchingInfo*.
#define COUNT(ch) mhnet_probe::count_call(ch)

void (*o_authenticatePlayer)(id, SEL);                                  // v16@0:8
void h_authenticatePlayer(id self, SEL cmd) {
    COUNT(cAuthenticatePlayer);
    Runtime* r = runtime();
    if (!r) { o_authenticatePlayer(self, cmd); return; }
    r->adapter.authenticate_player();                                   // Single-flight, once per process.
    const BackendMode mode = r->adapter.mode();
    if (!r->mode_logged.exchange(true)) {
        const Field f[] = {{"mode", static_cast<long long>(mode)}, {"config", static_cast<long long>(r->adapter.config_status())}};
        mhnet_probe::post("backend.selected", f, mode == BackendMode::mhnet ? "mhnet" : "pass_through");
        os_log(OS_LOG_DEFAULT, "MHNet backend %{public}s", mode == BackendMode::mhnet ? "mhnet" : "pass_through");
        // A started owner with a configuration the adapter still refused (unreachable: the loader
        // validates the MAC): stop it permanently, nothing is connected.
        if (mode != BackendMode::mhnet) if (OwnerThread* o = r->owner.load()) (void)o->stop();
    }
    if (mode != BackendMode::mhnet) { o_authenticatePlayer(self, cmd); return; }
    mhnet_probe::post("authenticatePlayer", "mhnet: no GameKit");
}

bool (*o_authenticated)(id, SEL);                                       // B16@0:8
bool h_authenticated(id self, SEL cmd) {
    COUNT(cAuthenticated);
    Adapter* a = mhnet_mode();
    if (!a) return o_authenticated(self, cmd);
    const bool v = a->authenticated();
    note_change(g_auth, v ? 1 : 0, "authenticated", cAuthenticated);
    return v;
}

bool (*o_isAuthenticatePlayer)(id, SEL);                                // B16@0:8
bool h_isAuthenticatePlayer(id self, SEL cmd) {
    COUNT(cIsAuthenticatePlayer);
    Adapter* a = mhnet_mode();
    return a ? a->is_authenticate_player() : o_isAuthenticatePlayer(self, cmd);
}

void (*o_localPlayerDidChange)(id, SEL, id);                            // v24@0:8@16
void h_localPlayerDidChange(id self, SEL cmd, id arg) {
    COUNT(cLocalPlayerDidChange);
    if (!mhnet_mode()) { o_localPlayerDidChange(self, cmd, arg); return; }
    if (mhnet_probe::allow(cLocalPlayerDidChange)) mhnet_probe::post("localPlayerDidChange", "mhnet: dropped");
}

int (*o_matchMaking)(id, SEL, int);                                     // i20@0:8i16
int h_matchMaking(id self, SEL cmd, int mode) {
    COUNT(cInert);
    Adapter* a = mhnet_mode();
    return a ? a->match_making(mode) : o_matchMaking(self, cmd, mode);
}

void (*o_matchAdditional)(id, SEL);                                     // v16@0:8
void h_matchAdditional(id self, SEL cmd) {
    COUNT(cInert);
    if (Adapter* a = mhnet_mode()) a->match_additional(); else o_matchAdditional(self, cmd);
}

void (*o_setPlayerGroup)(id, SEL, unsigned int);                        // v20@0:8I16
void h_setPlayerGroup(id self, SEL cmd, unsigned int group) {
    COUNT(cSetPlayerGroup);
    Adapter* a = mhnet_mode();
    if (!a) { o_setPlayerGroup(self, cmd, group); return; }
#ifndef MHNET_NATIVE_TESTING
    mhnet_settings_observe_hall(group);
#endif
    a->set_player_group(group);
    post_value("setPlayerGroup", "group", group);                       // Room selection, not personal data.
}

void (*o_setMatchProc)(id, SEL, int);                                   // v20@0:8i16
void h_setMatchProc(id self, SEL cmd, int proc) {
    COUNT(cSetMatchProc);
    Adapter* a = mhnet_mode();
    if (!a) { o_setMatchProc(self, cmd, proc); return; }
    note_change(g_proc, proc, "setMatchProc", cSetMatchProc);
#ifndef MHNET_NATIVE_TESTING
    if (proc == kProcStart) {
        NativeConfig selected = a->config();
        if (mhnet_settings_next(selected, 0)) {
            const bool applied = a->apply_idle_settings(selected);
            const Field fields[] = {{"native_hall", selected.hall.hall}, {"pro_index", selected.hall.room.index}, {"applied", applied ? 1 : 0}};
            mhnet_probe::post("settings.next_session", fields);
        }
    }
#endif
    a->set_match_proc(proc);                                            // 1 entry, 18 refused, 29 cancel.
    mhnet_hunter::error_scope(a->generation());
    if(proc==29)mhnet_hunter::error_cancel();
    kick();
    // Stage 4C.2.4B: one opt-in permission probe per accepted hall entry, on the probe's own queue.
    // It runs alongside, and never changes, the POSIX attempt; no retry.
    if (proc == kProcStart && a->attempt_state() == AttemptState::pending) {
        Runtime* r = runtime();
        // The probe tests local-network permission toward the LAN server: LAN profiles only (I5).
        if (r && r->probe && r->probe->enabled() && a->config().profile.transport == ServerTransport::lan)
            r->probe->begin(a->generation(), a->config().lan.server, r->app_active.load());
    }
}

void (*o_setMatchOnline)(id, SEL, bool);                                // v20@0:8B16
void h_setMatchOnline(id self, SEL cmd, bool online) {
    COUNT(cSetMatchOnline);
    if (Adapter* a = mhnet_mode()) a->set_match_online(online); else o_setMatchOnline(self, cmd, online);
}

bool (*o_matchOnline)(id, SEL);                                         // B16@0:8
bool h_matchOnline(id self, SEL cmd) {
    COUNT(cMatchOnline);
    Adapter* a = mhnet_mode();
    return a ? a->match_online() : o_matchOnline(self, cmd);
}

int (*o_update)(id, SEL);                                               // i16@0:8
int h_update(id self, SEL cmd) {
    COUNT(cUpdate);
    Adapter* a = mhnet_mode();
    if (!a) return o_update(self, cmd);
    const int v = a->update();
    if (Runtime* r=runtime(); r && r->lobby_mode.load()==static_cast<int>(LobbyUdpMode::bidirectional) &&
        presence_caller(__builtin_extract_return_addr(__builtin_return_address(0)),PresenceCall::update)) a->presence_tick(game_presence_tick());
    hall_state_poll();
    if (Runtime* r = runtime()) mhnet_hunter::poll(r->clock->now_ms(), a->generation(), a->attempt_state() == AttemptState::matched);
    note_change(g_update, v, "update.result", cUpdate);
    monitor();
    if (Runtime* r = runtime()) if (r->probe) r->probe->poll();      // Probe timeout and cancel grace.
    return v;
}

int (*o_isFirstMatchMaking)(id, SEL);                                   // i16@0:8
int h_isFirstMatchMaking(id self, SEL cmd) {
    COUNT(cIsFirstMatchMaking);
    Adapter* a = mhnet_mode();
    if (!a) return o_isFirstMatchMaking(self, cmd);
    const int v = a->is_first_match_making();
    note_change(g_first, v, "isFirstMatchMaking", cIsFirstMatchMaking);
    return v;
}

void (*o_setFirstMatchMakingFlg)(id, SEL, int);                         // v20@0:8i16
void h_setFirstMatchMakingFlg(id self, SEL cmd, int flag) {
    COUNT(cSetFirstMatchMakingFlg);
    if (Adapter* a = mhnet_mode()) a->set_first_match_making_flg(flag); else o_setFirstMatchMakingFlg(self, cmd, flag);
}

void (*o_initMatchMaking)(id, SEL);                                     // v16@0:8
void h_initMatchMaking(id self, SEL cmd) {
    COUNT(cInitMatchMaking);
    Adapter* a = mhnet_mode();
    if (!a) { o_initMatchMaking(self, cmd); return; }
    a->init_match_making();
    mhnet_probe::post("initMatchMaking");
    kick();
}

void (*o_didChangeState)(id, SEL, id, id, long long);                   // v40@0:8@16@24q32
void h_didChangeState(id self, SEL cmd, id match, id player, long long state) {
    COUNT(cGameKitCallback);
    if (!mhnet_mode()) { o_didChangeState(self, cmd, match, player, state); return; }
    if (mhnet_probe::allow(cGameKitCallback)) mhnet_probe::post("gamekit.callback", "mhnet: dropped didChangeState");
}

void (*o_didFail)(id, SEL, id, id);                                     // v32@0:8@16@24
void h_didFail(id self, SEL cmd, id match, id error) {
    COUNT(cGameKitCallback);
    if (!mhnet_mode()) { o_didFail(self, cmd, match, error); return; }
    if (mhnet_probe::allow(cGameKitCallback)) mhnet_probe::post("gamekit.callback", "mhnet: dropped didFailWithError");
}

void (*o_deletePlayer)(id, SEL, const char*);                           // v24@0:8r*16
void h_deletePlayer(id self, SEL cmd, const char* name) {
    COUNT(cDeletePlayer);
    if (Adapter* a = mhnet_mode()) {
        // Phase 2 decision diagnostics: every game deletion with its original caller and what the
        // PRO-projected roster did with it (never rate-limited away: deletions are rare).
        const auto d=a->delete_player(name,delete_caller(__builtin_extract_return_addr(__builtin_return_address(0))));
        // The peer is identified by its roster slot, never by MAC (log privacy rule).
        char text[64];
        std::snprintf(text,sizeof text,"%s %s",delete_caller_name(d.caller),delete_outcome_name(d.outcome));
        const Field f[]={{"caller",static_cast<long long>(d.caller)},{"outcome",static_cast<long long>(d.outcome)},
                         {"slot",static_cast<long long>(d.slot)},{"decoded",d.decoded?1:0},{"roster",static_cast<long long>(d.roster_count)}};
        mhnet_probe::post("game.delete",f,text);
    } else o_deletePlayer(self, cmd, name);
}

void (*o_deleteAllPlayerPerson)(id, SEL);                               // v16@0:8
void h_deleteAllPlayerPerson(id self, SEL cmd) {
    COUNT(cDeleteAll);
    if (Adapter* a = mhnet_mode()) a->delete_all_player_person(); else o_deleteAllPlayerPerson(self, cmd);
}

void (*o_getMatchPlayers)(id, SEL, MatchingInfo*);                      // v24@0:8^{gcMatchingInfo=[4{gcPersonInfo=[16c]}]I}16
void h_getMatchPlayers(id self, SEL cmd, MatchingInfo* out) {
    COUNT(cGetMatchPlayers);
    if (Adapter* a = mhnet_mode()) a->get_match_players(out); else o_getMatchPlayers(self, cmd, out);   // Exactly 68 bytes.
}

bool (*o_matchingFlg)(id, SEL);                                         // B16@0:8
bool h_matchingFlg(id self, SEL cmd) {
    COUNT(cMatchingFlg);
    Adapter* a = mhnet_mode();
    return a ? a->matching_flg() : o_matchingFlg(self, cmd);
}

int (*o_UdpOpen)(id, SEL);                                              // i16@0:8
int h_UdpOpen(id self, SEL cmd) {
    COUNT(cUdpOpen);
    Adapter* a = mhnet_mode();
    if (!a) return o_UdpOpen(self, cmd);
    if (Runtime* r = runtime(); r && r->lobby_in && (r->lobby_mode.load() == static_cast<int>(LobbyUdpMode::receive_only) || r->lobby_mode.load() == static_cast<int>(LobbyUdpMode::bidirectional))) {
        const int result = a->udp_open(); wake_owner(); return result;
    }
    return a->udp_open();
}

void (*o_UdpClose)(id, SEL, int);                                       // v20@0:8i16
void h_UdpClose(id self, SEL cmd, int handle) {
    COUNT(cUdpClose);
    Adapter* a = mhnet_mode();
    if (!a) { o_UdpClose(self, cmd, handle); return; }
    // Stage 4C.3C (review refinement 4): the native refcount contract. When the count reaches
    // zero the game's UDP state is logically closed: pending inbound entries are discarded at
    // once (mirroring the original's flush) so nothing queued before the close can deliver
    // after a reopen; the owner drops entries at enqueue while the count is zero.
    if (Runtime* r = runtime(); r && r->lobby_in && (r->lobby_mode.load() == static_cast<int>(LobbyUdpMode::receive_only) || r->lobby_mode.load() == static_cast<int>(LobbyUdpMode::bidirectional))) {
        const auto closed = a->close_udp_transaction();
        r->lobby_rx_closed_flushed.fetch_add(closed.flushed);
        wake_owner();
        return;
    }
    (void)a->udp_close();
}

std::size_t data_length(id data) {
    if (!data || ![data isKindOfClass:[NSData class]]) return 0;
    return [static_cast<NSData*>(data) length];
}

// Stage 4C.3B native send (dry run). Game-facing results mirror the originals (0x1004558DC /
// 0x100455994): -1 when not matched; 1 for a datagram that cannot be accepted (malformed or
// non-type-0 envelope, a port other than 10000, an empty or oversized payload, a destination that
// is not an admitted remote, a full or closed queue); 0 once the payload is copied into the
// bounded queue (local acceptance only, like GameKit's unreliable mode). Later failures
// (translation, peer departure) are counted on the owner thread and never reported to the game.
// `player` == nil means sendUDPALL (broadcast).
int lobby_send(Runtime* r, Adapter* a, id data, id player) {
    LobbyHookStats& hs = r->lobby_hooks;
    if (!a->matching_flg()) { ++hs.unmatched; return -1; }
    if (!data || ![data isKindOfClass:[NSData class]]) { ++hs.malformed; return 1; }
    NSData* d = static_cast<NSData*>(data);
    const std::size_t length = [d length];
    const auto* bytes = static_cast<const std::uint8_t*>([d bytes]);
    // Envelope written by wrapper 0x100456D44: [0] type 0, [1] unwritten, [2..3] port LE.
    if (length < 4 || !bytes) { ++hs.malformed; return 1; }
    if (bytes[0] != 0) { ++hs.unsupported_type; return 1; }
    const unsigned port = static_cast<unsigned>(bytes[2]) | (static_cast<unsigned>(bytes[3]) << 8);
    // Stage 4D.2C: QuestNet gameplay datagrams use their own queue; the Session filter decides
    // what is carried. Without questnet, port 20001 stays refused exactly as before.
    const bool gameplay = port == 20001 && r->questnet.load() && r->gameplay_out;
    if (port != kLobbyPort && !gameplay) { ++hs.unsupported_port; return 1; }
    const std::size_t size = length - 4;
    if (size == 0) { ++hs.malformed; return 1; }
    if (size > kLobbyEntryBytes) { ++hs.too_large; return 1; }
    MacAddress destination = kBroadcastMac;
    if (player) {
        if (![player isKindOfClass:[NSString class]]) { ++hs.bad_destination; return 1; }
        const char* text = [static_cast<NSString*>(player) UTF8String];
        if (!text || ::strnlen(text, 17) != 12) { ++hs.bad_destination; return 1; }
        NativePeerAlias alias{}; std::memcpy(alias.data(), text, 12);
        if (decode_unicast(alias, destination) != Status::ok) { ++hs.bad_destination; return 1; }
    }
    const auto admitted = a->admit_outbound(destination, bytes + 4, size, r->clock->now_ms(), static_cast<std::uint16_t>(port));
    switch (admitted) {
    case OutboundAdmission::ok: ++hs.accepted; wake_owner(); return 0;
    case OutboundAdmission::unmatched: ++hs.unmatched; return -1;
    case OutboundAdmission::invalid: ++hs.bad_destination; return 1;
    case OutboundAdmission::full: ++hs.full; return 1;
    case OutboundAdmission::closed: ++hs.closed; return 1;
    case OutboundAdmission::too_large: ++hs.too_large; return 1;
    }
    return 1;
}

// Stage 4C.3C: effective receive-only mode with an inbound queue.
bool lobby_receive_mode(Runtime* r) noexcept {
    return r && r->lobby_in && (r->lobby_mode.load() == static_cast<int>(LobbyUdpMode::receive_only) || r->lobby_mode.load() == static_cast<int>(LobbyUdpMode::bidirectional));
}

// All experimental modes admit through the same bounded queue. Only bidirectional can send.
bool lobby_outbound_active(Runtime* r) noexcept {
    return r && r->lobby_out && (r->lobby_mode.load() == static_cast<int>(LobbyUdpMode::dry_run) ||
                                 r->lobby_mode.load() == static_cast<int>(LobbyUdpMode::receive_only) ||
                                 r->lobby_mode.load() == static_cast<int>(LobbyUdpMode::bidirectional));
}

int (*o_sendUDP)(id, SEL, id, id);                                      // i32@0:8@16@24
int h_sendUDP(id self, SEL cmd, id data, id player) {
    COUNT(cSend);
    Adapter* a = mhnet_mode();
    if (!a) return o_sendUDP(self, cmd, data, player);
    if (Runtime* r = runtime(); lobby_outbound_active(r)) return lobby_send(r, a, data, player ? player : [NSNull null]);
    const std::size_t length = data_length(data);                      // Objective-C call outside any adapter lock.
    const int r = a->send_udp(length);                                  // Accepted and dropped: UDP inactive.
    if (mhnet_probe::allow(cSend)) post_value("udp.dropped", "len", static_cast<long long>(length));
    return r;
}

int (*o_sendUDPALL)(id, SEL, id);                                       // i24@0:8@16
int h_sendUDPALL(id self, SEL cmd, id data) {
    COUNT(cSend);
    Adapter* a = mhnet_mode();
    if (!a) return o_sendUDPALL(self, cmd, data);
    if (Runtime* r = runtime(); lobby_outbound_active(r)) return lobby_send(r, a, data, nil);
    const std::size_t length = data_length(data);
    const int r = a->send_udp(length);
    if (mhnet_probe::allow(cSend)) post_value("udp.dropped", "len", static_cast<long long>(length));
    return r;
}

void (*o_didReceiveData)(id, SEL, id, id, id);                          // v40@0:8@16@24@32
void h_didReceiveData(id self, SEL cmd, id match, id data, id player) {
    COUNT(cGameKitCallback);
    if (!mhnet_mode()) { o_didReceiveData(self, cmd, match, data, player); return; }
    if (mhnet_probe::allow(cGameKitCallback)) mhnet_probe::post("gamekit.callback", "mhnet: dropped didReceiveData");
}

int (*o_receiveUDP)(id, SEL, void*, int, char*, unsigned short*);        // i44@0:8^v16i24*28^S36
int h_receiveUDP(id self, SEL cmd, void* buffer, int max_length, char* sender, unsigned short* port) {
    COUNT(cReceive);
    Adapter* a = mhnet_mode();
    if (!a) return o_receiveUDP(self, cmd, buffer, max_length, sender, port);
    // Stage 4C.3C: native delivery through the verified §9.6 contract — exact min(size,
    // maxLength) truncation, 16-byte sender alias, logical port, no envelope. Delivery is
    // eligible only while the game's UDP refcount is nonzero (§9.6 `_handleUDP` mirroring):
    // final close flushes synchronously; an unacknowledged context never copies caller data.
    if (Runtime* r = runtime(); lobby_receive_mode(r)) {
        // Adapter -> queue synchronizes eligibility, epoch, pop and copy. A close waits for
        // in-progress delivery and flushes entries that were not already delivered.
        FidelityReceipt receipt;
        const bool fidelity = r->fidelity_writer != nullptr;
        int result = a->deliver_receive(*r->lobby_in, buffer, max_length, sender, port, r->lobby_rx, fidelity ? &receipt : nullptr);
        if(result>0) mhnet::registration_note("registration.delivered",static_cast<const std::uint8_t*>(buffer),
            static_cast<std::size_t>(result),true,a->generation(),{},0,0,0,0,0,0,port?*port:0,port?*port:0);
        if (result >= 8 && buffer && port && *port == 10000) {
            const auto* b = static_cast<const unsigned char*>(buffer);
            for (std::size_t off = 4; off + 30 <= static_cast<std::size_t>(result);) {
                const unsigned length = 30 + ((static_cast<unsigned>(b[off+4]) << 8) | b[off+5]);
                if (length > static_cast<std::size_t>(result) - off) break;
                const unsigned key = (static_cast<unsigned>(b[off+2]) << 8) | b[off+3];
                if (key == 0x6202 && length >= 30) {
                    const unsigned status = (static_cast<unsigned>(b[off+8]) << 8) | b[off+9];
                    const Field f[] = {{"gen", static_cast<long long>(a->generation())}, {"status", status},
                        {"bytes", length}, {"offset", static_cast<long long>(off)}, {"hall_full", status == 0x8072 ? 1 : 0}};
                    mhnet_probe::post("hall.admission_response", f, "native delivery; original game decides admission");
                }
                if ((key >> 8) == 0x66 || (key >> 8) == 0x67) {
                    const Field f[] = {{"key", key}, {"bytes", length}, {"offset", static_cast<long long>(off)}};
                    mhnet_probe::post("questboard.in", f, "native delivery");
                }
                off += length;
            }
        }
        if (fidelity && receipt.observation) {
#ifdef MHNET_NATIVE_TESTING
            if (r->fidelity_output_hook) r->fidelity_output_hook(buffer, result, sender, port);
#endif
            r->fidelity_writer->capture.observe(receipt, result, max_length, buffer, sender, port, r->clock->now_ms());
            r->fidelity_writer->publish();
        }
        return result;
    }
    return a->receive_udp();   // MHNet dry_run/disabled: 0, nothing written.
}

void (*o_matchEnd)(id, SEL);                                            // v16@0:8
void h_matchEnd(id self, SEL cmd) {
    COUNT(cMatchEnd);
    Adapter* a = mhnet_mode();
    if (!a) { o_matchEnd(self, cmd); return; }
    mhnet_hunter::error_teardown();
    a->match_end();
    mhnet_probe::post("matchEnd");
    kick();
}

void (*o_matchCancel)(id, SEL);                                         // v16@0:8
void h_matchCancel(id self, SEL cmd) {
    COUNT(cMatchCancel);
    Adapter* a = mhnet_mode();
    if (!a) { o_matchCancel(self, cmd); return; }
    mhnet_hunter::error_cancel();
    a->match_cancel();
    mhnet_probe::post("matchCancel");
    kick();
}

void (*o_disconnect)(id, SEL);                                          // v16@0:8
void h_disconnect(id self, SEL cmd) {
    COUNT(cInert);
    if (Adapter* a = mhnet_mode()) a->disconnect(); else o_disconnect(self, cmd);
}

void (*o_setForceDisconnect)(id, SEL, bool);                            // v20@0:8B16
void h_setForceDisconnect(id self, SEL cmd, bool value) {
    COUNT(cSetForceDisconnect);
    Adapter* a = mhnet_mode();
    if (!a) { o_setForceDisconnect(self, cmd, value); return; }
    note_change(g_force, value ? 1 : 0, "setForceDisconnectFlg", cSetForceDisconnect);
    a->set_force_disconnect_flg(value);
    if (value) kick();
}

// Gameplay TCP in MHNet mode. Without QuestNet: the original "not available" values; out-parameters
// (sender, port, recvdata, recvlen) are never touched. With QuestNet (Stage 4D.2C): the four
// NativeStreamSlots with the original GameCenterSupport return contract; the owner thread connects
// them to Session PTP handles. matchingFlg gates connect/accept/send/recv like the originals.
void tcp_note(const char* name, int r) {
    if (mhnet_probe::allow(cTcp)) { const Field f[] = {{"result", r}}; mhnet_probe::post("tcp.unsupported", f, name); }
}
NativeStreamSlots* questnet_streams() {
    Runtime* r = runtime();
    return r && r->questnet.load() ? r->streams.get() : nullptr;
}
int (*o_TcpOpen)(id, SEL, const char*, unsigned short);                 // i28@0:8r*16S24
int h_TcpOpen(id self, SEL cmd, const char* peer, unsigned short port) {
    COUNT(cTcp);
    Adapter* a = mhnet_mode();
    if (!a) return o_TcpOpen(self, cmd, peer, port);
    if (auto* s = questnet_streams()) { const int r = s->open(peer, port, a->generation()); wake_owner(); return r; }
    const int r = a->tcp_open(); tcp_note("TcpOpen", r); return r;
}
void (*o_TcpClose)(id, SEL, int);                                       // v20@0:8i16
void h_TcpClose(id self, SEL cmd, int slot) {
    COUNT(cTcp);
    Adapter* a = mhnet_mode();
    if (!a) { o_TcpClose(self, cmd, slot); return; }
    if (auto* s = questnet_streams()) { s->close(slot); wake_owner(); return; }
    a->tcp_close();
}
int (*o_TcpConnect)(id, SEL, int);                                      // i20@0:8i16
int h_TcpConnect(id self, SEL cmd, int slot) {
    COUNT(cTcp);
    Adapter* a = mhnet_mode();
    if (!a) return o_TcpConnect(self, cmd, slot);
    if (auto* s = questnet_streams()) { const int r = s->connect(slot, a->matching_flg()); if (r == 0) wake_owner(); return r; }
    const int r = a->tcp_connect(); tcp_note("TcpConnect", r); return r;
}
int (*o_TcpListen)(id, SEL, unsigned short);                            // i20@0:8S16
int h_TcpListen(id self, SEL cmd, unsigned short port) {
    COUNT(cTcp);
    Adapter* a = mhnet_mode();
    if (!a) return o_TcpListen(self, cmd, port);
    if (auto* s = questnet_streams()) { const int r = s->listen(port, a->generation()); wake_owner(); return r; }
    const int r = a->tcp_listen(); tcp_note("TcpListen", r); return r;
}
int (*o_TcpAccept)(id, SEL, int, char*, unsigned short*);               // i36@0:8i16*20^S28
int h_TcpAccept(id self, SEL cmd, int slot, char* sender, unsigned short* port) {
    COUNT(cTcp);
    Adapter* a = mhnet_mode();
    if (!a) return o_TcpAccept(self, cmd, slot, sender, port);
    if (auto* s = questnet_streams()) return s->accept(slot, a->matching_flg(), sender, port);
    const int r = a->tcp_accept(); tcp_note("TcpAccept", r); return r;
}
int (*o_TcpSend)(id, SEL, int, const void*, int);                       // i32@0:8i16r^v20i28
int h_TcpSend(id self, SEL cmd, int slot, const void* data, int length) {
    COUNT(cTcp);
    Adapter* a = mhnet_mode();
    if (!a) return o_TcpSend(self, cmd, slot, data, length);
    if (auto* s = questnet_streams()) { const int r = s->send(slot, a->matching_flg(), data, length); if (r == 0) wake_owner(); return r; }
    const int r = a->tcp_send(); tcp_note("TcpSend", r); return r;
}
int (*o_TcpRecv)(id, SEL, int, void*, int);                             // i32@0:8i16^v20i28
int h_TcpRecv(id self, SEL cmd, int slot, void* data, int length) {
    COUNT(cTcp);
    Adapter* a = mhnet_mode();
    if (!a) return o_TcpRecv(self, cmd, slot, data, length);
    if (auto* s = questnet_streams()) return s->recv(slot, a->matching_flg(), data, length);
    const int r = a->tcp_recv(); tcp_note("TcpRecv", r); return r;
}
#undef COUNT

// ------------------------------------------------------------------------------- installation
struct Spec { const char* selector; const char* types; IMP hook; IMP* original; unsigned channel; };
#define SPEC(sel, types, name, ch) {sel, types, reinterpret_cast<IMP>(h_##name), reinterpret_cast<IMP*>(&o_##name), ch}
// Encodings exactly as in the identified binary's __objc_methlist (Stage 3A metadata); the first
// 25 also installed at runtime on device by the 4C.1B probe (4C.1C).
const Spec kSpecs[] = {
    SPEC("authenticatePlayer", "v16@0:8", authenticatePlayer, cAuthenticatePlayer),
    SPEC("authenticated", "B16@0:8", authenticated, cAuthenticated),
    SPEC("isAuthenticatePlayer", "B16@0:8", isAuthenticatePlayer, cIsAuthenticatePlayer),
    SPEC("localPlayerDidChange:", "v24@0:8@16", localPlayerDidChange, cLocalPlayerDidChange),
    SPEC("matchMaking:", "i20@0:8i16", matchMaking, cInert),
    SPEC("matchAdditional", "v16@0:8", matchAdditional, cInert),
    SPEC("setPlayerGroup:", "v20@0:8I16", setPlayerGroup, cSetPlayerGroup),
    SPEC("setMatchProc:", "v20@0:8i16", setMatchProc, cSetMatchProc),
    SPEC("setMatchOnline:", "v20@0:8B16", setMatchOnline, cSetMatchOnline),
    SPEC("update", "i16@0:8", update, cUpdate),
    SPEC("isFirstMatchMaking", "i16@0:8", isFirstMatchMaking, cIsFirstMatchMaking),
    SPEC("match:player:didChangeState:", "v40@0:8@16@24q32", didChangeState, cGameKitCallback),
    SPEC("match:didFailWithError:", "v32@0:8@16@24", didFail, cGameKitCallback),
    SPEC("deletePlayer:", "v24@0:8r*16", deletePlayer, cDeletePlayer),
    SPEC("deleteAllPlayerPerson", "v16@0:8", deleteAllPlayerPerson, cDeleteAll),
    SPEC("UdpOpen", "i16@0:8", UdpOpen, cUdpOpen),
    SPEC("UdpClose:", "v20@0:8i16", UdpClose, cUdpClose),
    SPEC("sendUDP:playerID:", "i32@0:8@16@24", sendUDP, cSend),
    SPEC("sendUDPALL:", "i24@0:8@16", sendUDPALL, cSend),
    SPEC("match:didReceiveData:fromPlayer:", "v40@0:8@16@24@32", didReceiveData, cGameKitCallback),
    SPEC("receiveUDP:maxLength:sender:recvPort:", "i44@0:8^v16i24*28^S36", receiveUDP, cReceive),
    SPEC("matchEnd", "v16@0:8", matchEnd, cMatchEnd),
    SPEC("matchCancel", "v16@0:8", matchCancel, cMatchCancel),
    SPEC("disconnect", "v16@0:8", disconnect, cInert),
    SPEC("setForceDisconnectFlg:", "v20@0:8B16", setForceDisconnect, cSetForceDisconnect),
    // Stage 4C.2.3 additions (plan §8): metadata-verified, statically.
    SPEC("initMatchMaking", "v16@0:8", initMatchMaking, cInitMatchMaking),
    SPEC("setFirstMatchMakingFlg:", "v20@0:8i16", setFirstMatchMakingFlg, cSetFirstMatchMakingFlg),
    SPEC("matchOnline", "B16@0:8", matchOnline, cMatchOnline),
    SPEC("getMatchPlayers:", "v24@0:8^{gcMatchingInfo=[4{gcPersonInfo=[16c]}]I}16", getMatchPlayers, cGetMatchPlayers),
    SPEC("matchingFlg", "B16@0:8", matchingFlg, cMatchingFlg),
    SPEC("TcpOpen:port:", "i28@0:8r*16S24", TcpOpen, cTcp),
    SPEC("TcpClose:", "v20@0:8i16", TcpClose, cTcp),
    SPEC("TcpConnect:", "i20@0:8i16", TcpConnect, cTcp),
    SPEC("TcpListen:", "i20@0:8S16", TcpListen, cTcp),
    SPEC("TcpAccept:sender:port:", "i36@0:8i16*20^S28", TcpAccept, cTcp),
    SPEC("TcpSend:senddata:sendlen:", "i32@0:8i16r^v20i28", TcpSend, cTcp),
    SPEC("TcpRecv:recvdata:recvlen:", "i32@0:8i16^v20i28", TcpRecv, cTcp),
};
#undef SPEC
constexpr unsigned kSpecCount = sizeof(kSpecs) / sizeof(kSpecs[0]);
static_assert(kSpecCount == 37, "selector set");

std::atomic<bool> g_installed{false};
std::atomic<bool> g_installing{false};
int g_fail_install_at = -1;                        // Host tests only.

Method own_method(Class cls, SEL selector) {
    unsigned count = 0;
    Method* list = class_copyMethodList(cls, &count);
    Method found = nullptr;
    for (unsigned i = 0; i < count; ++i) if (method_getName(list[i]) == selector) { found = list[i]; break; }
    free(list);
    return found;
}

void log_status(const char* detail, MHNetNativeStatus status) {
    const Field f[] = {{"status", status}};
    mhnet_probe::post("install", f, detail);
    os_log(OS_LOG_DEFAULT, "MHNet install status=%d %{public}s", status, detail ? detail : "");
}

const char* channel_name(unsigned c) {
    static const char* const names[cChannelCount] = {
        "authenticatePlayer", "authenticated", "isAuthenticatePlayer", "localPlayerDidChange:", "inert",
        "setPlayerGroup:", "setMatchProc:", "setMatchOnline:", "matchOnline", "update", "isFirstMatchMaking",
        "setFirstMatchMakingFlg:", "initMatchMaking", "gamekit_callbacks", "deletePlayer:", "deleteAllPlayerPerson",
        "getMatchPlayers:", "matchingFlg", "UdpOpen", "UdpClose:", "sendUDP", "receiveUDP", "matchEnd", "matchCancel",
        "setForceDisconnectFlg:", "Tcp", "monitor.adapter", "monitor.owner", "monitor.stats", "monitor.refusals",
        "monitor.start_failure", "lnprobe"};
    return c < cChannelCount ? names[c] : "?";
}

#ifdef MHNET_NATIVE_TESTING
void stop_runtime(Runtime* r) noexcept {
    if (!r) return;
    OwnerThread* o = nullptr;
    { std::lock_guard<std::mutex> l(r->lifecycle); r->shut_down.store(true); o = r->owner.load();
      r->adapter.disable_backend();
      if (r->lobby_out) r->lobby_out->close();
      if (r->gameplay_out) r->gameplay_out->close(); }   // Same critical section as production (L1).
    if (r->probe) r->probe->shutdown();
    if (o) (void)o->stop();                        // Joins the worker.
}
#endif

}  // namespace

extern "C" MHNetNativeStatus mhnet_native_install(const char* class_name) {
    if (g_installed.load()) { log_status("already installed", MHNetNativeAlreadyInstalled); return MHNetNativeAlreadyInstalled; }
    bool expected = false;
    if (!g_installing.compare_exchange_strong(expected, true)) return MHNetNativeAlreadyInstalled;
    Class cls = class_name ? objc_getClass(class_name) : nullptr;
    if (!cls) { g_installing.store(false); log_status("class unavailable; original behaviour untouched", MHNetNativeClassUnavailable); return MHNetNativeClassUnavailable; }
    // Phase 1: verify everything before changing anything.
    Method methods[kSpecCount];
    for (unsigned i = 0; i < kSpecCount; ++i) {
        methods[i] = own_method(cls, sel_registerName(kSpecs[i].selector));
        if (!methods[i]) { g_installing.store(false); log_status(kSpecs[i].selector, MHNetNativeSelectorUnavailable); return MHNetNativeSelectorUnavailable; }
        const char* types = method_getTypeEncoding(methods[i]);
        if (!types || std::strcmp(types, kSpecs[i].types) != 0) {
            g_installing.store(false); log_status(kSpecs[i].selector, MHNetNativeSignatureMismatch); return MHNetNativeSignatureMismatch;
        }
    }
    // Phase 2: save every original, then swap. Runs from the dylib constructor, before the
    // application creates its GameCenterSupport singleton, so no hooked method runs concurrently.
    IMP saved[kSpecCount];
    for (unsigned i = 0; i < kSpecCount; ++i) saved[i] = method_getImplementation(methods[i]);
    for (unsigned i = 0; i < kSpecCount; ++i) *kSpecs[i].original = saved[i];
    unsigned set = 0;
    bool failed = false;
    for (; set < kSpecCount; ++set) {
        if (g_fail_install_at >= 0 && static_cast<int>(set) == g_fail_install_at) { failed = true; break; }
        method_setImplementation(methods[set], kSpecs[set].hook);
        if (method_getImplementation(methods[set]) != kSpecs[set].hook) { failed = true; ++set; break; }
    }
    if (failed) {
        // Roll back every swapped implementation: no partially installed set.
        for (unsigned j = 0; j < set; ++j) method_setImplementation(methods[j], saved[j]);
        g_fail_install_at = -1;
        g_installing.store(false);
        log_status("rolled back", MHNetNativeInstallFailed);
        return MHNetNativeInstallFailed;
    }
    for (unsigned c = 0; c < cChannelCount; ++c) mhnet_probe::set_channel_name(c, channel_name(c));
    g_installed.store(true);
    const Field f[] = {{"status", MHNetNativeInstalled}, {"hooks", kSpecCount}};
    mhnet_probe::post("install", f, class_name);
    os_log(OS_LOG_DEFAULT, "MHNet installed %u hooks on %{public}s", kSpecCount, class_name);
    install_reachability_gate();
    return MHNetNativeInstalled;
}

extern "C" MHNetNativeStatus mhnet_native_initialize(const char* documents) {
    if (!documents) return MHNetNativeLogUnavailable;
    const std::string base(documents);
    mhnet_probe::LogConfig config;
    const auto opened = mhnet_probe::open_log((base + "/MHNetDiagnostics").c_str(), "mhnet-native", config);
    // Stage 4C.3B.3: the log is a capability, never a gate on the multiplayer control plane.
    // `already_open` (a second call in one process) counts as available. Startup availability
    // says nothing about later storage failures: those are already counted, non-blocking
    // drops in the writer (probe_log emit_line).
    const bool diagnostics = opened == mhnet_probe::OpenStatus::ok || opened == mhnet_probe::OpenStatus::already_open;
    mhnet_hunter::configure_error_observer();
    if (diagnostics) {
        const Field f[] = {{"pid", getpid()}, {"main", mhnet_probe::is_main_thread() ? 1 : 0}};
        mhnet_probe::post("loaded", f, kVersion);
        @autoreleasepool { log_info_flags([[NSBundle mainBundle] infoDictionary]); }
    }
    if (!runtime()) {
        try {
#ifndef MHNET_NATIVE_TESTING
            mhnet_provision_missing(base);
#endif
            g_steady = new SteadyClock();
            auto* r = new Runtime(base + "/MHNetConfig/mhnet.json", *g_steady);
            r->capture_directory = base + "/MHNetCapture";
            @autoreleasepool {   // I1: optional fallback list shipped in the app bundle (added by I8 packaging).
                NSString* bundled = [[NSBundle mainBundle] pathForResource:@"mhnet-official-servers" ofType:@"json"];
                if (bundled) r->bundled_server_list_path = [bundled fileSystemRepresentation];
            }
            r->diagnostics_available = diagnostics;          // Before any 'active' claim (refinement 1).
            r->diagnostics_status = static_cast<int>(opened);
            r->init_probe();
            g_runtime.store(r, std::memory_order_release);
#ifndef MHNET_NATIVE_TESTING
            mhnet_settings_install(r->config_path, r->bundled_server_list_path, []() {
                Runtime* current = runtime(); return current && current->adapter.outstanding() == 0;
            });
#endif
        } catch (...) {
            // Fail closed, unchanged: no runtime, no hooks, the game is untouched.
            if (diagnostics) mhnet_probe::post("runtime", "unavailable; no hooks installed");
            else os_log(OS_LOG_DEFAULT, "MHNet runtime unavailable; no hooks installed");
            mhnet_probe::start_writer();
            return MHNetNativeRuntimeUnavailable;
        }
    }
    // The startup capability is decided once (runtime creation); the recorded status always
    // reflects the most recent initialize attempt, so refusals are distinguishable.
    if (Runtime* r = runtime()) r->diagnostics_status = static_cast<int>(opened);
    const MHNetNativeStatus status = mhnet_native_install("GameCenterSupport");
    if (diagnostics) {
        mhnet_probe::start_writer();
        mhnet_probe::flush_wait(250);
    }
    // Refinements 1 and 2: this breadcrumb is emitted only after the runtime exists and the
    // transactional installation has succeeded, and it claims only that — hooks installed and
    // diagnostics unavailable. Whether MHNet is selected still depends on configuration
    // validation at the first authenticatePlayer, exactly as with diagnostics available.
    // A refused log never masks a hard failure: class/selector/signature/install errors are
    // returned unchanged (each also has its own os_log line from mhnet_native_install).
    if ((status == MHNetNativeInstalled || status == MHNetNativeAlreadyInstalled) && !diagnostics) {
        os_log(OS_LOG_DEFAULT, "MHNet %{public}s: hooks installed; diagnostic log refused (%{public}s); multiplayer unaffected",
               kVersion, mhnet_probe::open_status_name(opened));
        return MHNetNativeDiagnosticsUnavailable;
    }
    return status;
}

extern "C" void mhnet_native_shutdown(void) {
    Runtime* r = runtime();
    if (!r) return;
    mhnet_hunter::poll(r->clock->now_ms(), 0, false);
    OwnerThread* owner = nullptr;
    bool first = false;
    {
        // Waits for an in-flight owner startup to finish publishing; afterwards no owner can be
        // created. The Adapter refuses every later hall entry (nothing queued or issued).
        std::lock_guard<std::mutex> lifecycle(r->lifecycle);
        first = !r->shut_down.exchange(true);
        owner = r->owner.load(std::memory_order_acquire);
        r->adapter.disable_backend();
        // Stage 4C.3B.1 (review L1): close the outgoing lobby queue inside the same critical
        // section, immediately after the backend is disabled, so no datagram can be accepted
        // after permanent shutdown. Lock order: lifecycle -> Adapter state lock (disable_backend,
        // released) -> queue leaf lock (close). The queue lock is never held across another lock
        // and no path takes it before lifecycle, so this ordering cannot invert. Entries already
        // dequeued by the owner run to completion on the owner thread (translated or rejected,
        // still counted); entries still queued are discarded and counted as flushed.
        if (r->lobby_out) r->lobby_out->close();
        if (r->gameplay_out) r->gameplay_out->close();
    }
    if (first) mhnet_probe::post("backend.shutdown", "permanent");
    // Outside the lifecycle lock (it joins the worker). Every caller, including a repeated or
    // concurrent one, returns only after the worker has stopped (OwnerThread serializes stop()).
    if (r->probe) r->probe->shutdown();            // Cancels a running diagnostic probe.
    if (owner) (void)owner->stop();                // Never on the worker.
    monitor();
}

extern "C" unsigned mhnet_native_selector_count(void) { return kSpecCount; }
extern "C" const char* mhnet_native_selector_name(unsigned i) { return i < kSpecCount ? kSpecs[i].selector : nullptr; }
extern "C" const char* mhnet_native_selector_types(unsigned i) { return i < kSpecCount ? kSpecs[i].types : nullptr; }
extern "C" const char* mhnet_native_version(void) { return kVersion; }

#ifdef MHNET_NATIVE_TESTING
SendFidelity* mhnet_native_test_send_fidelity() {
    auto* r=runtime(); return r && r->send_fidelity_writer ? &r->send_fidelity_writer->capture : nullptr;
}
ReceiveFidelity* mhnet_native_test_fidelity() {
    auto* r = runtime(); return r && r->fidelity_writer ? &r->fidelity_writer->capture : nullptr;
}
bool mhnet_native_test_open_log(const char* directory) {
    mhnet_probe::LogConfig config;
    const auto s = mhnet_probe::open_log(directory, "mhnet-native", config);
    if (s == mhnet_probe::OpenStatus::ok) mhnet_probe::start_writer();
    return s == mhnet_probe::OpenStatus::ok || s == mhnet_probe::OpenStatus::already_open;
}
bool mhnet_native_test_reset_runtime(const MHNetNativeTestEnvironment& e) {
    static SteadyClock steady;
    stop_runtime(runtime());                        // Previous runtime: permanently shut down, leaked.
    auto* r = new Runtime(e.config_path, e.clock ? *e.clock : steady);
    r->environment = OwnerEnvironment{e.calls, e.interfaces};
    r->environment.resolver = e.resolver;           // I5: nullptr = the POSIX resolver.
    r->owner_options = e.owner; r->thread_options = e.thread; r->fail_owner_start = e.fail_owner_start;
    r->before_owner_start = e.before_owner_start;
    r->probe_backend = e.probe_backend;
    r->app_active.store(e.foreground);
    r->capture_directory = e.capture_directory;
    r->lobby_tap.test_hook = e.lobby_tap_hook;
    r->fidelity_output_hook = e.fidelity_output_hook;
    r->send_fidelity_test_write = e.send_fidelity_write; r->send_fidelity_before_write = e.send_fidelity_before_write;
    r->fidelity_test_write = e.fidelity_write; r->fidelity_before_write = e.fidelity_before_write;
    // Stage 4C.3B.3: mirror the production startup decision — diagnostics availability is the
    // live logger state at (re)initialization time.
    r->diagnostics_available = mhnet_probe::is_open();
    r->diagnostics_status = r->diagnostics_available ? static_cast<int>(mhnet_probe::OpenStatus::ok) : -1;
    // Stage 4C.3C: the effective lobby mode and the UDP syscall seam for this test runtime.
    r->environment.lobby_mode = e.lobby_mode;
    r->environment.udp_calls = e.udp_calls;
    r->lobby_mode.store(static_cast<int>(e.lobby_mode));
    if (e.lobby_mode == LobbyUdpMode::dry_run || e.lobby_mode == LobbyUdpMode::receive_only || e.lobby_mode == LobbyUdpMode::bidirectional) {
        r->lobby_out.reset(new OutboundLobbyQueue(32));
        r->lobby_in.reset(new InboundLobbyQueue(64));
        r->environment.lobby_outbound = r->lobby_out.get();
        r->environment.lobby_inbound = r->lobby_in.get();
        r->environment.lobby_tap = &r->lobby_tap;
    }
    if (e.questnet && e.lobby_mode == LobbyUdpMode::bidirectional) {
        r->gameplay_out.reset(new OutboundLobbyQueue(32));
        r->streams.reset(new NativeStreamSlots());
        r->environment.questnet = true; r->environment.gameplay_outbound = r->gameplay_out.get();
        r->environment.streams = r->streams.get(); r->environment.tcp_calls = e.tcp_calls;
        r->questnet.store(true);
    }
    { mhnet_native::ProbeOptions o; if (e.probe_timeout_ms) o.timeout_ms = e.probe_timeout_ms; r->init_probe(o); }
    g_runtime.store(r, std::memory_order_release);
    { std::lock_guard<std::mutex> l(g_monitor_mutex); g_monitor = Monitor{}; }
    return true;
}
Adapter* mhnet_native_test_adapter() { Runtime* r = runtime(); return r ? &r->adapter : nullptr; }
OwnerThread* mhnet_native_test_owner() { Runtime* r = runtime(); return r ? r->owner.load() : nullptr; }
void mhnet_native_test_fail_install_at(int index) { g_fail_install_at = index; }
void mhnet_native_test_monitor() { monitor(); }
void mhnet_native_test_set_foreground(bool active) { if (Runtime* r = runtime()) r->app_active.store(active); }
mhnet_native::LocalNetworkProbe* mhnet_native_test_probe() { Runtime* r = runtime(); return r ? r->probe.get() : nullptr; }
void mhnet_native_test_log_info(const void* dictionary) { log_info_flags((NSDictionary*)dictionary); }
// Stage 4C.3B.3: the current runtime's startup diagnostics capability, and the OpenStatus of
// the initialize-time attempt (the production path sets both once; resets mirror is_open()).
bool mhnet_native_test_diagnostics_available() { Runtime* r = runtime(); return r && r->diagnostics_available; }
int mhnet_native_test_reachability(const char* host, std::uint32_t* flags, unsigned* overrides) {
    if (!resolve_sc()) return -1;
    void* ref = h_sc_create(nullptr, host);
    if (!ref) return -1;
    const int ok = h_sc_flags(ref, flags);
    CFRelease(ref);
    if (overrides) *overrides = g_gate_overrides.load();
    return ok;
}
int mhnet_native_test_diagnostics_status() { Runtime* r = runtime(); return r ? r->diagnostics_status : -1; }
MHNetNativeLobbyTestView mhnet_native_test_lobby() {
    MHNetNativeLobbyTestView v;
    Runtime* r = runtime();
    if (!r) return v;
    v.effective_mode = static_cast<LobbyUdpMode>(r->lobby_mode.load());
    v.outbound = r->lobby_out.get(); v.inbound = r->lobby_in.get();
    const LobbyHookStats& h = r->lobby_hooks;
    v.accepted = h.accepted; v.unmatched = h.unmatched; v.malformed = h.malformed; v.unsupported_type = h.unsupported_type;
    v.unsupported_port = h.unsupported_port; v.bad_destination = h.bad_destination; v.full = h.full; v.closed = h.closed;
    v.too_large = h.too_large;
    v.capture_records = r->lobby_tap.capture.records; v.capture_bytes = r->lobby_tap.capture.written;
    v.capture_dropped = r->lobby_tap.capture.dropped;
    // Stage 4C.3C receive-only counters. Native delivery uses the coherent Adapter ledger;
    // the remaining owner/tap test observations require an idle owner (stepped or stopped).
    const NativeReceiveSnapshot rx = r->adapter.receive_ledger(r->lobby_rx).receive;
    v.rx_delivered = rx.delivered; v.rx_truncated = rx.truncated; v.rx_empty = rx.empty; v.rx_stale = rx.stale;
    v.rx_ref_zero = rx.ref_zero_discard; v.rx_closed_flushed = r->lobby_rx_closed_flushed.load();
    if (OwnerThread* o = r->owner.load()) {
        const OwnerStats& s = o->stats();
        v.owner_rx_bridge = s.lobby_rx_bridge; v.owner_rx_enqueued = s.lobby_rx_enqueued;
        v.owner_rx_rejected = s.lobby_rx_rejected; v.owner_rx_no_peer = s.lobby_rx_no_peer;
        v.owner_rx_udp_closed = s.lobby_rx_udp_closed; v.owner_rx_queue_full = s.lobby_rx_queue_full;
        v.owner_in_flushed = s.lobby_in_flushed;
        v.udp_opens = s.udp_opens; v.udp_open_failures = s.udp_open_failures;
        v.udp_graceful_closes = s.udp_graceful_closes; v.udp_forced_closes = s.udp_forced_closes;
        v.udp_uncertain_closes = s.udp_uncertain_closes;
        v.udp_bridge_open = o->view().udp_bridge_open;
    }
    return v;
}
void mhnet_native_test_inject_capture_write(std::function<ssize_t(int, const void*, std::size_t)> write) {
    g_capture_inject.write = std::move(write);
}
void mhnet_native_test_inject_capture_truncate(std::function<int(int, off_t)> ftruncate) {
    g_capture_inject.ftruncate = std::move(ftruncate);
}
#endif

#ifndef MHNET_NATIVE_NO_CONSTRUCTOR
namespace {
// Lifecycle observers run on the posting (main) thread. Background: the game's own cancel
// wrapper (0x100456BC4, called by -[AppDelegate applicationDidEnterBackground:]) cancels the
// attempt through the hooks; here the owner is only woken, never stopped or destroyed.
// Termination: permanent shutdown. Log flushes are bounded (250 ms).
void observe(NSString* name, void (^action)(void)) {
    [[NSNotificationCenter defaultCenter] addObserverForName:name object:nil queue:nil usingBlock:^(NSNotification*) {
        mhnet_probe::post("app.lifecycle", [name UTF8String]);
        action();
    }];
}
}  // namespace

__attribute__((constructor)) static void mhnet_native_constructor() {
    @autoreleasepool {
        NSString* documents = [NSHomeDirectory() stringByAppendingPathComponent:@"Documents"];
        const MHNetNativeStatus s = mhnet_native_initialize([documents fileSystemRepresentation]);
        // Stage 4C.3B.3: lifecycle observers follow successful hook installation, with or
        // without diagnostics. Only hard integration failures skip them.
        if (s != MHNetNativeInstalled && s != MHNetNativeAlreadyInstalled && s != MHNetNativeDiagnosticsUnavailable) return;
        observe(@"UIApplicationDidBecomeActiveNotification", ^{ if (Runtime* r = runtime()) r->app_active.store(true); });
        observe(@"UIApplicationWillResignActiveNotification", ^{ if (Runtime* r = runtime()) r->app_active.store(false); });
        observe(@"UIApplicationDidEnterBackgroundNotification", ^{ if (Runtime* r = runtime()) r->app_active.store(false); wake_owner(); monitor(); mhnet_probe::flush_wait(250); });
        observe(@"UIApplicationWillEnterForegroundNotification", ^{ monitor(); mhnet_probe::flush_async(); });
        observe(@"UIApplicationWillTerminateNotification", ^{ mhnet_native_shutdown(); mhnet_probe::flush_wait(250); });
    }
}
#endif

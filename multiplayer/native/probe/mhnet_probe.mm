// Stage 4C.1B logging-only GameCenterSupport probe for MHFU iOS 1.00.11.
//
// Observes a selected subset of -[GameCenterSupport ...] methods. Every hook calls the
// saved original implementation exactly once with unchanged arguments and returns its
// result unchanged. Nothing here creates GameKit objects, changes game state, opens a
// network connection, or retains game buffers. Built with manual reference counting
// (-fno-objc-arc) so no retain/release is added around forwarded arguments.
//
// Installation is all-or-nothing: the class must exist, and every selected selector must be
// implemented by the class itself with exactly the type encoding recorded from the
// identified binary's Objective-C metadata. Otherwise no hook is installed.
#import <Foundation/Foundation.h>
#include <objc/runtime.h>
#include <os/log.h>
#include <stdlib.h>

#include <atomic>
#include <cstring>

#include "mhnet_probe.h"
#include "probe_log.h"

#if __has_feature(objc_arc)
#error "mhnet_probe.mm must be compiled with -fno-objc-arc"
#endif

using mhnet_probe::Field;

namespace {

constexpr const char* kVersion = "4C.2.0-1";

// Channels for rate limiting and summaries; order matches kSpecs.
enum Channel : unsigned {
    kAuthenticatePlayer, kAuthenticated, kIsAuthenticatePlayer, kLocalPlayerDidChange,
    kMatchMaking, kMatchAdditional, kSetPlayerGroup, kSetMatchProc, kSetMatchOnline,
    kUpdate, kIsFirstMatchMaking, kDidChangeState, kDidFail, kDeletePlayer,
    kDeleteAllPlayerPerson, kUdpOpen, kUdpClose, kSendUDP, kSendUDPALL, kDidReceiveData,
    kReceiveUDP, kMatchEnd, kMatchCancel, kDisconnect, kSetForceDisconnect, kChannelCount
};
static_assert(kChannelCount <= mhnet_probe::kChannels, "too many channels");

// Reentrancy depth per thread and per hooked selector: a nested call of the same method
// still forwards to the original, but only its outermost call is logged. Calls between
// different hooked methods (for example update -> matchCancel) are each logged.
__thread int t_depth[kChannelCount];
struct Scope {
    explicit Scope(unsigned channel) : channel_(channel) {
        ++t_depth[channel_];
        mhnet_probe::count_call(channel_);
    }
    ~Scope() { --t_depth[channel_]; }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    bool outermost() const { return t_depth[channel_] == 1; }
private:
    unsigned channel_;
};

constexpr int kUnset = 0x7fffffff;

// Change-only state tracking. `recorded` is the last value actually written to the log;
// a transition that is rate-limited leaves `recorded` unchanged, so the current value is
// recorded as soon as the channel's bucket allows again (with a "gap" marker, because
// intermediate values may have been skipped). Not every intermediate state is recorded.
struct StateTrack {
    std::atomic<int> recorded{kUnset};
    std::atomic<bool> gap{false};
};
StateTrack g_last_update, g_last_first, g_last_proc, g_last_auth, g_last_live_auth, g_last_force;

// ---------------------------------------------------------------------------------------
// Bounded packet metadata. Reads at most `size` bytes of a buffer that is valid for the
// duration of the hooked call; nothing is retained and no payload bytes are logged.
struct PacketMeta {
    long long envelope_type = -1, port = -1;   // GameKit envelope: byte 0, bytes 2..3 LE.
    long long family = -1, kind = -1, key = -1, records = 0;
    const char* layout = "short";
};

unsigned be16(const unsigned char* p) { return (static_cast<unsigned>(p[0]) << 8) | p[1]; }

PacketMeta classify(const unsigned char* bytes, std::size_t size, bool envelope) {
    PacketMeta m;
    if (!bytes) return m;
    if (envelope) {
        if (size < 4) return m;
        m.envelope_type = bytes[0];
        m.port = bytes[2] | (bytes[3] << 8);
        bytes += 4;
        size -= 4;
    }
    // Expected native lobby datagram (Stage 3D/4B model, LOBBY_TRANSLATION.md): BE32
    // prefix, then complete records of a 30-byte header (family, kind, BE16 key, BE16 body
    // length, ..., FF FF) followed by the body. Only header fields are read.
    constexpr std::size_t kPrefix = 4, kHeader = 30;
    if (size < kPrefix + kHeader) return m;
    std::size_t at = kPrefix;
    bool ok = true;
    while (at + kHeader <= size && m.records < 64) {
        const unsigned char* h = bytes + at;
        if (m.records == 0) {
            m.family = h[0];
            m.kind = h[1];
            m.key = be16(h + 2);
        }
        if (h[kHeader - 2] != 0xFF || h[kHeader - 1] != 0xFF) { ok = false; break; }
        const std::size_t record = kHeader + be16(h + 4);
        if (at + record > size) { ok = false; break; }
        at += record;
        ++m.records;
    }
    m.layout = (ok && at == size && m.records > 0) ? "native_lobby" : "other";
    return m;
}

void post_packet(const char* name, long long result, std::size_t length, const PacketMeta& m) {
    const Field f[] = {{"len", static_cast<long long>(length)}, {"result", result},
                       {"env", m.envelope_type}, {"port", m.port}, {"family", m.family},
                       {"kind", m.kind}, {"key", m.key}, {"records", m.records}};
    mhnet_probe::post(name, f, 8, m.layout);
}

std::size_t data_length(id data) {
    if (!data || ![data isKindOfClass:[NSData class]]) return 0;
    return [static_cast<NSData*>(data) length];
}

PacketMeta classify_data(id data, bool envelope) {
    if (!data || ![data isKindOfClass:[NSData class]]) return PacketMeta{};
    NSData* d = static_cast<NSData*>(data);
    return classify(static_cast<const unsigned char*>([d bytes]), [d length], envelope);
}

void post_simple(const char* name, const char* key = nullptr, long long value = 0) {
    if (key) {
        const Field f[] = {{key, value}};
        mhnet_probe::post(name, f, 1);
    } else {
        mhnet_probe::post(name);
    }
}

// Change-only logging for polled getters and frequently repeated setters.
void note_change(StateTrack& track, int value, const char* name, unsigned channel) {
    int previous = track.recorded.load();
    if (previous == value) return;
    if (!mhnet_probe::allow(channel)) {
        track.gap.store(true);            // Retried on the next call with a differing value.
        return;
    }
    // Only the thread that advances `recorded` posts, so a value is never logged twice.
    if (!track.recorded.compare_exchange_strong(previous, value)) return;
    const bool gap = track.gap.exchange(false);
    const Field f[] = {{"value", value}, {"previous", previous == kUnset ? -1 : previous}};
    mhnet_probe::post(name, f, 2, previous == kUnset ? "first" : (gap ? "gap" : nullptr));
}

// ---------------------------------------------------------------------------------------
// Hooks. C signatures follow the verified type encodings in kSpecs:
// 'v' void, 'i' int, 'I' unsigned int, 'B' C99 bool, 'q' long long/NSInteger, '@' id,
// '^v' void*, '*' char*, 'r*' const char*, '^S' unsigned short*.

void (*o_authenticatePlayer)(id, SEL);                        // v16@0:8
void h_authenticatePlayer(id self, SEL cmd) {
    Scope s(kAuthenticatePlayer);
    if (s.outermost()) post_simple("authenticatePlayer.begin");
    o_authenticatePlayer(self, cmd);
    if (s.outermost()) post_simple("authenticatePlayer.end");
}

bool (*o_authenticated)(id, SEL);                             // B16@0:8
bool h_authenticated(id self, SEL cmd) {
    Scope s(kAuthenticated);
    const bool r = o_authenticated(self, cmd);
    if (s.outermost()) note_change(g_last_auth, r ? 1 : 0, "authenticated", kAuthenticated);
    return r;
}

bool (*o_isAuthenticatePlayer)(id, SEL);                      // B16@0:8
bool h_isAuthenticatePlayer(id self, SEL cmd) {
    Scope s(kIsAuthenticatePlayer);
    const bool r = o_isAuthenticatePlayer(self, cmd);
    if (s.outermost()) note_change(g_last_live_auth, r ? 1 : 0, "isAuthenticatePlayer", kIsAuthenticatePlayer);
    return r;
}

void (*o_localPlayerDidChange)(id, SEL, id);                  // v24@0:8@16
void h_localPlayerDidChange(id self, SEL cmd, id arg) {
    Scope s(kLocalPlayerDidChange);
    // Logs only whether an argument was passed and its class name; no identifiers.
    if (s.outermost()) mhnet_probe::post("localPlayerDidChange.begin", arg ? object_getClassName(arg) : "nil");
    o_localPlayerDidChange(self, cmd, arg);
    if (s.outermost()) post_simple("localPlayerDidChange.end");
}

int (*o_matchMaking)(id, SEL, int);                           // i20@0:8i16
int h_matchMaking(id self, SEL cmd, int mode) {
    Scope s(kMatchMaking);
    if (s.outermost()) post_simple("matchMaking.begin", "mode", mode);
    const int r = o_matchMaking(self, cmd, mode);
    if (s.outermost()) post_simple("matchMaking.end", "result", r);
    return r;
}

void (*o_matchAdditional)(id, SEL);                           // v16@0:8
void h_matchAdditional(id self, SEL cmd) {
    Scope s(kMatchAdditional);
    if (s.outermost()) post_simple("matchAdditional");
    o_matchAdditional(self, cmd);
}

void (*o_setPlayerGroup)(id, SEL, unsigned int);              // v20@0:8I16
void h_setPlayerGroup(id self, SEL cmd, unsigned int group) {
    Scope s(kSetPlayerGroup);
    // Room selection value as passed by requestEnterHall (not personal data).
    if (s.outermost()) post_simple("setPlayerGroup", "group", group);
    o_setPlayerGroup(self, cmd, group);
}

void (*o_setMatchProc)(id, SEL, int);                         // v20@0:8i16
void h_setMatchProc(id self, SEL cmd, int proc) {
    Scope s(kSetMatchProc);
    if (s.outermost()) note_change(g_last_proc, proc, "setMatchProc", kSetMatchProc);
    o_setMatchProc(self, cmd, proc);
}

void (*o_setMatchOnline)(id, SEL, bool);                      // v20@0:8B16
void h_setMatchOnline(id self, SEL cmd, bool online) {
    Scope s(kSetMatchOnline);
    if (s.outermost() && mhnet_probe::allow(kSetMatchOnline)) post_simple("setMatchOnline", "value", online);
    o_setMatchOnline(self, cmd, online);
}

int (*o_update)(id, SEL);                                     // i16@0:8
int h_update(id self, SEL cmd) {
    Scope s(kUpdate);
    const int r = o_update(self, cmd);
    if (s.outermost()) note_change(g_last_update, r, "update.result", kUpdate);
    return r;
}

int (*o_isFirstMatchMaking)(id, SEL);                         // i16@0:8
int h_isFirstMatchMaking(id self, SEL cmd) {
    Scope s(kIsFirstMatchMaking);
    const int r = o_isFirstMatchMaking(self, cmd);
    if (s.outermost()) note_change(g_last_first, r, "isFirstMatchMaking", kIsFirstMatchMaking);
    return r;
}

void (*o_didChangeState)(id, SEL, id, id, long long);         // v40@0:8@16@24q32
void h_didChangeState(id self, SEL cmd, id match, id player, long long state) {
    Scope s(kDidChangeState);
    if (s.outermost()) {
        const Field f[] = {{"state", state}, {"player", player ? 1 : 0}};
        mhnet_probe::post("match.didChangeState", f, 2);
    }
    o_didChangeState(self, cmd, match, player, state);
}

void (*o_didFail)(id, SEL, id, id);                           // v32@0:8@16@24
void h_didFail(id self, SEL cmd, id match, id error) {
    Scope s(kDidFail);
    if (s.outermost()) {
        long long code = 0;
        const char* domain = "nil";
        if (error && [error isKindOfClass:[NSError class]]) {
            code = [static_cast<NSError*>(error) code];
            domain = [[static_cast<NSError*>(error) domain] UTF8String];
        }
        post_simple("match.didFailWithError", "code", code);
        mhnet_probe::post("match.didFailWithError.domain", domain);
    }
    o_didFail(self, cmd, match, error);
}

void (*o_deletePlayer)(id, SEL, const char*);                 // v24@0:8r*16
void h_deletePlayer(id self, SEL cmd, const char* name) {
    Scope s(kDeletePlayer);
    // The peer name is not logged.
    if (s.outermost()) post_simple("deletePlayer", "named", name ? 1 : 0);
    o_deletePlayer(self, cmd, name);
}

void (*o_deleteAllPlayerPerson)(id, SEL);                     // v16@0:8
void h_deleteAllPlayerPerson(id self, SEL cmd) {
    Scope s(kDeleteAllPlayerPerson);
    if (s.outermost()) post_simple("deleteAllPlayerPerson");
    o_deleteAllPlayerPerson(self, cmd);
}

int (*o_UdpOpen)(id, SEL);                                    // i16@0:8
int h_UdpOpen(id self, SEL cmd) {
    Scope s(kUdpOpen);
    const int r = o_UdpOpen(self, cmd);
    if (s.outermost()) post_simple("UdpOpen", "result", r);
    return r;
}

void (*o_UdpClose)(id, SEL, int);                             // v20@0:8i16
void h_UdpClose(id self, SEL cmd, int handle) {
    Scope s(kUdpClose);
    if (s.outermost()) post_simple("UdpClose", "handle", handle);
    o_UdpClose(self, cmd, handle);
}

int (*o_sendUDP)(id, SEL, id, id);                            // i32@0:8@16@24
int h_sendUDP(id self, SEL cmd, id data, id player) {
    Scope s(kSendUDP);
    const bool log = s.outermost() && mhnet_probe::allow(kSendUDP);
    // Metadata is read before forwarding, while the caller's data is certainly valid.
    // The destination player ID is never read or logged.
    const PacketMeta m = log ? classify_data(data, true) : PacketMeta{};
    const std::size_t length = log ? data_length(data) : 0;
    const int r = o_sendUDP(self, cmd, data, player);
    if (log) post_packet("send.unicast", r, length, m);
    return r;
}

int (*o_sendUDPALL)(id, SEL, id);                             // i24@0:8@16
int h_sendUDPALL(id self, SEL cmd, id data) {
    Scope s(kSendUDPALL);
    const bool log = s.outermost() && mhnet_probe::allow(kSendUDPALL);
    const PacketMeta m = log ? classify_data(data, true) : PacketMeta{};
    const std::size_t length = log ? data_length(data) : 0;
    const int r = o_sendUDPALL(self, cmd, data);
    if (log) post_packet("send.broadcast", r, length, m);
    return r;
}

void (*o_didReceiveData)(id, SEL, id, id, id);                // v40@0:8@16@24@32
void h_didReceiveData(id self, SEL cmd, id match, id data, id player) {
    Scope s(kDidReceiveData);
    const bool log = s.outermost() && mhnet_probe::allow(kDidReceiveData);
    const PacketMeta m = log ? classify_data(data, true) : PacketMeta{};
    const std::size_t length = log ? data_length(data) : 0;
    o_didReceiveData(self, cmd, match, data, player);
    if (log) post_packet("recv.framework", 0, length, m);
}

int (*o_receiveUDP)(id, SEL, void*, int, char*, unsigned short*);  // i44@0:8^v16i24*28^S36
int h_receiveUDP(id self, SEL cmd, void* buffer, int max_length, char* sender, unsigned short* port) {
    Scope s(kReceiveUDP);
    const int r = o_receiveUDP(self, cmd, buffer, max_length, sender, port);
    // Polled every frame: log only deliveries (r > 0), rate-limited. The game buffer is
    // inspected after the original returns, within this call, only when it is non-null and
    // both r and max_length are positive, and then for at most min(r, max_length) bytes.
    // Inconsistent lengths are logged without touching the buffer. The port out-parameter
    // is read only on a delivery (r > 0), when the original has written it. The sender is
    // never read.
    if (s.outermost() && r > 0 && mhnet_probe::allow(kReceiveUDP)) {
        const bool inspect = buffer != nullptr && max_length > 0;
        const int readable = inspect ? (r < max_length ? r : max_length) : 0;
        PacketMeta m = inspect
            ? classify(static_cast<const unsigned char*>(buffer), static_cast<std::size_t>(readable), false)
            : PacketMeta{};
        m.port = port ? *port : -1;
        post_packet("recv.game", r, static_cast<std::size_t>(readable), m);
        if (!inspect || r > max_length) {
            const Field f[] = {{"result", r}, {"max_length", max_length}, {"buffer", buffer ? 1 : 0}};
            mhnet_probe::post("recv.game.inconsistent_length", f, 3, inspect ? "truncated" : "not_inspected");
        }
    }
    return r;
}

void (*o_matchEnd)(id, SEL);                                  // v16@0:8
void h_matchEnd(id self, SEL cmd) {
    Scope s(kMatchEnd);
    if (s.outermost()) post_simple("matchEnd");
    o_matchEnd(self, cmd);
}

void (*o_matchCancel)(id, SEL);                               // v16@0:8
void h_matchCancel(id self, SEL cmd) {
    Scope s(kMatchCancel);
    if (s.outermost()) post_simple("matchCancel");
    o_matchCancel(self, cmd);
}

void (*o_disconnect)(id, SEL);                                // v16@0:8
void h_disconnect(id self, SEL cmd) {
    Scope s(kDisconnect);
    if (s.outermost()) post_simple("disconnect");
    o_disconnect(self, cmd);
}

void (*o_setForceDisconnect)(id, SEL, bool);                  // v20@0:8B16
void h_setForceDisconnect(id self, SEL cmd, bool value) {
    Scope s(kSetForceDisconnect);
    // Change-only (Stage 4C.2.0): update's matchOnline-false gate calls this with NO on every
    // poll (about 30 Hz in 4C.1C). The first value and every transition are recorded; calls are
    // still counted per selector in the periodic summary.
    if (s.outermost()) note_change(g_last_force, value ? 1 : 0, "setForceDisconnectFlg", kSetForceDisconnect);
    o_setForceDisconnect(self, cmd, value);
}

// ---------------------------------------------------------------------------------------
struct Spec {
    const char* selector;
    const char* types;    // Exact encoding from the identified binary's metadata.
    IMP hook;
    IMP* original;
};

#define SPEC(sel, types, name) {sel, types, reinterpret_cast<IMP>(h_##name), reinterpret_cast<IMP*>(&o_##name)}
const Spec kSpecs[] = {
    SPEC("authenticatePlayer", "v16@0:8", authenticatePlayer),
    SPEC("authenticated", "B16@0:8", authenticated),
    SPEC("isAuthenticatePlayer", "B16@0:8", isAuthenticatePlayer),
    SPEC("localPlayerDidChange:", "v24@0:8@16", localPlayerDidChange),
    SPEC("matchMaking:", "i20@0:8i16", matchMaking),
    SPEC("matchAdditional", "v16@0:8", matchAdditional),
    SPEC("setPlayerGroup:", "v20@0:8I16", setPlayerGroup),
    SPEC("setMatchProc:", "v20@0:8i16", setMatchProc),
    SPEC("setMatchOnline:", "v20@0:8B16", setMatchOnline),
    SPEC("update", "i16@0:8", update),
    SPEC("isFirstMatchMaking", "i16@0:8", isFirstMatchMaking),
    SPEC("match:player:didChangeState:", "v40@0:8@16@24q32", didChangeState),
    SPEC("match:didFailWithError:", "v32@0:8@16@24", didFail),
    SPEC("deletePlayer:", "v24@0:8r*16", deletePlayer),
    SPEC("deleteAllPlayerPerson", "v16@0:8", deleteAllPlayerPerson),
    SPEC("UdpOpen", "i16@0:8", UdpOpen),
    SPEC("UdpClose:", "v20@0:8i16", UdpClose),
    SPEC("sendUDP:playerID:", "i32@0:8@16@24", sendUDP),
    SPEC("sendUDPALL:", "i24@0:8@16", sendUDPALL),
    SPEC("match:didReceiveData:fromPlayer:", "v40@0:8@16@24@32", didReceiveData),
    SPEC("receiveUDP:maxLength:sender:recvPort:", "i44@0:8^v16i24*28^S36", receiveUDP),
    SPEC("matchEnd", "v16@0:8", matchEnd),
    SPEC("matchCancel", "v16@0:8", matchCancel),
    SPEC("disconnect", "v16@0:8", disconnect),
    SPEC("setForceDisconnectFlg:", "v20@0:8B16", setForceDisconnect),
};
#undef SPEC
constexpr unsigned kSpecCount = sizeof(kSpecs) / sizeof(kSpecs[0]);
static_assert(kSpecCount == kChannelCount, "spec and channel tables differ");

std::atomic<bool> g_installed{false};
std::atomic<bool> g_installing{false};

// The class's own method for `selector` (not an inherited one), or nullptr.
Method own_method(Class cls, SEL selector) {
    unsigned count = 0;
    Method* list = class_copyMethodList(cls, &count);
    Method found = nullptr;
    for (unsigned i = 0; i < count; ++i) {
        if (method_getName(list[i]) == selector) { found = list[i]; break; }
    }
    free(list);
    return found;
}

void log_status(const char* what, const char* detail, MHNetProbeStatus status) {
    const Field f[] = {{"status", status}};
    mhnet_probe::post(what, f, 1, detail);
    os_log(OS_LOG_DEFAULT, "MHNetProbe %{public}s status=%d %{public}s", what, status, detail ? detail : "");
}

}  // namespace

extern "C" MHNetProbeStatus mhnet_probe_install(const char* class_name) {
    if (g_installed.load()) {
        log_status("install", "already installed", MHNetProbeAlreadyInstalled);
        return MHNetProbeAlreadyInstalled;
    }
    bool expected = false;
    if (!g_installing.compare_exchange_strong(expected, true)) return MHNetProbeAlreadyInstalled;
    Class cls = class_name ? objc_getClass(class_name) : nullptr;
    if (!cls) {
        g_installing.store(false);
        log_status("install", "class unavailable; original behaviour untouched", MHNetProbeClassUnavailable);
        return MHNetProbeClassUnavailable;
    }
    // Phase 1: verify everything before changing anything.
    Method methods[kSpecCount];
    for (unsigned i = 0; i < kSpecCount; ++i) {
        methods[i] = own_method(cls, sel_registerName(kSpecs[i].selector));
        if (!methods[i]) {
            g_installing.store(false);
            log_status("install", kSpecs[i].selector, MHNetProbeSelectorUnavailable);
            return MHNetProbeSelectorUnavailable;
        }
        const char* types = method_getTypeEncoding(methods[i]);
        if (!types || std::strcmp(types, kSpecs[i].types) != 0) {
            g_installing.store(false);
            log_status("install", kSpecs[i].selector, MHNetProbeSignatureMismatch);
            return MHNetProbeSignatureMismatch;
        }
    }
    // Phase 2: install. Runs from the dylib constructor, before the application creates
    // its GameCenterSupport singleton, so no hooked method is executing concurrently.
    for (unsigned i = 0; i < kSpecCount; ++i) {
        *kSpecs[i].original = method_getImplementation(methods[i]);
    }
    for (unsigned i = 0; i < kSpecCount; ++i) {
        method_setImplementation(methods[i], kSpecs[i].hook);
        mhnet_probe::set_channel_name(i, kSpecs[i].selector);
    }
    for (unsigned i = 0; i < kSpecCount; ++i) {
        if (method_getImplementation(methods[i]) != kSpecs[i].hook) {
            // Roll back to the originals: no partially installed set.
            for (unsigned j = 0; j < kSpecCount; ++j) method_setImplementation(methods[j], *kSpecs[j].original);
            g_installing.store(false);
            log_status("install", kSpecs[i].selector, MHNetProbeInstallFailed);
            return MHNetProbeInstallFailed;
        }
    }
    g_installed.store(true);
    const Field f[] = {{"status", MHNetProbeInstalled}, {"hooks", kSpecCount}};
    mhnet_probe::post("install", f, 2, class_name);
    os_log(OS_LOG_DEFAULT, "MHNetProbe installed %u hooks on %{public}s", kSpecCount, class_name);
    return MHNetProbeInstalled;
}

extern "C" unsigned mhnet_probe_selector_count(void) { return kSpecCount; }
extern "C" const char* mhnet_probe_selector_name(unsigned i) { return i < kSpecCount ? kSpecs[i].selector : nullptr; }
extern "C" const char* mhnet_probe_selector_types(unsigned i) { return i < kSpecCount ? kSpecs[i].types : nullptr; }
extern "C" const char* mhnet_probe_version(void) { return kVersion; }

extern "C" MHNetProbeStatus mhnet_probe_initialize(const char* log_directory) {
    mhnet_probe::LogConfig config;
    const mhnet_probe::OpenStatus opened = mhnet_probe::open_log(log_directory, "mhnet-probe", config);
    if (opened != mhnet_probe::OpenStatus::ok) {
        // Without a log there is nothing to observe: install nothing.
        os_log(OS_LOG_DEFAULT, "MHNetProbe log unavailable (%{public}s); no hooks installed",
               mhnet_probe::open_status_name(opened));
        return MHNetProbeLogUnavailable;
    }
    const Field f[] = {{"pid", getpid()}, {"main", mhnet_probe::is_main_thread() ? 1 : 0}};
    mhnet_probe::post("loaded", f, 2, kVersion);
    const MHNetProbeStatus status = mhnet_probe_install("GameCenterSupport");
    mhnet_probe::start_writer();
    mhnet_probe::flush_wait(250);    // Startup lines on disk early; bounded wait.
    return status;
}

#ifndef MHNET_PROBE_NO_CONSTRUCTOR
namespace {
// Lifecycle observers run on the posting (main) thread, separately from any hooked method.
// Background/terminate: bounded wait (at most 250 ms) for the writer to drain, giving the
// last records a chance to reach disk before suspension. Foreground: asynchronous flush.
constexpr unsigned kLifecycleFlushWaitMs = 250;
void flush_on(NSString* name, bool wait) {
    [[NSNotificationCenter defaultCenter] addObserverForName:name object:nil queue:nil
                                                  usingBlock:^(NSNotification*) {
        mhnet_probe::post("app.lifecycle", [name UTF8String]);
        if (wait) {
            mhnet_probe::flush_wait(kLifecycleFlushWaitMs);
        } else {
            mhnet_probe::flush_async();
        }
    }];
}
}  // namespace

// Runs when dyld initializes this dylib: after the main executable's Objective-C classes
// are registered, before the main executable's initializers and UIApplicationMain, hence
// before -[AppDelegate applicationDidFinishLaunching:] creates the GameCenterSupport
// singleton. Whether the class is visible at this point is logged ("install" status).
__attribute__((constructor)) static void mhnet_probe_constructor() {
    @autoreleasepool {
        NSString* directory = [NSHomeDirectory() stringByAppendingPathComponent:@"Documents/MHNetDiagnostics"];
        if (mhnet_probe_initialize([directory fileSystemRepresentation]) == MHNetProbeLogUnavailable) return;
        // UIKit notification names as literals: no UIKit linkage needed.
        flush_on(@"UIApplicationDidEnterBackgroundNotification", true);
        flush_on(@"UIApplicationWillTerminateNotification", true);
        flush_on(@"UIApplicationWillEnterForegroundNotification", false);
    }
}
#endif

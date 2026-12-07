// Stage 4C.1B logging-only probe: bounded asynchronous log (see probe_log.h).
#include "probe_log.h"

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <os/lock.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>

namespace mhnet_probe {
namespace {

struct Record {
    unsigned long long t_ns;
    unsigned long long tid;
    const char* name;
    unsigned count;
    bool main;
    Field fields[kMaxKeys];
    char text[kTextBytes];
};

struct Bucket {
    double tokens;
    unsigned long long last_ns;
};

os_unfair_lock g_lock = OS_UNFAIR_LOCK_INIT;      // Guards buffers and buckets.
os_unfair_lock g_writer_lock = OS_UNFAIR_LOCK_INIT;  // Serializes flush().
LogConfig g_config;
Record* g_buffers[2] = {nullptr, nullptr};
std::size_t g_active = 0;
std::size_t g_fill = 0;
Bucket g_buckets[kChannels];
std::atomic<unsigned long long> g_calls[kChannels];
std::atomic<unsigned long long> g_suppressed_by[kChannels];
unsigned long long g_reported_calls[kChannels];
unsigned long long g_reported_suppressed[kChannels];
const char* g_channel_names[kChannels];
std::atomic<bool> g_open{false};
int g_fd = -1;
char g_path[1024];
unsigned long long g_last_summary_ns = 0;
dispatch_queue_t g_queue = nullptr;
int g_queue_key = 0;    // Address used with dispatch_queue_set_specific to detect the writer queue.
dispatch_source_t g_timer = nullptr;

std::atomic<unsigned long long> g_posted{0}, g_written{0}, g_dropped_capacity{0},
    g_dropped_file{0}, g_suppressed{0}, g_bytes{0}, g_truncated_fields{0}, g_truncated_lines{0};
std::atomic<bool> g_file_limit{false};
#ifdef MHNET_NATIVE_TESTING
std::atomic<bool> g_inject_open_fail{false};    // Stage 4C.3B.3 host-test seam.
std::atomic<bool> g_inject_write_fail{false};   // Stage 4C.3B.3 (refinement 6) host-test seam.
#endif

bool write_all(const char* data, std::size_t size) {
    while (size) {
#ifdef MHNET_NATIVE_TESTING
        // Stage 4C.3B.3 (refinement 6): deterministic mid-session write failure for host
        // tests. EIO is set explicitly so the EINTR retry cannot loop on the injected result.
        if (g_inject_write_fail.load()) { errno = EIO; return false; }
#endif
        const ssize_t n = ::write(g_fd, data, size);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        data += n;
        size -= static_cast<std::size_t>(n);
    }
    return true;
}

// Appends one formatted line. Writer-thread only. Standing requirement (PROJECT_HANDOFF.md,
// AGENTS.md): no file-size cap, file-count limit or retention restriction on diagnostics.
void emit_line(const char* line, std::size_t size) {
    if (g_fd < 0) return;
    if (write_all(line, size)) {
        g_bytes.fetch_add(size);
        g_written.fetch_add(1);
    } else {
        g_dropped_file.fetch_add(1);
    }
}

std::size_t format_record(const Record& r, char* out, std::size_t cap) {
    const unsigned long long ms = r.t_ns / 1000000ULL;
    const unsigned long long us = (r.t_ns / 1000ULL) % 1000ULL;
    int n = std::snprintf(out, cap, "%llu.%03llu tid=%llu%s %s", ms, us, r.tid,
                          r.main ? "(main)" : "", r.name ? r.name : "?");
    for (unsigned i = 0; i < r.count && n > 0 && static_cast<std::size_t>(n) < cap; ++i) {
        if (!r.fields[i].key) continue;
        n += std::snprintf(out + n, cap - n, " %s=%lld", r.fields[i].key, r.fields[i].value);
    }
    if (r.text[0] && n > 0 && static_cast<std::size_t>(n) < cap) {
        n += std::snprintf(out + n, cap - n, " \"%s\"", r.text);
    }
    if (n < 0) return 0;
    if (static_cast<std::size_t>(n) >= cap - 1) g_truncated_lines.fetch_add(1);
    std::size_t size = static_cast<std::size_t>(n) < cap - 1 ? static_cast<std::size_t>(n) : cap - 2;
    out[size++] = '\n';
    out[size] = 0;
    return size;
}

void emit_summary(unsigned long long now) {
    char line[1024];
    int n = std::snprintf(line, sizeof(line), "%llu.%03llu summary", now / 1000000ULL,
                          (now / 1000ULL) % 1000ULL);
    bool any = false;
    for (unsigned c = 0; c < kChannels && n > 0 && static_cast<std::size_t>(n) < sizeof(line); ++c) {
        const unsigned long long calls = g_calls[c].load();
        const unsigned long long sup = g_suppressed_by[c].load();
        if (calls == g_reported_calls[c] && sup == g_reported_suppressed[c]) continue;
        any = true;
        n += std::snprintf(line + n, sizeof(line) - n, " %s=%llu/%llu",
                           g_channel_names[c] ? g_channel_names[c] : "ch", calls - g_reported_calls[c],
                           sup - g_reported_suppressed[c]);
        g_reported_calls[c] = calls;
        g_reported_suppressed[c] = sup;
    }
    if (!any || n <= 0) return;
    if (static_cast<std::size_t>(n) >= sizeof(line) - 1) n = sizeof(line) - 2;
    line[n++] = '\n';
    emit_line(line, static_cast<std::size_t>(n));
}

void timer_fired(void*) { flush(); }

void sanitize(char* dst, const char* src) {
    std::size_t i = 0;
    for (; src && src[i] && i + 1 < kTextBytes; ++i) {
        const unsigned char c = static_cast<unsigned char>(src[i]);
        dst[i] = (c >= 0x20 && c < 0x7F && c != '"') ? static_cast<char>(c) : '?';
    }
    dst[i] = 0;
}

}  // namespace

const char* open_status_name(OpenStatus status) {
    switch (status) {
        case OpenStatus::ok: return "ok";
        case OpenStatus::already_open: return "already_open";
        case OpenStatus::bad_directory: return "bad_directory";
        case OpenStatus::too_many_files: return "too_many_files";
        case OpenStatus::create_failed: return "create_failed";
        case OpenStatus::no_memory: return "no_memory";
    }
    return "unknown";
}

unsigned long long now_ns() { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }

#ifdef MHNET_NATIVE_TESTING
void test_inject_open_failure(bool fail) { g_inject_open_fail.store(fail); }
void test_inject_write_failure(bool fail) { g_inject_write_fail.store(fail); }
#endif

unsigned long long thread_id() {
    std::uint64_t tid = 0;
    pthread_threadid_np(nullptr, &tid);
    return tid;
}

bool is_main_thread() { return pthread_main_np() != 0; }

OpenStatus open_log(const char* directory, const char* prefix, const LogConfig& config) {
    if (g_open.load()) return OpenStatus::already_open;
    if (!directory || !prefix || !*directory || !*prefix || config.capacity == 0) {
        return OpenStatus::bad_directory;
    }
    if (::mkdir(directory, 0755) != 0 && errno != EEXIST) return OpenStatus::bad_directory;
    struct stat st{};
    if (::lstat(directory, &st) != 0 || !S_ISDIR(st.st_mode)) return OpenStatus::bad_directory;
    // Historical files are preserved; their count never gates new diagnostics.
    const std::time_t now = std::time(nullptr);
    std::tm utc{};
    gmtime_r(&now, &utc);
    char stamp[32];
    std::strftime(stamp, sizeof(stamp), "%Y%m%dT%H%M%SZ", &utc);
    const int n = std::snprintf(g_path, sizeof(g_path), "%s/%s-%s-%d.log", directory, prefix, stamp,
                                static_cast<int>(::getpid()));
    if (n <= 0 || static_cast<std::size_t>(n) >= sizeof(g_path)) return OpenStatus::bad_directory;
    Record* a = static_cast<Record*>(std::calloc(config.capacity, sizeof(Record)));
    Record* b = static_cast<Record*>(std::calloc(config.capacity, sizeof(Record)));
    if (!a || !b) {
        std::free(a);
        std::free(b);
        return OpenStatus::no_memory;
    }
#ifdef MHNET_NATIVE_TESTING
    // Stage 4C.3B.3 (refinement 4): deterministic file-creation failure for host tests.
    if (g_inject_open_fail.load()) { std::free(a); std::free(b); return OpenStatus::create_failed; }
#endif
    const int fd = ::open(g_path, O_WRONLY | O_CREAT | O_EXCL | O_APPEND | O_CLOEXEC | O_NOFOLLOW, 0644);
    if (fd < 0) {
        std::free(a);
        std::free(b);
        return OpenStatus::create_failed;
    }
    g_config = config;
    g_fd = fd;
    g_bytes.store(0);
    g_file_limit.store(false);
    g_buffers[0] = a;
    g_buffers[1] = b;
    g_active = 0;
    g_fill = 0;
    const unsigned long long t = now_ns();
    for (unsigned c = 0; c < kChannels; ++c) g_buckets[c] = {config.bucket_burst, t};
    g_last_summary_ns = t;
    g_open.store(true);
    return OpenStatus::ok;
}

bool is_open() { return g_open.load(); }
const char* log_path() { return g_open.load() ? g_path : ""; }

void post(const char* name, const Field* fields, unsigned count, const char* text) {
    if (!g_open.load()) return;   // shutdown() is for tests and orderly exit only.
    g_posted.fetch_add(1);
    Record r;
    r.t_ns = now_ns();
    r.tid = thread_id();
    r.main = is_main_thread();
    r.name = name;
    if (count > kMaxKeys) g_truncated_fields.fetch_add(1);
    r.count = count > kMaxKeys ? kMaxKeys : count;
    for (unsigned i = 0; i < r.count; ++i) r.fields[i] = fields[i];
    sanitize(r.text, text);
    os_unfair_lock_lock(&g_lock);
    if (g_buffers[g_active] && g_fill < g_config.capacity) {
        g_buffers[g_active][g_fill++] = r;
        os_unfair_lock_unlock(&g_lock);
    } else {
        os_unfair_lock_unlock(&g_lock);
        g_dropped_capacity.fetch_add(1);
    }
}

void post(const char* name, const char* text) { post(name, nullptr, 0, text); }

bool allow(unsigned channel) {
    if (channel >= kChannels || !g_open.load()) return false;
    os_unfair_lock_lock(&g_lock);
    // The timestamp is taken under the lock and never moves the bucket backwards, so
    // concurrent callers cannot produce an unsigned elapsed-time underflow.
    const unsigned long long t = now_ns();
    Bucket& b = g_buckets[channel];
    const unsigned long long since = t > b.last_ns ? t - b.last_ns : 0;
    const double elapsed = static_cast<double>(since) / 1e9;
    if (t > b.last_ns) b.last_ns = t;
    b.tokens += elapsed * g_config.bucket_rate_per_s;
    if (b.tokens > g_config.bucket_burst) b.tokens = g_config.bucket_burst;
    const bool ok = b.tokens >= 1.0;
    if (ok) b.tokens -= 1.0;
    os_unfair_lock_unlock(&g_lock);
    if (!ok) {
        g_suppressed.fetch_add(1);
        g_suppressed_by[channel].fetch_add(1);
    }
    return ok;
}

void count_call(unsigned channel) {
    if (channel < kChannels) g_calls[channel].fetch_add(1, std::memory_order_relaxed);
}

void set_channel_name(unsigned channel, const char* name) {
    if (channel < kChannels) g_channel_names[channel] = name;
}

void flush() {
    if (!g_open.load()) return;
    os_unfair_lock_lock(&g_writer_lock);
    os_unfair_lock_lock(&g_lock);
    Record* batch = g_buffers[g_active];
    const std::size_t count = g_fill;
    g_active ^= 1;
    g_fill = 0;
    os_unfair_lock_unlock(&g_lock);
    char line[1024];
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t size = format_record(batch[i], line, sizeof(line));
        if (size) emit_line(line, size);
    }
    const unsigned long long t = now_ns();
    const unsigned long long dropped = g_dropped_capacity.load();
    static unsigned long long reported_dropped = 0;
    if (dropped != reported_dropped) {
        char note[128];
        const int n = std::snprintf(note, sizeof(note), "%llu.%03llu dropped capacity=%llu\n",
                                    t / 1000000ULL, (t / 1000ULL) % 1000ULL, dropped - reported_dropped);
        if (n > 0) emit_line(note, static_cast<std::size_t>(n));
        reported_dropped = dropped;
    }
    const unsigned long long cut_fields = g_truncated_fields.load(), cut_lines = g_truncated_lines.load();
    static unsigned long long reported_fields = 0, reported_lines = 0;
    if (cut_fields != reported_fields || cut_lines != reported_lines) {
        char note[128];
        const int n = std::snprintf(note, sizeof(note), "%llu.%03llu truncated fields=%llu lines=%llu\n",
                                    t / 1000000ULL, (t / 1000ULL) % 1000ULL, cut_fields - reported_fields,
                                    cut_lines - reported_lines);
        if (n > 0) emit_line(note, static_cast<std::size_t>(n));
        reported_fields = cut_fields; reported_lines = cut_lines;
    }
    if (t - g_last_summary_ns >= static_cast<unsigned long long>(g_config.summary_interval_ms) * 1000000ULL) {
        emit_summary(t);
        g_last_summary_ns = t;
    }
    os_unfair_lock_unlock(&g_writer_lock);
}

void start_writer() {
    if (!g_open.load() || g_timer || g_config.flush_interval_ms == 0) return;
    dispatch_queue_attr_t attr =
        dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL, QOS_CLASS_UTILITY, 0);
    g_queue = dispatch_queue_create("mhnet.probe.writer", attr);
    dispatch_queue_set_specific(g_queue, &g_queue_key, &g_queue_key, nullptr);
    g_timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, g_queue);
    if (!g_timer) return;
    const uint64_t period = static_cast<uint64_t>(g_config.flush_interval_ms) * NSEC_PER_MSEC;
    dispatch_source_set_timer(g_timer, dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(period)),
                              period, period / 4);
    dispatch_source_set_event_handler_f(g_timer, timer_fired);
    dispatch_resume(g_timer);
}

namespace {
bool on_writer_queue() { return dispatch_get_specific(&g_queue_key) == &g_queue_key; }
}  // namespace

void flush_async() {
    if (g_queue) {
        dispatch_async_f(g_queue, nullptr, timer_fired);
    } else {
        flush();
    }
}

bool flush_wait(unsigned timeout_ms) {
    if (!g_queue || on_writer_queue()) {
        flush();
        return true;
    }
    dispatch_group_t group = dispatch_group_create();
    dispatch_group_async_f(group, g_queue, nullptr, timer_fired);
    const long result = dispatch_group_wait(
        group, dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(timeout_ms) * NSEC_PER_MSEC));
    dispatch_release(group);    // The queued work keeps the group alive until it completes.
    return result == 0;
}

void shutdown() {
    if (!g_open.load()) return;
    if (g_timer) {
        dispatch_source_cancel(g_timer);
        dispatch_release(g_timer);
        g_timer = nullptr;
    }
    if (g_queue && !on_writer_queue()) {
        dispatch_sync_f(g_queue, nullptr, [](void*) {});
    }
    if (g_queue) {
        dispatch_release(g_queue);
        g_queue = nullptr;
    }
    g_last_summary_ns = 0;          // Force a final summary.
    flush();
    os_unfair_lock_lock(&g_writer_lock);
    g_open.store(false);
    ::close(g_fd);
    g_fd = -1;
    os_unfair_lock_lock(&g_lock);
    std::free(g_buffers[0]);
    std::free(g_buffers[1]);
    g_buffers[0] = g_buffers[1] = nullptr;
    g_fill = 0;
    os_unfair_lock_unlock(&g_lock);
    os_unfair_lock_unlock(&g_writer_lock);
}

Stats stats() {
    return {g_posted.load(), g_written.load(), g_dropped_capacity.load(), g_dropped_file.load(),
            g_suppressed.load(), g_bytes.load(), g_file_limit.load(), g_truncated_fields.load(), g_truncated_lines.load()};
}

}  // namespace mhnet_probe

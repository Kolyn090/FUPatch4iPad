// Stage 4C.1B logging-only probe: bounded, asynchronous diagnostic log.
//
// Producers (hooked game methods, any thread) only take a short os_unfair_lock and copy a
// fixed-size record into a preallocated buffer. They never touch the disk. A serial writer
// queue formats and appends records to one file per launch. All limits are fixed:
// buffer capacity, file size, and per-channel token buckets for frequently called methods.
#pragma once
#include <cstddef>
#include <cstdint>

namespace mhnet_probe {

// Stage 4E.4: 12 keys / 64 text bytes. Wider events (lobby.tx.policy has 10) were silently cut at 8,
// and lifecycle notification names at 39 characters. Array posts are checked at compile time; any
// remaining runtime overflow is counted and reported in the log ("truncated ...").
constexpr unsigned kMaxKeys = 12;
constexpr std::size_t kTextBytes = 64;
constexpr unsigned kChannels = 32;

struct Field {
    const char* key;   // String literal (static lifetime) or nullptr.
    long long value;
};

struct LogConfig {
    std::size_t capacity = 2048;               // Records buffered between writer passes.
    std::size_t max_file_bytes = 0;            // Ignored: diagnostic logs have no size cap (standing requirement).
    unsigned flush_interval_ms = 1000;         // Writer timer period (0 = no timer).
    unsigned summary_interval_ms = 10000;      // Call/suppression summary period.
    double bucket_burst = 32;                  // Token bucket per rate-limited channel.
    double bucket_rate_per_s = 8;
};

// too_many_files is a reserved legacy ordinal, never returned; no retention refusal.
enum class OpenStatus { ok, already_open, bad_directory, too_many_files, create_failed, no_memory };
const char* open_status_name(OpenStatus status);

// Opens <directory>/<prefix>-<UTC timestamp>-<pid>.log exclusively. Creates the directory
// (one level) if missing. Never deletes or overwrites anything.
OpenStatus open_log(const char* directory, const char* prefix, const LogConfig& config);
bool is_open();
const char* log_path();

// Producer API. Safe from any thread; O(1); no allocation, no I/O.
void post(const char* name, const Field* fields, unsigned count, const char* text = nullptr);
void post(const char* name, const char* text = nullptr);
// Preferred form for local field arrays: the count is the array size and may not exceed kMaxKeys.
template <std::size_t N>
inline void post(const char* name, const Field (&fields)[N], const char* text = nullptr) {
    static_assert(N >= 1 && N <= kMaxKeys, "probe event has more fields than a record holds");
    post(name, fields, static_cast<unsigned>(N), text);
}

// Rate limiting for one channel (0..kChannels-1). Returns false and counts a suppression
// when the channel's bucket is empty.
bool allow(unsigned channel);

// Per-channel call counters, reported in periodic summaries.
void count_call(unsigned channel);
void set_channel_name(unsigned channel, const char* name);

// Writer API. flush() drains buffered records to disk; serialized internally.
void flush();
// Starts the periodic writer (dispatch timer on a private serial utility queue).
void start_writer();
// Queues a flush on the writer queue and returns immediately.
void flush_async();
// Queues a flush and waits at most `timeout_ms` for it. Returns true if it completed.
// Never dispatches synchronously onto the writer queue: on that queue it flushes inline.
bool flush_wait(unsigned timeout_ms);
// Stops the timer, flushes and closes the file (tests and orderly shutdown only).
void shutdown();

struct Stats {
    unsigned long long posted, written, dropped_capacity, dropped_file_limit, suppressed;
    unsigned long long bytes;
    bool file_limit_reached;
    unsigned long long truncated_fields{}, truncated_lines{};   // Stage 4E.4: counted, logged.
};
Stats stats();

// Monotonic time source used for timestamps and buckets (CLOCK_UPTIME_RAW, ns).
unsigned long long now_ns();
unsigned long long thread_id();
bool is_main_thread();

#ifdef MHNET_NATIVE_TESTING
// Stage 4C.3B.3 (refinement 4): deterministic host-test fault injection for open_log. When
// set, the file-creation step fails (create_failed) without touching storage -- chmod-based
// tests are unreliable under privileged runners. Production builds compile this away.
void test_inject_open_failure(bool fail);
// Mid-session writer failure: makes every record write fail with EIO while the log stays
// open (refinement 6: separate from startup refusal). Records are dropped and counted; the
// session is unaffected. Production builds compile this away.
void test_inject_write_failure(bool fail);
#endif
}  // namespace mhnet_probe

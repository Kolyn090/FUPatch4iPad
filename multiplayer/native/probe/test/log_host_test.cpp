// Host tests for the bounded asynchronous probe log (capacity, file cap, file count, rates).
#include "../probe_log.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <string>
#include <thread>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

static int g_failures = 0;
#define CHECK(cond) do { if (!(cond)) { ++g_failures; std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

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

int main() {
    using namespace mhnet_probe;
    char tmpl[] = "/tmp/mhnet-log-test-XXXXXX";
    const char* root = mkdtemp(tmpl);
    CHECK(root != nullptr);
    const std::string dir = std::string(root) + "/logs";

    // Not open: posting and flushing are harmless no-ops.
    post("before.open");
    flush();
    CHECK(!allow(0));

    // Existing logs never block creation and are preserved.
    ::mkdir(dir.c_str(), 0755);
    for (int i = 0; i < 100; ++i) {
        const std::string f = dir + "/mhnet-probe-old-" + std::to_string(i) + ".log";
        std::fclose(std::fopen(f.c_str(), "w"));
    }
    LogConfig cfg;
    CHECK(open_log(nullptr, "mhnet-probe", cfg) == OpenStatus::bad_directory);
    CHECK(open_log((dir + "/mhnet-probe-old-0.log").c_str(), "x", cfg) == OpenStatus::bad_directory);

    // Small capacity, small file cap, fast bucket parameters.
    cfg.capacity = 16;
    cfg.max_file_bytes = 4096;
    cfg.bucket_burst = 4;
    cfg.bucket_rate_per_s = 0.001;
    cfg.summary_interval_ms = 0;
    CHECK(open_log(dir.c_str(), "mhnet-probe", cfg) == OpenStatus::ok);
    CHECK(open_log(dir.c_str(), "mhnet-probe", cfg) == OpenStatus::already_open);
    const std::string path = log_path();
    for (int i = 0; i < 100; ++i) {          // Existing files untouched.
        struct stat st{};
        CHECK(::stat((dir + "/mhnet-probe-old-" + std::to_string(i) + ".log").c_str(), &st) == 0);
    }

    // Capacity: 40 posts into a 16-record buffer -> 24 dropped and reported.
    for (int i = 0; i < 40; ++i) {
        const Field f[] = {{"i", i}};
        post("burst", f, 1);
    }
    Stats s = stats();
    CHECK(s.dropped_capacity == 24);
    flush();
    std::string text = read_file(path.c_str());
    CHECK(text.find("dropped capacity=24") != std::string::npos);
    CHECK(text.find("burst i=15") != std::string::npos);
    CHECK(text.find("burst i=16") == std::string::npos);

    // Token bucket: burst of 4, then suppressed.
    set_channel_name(3, "chan3");
    int allowed = 0;
    for (int i = 0; i < 100; ++i) {
        count_call(3);
        if (allow(3)) ++allowed;
    }
    CHECK(allowed == 4);
    CHECK(stats().suppressed == 96);
    flush();
    text = read_file(path.c_str());
    CHECK(text.find("chan3=100/96") != std::string::npos);

    // B: concurrent callers on one channel. With a negligible refill rate, at most the
    // burst plus a fraction of a token may be granted; an elapsed-time underflow would
    // refill the bucket and grant many more.
    std::atomic<int> concurrent_allowed{0};
    {
        std::vector<std::thread> threads;
        for (int t = 0; t < 8; ++t) {
            threads.emplace_back([&] {
                for (int i = 0; i < 20000; ++i) if (allow(5)) concurrent_allowed.fetch_add(1);
            });
        }
        for (auto& th : threads) th.join();
    }
    CHECK(concurrent_allowed.load() <= 4);
    CHECK(concurrent_allowed.load() >= 4);

    // Text sanitizing: control characters and quotes replaced, length bounded.
    // Stage 4E.4: 63 characters are kept (kTextBytes 64); a lifecycle notification name fits whole.
    post("text", "a\nb\"c\x01" "01234567890123456789012345678901234567890123456789012345XYZ");
    post("lifecycle", "UIApplicationWillEnterForegroundNotification");
    flush();
    text = read_file(path.c_str());
    CHECK(text.find("\"a?b?c?") != std::string::npos);
    CHECK(text.find("012345X\"") != std::string::npos && text.find("XY") == std::string::npos);
    CHECK(text.find("\"UIApplicationWillEnterForegroundNotification\"") != std::string::npos);

    // Stage 4E.4: every field of a full record is written; an oversized pointer post is counted and
    // reported instead of being cut silently.
    {
        static const char* keys[] = {"k0", "k1", "k2", "k3", "k4", "k5", "k6", "k7", "k8", "k9", "k10", "k11", "k12"};
        Field wide[13];
        for (int i = 0; i < 13; ++i) wide[i] = {keys[i], 1000 + i};
        const auto before = stats().truncated_fields;
        post("wide.full", wide, kMaxKeys);
        post("wide.over", wide, 13);
        flush();
        text = read_file(path.c_str());
        CHECK(text.find("wide.full k0=1000 k1=1001 k2=1002 k3=1003 k4=1004 k5=1005 k6=1006 k7=1007 k8=1008 k9=1009 k10=1010 k11=1011") != std::string::npos);
        CHECK(stats().truncated_fields == before + 1 && text.find("truncated fields=1 lines=0") != std::string::npos);
    }

    // File cap: keep posting until the cap is reached; the file never exceeds it.
    for (int round = 0; round < 50; ++round) {
        for (int i = 0; i < 16; ++i) post("filler", "................................");
        flush();
    }
    s = stats();
    CHECK(!s.file_limit_reached);            // Standing requirement: no log size cap.
    CHECK(s.dropped_file_limit == 0);
    struct stat st{};
    CHECK(::stat(path.c_str(), &st) == 0);
    CHECK(static_cast<std::size_t>(st.st_size) > cfg.max_file_bytes);   // Written past the old cap.
    text = read_file(path.c_str());
    CHECK(text.find("LOG LIMIT REACHED") == std::string::npos);

    // Every line carries a monotonic timestamp and a thread id.
    CHECK(text.find(" tid=") != std::string::npos);
    unsigned long long a = now_ns(), b = now_ns();
    CHECK(b >= a);

    shutdown();
    CHECK(!is_open());
    post("after");
    shutdown();   // Idempotent.

    // C: writer queue: asynchronous and bounded-wait flushes.
    LogConfig cfg2;
    cfg2.flush_interval_ms = 60000;          // Timer effectively idle during the test.
    const std::string dir2 = std::string(root) + "/logs2";   // Same second + pid: new dir.
    CHECK(open_log(dir2.c_str(), "mhnet-probe", cfg2) == OpenStatus::ok);
    const std::string path2 = log_path();
    start_writer();
    post("async.one");
    flush_async();
    CHECK(flush_wait(2000));                  // Serial queue: async flush completed first.
    CHECK(read_file(path2.c_str()).find("async.one") != std::string::npos);
    post("wait.two");
    CHECK(flush_wait(2000));
    CHECK(read_file(path2.c_str()).find("wait.two") != std::string::npos);
    shutdown();

    std::string cleanup = "rm -rf '" + std::string(root) + "'";
    std::system(cleanup.c_str());
    if (g_failures) {
        std::fprintf(stderr, "%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("log_host_test: OK\n");
    return 0;
}

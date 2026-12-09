#include "mhnet/host_resolver.hpp"

#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <thread>

#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <cstring>

namespace mhnet {
namespace {
ResolveResult lookup(const std::string& host) noexcept {
    ResolveResult r{}; r.state = ResolveState::failed;
    addrinfo hints{}; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
    addrinfo* list = nullptr;
    const int rc = ::getaddrinfo(host.c_str(), nullptr, &hints, &list);
    if (rc != 0) {
        r.error = rc;
        bool absent = rc == EAI_NONAME;
#ifdef EAI_NODATA
        absent = absent || rc == EAI_NODATA;
#endif
        r.status = absent ? Status::not_found : Status::transport_failure;
        return r;
    }
    for (const addrinfo* a = list; a; a = a->ai_next) {
        if (a->ai_family != AF_INET || !a->ai_addr || a->ai_addrlen < static_cast<socklen_t>(sizeof(sockaddr_in))) continue;
        if (r.ipv4_count++ == 0) std::memcpy(r.address.data(), &reinterpret_cast<const sockaddr_in*>(a->ai_addr)->sin_addr, 4);
    }
    ::freeaddrinfo(list);
    if (r.ipv4_count == 0) { r.status = Status::not_found; return r; }
    r.state = ResolveState::resolved; r.status = Status::ok;
    return r;
}

struct Shared {
    std::mutex mutex;
    std::uint64_t next{1};
    std::size_t running{};
    struct Entry { bool done{}; ResolveResult result{}; };
    std::map<std::uint64_t, Entry> live;          // Tickets not yet consumed or cancelled.
};

class PosixHostResolver final : public HostResolver {
public:
    std::uint64_t start(std::string_view host) noexcept override {
        if (host.empty() || host.size() > kMaxResolverHost) return 0;
        try {
            std::string name(host);
            std::uint64_t ticket = 0;
            {
                std::lock_guard<std::mutex> l(shared_->mutex);
                if (shared_->running >= kMaxResolverLookups) return 0;
                ticket = shared_->next++;
                shared_->live.emplace(ticket, Shared::Entry{});
                ++shared_->running;
            }
            auto shared = shared_;
            try {
                std::thread([shared, ticket, name]() noexcept {
                    const ResolveResult r = lookup(name);
                    std::lock_guard<std::mutex> l(shared->mutex);
                    --shared->running;
                    const auto it = shared->live.find(ticket);
                    if (it != shared->live.end()) { it->second.done = true; it->second.result = r; }
                }).detach();
            } catch (...) {
                std::lock_guard<std::mutex> l(shared_->mutex);
                --shared_->running; shared_->live.erase(ticket);
                return 0;
            }
            return ticket;
        } catch (...) { return 0; }
    }
    ResolveResult poll(std::uint64_t ticket) noexcept override {
        std::lock_guard<std::mutex> l(shared_->mutex);
        const auto it = shared_->live.find(ticket);
        if (it == shared_->live.end()) { ResolveResult r{}; r.state = ResolveState::failed; r.status = Status::invalid_argument; return r; }
        if (!it->second.done) return ResolveResult{};
        const ResolveResult r = it->second.result;
        shared_->live.erase(it);
        return r;
    }
    void cancel(std::uint64_t ticket) noexcept override {
        std::lock_guard<std::mutex> l(shared_->mutex);
        shared_->live.erase(ticket);
    }
private:
    std::shared_ptr<Shared> shared_{std::make_shared<Shared>()};
};
} // namespace

HostResolver& posix_host_resolver() noexcept {
    static PosixHostResolver* resolver = new PosixHostResolver();   // Leaked: workers may outlive exit paths.
    return *resolver;
}
} // namespace mhnet

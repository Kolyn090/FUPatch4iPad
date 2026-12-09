#include "mhnet/control_socket.hpp"
#include <algorithm>
#include <chrono>
#include <limits>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <ifaddrs.h>
#include <net/if.h>

namespace mhnet {
namespace {
constexpr Ipv4Address loopback{127,0,0,1};
constexpr Ipv4Address loopback_alias{127,0,0,2};
bool same_endpoint(TransportEndpoint a, TransportEndpoint b) noexcept { return a.ipv4 == b.ipv4 && a.port == b.port; }
SocketCall result(std::int64_t n) noexcept { return {n, n < 0 ? errno : 0}; }
sockaddr_in address(TransportEndpoint endpoint) noexcept {
    sockaddr_in a{};
#ifdef __APPLE__
    a.sin_len = sizeof(a);
#endif
    a.sin_family = AF_INET; a.sin_port = htons(endpoint.port);
    std::memcpy(&a.sin_addr, endpoint.ipv4.data(), 4); return a;
}
class PosixCalls final : public ControlSocketSyscalls {
    SocketCall open() noexcept override { return result(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)); }
    SocketCall nonblocking(int fd) noexcept override {
        const int flags = ::fcntl(fd,F_GETFL,0); if (flags < 0) return result(-1);
        return result(::fcntl(fd,F_SETFL,flags | O_NONBLOCK));
    }
    SocketCall close_on_exec(int fd) noexcept override {
        const int flags = ::fcntl(fd,F_GETFD,0); if (flags < 0) return result(-1);
        return result(::fcntl(fd,F_SETFD,flags | FD_CLOEXEC));
    }
    SocketCall no_sigpipe(int fd) noexcept override {
#ifdef __APPLE__
        const int one = 1; return result(::setsockopt(fd,SOL_SOCKET,SO_NOSIGPIPE,&one,sizeof(one)));
#else
        (void)fd; return {0,0}; // send uses MSG_NOSIGNAL on supported non-Apple POSIX builds.
#endif
    }
    SocketCall bind(int fd, TransportEndpoint local) noexcept override {
        const auto a = address(local); return result(::bind(fd,reinterpret_cast<const sockaddr*>(&a),sizeof(a)));
    }
    SocketCall connect(int fd, TransportEndpoint remote) noexcept override {
        const auto a = address(remote); return result(::connect(fd,reinterpret_cast<const sockaddr*>(&a),sizeof(a)));
    }
    SocketCall poll(int fd, bool read, bool write, SocketReady& out) noexcept override {
        pollfd p{fd,static_cast<short>((read ? POLLIN : 0) | (write ? POLLOUT : 0)),0};
        const auto n = result(::poll(&p,1,0));
        if (n.value >= 0) out = {(p.revents&POLLIN)!=0,(p.revents&POLLOUT)!=0,(p.revents&(POLLERR|POLLNVAL))!=0,(p.revents&POLLHUP)!=0};
        return n;
    }
    SocketCall socket_error(int fd) noexcept override {
        int error = 0; socklen_t size = sizeof(error);
        if (::getsockopt(fd,SOL_SOCKET,SO_ERROR,&error,&size) != 0) return result(-1);
        return {error,0};
    }
    static SocketCall endpoint(int fd, TransportEndpoint& out, bool peer) noexcept {
        sockaddr_in a{}; socklen_t size = sizeof(a);
        const int n = peer ? ::getpeername(fd,reinterpret_cast<sockaddr*>(&a),&size) : ::getsockname(fd,reinterpret_cast<sockaddr*>(&a),&size);
        if (n < 0) return result(n);
        if (size < sizeof(a) || a.sin_family != AF_INET) return {-1,EAFNOSUPPORT};
        TransportEndpoint e{}; std::memcpy(e.ipv4.data(),&a.sin_addr,4); e.port=ntohs(a.sin_port); out=e; return {0,0};
    }
    SocketCall peer(int fd, TransportEndpoint& out) noexcept override { return endpoint(fd,out,true); }
    SocketCall local(int fd, TransportEndpoint& out) noexcept override { return endpoint(fd,out,false); }
    SocketCall send(int fd, const std::uint8_t* data, std::size_t size) noexcept override {
#ifdef __APPLE__
        return result(::send(fd,data,size,0));
#else
        return result(::send(fd,data,size,MSG_NOSIGNAL));
#endif
    }
    SocketCall receive(int fd, std::uint8_t* data, std::size_t size) noexcept override { return result(::recv(fd,data,size,0)); }
    SocketCall close(int fd) noexcept override { return result(::close(fd)); }
};
}
ControlSocketSyscalls& posix_control_socket_syscalls() noexcept { static PosixCalls calls; return calls; }
namespace {
class PosixInterfaces final : public LocalInterfaceSource {
    Status list(LocalInterfaceList& out) noexcept override {
        ifaddrs* all = nullptr;
        if (::getifaddrs(&all) != 0) return Status::transport_failure;
        LocalInterfaceList result{};
        for (const ifaddrs* i = all; i; i = i->ifa_next) {
            if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
            if (result.count == result.entries.size()) { result.truncated = true; break; }
            const auto* a = reinterpret_cast<const sockaddr_in*>(i->ifa_addr);
            LocalInterface entry{}; std::memcpy(entry.ipv4.data(), &a->sin_addr, 4);
            entry.up = (i->ifa_flags & IFF_UP) != 0; entry.running = (i->ifa_flags & IFF_RUNNING) != 0;
            entry.loopback = (i->ifa_flags & IFF_LOOPBACK) != 0;
            result.entries[result.count++] = entry;
        }
        ::freeifaddrs(all); out = result; return Status::ok;
    }
    Status route(const TransportEndpoint& server, Ipv4Address& out) noexcept override {
        // A connected UDP socket only selects a route; nothing is transmitted.
        const int fd = ::socket(AF_INET, SOCK_DGRAM, 0); if (fd < 0) return Status::transport_failure;
        sockaddr_in to{}; to.sin_family = AF_INET; to.sin_port = htons(server.port);
        std::memcpy(&to.sin_addr, server.ipv4.data(), 4);
        sockaddr_in a{}; socklen_t size = sizeof(a);
        const bool ok = ::connect(fd, reinterpret_cast<const sockaddr*>(&to), sizeof(to)) == 0 &&
                        ::getsockname(fd, reinterpret_cast<sockaddr*>(&a), &size) == 0 && a.sin_family == AF_INET;
        ::close(fd);
        if (!ok) return Status::not_found;
        std::memcpy(out.data(), &a.sin_addr, 4); return Status::ok;
    }
};
}
LocalInterfaceSource& posix_local_interfaces() noexcept { static PosixInterfaces source; return source; }
Status require_local_interface(const Ipv4Address& local, LocalInterfaceSource& source) noexcept {
    LocalInterfaceList list{};
    if (source.list(list) != Status::ok || list.count > list.entries.size()) return Status::transport_failure;
    bool present = false;
    for (std::size_t n = 0; n < list.count; ++n) {
        const auto& e = list.entries[n]; if (e.ipv4 != local) continue;
        present = true; if (e.up && e.running && !e.loopback) return Status::ok;
    }
    // An incomplete (truncated) enumeration cannot prove absence or inactivity: fail closed.
    if (list.truncated) return Status::transport_failure;
    return present ? Status::invalid_state : Status::not_found;
}
Status select_local_interface(const TransportEndpoint& server, LocalInterfaceSource& source, Ipv4Address& out) noexcept {
    Ipv4Address routed{};
    if (source.route(server, routed) == Status::ok && lan_unicast_address(routed) && routed != server.ipv4 &&
        require_local_interface(routed, source) == Status::ok) { out = routed; return Status::ok; }
    LocalInterfaceList list{};
    if (source.list(list) != Status::ok || list.count > list.entries.size()) return Status::transport_failure;
    int best = -1; std::size_t pick = 0; bool tie = false;
    for (std::size_t n = 0; n < list.count; ++n) {
        const auto& e = list.entries[n];
        if (!e.up || !e.running || e.loopback || !lan_unicast_address(e.ipv4) || e.ipv4 == server.ipv4) continue;
        int prefix = 0;
        for (std::size_t b = 0; b < 32; ++b) {
            const unsigned m = 0x80U >> (b % 8);
            if ((e.ipv4[b / 8] & m) != (server.ipv4[b / 8] & m)) break;
            ++prefix;
        }
        if (prefix > best) { best = prefix; pick = n; tie = false; }
        else if (prefix == best && e.ipv4 != list.entries[pick].ipv4) tie = true;
    }
    if (best < 0) return list.truncated ? Status::transport_failure : Status::not_found;
    if (tie) return Status::endpoint_conflict;
    out = list.entries[pick].ipv4; return Status::ok;
}
Status select_internet_interface(const TransportEndpoint& server, LocalInterfaceSource& source, Ipv4Address& out) noexcept {
    Ipv4Address routed{};
    if (source.route(server, routed) == Status::ok && internet_local_address(routed) && routed != server.ipv4 &&
        require_local_interface(routed, source) == Status::ok) { out = routed; return Status::ok; }
    LocalInterfaceList list{};
    if (source.list(list) != Status::ok || list.count > list.entries.size()) return Status::transport_failure;
    std::size_t found = 0; Ipv4Address pick{};
    for (std::size_t n = 0; n < list.count; ++n) {
        const auto& e = list.entries[n];
        if (!e.up || !e.running || e.loopback || !internet_local_address(e.ipv4) || e.ipv4 == server.ipv4) continue;
        if (found && e.ipv4 == pick) continue;
        ++found; pick = e.ipv4;
    }
    if (list.truncated) return Status::transport_failure;   // Cannot prove the choice is unique.
    if (found == 0) return Status::not_found;
    if (found > 1) return Status::endpoint_conflict;
    out = pick; return Status::ok;
}
ControlSocket::ControlSocket(SessionConfiguration c, ControlSocketOptions o, ControlSocketSyscalls& calls)
    : config_(std::move(c)), options_(o), calls_(calls) {}
Status ControlSocket::create(const SessionConfiguration& c, const ControlSocketOptions& o,
                             std::unique_ptr<ControlSocket>& out, ControlSocketSyscalls& calls) noexcept {
    return create_owner(c,o,out,calls,nullptr);
}
Status ControlSocket::create(const SessionConfiguration& c, const ControlSocketOptions& o,
                             std::unique_ptr<ControlSocket>& out, ControlSocketSyscalls& calls,
                             SimulatedTransportIo& data_io) noexcept {
    return create_owner(c,o,out,calls,&data_io);
}
Status ControlSocket::create_owner(const SessionConfiguration& c, const ControlSocketOptions& o,
                                   std::unique_ptr<ControlSocket>& out, ControlSocketSyscalls& calls,
                                   SimulatedTransportIo* data_io) noexcept {
    if (c.internet) {
        // I5 internet policy (relay profiles): the exact resolved server, explicit bind to the
        // policy's local address on an active interface. No substitution or fallback.
        const auto policy = validate_internet_policy(*c.internet); if (policy != Status::ok) return policy;
        if (c.lan || c.server.ipv4 != c.internet->server.ipv4 || c.server.port != c.internet->server.port || !o.source || o.source->ipv4 != c.internet->local) return Status::invalid_endpoint;
        const auto present = require_local_interface(c.internet->local, o.interfaces ? *o.interfaces : posix_local_interfaces());
        if (present != Status::ok) return present;
    } else if (!c.lan) {
        // Default policy, unchanged: loopback server and source only.
        if (c.server.ipv4 != loopback || c.server.port == 0 || (o.source && o.source->ipv4 != loopback && o.source->ipv4 != loopback_alias)) return Status::invalid_endpoint;
    } else {
        // Stage 4C.2.0 explicit LAN policy: exact server, explicit bind to the policy's local
        // address on an active interface. No substitution or fallback to another source.
        const auto policy = validate_lan_policy(*c.lan); if (policy != Status::ok) return policy;
        if (c.server.ipv4 != c.lan->server.ipv4 || c.server.port != c.lan->server.port || !o.source || o.source->ipv4 != c.lan->local) return Status::invalid_endpoint;
        const auto present = require_local_interface(c.lan->local, o.interfaces ? *o.interfaces : posix_local_interfaces());
        if (present != Status::ok) return present;
    }
    if (c.synthetic_transport_io) return Status::unsupported_profile;
    if (!o.connect_timeout_ms || !o.work_per_step || o.work_per_step > 32 || !o.write_chunk || o.write_chunk > 1024) return Status::invalid_argument;
    try {
        auto owner=std::unique_ptr<ControlSocket>(new ControlSocket(c,o,calls));
        const auto s=Session::create(c,data_io?*data_io:static_cast<SimulatedTransportIo&>(owner->data_io_),owner->session_); if (s!=Status::ok) return s;
        owner->external_data_=data_io!=nullptr;
        out=std::move(owner); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
ControlSocket::~ControlSocket() { if (session_) shutdown(); }
TransportTime ControlSocket::monotonic_ms() noexcept {
    return static_cast<TransportTime>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}
bool ControlSocket::pressure(Status s) noexcept { return s==Status::resource_exhausted || s==Status::capacity_reached; }
void ControlSocket::trace(ControlSocketAction a, Status s, int error, std::size_t bytes) noexcept {
    if (diag_count_ == diagnostics_.size()) { diag_begin_=(diag_begin_+1)%diagnostics_.size(); --diag_count_; ++totals_.diagnostic_drops; }
    diagnostics_[(diag_begin_+diag_count_)%diagnostics_.size()]={now_,{incarnation_,fd_},a,s,error,bytes}; ++diag_count_;
}
ControlSocketView ControlSocket::view() const noexcept {
    auto v=totals_; v.phase=phase_; v.token={incarnation_,fd_}; v.connection=connection_;
    const auto health=session_->health();
    const bool room=health.events<config_.events && (!health.requires_control_closure || leaving_);
    v.needs_step=phase_==ControlSocketPhase::establishing || (phase_==ControlSocketPhase::connected && (receipt_ || input_begin_<input_end_ || eof_ || queued_work_ || health.requires_control_closure));
    v.want_read=room && phase_==ControlSocketPhase::connected && input_begin_==input_end_ && !eof_ && !leaving_;
    v.want_write=phase_==ControlSocketPhase::connecting || (phase_==ControlSocketPhase::connected && room && !receipt_ && !pending_.bytes.empty());
    v.receipt_pending=receipt_.has_value(); v.input_bytes=input_end_-input_begin_; return v;
}
Status ControlSocket::diagnostics(std::vector<ControlSocketDiagnostic>& out) const noexcept {
    try { std::vector<ControlSocketDiagnostic> copy; copy.reserve(diag_count_);
        for(std::size_t n=0;n<diag_count_;++n) copy.push_back(diagnostics_[(diag_begin_+n)%diagnostics_.size()]);
        out=std::move(copy); return Status::ok;
    } catch(const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status ControlSocket::close_owned() noexcept {
    // Remove readiness/associations before the single close. Never retry close on EINTR.
    const int old=fd_; fd_=-1; read_ready_=false; write_ready_=false; hangup_=false; error_ready_=false;
    pending_.bytes.clear(); receipt_.reset(); queued_work_=false; input_begin_=input_end_=feed_size_=0; eof_=false;
    if(old < 0) return phase_==ControlSocketPhase::closure_uncertain ? Status::transport_failure : Status::ok;
    ++totals_.close_calls; const auto r=calls_.close(old);
    if(r.value<0) { phase_=ControlSocketPhase::closure_uncertain; totals_.error=r.error; trace(ControlSocketAction::close,Status::transport_failure,r.error); return Status::transport_failure; }
    ++totals_.confirmed_closes; phase_=ControlSocketPhase::closed; trace(ControlSocketAction::close,Status::ok); return Status::ok;
}
Status ControlSocket::fail(Status reason, int error, bool eof) noexcept {
    totals_.status=reason; totals_.error=error; trace(ControlSocketAction::failure,reason,error);
    if(connection_) {
        const auto s=eof ? session_->control_eof(connection_) : session_->control_failed(connection_,error);
        if(pressure(s)) session_->defer_control_loss(connection_,eof,error);
        else if(s!=Status::ok && !session_->health().requires_control_closure) session_->invalidate(reason,SessionLayer::control);
    } else session_->invalidate(reason,SessionLayer::control);
    close_owned(); return reason;
}
Status ControlSocket::start(TransportTime now) noexcept {
    if(phase_!=ControlSocketPhase::idle) return Status::invalid_state;
    if(now<now_) return Status::invalid_argument;
    if(incarnation_==std::numeric_limits<std::uint64_t>::max()) return Status::generation_exhausted;
    // Subtraction based deadlines cannot wrap, but reject a deadline that cannot be represented.
    if(now>std::numeric_limits<TransportTime>::max()-options_.connect_timeout_ms) return Status::invalid_argument;
    now_=started_=now; ++incarnation_; totals_.status=Status::ok; totals_.error=0; totals_.effective_source.reset();
    const auto tick=session_->advance_time(now); if(tick!=Status::ok) return tick;
    if(config_.lan || config_.internet) { const auto lan=lan_preflight(); if(lan!=Status::ok) return lan; }
    auto r=calls_.open(); trace(ControlSocketAction::open,r.value<0?Status::transport_failure:Status::ok,r.error);
    if(r.value<0) { phase_=ControlSocketPhase::closed; totals_.status=Status::transport_failure; totals_.error=r.error; return Status::transport_failure; }
    fd_=static_cast<int>(r.value); ++totals_.opened; phase_=ControlSocketPhase::connecting;
    for(unsigned stage=0;stage<3;++stage) {
        r=stage==0 ? calls_.nonblocking(fd_) : stage==1 ? calls_.close_on_exec(fd_) : calls_.no_sigpipe(fd_);
        if(r.value<0) { trace(ControlSocketAction::configure,Status::transport_failure,r.error); return fail(Status::transport_failure,r.error); }
    }
    if(options_.source) { r=calls_.bind(fd_,*options_.source); if(r.value<0) { trace(ControlSocketAction::bind,Status::transport_failure,r.error); return fail(Status::transport_failure,r.error); } }
    r=calls_.connect(fd_,config_.server);
    const bool pending=r.error==EINPROGRESS || r.error==EALREADY || r.error==EINTR;
    trace(ControlSocketAction::connect,r.value==0?Status::ok:pending?Status::pending:r.error==ECONNREFUSED?Status::refused:Status::transport_failure,r.error);
    if(r.value==0) { phase_=ControlSocketPhase::establishing; verify_stage_=0; return Status::pending; }
    if(r.error==EINPROGRESS || r.error==EALREADY || r.error==EINTR) return Status::pending;
    return fail(r.error==ECONNREFUSED?Status::refused:Status::transport_failure,r.error);
}
// LAN mode: the source interface must still be active when each connection starts. Fails
// closed before any socket exists; never substitutes another address.
Status ControlSocket::lan_preflight() noexcept {
    // I5: the same re-check for an internet (relay) session's local address.
    const auto s=require_local_interface(config_.lan ? config_.lan->local : config_.internet->local, options_.interfaces ? *options_.interfaces : posix_local_interfaces());
    if(s==Status::ok) return s;
    trace(ControlSocketAction::bind,s); phase_=ControlSocketPhase::closed; totals_.status=s; totals_.error=0; return s;
}
bool ControlSocket::terminal() noexcept {
    if(!session_->health().requires_control_closure) return false;
    if(leaving_) {
        SessionSnapshot s; if(session_->snapshot(s)!=Status::ok) return false;
        if(s.control.phase==ProControlPhase::leaving) return false;
    }
    close_owned(); return true;
}
Status ControlSocket::step(ControlSocketToken token, TransportTime now) noexcept {
    if(token.incarnation!=incarnation_ || token.descriptor!=fd_ || fd_<0) return Status::stale_operation;
    if(now<now_) return Status::invalid_argument;
    now_=now;
    if((phase_==ControlSocketPhase::connecting || phase_==ControlSocketPhase::establishing) && now-started_>=options_.connect_timeout_ms) {
        trace(ControlSocketAction::deadline,Status::timeout); return fail(Status::timeout,0);
    }
    auto status=session_->advance_time(now);
    if(terminal()) return totals_.status=session_->health().last_failure;
    if(status!=Status::ok) {
        trace(receipt_?ControlSocketAction::receipt:input_begin_<input_end_?ControlSocketAction::input:ControlSocketAction::pump,status);
        return status; // May already have advanced: never replay source I/O.
    }
    SocketReady ready{};
    const auto interests=view();
    if(phase_==ControlSocketPhase::connecting || interests.want_read || interests.want_write) {
        const auto r=calls_.poll(fd_,interests.want_read,interests.want_write,ready);
        if(r.value<0) return r.error==EINTR?Status::would_block:fail(Status::transport_failure,r.error);
        read_ready_=ready.readable; write_ready_=ready.writable; hangup_=ready.hangup; error_ready_=ready.error;
    }
    for(std::size_t n=0;n<options_.work_per_step && fd_>=0;++n) {
        if(phase_==ControlSocketPhase::connecting) {
            if(!ready.writable && !ready.readable && !ready.error && !ready.hangup) return Status::would_block;
            phase_=ControlSocketPhase::establishing; verify_stage_=0;
        }
        if(phase_==ControlSocketPhase::establishing) {
            SocketCall r; TransportEndpoint endpoint{};
            if(verify_stage_==0) {
                r=calls_.socket_error(fd_);
                if(r.value>=0 && r.value!=0) return fail(r.value==ECONNREFUSED?Status::refused:Status::transport_failure,static_cast<int>(r.value));
            } else if(verify_stage_==1) {
                r=calls_.peer(fd_,endpoint);
                if(r.value>=0 && !same_endpoint(endpoint,config_.server)) return fail(Status::invalid_endpoint,0);
            } else if(verify_stage_==2) {
                r=calls_.local(fd_,endpoint);
                if(r.value>=0) {
                    totals_.effective_source=endpoint;
                    const auto expected_ip=options_.source?options_.source->ipv4:loopback;
                    if(endpoint.ipv4!=expected_ip || !endpoint.port || (options_.source && options_.source->port && endpoint.port!=options_.source->port)) return fail(Status::invalid_endpoint,0);
                }
            } else {
                status=session_->transport_established(connection_);
                if(status!=Status::ok) return status;
                phase_=ControlSocketPhase::connected; trace(ControlSocketAction::verify,Status::ok); continue;
            }
            if(r.value<0) {
                if(r.error==EINTR) continue;
                if(r.error==ENOTCONN || r.error==EINPROGRESS) { verify_stage_=0; phase_=ControlSocketPhase::connecting; return Status::would_block; }
                return fail(Status::transport_failure,r.error);
            }
            ++verify_stage_; continue;
        }
        status=connected_action();
        if(terminal()) return totals_.status=session_->health().last_failure;
        if(status!=Status::ok) return status;
    }
    return Status::ok;
}
Status ControlSocket::connected_action() noexcept {
    if(error_ready_) {
        const auto error=calls_.socket_error(fd_);
        if(error.value<0) return error.error==EINTR?Status::ok:fail(Status::transport_failure,error.error);
        if(error.value!=0) return fail(Status::transport_failure,static_cast<int>(error.value));
        error_ready_=false; return Status::ok;
    }
    if(receipt_) {
        const auto r=*receipt_; const auto s=session_->report_control_write(r.token,r.result);
        if(pressure(s)) { ++totals_.receipt_retries; trace(ControlSocketAction::receipt,s,0,r.result.bytes); return s; }
        if(s!=Status::ok) return fail(s,0);
        receipt_.reset(); pending_.bytes.clear(); queued_work_=true;
        SessionSnapshot snap; // Login gate is based on accepted receipt, not the physical send.
        if(session_->snapshot(snap)==Status::ok) login_written_=snap.control.login_fully_written;
        return Status::ok;
    }
    if(!login_written_) {
        SessionSnapshot s; const auto status=session_->snapshot(s); if(status!=Status::ok) return status;
        login_written_=s.control.login_fully_written;
    }
    if(input_begin_<input_end_ && login_written_) {
        const auto amount=feed_size_?feed_size_:std::min(config_.control.parser.feed_bytes,input_end_-input_begin_);
        const auto s=session_->receive_control(connection_,{input_.data()+input_begin_,amount});
        if(s==Status::ok) { input_begin_+=amount; feed_size_=0; if(input_begin_==input_end_) input_begin_=input_end_=0; return Status::ok; }
        ++totals_.input_retries; trace(ControlSocketAction::input,s,0,amount);
        if(s==Status::capacity_reached) { if(amount>1) feed_size_=amount/2; return s; }
        if(s==Status::resource_exhausted) { feed_size_=amount; return s; }
        return fail(s,0);
    }
    if(eof_) { trace(ControlSocketAction::eof,Status::disconnected); return fail(Status::disconnected,0,true); }
    if(pending_.bytes.empty()) {
        const auto s=session_->pending_control_write(connection_,pending_);
        if(!pressure(s)) queued_work_=false;
        if(pressure(s)) return s;
        if(s!=Status::ok && s!=Status::would_block && s!=Status::not_found) return fail(s,0);
        if(!pending_.bytes.empty()) return Status::ok;
    }
    if(!pending_.bytes.empty() && write_ready_) {
        const auto r=calls_.send(fd_,pending_.bytes.data(),std::min(options_.write_chunk,pending_.bytes.size()));
        if(r.value<0) {
            trace(ControlSocketAction::write,Status::would_block,r.error);
            if(r.error==EINTR) return Status::ok;
            if(r.error==EAGAIN || r.error==EWOULDBLOCK) { write_ready_=false; return Status::would_block; }
            return fail(Status::transport_failure,r.error);
        }
        if(r.value==0) { write_ready_=false; trace(ControlSocketAction::write,Status::would_block); return Status::would_block; }
        const auto bytes=static_cast<std::size_t>(r.value);
        if(bytes>std::min(options_.write_chunk,pending_.bytes.size())) return fail(Status::transport_failure,0);
        totals_.sent+=bytes; receipt_=Receipt{pending_.token,{ProWriteDisposition::progress,bytes,0}};
        trace(ControlSocketAction::write,Status::ok,0,bytes); return Status::ok;
    }
    if(input_begin_==input_end_ && !leaving_ && (read_ready_ || hangup_)) {
        const auto r=calls_.receive(fd_,input_.data(),input_.size());
        if(r.value<0) {
            if(r.error==EINTR) return Status::ok;
            if(r.error==EAGAIN || r.error==EWOULDBLOCK) { read_ready_=false; return Status::would_block; }
            trace(ControlSocketAction::read,Status::transport_failure,r.error); return fail(Status::transport_failure,r.error);
        }
        if(r.value==0) { eof_=true; return Status::ok; }
        if(static_cast<std::uint64_t>(r.value)>input_.size()) return fail(Status::transport_failure,0);
        input_end_=static_cast<std::size_t>(r.value); totals_.received+=input_end_;
        trace(ControlSocketAction::read,Status::ok,0,input_end_); return Status::ok;
    }
    return Status::would_block;
}
Status ControlSocket::shutdown() noexcept {
    if(fd_<0) return close_owned();
    session_->invalidate(Status::cancelled); totals_.status=Status::cancelled;
    trace(ControlSocketAction::cancel,Status::cancelled); return close_owned();
}
Status ControlSocket::reset() noexcept {
    if(fd_>=0 || phase_!=ControlSocketPhase::closed) return Status::invalid_state;
    auto s=session_->pump(); if(s!=Status::ok) return s;
    s=session_->reset_control(true); if(s!=Status::ok) return s;
    phase_=ControlSocketPhase::idle; connection_=0; login_written_=false; leaving_=false; return Status::ok;
}
Status ControlSocket::login(ProOperationToken& out) noexcept {
    const auto s=phase_==ControlSocketPhase::connected ? session_->login(out) : Status::invalid_state; if(s==Status::ok) queued_work_=true; return s;
}
Status ControlSocket::scan(ProOperationToken& out) noexcept {
    const auto s=phase_==ControlSocketPhase::connected ? session_->scan(out) : Status::invalid_state; if(s==Status::ok) queued_work_=true; return s;
}
Status ControlSocket::join(ProOperationToken& out) noexcept {
    const auto s=phase_==ControlSocketPhase::connected ? session_->join(out) : Status::invalid_state; if(s==Status::ok) queued_work_=true; return s;
}
Status ControlSocket::leave(ProOperationToken& out) noexcept {
    if(phase_!=ControlSocketPhase::connected) return Status::invalid_state;
    if(receipt_) return Status::would_block; // Settle any physically sent heartbeat before replacing the queue.
    const auto s=session_->leave(out); if(s==Status::ok) { pending_.bytes.clear(); queued_work_=true; leaving_=true; terminal(); } return s;
}
Status ControlSocket::cancel_control(ProOperationToken token) noexcept {
    if(phase_!=ControlSocketPhase::connected) return Status::invalid_state;
    const auto s=session_->cancel_control(token); if(s==Status::ok) { totals_.status=Status::cancelled; close_owned(); } return s;
}
} // namespace mhnet

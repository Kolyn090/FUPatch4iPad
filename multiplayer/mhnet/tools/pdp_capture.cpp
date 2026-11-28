#include "pdp_capture.hpp"
#include "pro_probe.hpp"
#include "mhnet/lobby_codec.hpp"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
namespace mhnet::probe {
namespace {
SocketCall result(std::int64_t n) noexcept { return {n,n<0?errno:0}; }
sockaddr_in address(TransportEndpoint e) noexcept {
    sockaddr_in a{};
#ifdef __APPLE__
    a.sin_len=sizeof(a);
#endif
    a.sin_family=AF_INET; a.sin_port=htons(e.port); std::memcpy(&a.sin_addr,e.ipv4.data(),4); return a;
}
class PosixPdp final : public PdpCaptureSyscalls {
    SocketCall open() noexcept override { return result(::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP)); }
    SocketCall configure(int fd) noexcept override {
        auto flags=::fcntl(fd,F_GETFL,0); if(flags<0) return result(-1);
        if(::fcntl(fd,F_SETFL,flags|O_NONBLOCK)<0) return result(-1);
        flags=::fcntl(fd,F_GETFD,0); if(flags<0) return result(-1);
        return result(::fcntl(fd,F_SETFD,flags|FD_CLOEXEC)); // No address/port reuse.
    }
    SocketCall bind(int fd,TransportEndpoint e) noexcept override { auto a=address(e); return result(::bind(fd,reinterpret_cast<sockaddr*>(&a),sizeof(a))); }
    SocketCall local(int fd,TransportEndpoint& e) noexcept override {
        sockaddr_in a{}; socklen_t n=sizeof(a); auto r=result(::getsockname(fd,reinterpret_cast<sockaddr*>(&a),&n));
        if(r.value<0) return r;
        if(n!=sizeof(a) || a.sin_family!=AF_INET) return {-1,EAFNOSUPPORT};
        std::memcpy(e.ipv4.data(),&a.sin_addr,4); e.port=ntohs(a.sin_port); return r;
    }
    PdpRead receive(int fd,std::uint8_t* data,std::size_t capacity) noexcept override {
        sockaddr_in a{}; iovec v{data,capacity}; msghdr m{};
        m.msg_name=&a; m.msg_namelen=sizeof(a); m.msg_iov=&v; m.msg_iovlen=1;
        auto r=result(::recvmsg(fd,&m,0)); PdpRead out; out.call=r;
        if(r.value>=0) {
            out.source_valid=m.msg_namelen==sizeof(a) && a.sin_family==AF_INET;
            std::memcpy(out.source.ipv4.data(),&a.sin_addr,4); out.source.port=ntohs(a.sin_port);
            out.truncated=(m.msg_flags&(MSG_TRUNC|MSG_CTRUNC))!=0;
        }
        return out;
    }
    SocketCall close(int fd) noexcept override { return result(::close(fd)); }
};
std::string ip(Ipv4Address a) { return std::to_string(a[0])+"."+std::to_string(a[1])+"."+std::to_string(a[2])+"."+std::to_string(a[3]); }
std::string hex(const std::uint8_t* p,std::size_t size) {
    std::ostringstream s; for(std::size_t n=0;n<size;++n) s<<std::hex<<std::setw(2)<<std::setfill('0')<<static_cast<unsigned>(p[n]); return s.str();
}
bool current(const SessionSnapshot& s,ControlSocketView owner) {
    return owner.phase==ControlSocketPhase::connected && owner.connection && owner.token.incarnation &&
        s.health.backend_joined && !s.health.requires_control_closure && s.health.connection==owner.connection &&
        s.control.phase==ProControlPhase::backend_joined && !s.control.requires_connection_reset && s.control.connection==owner.connection &&
        s.health.generation && s.control.membership_generation==s.health.generation && s.roster.membership_active && s.roster.generation==s.health.generation;
}
}
PdpCaptureSyscalls& posix_pdp_capture_syscalls() noexcept { static PosixPdp calls; return calls; }
PdpCapture::PdpCapture(PdpCaptureSyscalls& calls,std::ostream& out,PdpCaptureOptions options) noexcept : calls_(calls),out_(out),options_(options) {}
PdpCapture::~PdpCapture() { try { close("destruction"); } catch(...) { /* Descriptor released before diagnostic output. */ } }
Status PdpCapture::start(TransportEndpoint local,TransportTime now) {
    if(view_.opened || local.ipv4!=Ipv4Address{127,0,0,2} || !options_.packets || options_.packets>256 ||
       !options_.bytes || options_.bytes>1048576 || options_.duration_ms<100 || options_.duration_ms>30000) return Status::invalid_argument;
    auto r=calls_.open(); if(r.value<0) { view_.error=r.error; view_.status=Status::transport_failure; return view_.status; }
    view_.descriptor=static_cast<int>(r.value); view_.opened=1; view_.incarnation=1; began_=previous_=now;
    r=calls_.configure(view_.descriptor);
    if(r.value>=0) r=calls_.bind(view_.descriptor,local);
    if(r.value>=0) r=calls_.local(view_.descriptor,view_.local);
    if(r.value<0 || view_.local.ipv4!=local.ipv4 || !view_.local.port || (local.port && view_.local.port!=local.port)) {
        view_.error=r.value<0?r.error:EADDRNOTAVAIL; view_.status=Status::transport_failure; close("bind_or_endpoint_failure"); return view_.status;
    }
    out_<<'['<<now<<"ms] pdp bound local="<<ip(view_.local.ipv4)<<':'<<view_.local.port<<" logical_destination="<<view_.local.port<<" port_offset=0 before_CONNECT=true incarnation="<<view_.incarnation
        <<" packet_limit="<<options_.packets<<" byte_limit="<<options_.bytes<<" duration_ms="<<options_.duration_ms<<" outbound_udp=disabled native_delivery=disabled\n";
    return Status::ok;
}
Status PdpCapture::close(const char* reason) {
    if(view_.descriptor<0) return view_.closure_uncertain?Status::transport_failure:Status::ok;
    const auto fd=view_.descriptor; view_.descriptor=-1; ++view_.close_calls; view_.finished=true;
    const auto r=calls_.close(fd);
    if(r.value==0) ++view_.confirmed_closes;
    else { view_.closure_uncertain=true; view_.error=r.error; view_.status=Status::transport_failure; } // Never retry an ambiguous close.
    out_<<"pdp close reason="<<reason<<" opened="<<view_.opened<<" close_calls="<<view_.close_calls<<" confirmed_closes="<<view_.confirmed_closes
        <<" status="<<status_name(view_.status)<<" errno="<<view_.error<<" packets="<<view_.packets<<" captured_bytes="<<view_.bytes<<" accepted="<<view_.accepted
        <<" rejected="<<view_.rejected<<" incomplete="<<view_.incomplete<<" oversized="<<view_.oversized<<'\n';
    return view_.closure_uncertain?Status::transport_failure:Status::ok;
}
bool PdpCapture::same_roster(const PeerSnapshot& peers) const noexcept {
    if(peers.generation!=observed_.generation || peers.peers.size()!=observed_.peers.size()) return false;
    for(std::size_t n=0;n<peers.peers.size();++n) {
        const auto& a=peers.peers[n]; const auto& b=observed_.peers[n];
        if(a.peer.mac!=b.peer.mac || a.peer.ipv4!=b.peer.ipv4 || a.local!=b.local || a.generation!=b.generation || a.membership!=b.membership) return false;
    }
    return true;
}
Status PdpCapture::step(const SessionSnapshot& s,ControlSocketView owner,TransportTime now) {
    if(view_.descriptor<0) return view_.status;
    if(now<previous_) { view_.status=Status::invalid_argument; close("clock_reversed"); return view_.status; } previous_=now;
    if(owner.phase!=ControlSocketPhase::connected || (joined_ && (!current(s,owner) || view_.generation!=s.health.generation ||
       view_.connection!=owner.connection || view_.control_incarnation!=owner.token.incarnation))) {
        view_.status=Status::stale_generation; close("control_or_membership_invalidated"); return view_.status;
    }
    if(now-began_>=options_.duration_ms) return close("observation_limit");
    const bool member=current(s,owner);
    if(member && !same_roster(s.roster)) { observed_=s.roster; boundary_=true; }
    if(member && !joined_) { joined_=true; view_.generation=s.health.generation; view_.connection=owner.connection; view_.control_incarnation=owner.token.incarnation; }
    for(unsigned work=0;work<8;++work) {
        auto r=calls_.receive(view_.descriptor,buffer_.data(),buffer_.size());
        if(r.call.value<0) {
            if(r.call.error==EAGAIN || r.call.error==EWOULDBLOCK) { if(member) boundary_=false; return Status::ok; }
            if(r.call.error==EINTR) return Status::ok;
            view_.error=r.call.error; view_.status=Status::transport_failure; close("receive_failure"); return view_.status;
        }
        if(static_cast<std::uint64_t>(r.call.value)>buffer_.size()) { view_.status=Status::invalid_length; close("invalid_syscall_count"); return view_.status; }
        const auto received=static_cast<std::size_t>(r.call.value); const auto saved=std::min(received,options_.bytes-view_.bytes);
        const bool complete=!r.truncated && saved==received;
        const bool oversize=received>kMaxLobbyDatagramBytes; PeerEntry peer;
        Status resolution=Status::missing_membership;
        if(member && !boundary_) {
            resolution=r.source_valid && r.source.port?resolve_transport_ipv4(s.roster,r.source.ipv4,peer):Status::invalid_endpoint;
            if(resolution==Status::ok && (peer.local || peer.membership!=PeerMembership::active || peer.generation!=s.health.generation)) resolution=Status::stale_generation;
            if(resolution==Status::not_found) for(const auto& old:s.roster.retiring) if(old.peer.ipv4==r.source.ipv4) resolution=Status::retiring_identity;
        }
        const bool accepted=resolution==Status::ok && complete && !oversize;
        ++view_.packets; view_.bytes+=saved; if(accepted) ++view_.accepted; else ++view_.rejected;
        if(!complete) ++view_.incomplete; if(oversize) ++view_.oversized;
        out_<<'['<<now<<"ms] pdp packet="<<view_.packets<<" datagram_length="<<(r.truncated?"unknown":std::to_string(received))<<" received_prefix="<<received
            <<" captured_bytes="<<saved<<" raw_complete="<<complete<<" os_truncated="<<r.truncated<<" oversized_lobby="<<oversize
            <<" source="<<ip(r.source.ipv4)<<':'<<r.source.port<<" logical_source="<<r.source.port<<" destination="<<ip(view_.local.ipv4)<<':'<<view_.local.port
            <<" logical_destination="<<view_.local.port<<" port_offset=0 generation="<<s.health.generation<<" socket_incarnation="<<view_.incarnation
            <<" connection="<<owner.connection<<" control_incarnation="<<owner.token.incarnation<<" accepted="<<accepted
            <<" resolution="<<status_name(resolution)<<" membership_boundary="<<boundary_<<" remote_mac="<<(resolution==Status::ok?hex(peer.peer.mac.data(),peer.peer.mac.size()):"unresolved")
            <<" raw_hex="<<hex(buffer_.data(),saved);
        if(accepted) {
            const auto inspected=inspect_lobby_datagram_layout(LobbyDirection::psp_to_native,{buffer_.data(),received});
            out_<<" inspection="<<status_name(inspected.status)<<" inspection_offset="<<inspected.offset<<" records="<<inspected.records<<" inspection_scope=header_and_boundaries_only";
        } else out_<<" inspection=not_attempted";
        out_<<" application_semantics=unverified native_delivery=disabled\n";
        if(view_.packets>=options_.packets || view_.bytes>=options_.bytes) return close("capture_budget");
    }
    return Status::ok;
}
} // namespace mhnet::probe

#pragma once
#include "mhnet/control_socket.hpp"
#include "test_support.hpp"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace test {
// Independent byte construction: no MHNet protocol encoder/decoder is used here.
inline mhnet::ProBytes login_bytes() {
    mhnet::ProBytes b(144,0); b[0]=1;
    const std::uint8_t mac[]{2,0x4d,0x48,0,0,1}; std::copy(mac,mac+6,b.begin()+1);
    const char name[]="Peer"; std::copy(name,name+4,b.begin()+7);
    const char product[]="ULUS10391"; std::copy(product,product+9,b.begin()+135); return b;
}
inline mhnet::ProBytes group_bytes() { return {2,'M','H','P','2','Q','0','0','0'}; }
inline mhnet::ProBytes scan_bytes() { return {4,'M','H','P','2','Q','0','0','0',2,0x4d,0x48,0,0,9}; }
inline mhnet::ProBytes peer_bytes() {
    mhnet::ProBytes b(139,0); b[0]=2; const char name[]="Remote"; std::copy(name,name+6,b.begin()+1);
    const std::uint8_t mac[]{2,0x4d,0x48,0,0,2}; std::copy(mac,mac+6,b.begin()+129);
    b[135]=192; b[136]=168; b[137]=1; b[138]=2; return b;
}
inline mhnet::ProBytes bssid_bytes() { return {6,2,0x4d,0x48,0,0,9}; }
inline mhnet::ProBytes disconnect_bytes() { return {3,192,168,1,2}; }
inline void append(mhnet::ProBytes& a, const mhnet::ProBytes& b) { a.insert(a.end(),b.begin(),b.end()); }
struct LoopbackDenied : std::runtime_error { using std::runtime_error::runtime_error; };
struct FixtureCounters { std::size_t opened{}, closes{}, live{}; };
// Listener and accepted fd are independent, RAII-owned, nonblocking, finite buffers.
class LoopbackControlFixture {
public:
    struct State {
        int listener{-1}, accepted{-1}; std::uint16_t port{};
        std::size_t history_bytes{}, response_bytes{}, response_sent{}, response_pending{}, response_chunk{};
        mhnet::SocketCall last_read{}, last_write{}; bool peer_eof{};
        std::size_t ticks{}, waits{}, opened{}, closes{}, live{};
    };
    State state() const noexcept {
        return {listener_,client_,port_,history.size(),out_.size(),sent_,out_.size()-sent_,chunk_,
                last_read_,last_write_,peer_eof_,ticks_,waits_,counts_.opened,counts_.closes,counts_.live};
    }
    explicit LoopbackControlFixture(FixtureCounters& counts) : counts_(counts) {
        listener_=::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
        if(listener_<0 && (errno==EPERM || errno==EACCES)) throw LoopbackDenied("socket(AF_INET): loopback permission denied");
        CHECK(listener_>=0); ++counts_.opened; ++counts_.live;
        try {
            configure(listener_);
            sockaddr_in a{};
#ifdef __APPLE__
            a.sin_len=sizeof(a);
#endif
            a.sin_family=AF_INET; a.sin_port=0; const std::uint8_t ip[]{127,0,0,1}; std::memcpy(&a.sin_addr,ip,4);
            const int bound=::bind(listener_,reinterpret_cast<const sockaddr*>(&a),sizeof(a));
            if(bound<0 && (errno==EPERM || errno==EACCES)) throw LoopbackDenied("bind(127.0.0.1): loopback permission denied");
            CHECK(bound==0); socklen_t size=sizeof(a); CHECK(::getsockname(listener_,reinterpret_cast<sockaddr*>(&a),&size)==0);
            CHECK(a.sin_family==AF_INET && std::memcmp(&a.sin_addr,ip,4)==0); port_=ntohs(a.sin_port); CHECK(port_!=0);
            CHECK(::listen(listener_,1)==0);
        } catch(...) { release(listener_); throw; }
    }
    ~LoopbackControlFixture() { release(client_); release(listener_); }
    LoopbackControlFixture(const LoopbackControlFixture&)=delete;
    LoopbackControlFixture& operator=(const LoopbackControlFixture&)=delete;
    std::uint16_t port() const { return port_; }
    void queue(const mhnet::ProBytes& bytes, std::size_t chunk=4096) {
        CHECK(out_.size()+bytes.size()<=16384); CHECK(chunk>0); append(out_,bytes); chunk_=chunk;
    }
    void stop_listener() { release(listener_); }
    void stop_client(bool abrupt=false) {
        if(client_>=0 && abrupt) { linger l{1,0}; CHECK(::setsockopt(client_,SOL_SOCKET,SO_LINGER,&l,sizeof(l))==0); }
        release(client_);
    }
    void tick(bool allow_read=true, bool allow_write=true) {
        ++ticks_;
        if(client_<0) {
            sockaddr_in peer{}; socklen_t size=sizeof(peer);
            const int fd=::accept(listener_,reinterpret_cast<sockaddr*>(&peer),&size);
            if(fd>=0) { client_=fd; ++counts_.opened; ++counts_.live; configure(fd); }
            else CHECK(errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR);
        }
        if(client_<0) return;
        if(allow_read) {
            std::uint8_t buffer[4096]; const auto n=::recv(client_,buffer,sizeof(buffer),0);
            last_read_={n,n<0?errno:0}; if(n==0) peer_eof_=true;
            if(n>0) { CHECK(history.size()+static_cast<std::size_t>(n)<=16384); history.insert(history.end(),buffer,buffer+n); }
            else if(n<0) CHECK(errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR || errno==ECONNRESET);
        }
        if(allow_write && sent_<out_.size()) {
#ifdef __APPLE__
            constexpr int flags=0;
#else
            constexpr int flags=MSG_NOSIGNAL;
#endif
            const auto n=::send(client_,out_.data()+sent_,std::min(chunk_,out_.size()-sent_),flags);
            last_write_={n,n<0?errno:0};
            if(n>0) sent_+=static_cast<std::size_t>(n);
            else if(n<0) CHECK(errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR || errno==EPIPE || errno==ECONNRESET);
        }
    }
    void wait(mhnet::ControlSocketView owner) {
        ++waits_;
        pollfd descriptors[3]{{listener_,POLLIN,0},{client_,static_cast<short>(POLLIN | (sent_<out_.size()?POLLOUT:0)),0},
            {owner.token.descriptor,static_cast<short>((owner.want_read?POLLIN:0)|(owner.want_write?POLLOUT:0)),0}};
        const int n=::poll(descriptors,3,2); CHECK(n>=0 || errno==EINTR);
    }
    mhnet::ProBytes history;
private:
    static void configure(int fd) {
        const int f=::fcntl(fd,F_GETFL,0); CHECK(f>=0); CHECK(::fcntl(fd,F_SETFL,f|O_NONBLOCK)==0);
        const int d=::fcntl(fd,F_GETFD,0); CHECK(d>=0); CHECK(::fcntl(fd,F_SETFD,d|FD_CLOEXEC)==0);
#ifdef __APPLE__
        const int one=1; CHECK(::setsockopt(fd,SOL_SOCKET,SO_NOSIGPIPE,&one,sizeof(one))==0);
#endif
    }
    void release(int& fd) { if(fd>=0) { const int old=fd; fd=-1; ++counts_.closes; --counts_.live; CHECK(::close(old)==0); } }
    FixtureCounters& counts_; int listener_{-1}, client_{-1}; std::uint16_t port_{};
    mhnet::ProBytes out_; std::size_t sent_{}, chunk_{4096};
    mhnet::SocketCall last_read_{}, last_write_{}; bool peer_eof_{}; std::size_t ticks_{}, waits_{};
};
} // namespace test

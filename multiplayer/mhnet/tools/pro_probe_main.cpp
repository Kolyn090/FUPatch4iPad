#include "pro_probe.hpp"
#include <cerrno>
#include <csignal>
#include <iostream>
#include <poll.h>

namespace {
volatile std::sig_atomic_t interrupted=0;
extern "C" void interrupt_handler(int signal) { interrupted=signal; } // Flag only; no Session/I/O in handler.
class Signals {
public:
    Signals() {
        struct sigaction action{}; action.sa_handler=interrupt_handler; sigemptyset(&action.sa_mask);
        int_ok_=::sigaction(SIGINT,&action,&old_int_)==0;
        if(int_ok_) term_ok_=::sigaction(SIGTERM,&action,&old_term_)==0;
    }
    ~Signals() { if(term_ok_) ::sigaction(SIGTERM,&old_term_,nullptr); if(int_ok_) ::sigaction(SIGINT,&old_int_,nullptr); }
    bool ok() const { return int_ok_ && term_ok_; }
private:
    struct sigaction old_int_{},old_term_{}; bool int_ok_{},term_ok_{};
};
class MonotonicRuntime final : public mhnet::probe::Runtime {
    mhnet::TransportTime now() noexcept override { return mhnet::ControlSocket::monotonic_ms(); }
    bool cancelled() noexcept override { return interrupted!=0; }
    int error() const noexcept override { return last_error_; }
    mhnet::Status wait(mhnet::ControlSocketView view,unsigned maximum_ms) noexcept override {
        pollfd p{view.token.descriptor,static_cast<short>((view.want_read?POLLIN:0)|(view.want_write?POLLOUT:0)),0};
        const int timeout=view.needs_step?0:static_cast<int>(maximum_ms);
        const auto result=::poll(&p,view.token.descriptor>=0?1U:0U,timeout);
        last_error_=result<0?errno:0;
        return result>=0 || last_error_==EINTR?mhnet::Status::ok:mhnet::Status::transport_failure;
    }
    int last_error_{};
};
}
int main(int argc,char** argv) {
    try {
        std::vector<std::string_view> arguments; for(int n=1;n<argc;++n) arguments.emplace_back(argv[n]);
        Signals signals; if(!signals.ok()) { std::cerr<<"signal setup failed; no sockets opened\n"; return 1; }
        MonotonicRuntime runtime;
        return mhnet::probe::command_line(arguments,runtime,mhnet::posix_control_socket_syscalls(),std::cout);
    } catch(const std::exception& error) { std::cerr<<"probe failed: "<<error.what()<<'\n'; return 1; }
}

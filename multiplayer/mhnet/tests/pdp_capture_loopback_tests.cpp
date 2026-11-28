#include "pdp_capture_fixture.hpp"
#include <cstring>
#include <iostream>
#include <sstream>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
using namespace mhnet;
namespace {
bool restricted(int e) { return e==EPERM || e==EACCES || e==EADDRNOTAVAIL; }
struct Denied { int error{}; };
sockaddr_in address(TransportEndpoint e) {
    sockaddr_in a{};
#ifdef __APPLE__
    a.sin_len=sizeof(a);
#endif
    a.sin_family=AF_INET; a.sin_port=htons(e.port); std::memcpy(&a.sin_addr,e.ipv4.data(),4); return a;
}
}
int main() {
    std::ostringstream output; probe::PdpCapture receiver(probe::posix_pdp_capture_syscalls(),output,{4,1024,2000});
    int sender=-1; unsigned opened=0,closed=0; int exit_code=0;
    try {
        const auto start=receiver.start({{127,0,0,2},0},ControlSocket::monotonic_ms());
        if(start!=Status::ok && restricted(receiver.view().error)) throw Denied{receiver.view().error};
        CHECK(start==Status::ok);
        auto s=test::capture_session(); auto c=test::capture_control();
        CHECK(receiver.step(s,c,ControlSocket::monotonic_ms())==Status::ok);
        sender=::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
        if(sender<0 && restricted(errno)) throw Denied{errno};
        CHECK(sender>=0); ++opened;
        // Same ephemeral physical port on two distinct loopback addresses, no reuse options.
        auto local=address({{127,0,0,1},receiver.view().local.port});
        const auto bound=::bind(sender,reinterpret_cast<sockaddr*>(&local),sizeof(local));
        if(bound<0 && restricted(errno)) throw Denied{errno};
        CHECK(bound==0);
        auto destination=address(receiver.view().local); const auto first=test::capture_payload(); const TransportBytes second{0x41,0x42,0x43};
        for(const auto& bytes:{first,second}) CHECK(::sendto(sender,bytes.data(),bytes.size(),0,reinterpret_cast<sockaddr*>(&destination),sizeof(destination))==static_cast<ssize_t>(bytes.size()));
        const auto began=ControlSocket::monotonic_ms();
        for(unsigned attempt=0;attempt<100 && receiver.view().packets<2;++attempt) {
            const auto now=ControlSocket::monotonic_ms(); CHECK(now-began<1000);
            pollfd p{receiver.view().descriptor,POLLIN,0}; CHECK(::poll(&p,1,10)>=0);
            CHECK(receiver.step(s,c,ControlSocket::monotonic_ms())==Status::ok);
        }
        CHECK(receiver.view().packets==2 && receiver.view().accepted==2);
        CHECK(output.str().find("raw_hex=414243")!=std::string::npos && output.str().find("inspection=ok")!=std::string::npos);
    } catch(const Denied& e) { std::cout<<"SKIP: owned UDP loopback bind/address unavailable or permission denied errno="<<e.error<<"\n"; exit_code=77; }
      catch(const std::exception& e) { std::cerr<<e.what()<<'\n'<<output.str(); exit_code=1; }
    if(sender>=0) { if(::close(sender)==0) ++closed; else exit_code=1; }
    if(receiver.close("fixture_cleanup")!=Status::ok) exit_code=1;
    const auto v=receiver.view();
    std::cout<<"UDP loopback descriptors: receiver "<<v.opened<<" opened / "<<v.confirmed_closes<<" confirmed closes; fixture "<<opened<<" opened / "<<closed<<" closed\n";
    if(v.opened!=v.confirmed_closes || opened!=closed) exit_code=1;
    if(exit_code==0) std::cout<<"pdp_capture_loopback: "<<test::checks<<" checks passed\n";
    return exit_code;
}

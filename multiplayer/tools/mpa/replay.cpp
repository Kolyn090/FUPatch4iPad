// Offline adapter only: all translation and policy decisions come from MHNet.
#include "mhnet/lobby_codec.hpp"
#include "mhnet/native_lobby.hpp"
#include <iostream>
#include <sstream>
#include <iomanip>
using namespace mhnet;
bool hex(const std::string& s, LobbyBytes& b) {
    if(s=="-") return true;
    if(s.size()%2) return false;
    for(std::size_t i=0;i<s.size();i+=2){unsigned n;std::istringstream in(s.substr(i,2));
        if(!(in>>std::hex>>n)||!in.eof())return false;b.push_back(static_cast<std::uint8_t>(n));}
    return true;
}
int main(){std::string line;
 while(std::getline(std::cin,line)){
    std::istringstream in(line);std::string direction,local,source,peers,outer,raw;
    if(!(in>>direction>>local>>source>>peers>>outer>>raw))return 2;
    auto mac=[](const std::string& s,MacAddress& m){LobbyBytes b;if(!hex(s,b)||b.size()!=6)return false;std::copy(b.begin(),b.end(),m.begin());return true;};
    PeerConfig self;MacAddress src{},dst{};LobbyBytes data;
    if(!mac(local,self.mac)||!mac(source,src)||!mac(outer,dst)||!hex(raw,data))return 2;
    self.ipv4={10,0,0,1};self.nickname="offline";std::unique_ptr<PeerRegistry> registry;
    auto setup=PeerRegistry::create(self,registry);MembershipGeneration gen{};
    if(setup==Status::ok)setup=registry->begin_membership(gen);
    std::istringstream list(peers);std::string peer;unsigned slot=2;
    while(std::getline(list,peer,',')&&setup==Status::ok){if(peer=="-")continue;PeerConfig p;
        if(!mac(peer,p.mac))return 2;p.ipv4={10,0,0,static_cast<std::uint8_t>(slot++)};p.nickname="offline";setup=registry->connect(gen,p);}
    const bool inspect=direction.rfind("inspect_",0)==0;
    if(inspect)direction=direction.substr(8);
    LobbyContext c;c.direction=direction=="psp_to_native"?LobbyDirection::psp_to_native:LobbyDirection::native_to_psp;
    c.source=src;c.generation=gen;c.allow_local_source=true;c.experimental_hall=true;
    LobbyBytes out;LobbyResult result{setup,0,0};Status policy=Status::ok;bool eligible=true;
    if(setup==Status::ok){if(inspect){LobbyRoute route;result=inspect_lobby_route(c,{data.data(),data.size()},route);}
        else result=translate_lobby_datagram(*registry,c,{data.data(),data.size()},out);
        if(!inspect && c.direction==LobbyDirection::native_to_psp){LobbyRoute route;policy=preflight_outbound_lobby_route(c,dst,{data.data(),data.size()},route);
            eligible=native::outbound_lobby_eligible(data.data(),data.size());}}
    std::cout<<static_cast<unsigned>(result.status)<<' '<<result.offset<<' '<<result.records<<' '
             <<static_cast<unsigned>(policy)<<' '<<eligible<<' ';
    if(out.empty())std::cout<<'-';else for(auto b:out)std::cout<<std::hex<<std::setw(2)<<std::setfill('0')<<static_cast<unsigned>(b);
    std::cout<<std::dec<<'\n';
 }
}

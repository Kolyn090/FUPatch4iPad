#include "mhnet/native_send_fidelity.hpp"
#include "mhnet/lobby_codec.hpp"
#include <algorithm>
#include <cstring>
#include <limits>
namespace mhnet::native {
void SendFidelity::activate(std::uint64_t now) noexcept {
    if(state.load()!=FidelityState::waiting) return;
    if(now>std::numeric_limits<std::uint64_t>::max()-30000) { state.store(FidelityState::inconclusive); return; }
    record.fields[Activated]=now; state.store(FidelityState::armed);
}
void SendFidelity::tick(std::uint64_t now) noexcept {
    const auto s=state.load();
    if((s==FidelityState::armed || s==FidelityState::candidate) && now>=record.fields[Activated] &&
       now-record.fields[Activated]>=30000) state.store(FidelityState::inconclusive);
}
namespace {
constexpr std::size_t header=1024;
void put(std::uint8_t* p,std::uint64_t v) { for(unsigned i=0;i<8;++i) p[i]=static_cast<std::uint8_t>(v>>(8*i)); }
std::uint64_t get(const std::uint8_t* p) { std::uint64_t v=0; for(unsigned i=0;i<8;++i) v|=std::uint64_t(p[i])<<(8*i); return v; }
std::uint64_t checksum(const std::uint8_t* p,std::size_t n) {
    std::uint64_t h=14695981039346656037ULL;
    for(std::size_t i=0;i<n;++i) { h^=(i>=1016 && i<1024)?0:p[i]; h*=1099511628211ULL; } return h;
}
bool sizes(const SendFidelityRecord& r) {
    return r.fields[OriginalSize]>0 && r.fields[OriginalSize]<=8192 && r.fields[TranslatedSize]>0 &&
        r.fields[TranslatedSize]<=8192 && r.fields[ActualSize]>0 && r.fields[ActualSize]<=8192;
}
}
bool encode_send_fidelity(const SendFidelityRecord& r,std::uint8_t* p,std::size_t cap,std::size_t& n) noexcept {
    if(!p || !sizes(r)) return false;
    n=header+static_cast<std::size_t>(r.fields[OriginalSize]+r.fields[TranslatedSize]+r.fields[ActualSize]);
    if(n>cap) return false;
    std::fill_n(p,n,0); std::memcpy(p,"MHNTXF01",8); put(p+8,1); put(p+16,n);
    for(std::size_t i=0;i<FieldCount;++i) put(p+24+i*8,r.fields[i]);
    std::size_t at=512;
    for(std::size_t i=0;i<kMaxPeers;++i) { std::memcpy(p+at,r.macs[i].data(),6); at+=6; std::memcpy(p+at,r.ips[i].data(),4); at+=4; }
    for(const auto* a:{&r.outer,&r.peer,&r.admitted_peer}) { std::memcpy(p+at,a->data(),6); at+=6; }
    for(const auto* a:{&r.local,&r.remote,&r.admitted_remote}) { std::memcpy(p+at,a->data(),4); at+=4; }
    at=header;
    for(auto pair:{std::make_pair(&r.original,OriginalSize),std::make_pair(&r.translated,TranslatedSize),std::make_pair(&r.actual,ActualSize)}) {
        const auto size=static_cast<std::size_t>(r.fields[pair.second]); std::memcpy(p+at,pair.first->data(),size); at+=size;
    }
    put(p+1016,checksum(p,n)); return true;
}
bool decode_send_fidelity(const std::uint8_t* p,std::size_t n,SendFidelityRecord& r) noexcept {
    if(!p || n<header || n>kFidelityFileLimit || std::memcmp(p,"MHNTXF01",8) || get(p+8)!=1 || get(p+16)!=n || get(p+1016)!=checksum(p,n)) return false;
    r={}; for(std::size_t i=0;i<FieldCount;++i) r.fields[i]=get(p+24+i*8);
    if(!sizes(r) || header+r.fields[OriginalSize]+r.fields[TranslatedSize]+r.fields[ActualSize]!=n) return false;
    std::size_t at=512;
    for(std::size_t i=0;i<kMaxPeers;++i) { std::memcpy(r.macs[i].data(),p+at,6); at+=6; std::memcpy(r.ips[i].data(),p+at,4); at+=4; }
    for(auto* a:{&r.outer,&r.peer,&r.admitted_peer}) { std::memcpy(a->data(),p+at,6); at+=6; }
    for(auto* a:{&r.local,&r.remote,&r.admitted_remote}) { std::memcpy(a->data(),p+at,4); at+=4; }
    at=header;
    for(auto pair:{std::make_pair(&r.original,OriginalSize),std::make_pair(&r.translated,TranslatedSize),std::make_pair(&r.actual,ActualSize)}) {
        const auto size=static_cast<std::size_t>(r.fields[pair.second]); std::memcpy(pair.first->data(),p+at,size); at+=size;
    }
    std::array<std::uint8_t,kFidelityFileLimit> canonical{}; std::size_t written=0;
    return encode_send_fidelity(r,canonical.data(),canonical.size(),written) && written==n && std::equal(p,p+n,canonical.begin());
}
bool compare_send_fidelity(const SendFidelityRecord& r) noexcept {
    const auto& f=r.fields;
    if(!sizes(r) || f[RosterCount]<2 || f[RosterCount]>kMaxPeers || f[Broadcast]>1 || !f[Sequence] ||
       !f[Generation] || !f[Epoch] || !f[Revision] || !f[Core] || !f[Routing] || !f[Resource] ||
       !f[OpId] || f[OpId]!=f[ActualOpId] || f[OpGeneration]!=f[ActualOpGeneration] || f[OpIncarnation]!=f[ActualOpIncarnation] || !f[OpIncarnation] || f[OpGeneration]!=f[Core] || f[PeerGeneration]!=f[Generation] || !f[PeerIncarnation] ||
       f[PeerGeneration]!=f[AdmissionPeerGeneration] || f[PeerIncarnation]!=f[AdmissionPeerIncarnation] || r.peer!=r.admitted_peer || r.remote!=r.admitted_remote ||
       f[PermitGeneration]!=f[Generation] || f[PermitEpoch]!=f[Epoch] || f[PermitRevision]!=f[Revision] ||
       f[PermitCore]!=f[Core] || f[PermitRouting]!=f[Routing] || f[PermitResource]!=f[Resource] ||
       f[ActualResource]!=f[Resource] || f[Committed]!=1 || f[Consumed]!=1 || f[LocalPort]!=10000 || f[RemotePort]!=10000 ||
       f[ResultBits]!=f[ActualSize] || f[SavedErrno]!=0 || f[TranslatedSize]!=f[ActualSize] ||
       f[Selected]<f[Activated] || f[Observed]<f[Selected] || f[Observed]-f[Activated]>=30000 || f[Queued]>f[Selected]) return false;
    try {
        for(std::size_t i=static_cast<std::size_t>(f[RosterCount]);i<kMaxPeers;++i)
            if(r.macs[i]!=MacAddress{} || r.ips[i]!=Ipv4Address{}) return false;
        for(std::size_t i=0;i<f[RosterCount];++i) for(std::size_t j=0;j<i;++j)
            if(r.macs[i]==r.macs[j] || r.ips[i]==r.ips[j]) return false;
        std::unique_ptr<PeerRegistry> registry;
        if(PeerRegistry::create({r.macs[0],r.ips[0],"local"},registry)!=Status::ok) return false;
        MembershipGeneration g; if(registry->begin_membership(g)!=Status::ok) return false;
        bool destination=false;
        for(std::size_t i=1;i<f[RosterCount];++i) {
            if(registry->connect(g,{r.macs[i],r.ips[i],"remote"})!=Status::ok) return false;
            if(r.macs[i]==r.peer && r.ips[i]==r.remote) destination=true;
        }
        if(!destination || r.local!=r.ips[0] || (f[Broadcast] ? r.outer!=kBroadcastMac : r.outer!=r.peer)) return false;
        if(!outbound_lobby_eligible(r.original.data(),static_cast<std::size_t>(f[OriginalSize]))) return false;
        LobbyContext c; c.direction=LobbyDirection::native_to_psp; c.source=r.macs[0]; c.generation=g; c.allow_local_source=true; c.experimental_hall=true;
        LobbyRoute route; const LobbyInput input{r.original.data(),static_cast<std::size_t>(f[OriginalSize])};
        if(preflight_outbound_lobby_route(c,r.outer,input,route)!=Status::ok) return false;
        LobbyBytes expected; if(translate_lobby_datagram(*registry,c,input,expected).status!=Status::ok || expected.size()!=f[TranslatedSize]) return false;
        return std::equal(expected.begin(),expected.end(),r.translated.begin()) && std::equal(expected.begin(),expected.end(),r.actual.begin());
    } catch(...) { return false; }
}
}

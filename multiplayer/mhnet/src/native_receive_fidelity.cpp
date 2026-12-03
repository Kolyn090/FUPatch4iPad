#include "mhnet/native_receive_fidelity.hpp"
#include "mhnet/lobby_codec.hpp"
#include "mhnet/identity.hpp"
#include <algorithm>
#include <cstring>
#include <limits>

namespace mhnet::native {
static_assert(sizeof(unsigned short) == 2, "native receive port ABI");
void ReceiveFidelity::abandon() noexcept {
    auto s = state.load(std::memory_order_acquire);
    while (s == FidelityState::armed || s == FidelityState::candidate)
        if (state.compare_exchange_weak(s, FidelityState::inconclusive, std::memory_order_acq_rel)) return;
}
namespace {
bool range(const void* p, std::size_t n, std::uintptr_t& lo, std::uintptr_t& hi) noexcept {
    lo = reinterpret_cast<std::uintptr_t>(p);
    if (!p || n > std::numeric_limits<std::uintptr_t>::max() - lo) return false;
    hi = lo + n; return true;
}
bool overlaps(std::uintptr_t a, std::uintptr_t b, std::uintptr_t c, std::uintptr_t d) noexcept { return a < d && c < b; }
constexpr std::size_t header = 320;
const std::uint8_t magic[8] = {'M','H','N','R','X','F','0','1'};
void put(std::uint8_t* b, std::size_t at, std::uint64_t v, unsigned n) noexcept {
    for (unsigned i = 0; i < n; ++i) b[at + i] = static_cast<std::uint8_t>(v >> (i * 8));
}
std::uint64_t get(const std::uint8_t* b, std::size_t at, unsigned n) noexcept {
    std::uint64_t v = 0; for (unsigned i = 0; i < n; ++i) v |= static_cast<std::uint64_t>(b[at + i]) << (i * 8); return v;
}
// Detect incomplete/corrupted transfer, not an authenticity claim. Review inventory uses SHA-256.
std::uint64_t checksum(const std::uint8_t* b, std::size_t n) noexcept {
    std::uint64_t h = 14695981039346656037ULL;
    for (std::size_t i = 0; i < n; ++i) { h ^= (i >= 312 && i < 320) ? 0 : b[i]; h *= 1099511628211ULL; } return h;
}
bool bounds(const FidelityRecord& f) noexcept {
    const auto& e = f.input;
    return e.valid && e.peers >= 2 && e.peers <= kMaxPeers && e.original_size > 0 && e.original_size <= e.capacity &&
        e.translated_size > 0 && e.translated_size <= e.capacity && f.returned > 0 && f.returned <= 8192 &&
        f.max_length > 0 && f.returned <= f.max_length;
}
}
void ReceiveFidelity::observe(FidelityReceipt receipt, int result, int capacity, const void* buffer,
                              const char* sender, const void* port, std::uint64_t now) noexcept {
    if (!receipt.observation || state.load(std::memory_order_acquire) != FidelityState::claimed) return;
    std::uintptr_t a,b,c,d,e,f;
    // Reads are restricted to the same invocation's successfully written ranges. Aliasing can
    // overwrite one output with another; do not fabricate independent outputs in that case.
    // An untyped byte view avoids an aligned ushort load (including fortified memcpy instrumentation).
    if (receipt.observation != record.observation || now >= receipt.deadline_ms || result <= 0 || capacity <= 0 ||
        result > capacity || result > 8192 || !range(buffer, static_cast<std::size_t>(result), a,b) ||
        !range(sender, 16, c,d) || !range(port, sizeof(unsigned short), e,f) ||
        overlaps(a,b,c,d) || overlaps(a,b,e,f) || overlaps(c,d,e,f)) {
        state.store(FidelityState::inconclusive, std::memory_order_release); return;
    }
    record.returned = result; record.max_length = capacity; record.delivered_ms = now;
    std::memcpy(record.actual.data(), buffer, static_cast<std::size_t>(result));
    std::memcpy(record.actual_sender.data(), sender, 16);
    const auto* port_bytes = static_cast<const volatile unsigned char*>(port);
    const unsigned char raw_port[2] = {port_bytes[0], port_bytes[1]};
    std::memcpy(&record.actual_port, raw_port, sizeof raw_port);
    output_copies.fetch_add(1); state.store(FidelityState::complete, std::memory_order_release);
}
bool encode_fidelity(const FidelityRecord& f, std::uint8_t* b, std::size_t cap, std::size_t& size) noexcept {
    size = 0; if (!b || !bounds(f)) return false;
    const auto& e = f.input; const auto n = header + e.original_size + e.translated_size + static_cast<std::size_t>(f.returned);
    if (n > cap || n > kFidelityFileLimit) return false;
    std::memset(b, 0, header); std::memcpy(b, magic, 8); put(b,8,1,4); put(b,12,n,4);
    put(b,16,f.observation,8); put(b,24,e.generation,8); put(b,32,f.context.generation,8); put(b,40,f.context.epoch,8); put(b,48,f.context.revision,8);
    put(b,56,f.ticket.generation,8); put(b,64,f.ticket.incarnation,4); put(b,68,e.source_port,2); put(b,70,e.destination_port,2);
    put(b,72,f.actual_port,2); put(b,74,2u + (e.experimental_hall ? 1u : 0u),2);
    put(b,76,e.original_size,4); put(b,80,e.translated_size,4); put(b,84,static_cast<unsigned>(f.returned),4);
    put(b,88,static_cast<unsigned>(f.max_length),4); put(b,92,e.peers,4);
    put(b,96,f.activated_ms,8); put(b,104,f.selected_ms,8); put(b,112,f.delivered_ms,8);
    put(b,120,f.popped,8); put(b,128,f.evicted,8); put(b,136,f.flushed,8); put(b,144,f.delivered_ordinal,8);
    std::memcpy(b+152,e.source.data(),6); std::memcpy(b+158,f.ticket.mac.data(),6); std::memcpy(b+164,f.actual_sender.data(),16);
    for (std::size_t i=0;i<e.peers;++i) { std::memcpy(b+180+i*10,e.macs[i].data(),6); std::memcpy(b+186+i*10,e.ipv4[i].data(),4); }
    put(b,220,f.delivered_evicted,8); put(b,228,f.delivered_flushed,8);
    put(b,236,f.delivered_context.generation,8); put(b,244,f.delivered_context.epoch,8); put(b,252,f.delivered_context.revision,8);
    put(b,260,f.delivered_ticket.generation,8); put(b,268,f.delivered_ticket.incarnation,4); std::memcpy(b+272,f.delivered_ticket.mac.data(),6); put(b,278,f.entry_port,2);
    auto at=header; std::memcpy(b+at,e.original.data(),e.original_size); at+=e.original_size;
    std::memcpy(b+at,e.translated.data(),e.translated_size); at+=e.translated_size;
    std::memcpy(b+at,f.actual.data(),static_cast<std::size_t>(f.returned)); put(b,312,checksum(b,n),8); size=n; return true;
}
bool decode_fidelity(const std::uint8_t* b, std::size_t n, FidelityRecord& f) noexcept {
    if (!b || n < header || n > kFidelityFileLimit || std::memcmp(b,magic,8) || get(b,8,4)!=1 || get(b,12,4)!=n || get(b,312,8)!=checksum(b,n)) return false;
    const auto original=get(b,76,4), translated=get(b,80,4), returned=get(b,84,4), capacity=get(b,88,4), peers=get(b,92,4), flags=get(b,74,2);
    if (!original || original>8192 || !translated || translated>8192 || !returned || returned>8192 || !capacity || capacity>static_cast<unsigned>(std::numeric_limits<int>::max()) || returned>capacity ||
        peers<2 || peers>4 || (flags!=2 && flags!=3) || header+original+translated+returned!=n) return false;
    for (std::size_t i=180+static_cast<std::size_t>(peers)*10;i<220;++i) if (b[i]) return false;
    for (std::size_t i=280;i<312;++i) if (b[i]) return false;
    f = {}; auto& e=f.input; e.valid=true; e.experimental_hall=(flags&1)!=0;
    f.observation=get(b,16,8); e.generation=get(b,24,8); f.context={get(b,32,8),get(b,40,8),get(b,48,8)};
    f.ticket.generation=get(b,56,8); f.ticket.incarnation=static_cast<std::uint32_t>(get(b,64,4));
    e.source_port=static_cast<std::uint16_t>(get(b,68,2)); e.destination_port=static_cast<std::uint16_t>(get(b,70,2)); f.actual_port=static_cast<std::uint16_t>(get(b,72,2));
    e.original_size=static_cast<std::size_t>(original); e.translated_size=static_cast<std::size_t>(translated); e.peers=static_cast<std::size_t>(peers);
    f.returned=static_cast<int>(returned); f.max_length=static_cast<int>(capacity);
    f.activated_ms=get(b,96,8); f.selected_ms=get(b,104,8); f.delivered_ms=get(b,112,8);
    f.popped=get(b,120,8); f.evicted=get(b,128,8); f.flushed=get(b,136,8); f.delivered_ordinal=get(b,144,8);
    std::memcpy(e.source.data(),b+152,6); std::memcpy(f.ticket.mac.data(),b+158,6); std::memcpy(f.actual_sender.data(),b+164,16);
    for (std::size_t i=0;i<e.peers;++i) { std::memcpy(e.macs[i].data(),b+180+i*10,6); std::memcpy(e.ipv4[i].data(),b+186+i*10,4); }
    f.delivered_evicted=get(b,220,8); f.delivered_flushed=get(b,228,8);
    f.delivered_context={get(b,236,8),get(b,244,8),get(b,252,8)};
    f.delivered_ticket.generation=get(b,260,8); f.delivered_ticket.incarnation=static_cast<std::uint32_t>(get(b,268,4));
    std::memcpy(f.delivered_ticket.mac.data(),b+272,6); f.entry_port=static_cast<std::uint16_t>(get(b,278,2));
    auto at=header; std::memcpy(e.original.data(),b+at,e.original_size); at+=e.original_size;
    std::memcpy(e.translated.data(),b+at,e.translated_size); at+=e.translated_size; std::memcpy(f.actual.data(),b+at,static_cast<std::size_t>(f.returned)); return true;
}
bool compare_fidelity(const FidelityRecord& f, bool full) noexcept {
    if (!bounds(f) || f.observation!=1 || !f.context.generation || !f.context.epoch || !f.context.revision ||
        !same_receive_token(f.context,f.delivered_context) || f.delivered_ticket.generation!=f.ticket.generation ||
        f.delivered_ticket.incarnation!=f.ticket.incarnation || f.delivered_ticket.mac!=f.ticket.mac || f.entry_port!=10000 ||
        f.delivered_evicted!=f.evicted || f.delivered_flushed!=f.flushed ||
        f.ticket.generation!=f.context.generation || !f.ticket.incarnation || f.ticket.broadcast || f.ticket.mac!=f.input.source ||
        f.popped==std::numeric_limits<std::uint64_t>::max() || f.evicted==std::numeric_limits<std::uint64_t>::max() ||
        f.flushed==std::numeric_limits<std::uint64_t>::max() || f.delivered_ordinal!=f.popped+1 ||
        f.selected_ms<f.activated_ms || f.delivered_ms<f.selected_ms || f.delivered_ms-f.activated_ms>=30000 ||
        f.input.source_port!=10000 || f.input.destination_port!=10000 || f.actual_port!=10000) return false;
    try {
        const auto& e=f.input; std::unique_ptr<PeerRegistry> registry;
        // connect() is intentionally idempotent. Evidence slots must nevertheless denote
        // distinct active identities, including distinct local/remote IPv4 mappings.
        for (std::size_t i=0;i<e.peers;++i) for (std::size_t j=0;j<i;++j)
            if (e.macs[i]==e.macs[j] || e.ipv4[i]==e.ipv4[j]) return false;
        if (PeerRegistry::create({e.macs[0],e.ipv4[0],"Evidence"},registry)!=Status::ok) return false;
        MembershipGeneration g{}; if (registry->begin_membership(g)!=Status::ok) return false;
        // Normalize the recorded nonzero membership counter to this fresh offline registry.
        // Generation is an eligibility label, not a wire field or an alias input.
        if (!e.generation) return false;
        for (std::size_t i=1;i<e.peers;++i) if (registry->connect(g,{e.macs[i],e.ipv4[i],"Evidence"})!=Status::ok) return false;
        std::array<MacAddress,kMaxPeers> macs{}; std::array<Ipv4Address,kMaxPeers> ips{}; std::size_t count=0;
        if (!registry->copy_active_identities(g,macs,ips,count) || count!=e.peers) return false;
        for (std::size_t i=0;i<count;++i) if (macs[i]!=e.macs[i] || ips[i]!=e.ipv4[i]) return false;
        LobbyContext context; context.generation=g; context.source=e.source; context.experimental_hall=e.experimental_hall;
        LobbyBytes native; if (translate_lobby_datagram(*registry,context,{e.original.data(),e.original_size},native).status!=Status::ok) return false;
        LobbyRoute route; if (inspect_lobby_route(context,{e.original.data(),e.original_size},route).status!=Status::ok || !route.records || route.conflicting_unicast ||
            !(route.broadcast==route.records || (route.unicast==route.records && std::equal(e.macs[0].begin(),e.macs[0].end(),route.destination.begin())))) return false;
        NativePeerAlias alias{}; if (encode_unicast(e.source,alias)!=Status::ok) return false;
        const auto copied=std::min(native.size(),static_cast<std::size_t>(f.max_length));
        return native.size()==e.translated_size && std::equal(native.begin(),native.end(),e.translated.begin()) &&
            static_cast<std::size_t>(f.returned)==copied && (!full || copied==native.size()) &&
            std::equal(native.begin(),native.begin()+static_cast<std::ptrdiff_t>(copied),f.actual.begin()) && alias==f.actual_sender;
    } catch (...) { return false; }
}
}

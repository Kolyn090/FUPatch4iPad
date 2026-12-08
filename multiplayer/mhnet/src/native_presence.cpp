#include "mhnet/native_presence.hpp"
#include "mhnet/native_adapter.hpp"
#include "mhnet/hunter_diagnostic.hpp"
#include "mhnet/identity.hpp"
namespace mhnet::native {
PresenceTick native_presence_tick(HunterMemory& memory,std::uintptr_t slide) noexcept {
    PresenceTick out{};
    auto read=[&](std::uint64_t a,void* p,std::size_t n){return a>=4096&&a<=UINT64_MAX-n&&memory.read(a,p,n);};
    std::uint64_t pointer=0,lobby=0;
    if(!read(slide+0x1006183c0ULL,&pointer,8)||!read(pointer,&lobby,8))return out;
    std::uint8_t enabled=0,state=0;
    if(!read(lobby+0xd,&enabled,1)||!read(lobby+0x187c,&state,1))return out;
    if(!enabled||state<1||state>4){out.valid=true;return out;}
    std::uint8_t count=0;NativePeerAlias local{};
    if(!read(lobby+0x1477,&count,1)||count>4||!read(slide+0x1007558ccULL,local.data(),16))return out;
    for(unsigned i=0;i<count;++i){
        NativePeerAlias alias{};std::uint8_t status=0;const auto record=lobby+0x740+i*0x130;
        if(!read(record,alias.data(),16)||!read(record+0xe1,&status,1))return PresenceTick{};
        if(alias==local||status<1||status>4)continue;
        MacAddress mac{};if(decode_unicast(alias,mac)!=Status::ok||out.count==out.peers.size())return PresenceTick{};
        for(std::size_t j=0;j<out.count;++j)if(out.peers[j]==alias)return PresenceTick{};
        out.peers[out.count++]=alias;
    }
    out.valid=true;return out;
}
bool native_presence_callsite(const std::array<std::uint8_t,16>& uuid,std::uintptr_t base,
                              std::uintptr_t address,PresenceCall call) noexcept {
    constexpr std::array<std::uint8_t,16> expected{0xcc,0xc8,0x30,0x2e,0x3f,0xac,0x5c,0x3f,0xa2,0xbe,0xe2,0x3d,0xd4,0xed,0x32,0x4a};
    const auto offset=call==PresenceCall::update?0x228b20U:0x228ee4U;
    return uuid==expected&&base!=0&&address>=base&&address-base==offset;
}
bool native_delete_callsite(const std::array<std::uint8_t,16>& uuid,std::uintptr_t base,
                            std::uintptr_t address,DeleteCaller caller) noexcept {
    constexpr std::array<std::uint8_t,16> expected{0xcc,0xc8,0x30,0x2e,0x3f,0xac,0x5c,0x3f,0xa2,0xbe,0xe2,0x3d,0xd4,0xed,0x32,0x4a};
    std::uintptr_t offset=0;
    switch(caller){case DeleteCaller::quest_status:offset=0x801cU;break;case DeleteCaller::hall_timeout:offset=0x228ee4U;break;
                   case DeleteCaller::quest_loop:offset=0x2c1e58U;break;default:return false;}
    return uuid==expected&&base!=0&&address>=base&&address-base==offset;
}
HallState native_hall_state(HunterMemory& memory,std::uintptr_t slide) noexcept {
    HallState out{};
    auto read=[&](std::uint64_t a,void* p,std::size_t n){return a>=4096&&a<=UINT64_MAX-n&&memory.read(a,p,n);};
    auto object=[&](std::uint64_t got,std::uint64_t& obj){std::uint64_t cell=0;return read(slide+got,&cell,8)&&read(cell,&obj,8)&&obj>=4096;};
    const std::uint64_t base=slide+0x10074cb40ULL;
    std::uint8_t room=0;
    if(!read(base,&room,1))return out;
    out.room_state=room;
    std::uint64_t lobby=0,lb=0,sys=0;
    std::uint8_t status=0,quest=0;std::int32_t scene=0;
    if(object(0x1006183c0ULL,lobby)&&read(lobby+0x187c,&status,1))out.status=status;
    if(object(0x100618400ULL,lb)&&read(lb+0x34,&scene,4))out.lb_scene=scene;
    if(object(0x100618378ULL,sys)&&read(sys+0x28,&quest,1))out.quest_index=quest;
    if(!read(base+0x24,&out.platform_count,4))return out;
    for(std::size_t i=0;i<4;++i){
        if(!read(base+0x28+i*16,out.platform[i].data(),16))return out;
        if(!read(base+0x68+i*0x130,out.table[i].data(),16))return out;
    }
    out.valid=true;return out;
}
bool same_hall_state(const HallState& a,const HallState& b) noexcept {
    return a.valid==b.valid&&a.room_state==b.room_state&&a.status==b.status&&a.lb_scene==b.lb_scene&&
           a.quest_index==b.quest_index&&a.platform_count==b.platform_count&&a.platform==b.platform&&a.table==b.table;
}
} // namespace mhnet::native

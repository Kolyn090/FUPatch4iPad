#pragma once
// Passive registration observations. No observer means no packet walk or logging work.
#include "mhnet/identity.hpp"
#include <atomic>
namespace mhnet {
struct RegistrationObservation {
    const char* stage; std::uint64_t generation, incarnation, operation, epoch, revision;
    MacAddress peer, destination; unsigned key; std::size_t offset, bytes;
    int status, error; unsigned source_port, destination_port; std::uint32_t sequence{};
};
using RegistrationObserver = void (*)(const RegistrationObservation&) noexcept;
inline std::atomic<RegistrationObserver> registration_observer{nullptr};
inline bool registration_key(unsigned k) noexcept {
    return k==0x6003 || k==0x6004 || k==0x6005 || k==0x6101 || k==0x6201 || k==0x6202;
}
inline unsigned registration_mask(const std::uint8_t* data,std::size_t size,bool native) noexcept {
    unsigned mask=0; const std::size_t header=native?30:20;
    if(!data)return 0;
    for(std::size_t off=4;off+header<=size;) {
        const auto* r=data+off; unsigned key=(unsigned(r[2])<<8)|r[3];
        if(key>=0x6003 && key<=0x6005)mask|=1U<<(key-0x6003);
        if(key==0x6101)mask|=8;
        if(key==0x6201)mask|=16;
        if(key==0x6202)mask|=32;
        std::size_t body=(unsigned(r[4])<<8)|r[5];
        if(body>size-off-header)break;
        off+=header+body;
    }
    return mask;
}
inline void registration_note(const char* stage, const std::uint8_t* data, std::size_t size, bool native,
    std::uint64_t gen, MacAddress peer={}, std::uint64_t incarnation=0, int status=0,
    std::uint64_t operation=0, std::uint64_t epoch=0, std::uint64_t revision=0,
    int error=0, unsigned source_port=10000, unsigned destination_port=10000) noexcept {
    const auto observer=registration_observer.load(std::memory_order_relaxed);
    if (!observer || !data || size<4) return;
    const std::size_t header=native?30:20;
    for(std::size_t off=4;off+header<=size;) {
        const auto* r=data+off; const unsigned key=(unsigned(r[2])<<8)|r[3];
        const std::size_t body=(unsigned(r[4])<<8)|r[5];
        if(registration_key(key)) {
            MacAddress dest{};
            if(native) { if(decode_broadcast(r+10,16,dest)!=Status::ok) (void)decode_unicast(r+10,16,dest); }
            else for(unsigned i=0;i<6;++i)dest[i]=r[10+i];
            observer({stage,gen,incarnation,operation,epoch,revision,peer,dest,key,off,size,
                      status,error,source_port,destination_port,
                (std::uint32_t(data[0])<<24)|(std::uint32_t(data[1])<<16)|(std::uint32_t(data[2])<<8)|data[3]});
        }
        if(body>size-off-header)break;
        off+=header+body;
    }
}
}

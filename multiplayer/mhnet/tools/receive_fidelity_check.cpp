// Read-only decoder: never opens sockets or writes the source evidence.
#include "mhnet/native_receive_fidelity.hpp"
#include <cstdio>
#include <cstring>
#include <memory>
int main(int argc, char** argv) {
    using namespace mhnet::native;
    if (argc<2 || argc>3 || (argc==3 && std::strcmp(argv[2],"--allow-truncated"))) {
        std::fprintf(stderr,"usage: mhnet_receive_fidelity_check FILE [--allow-truncated]\n"); return 2;
    }
    auto bytes=std::make_unique<std::array<std::uint8_t,kFidelityFileLimit+1>>();
    auto record=std::make_unique<FidelityRecord>();
    FILE* file=std::fopen(argv[1],"rb"); if (!file) { std::perror("evidence"); return 2; }
    const auto size=std::fread(bytes->data(),1,bytes->size(),file); const bool error=std::ferror(file)!=0; std::fclose(file);
    if (error || !decode_fidelity(bytes->data(),size,*record)) { std::fprintf(stderr,"INVALID: incomplete, corrupt, unsupported or oversized evidence\n"); return 1; }
    const auto& r=*record;
    std::printf("format=1 observation=%llu membership=%llu generation=%llu epoch=%llu revision=%llu\n",
        static_cast<unsigned long long>(r.observation),static_cast<unsigned long long>(r.input.generation),
        static_cast<unsigned long long>(r.context.generation),static_cast<unsigned long long>(r.context.epoch),static_cast<unsigned long long>(r.context.revision));
    std::printf("original=%zu translated=%zu returned=%d capacity=%d port=%u source_mapping=registry sender=",r.input.original_size,r.input.translated_size,r.returned,r.max_length,r.actual_port);
    for (auto c:r.actual_sender) std::printf("%02x",c); std::puts("");
    for (std::size_t i=0;i<r.input.peers;++i) { std::printf("registry[%zu]=",i); for (auto c:r.input.macs[i]) std::printf("%02x",c);
        const auto& ip=r.input.ipv4[i]; std::printf("@%u.%u.%u.%u%s\n",ip[0],ip[1],ip[2],ip[3],i==0?" local":""); }
    if (!compare_fidelity(r,argc!=3)) { std::fprintf(stderr,"MISMATCH: codec, routing, caller ABI or correlation metadata\n"); return 1; }
    std::puts(argc==3?"PASS: codec and caller ABI (truncation permitted)":"PASS: full codec and actual caller outputs"); return 0;
}

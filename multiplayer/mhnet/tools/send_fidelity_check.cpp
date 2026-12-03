#include "mhnet/native_send_fidelity.hpp"
#include <cstdio>
#include <memory>
int main(int argc,char** argv) {
    using namespace mhnet::native;
    if(argc!=2) { std::fprintf(stderr,"usage: mhnet_send_fidelity_check FILE\n"); return 2; }
    auto b=std::make_unique<std::array<std::uint8_t,kFidelityFileLimit+1>>();
    auto r=std::make_unique<SendFidelityRecord>();
    FILE* f=std::fopen(argv[1],"rb"); if(!f) { std::perror("evidence"); return 2; }
    const auto n=std::fread(b->data(),1,b->size(),f); const bool error=std::ferror(f)!=0; std::fclose(f);
    if(error || !decode_send_fidelity(b->data(),n,*r)) { std::puts("INVALID: outgoing evidence format/integrity"); return 1; }
    if(!compare_send_fidelity(*r)) { std::puts("MISMATCH: translation, actual syscall or correlation"); return 1; }
    const auto& v=r->fields; const auto& ip=r->remote;
    std::printf("PASS: native-to-PSP translation and actual socket arguments/result\nsequence=%llu operation=%llu native=%llu psp=%llu destination=%u.%u.%u.%u:%llu\n",
        (unsigned long long)v[Sequence],(unsigned long long)v[OpId],(unsigned long long)v[OriginalSize],
        (unsigned long long)v[ActualSize],ip[0],ip[1],ip[2],ip[3],(unsigned long long)v[RemotePort]); return 0;
}

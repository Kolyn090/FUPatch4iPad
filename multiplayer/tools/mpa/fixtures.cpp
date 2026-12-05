// Reuse the existing independent PSP/native test builders, not another codec.
#define main mpa_unused_test_main
#include "../../mhnet/tests/hall_codec_tests.cpp"
#undef main
#include <iostream>
#include <iomanip>
void emit_hex(const LobbyBytes& b){for(auto v:b)std::cout<<std::hex<<std::setw(2)<<std::setfill('0')<<static_cast<unsigned>(v);std::cout<<std::dec;}
int main(){
 for(bool form:{true,false}){
    auto emit=[&](const char* name,const LobbyBytes& a,const LobbyBytes& b){std::cout<<name<<' '<<(form?"psp_to_native":"native_to_psp")<<' ';emit_hex(datagram(a));std::cout<<' ';emit_hex(datagram(b));std::cout<<'\n';};
    Header h;h.key=0x6003;h.repeat=2;emit("hall_poll",record(form,h,{}),record(!form,h,{}));
    for(unsigned phase=0;phase<4;++phase){auto m=sample_minidata();m.status=phase==0||phase==3?2:3;m.flag=phase==1?1:0;m.room_owner=phase?1:0;m.room_byte=phase?4:0;
        emit(("minidata_"+std::to_string(phase)).c_str(),md_record(form,m),md_record(!form,m));}
    emit("quest_ad",quest_ad(form),quest_ad(!form));
    emit("quest_join",quest_join(form),quest_join(!form));
    emit("quest_roster",quest_roster(form),quest_roster(!form));
 }
}

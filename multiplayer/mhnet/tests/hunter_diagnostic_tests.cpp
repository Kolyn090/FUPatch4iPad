#include "mhnet/hunter_diagnostic.hpp"
#include "test_support.hpp"
#include <map>
#include <thread>
#include <atomic>
#include <cstring>
using namespace mhnet::native;
namespace {
constexpr std::uint64_t task=0x10000,manager=0x20000,dm=0x30000,object=0x40000,roster=0x50000,visit=0x60000;
struct Memory:HunterMemory {
 std::map<std::uint64_t,std::uint8_t> bytes;
 bool fail_bound{};
 std::atomic<bool> block{false},entered{false},release{false};
 bool read(std::uint64_t a,void* p,std::size_t n) noexcept override {
    if(block.load()&&!entered.exchange(true)){while(!release.load())std::this_thread::yield();}
    if(fail_bound&&a==object+0x240)return false;
    for(std::size_t i=0;i<n;++i){auto f=bytes.find(a+i);if(f==bytes.end())return false;static_cast<std::uint8_t*>(p)[i]=f->second;}return true;
 }
 template<class T>void put(std::uint64_t a,T v){const auto* p=reinterpret_cast<const std::uint8_t*>(&v);for(std::size_t i=0;i<sizeof v;++i)bytes[a+i]=p[i];}
 void singleton(std::uint64_t g,std::uint64_t v){put(g,g+0x10000000ULL);put(g+0x10000000ULL,v);}
 Memory(){
    singleton(0x100618408ULL,task);singleton(0x1006182b0ULL,manager);singleton(0x100618230ULL,dm);
    std::array<std::uint8_t,16> id{};id[0]=42;put(task+0x70,id);put(roster,id);
    id[0]=1;put(0x1007558ccULL,id);put(visit+12,std::uint32_t{1});put(visit+0x428,std::uint32_t{0});
    put(manager+0x4c,std::uint32_t{0});put(manager+0x20,object);put(dm+48+8,std::uint8_t{2});put(dm+48+16,std::uint64_t{0xabc});
    put(object+0x240,std::uint64_t{0});put(object+8,std::uint32_t{4});put(roster+300,std::int16_t{601});put(roster+0xe1,std::uint8_t{2});
    std::array<std::uint8_t,66> ack{};ack[0]=42;ack[64]=0;ack[65]=1;put(roster+0xea,ack);
 }
};
HunterRegisters regs(){HunterRegisters r{};r.x[0]=visit;r.x[19]=visit;r.x[20]=1;r.x[21]=object;return r;}
void start(HunterDiagnostic& c){c.arm(true);c.poll(1000,7,true);CHECK(c.state.load()==HunterDiagnostic::acquiring);}
void defaults_bounds(){Memory m;HunterDiagnostic c;auto r=regs();c.observe(HunterEvent::visit,r,m,0,1001);CHECK(c.count==0);c.arm(false);c.poll(1000,1,true);CHECK(c.state.load()==HunterDiagnostic::disabled);
 start(c);c.observe(HunterEvent::visit,r,m,0,999);CHECK(c.count==0);c.observe(HunterEvent::visit,r,m,0,1001);CHECK(c.count==1);CHECK(c.records[0].slot==1&&c.records[0].identity[0]==42&&c.records[0].generation==7);
 c.observe(HunterEvent::visit,r,m,0,1002);CHECK(c.count==1);m.put(visit+0x428,std::uint32_t{1});c.observe(HunterEvent::visit,r,m,0,1003);CHECK(c.count==2&&c.records[1].phase==1);
 c.poll(1000+HunterDiagnostic::window_ms-1,7,true);CHECK(c.state.load()==HunterDiagnostic::acquiring);c.poll(1000+HunterDiagnostic::window_ms,7,true);CHECK(c.state.load()==HunterDiagnostic::complete&&c.finish_reason==1);c.observe(HunterEvent::visit,r,m,0,1001+HunterDiagnostic::window_ms);CHECK(c.count==2);c.arm(true);CHECK(c.state.load()==HunterDiagnostic::complete);
 HunterDiagnostic g;start(g);g.poll(1002,8,true);CHECK(g.finish_reason==2);
 HunterDiagnostic q;start(q);q.poll(1002,7,false);CHECK(q.finish_reason==2);
}
void identities(){Memory m;HunterDiagnostic c;start(c);auto r=regs();m.put(visit+12,std::uint32_t{0});c.observe(HunterEvent::visit,r,m,0,1001);CHECK(c.count==0);m.put(visit+12,std::uint32_t{4});c.observe(HunterEvent::visit,r,m,0,1001);CHECK(c.count==0);m.put(visit+12,std::uint32_t{1});c.observe(HunterEvent::visit,r,m,0,1001);CHECK(c.count==1);
 std::array<std::uint8_t,16> other{};other[0]=43;m.put(task+0x70,other);c.observe(HunterEvent::visit,r,m,0,2001);CHECK(c.count==1&&c.records[0].identity[0]==42);
}
void binding(unsigned kind){Memory m;HunterDiagnostic c;start(c);auto r=regs();r.x[0]=object;c.observe(HunterEvent::allocation,r,m,0,1001);CHECK(c.count==1&&c.records[0].object==object&&c.records[0].result==static_cast<unsigned>(HunterResult::allocated));
 r.x[10]=dm+48;c.observe(HunterEvent::binding_input,r,m,0,1002);CHECK(c.records[1].ready==2&&c.records[1].resource==0xabc);
 if(kind!=3){r.x[8]=0xabc;c.observe(HunterEvent::binding_store,r,m,0,1003);CHECK(c.records[2].store==0xabc);}
 m.put(object+0x240,std::uint64_t{kind==0?0xabcULL:kind==1?0:0xdefULL});if(kind==4)m.fail_bound=true;
 c.observe(HunterEvent::initialized,r,m,0,1004);const auto& b=c.records[c.count-1];
 auto expected=kind==0?HunterResult::binding_matches_store:kind==1?HunterResult::binding_missing:kind==2?HunterResult::binding_differs:kind==3?HunterResult::binding_unattributed:HunterResult::observation;
 CHECK(b.result==static_cast<unsigned>(expected));CHECK(b.object==object);
 if(kind==4){CHECK((b.reads&64U)==0);CHECK(c.read_failures.load()>0);}else CHECK((b.reads&64U)!=0);
 CHECK(std::string(hunter_result_name(b.result))!="invalid");
}
void allocation_resources(){Memory m;HunterDiagnostic c;start(c);auto r=regs();r.x[19]=1;r.x[0]=0;c.observe(HunterEvent::resources,r,m,0,1001);CHECK(c.records[0].result==static_cast<unsigned>(HunterResult::resource_pending));r.x[0]=1;c.observe(HunterEvent::resources,r,m,0,1002);CHECK(c.records[1].result==static_cast<unsigned>(HunterResult::resource_ready));
 r.x[0]=0;c.observe(HunterEvent::allocation,r,m,0,1003);CHECK(c.records[2].result==static_cast<unsigned>(HunterResult::allocation_failed)&&c.state.load()==HunterDiagnostic::complete&&c.finish_reason==4);
}
void presence(){Memory m;HunterDiagnostic c;start(c);auto r=regs();r.x[25]=roster;c.observe(HunterEvent::timeout,r,m,0,1001);CHECK(c.records[0].counter==601&&c.records[0].caller==0x100228ed8ULL);m.put(roster+300,std::int16_t{0});
 r.x[0]=roster;r.x[30]=0x100228ee4ULL;c.observe(HunterEvent::deletion,r,m,0,1002);CHECK(c.records[1].result==static_cast<unsigned>(HunterResult::timeout_deletion)&&c.records[1].store==1);
 r.x[30]=0x10000801cULL;c.observe(HunterEvent::deletion,r,m,0,1003);CHECK(c.records[2].result==static_cast<unsigned>(HunterResult::other_deletion)&&c.records[2].store==0);
 r.x[19]=roster;m.put(roster+300,std::int16_t{599});c.observe(HunterEvent::acknowledgment,r,m,0,1004);CHECK(c.records[3].counter==599&&c.records[3].acknowledgment[0]==42&&c.records[3].acknowledgment[65]==1);
 r.sp=0x80000;std::array<std::uint8_t,66> ack{};ack[0]=42;ack[65]=1;m.put(r.sp+0x134,ack);std::array<std::uint8_t,16> id{};id[0]=42;m.put(r.sp+0xf8,id);
 c.observe(HunterEvent::acknowledgment_dispatch,r,m,0,1005);CHECK(c.records[4].source[0]==42&&c.records[4].identity[0]==42);
 c.observe(HunterEvent::deletion_all,r,m,0,1006);CHECK(c.records[5].caller==0x10000801cULL);
 r.x[1]=roster;r.x[30]=0x10022aab4ULL;c.observe(HunterEvent::game_removal,r,m,0,1007);CHECK(c.records[6].event==14&&c.records[6].caller==0x10022aab4ULL&&c.records[6].identity[0]==42);
 CHECK(c.records[0].counter==601); // Ownership: later game-memory reset cannot change stored evidence.
}
void sustained_departure(){Memory m;HunterDiagnostic c;start(c);auto r=regs();
 c.observe(HunterEvent::visit,r,m,0,1001);c.poll(91000,7,true);CHECK(c.state.load()==HunterDiagnostic::acquiring);
 r.x[1]=roster;r.x[30]=0x10022aab4ULL;c.observe(HunterEvent::game_removal,r,m,0,91001);
 CHECK(c.count==2&&c.records[1].event==14&&c.records[1].identity[0]==42);
 c.poll(120999,7,true);CHECK(c.state.load()==HunterDiagnostic::acquiring);c.poll(121000,7,true);
 CHECK(c.state.load()==HunterDiagnostic::complete&&c.finish_reason==1);
}
void capacity_concurrency(){Memory m;HunterDiagnostic c;start(c);auto r=regs();r.x[25]=roster;
 for(unsigned i=0;i<HunterDiagnostic::capacity;++i)c.observe(HunterEvent::timeout,r,m,0,1001+i);
 CHECK(c.count==HunterDiagnostic::capacity&&c.finish_reason==3);c.observe(HunterEvent::timeout,r,m,0,2000);CHECK(c.count==HunterDiagnostic::capacity);
 HunterDiagnostic q;start(q);m.block=true;std::thread t([&]{q.observe(HunterEvent::timeout,r,m,0,1001);});while(!m.entered.load())std::this_thread::yield();q.observe(HunterEvent::timeout,r,m,0,1002);CHECK(q.collisions.load()==1);m.release=true;t.join();CHECK(q.count==1);
}
void notifications(){
 Memory m;HunterDiagnostic c;start(c);auto r=regs();r.x[30]=0x10022aaa8ULL;r.x[2]=3;r.x[21]=roster;r.x[1]=roster+16;
 constexpr std::uint64_t lobby=roster-0x740;m.singleton(0x1006183c0ULL,lobby);m.put(lobby+0x1477,std::uint8_t{1});
 std::array<std::uint8_t,18> name{};name[0]=0xff;name[17]=0x80;m.put(roster+16,name);
 unsigned observed=0;c.presence_context=&observed;c.presence_observer=[](void* p,HunterRecord& v) noexcept {++*static_cast<unsigned*>(p);v.presence_observation=1;v.incarnation=77;};
 c.observe(HunterEvent::notification,r,m,0,91000);CHECK(c.count==1&&c.records[0].identity_resolution==1&&c.records[0].identity[0]==42);
 CHECK(c.records[0].notification_lr==r.x[30]&&c.records[0].notification_name==name&&c.records[0].notification_kind==3&&c.records[0].caller==0x10022aaa8ULL);CHECK(observed==1&&c.records[0].incarnation==77);
 // Same display name on another identity cannot substitute for the verified producer record.
 m.put(lobby+0x1477,std::uint8_t{2});std::array<std::uint8_t,16> other{};other[0]=43;m.put(roster+0x130,other);m.put(roster+0x140,name);
 r.x[30]=0x10022b8dcULL;r.x[2]=2;r.x[19]=roster+0x130;r.x[1]=roster+0x140;
 c.observe(HunterEvent::notification,r,m,0,91001);CHECK(c.records[1].identity[0]==43&&c.records[1].identity_resolution==1);
 m.put(roster+0x130,c.records[0].identity);c.observe(HunterEvent::notification,r,m,0,91002);CHECK(c.records[2].identity_resolution==3&&observed==2);
 r.x[30]=0x10000801cULL;c.observe(HunterEvent::notification,r,m,0,91003);CHECK(c.records[3].identity_resolution==0&&observed==2);
 r.x[30]=0x10022aaa8ULL;r.x[2]=3;r.x[1]=roster+17;c.observe(HunterEvent::notification,r,m,0,91004);CHECK(c.records[4].identity_resolution==2&&observed==2);
 m.bytes.erase(roster+16);r.x[1]=roster+16;c.observe(HunterEvent::notification,r,m,0,91005);CHECK(!(c.records[5].reads&1024U));
 c.poll(121000,7,true);CHECK(c.state.load()==HunterDiagnostic::complete);c.observe(HunterEvent::notification,r,m,0,121001);CHECK(c.count==6);
}
void suite(){defaults_bounds();identities();for(unsigned k=0;k<5;++k)binding(k);allocation_resources();presence();notifications();sustained_departure();capacity_concurrency();}
}
int main(){return test::run("hunter_diagnostic",suite);}

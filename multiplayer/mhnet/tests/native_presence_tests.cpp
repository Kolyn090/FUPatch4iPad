#include "mhnet/native_lobby.hpp"
#include "mhnet/native_presence.hpp"
#include "mhnet/hunter_diagnostic.hpp"
#include <map>
#include "test_support.hpp"
#include <atomic>
#include <thread>
#include <cstring>
using namespace mhnet;
using namespace mhnet::native;
namespace {
constexpr MacAddress local{2,0x4d,0x48,0,0,1},aMac{0xf8,0x3c,0x60,0x7e,0x1b,0xb7},bMac{2,0x4d,0x48,0,0,3},cMac{2,0x4d,0x48,0,0,4};
struct ClockFake:Clock {std::atomic<std::uint64_t> value{1000};std::uint64_t now_ms() noexcept override{return value.load();}};
struct Config:ConfigSource {NativeConfig c;Config(){c.mac=local;c.nickname="MHNet";c.hall.hall=24000;CHECK(native_custom_descriptor(24000,c.hall.room));c.hall.group={'M','H','P','2','Q','0','0','0'};c.lobby_udp=LobbyUdpMode::bidirectional;}
 ConfigStatus load(NativeConfig& out) override{out=c;return ConfigStatus::ok;}};
std::vector<std::uint8_t> packet(unsigned key=0x6101,unsigned status=2,std::uint32_t sequence=1,std::uint16_t transaction=1){
 const auto body=key==0x6101?188U:0U;std::vector<std::uint8_t> b(34+body);b[4]=2;b[5]=0x10;b[6]=static_cast<std::uint8_t>(key>>8);b[7]=static_cast<std::uint8_t>(key);
 for(unsigned i=0;i<4;++i)b[i]=static_cast<std::uint8_t>(sequence>>(24U-i*8U));
 b[10]=static_cast<std::uint8_t>(transaction>>8);b[11]=static_cast<std::uint8_t>(transaction);
 b[8]=static_cast<std::uint8_t>(body>>8);b[9]=static_cast<std::uint8_t>(body);std::copy(kBroadcastAlias.begin(),kBroadcastAlias.end(),b.begin()+14);b[32]=b[33]=255;
 if(key==0x6101){b[30]=5;b[35]=186;b[36+0xb9]=static_cast<std::uint8_t>(status);}return b;
}
struct F {
 ClockFake clock;Config cfg;InboundLobbyQueue in{4};OutboundLobbyQueue out{4};Adapter adapter{cfg,clock};ReceiveContext context;NativeReceiveStats rx;std::uint64_t gen{};std::uint32_t sequence{1};std::uint16_t transaction{1};
 F(){adapter.authenticate_player();adapter.configure_receive(in);adapter.configure_outbound(out,LobbyUdpMode::bidirectional);start();}
 BackendResult result(ResultKind kind,std::initializer_list<MacAddress> macs={aMac}){BackendResult r;r.kind=kind;r.generation=gen;for(auto m:macs)r.remotes[r.remote_count++]=m;return r;}
 void start(){adapter.set_player_group(24000);adapter.set_match_online(true);adapter.set_match_proc(kProcStart);Command c;CHECK(adapter.take_command(c)&&c.kind==CommandKind::join);gen=c.generation;CHECK(adapter.deliver(result(ResultKind::joined))==Status::ok);adapter.udp_open();activate();}
 void activate(){CHECK(adapter.receive_request(context));CHECK(adapter.acknowledge_receive(context));}
 NativePeerAlias alias(MacAddress mac=aMac){NativePeerAlias v{};CHECK(encode_unicast(mac,v)==Status::ok);return v;}
 void remove(bool timeout=true,MacAddress mac=aMac){auto name=alias(mac);adapter.delete_player(reinterpret_cast<const char*>(name.data()),timeout);}
 InboundPush send(const std::vector<std::uint8_t>& p,PeerTicket* ticket=nullptr,unsigned short port=kLobbyPort,bool drain=true){
  auto r=adapter.admit_receive(context,ticket?*ticket:context.peers[0],port,false,p.data(),p.size());
  if(drain&&(r==InboundPush::ok||r==InboundPush::evicted_oldest_normal)){std::array<std::uint8_t,1024> b{};char sender[16];unsigned short receivedPort=0;CHECK(adapter.deliver_receive(in,b.data(),static_cast<int>(b.size()),sender,&receivedPort,rx)==static_cast<int>(p.size()));CHECK(std::equal(p.begin(),p.end(),b.begin())&&receivedPort==port);}
  return r;
 }
 void pulse(){PresenceTick game;game.valid=true;game.peers[0]=alias();game.peers[1]=alias(bMac);game.peers[2]=alias(cMac);game.count=3;adapter.presence_tick(game);}
 void tick(){clock.value+=33;pulse();}
 void credit(){CHECK(send(progress())==InboundPush::ok);tick();}
 std::vector<std::uint8_t> progress(){auto p=packet(0x6101,2,sequence,transaction);sequence+=186;transaction=static_cast<std::uint16_t>(transaction+3);return p;}
};
void active_silent(){
 F f;unsigned game=0;
 for(unsigned i=0;i<1803;++i){if(i%8==0){auto p=f.progress();auto stationary=packet();CHECK(std::equal(p.begin()+34,p.end(),stationary.begin()+34));CHECK(f.send(p)==InboundPush::ok);}f.tick();if(++game==601){f.remove();game=0;}CHECK(f.adapter.roster_count()==2);}
 CHECK(f.adapter.stats().presence_retained==3&&f.adapter.stats().presence_refreshes>200);
 // Last pending credit is consumed once; no packet means exactly 601 more game updates.
 f.credit();f.remove();for(unsigned i=0;i<600;++i){f.tick();CHECK(f.adapter.roster_count()==2);}f.tick();CHECK(f.adapter.roster_count()==1&&f.adapter.stats().presence_expired==1);
 f.credit();CHECK(f.adapter.roster_count()==1); // A timed-out incarnation is never resurrected by stale traffic.
 F never;never.remove();CHECK(never.adapter.roster_count()==1&&never.adapter.stats().presence_retained==0);
}
void ordinary_departure(){
 for(unsigned kind=0;kind<5;++kind){F f;f.credit();f.remove();CHECK(f.adapter.roster_count()==2);
  if(kind==0)f.remove(false);
  else if(kind==1)f.adapter.delete_all_player_person();
  else {auto leave=packet(0x6205);if(kind>=3){auto state=packet();if(kind==3)leave.insert(leave.end(),state.begin()+4,state.end());else{state.insert(state.end(),leave.begin()+4,leave.end());leave=state;}}
   CHECK(f.send(leave)==InboundPush::ok);f.credit();f.remove();}
  CHECK(f.adapter.roster_count()==1);f.credit();f.remove();CHECK(f.adapter.roster_count()==1);
 }
 F retired;retired.credit();retired.remove();CHECK(retired.adapter.deliver(retired.result(ResultKind::roster,{}))==Status::ok);retired.pulse();CHECK(retired.adapter.roster_count()==1);
}
void admission_and_freshness(){
 // Stage 4D.2B: status 4 (ready) is credited like 2/3; 0, 1 and 5 are not.
 for(unsigned status:{0U,1U,2U,3U,4U,5U}){F f;CHECK(f.send(packet(0x6101,status))==InboundPush::ok);f.tick();f.remove();CHECK(f.adapter.roster_count()==((status>=2&&status<=4)?2U:1U));}
 for(unsigned key:{0x6003U,0x6005U,0x6201U,0x6402U}){F f;CHECK(f.send(packet(key))==InboundPush::ok);f.tick();f.remove();CHECK(f.adapter.roster_count()==1);}
 for(auto mode:{LobbyUdpMode::disabled,LobbyUdpMode::dry_run,LobbyUdpMode::receive_only}){F f;f.adapter.configure_outbound(f.out,mode);f.credit();f.remove();CHECK(f.adapter.roster_count()==1);}
 for(unsigned age:{1000U,1001U}){F f;CHECK(f.send(packet())==InboundPush::ok);f.clock.value+=age;f.pulse();f.remove();CHECK(f.adapter.roster_count()==(age==1000?2U:1U));}
 F future;CHECK(future.send(packet())==InboundPush::ok);future.clock.value=999;future.pulse();future.remove();CHECK(future.adapter.roster_count()==1);
 F wrongport;CHECK(wrongport.send(packet(),nullptr,20001)==InboundPush::ok);wrongport.tick();wrongport.remove();CHECK(wrongport.adapter.roster_count()==1);
 F invalid;auto p=packet();p.push_back(1);CHECK(invalid.send(p)==InboundPush::ok);invalid.tick();invalid.remove();CHECK(invalid.adapter.roster_count()==1); // No partial credit for a malformed trailing record.
 F full;auto data=packet();auto filler=packet(0x6003);for(unsigned i=0;i<4;++i)CHECK(full.adapter.admit_receive(full.context,full.context.peers[0],kLobbyPort,true,filler.data(),filler.size())==InboundPush::ok);
 CHECK(full.send(data,nullptr,kLobbyPort,false)==InboundPush::dropped_full_critical);full.tick();full.remove();CHECK(full.adapter.roster_count()==1);
 F departed;departed.credit();departed.remove();for(unsigned i=0;i<4;++i)CHECK(departed.adapter.admit_receive(departed.context,departed.context.peers[0],kLobbyPort,true,filler.data(),filler.size())==InboundPush::ok);
 CHECK(departed.send(packet(0x6205),nullptr,kLobbyPort,false)==InboundPush::dropped_full_critical);departed.remove();CHECK(departed.adapter.roster_count()==1);
}
void identities_reconnection(){
 F f;CHECK(f.adapter.deliver(f.result(ResultKind::roster,{aMac,bMac}))==Status::ok);f.activate();f.credit();f.remove(true,bMac);CHECK(f.adapter.roster_count()==2);f.remove();CHECK(f.adapter.roster_count()==2); // A cannot keep B alive.
 const auto old=f.context;CHECK(f.adapter.deliver(f.result(ResultKind::roster,{}))==Status::ok);CHECK(f.adapter.deliver(f.result(ResultKind::roster))==Status::ok);f.activate();CHECK(f.context.peers[0].incarnation!=old.peers[0].incarnation);
 auto data=packet();CHECK(f.adapter.admit_receive(old,old.peers[0],kLobbyPort,false,data.data(),data.size())==InboundPush::udp_closed_epoch);
 CHECK(f.adapter.admit_receive(f.context,old.peers[0],kLobbyPort,false,data.data(),data.size())==InboundPush::udp_closed_epoch);f.tick();f.remove();CHECK(f.adapter.roster_count()==1);
 // A new incarnation gets a clean presence state and must earn its own credit.
 CHECK(f.adapter.deliver(f.result(ResultKind::roster,{}))==Status::ok);CHECK(f.adapter.deliver(f.result(ResultKind::roster))==Status::ok);f.activate();f.credit();f.remove();CHECK(f.adapter.roster_count()==2);
 // Departure cannot be undone by a receive lifetime reopen with the SAME incarnation.
 CHECK(f.send(packet(0x6205))==InboundPush::ok);const auto oldTicket=f.context.peers[0];f.adapter.udp_close();f.adapter.udp_open();f.activate();CHECK(f.context.peers[0].incarnation==oldTicket.incarnation);f.credit();f.remove();CHECK(f.adapter.roster_count()==1);
}
void lifetimes_teardown(){
 F f;f.credit();f.remove();const auto old=f.context;f.adapter.udp_close();f.adapter.udp_open();f.activate();f.tick();f.remove();CHECK(f.adapter.roster_count()==1);
 F queued;auto p=packet();CHECK(queued.send(p)==InboundPush::ok);queued.adapter.udp_close();queued.adapter.udp_open();queued.activate();queued.tick();queued.remove();CHECK(queued.adapter.roster_count()==1);
 F session;session.credit();session.remove();const auto first=session.context;session.adapter.match_end();session.tick();CHECK(session.adapter.roster_count()==0);
 Command c;while(session.adapter.take_command(c)){CHECK(c.kind==CommandKind::leave);BackendResult done;done.kind=ResultKind::closed;done.generation=c.generation;CHECK(session.adapter.deliver(done)==Status::ok);}session.start();
 CHECK(session.adapter.admit_receive(first,first.peers[0],kLobbyPort,false,p.data(),p.size())==InboundPush::udp_closed_epoch);session.tick();session.remove();CHECK(session.adapter.roster_count()==1);
 F stop;stop.credit();stop.remove();stop.adapter.disable_backend();for(unsigned i=0;i<700;++i)stop.tick();CHECK(stop.adapter.stats().presence_expired==0);stop.remove();CHECK(stop.adapter.roster_count()==1);
 (void)old;
}
void callsites(){
 std::array<std::uint8_t,16> uuid{0xcc,0xc8,0x30,0x2e,0x3f,0xac,0x5c,0x3f,0xa2,0xbe,0xe2,0x3d,0xd4,0xed,0x32,0x4a};
 for(std::uintptr_t base:{0x100000000ULL,0x104000000ULL}){
  CHECK(native_presence_callsite(uuid,base,base+0x228b20,PresenceCall::update));CHECK(native_presence_callsite(uuid,base,base+0x228ee4,PresenceCall::timeout));
  for(auto pc:{base+0x228b1c,base+0x228ee0,base+0x457164,base+0x801c}){CHECK(!native_presence_callsite(uuid,base,pc,PresenceCall::update));CHECK(!native_presence_callsite(uuid,base,pc,PresenceCall::timeout));}
  CHECK(!native_presence_callsite(uuid,base,base-1,PresenceCall::timeout));}
 uuid[0]^=1;CHECK(!native_presence_callsite(uuid,0x100000000ULL,0x100228ee4ULL,PresenceCall::timeout));
}
void paused_and_failed_observation(){
 F f;f.credit();f.remove();PresenceTick paused;paused.valid=true;
 for(unsigned i=0;i<800;++i)f.adapter.presence_tick(paused);
 CHECK(f.adapter.roster_count()==2);for(unsigned i=0;i<600;++i)f.tick();CHECK(f.adapter.roster_count()==2);f.tick();CHECK(f.adapter.roster_count()==1);
 F failed;failed.credit();failed.remove();failed.adapter.presence_tick(PresenceTick{});failed.remove();CHECK(failed.adapter.roster_count()==1);
 struct Memory:HunterMemory{std::map<std::uint64_t,std::uint8_t> b;
  bool read(std::uint64_t a,void* out,std::size_t n) noexcept override{for(std::size_t i=0;i<n;++i){auto f=b.find(a+i);if(f==b.end())return false;static_cast<std::uint8_t*>(out)[i]=f->second;}return true;}
 } memory;
 auto put=[&](std::uint64_t a,const auto& value){const auto* bytes=reinterpret_cast<const std::uint8_t*>(&value);for(std::size_t i=0;i<sizeof value;++i)memory.b[a+i]=bytes[i];};
 put(0x1006183c0ULL,std::uint64_t{0x10000});put(0x10000,std::uint64_t{0x20000});put(0x2000d,std::uint8_t{1});put(0x2187c,std::uint8_t{2});put(0x21477,std::uint8_t{2});
 auto self=f.alias(local);auto peer=f.alias();put(0x1007558ccULL,self);put(0x20740,self);put(0x20821,std::uint8_t{2});put(0x20870,peer);put(0x20951,std::uint8_t{2});
 auto game=native_presence_tick(memory,0);CHECK(game.valid&&game.count==1&&game.peers[0]==peer);
 put(0x2187c,std::uint8_t{5});game=native_presence_tick(memory,0);CHECK(game.valid&&game.count==0);
 put(0x2187c,std::uint8_t{2});put(0x21477,std::uint8_t{5});CHECK(!native_presence_tick(memory,0).valid);
 put(0x21477,std::uint8_t{2});memory.b.erase(0x20951);CHECK(!native_presence_tick(memory,0).valid);
}
void replay_progress_and_wrap(){
 // Same bytes can still be delivered, but can credit only once, even after 601 updates.
 F repeat;auto fixed=packet(0x6101,2,100,200);CHECK(repeat.send(fixed)==InboundPush::ok);repeat.tick();repeat.remove();
 for(unsigned i=0;i<700;++i){CHECK(repeat.send(fixed)==InboundPush::ok);repeat.tick();if(i==599)CHECK(repeat.adapter.roster_count()==2);if(i>=600)CHECK(repeat.adapter.roster_count()==1);}
 CHECK(repeat.adapter.stats().presence_refreshes==1&&repeat.adapter.stats().presence_expired==1);CHECK(repeat.rx.snapshot().delivered==701);
 // Neither counter by itself is enough; exact half-range jumps are ambiguous and fail closed.
 for(auto candidate:{std::pair<std::uint32_t,std::uint16_t>{1,2},{187,1},{0,0},{187,0},{0x80000001U,2},{187,0x8001}}){
  F f;f.credit();f.remove();CHECK(f.send(packet(0x6101,2,candidate.first,candidate.second))==InboundPush::ok);f.tick();
  CHECK(f.adapter.stats().presence_refreshes==1);for(unsigned i=0;i<599;++i)f.tick();CHECK(f.adapter.roster_count()==2);f.tick();CHECK(f.adapter.roster_count()==1);
 }
 // Independent 16-bit and 32-bit wraps, including a legitimate zero sequence.
 for(unsigned wrap=0;wrap<3;++wrap){F f;const std::uint32_t initial=wrap==0?100:0xffffff46U;const std::uint16_t tx=wrap==1?10:65535;
  CHECK(f.send(packet(0x6101,2,initial,tx))==InboundPush::ok);f.tick();f.remove();
  const auto next=static_cast<std::uint32_t>(initial+186);const auto nextTx=static_cast<std::uint16_t>(tx+1);
  CHECK(f.send(packet(0x6101,2,next,nextTx))==InboundPush::ok);f.tick();CHECK(f.adapter.stats().presence_refreshes==2);
  CHECK(f.send(packet(0x6101,2,initial,tx))==InboundPush::ok);f.tick();CHECK(f.adapter.stats().presence_refreshes==2);
 }
 F reordered;reordered.credit();auto newer=packet(0x6101,2,500,12);auto older=packet(0x6101,1,100,5);
 newer.insert(newer.end(),older.begin()+4,older.end());CHECK(reordered.send(newer)==InboundPush::ok);reordered.tick();CHECK(reordered.adapter.stats().presence_refreshes==2);
 CHECK(reordered.send(packet(0x6101,2,300,8))==InboundPush::ok);reordered.tick();CHECK(reordered.adapter.stats().presence_refreshes==2);
 CHECK(reordered.send(packet(0x6101,2,900,20))==InboundPush::ok);reordered.tick();CHECK(reordered.adapter.stats().presence_refreshes==3);
 // Freshness ambiguity must never mask a valid departure, in either coalesced ordering.
 for(bool first:{false,true}){F f;f.credit();f.remove();auto frame=packet(0x6101,2,500,100);auto ambiguous=packet(0x6101,2,500,0x8064);auto leave=packet(0x6205);
  frame.insert(frame.end(),ambiguous.begin()+4,ambiguous.end());
  if(first){leave.insert(leave.end(),frame.begin()+4,frame.end());frame=leave;}else frame.insert(frame.end(),leave.begin()+4,leave.end());
  CHECK(f.send(frame)==InboundPush::ok);f.credit();f.remove();CHECK(f.adapter.roster_count()==1);
 }
 // A duplicate must not retime an old pending credit to its latest arrival.
 F delayed;CHECK(delayed.send(fixed)==InboundPush::ok);delayed.clock.value=2001;CHECK(delayed.send(fixed)==InboundPush::ok);delayed.pulse();delayed.remove();CHECK(delayed.adapter.roster_count()==1&&delayed.adapter.stats().presence_refreshes==0);
 // A new incarnation/lifetime gets a new sequence domain, even at a reused roster index.
 F restart;CHECK(restart.send(packet(0x6101,2,50000,50000))==InboundPush::ok);restart.tick();restart.remove();const auto old=restart.context;
 CHECK(restart.adapter.deliver(restart.result(ResultKind::roster,{}))==Status::ok);CHECK(restart.adapter.deliver(restart.result(ResultKind::roster))==Status::ok);restart.activate();
 CHECK(restart.send(packet(0x6101,2,1,1))==InboundPush::ok);restart.tick();restart.remove();CHECK(restart.adapter.roster_count()==2);
 CHECK(restart.adapter.admit_receive(old,old.peers[0],kLobbyPort,false,fixed.data(),fixed.size())==InboundPush::udp_closed_epoch);
 restart.adapter.udp_close();restart.adapter.udp_open();restart.activate();CHECK(restart.send(packet(0x6101,2,1,1))==InboundPush::ok);restart.tick();restart.remove();CHECK(restart.adapter.roster_count()==2);
}
void outstanding_expiry(){
 // Reviewer's exact offset-timer case: silence=100 at original suppression, then 500 updates.
 F f;f.credit();for(unsigned i=0;i<100;++i)f.tick();f.remove();CHECK(f.adapter.stats().presence_retained==1);
 for(unsigned i=0;i<500;++i)f.tick();CHECK(f.adapter.roster_count()==2);
 f.adapter.presence_tick(PresenceTick{});CHECK(f.adapter.roster_count()==1); // Settle the already verified original expiry.
 f.tick();CHECK(f.adapter.roster_count()==1&&f.adapter.stats().presence_expired==1); // Recovery cannot revive the settled obligation.
 // Repeated failure and later paused/eligible recovery cannot revive a settled deletion.
 F paused;paused.credit();paused.remove();for(unsigned i=0;i<600;++i)paused.tick();
 paused.adapter.presence_tick(PresenceTick{});paused.adapter.presence_tick(PresenceTick{});PresenceTick idle;idle.valid=true;paused.adapter.presence_tick(idle);
 CHECK(paused.adapter.roster_count()==1);paused.tick();CHECK(paused.adapter.roster_count()==1);
 // Persistent observation loss settles immediately, without waiting for another original check.
 F unavailable;unavailable.credit();unavailable.remove();for(unsigned i=0;i<601;++i)unavailable.adapter.presence_tick(PresenceTick{});
 unavailable.remove();CHECK(unavailable.adapter.roster_count()==1&&unavailable.adapter.stats().presence_retained==1);
 // Intermittent observation cannot restart or postpone an outstanding decision.
 F intermittent;intermittent.credit();for(unsigned i=0;i<100;++i)intermittent.tick();intermittent.remove();
 for(unsigned i=0;i<499;++i)intermittent.tick();intermittent.adapter.presence_tick(PresenceTick{});
 CHECK(intermittent.adapter.roster_count()==1);for(unsigned i=0;i<10;++i){intermittent.tick();intermittent.adapter.presence_tick(PresenceTick{});}
 CHECK(intermittent.adapter.stats().presence_expired==1);intermittent.credit();CHECK(intermittent.adapter.roster_count()==1);
 // Valid progressing traffic still refreshes the unchanged 601-update observed silence budget.
 F fresh;fresh.credit();for(unsigned i=0;i<100;++i)fresh.tick();fresh.remove();for(unsigned i=0;i<500;++i)fresh.tick();fresh.credit();
 for(unsigned i=0;i<600;++i)fresh.tick();CHECK(fresh.adapter.roster_count()==2);fresh.tick();CHECK(fresh.adapter.roster_count()==1);
 // Failure without any suppressed original deletion cannot remove a current peer.
 F unverified;unverified.credit();unverified.adapter.presence_tick(PresenceTick{});CHECK(unverified.adapter.roster_count()==2);
 // A retired incarnation's obligation cannot affect a returning peer with the same alias.
 F returning;returning.credit();returning.remove();CHECK(returning.adapter.deliver(returning.result(ResultKind::roster,{}))==Status::ok);
 CHECK(returning.adapter.deliver(returning.result(ResultKind::roster))==Status::ok);returning.activate();returning.adapter.presence_tick(PresenceTick{});CHECK(returning.adapter.roster_count()==2);
 // Loss alone cannot cause deletion of a replacement identity or a new session's roster slot.
 F reused;reused.credit();for(unsigned i=0;i<100;++i)reused.tick();reused.remove();for(unsigned i=0;i<500;++i)reused.tick();
 CHECK(reused.adapter.deliver(reused.result(ResultKind::roster,{bMac}))==Status::ok);reused.activate();reused.adapter.presence_tick(PresenceTick{});for(unsigned i=0;i<602;++i)reused.tick();CHECK(reused.adapter.roster_count()==2);
 auto name=reused.alias(bMac);MatchingInfo roster{};reused.adapter.get_match_players(&roster);CHECK(std::memcmp(roster.persons[1].name,name.data(),16)==0);
 F ended;ended.credit();ended.remove();for(unsigned i=0;i<600;++i)ended.tick();ended.adapter.match_end();ended.adapter.presence_tick(PresenceTick{});ended.tick();CHECK(ended.adapter.roster_count()==0&&ended.adapter.stats().presence_expired==0);
}
void concurrency(){F f;std::atomic<bool> go{false};std::thread producer([&]{while(!go.load())std::this_thread::yield();for(unsigned i=0;i<200;++i){auto p=packet(0x6101,2,1+186*i,static_cast<std::uint16_t>(1+i));f.adapter.admit_receive(f.context,f.context.peers[0],kLobbyPort,false,p.data(),p.size());}});
 go=true;for(unsigned i=0;i<200;++i)f.tick();producer.join();CHECK(f.adapter.deliver(f.result(ResultKind::roster,{}))==Status::ok);for(unsigned i=0;i<602;++i)f.tick();CHECK(f.adapter.roster_count()==1);}
void diagnostic_observation(){
 F f;f.credit();f.remove();HunterRecord r{};r.identity=f.alias();f.adapter.observe_presence(r);
 CHECK(r.presence_observation==1&&r.incarnation==f.context.peers[0].incarnation);CHECK((r.presence_flags&6U)==6U&&r.silence==0);
 const auto previous=r.incarnation;f.tick();f.adapter.observe_presence(r);CHECK(r.silence==1);
 CHECK(f.adapter.deliver(f.result(ResultKind::roster,{}))==Status::ok);CHECK(f.adapter.deliver(f.result(ResultKind::roster))==Status::ok);f.activate();
 r={};r.identity=f.alias();f.adapter.observe_presence(r);CHECK(r.presence_observation==2);f.credit();f.adapter.observe_presence(r);CHECK(r.incarnation!=previous&&!(r.presence_flags&4U));
 CHECK(f.send(packet(0x6205))==InboundPush::ok);f.adapter.observe_presence(r);CHECK(r.presence_flags&8U);f.remove();f.adapter.observe_presence(r);CHECK(r.presence_flags&16U);
 f.adapter.udp_close();r={};r.identity=f.alias();f.adapter.observe_presence(r);CHECK(r.presence_observation==2);
 f.adapter.match_end();f.adapter.observe_presence(r);CHECK(r.presence_observation==2&&r.incarnation==0);
 F concurrent;concurrent.credit();const auto identity=concurrent.alias();std::atomic<bool> go{false};
 std::thread observer([&]{while(!go.load())std::this_thread::yield();for(unsigned i=0;i<200;++i){HunterRecord v{};v.identity=identity;concurrent.adapter.observe_presence(v);}});
 go=true;CHECK(concurrent.adapter.deliver(concurrent.result(ResultKind::roster,{}))==Status::ok);observer.join();
}
void ready_presence(){
 // Stage 4D.2B: a ready member (status 4) keeps compatibility credit under the same sequence,
 // transaction, lifetime and silence rules; departure-descriptor status 5 never earns it.
 F ready;ready.credit();ready.remove();
 for(unsigned i=0;i<650;++i){if(i%8==0){auto p=ready.progress();p[36+0xb9]=4;CHECK(ready.send(p)==InboundPush::ok);}ready.tick();CHECK(ready.adapter.roster_count()==2);}
 ready.remove();CHECK(ready.adapter.roster_count()==2);
 F replay;auto same=replay.progress();same[36+0xb9]=4;CHECK(replay.send(same)==InboundPush::ok);replay.tick();replay.remove();
 for(unsigned i=0;i<601;++i){CHECK(replay.send(same)==InboundPush::ok);replay.tick();}   // replay cannot refresh
 CHECK(replay.adapter.roster_count()==1);
 for(const unsigned status:{5U,1U}){F other;other.credit();other.remove();
  for(unsigned i=0;i<650;++i){if(i%8==0){auto p=other.progress();p[36+0xb9]=static_cast<std::uint8_t>(status);CHECK(other.send(p)==InboundPush::ok);}other.tick();}
  CHECK(other.adapter.roster_count()==1);}
 F departing;departing.credit();departing.remove();auto p=departing.progress();p[36+0xb9]=4;CHECK(departing.send(p)==InboundPush::ok);
 CHECK(departing.send(packet(0x6205))==InboundPush::ok);departing.remove();CHECK(departing.adapter.roster_count()==1);
}
void hall_state_reader(){
 // Stage 4D.2F: fake address space with the documented VAs (slide 0x1000).
 struct Fake final:HunterMemory{std::map<std::uint64_t,std::uint8_t> m;
  void put(std::uint64_t a,const void* p,std::size_t n){for(std::size_t i=0;i<n;++i)m[a+i]=static_cast<const std::uint8_t*>(p)[i];}
  bool read(std::uint64_t a,void* out,std::size_t n) noexcept override{for(std::size_t i=0;i<n;++i){auto it=m.find(a+i);if(it==m.end())return false;static_cast<std::uint8_t*>(out)[i]=it->second;}return true;}} mem;
 const std::uint64_t s=0x1000,base=s+0x10074cb40ULL;
 auto ptr=[&](std::uint64_t got,std::uint64_t cell,std::uint64_t obj){mem.put(s+got,&cell,8);mem.put(cell,&obj,8);};
 CHECK(!native_hall_state(mem,s).valid);                               // Nothing mapped: invalid, no crash.
 std::uint8_t room=2;mem.put(base,&room,1);
 std::uint8_t zeros[0x130*4+0x68]{};mem.put(base+0x24,zeros,4);mem.put(base+0x28,zeros,64);mem.put(base+0x68,zeros,sizeof zeros-0x68);
 auto h=native_hall_state(mem,s);
 CHECK(h.valid&&h.room_state==2&&h.status==-1&&h.lb_scene==-2&&h.quest_index==-1);   // Singletons absent.
 ptr(0x1006183c0ULL,0x9000,0xA000);std::uint8_t st=5;mem.put(0xA000+0x187c,&st,1);
 ptr(0x100618400ULL,0x9100,0xB000);std::int32_t sc=7;mem.put(0xB000+0x34,&sc,4);
 ptr(0x100618378ULL,0x9200,0xC000);std::uint8_t qi=1;mem.put(0xC000+0x28,&qi,1);
 NativePeerAlias a{};CHECK(encode_unicast(aMac,a)==Status::ok);mem.put(base+0x68+0x130,a.data(),16);mem.put(base+0x28,a.data(),16);
 std::uint32_t pc=1;mem.put(base+0x24,&pc,4);
 const auto g=native_hall_state(mem,s);
 CHECK(g.valid&&g.status==5&&g.lb_scene==7&&g.quest_index==1&&g.platform_count==1&&g.table[1]==a&&g.platform[0]==a);
 CHECK(!same_hall_state(g,h)&&same_hall_state(g,native_hall_state(mem,s)));
 room=3;mem.put(base,&room,1);CHECK(!same_hall_state(g,native_hall_state(mem,s)));
}
void quest_presence(){
 F f;f.credit();f.remove();
 // Post / participate, then cancel to ordinary hall. Each announcement still
 // needs independent sequence AND transaction progress, within the same lifetime.
 for(unsigned phase=0;phase<3;++phase){const auto status=phase<2?3U:2U;
  for(unsigned i=0;i<650;++i){if(i%8==0){auto p=f.progress();p[36+0xb9]=static_cast<std::uint8_t>(status);p[36+0xb8]=phase==0?1:0;
    CHECK(f.send(p)==InboundPush::ok);}f.tick();CHECK(f.adapter.roster_count()==2);}
  f.remove();CHECK(f.adapter.roster_count()==2);
 }
 for(unsigned departure=0;departure<3;++departure){F gone;CHECK(gone.send(packet(0x6101,3))==InboundPush::ok);gone.tick();gone.remove();CHECK(gone.adapter.roster_count()==2);
  if(departure==0){CHECK(gone.send(packet(0x6205))==InboundPush::ok);gone.remove();}
  if(departure==1){CHECK(gone.adapter.deliver(gone.result(ResultKind::roster,{}))==Status::ok);}
  if(departure==2){for(unsigned i=0;i<601;++i)gone.tick();}
  CHECK(gone.adapter.roster_count()==1);
 }
 F replay;auto room=packet(0x6101,3,100,10);CHECK(replay.send(room)==InboundPush::ok);replay.tick();replay.remove();
 for(unsigned i=0;i<601;++i){CHECK(replay.send(room)==InboundPush::ok);CHECK(replay.send(packet(0x6101,2,99,9))==InboundPush::ok);replay.tick();}
 CHECK(replay.adapter.roster_count()==1&&replay.adapter.stats().presence_refreshes==1);
 F stale;const auto old=stale.context;stale.adapter.udp_close();stale.adapter.udp_open();stale.activate();
 CHECK(stale.adapter.admit_receive(old,old.peers[0],kLobbyPort,false,room.data(),room.size())==InboundPush::udp_closed_epoch);
 stale.tick();stale.remove();CHECK(stale.adapter.roster_count()==1);
}
// Stage 4D.3C: unrelated roster additions/removals keep surviving peers' presence.
HunterRecord seen(F& f,MacAddress mac){HunterRecord h{};h.identity=f.alias(mac);f.adapter.observe_presence(h);return h;}
void survivor_presence(){
 // Four hunters (local + A, B, C): all credited, then C departs.
 F f;CHECK(f.adapter.deliver(f.result(ResultKind::roster,{aMac,bMac,cMac}))==Status::ok);f.activate();
 std::vector<std::uint8_t> lastA;
 for(std::size_t i=0;i<3;++i){auto p=f.progress();if(i==0)lastA=p;CHECK(f.send(p,&f.context.peers[i])==InboundPush::ok);}
 f.tick();for(unsigned i=0;i<50;++i)f.tick();
 const auto a0=seen(f,aMac),b0=seen(f,bMac);CHECK(a0.presence_observation==1&&(a0.presence_flags&2U)&&a0.silence==50&&(b0.presence_flags&2U)&&b0.silence==50);
 const auto old=f.context;const auto refreshes=f.adapter.stats().presence_refreshes;
 CHECK(f.adapter.deliver(f.result(ResultKind::roster,{aMac,bMac}))==Status::ok);
 CHECK(f.adapter.stats().presence_carried==1&&f.adapter.roster_count()==3);
 const auto a1=seen(f,aMac),b1=seen(f,bMac);
 CHECK(a1.incarnation==a0.incarnation&&a1.silence==50&&(a1.presence_flags&2U)&&a1.receive_revision>a0.receive_revision);
 CHECK(b1.incarnation==b0.incarnation&&b1.silence==50&&(b1.presence_flags&2U));
 CHECK(seen(f,cMac).presence_observation!=1);   // Departed peer's state removed.
 // Watchdog immediately after removal, before the receive path is re-acknowledged.
 f.remove(true,aMac);f.remove(true,bMac);CHECK(f.adapter.roster_count()==3&&f.adapter.stats().presence_retained==2);
 // Revision bump / stale traffic: the old token and the departed ticket stay rejected.
 auto data=f.progress();
 CHECK(f.adapter.admit_receive(old,old.peers[0],kLobbyPort,false,data.data(),data.size())!=InboundPush::ok);
 f.activate();CHECK(f.context.count==2);
 CHECK(f.adapter.admit_receive(f.context,old.peers[2],kLobbyPort,false,data.data(),data.size())!=InboundPush::ok);
 // Sequence state carried: A's replayed announcement does not refresh, fresh progress does.
 CHECK(f.send(lastA)==InboundPush::ok);f.tick();CHECK(f.adapter.stats().presence_refreshes==refreshes);
 CHECK(f.send(f.progress())==InboundPush::ok);f.tick();CHECK(f.adapter.stats().presence_refreshes==refreshes+1&&seen(f,aMac).silence==0);
 // Unrelated addition: C returns with a new incarnation; A and B keep presence, C starts fresh.
 CHECK(f.adapter.deliver(f.result(ResultKind::roster,{aMac,bMac,cMac}))==Status::ok);
 CHECK(f.adapter.stats().presence_carried==2&&f.adapter.roster_count()==4);
 f.remove(true,aMac);f.remove(true,bMac);CHECK(f.adapter.roster_count()==4);
 f.remove(true,cMac);CHECK(f.adapter.roster_count()==3);   // Returning incarnation has no inherited credit.
 f.activate();CHECK(f.context.peers[2].incarnation!=old.peers[2].incarnation);
 // Carried presence still expires honestly: silent B is erased after 601 updates.
 for(unsigned i=0;i<601;++i){if(i%8==0)CHECK(f.send(f.progress())==InboundPush::ok);f.tick();}
 CHECK(f.adapter.roster_count()==2);   // B expired, A kept.
 // Three hunters (local + A, B): B departs, A keeps presence through the watchdog.
 F three;CHECK(three.adapter.deliver(three.result(ResultKind::roster,{aMac,bMac}))==Status::ok);three.activate();
 three.credit();CHECK(three.adapter.deliver(three.result(ResultKind::roster,{aMac}))==Status::ok);
 three.remove();CHECK(three.adapter.roster_count()==2&&three.adapter.stats().presence_retained==1);
 // Full resets at lifetime boundaries: a UDP lifetime and a session generation still clear presence.
 F udp;CHECK(udp.adapter.deliver(udp.result(ResultKind::roster,{aMac,bMac}))==Status::ok);udp.activate();udp.credit();
 udp.adapter.udp_close();udp.adapter.udp_open();CHECK(udp.adapter.deliver(udp.result(ResultKind::roster,{aMac}))==Status::ok);
 udp.remove();CHECK(udp.adapter.roster_count()==1);
 F core;CHECK(core.adapter.deliver(core.result(ResultKind::roster,{aMac,bMac}))==Status::ok);core.activate();core.credit();
 auto moved=core.result(ResultKind::roster,{aMac});moved.lobby_resource=0x55;moved.core_generation=7;
 CHECK(core.adapter.deliver(moved)==Status::ok);core.remove();CHECK(core.adapter.roster_count()==1&&core.adapter.stats().presence_carried==0);
}
void suite(){active_silent();ordinary_departure();admission_and_freshness();identities_reconnection();lifetimes_teardown();callsites();paused_and_failed_observation();replay_progress_and_wrap();outstanding_expiry();concurrency();quest_presence();ready_presence();hall_state_reader();survivor_presence();}
}
int main(int argc,char** argv){return test::run("native_presence",argc==2&&std::strcmp(argv[1],"--diagnostic")==0?diagnostic_observation:suite);}

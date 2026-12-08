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
 DeleteDecision remove(DeleteCaller caller=DeleteCaller::hall_timeout,MacAddress mac=aMac){auto name=alias(mac);return adapter.delete_player(reinterpret_cast<const char*>(name.data()),caller);}
 HunterRecord seen(MacAddress mac=aMac){HunterRecord h{};h.identity=alias(mac);adapter.observe_presence(h);return h;}
 // Diagnostic freshness: the peer earned 0x6101 credit and has been silent for fewer than 601
 // game updates. Phase 2: this is what the removed retention policy used to decide; it is now
 // reported only and never changes membership.
 bool fresh(MacAddress mac=aMac){const auto h=seen(mac);return h.presence_observation==1&&(h.presence_flags&2U)&&h.silence<kPresenceTimeoutTicks;}
 std::uint64_t kept(DeleteCaller caller=DeleteCaller::hall_timeout){return adapter.stats().deletes_kept[static_cast<std::size_t>(caller)];}
 // A listed PRO member survives the game's deletion for every caller.
 void survives(DeleteCaller caller=DeleteCaller::hall_timeout,MacAddress mac=aMac){const auto before=adapter.roster_count();const auto d=remove(caller,mac);
  CHECK(d.outcome==DeleteOutcome::kept_member&&d.caller==caller&&d.decoded&&d.mac==mac&&adapter.roster_count()==before);}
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
 for(unsigned i=0;i<1803;++i){if(i%8==0){auto p=f.progress();auto stationary=packet();CHECK(std::equal(p.begin()+34,p.end(),stationary.begin()+34));CHECK(f.send(p)==InboundPush::ok);}f.tick();if(++game==601){f.survives();game=0;}CHECK(f.adapter.roster_count()==2&&f.fresh());}
 CHECK(f.kept()==3&&f.adapter.stats().presence_refreshes>200);
 // Last pending credit is consumed once; with no packet, freshness lapses after exactly 601 more
 // game updates. Phase 2 contract change: the lapse is reported, the PRO member stays listed.
 f.credit();f.survives();for(unsigned i=0;i<600;++i){f.tick();CHECK(f.adapter.roster_count()==2&&f.fresh());}f.tick();CHECK(f.adapter.roster_count()==2&&!f.fresh());
 f.survives();CHECK(f.kept()==5&&f.seen().silence==kPresenceTimeoutTicks);
 f.credit();CHECK(f.fresh()); // The incarnation was never retired, so new progress is credited again.
 F never;never.survives();CHECK(!never.fresh()&&never.kept()==1&&never.adapter.stats().deletes_honored==0);
}
void ordinary_departure(){
 for(unsigned kind=0;kind<5;++kind){F f;f.credit();f.survives();CHECK(f.adapter.roster_count()==2);
  if(kind==0){ // The game's own deletion, from every caller, is advisory; PRO removal is the departure.
   for(auto c:{DeleteCaller::quest_status,DeleteCaller::quest_loop,DeleteCaller::unknown})f.survives(c);
   CHECK(f.adapter.deliver(f.result(ResultKind::roster,{}))==Status::ok);CHECK(f.adapter.roster_count()==1);
   CHECK(f.remove().outcome==DeleteOutcome::not_listed&&f.adapter.stats().deletes_not_listed==1);continue;}
  if(kind==1)f.adapter.delete_all_player_person();
  else {auto leave=packet(0x6205);if(kind>=3){auto state=packet();if(kind==3)leave.insert(leave.end(),state.begin()+4,state.end());else{state.insert(state.end(),leave.begin()+4,leave.end());leave=state;}}
   CHECK(f.send(leave)==InboundPush::ok);f.credit();const auto d=f.remove();CHECK(d.outcome==DeleteOutcome::honored_departure&&d.roster_count==1&&f.adapter.stats().deletes_honored==1);}
  CHECK(f.adapter.roster_count()==1);f.credit();CHECK(f.remove().outcome==DeleteOutcome::not_listed);CHECK(f.adapter.roster_count()==1);
 }
 // A departure tombstone is honored whichever original caller deletes the peer.
 for(auto c:{DeleteCaller::quest_status,DeleteCaller::hall_timeout,DeleteCaller::quest_loop,DeleteCaller::unknown}){
  F f;f.credit();CHECK(f.send(packet(0x6205))==InboundPush::ok);CHECK(f.remove(c).outcome==DeleteOutcome::honored_departure&&f.adapter.roster_count()==1);}
 F retired;retired.credit();retired.survives();CHECK(retired.adapter.deliver(retired.result(ResultKind::roster,{}))==Status::ok);retired.pulse();CHECK(retired.adapter.roster_count()==1);
}
void admission_and_freshness(){
 // Credit rules are unchanged; Phase 2 reports them (fresh) instead of acting on them, so every
 // case also checks that the member survives the game's deletion.
 // Stage 4D.2B: status 4 (ready) is credited like 2/3; 0, 1 and 5 are not.
 for(unsigned status:{0U,1U,2U,3U,4U,5U}){F f;CHECK(f.send(packet(0x6101,status))==InboundPush::ok);f.tick();CHECK(f.fresh()==(status>=2&&status<=4));f.survives();}
 for(unsigned key:{0x6003U,0x6005U,0x6201U,0x6402U}){F f;CHECK(f.send(packet(key))==InboundPush::ok);f.tick();CHECK(!f.fresh());f.survives();}
 for(auto mode:{LobbyUdpMode::disabled,LobbyUdpMode::dry_run,LobbyUdpMode::receive_only}){F f;f.adapter.configure_outbound(f.out,mode);f.credit();CHECK(!f.fresh());f.survives();}
 for(unsigned age:{1000U,1001U}){F f;CHECK(f.send(packet())==InboundPush::ok);f.clock.value+=age;f.pulse();CHECK(f.fresh()==(age==1000));f.survives();}
 F future;CHECK(future.send(packet())==InboundPush::ok);future.clock.value=999;future.pulse();CHECK(!future.fresh());future.survives();
 F wrongport;CHECK(wrongport.send(packet(),nullptr,20001)==InboundPush::ok);wrongport.tick();CHECK(!wrongport.fresh());wrongport.survives();
 F invalid;auto p=packet();p.push_back(1);CHECK(invalid.send(p)==InboundPush::ok);invalid.tick();CHECK(!invalid.fresh());invalid.survives(); // No partial credit for a malformed trailing record.
 F full;auto data=packet();auto filler=packet(0x6003);for(unsigned i=0;i<4;++i)CHECK(full.adapter.admit_receive(full.context,full.context.peers[0],kLobbyPort,true,filler.data(),filler.size())==InboundPush::ok);
 CHECK(full.send(data,nullptr,kLobbyPort,false)==InboundPush::dropped_full_critical);full.tick();CHECK(!full.fresh());full.survives();
 // A departure is recorded even when its datagram is dropped from a full queue.
 F departed;departed.credit();departed.survives();for(unsigned i=0;i<4;++i)CHECK(departed.adapter.admit_receive(departed.context,departed.context.peers[0],kLobbyPort,true,filler.data(),filler.size())==InboundPush::ok);
 CHECK(departed.send(packet(0x6205),nullptr,kLobbyPort,false)==InboundPush::dropped_full_critical);CHECK(departed.remove().outcome==DeleteOutcome::honored_departure);CHECK(departed.adapter.roster_count()==1);
}
void identities_reconnection(){
 // A's credit says nothing about B, and B's silence does not remove B: PRO lists both.
 F f;CHECK(f.adapter.deliver(f.result(ResultKind::roster,{aMac,bMac}))==Status::ok);f.activate();f.credit();f.survives(DeleteCaller::hall_timeout,bMac);
 CHECK(f.adapter.roster_count()==3&&f.fresh()&&!f.fresh(bMac));f.survives();
 const auto old=f.context;CHECK(f.adapter.deliver(f.result(ResultKind::roster,{}))==Status::ok);CHECK(f.adapter.deliver(f.result(ResultKind::roster))==Status::ok);f.activate();CHECK(f.context.peers[0].incarnation!=old.peers[0].incarnation);
 auto data=packet();CHECK(f.adapter.admit_receive(old,old.peers[0],kLobbyPort,false,data.data(),data.size())==InboundPush::udp_closed_epoch);
 CHECK(f.adapter.admit_receive(f.context,old.peers[0],kLobbyPort,false,data.data(),data.size())==InboundPush::udp_closed_epoch);f.tick();CHECK(!f.fresh());f.survives();
 // A new incarnation gets a clean presence state and must earn its own credit.
 CHECK(f.adapter.deliver(f.result(ResultKind::roster,{}))==Status::ok);CHECK(f.adapter.deliver(f.result(ResultKind::roster))==Status::ok);f.activate();f.credit();CHECK(f.fresh());f.survives();
 // Departure cannot be undone by a receive lifetime reopen with the SAME incarnation.
 CHECK(f.send(packet(0x6205))==InboundPush::ok);const auto oldTicket=f.context.peers[0];f.adapter.udp_close();f.adapter.udp_open();f.activate();CHECK(f.context.peers[0].incarnation==oldTicket.incarnation);f.credit();
 CHECK(!f.fresh()&&f.remove().outcome==DeleteOutcome::honored_departure);CHECK(f.adapter.roster_count()==1);
}
void lifetimes_teardown(){
 // Lifetime boundaries reset the diagnostic presence state; they never remove a PRO member.
 F f;f.credit();f.survives();f.adapter.udp_close();f.adapter.udp_open();f.activate();f.tick();CHECK(!f.fresh());f.survives();
 F queued;auto p=packet();CHECK(queued.send(p)==InboundPush::ok);queued.adapter.udp_close();queued.adapter.udp_open();queued.activate();queued.tick();CHECK(!queued.fresh());queued.survives();
 F session;session.credit();session.survives();const auto first=session.context;session.adapter.match_end();session.tick();CHECK(session.adapter.roster_count()==0);
 CHECK(session.remove().outcome==DeleteOutcome::not_listed);
 Command c;while(session.adapter.take_command(c)){CHECK(c.kind==CommandKind::leave);BackendResult done;done.kind=ResultKind::closed;done.generation=c.generation;CHECK(session.adapter.deliver(done)==Status::ok);}session.start();
 CHECK(session.adapter.admit_receive(first,first.peers[0],kLobbyPort,false,p.data(),p.size())==InboundPush::udp_closed_epoch);session.tick();CHECK(!session.fresh());session.survives();CHECK(session.adapter.roster_count()==2);
 // Stopping the backend leaves the roster to the session's own leave/closed path.
 F stop;stop.credit();stop.survives();stop.adapter.disable_backend();for(unsigned i=0;i<700;++i)stop.tick();CHECK(!stop.fresh());stop.survives();CHECK(stop.adapter.roster_count()==2);
}
void callsites(){
 std::array<std::uint8_t,16> uuid{0xcc,0xc8,0x30,0x2e,0x3f,0xac,0x5c,0x3f,0xa2,0xbe,0xe2,0x3d,0xd4,0xed,0x32,0x4a};
 for(std::uintptr_t base:{0x100000000ULL,0x104000000ULL}){
  CHECK(native_presence_callsite(uuid,base,base+0x228b20,PresenceCall::update));CHECK(native_presence_callsite(uuid,base,base+0x228ee4,PresenceCall::timeout));
  for(auto pc:{base+0x228b1c,base+0x228ee0,base+0x457164,base+0x801c}){CHECK(!native_presence_callsite(uuid,base,pc,PresenceCall::update));CHECK(!native_presence_callsite(uuid,base,pc,PresenceCall::timeout));}
  CHECK(!native_presence_callsite(uuid,base,base-1,PresenceCall::timeout));
  // Phase 2: the three original deletePlayer: callers (return address after the facade call).
  const std::array<std::pair<DeleteCaller,std::uintptr_t>,3> callers{{{DeleteCaller::quest_status,0x801c},{DeleteCaller::hall_timeout,0x228ee4},{DeleteCaller::quest_loop,0x2c1e58}}};
  for(const auto& [caller,offset]:callers){
   CHECK(native_delete_callsite(uuid,base,base+offset,caller));
   for(const auto& entry:callers)if(entry.first!=caller)CHECK(!native_delete_callsite(uuid,base,base+offset,entry.first));
   for(auto pc:{base+offset-4,base+offset+4})CHECK(!native_delete_callsite(uuid,base,pc,caller));
   CHECK(!native_delete_callsite(uuid,base,base+offset,DeleteCaller::unknown));CHECK(!native_delete_callsite(uuid,0,offset,caller));
  }
  CHECK(!native_delete_callsite(uuid,base,base-1,DeleteCaller::hall_timeout));}
 for(auto c:{DeleteCaller::unknown,DeleteCaller::quest_status,DeleteCaller::hall_timeout,DeleteCaller::quest_loop})CHECK(std::strlen(delete_caller_name(c))>0);
 CHECK(std::strcmp(delete_outcome_name(DeleteOutcome::kept_member),"kept_member")==0&&std::strcmp(delete_outcome_name(DeleteOutcome::honored_departure),"honored_departure")==0);
 uuid[0]^=1;CHECK(!native_presence_callsite(uuid,0x100000000ULL,0x100228ee4ULL,PresenceCall::timeout));CHECK(!native_delete_callsite(uuid,0x100000000ULL,0x10000801cULL,DeleteCaller::quest_status));
}
void paused_and_failed_observation(){
 F f;f.credit();f.survives();PresenceTick paused;paused.valid=true;
 for(unsigned i=0;i<800;++i)f.adapter.presence_tick(paused);
 CHECK(f.fresh());for(unsigned i=0;i<600;++i)f.tick();CHECK(f.fresh());f.tick();CHECK(!f.fresh());f.survives();
 F failed;failed.credit();failed.survives();failed.adapter.presence_tick(PresenceTick{});CHECK(!failed.fresh());failed.survives();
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
 F repeat;auto fixed=packet(0x6101,2,100,200);CHECK(repeat.send(fixed)==InboundPush::ok);repeat.tick();repeat.survives();
 for(unsigned i=0;i<700;++i){CHECK(repeat.send(fixed)==InboundPush::ok);repeat.tick();if(i==599)CHECK(repeat.fresh());if(i>=600)CHECK(!repeat.fresh());CHECK(repeat.adapter.roster_count()==2);}
 CHECK(repeat.adapter.stats().presence_refreshes==1);CHECK(repeat.rx.snapshot().delivered==701);repeat.survives();
 // Neither counter by itself is enough; exact half-range jumps are ambiguous and fail closed.
 for(auto candidate:{std::pair<std::uint32_t,std::uint16_t>{1,2},{187,1},{0,0},{187,0},{0x80000001U,2},{187,0x8001}}){
  F f;f.credit();f.survives();CHECK(f.send(packet(0x6101,2,candidate.first,candidate.second))==InboundPush::ok);f.tick();
  CHECK(f.adapter.stats().presence_refreshes==1);for(unsigned i=0;i<599;++i)f.tick();CHECK(f.fresh());f.tick();CHECK(!f.fresh());f.survives();
 }
 // Independent 16-bit and 32-bit wraps, including a legitimate zero sequence.
 for(unsigned wrap=0;wrap<3;++wrap){F f;const std::uint32_t initial=wrap==0?100:0xffffff46U;const std::uint16_t tx=wrap==1?10:65535;
  CHECK(f.send(packet(0x6101,2,initial,tx))==InboundPush::ok);f.tick();f.survives();
  const auto next=static_cast<std::uint32_t>(initial+186);const auto nextTx=static_cast<std::uint16_t>(tx+1);
  CHECK(f.send(packet(0x6101,2,next,nextTx))==InboundPush::ok);f.tick();CHECK(f.adapter.stats().presence_refreshes==2);
  CHECK(f.send(packet(0x6101,2,initial,tx))==InboundPush::ok);f.tick();CHECK(f.adapter.stats().presence_refreshes==2);
 }
 F reordered;reordered.credit();auto newer=packet(0x6101,2,500,12);auto older=packet(0x6101,1,100,5);
 newer.insert(newer.end(),older.begin()+4,older.end());CHECK(reordered.send(newer)==InboundPush::ok);reordered.tick();CHECK(reordered.adapter.stats().presence_refreshes==2);
 CHECK(reordered.send(packet(0x6101,2,300,8))==InboundPush::ok);reordered.tick();CHECK(reordered.adapter.stats().presence_refreshes==2);
 CHECK(reordered.send(packet(0x6101,2,900,20))==InboundPush::ok);reordered.tick();CHECK(reordered.adapter.stats().presence_refreshes==3);
 // Freshness ambiguity must never mask a valid departure, in either coalesced ordering.
 for(bool first:{false,true}){F f;f.credit();f.survives();auto frame=packet(0x6101,2,500,100);auto ambiguous=packet(0x6101,2,500,0x8064);auto leave=packet(0x6205);
  frame.insert(frame.end(),ambiguous.begin()+4,ambiguous.end());
  if(first){leave.insert(leave.end(),frame.begin()+4,frame.end());frame=leave;}else frame.insert(frame.end(),leave.begin()+4,leave.end());
  CHECK(f.send(frame)==InboundPush::ok);f.credit();CHECK(f.remove().outcome==DeleteOutcome::honored_departure);CHECK(f.adapter.roster_count()==1);
 }
 // A duplicate must not retime an old pending credit to its latest arrival.
 F delayed;CHECK(delayed.send(fixed)==InboundPush::ok);delayed.clock.value=2001;CHECK(delayed.send(fixed)==InboundPush::ok);delayed.pulse();CHECK(!delayed.fresh()&&delayed.adapter.stats().presence_refreshes==0);delayed.survives();
 // A new incarnation/lifetime gets a new sequence domain, even at a reused roster index.
 F restart;CHECK(restart.send(packet(0x6101,2,50000,50000))==InboundPush::ok);restart.tick();restart.survives();const auto old=restart.context;
 CHECK(restart.adapter.deliver(restart.result(ResultKind::roster,{}))==Status::ok);CHECK(restart.adapter.deliver(restart.result(ResultKind::roster))==Status::ok);restart.activate();
 CHECK(restart.send(packet(0x6101,2,1,1))==InboundPush::ok);restart.tick();CHECK(restart.fresh());restart.survives();
 CHECK(restart.adapter.admit_receive(old,old.peers[0],kLobbyPort,false,fixed.data(),fixed.size())==InboundPush::udp_closed_epoch);
 restart.adapter.udp_close();restart.adapter.udp_open();restart.activate();CHECK(restart.send(packet(0x6101,2,1,1))==InboundPush::ok);restart.tick();CHECK(restart.fresh());restart.survives();
}
void silence_never_removes(){
 // Phase 2 contract change (replaces the 601-update retention/expiry tests): silence, failed or
 // intermittent observation and pauses are diagnostic. Only PRO, an announced departure or the
 // session end change the roster.
 F f;f.credit();for(unsigned i=0;i<100;++i)f.tick();f.survives();
 for(unsigned i=0;i<2000;++i){f.tick();if(i%601==0)f.survives();}
 CHECK(f.adapter.roster_count()==2&&!f.fresh()&&f.seen().silence==kPresenceTimeoutTicks&&f.kept()==5);
 for(unsigned i=0;i<601;++i)f.adapter.presence_tick(PresenceTick{});f.survives();
 for(unsigned i=0;i<10;++i){f.tick();f.adapter.presence_tick(PresenceTick{});f.survives(DeleteCaller::quest_status);}
 PresenceTick idle;idle.valid=true;f.adapter.presence_tick(idle);f.survives(DeleteCaller::quest_loop);f.survives(DeleteCaller::unknown);
 f.credit();CHECK(f.fresh()); // Recovery is reported; nothing was ever settled against the member.
 CHECK(f.kept()==6&&f.kept(DeleteCaller::quest_status)==10&&f.kept(DeleteCaller::quest_loop)==1&&f.kept(DeleteCaller::unknown)==1);
 CHECK(f.adapter.stats().deletes_honored==0&&f.adapter.stats().deletes_not_listed==0);
 // PRO replaces A with B: A is no longer listed, B is listed in slot 1 and survives.
 F reused;reused.credit();for(unsigned i=0;i<700;++i)reused.tick();
 CHECK(reused.adapter.deliver(reused.result(ResultKind::roster,{bMac}))==Status::ok);reused.activate();
 CHECK(reused.remove().outcome==DeleteOutcome::not_listed);reused.survives(DeleteCaller::hall_timeout,bMac);for(unsigned i=0;i<602;++i)reused.tick();CHECK(reused.adapter.roster_count()==2);
 auto name=reused.alias(bMac);MatchingInfo roster{};reused.adapter.get_match_players(&roster);CHECK(std::memcmp(roster.persons[1].name,name.data(),16)==0);
 // Session end clears the roster; the game's later deletion finds nothing to remove.
 F ended;ended.credit();for(unsigned i=0;i<600;++i)ended.tick();ended.adapter.match_end();ended.adapter.presence_tick(PresenceTick{});ended.tick();
 CHECK(ended.adapter.roster_count()==0&&ended.remove().outcome==DeleteOutcome::not_listed);
}
void concurrency(){F f;std::atomic<bool> go{false};std::thread producer([&]{while(!go.load())std::this_thread::yield();for(unsigned i=0;i<200;++i){auto p=packet(0x6101,2,1+186*i,static_cast<std::uint16_t>(1+i));f.adapter.admit_receive(f.context,f.context.peers[0],kLobbyPort,false,p.data(),p.size());}});
 go=true;for(unsigned i=0;i<200;++i)f.tick();producer.join();CHECK(f.adapter.deliver(f.result(ResultKind::roster,{}))==Status::ok);for(unsigned i=0;i<602;++i)f.tick();CHECK(f.adapter.roster_count()==1);}
void diagnostic_observation(){
 F f;f.credit();f.remove();HunterRecord r{};r.identity=f.alias();f.adapter.observe_presence(r);
 CHECK(r.presence_observation==1&&r.incarnation==f.context.peers[0].incarnation);CHECK((r.presence_flags&2U)&&!(r.presence_flags&4U)&&r.silence==0);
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
 F ready;ready.credit();ready.survives();
 for(unsigned i=0;i<650;++i){if(i%8==0){auto p=ready.progress();p[36+0xb9]=4;CHECK(ready.send(p)==InboundPush::ok);}ready.tick();CHECK(ready.adapter.roster_count()==2&&ready.fresh());}
 ready.survives();
 F replay;auto same=replay.progress();same[36+0xb9]=4;CHECK(replay.send(same)==InboundPush::ok);replay.tick();replay.survives();
 for(unsigned i=0;i<601;++i){CHECK(replay.send(same)==InboundPush::ok);replay.tick();}   // replay cannot refresh
 CHECK(!replay.fresh());replay.survives();
 for(const unsigned status:{5U,1U}){F other;other.credit();other.survives();
  for(unsigned i=0;i<650;++i){if(i%8==0){auto p=other.progress();p[36+0xb9]=static_cast<std::uint8_t>(status);CHECK(other.send(p)==InboundPush::ok);}other.tick();}
  CHECK(!other.fresh());other.survives();}
 F departing;departing.credit();departing.survives();auto p=departing.progress();p[36+0xb9]=4;CHECK(departing.send(p)==InboundPush::ok);
 CHECK(departing.send(packet(0x6205))==InboundPush::ok);CHECK(departing.remove().outcome==DeleteOutcome::honored_departure);CHECK(departing.adapter.roster_count()==1);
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
 F f;f.credit();f.survives();
 // Post / participate, then cancel to ordinary hall. Each announcement still
 // needs independent sequence AND transaction progress, within the same lifetime.
 for(unsigned phase=0;phase<3;++phase){const auto status=phase<2?3U:2U;
  for(unsigned i=0;i<650;++i){if(i%8==0){auto p=f.progress();p[36+0xb9]=static_cast<std::uint8_t>(status);p[36+0xb8]=phase==0?1:0;
    CHECK(f.send(p)==InboundPush::ok);}f.tick();CHECK(f.adapter.roster_count()==2&&f.fresh());}
  f.survives(DeleteCaller::quest_status);f.survives(DeleteCaller::quest_loop);
 }
 // Announced departure and PRO removal end membership; quest-length silence does not.
 for(unsigned departure=0;departure<3;++departure){F gone;CHECK(gone.send(packet(0x6101,3))==InboundPush::ok);gone.tick();CHECK(gone.fresh());gone.survives();
  if(departure==0){CHECK(gone.send(packet(0x6205))==InboundPush::ok);CHECK(gone.remove(DeleteCaller::quest_status).outcome==DeleteOutcome::honored_departure);}
  if(departure==1){CHECK(gone.adapter.deliver(gone.result(ResultKind::roster,{}))==Status::ok);}
  if(departure==2){for(unsigned i=0;i<601;++i)gone.tick();CHECK(!gone.fresh());gone.survives(DeleteCaller::quest_status);}
  CHECK(gone.adapter.roster_count()==(departure==2?2U:1U));
 }
 F replay;auto room=packet(0x6101,3,100,10);CHECK(replay.send(room)==InboundPush::ok);replay.tick();replay.survives();
 for(unsigned i=0;i<601;++i){CHECK(replay.send(room)==InboundPush::ok);CHECK(replay.send(packet(0x6101,2,99,9))==InboundPush::ok);replay.tick();}
 CHECK(!replay.fresh()&&replay.adapter.stats().presence_refreshes==1);replay.survives();
 F stale;const auto old=stale.context;stale.adapter.udp_close();stale.adapter.udp_open();stale.activate();
 CHECK(stale.adapter.admit_receive(old,old.peers[0],kLobbyPort,false,room.data(),room.size())==InboundPush::udp_closed_epoch);
 stale.tick();CHECK(!stale.fresh());stale.survives();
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
 f.survives(DeleteCaller::hall_timeout,aMac);f.survives(DeleteCaller::hall_timeout,bMac);CHECK(f.adapter.roster_count()==3&&f.kept()==2);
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
 for(auto mac:{aMac,bMac,cMac})f.survives(DeleteCaller::hall_timeout,mac);
 CHECK(f.adapter.roster_count()==4&&f.fresh(aMac)&&f.fresh(bMac)&&!f.fresh(cMac));   // Returning incarnation has no inherited credit.
 f.activate();CHECK(f.context.peers[2].incarnation!=old.peers[2].incarnation);
 // Carried silence is still reported honestly: silent B loses freshness after 601 updates, and PRO still lists B.
 for(unsigned i=0;i<601;++i){if(i%8==0)CHECK(f.send(f.progress())==InboundPush::ok);f.tick();}
 CHECK(f.adapter.roster_count()==4&&f.fresh(aMac)&&!f.fresh(bMac));f.survives(DeleteCaller::hall_timeout,bMac);
 // Three hunters (local + A, B): B departs, A keeps presence through the watchdog.
 F three;CHECK(three.adapter.deliver(three.result(ResultKind::roster,{aMac,bMac}))==Status::ok);three.activate();
 three.credit();CHECK(three.adapter.deliver(three.result(ResultKind::roster,{aMac}))==Status::ok);
 three.survives();CHECK(three.adapter.roster_count()==2&&three.fresh()&&three.kept()==1);
 // Full resets at lifetime boundaries: a UDP lifetime and a session generation still clear presence.
 F udp;CHECK(udp.adapter.deliver(udp.result(ResultKind::roster,{aMac,bMac}))==Status::ok);udp.activate();udp.credit();
 udp.adapter.udp_close();udp.adapter.udp_open();CHECK(udp.adapter.deliver(udp.result(ResultKind::roster,{aMac}))==Status::ok);
 CHECK(!udp.fresh());udp.survives();CHECK(udp.adapter.roster_count()==2);
 F core;CHECK(core.adapter.deliver(core.result(ResultKind::roster,{aMac,bMac}))==Status::ok);core.activate();core.credit();
 auto moved=core.result(ResultKind::roster,{aMac});moved.lobby_resource=0x55;moved.core_generation=7;
 CHECK(core.adapter.deliver(moved)==Status::ok);CHECK(!core.fresh());core.survives();CHECK(core.adapter.roster_count()==2&&core.adapter.stats().presence_carried==0);
 // Four hunters: B announces its departure. The original erase (CONFIRMED 0x100455B3C) compacts
 // the roster to A, C; a repeated deletion finds nothing. Phase 2 reaches the erase only this way.
 F four;CHECK(four.adapter.deliver(four.result(ResultKind::roster,{aMac,bMac,cMac}))==Status::ok);four.activate();
 CHECK(four.send(packet(0x6205),&four.context.peers[1])==InboundPush::ok);
 four.survives(DeleteCaller::quest_status,aMac);four.survives(DeleteCaller::quest_status,cMac);
 const auto d=four.remove(DeleteCaller::quest_status,bMac);CHECK(d.outcome==DeleteOutcome::honored_departure&&d.roster_count==3&&d.slot==2);
 MatchingInfo r{};four.adapter.get_match_players(&r);const auto a=four.alias(aMac),c=four.alias(cMac);const std::array<std::uint8_t,16> zero{};
 CHECK(r.count==3&&std::memcmp(r.persons[1].name,a.data(),16)==0&&std::memcmp(r.persons[2].name,c.data(),16)==0&&std::memcmp(r.persons[3].name,zero.data(),16)==0);
 CHECK(four.remove(DeleteCaller::quest_status,bMac).outcome==DeleteOutcome::not_listed&&four.adapter.stats().deletes_honored==1);
}
void suite(){active_silent();ordinary_departure();admission_and_freshness();identities_reconnection();lifetimes_teardown();callsites();paused_and_failed_observation();replay_progress_and_wrap();silence_never_removes();concurrency();quest_presence();ready_presence();hall_state_reader();survivor_presence();}
}
int main(int argc,char** argv){return test::run("native_presence",argc==2&&std::strcmp(argv[1],"--diagnostic")==0?diagnostic_observation:suite);}

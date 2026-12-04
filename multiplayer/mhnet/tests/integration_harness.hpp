#pragma once
#include "mhnet/session.hpp"
#include "fake_transport.hpp"
#include <algorithm>
#include <set>
#include <tuple>

// Test-only scripted protocol subset. No MHNet encoder/decoder builds expected bytes.
namespace integration {
using namespace mhnet;
using Bytes = TransportBytes;
inline constexpr int psp = -1, server = -2;
struct Schedule {
    unsigned id{}; const char* name{}; std::array<std::size_t, 5> writes{};
    std::array<std::size_t, 4> reads{}; bool combine{}, reverse{};
};
inline constexpr std::array<Schedule, 3> schedules{{
    {0,"coalesced",{144,0,9,4,255},{4096,4096,4096,4096},true,false},
    {1,"bytewise",{1,0,1,1,1},{1,1,1,1},false,false},
    {2,"staggered_reverse",{3,0,7,2,31},{5,1,17,3},true,true}
}};
inline MacAddress mac(std::uint8_t n) { return {2,0x4d,0x48,0,0,n}; }
inline Ipv4Address ip(std::uint8_t n) { return {192,168,10,n}; }
inline PeerConfig peer(std::uint8_t n) { return {mac(n),ip(n),n==4?"PSP":"Native"+std::to_string(n)}; }
inline GroupName group(char family, unsigned index) {
    CHECK((family=='Q'||family=='A') && index<24);
    return {'M','H','P','2',static_cast<std::uint8_t>(family),'0',static_cast<std::uint8_t>('0'+index/10),static_cast<std::uint8_t>('0'+index%10)};
}
inline NativePeerAlias alias(const MacAddress& m) {
    NativePeerAlias a{}; constexpr char digits[]="0123456789abcdef";
    for(std::size_t i=0;i<6;++i){a[2*i]=static_cast<std::uint8_t>(digits[m[i]>>4U]);a[2*i+1]=static_cast<std::uint8_t>(digits[m[i]&15U]);}return a;
}
inline void append(Bytes& a,const Bytes& b){a.insert(a.end(),b.begin(),b.end());}
inline ProInput pro_input(const Bytes& b){return {b.data(),b.size()};}
inline LobbyInput lobby_input(const Bytes& b){return {b.data(),b.size()};}
inline TransportInput input(const Bytes& b){return {b.data(),b.size()};}
inline Bytes login(const PeerConfig& p) {
    CHECK(p.nickname.size()<128);
    Bytes b(144,0);b[0]=1;std::copy(p.mac.begin(),p.mac.end(),b.begin()+1);std::copy(p.nickname.begin(),p.nickname.end(),b.begin()+7);
    const Bytes product{'U','L','U','S','1','0','3','9','1'};std::copy(product.begin(),product.end(),b.begin()+135);return b;
}
inline Bytes connect(const GroupName& g){Bytes b{2};b.insert(b.end(),g.begin(),g.end());return b;}
inline Bytes notification(const PeerConfig& p){CHECK(p.nickname.size()<=128);Bytes b(139,0);b[0]=2;std::copy(p.nickname.begin(),p.nickname.end(),b.begin()+1);std::copy(p.mac.begin(),p.mac.end(),b.begin()+129);std::copy(p.ipv4.begin(),p.ipv4.end(),b.begin()+135);return b;}
inline Bytes disconnect(const Ipv4Address& address){Bytes b{3};b.insert(b.end(),address.begin(),address.end());return b;}
inline Bytes bssid(){return {6,2,0x4d,0x48,9,9,9};}
inline Bytes scan(const GroupName& g){Bytes b{4};b.insert(b.end(),g.begin(),g.end());b.insert(b.end(),{2,0x4d,0x48,9,9,9});return b;}
inline Bytes hex(const char* text){Bytes b;int high=-1;for(const char* c=text;*c;++c){if(*c==' '||*c=='\n')continue;const int v=*c<='9'?*c-'0':*c-'a'+10;CHECK(v>=0&&v<16);if(high<0)high=v;else{b.push_back(static_cast<std::uint8_t>(16*high+v));high=-1;}}CHECK(high<0);return b;}
struct Row{unsigned row{};std::uint8_t family{},kind{};std::uint16_t key{};unsigned identities{};bool count{};};
inline constexpr std::array<Row,15> supported{{
    {0,2,16,0x6001,0,false},{1,2,16,0x6002,0,false},{2,2,16,0x6003,0,false},{3,2,16,0x6004,0,false},
    {7,2,16,0x6205,0,false},{13,1,16,0x6601,0,false},{16,1,2,0x6603,0,false},
    {18,1,2,0x6604,0,false},{19,1,1,0x6605,0,false},{29,1,2,0x6701,0,false},
    {31,1,16,0x6703,0,false},{37,1,16,0x6708,0,false},{22,1,16,0x6507,1,false},{24,1,16,0x6609,2,false},{27,1,16,0x660b,1,true}
}};
inline constexpr std::array<Row,23> unsupported{{
    {14,1,16,0x6602,0,false},{21,1,16,0x6606,0,false},
    {4,2,16,0x6005,0,false},{5,2,16,0x6201,0,false},{6,2,16,0x6202,0,false},{8,2,16,0x6101,0,false},
    {9,1,16,0x6401,0,false},{10,1,16,0x6402,0,false},{11,1,16,0x6403,0,false},{12,1,16,0x6404,0,false},
    {15,1,1,0x6603,0,false},{17,1,1,0x6604,0,false},{20,1,2,0x6605,0,false},{23,1,16,0x6608,0,false},
    {25,1,1,0x660a,0,false},{26,1,2,0x660a,0,false},{28,1,1,0x6701,0,false},{30,1,16,0x6702,0,false},
    {32,1,16,0x6704,0,false},{33,1,1,0x6705,0,false},{34,1,2,0x6705,0,false},{35,1,16,0x6706,0,false},{36,1,16,0x6707,0,false}
}};
inline Bytes record(const Row& row,bool native,const MacAddress& destination,std::array<MacAddress,2> identities={mac(2),mac(1)},
                    std::uint8_t participants=3,bool nonzero_aux=false) {
    CHECK(row.identities<=identities.size());
    Bytes body;
    for(unsigned i=0;i<row.identities;++i){body.push_back(0);body.push_back(native?16:8);if(native){const auto a=alias(identities[i]);body.insert(body.end(),a.begin(),a.end());}
        else{body.insert(body.end(),identities[i].begin(),identities[i].end());body.push_back(nonzero_aux?0xa5:0);body.push_back(nonzero_aux?0x5a:0);}}
    if(row.count)body.push_back(participants);
    Bytes b{row.family,row.kind,static_cast<std::uint8_t>(row.key>>8U),static_cast<std::uint8_t>(row.key),0,static_cast<std::uint8_t>(body.size()),0x12,0x34,0x80,1};
    if(native){if(destination==test::broadcast_mac)b.insert(b.end(),12,'X');else{const auto a=alias(destination);b.insert(b.end(),a.begin(),a.begin()+12);}b.insert(b.end(),4,0);}
    else b.insert(b.end(),destination.begin(),destination.end());
    b.insert(b.end(),{5,0xaa,0xff,0xff});append(b,body);return b;
}
inline Bytes datagram(const Bytes& b,Bytes prefix={0x89,0xab,0xcd,0xef}){CHECK(prefix.size()==4);append(prefix,b);return prefix;}
inline Bytes golden22(bool native){return native?hex("00000000 01106507001200010000 58 58 58 58 58 58 58 58 58 58 58 58 00 00 00 00 0000ffff 0010 30323464343830303030303100000000"):
    hex("00000000 01106507000a00010000 ffffffffffff 0000ffff 0008 024d48000001 0000");}
inline Bytes golden28(bool native){return native?hex("00000100 01016701000312340000 30323464343830303030303100000000 05aaffff 000203"):
    hex("00000100 01016701000312340000 024d48000001 05aaffff 000203");}
inline Bytes gameplay(std::uint8_t sender){return {10,1,sender,0xff,0x12,0x34,4,0,1,0xff,11,1,sender,0xff,0x12,0x35,5,0,2,0xff,42,10,1,sender,0xff,0x12,0x36,4,0,3,0xff,10,1,sender,0xff,0x12,0x37,4,0,4,0xff};}

using Terminal=std::tuple<unsigned,std::uint64_t,std::uint64_t,std::uint64_t>;
struct Node {
    test::FakeTransport io; std::unique_ptr<Session> session;
    PeerConfig identity{}; GroupName room{}; ProConnectionId connection{};
    bool logged{}, member{}, owner_closed{true}; Bytes server_input{}, actual_control_wire{}, fixture_control_wire{};
    std::array<std::optional<TransportHandle>,2> udp{};
    std::vector<SessionEvent> events{};std::set<Terminal> expected{},seen{};std::uint64_t last_event{};
};
struct ControlDelivery{int target{};ProConnectionId connection{};Bytes bytes{};std::size_t offset{};};
struct Delivery{bool stream{};int from{},to{};TransportHandle target{};TransportEndpoint source{};std::uint16_t destination{};Bytes bytes{};};
struct Wire{bool stream{};int from{},to{};std::uint16_t source{},destination{};Bytes bytes{};};
struct Link{int left{},right{};TransportHandle left_handle{},right_handle{},listener{};std::uint16_t left_port{},right_port{};};

class Network {
public:
    explicit Network(Schedule schedule,unsigned native_count=2,char family='Q',unsigned room_index=0,SessionConfiguration budgets={})
        : schedule(schedule) {
        CHECK(native_count>=1&&native_count<=3);
        for(unsigned i=0;i<native_count;++i){auto n=std::make_unique<Node>();n->identity=peer(static_cast<std::uint8_t>(i+1));n->room=group(family,room_index);
            auto c=budgets;c.local=n->identity;c.server={{127,0,0,1},27312};c.room={kInitialProduct,family=='Q'?RoomFamily::q:RoomFamily::a,room_index};c.synthetic_transport_io=true;
            CHECK(Session::create(c,n->io,n->session)==Status::ok);nodes.push_back(std::move(n));}
        // Scripted PSP peer belongs to the same fixture room; this is not real registration.
        psp_room=group(family,room_index);psp_registered_wire=login(peer(4));append(psp_registered_wire,connect(psp_room));
    }
    void step(const char* label){CHECK(++steps<=32768);last_step=label;}
    Node& node(int i){CHECK(i>=0&&static_cast<std::size_t>(i)<nodes.size());return *nodes[static_cast<std::size_t>(i)];}
    Session& session(int i){return *node(i).session;}
    PeerConfig identity(int i){return i==psp?peer(4):node(i).identity;}
    void expect(int i,ProOperationToken t){auto& n=node(i);CHECK(n.expected.size()<512);n.expected.insert({0,t.connection,0,t.operation});}
    void expect(int i,TransportOperation t,bool stream){auto& n=node(i);CHECK(n.expected.size()<512);n.expected.insert({stream?2U:1U,t.handle.generation,t.handle.incarnation,t.id});}
    void collect(int i){
        step("collect session results");auto& n=node(i);
        for(unsigned attempt=0;attempt<512;++attempt){const auto s=n.session->pump();CHECK(s==Status::ok||s==Status::capacity_reached);
            std::vector<SessionEvent> batch;CHECK(n.session->poll_events(schedule.id==2?3:256,batch)==Status::ok);
            if(s==Status::ok&&batch.empty())return;
            for(const auto& e:batch){CHECK(e.sequence>n.last_event);n.last_event=e.sequence;CHECK(n.events.size()<2048);
                std::optional<Terminal> t;
                if(const auto* r=std::get_if<SessionControlResult>(&e.data))t=Terminal{0,r->original.token.connection,0,r->original.token.operation};
                if(const auto* r=std::get_if<TransportOutcome>(&e.data))t=Terminal{1,r->operation.handle.generation,r->operation.handle.incarnation,r->operation.id};
                if(const auto* r=std::get_if<PtpOutcome>(&e.data))t=Terminal{2,r->result.operation.handle.generation,r->result.operation.handle.incarnation,r->result.operation.id};
                if(t){CHECK(n.seen.size()<512);CHECK(n.seen.insert(*t).second);}n.events.push_back(e);
            }
        }CHECK(false);
    }
    SessionSnapshot snapshot(int i){collect(i);SessionSnapshot s;CHECK(session(i).snapshot(s)==Status::ok);CHECK(s.game_synchronization_unavailable);
        CHECK(s.roster.peers.size()<=4&&s.roster.retiring.size()<=3&&s.pdp.owned_bytes<=65536&&s.ptp.received_bytes<=16*32768);
        CHECK(node(i).io.live==s.pdp.endpoints+s.ptp.resources);if(!s.health.backend_joined)CHECK(s.roster.peers.size()==1);return s;}
    void queue_control(int i,Bytes b){CHECK(control.size()<128);auto& n=node(i);CHECK(n.fixture_control_wire.size()+b.size()<=8192);append(n.fixture_control_wire,b);
        if(schedule.combine&&!control.empty()&&control.back().target==i&&control.back().connection==n.connection&&control.back().offset==0&&control.back().bytes.size()+b.size()<=4096){append(control.back().bytes,b);}
        else control.push_back({i,n.connection,std::move(b),0});}
    void server_record(int i,const Bytes& b){
        step("scripted PRO consumes complete request");auto& n=node(i);
        if(b[0]==1){CHECK(b==login(n.identity)&&!n.logged);n.logged=true;return;}
        CHECK(n.logged);
        if(b[0]==0){CHECK(b==Bytes{0});++pings;return;}
        if(b[0]==4){CHECK(b==Bytes{4});if(!empty_scan){queue_control(i,scan(group('Q',0)));queue_control(i,scan(group('Q',0)));queue_control(i,scan(group('A',23)));queue_control(i,scan(GroupName{'F','O','R','E','I','G','N','!'}));}queue_control(i,{5});return;}
        if(b[0]==2){CHECK(b==connect(n.room)&&!n.member);std::vector<PeerConfig> existing{peer(4)};
            for(std::size_t j=0;j<nodes.size();++j)if(static_cast<int>(j)!=i&&nodes[j]->member){CHECK(nodes[j]->room==n.room);existing.push_back(nodes[j]->identity);queue_control(static_cast<int>(j),notification(n.identity));}
            if(schedule.reverse)std::reverse(existing.begin(),existing.end());for(const auto& p:existing)queue_control(i,notification(p));queue_control(i,notification(existing.front()));
            queue_control(i,bssid());n.member=true;return;}
        CHECK(b==Bytes{3});n.member=false;
        for(std::size_t j=0;j<nodes.size();++j)if(static_cast<int>(j)!=i&&nodes[j]->member)queue_control(static_cast<int>(j),disconnect(n.identity.ipv4));
    }
    void server_bytes(int i,const Bytes& prefix){auto& n=node(i);CHECK(n.actual_control_wire.size()+prefix.size()<=8192);append(n.actual_control_wire,prefix);
        CHECK(n.server_input.size()+prefix.size()<=4096);append(n.server_input,prefix);
        for(unsigned count=0;count<256;++count){if(n.server_input.empty())return;const auto op=n.server_input[0];const std::size_t size=op==1?144:op==2?9:1;
            if(n.server_input.size()<size)return;Bytes b(n.server_input.begin(),n.server_input.begin()+static_cast<std::ptrdiff_t>(size));n.server_input.erase(n.server_input.begin(),n.server_input.begin()+static_cast<std::ptrdiff_t>(size));server_record(i,b);
        }CHECK(false);}
    void flush_control(int i){step("fragmented actual control write");auto& n=node(i);
        for(unsigned count=0;count<4096;++count){collect(i);ProPendingWrite w;const auto s=n.session->pending_control_write(n.connection,w);if(s==Status::would_block)return;CHECK(s==Status::ok);
            const auto amount=schedule.writes[write_cursor++%schedule.writes.size()];
            if(amount==0){CHECK(n.session->report_control_write(w.token,{ProWriteDisposition::would_block,0,0})==Status::would_block);continue;}
            const auto take=std::min(amount,w.bytes.size());Bytes prefix(w.bytes.begin(),w.bytes.begin()+static_cast<std::ptrdiff_t>(take));
            CHECK(n.session->report_control_write(w.token,{ProWriteDisposition::progress,take,0})==Status::ok);server_bytes(i,prefix);
            if(w.bytes.size()==1&&w.bytes[0]==3){collect(i);return;}
        }CHECK(false);}
    ProConnectionId open_control(int i){step("establish owner control lifetime");auto& n=node(i);CHECK(n.owner_closed);CHECK(session(i).transport_established(n.connection)==Status::ok);n.owner_closed=false;n.logged=false;n.member=false;collect(i);return n.connection;}
    void log_in(int i){open_control(i);ProOperationToken op;CHECK(session(i).login(op)==Status::ok);expect(i,op);flush_control(i);collect(i);const auto s=snapshot(i);
        CHECK(s.control.login_fully_written&&!s.control.server_responsive&&std::none_of(control.begin(),control.end(),[i](const auto& d){return d.target==i;}));CHECK(node(i).actual_control_wire==login(node(i).identity));}
    void deliver_control(std::size_t max_chunk=4096){step("deliver scripted PRO stream");
        for(unsigned attempt=0;attempt<16384&&!control.empty();++attempt){auto& d=control.front();auto& n=node(d.target);CHECK(d.connection==n.connection&&!n.owner_closed);
            collect(d.target);
            if(n.session->health().requires_control_closure){const auto rejected=n.session->receive_control(d.connection,{d.bytes.data()+d.offset,d.bytes.size()-d.offset});CHECK(rejected==Status::invalid_state||rejected==Status::stale_operation);discarded_control+=d.bytes.size()-d.offset;control.erase(control.begin());continue;}
            const auto take=std::min({max_chunk,schedule.reads[read_cursor++%schedule.reads.size()],d.bytes.size()-d.offset});CHECK(take>0);
            const auto s=n.session->receive_control(d.connection,{d.bytes.data()+d.offset,take});CHECK(s==Status::ok);d.offset+=take;
            const auto target=d.target;if(d.offset==d.bytes.size())control.erase(control.begin());collect(target);
        }CHECK(control.empty());}
    ProOperationToken join_room(int i,bool deliver=true){step("join fixture room");ProOperationToken op;CHECK(session(i).join(op)==Status::ok);expect(i,op);flush_control(i);if(deliver)deliver_control();return op;}
    void scan_rooms(int i){ProOperationToken op;CHECK(session(i).scan(op)==Status::ok);expect(i,op);flush_control(i);deliver_control();}
    void setup(){for(std::size_t i=0;i<nodes.size();++i){log_in(static_cast<int>(i));join_room(static_cast<int>(i));}for(std::size_t i=0;i<nodes.size();++i)CHECK(snapshot(static_cast<int>(i)).roster.peers.size()==nodes.size()+1);}
    TransportHandle acquire(int i,unsigned port){TransportHandle h;CHECK(session(i).pdp_acquire(port,h)==Status::ok);node(i).udp[port==10000?0:1]=h;return h;}
    std::vector<TransportOperation> send_lobby(int i,TransportHandle h,const MacAddress& destination,const Bytes& b){std::vector<TransportOperation> ops;CHECK(session(i).send_lobby(h,destination,lobby_input(b),ops)==Status::ok);for(auto op:ops)expect(i,op,false);return ops;}
    std::vector<TransportOperation> send_raw(int i,TransportHandle h,const MacAddress& destination,unsigned port,const Bytes& b){std::vector<TransportOperation> ops;CHECK(session(i).pdp_send_synthetic(h,destination,port,input(b),ops)==Status::ok);for(auto op:ops)expect(i,op,false);return ops;}
    int destination(const Ipv4Address& address){if(address==ip(4))return psp;for(std::size_t i=0;i<nodes.size();++i)if(nodes[i]->identity.ipv4==address)return static_cast<int>(i);CHECK(false);return server;}
    void capture(bool stream,int from,int to,std::uint16_t sport,std::uint16_t dport,const Bytes& b){CHECK(wire.size()<512&&wire_bytes+b.size()<=262144);wire.push_back({stream,from,to,sport,dport,b});wire_bytes+=b.size();}
    void queue(Delivery d){CHECK(deliveries.size()<128);std::size_t bytes=d.bytes.size();for(const auto& p:deliveries)bytes+=p.bytes.size();CHECK(bytes<=262144);deliveries.push_back(std::move(d));}
    void send_datagram(int i,TransportOperation op,bool fail=false){step("actual pending PDP bytes to virtual wire");PdpPendingSend w;CHECK(session(i).pdp_pending(op,w)==Status::ok);
        if(fail){CHECK(session(i).pdp_report(op,{TransportWriteDisposition::failure,0,-51})==Status::ok);return;}
        const auto target=destination(w.remote.ipv4);TransportHandle h{};if(target!=psp){const auto& endpoint=node(target).udp[w.remote.port==10000?0:1];CHECK(endpoint);h=*endpoint;}
        capture(false,i,target,w.source_port,w.remote.port,w.bytes);queue({false,i,target,h,{node(i).identity.ipv4,w.source_port},w.remote.port,w.bytes});
        CHECK(session(i).pdp_report(op,{TransportWriteDisposition::progress,w.bytes.size(),0})==Status::ok);}
    void psp_datagram(int target,unsigned port,const Bytes& b){const auto& h=node(target).udp[port==10000?0:1];CHECK(h);capture(false,psp,target,static_cast<std::uint16_t>(port),static_cast<std::uint16_t>(port),b);queue({false,psp,target,*h,{ip(4),static_cast<std::uint16_t>(port)},static_cast<std::uint16_t>(port),b});}
    void deliver(){step("deliver actual datagrams or written stream prefixes");
        for(unsigned attempts=0;attempts<4096&&!deliveries.empty();++attempts){auto d=std::move(deliveries.front());deliveries.erase(deliveries.begin());
            if(d.to==psp){if(d.stream){CHECK(psp_stream_received.size()+d.bytes.size()<=8192);append(psp_stream_received,d.bytes);}else{CHECK(psp_received.size()<128);psp_received.push_back(d.bytes);}continue;}
            if(!d.stream){CHECK(session(d.to).pdp_incoming(d.target,d.source,d.destination,input(d.bytes))==Status::ok);}
            else {Bytes combined=std::move(d.bytes);
                if(schedule.combine)while(!deliveries.empty()&&deliveries.front().stream&&deliveries.front().to==d.to&&same_handle(deliveries.front().target,d.target)&&combined.size()+deliveries.front().bytes.size()<=8192){append(combined,deliveries.front().bytes);deliveries.erase(deliveries.begin());}
                for(std::size_t cursor=0;cursor<combined.size();){const auto take=std::min(schedule.reads[read_cursor++%schedule.reads.size()],combined.size()-cursor);CHECK(session(d.to).ptp_incoming(d.target,{combined.data()+cursor,take})==Status::ok);cursor+=take;}
            }collect(d.to);
        }CHECK(deliveries.empty());}
    Link connect_stream(int from,int to,unsigned local_index,unsigned remote_index){step("explicit-index PTP link");Link link{from,to,{},{},{},static_cast<std::uint16_t>(20000+local_index),static_cast<std::uint16_t>(20000+remote_index)};TransportOperation connect_op,accept_op;
        CHECK(session(from).ptp_open(local_index,identity(to).mac,remote_index,link.left_handle)==Status::ok);
        CHECK(session(to).ptp_listen(remote_index,identity(from).mac,local_index,link.listener)==Status::ok);
        CHECK(session(from).ptp_connect(link.left_handle,connect_op)==Status::pending);expect(from,connect_op,true);
        CHECK(session(to).ptp_accept(link.listener,accept_op)==Status::pending);expect(to,accept_op,true);
        const auto resources=node(from).io.created;TransportOperation repeated;CHECK(session(from).ptp_connect(link.left_handle,repeated)==Status::pending&&same_operation(repeated,connect_op)&&node(from).io.created==resources);
        CHECK(session(from).ptp_complete_connect(connect_op,Status::ok)==Status::ok);PtpAccepted accepted;
        CHECK(session(to).ptp_complete_accept(accept_op,Status::ok,{identity(from).ipv4,static_cast<std::uint16_t>(20000+local_index)},accepted)==Status::ok);link.right_handle=accepted.handle;
        CHECK(!same_handle(link.right_handle,link.listener));collect(from);collect(to);return link;}
    void send_stream(const Link& link,bool reverse,const Bytes& bytes){const int from=reverse?link.right:link.left;const auto h=reverse?link.right_handle:link.left_handle;TransportOperation op;
        CHECK(session(from).ptp_send_synthetic(h,input(bytes),op)==Status::ok);expect(from,op,true);}
    void flush_stream(const Link& link,bool reverse){step("short-write stream transfer");const int from=reverse?link.right:link.left,to=reverse?link.left:link.right;
        const auto h=reverse?link.right_handle:link.left_handle,target=reverse?link.left_handle:link.right_handle;
        for(unsigned attempt=0;attempt<4096;++attempt){collect(from);PtpPendingWrite w;const auto s=session(from).ptp_pending(h,w);if(s==Status::would_block)return;CHECK(s==Status::ok);
            const auto amount=schedule.writes[write_cursor++%schedule.writes.size()];if(amount==0){CHECK(session(from).ptp_report(w.token,{TransportWriteDisposition::would_block,0,0})==Status::would_block);continue;}
            const auto take=std::min(amount,w.bytes.size());Bytes prefix(w.bytes.begin(),w.bytes.begin()+static_cast<std::ptrdiff_t>(take));const auto sport=reverse?link.right_port:link.left_port,dport=reverse?link.left_port:link.right_port;
            capture(true,from,to,sport,dport,prefix);queue({true,from,to,target,{identity(from).ipv4,sport},dport,prefix});
            CHECK(session(from).ptp_report(w.token,{TransportWriteDisposition::progress,take,0})==Status::ok);
        }CHECK(false);}
    Bytes read_stream(int i,TransportHandle h,bool eof=false,bool diagnose=false){Bytes all;for(unsigned n=0;n<4096;++n){Bytes bytes;const auto s=session(i).ptp_receive(h,3,bytes);
            if(s==Status::would_block||s==Status::disconnected){CHECK(s==(eof?Status::disconnected:Status::would_block));return all;}CHECK(s==Status::ok&&!bytes.empty());append(all,bytes);
            if(diagnose){std::vector<Bytes> records;CHECK(session(i).diagnose_gameplay(h,input(bytes),records)==Status::ok);for(const auto& b:records){CHECK(diagnostic_records.size()<128);diagnostic_records.push_back(b);}}
        }CHECK(false);return all;}
    void tick(TransportTime t){step("injected monotonic scheduler tick");for(std::size_t i=0;i<nodes.size();++i){CHECK(session(static_cast<int>(i)).advance_time(t)==Status::ok);collect(static_cast<int>(i));}}
    void close_control(int i){step("owner closes and discards old control stream");auto& n=node(i);n.owner_closed=true;n.logged=false;n.member=false;discarded_control+=n.server_input.size();n.server_input.clear();
        for(auto it=control.begin();it!=control.end();)if(it->target==i){discarded_control+=it->bytes.size()-it->offset;it=control.erase(it);}else++it;}
    void discard_data(int i){for(auto it=deliveries.begin();it!=deliveries.end();)if(it->from==i||it->to==i){discarded_data+=it->bytes.size();it=deliveries.erase(it);}else++it;}
    Link connect_psp_stream(int from,unsigned local,unsigned remote){Link link{from,psp,{},{},{},static_cast<std::uint16_t>(20000+local),static_cast<std::uint16_t>(20000+remote)};TransportOperation op;
        CHECK(session(from).ptp_open(local,mac(4),remote,link.left_handle)==Status::ok);CHECK(session(from).ptp_connect(link.left_handle,op)==Status::pending);expect(from,op,true);
        SimResource listener{},accepted{};CHECK(psp_io.create(SimResourceKind::stream,listener)==Status::ok);CHECK(psp_io.bind(listener,{ip(4),link.right_port})==Status::ok);CHECK(psp_io.listen(listener)==Status::ok);
        CHECK(psp_io.accept(listener,accepted)==Status::ok);psp_io.close(listener);CHECK(psp_resources.size()<8);psp_resources.push_back(accepted);
        CHECK(session(from).ptp_complete_connect(op,Status::ok)==Status::ok);collect(from);return link;}
    void psp_stream_send(const Link& link,const Bytes& bytes){CHECK(link.right==psp);for(std::size_t cursor=0;cursor<bytes.size();){const auto take=std::min(schedule.reads[read_cursor++%schedule.reads.size()],bytes.size()-cursor);
        Bytes prefix(bytes.begin()+static_cast<std::ptrdiff_t>(cursor),bytes.begin()+static_cast<std::ptrdiff_t>(cursor+take));capture(true,psp,link.left,link.right_port,link.left_port,prefix);queue({true,psp,link.left,link.left_handle,{ip(4),link.right_port},link.left_port,prefix});cursor+=take;}}
    void reset_control(int i){close_control(i);discard_data(i);CHECK(node(i).server_input.empty());CHECK(std::none_of(control.begin(),control.end(),[i](const auto& d){return d.target==i;}));CHECK(session(i).reset_control(true)==Status::ok);node(i).actual_control_wire.clear();node(i).udp={};collect(i);}
    void finish(){step("scenario cleanup and resource accounting");CHECK(deliveries.empty());for(std::size_t i=0;i<nodes.size();++i){const int n=static_cast<int>(i);if(node(n).session){session(n).invalidate();collect(n);const auto s=snapshot(n);CHECK(s.pdp.endpoints==0&&s.ptp.resources==0&&s.synthetic_streams==0&&s.diagnostic_streams==0);close_control(n);CHECK(node(n).expected==node(n).seen);node(n).session.reset();}node(n).io.all_closed();}for(auto r:psp_resources)psp_io.close(r);psp_resources.clear();psp_io.all_closed();CHECK(control.empty()&&deliveries.empty());}
    std::string fingerprint() const {std::string out;for(const auto& n:nodes){for(auto b:n->actual_control_wire)out.push_back(static_cast<char>(b));for(auto b:n->fixture_control_wire)out.push_back(static_cast<char>(b));
            for(const auto& e:n->events){for(unsigned shift=0;shift<64;shift+=8)out.push_back(static_cast<char>((e.sequence>>shift)&255U));out.push_back(static_cast<char>(e.data.index()));}}
        for(const auto& w:wire){out+=w.stream?'T':'U';out.push_back(static_cast<char>(w.from+2));out.push_back(static_cast<char>(w.to+2));for(const auto b:w.bytes)out.push_back(static_cast<char>(b));}return out;}
    const Schedule schedule; std::vector<std::unique_ptr<Node>> nodes;
    std::vector<ControlDelivery> control;std::vector<Delivery> deliveries;std::vector<Wire> wire;
    std::vector<Bytes> psp_received,diagnostic_records;GroupName psp_room{};Bytes psp_registered_wire{},psp_stream_received{};
    test::FakeTransport psp_io;std::vector<SimResource> psp_resources;
    bool empty_scan{};std::size_t steps{},pings{},discarded_control{},discarded_data{},wire_bytes{},write_cursor{},read_cursor{};const char* last_step{"construction"};
};
} // namespace integration

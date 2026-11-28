#include "pro_probe.hpp"
#include "mhnet/room.hpp"
#include "mhnet/identity.hpp"
#include <algorithm>
#include <charconv>
#include <iomanip>
#include <limits>
#include <set>
#include <sstream>

namespace mhnet::probe {
const char* status_name(Status s) noexcept {
    static constexpr const char* names[]{"ok","invalid_argument","invalid_length","invalid_mac","invalid_alias","unsupported_product",
        "invalid_room","invalid_endpoint","invalid_nickname","invalid_state","stale_generation","local_identity","identity_conflict",
        "mac_collision","endpoint_conflict","capacity_reached","not_found","retiring_identity","generation_exhausted","resource_exhausted",
        "malformed_record","unsupported_schema","missing_membership","truncated","too_large","unsupported_opcode","stale_operation",
        "timeout","transport_failure","cancelled","would_block","pending","too_small","refused","disconnected","unsupported_profile","empty_datagram"};
    const auto n=static_cast<std::size_t>(s); return n<std::size(names)?names[n]:"unknown_status";
}
namespace {
bool pressure(Status s) { return s==Status::capacity_reached || s==Status::resource_exhausted; }
bool number(std::string_view text,std::uint64_t& n) {
    if(text.empty()) return false;
    const auto r=std::from_chars(text.data(),text.data()+text.size(),n);
    return r.ec==std::errc{} && r.ptr==text.data()+text.size();
}
bool mac_address(std::string_view text,MacAddress& out) {
    if(text.size()!=17) return false;
    for(std::size_t n=0;n<6;++n) {
        unsigned byte=0; const auto* begin=text.data()+n*3; const auto r=std::from_chars(begin,begin+2,byte,16);
        if(r.ec!=std::errc{} || r.ptr!=begin+2 || byte>255 || (n<5 && text[n*3+2]!=':')) return false;
        out[n]=static_cast<std::uint8_t>(byte);
    } return true;
}
bool ipv4_address(std::string_view text,Ipv4Address& out) {
    std::size_t begin=0;
    for(std::size_t n=0;n<4;++n) {
        const auto end=n==3?text.size():text.find('.',begin);
        if(end==std::string_view::npos || end<=begin || (end-begin>1 && text[begin]=='0')) return false;
        std::uint64_t byte=0; if(!number(text.substr(begin,end-begin),byte) || byte>255) return false;
        out[n]=static_cast<std::uint8_t>(byte); begin=end+1;
    }
    return out[0]>0 && out[0]<224;
}
template<class Bytes> std::string hex(const Bytes& bytes,char separator=':') {
    std::ostringstream out;
    for(std::size_t n=0;n<bytes.size();++n) { if(n) out<<separator; out<<std::hex<<std::setw(2)<<std::setfill('0')<<static_cast<unsigned>(bytes[n]); }
    return out.str();
}
std::string safe_text(const std::string& text) {
    std::ostringstream out; for(char ch:text) { const auto c=static_cast<unsigned char>(ch);
        if(c>=0x20 && c<=0x7e && c!='\\' && c!='"') out<<static_cast<char>(c);
        else out<<"\\x"<<std::hex<<std::setw(2)<<std::setfill('0')<<static_cast<unsigned>(c);
    } return out.str();
}
std::string ipv4_text(const Ipv4Address& ip) {
    return std::to_string(ip[0])+"."+std::to_string(ip[1])+"."+std::to_string(ip[2])+"."+std::to_string(ip[3]);
}
std::string requested_source(const Options& o) { return o.source_ip?ipv4_text(*o.source_ip)+":0":"automatic"; }
std::string effective_source(ControlSocketView view) {
    return view.effective_source?ipv4_text(view.effective_source->ipv4)+":"+std::to_string(view.effective_source->port):"unavailable";
}
std::string group_text(const GroupName& group) { return safe_text(std::string(group.begin(),group.end())); }
SessionConfiguration configuration(const Options& o) {
    SessionConfiguration c; c.server=o.server; c.local={o.mac,o.source_ip.value_or(Ipv4Address{127,0,0,1}),o.nickname}; c.room=o.room;
    c.control.login_timeout_ms=c.control.write_timeout_ms=c.control.scan_timeout_ms=c.control.join_timeout_ms=o.timeout_ms;
    return c; // synthetic_transport_io stays false; ControlSocket owns the fail-closed data plane.
}
void effective(const Options& o,Runtime& runtime,std::ostream& out) {
    GroupName group{}; format_room(o.room,group);
    out<<'['<<runtime.now()<<"ms] configuration server=127.0.0.1:"<<o.server.port<<" requested_source="<<requested_source(o)<<" effective_source=unavailable product=ULUS10391 mac="<<hex(o.mac)
       <<" nickname=\""<<safe_text(o.nickname)<<"\" family="<<(o.room.family==RoomFamily::q?'Q':'A')<<" room_index="<<o.room.index
       <<" group="<<group_text(group)<<" timeout_ms="<<o.timeout_ms<<" observe_ms="<<o.observe_ms<<" cleanup_ms="<<o.cleanup_ms
       <<" require_existing_group="<<o.require_existing_group
       <<" expect_peer_mac="<<(o.expect_peer_mac?hex(*o.expect_peer_mac):"none")<<" expect_peer_ip="<<(o.expect_peer_ip?ipv4_text(*o.expect_peer_ip):"none")
       <<" pdp_receive="<<o.pdp_receive<<" pdp_port_offset="<<(o.pdp_port_offset?std::to_string(*o.pdp_port_offset):"unconfirmed")
       <<" pdp_packet_limit="<<o.pdp_capture.packets<<" pdp_byte_limit="<<o.pdp_capture.bytes<<" pdp_capture_ms="<<o.pdp_capture.duration_ms
       <<" cycles="<<o.cycles<<" reconnect_delay_ms="<<o.reconnect_delay_ms<<" data_plane=disabled game_synchronization_unavailable=true\n";
}
}
bool expected_peer_active(const Options& options,const SessionSnapshot& s,ControlSocketView owner,PeerEpoch epoch) noexcept {
    if(!options.expect_peer_mac || !options.expect_peer_ip || !epoch.connection || !epoch.generation || !epoch.incarnation ||
       owner.phase!=ControlSocketPhase::connected || owner.connection!=epoch.connection || owner.token.incarnation!=epoch.incarnation ||
       !s.health.backend_joined || s.health.requires_control_closure || s.health.connection!=epoch.connection || s.health.generation!=epoch.generation ||
       s.control.phase!=ProControlPhase::backend_joined || s.control.requires_connection_reset || s.control.connection!=epoch.connection || s.control.membership_generation!=epoch.generation ||
       !s.roster.membership_active || s.roster.generation!=epoch.generation) return false;
    for(const auto& peer:s.roster.peers)
        if(!peer.local && peer.membership==PeerMembership::active && peer.generation==epoch.generation &&
           peer.peer.mac==*options.expect_peer_mac && peer.peer.ipv4==*options.expect_peer_ip) return true;
    return false;
}
Status validate(const Options& o,std::string& error) {
    if(o.server.ipv4!=Ipv4Address{127,0,0,1} || !o.server.port) { error="server must be exact numeric 127.0.0.1 with port 1..65535"; return Status::invalid_endpoint; }
    if(o.source_ip && *o.source_ip!=Ipv4Address{127,0,0,1} && *o.source_ip!=Ipv4Address{127,0,0,2}) {
        error="source must be exact numeric 127.0.0.1 or 127.0.0.2"; return Status::invalid_endpoint;
    }
    if(o.timeout_ms<100 || o.timeout_ms>60000 || o.observe_ms>30000 || o.cleanup_ms<100 || o.cleanup_ms>5000 || o.reconnect_delay_ms>30000 || o.cycles<1 || o.cycles>2) {
        error="timeout 100..60000ms, observation 0..30000ms, cleanup 100..5000ms, reconnect delay 0..30000ms, cycles 1..2"; return Status::invalid_argument;
    }
    if((o.execute && o.dry_run) || (o.help && (o.execute || o.dry_run))) { error="choose only one of --execute, --dry-run, --help"; return Status::invalid_argument; }
    if((o.mac[0]&2U)==0) { error="synthetic MAC must be locally administered unicast"; return Status::invalid_mac; }
    const bool shared=o.require_existing_group || o.expect_peer_mac || o.expect_peer_ip;
    if(shared && (!o.require_existing_group || !o.expect_peer_mac || !o.expect_peer_ip || !o.observe_ms)) {
        error="shared verification requires --require-existing-group, --expect-peer-mac, --expect-peer-ip and positive --observe-ms"; return Status::invalid_argument;
    }
    if(shared) {
        if(!is_valid_unicast(*o.expect_peer_mac)) { error="expected remote MAC must be valid unicast"; return Status::invalid_mac; }
        if(*o.expect_peer_mac==o.mac) { error="expected remote MAC is the local identity"; return Status::local_identity; }
        if((*o.expect_peer_ip)[0]==0 || (*o.expect_peer_ip)[0]>=224) { error="invalid expected remote IPv4"; return Status::invalid_endpoint; }
        if(*o.expect_peer_ip==o.source_ip.value_or(Ipv4Address{127,0,0,1})) { error="expected remote IPv4 conflicts with the local identity"; return Status::endpoint_conflict; }
    }
    if(o.pdp_receive) {
        if(!shared || o.source_ip!=std::optional<Ipv4Address>{Ipv4Address{127,0,0,2}} || !o.pdp_port_offset || *o.pdp_port_offset!=0 || o.cycles!=1 ||
           !o.pdp_capture.packets || o.pdp_capture.packets>256 || !o.pdp_capture.bytes || o.pdp_capture.bytes>1048576 ||
           o.pdp_capture.duration_ms<100 || o.pdp_capture.duration_ms>30000 || o.pdp_capture.duration_ms>o.observe_ms) {
            error="PDP receive requires shared verification, source 127.0.0.2, explicitly confirmed --pdp-port-offset 0, one cycle, packets 1..256, bytes 1..1048576 and capture 100..30000ms <= observe-ms";
            return Status::invalid_argument;
        }
    } else if(o.pdp_port_offset || o.pdp_capture.packets!=16 || o.pdp_capture.bytes!=65536 || o.pdp_capture.duration_ms!=2000) {
        error="PDP options require --pdp-receive"; return Status::invalid_argument;
    }
    ProBytes ignored; auto status=encode_pro_login(o.mac,o.nickname,kInitialProduct,ignored);
    if(status!=Status::ok) { error="invalid synthetic MAC or printable ASCII nickname (1..127 bytes)"; return status; }
    GroupName group{}; status=format_room(o.room,group);
    if(status!=Status::ok) error="room must use ULUS10391, family Q/A, index 0..23";
    return status;
}
Status parse(const std::vector<std::string_view>& args,Options& out,std::string& error) {
    Options o; std::set<std::string_view> seen;
    for(std::size_t n=0;n<args.size();++n) {
        const auto key=args[n]; if(!seen.insert(key).second) { error="duplicate option: "+std::string(key); return Status::invalid_argument; }
        if(key=="--help") { o.help=true; continue; }
        if(key=="--dry-run") { o.dry_run=true; continue; }
        if(key=="--execute") { o.execute=true; continue; }
        if(key=="--pdp-receive") { o.pdp_receive=true; continue; }
        if(key=="--require-existing-group") { o.require_existing_group=true; continue; }
        if(key!="--pdp-port-offset" && key!="--pdp-max-packets" && key!="--pdp-max-bytes" && key!="--pdp-capture-ms" && key!="--expect-peer-mac" && key!="--expect-peer-ip" && key!="--reconnect-delay-ms" && key!="--source-ip" && key!="--server" && key!="--port" && key!="--mac" && key!="--nickname" && key!="--room-family" && key!="--room-index" && key!="--timeout-ms" && key!="--observe-ms" && key!="--cleanup-ms" && key!="--cycles") {
            error="unknown option: "+std::string(key); return Status::invalid_argument;
        }
        if(++n==args.size()) { error="missing value: "+std::string(key); return Status::invalid_argument; }
        const auto value=args[n];
        if(key=="--server") { if(value!="127.0.0.1") { error="only exact numeric 127.0.0.1 is supported"; return Status::invalid_endpoint; } }
        else if(key=="--source-ip") {
            if(value=="127.0.0.1") o.source_ip=Ipv4Address{127,0,0,1};
            else if(value=="127.0.0.2") o.source_ip=Ipv4Address{127,0,0,2};
            else { error="source must be exact numeric 127.0.0.1 or 127.0.0.2"; return Status::invalid_endpoint; }
        }
        else if(key=="--expect-peer-mac") { MacAddress mac{}; if(!mac_address(value,mac)) { error="expected MAC requires six hexadecimal bytes"; return Status::invalid_mac; } o.expect_peer_mac=mac; }
        else if(key=="--expect-peer-ip") { Ipv4Address ip{}; if(!ipv4_address(value,ip)) { error="expected IP requires canonical numeric unicast IPv4"; return Status::invalid_endpoint; } o.expect_peer_ip=ip; }
        else if(key=="--mac") { if(!mac_address(value,o.mac)) { error="MAC format is six colon-separated hexadecimal bytes"; return Status::invalid_mac; } }
        else if(key=="--nickname") o.nickname=std::string(value);
        else if(key=="--room-family") {
            if(value=="Q") o.room.family=RoomFamily::q; else if(value=="A") o.room.family=RoomFamily::a;
            else { error="room family must be Q or A"; return Status::invalid_room; }
        } else {
            std::uint64_t integer=0; if(!number(value,integer)) { error="invalid unsigned decimal: "+std::string(key); return Status::invalid_argument; }
            if(key=="--pdp-port-offset") { if(integer!=0) { error="only explicitly verified offset zero is supported"; return Status::unsupported_profile; } o.pdp_port_offset=0; }
            else if(key=="--pdp-max-packets") { if(integer>256) return Status::invalid_argument; o.pdp_capture.packets=static_cast<std::size_t>(integer); }
            else if(key=="--pdp-max-bytes") { if(integer>1048576) return Status::invalid_argument; o.pdp_capture.bytes=static_cast<std::size_t>(integer); }
            else if(key=="--pdp-capture-ms") o.pdp_capture.duration_ms=integer;
            else if(key=="--port") { if(!integer || integer>65535) { error="port must be 1..65535"; return Status::invalid_endpoint; } o.server.port=static_cast<std::uint16_t>(integer); }
            else if(key=="--room-index") { if(integer>23) { error="room index must be 0..23"; return Status::invalid_room; } o.room.index=static_cast<std::uint32_t>(integer); }
            else if(key=="--cycles") { if(integer<1 || integer>2) { error="cycles must be 1 or 2"; return Status::invalid_argument; } o.cycles=static_cast<unsigned>(integer); }
            else if(key=="--timeout-ms") o.timeout_ms=integer;
            else if(key=="--observe-ms") o.observe_ms=integer;
            else if(key=="--reconnect-delay-ms") o.reconnect_delay_ms=integer;
            else o.cleanup_ms=integer;
        }
    }
    const auto status=validate(o,error); if(status==Status::ok) out=std::move(o); return status;
}
void help(std::ostream& out) {
    out<<"MHNet standalone PRO diagnostic client (no gameplay/data plane)\n"
       <<"Modes: --help | --dry-run | --execute (explicit socket opt-in)\n"
       <<"--server 127.0.0.1 --port 27312 --mac 02:4D:48:00:00:01\n"
       <<"--source-ip 127.0.0.1|127.0.0.2 (optional; ephemeral port, no fallback)\n"
       <<"--nickname MHNetProbe --room-family Q --room-index 0\n"
       <<"--timeout-ms 5000 --observe-ms 2500 --cleanup-ms 1000 --cycles 1\n"
       <<"--reconnect-delay-ms 0 (0..30000ms; successful cycles only, no retries)\n"
       <<"Shared mode: --require-existing-group --expect-peer-mac MAC --expect-peer-ip IPv4 (all three required)\n"
       <<"Receive-only opt-in: --pdp-receive --pdp-port-offset 0 (confirm installed direct-mode settings first)\n"
       <<"--pdp-max-packets 16 --pdp-max-bytes 65536 --pdp-capture-ms 2000 (<= observe-ms)\n"
       <<"Requires shared mode, explicit source 127.0.0.2 and one cycle; UDP sends/PTP/native delivery remain disabled.\n"
       <<"Shared mode requires positive --observe-ms; expected peer must be active at the final observation.\n"
       <<"timeout: 100..60000ms; observe: 0..30000ms; cleanup: 100..5000ms; cycles: 1 or 2.\n"
       <<"Defaults are proposed experiment values. Actual execution requires authorization for an identified owned local server.\n"
       <<"No DNS, non-loopback destinations, UDP sends, PTP, game synchronization or inferred LOGIN/PING/leave ACKs.\n";
}
namespace {
class Driver {
public:
    Driver(ControlSocket& owner,Runtime& rt,std::ostream& out,const Options& options,CycleResult& result,std::optional<TransportTime> previous_close={},PdpCaptureSyscalls* pdp_calls=nullptr)
        : owner_(owner),rt_(rt),out_(out),options_(options),result_(result),last_now_(rt.now()),previous_close_(previous_close) { if(options.pdp_receive) pdp_.emplace(pdp_calls?*pdp_calls:posix_pdp_capture_syscalls(),out,options.pdp_capture); }
    void fail(Status status,int error=0) {
        if(result_.status==Status::ok) { result_.status=status; result_.error=error; log("failure status="+std::string(status_name(status))+" errno="+std::to_string(error)); }
    }
    bool cycle() {
        if(rt_.cancelled()) { fail(Status::cancelled); return false; }
        const auto attempt=rt_.now();
        if(previous_close_) {
            if(attempt<*previous_close_) { fail(Status::invalid_argument); return false; }
            log("reconnect requested_delay_ms="+std::to_string(options_.reconnect_delay_ms)+" actual_inter_cycle_ms="+std::to_string(attempt-*previous_close_)+" local_close_observed_ms="+std::to_string(*previous_close_)+" connect_attempt_ms="+std::to_string(attempt));
        }
        const auto started=owner_.start(attempt);
        if(started!=Status::pending && started!=Status::ok) { fail(started,owner_.view().error); return false; }
        if(!await("connect",[&] { return owner_.view().phase==ControlSocketPhase::connected; })) return false;
        result_.tcp_connected=true; log("TCP connected (SO_ERROR/peer/local verified) requested_source="+requested_source(options_)+" effective_source="+effective_source(owner_.view()));
        if(!command(ProOperationKind::login) || !await("LOGIN",[&] { return result_.login_sent; })) return false;
        if(!command(ProOperationKind::scan) || !await("SCAN_COMPLETE",[&] { return scan_done_; })) return false;
        SessionSnapshot snapshot; if(!copy(snapshot)) return false;
        for(const auto& row:snapshot.control.scan_results) log("scan group="+group_text(row.wire.group)+" bssid="+hex(row.wire.bssid)+" supported="+(row.supported_room?"true":"false"));
        log("SCAN complete observations="+std::to_string(snapshot.control.scan_results.size())+" (empty is valid)");
        if(options_.require_existing_group) {
            GroupName selected{}; format_room(options_.room,selected); std::size_t matches=0;
            for(const auto& row:snapshot.control.scan_results) if(row.wire.group==selected) { ++matches; scanned_bssid_=row.wire.bssid; }
            if(matches!=1 || !scanned_bssid_ || !is_valid_unicast(*scanned_bssid_)) {
                result_.verification_status=matches==0?Status::not_found:matches>1?Status::identity_conflict:Status::invalid_mac;
                log("existing_group_check failed group="+group_text(selected)+" observations="+std::to_string(matches)+" CONNECT_not_sent=true");
                fail(result_.verification_status); return false;
            }
            log("existing_group_check matched group="+group_text(selected)+" bssid="+hex(*scanned_bssid_)+" scan_connect_race_still_possible=true");
        }
        if(pdp_) {
            const auto opened=pdp_->start({{127,0,0,2},10000},rt_.now()); result_.pdp=pdp_->view();
            if(opened!=Status::ok) { fail(opened,result_.pdp.error); return false; }
        }
        // Legacy mode can still join a valid room absent from scan results.
        if(!command(ProOperationKind::join) || !await("CONNECT_BSSID",[&] { return result_.backend_joined; }))
            return options_.require_existing_group && owner_.health().backend_joined?verification_failed():false;
        if(!copy(snapshot) || !snapshot.health.backend_joined || !snapshot.control.bssid) {
            fail(Status::invalid_state); return options_.require_existing_group?verification_failed():false;
        }
        log("backend joined bssid="+hex(*snapshot.control.bssid)+" game_synchronization_unavailable=true");
        epoch_={snapshot.control.connection,snapshot.health.generation,owner_.view().token.incarnation};
        print_roster("initial",snapshot.roster);
        if(options_.require_existing_group) {
            if(snapshot.control.bssid!=scanned_bssid_) { fail(Status::identity_conflict); return verification_failed(); }
            update_expected(snapshot);
            if(!await("expected remote peer",[&] { return result_.expected_peer_active; })) return verification_failed();
        }
        phase_="heartbeat"; const auto begin=rt_.now();
        if(!await("heartbeat",[&] {
            return rt_.now()-begin>=options_.observe_ms &&
                   (options_.observe_ms<ProControlOptions{}.heartbeat_ms || result_.heartbeats>0);
        },options_.observe_ms+options_.timeout_ms)) return options_.require_existing_group?verification_failed():false;
        // Settle a physically accepted PING receipt before replacing queued heartbeats with leave.
        if(!await("receipt settlement",[&] { return !owner_.view().receipt_pending; })) return options_.require_existing_group?verification_failed():false;
        if((options_.require_existing_group && !tick(false)) || !copy(snapshot)) return options_.require_existing_group?verification_failed():false;
        print_roster("final_before_departure",snapshot.roster);
        if(options_.require_existing_group) {
            update_expected(snapshot);
            if(!result_.expected_peer_active) { fail(Status::not_found); return verification_failed(); }
            if(pdp_ && pdp_->view().accepted==0) { fail(Status::not_found); return verification_failed(); }
            result_.shared_membership_verified=true;
            log("shared_membership_verified=true evidence=MHNet_only PPSSPP_side_observation=unverified game_synchronization_unavailable=true");
        }
        if(!close_pdp("departure")) return verification_failed(true);
        phase_="leave"; // DISCONNECT is also one byte; never count it as an observed PING.
        result_.departure_attempted=true;
        if(!command(ProOperationKind::leave) || !await("leave/close",[&] { return result_.left && owner_.view().phase==ControlSocketPhase::closed; },options_.timeout_ms,true)) {
            result_.departure_status=result_.status; return false;
        }
        close_observed_=rt_.now();
        log("leave sent; actual socket closure confirmed (no leave ACK)"); return true;
    }
    TransportTime close_observed_at() const noexcept { return close_observed_; }
    bool cleanup() {
        phase_="cleanup"; const bool udp_closed=close_pdp("cleanup");
        if(!udp_closed) result_.cleanup_complete=false;
        const auto idle=owner_.view(); const auto health=owner_.health();
        if(idle.phase==ControlSocketPhase::idle && idle.token.descriptor<0 && idle.opened==idle.close_calls && idle.opened==idle.confirmed_closes &&
           !idle.receipt_pending && !idle.input_bytes && !health.requires_control_closure && !health.events && !health.pending_control_events &&
           !health.pending_pdp_results && !health.pending_ptp_results && result_.admitted==0) {
            result_.cleanup_complete=udp_closed; log("cleanup complete; no active descriptor"); return udp_closed;
        }
        const auto closed=owner_.shutdown();
        if(closed!=Status::ok) fail(Status::transport_failure,owner_.view().error);
        const auto begin=rt_.now(); bool reset=false;
        for(unsigned n=0;n<256;++n) {
            drain(true);
            if(owner_.view().phase==ControlSocketPhase::closure_uncertain) break;
            const auto now=rt_.now(); if(now<begin || now-begin>=options_.cleanup_ms) break;
            if(!reset) { const auto status=owner_.reset(); if(status==Status::ok) reset=true; else if(!pressure(status)) { fail(status,owner_.view().error); break; } }
            if(reset) {
                drain(true); const auto h=owner_.health(); const auto v=owner_.view();
                bool tokens=true; for(std::size_t i=0;i<tokens_.size();++i) if(tokens_[i] && outcomes_[i]!=1) tokens=false;
                if(tokens && !h.events && !h.pending_control_events && !h.pending_pdp_results && !h.pending_ptp_results && !h.requires_control_closure &&
                   v.token.descriptor<0 && !v.receipt_pending && !v.input_bytes && v.opened==v.close_calls && v.opened==v.confirmed_closes) {
                    result_.cleanup_complete=udp_closed; log("cleanup complete opened="+std::to_string(v.opened)+" close_calls="+std::to_string(v.close_calls)+" confirmed_closes="+std::to_string(v.confirmed_closes)); return udp_closed;
                }
            }
            const auto waited=rt_.wait(owner_.view(),1);
            if(waited!=Status::ok && waited!=Status::would_block) { fail(waited,rt_.error()); break; }
        }
        fail(Status::transport_failure,owner_.view().error); log("cleanup incomplete; reset/closure attestation unavailable"); return false;
    }
    void diagnostics() {
        std::vector<ControlSocketDiagnostic> entries; const auto status=owner_.diagnostics(entries);
        log("source requested="+requested_source(options_)+" effective="+effective_source(owner_.view()));
        log("owner diagnostics status="+std::string(status_name(status))+" drops="+std::to_string(owner_.view().diagnostic_drops));
        for(const auto& d:entries) out_<<'['<<d.now<<"ms] owner action="<<static_cast<unsigned>(d.action)<<" status="<<status_name(d.status)<<" errno="<<d.error<<" bytes="<<d.bytes<<" incarnation="<<d.token.incarnation<<'\n';
    }
private:
    void log(const std::string& message) { out_<<'['<<rt_.now()<<"ms] "<<message<<'\n'; }
    bool copy(SessionSnapshot& out) {
        return await("snapshot",[&] {
            const auto status=owner_.snapshot(out);
            if(status==Status::ok) return true;
            if(!pressure(status)) fail(status);
            return false;
        });
    }
    std::string association() const {
        const auto health=owner_.health(); const auto view=owner_.view();
        return " generation="+std::to_string(health.generation)+" connection="+std::to_string(view.connection)+" incarnation="+std::to_string(view.token.incarnation)+" verification_generation="+std::to_string(epoch_.generation);
    }
    void print_peer(const char* label,const PeerEntry& peer) {
        log(std::string(label)+" mac="+hex(peer.peer.mac)+" ipv4="+ipv4_text(peer.peer.ipv4)+" nickname=\""+safe_text(peer.peer.nickname)+"\" local="+(peer.local?"true":"false")+" membership="+std::to_string(static_cast<unsigned>(peer.membership))+" peer_generation="+std::to_string(peer.generation)+association());
    }
    void print_roster(const char* label,const PeerSnapshot& roster) {
        log(std::string("roster ")+label+" entries="+std::to_string(roster.peers.size())+" roster_generation="+std::to_string(roster.generation)+association());
        for(const auto& peer:roster.peers) print_peer("peer",peer);
    }
    void update_expected(const SessionSnapshot& state) {
        if(!options_.require_existing_group || !epoch_.generation || phase_=="leave" || phase_=="cleanup") return;
        const bool active=expected_peer_active(options_,state,owner_.view(),epoch_);
        if(active && !result_.expected_peer_observed) {
            result_.expected_peer_observed=true;
            log("expected_remote_peer_observed=true"+association());
        }
        if(result_.expected_peer_active && !active) {
            result_.expected_peer_removed=true; log("expected_peer_transient_loss=true reason="+std::string(state.health.backend_joined?"removed_or_mismatched":"session_invalidated")+association());
        }
        if(active!=result_.expected_peer_active) log("expected_remote_peer_currently_active="+std::string(active?"true":"false")+association());
        result_.expected_peer_active=active;
    }
    bool close_pdp(const char* reason) {
        if(!pdp_) return true;
        const auto status=pdp_->close(reason); result_.pdp=pdp_->view();
        if(status!=Status::ok) fail(status,result_.pdp.error);
        return status==Status::ok;
    }
    bool verification_failed(bool preserve_verification=false) {
        const auto primary=result_.status==Status::ok?Status::not_found:result_.status; const auto error=result_.error;
        if(!preserve_verification) { result_.verification_status=primary; result_.shared_membership_verified=false; }
        SessionSnapshot final;
        if(owner_.snapshot(final)==Status::ok) { update_expected(final); print_roster("final_before_departure_failure",final.roster); }
        log("shared_membership_verified="+std::string(result_.shared_membership_verified?"true":"false")+" primary_failure="+status_name(primary)+" observed_once="+(result_.expected_peer_observed?"true":"false")+" active_at_last_observation="+(result_.expected_peer_active?"true":"false"));
        close_pdp("verification_failure");
        const auto v=owner_.view();
        if(v.phase==ControlSocketPhase::connected && owner_.health().backend_joined && !rt_.cancelled()) {
            // Separate bounded departure outcome from the preserved verification failure.
            result_.departure_attempted=true; result_.status=Status::ok; result_.error=0; phase_="leave";
            const bool left=command(ProOperationKind::leave) && await("best-effort departure",[&] { return result_.left && owner_.view().phase==ControlSocketPhase::closed; },options_.timeout_ms,true);
            result_.departure_status=left?Status::ok:result_.status==Status::ok?Status::transport_failure:result_.status;
        } else result_.departure_status=rt_.cancelled()?Status::cancelled:Status::disconnected;
        log("best_effort_departure attempted="+std::string(result_.departure_attempted?"true":"false")+" status="+status_name(result_.departure_status));
        result_.status=primary; result_.error=error; return false;
    }
    bool command(ProOperationKind kind) {
        ProOperationToken token; Status status=Status::pending;
        const auto success=await("command admission",[&] {
            status=kind==ProOperationKind::login?owner_.login(token):kind==ProOperationKind::scan?owner_.scan(token):kind==ProOperationKind::join?owner_.join(token):owner_.leave(token);
            if(status==Status::ok) return true;
            if(!pressure(status) && status!=Status::would_block) fail(status,owner_.view().error);
            return false;
        });
        if(!success) return false;
        tokens_[static_cast<std::size_t>(kind)]=token; ++result_.admitted;
        log(std::string(kind==ProOperationKind::login?"LOGIN":kind==ProOperationKind::scan?"SCAN":kind==ProOperationKind::join?"CONNECT":"DISCONNECT")+" queued operation="+std::to_string(token.operation)); return true;
    }
    void drain(bool cleaning=false) {
        for(unsigned batch=0;batch<8;++batch) {
            std::vector<SessionEvent> events; const auto status=owner_.poll_events(32,events);
            if(pressure(status)) return;
            if(status!=Status::ok) { fail(status); return; }
            for(const auto& e:events) {
                if(const auto* r=std::get_if<SessionControlResult>(&e.data)) {
                    const auto index=static_cast<std::size_t>(r->original.kind);
                    const auto& token=tokens_[index];
                    if(!token || token->connection!=r->original.token.connection || token->operation!=r->original.token.operation) { fail(Status::stale_operation); continue; }
                    ++outcomes_[index]; ++result_.terminal;
                    log("control outcome kind="+std::to_string(index)+" status="+status_name(r->status)+" original="+status_name(r->original.status)+" errno="+std::to_string(r->original.transport_error));
                    if(r->status!=Status::ok) { if(!cleaning) fail(r->status,r->original.transport_error); continue; }
                    if(r->original.kind==ProOperationKind::login) { result_.login_sent=true; log("LOGIN sent (local write completion; no ACK)"); }
                    if(r->original.kind==ProOperationKind::scan) scan_done_=true;
                    if(r->original.kind==ProOperationKind::join) result_.backend_joined=true;
                    if(r->original.kind==ProOperationKind::leave) result_.left=true;
                } else if(const auto* m=std::get_if<SessionMembershipChange>(&e.data)) {
                    const auto health=owner_.health();
                    if(!health.backend_joined || m->generation!=health.generation || m->roster.generation!=m->generation || !m->roster.membership_active) {
                        log("stale membership observation ignored generation="+std::to_string(m->generation)); continue;
                    }
                    log("peer change mac="+hex(m->peer)+" state="+(m->change==SessionPeerChange::connected?"active":"removed")+" event_generation="+std::to_string(m->generation)+" incarnation="+std::to_string(owner_.view().token.incarnation));
                    const auto& entries=m->change==SessionPeerChange::connected?m->roster.peers:m->roster.retiring;
                    const auto found=std::find_if(entries.begin(),entries.end(),[&](const PeerEntry& p) { return p.peer.mac==m->peer; });
                    // Event history may contain an addition and removal in one socket step.
                    // Record that transient observation without using it as current-state proof.
                    if(options_.require_existing_group && phase_!="leave" && phase_!="cleanup" && found!=entries.end() &&
                       !found->local && found->generation==health.generation &&
                       found->peer.mac==*options_.expect_peer_mac && found->peer.ipv4==*options_.expect_peer_ip) {
                        if(m->change==SessionPeerChange::connected && !result_.expected_peer_observed) {
                            result_.expected_peer_observed=true; log("expected_remote_peer_observed=true source=membership_event"+association());
                        }
                        if(m->change==SessionPeerChange::removed && result_.expected_peer_observed) {
                            result_.expected_peer_removed=true; log("expected_peer_transient_loss=true source=membership_event"+association());
                        }
                    }
                    if(found!=entries.end()) print_peer("changed peer",*found); else log("changed peer identity_details=unavailable");
                    print_roster("membership_update",m->roster);
                }
            }
            if(events.empty()) break;
        }
    }
    bool tick(bool allow_closed) {
        if(rt_.cancelled()) { fail(Status::cancelled); return false; }
        const auto now=rt_.now(); if(now<last_now_) { fail(Status::invalid_argument); return false; } last_now_=now;
        if(owner_.view().token.descriptor>=0) {
            const auto status=owner_.step(owner_.view().token,now);
            if(status!=Status::ok && status!=Status::would_block && !pressure(status)) { if(!(allow_closed && status==Status::disconnected)) fail(status,owner_.view().error); }
        }
        drain();
        std::vector<ControlSocketDiagnostic> diagnostics;
        if(owner_.diagnostics(diagnostics)==Status::ok) {
            const auto total=owner_.view().diagnostic_drops+diagnostics.size(); const auto first=total-diagnostics.size();
            for(std::size_t n=0;n<diagnostics.size();++n) if(first+n>=diagnostic_cursor_) {
                const auto& d=diagnostics[n];
                if(phase_=="heartbeat" && d.action==ControlSocketAction::write && d.status==Status::ok && d.bytes==1) {
                    ++result_.heartbeats; log("heartbeat transmitted bytes=1 (local send; no pong expected)");
                }
            }
            diagnostic_cursor_=total;
        }
        SessionSnapshot state; const auto status=owner_.snapshot(state);
        if(status==Status::ok) {
            update_expected(state);
            if(pdp_ && pdp_->view().descriptor>=0) {
                const auto received=pdp_->step(state,owner_.view(),rt_.now()); result_.pdp=pdp_->view();
                if(received!=Status::ok) fail(received,result_.pdp.error);
            }
            if(state.control.server_responsive && !result_.server_responsive) { result_.server_responsive=true; log("server responsive (valid control response)"); }
            if(state.provisional_membership && !provisional_) { provisional_=true; log("membership provisional; data plane disabled"); }
        } else if(!pressure(status)) fail(status);
        const auto v=owner_.view();
        if(!allow_closed && (v.phase==ControlSocketPhase::closed || v.phase==ControlSocketPhase::closure_uncertain)) fail(v.status==Status::ok?Status::disconnected:v.status,v.error);
        return result_.status==Status::ok;
    }
    template<class Predicate> bool await(const char* label,Predicate predicate,TransportTime timeout=0,bool allow_closed=false) {
        const auto begin=rt_.now(); if(!timeout) timeout=options_.timeout_ms;
        for(unsigned n=0;n<100000;++n) {
            // Commands are admitted before pumping, so their result token is registered before any completion can be drained.
            if(rt_.cancelled()) { fail(Status::cancelled); return false; }
            if(rt_.now()<last_now_) { fail(Status::invalid_argument); return false; }
            if(predicate()) return result_.status==Status::ok;
            if(result_.status!=Status::ok || !tick(allow_closed)) return false;
            if(predicate()) return result_.status==Status::ok;
            const auto now=rt_.now(); if(now<begin || now-begin>=timeout) { log(std::string(label)+" deadline expired"); fail(Status::timeout); return false; }
            const auto waited=rt_.wait(owner_.view(),static_cast<unsigned>(std::min<TransportTime>(20,timeout-(now-begin))));
            if(waited!=Status::ok && waited!=Status::would_block) { fail(waited,rt_.error()); return false; }
        }
        log(std::string(label)+" work budget exhausted"); fail(Status::resource_exhausted); return false;
    }
    ControlSocket& owner_; Runtime& rt_; std::ostream& out_; const Options& options_; CycleResult& result_;
    TransportTime last_now_{}, close_observed_{}; std::optional<TransportTime> previous_close_{};
    std::array<std::optional<ProOperationToken>,4> tokens_{}; std::array<unsigned,4> outcomes_{};
    std::optional<PdpCapture> pdp_{};
    PeerEpoch epoch_{}; std::optional<MacAddress> scanned_bssid_{};
    bool scan_done_{}, provisional_{}; std::string_view phase_{}; std::uint64_t diagnostic_cursor_{};
};
Status reconnect_wait(ControlSocket& owner,Runtime& runtime,std::ostream& out,TransportTime requested) {
    // Cleanup/reset has finished. No descriptor, protocol timer or network I/O is driven here.
    const auto view=owner.view();
    if(view.phase!=ControlSocketPhase::idle || view.token.descriptor>=0 || view.opened!=view.confirmed_closes) return Status::invalid_state;
    const auto begin=runtime.now(); auto previous=begin; auto now=begin; auto status=Status::resource_exhausted;
    out<<'['<<begin<<"ms] reconnect wait requested_ms="<<requested<<" after_successful_cleanup=true\n";
    for(unsigned n=0;n<100000;++n) {
        now=runtime.now();
        if(runtime.cancelled()) { status=Status::cancelled; break; }
        if(now<previous) { status=Status::invalid_argument; break; }
        previous=now;
        if(now-begin>=requested) { status=Status::ok; break; }
        const auto waiting=runtime.wait(view,static_cast<unsigned>(std::min<TransportTime>(20,requested-(now-begin))));
        if(waiting!=Status::ok && waiting!=Status::would_block) { status=waiting; break; }
    }
    now=runtime.now();
    out<<'['<<now<<"ms] reconnect wait status="<<status_name(status)<<" requested_ms="<<requested
       <<" actual_wait_ms="<<(now>=begin?now-begin:0)<<" errno="<<(status==Status::ok||status==Status::cancelled?0:runtime.error())<<'\n';
    return status;
}

}
Result run(const Options& options,Runtime& runtime,ControlSocketSyscalls& calls,std::ostream& out,PdpCaptureSyscalls* pdp_calls) {
    Result result; std::string error;
    const auto valid=validate(options,error);
    if(valid!=Status::ok) { out<<"configuration error status="<<status_name(valid)<<": "<<error<<'\n'; return result; }
    if(options.help) { help(out); result.exit_code=0; return result; }
    effective(options,runtime,out);
    if(options.dry_run) { out<<'['<<runtime.now()<<"ms] dry-run valid; no sockets opened\n"; result.exit_code=0; return result; }
    if(!options.execute) { out<<"execution not enabled: choose --dry-run or explicitly opt in with --execute\n"; return result; }
    std::unique_ptr<ControlSocket> owner;
    try {
        ControlSocketOptions socket_options; socket_options.connect_timeout_ms=options.timeout_ms;
        if(options.source_ip) socket_options.source=TransportEndpoint{*options.source_ip,0};
        const auto status=ControlSocket::create(configuration(options),socket_options,owner,calls);
        if(status!=Status::ok) { out<<"owner creation failed status="<<status_name(status)<<'\n'; result.exit_code=1; return result; }
        result.exit_code=0; std::optional<TransportTime> previous_close{};
        for(unsigned n=0;n<options.cycles;++n) {
            auto& cycle=result.cycles[n]; cycle.peer_verification_requested=options.require_existing_group; out<<'['<<runtime.now()<<"ms] cycle="<<n+1<<'\n';
            Driver driver(*owner,runtime,out,options,cycle,previous_close,pdp_calls); const bool success=driver.cycle();
            if(options.require_existing_group && !success && !cycle.shared_membership_verified && cycle.verification_status==Status::ok) cycle.verification_status=cycle.status;
            const bool cleaned=driver.cleanup();
            if(!success || !cleaned) driver.diagnostics();
            out<<'['<<runtime.now()<<"ms] summary cycle="<<n+1<<" tcp_connected="<<cycle.tcp_connected<<" login_sent="<<cycle.login_sent
               <<" server_responsive="<<cycle.server_responsive<<" backend_joined="<<cycle.backend_joined<<" cleanup_complete="<<cycle.cleanup_complete
               <<" peer_verification_requested="<<cycle.peer_verification_requested<<" expected_remote_observed="<<cycle.expected_peer_observed
               <<" expected_peer_active_at_final_observation="<<cycle.expected_peer_active<<" expected_peer_removed="<<cycle.expected_peer_removed
               <<" shared_membership_verified="<<cycle.shared_membership_verified<<" verification_status="<<status_name(cycle.verification_status)
               <<" departure_attempted="<<cycle.departure_attempted<<" departure_status="<<status_name(cycle.departure_status)<<" game_synchronization_unavailable=true heartbeats="<<cycle.heartbeats<<" terminal="<<cycle.terminal<<'/'<<cycle.admitted
               <<" pdp_packets="<<cycle.pdp.packets<<" pdp_accepted="<<cycle.pdp.accepted<<" pdp_opened="<<cycle.pdp.opened<<" pdp_close_calls="<<cycle.pdp.close_calls<<" pdp_confirmed_closes="<<cycle.pdp.confirmed_closes
               <<" status="<<status_name(cycle.status)<<" errno="<<cycle.error
               <<" requested_source="<<requested_source(options)<<" effective_source="<<effective_source(owner->view())<<'\n';
            if(!success || !cleaned) { result.exit_code=cycle.status==Status::cancelled?130:1; break; }
            ++result.completed_cycles; previous_close=driver.close_observed_at();
            if(n+1<options.cycles && options.reconnect_delay_ms) {
                const auto waited=reconnect_wait(*owner,runtime,out,options.reconnect_delay_ms);
                if(waited!=Status::ok) { result.exit_code=waited==Status::cancelled?130:1; break; }
            }
        }
        result.final_owner=owner->view();
        if(!out) result.exit_code=1;
    } catch(...) {
        if(owner) { owner->shutdown(); result.final_owner=owner->view(); }
        result.exit_code=1; // RAII still owns closure if output/allocation fails.
    }
    return result;
}
int command_line(const std::vector<std::string_view>& args,Runtime& runtime,ControlSocketSyscalls& calls,std::ostream& out) {
    Options options; std::string error; const auto status=parse(args,options,error);
    if(status!=Status::ok) { out<<"configuration error status="<<status_name(status)<<": "<<error<<'\n'; return 2; }
    return run(options,runtime,calls,out).exit_code;
}
} // namespace mhnet::probe

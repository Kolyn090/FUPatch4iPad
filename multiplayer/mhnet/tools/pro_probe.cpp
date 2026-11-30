#include "pro_probe.hpp"
#include "hall_announce.hpp"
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
const char* verdict_name(HallVerdict v) noexcept {
    static constexpr const char* names[]{"not_run","accepted_response","hall_full","no_response","aborted_before_transmission",
        "send_failed","peer_lost","session_invalidated","cancelled","failed","membership_changed"};
    const auto n=static_cast<std::size_t>(v); return n<std::size(names)?names[n]:"unknown_verdict";
}
const char* membership_change_name(HallMembershipChange c) noexcept {
    return c==HallMembershipChange::before_announcement?"before_announcement":c==HallMembershipChange::after_announcement?"after_announcement":"none";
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
    c.experimental_hall=o.hall_announce; // Explicit Stage 4B.6.1 opt-in; codec gate only, never inferred.
    return c; // synthetic_transport_io stays false; ControlSocket owns the data plane (fail-closed unless hall mode).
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
       <<" cycles="<<o.cycles<<" reconnect_delay_ms="<<o.reconnect_delay_ms;
    if(!o.hall_announce) { out<<" data_plane=disabled game_synchronization_unavailable=true\n"; return; }
    out<<" data_plane=pdp_bridge_hall_diagnostic pdp_bind="<<(o.source_ip?ipv4_text(*o.source_ip):"none")<<":10000+20001"
       <<" experimental_hall="<<o.experimental_hall<<" allow_hall_announce_transmission="<<o.allow_hall_transmission
       <<" accept_unverified_zero_hunter_fields="<<o.accept_unverified_hunter_fields<<" hunter_template="<<(o.hunter_template?"local_file":"none")<<" product="<<safe_text(o.product.value_or("none"))
       <<" hall_name=\""<<safe_text(o.hall_name)<<"\" announce_copies="<<o.announce_copies<<" response_ms="<<o.response_ms
       <<" overall_ms="<<o.overall_ms<<" hall_max_datagrams="<<o.hall_max_datagrams
       <<" hall_visibility="<<o.hall_visibility;
    if(o.hall_visibility) out<<" allow_status2_transmission="<<o.allow_status2<<" pose_template=local_file visibility_observe_ms="<<o.visibility_ms
        <<" outbound_allowlist=0x6201x"<<o.announce_copies<<",0x6003x"<<kMaxPresence<<",0x6101_status2x"<<kMaxStatus2<<",0x6404_type15x"<<kMaxStateReplies
        <<",0x6205x1,0x6101_status1x1"<<(o.hall_movement?",0x6402_type10x15":"")<<" max_outbound="<<(o.announce_copies+kMaxPresence+kMaxStatus2+kMaxStateReplies+2+(o.hall_movement?kMaxType10:0U))
        <<" hall_movement="<<o.hall_movement<<" departure_grace_ms="<<kDepartureGraceMs<<" game_synchronization_unavailable=true\n";
    else out<<" outbound_allowlist=0x6201x"<<o.announce_copies<<",0x6205x1 status2_minidata=never departure_grace_ms="<<kDepartureGraceMs<<" game_synchronization_unavailable=true\n";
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
    } else if((o.pdp_port_offset && !o.hall_announce) || o.pdp_capture.packets!=16 || o.pdp_capture.bytes!=65536 || o.pdp_capture.duration_ms!=2000) {
        error="PDP options require --pdp-receive"; return Status::invalid_argument;
    }
    const bool movement_option=o.allow_movement || o.movement_template;
    if(!o.hall_movement && movement_option) { error="movement options require --hall-movement"; return Status::invalid_argument; }
    if(o.hall_movement && !o.hall_visibility) { error="--hall-movement requires --hall-visibility and all of its gates"; return Status::invalid_argument; }
    if(o.hall_movement && (!o.allow_movement || !o.movement_template || o.movement_template->empty())) {
        error="--hall-movement requires explicit --allow-movement-transmission and --movement-template <local file>"; return Status::invalid_argument;
    }
    const bool visibility_option=o.allow_status2 || o.pose_template || o.visibility_ms!=10000;
    if(!o.hall_visibility && visibility_option) { error="visibility options require --hall-visibility"; return Status::invalid_argument; }
    if(o.hall_visibility && !o.hall_announce) { error="--hall-visibility requires --hall-announce and all of its gates"; return Status::invalid_argument; }
    const bool hall_option=o.experimental_hall || o.allow_hall_transmission || o.accept_unverified_hunter_fields || o.product || o.hunter_template ||
        o.hall_name!="MHNet" || o.announce_copies!=2 || o.response_ms!=3000 || o.overall_ms!=30000 || o.hall_max_datagrams!=128;
    if(!o.hall_announce && hall_option) { error="hall diagnostic options require --hall-announce"; return Status::invalid_argument; }
    if(o.hall_announce) {
        if(!shared || o.pdp_receive || o.source_ip!=std::optional<Ipv4Address>{Ipv4Address{127,0,0,2}} || !o.pdp_port_offset || *o.pdp_port_offset!=0 || o.cycles!=1) {
            error="--hall-announce requires shared verification, explicit --source-ip 127.0.0.2 (exact PDP bind), --pdp-port-offset 0, one cycle and no --pdp-receive";
            return Status::invalid_argument;
        }
        if(!o.experimental_hall) { error="--hall-announce requires explicit --experimental-hall"; return Status::invalid_argument; }
        if(!o.allow_hall_transmission) { error="--hall-announce requires explicit --allow-hall-announce-transmission"; return Status::invalid_argument; }
        if(o.hunter_template && o.accept_unverified_hunter_fields) {
            error="choose exactly one of --hunter-template and --accept-unverified-zero-hunter-fields"; return Status::invalid_argument;
        }
        if(!o.hunter_template && !o.accept_unverified_hunter_fields) {
            error="participant record blocker: game-owned minidata 0x00..0x70 needs --hunter-template <local 113-byte file> "
                  "or the explicit --accept-unverified-zero-hunter-fields (see STAGE4B_HALL_DIAGNOSTIC.md)";
            return Status::invalid_argument;
        }
        if(o.hunter_template && o.hunter_template->empty()) { error="--hunter-template requires a path"; return Status::invalid_argument; }
        if(!o.product || *o.product!="ULUS10391") { error="--hall-announce requires explicit --product ULUS10391"; return Status::unsupported_product; }
        if(!valid_hall_name(o.hall_name)) { error="hall name must be 1..8 printable ASCII characters"; return Status::invalid_nickname; }
        if(o.announce_copies<1 || o.announce_copies>kMaxAnnounceCopies || o.response_ms<500 || o.response_ms>10000 ||
           o.overall_ms<1000 || o.overall_ms>60000 || o.overall_ms<=o.observe_ms+o.response_ms || !o.hall_max_datagrams || o.hall_max_datagrams>1024) {
            error="announce copies 1..2, response 500..10000ms, overall 1000..60000ms > observe+response, datagrams 1..1024";
            return Status::invalid_argument;
        }
        if(o.hall_visibility) {
            if(!o.allow_status2) { error="--hall-visibility requires explicit --allow-status2-transmission"; return Status::invalid_argument; }
            if(!o.hunter_template) { error="--hall-visibility requires an explicit --hunter-template (zero hunter fields are not allowed)"; return Status::invalid_argument; }
            if(!o.pose_template || o.pose_template->empty()) { error="--hall-visibility requires --pose-template <local 14-byte file>"; return Status::invalid_argument; }
            if(o.visibility_ms<1000 || o.visibility_ms>10000 || o.overall_ms<=o.observe_ms+o.response_ms+kJoinHoldMs+o.visibility_ms+kDepartureGraceMs) {
                error="visibility observation 1000..10000ms; overall must exceed observe+response+3000+visibility+500ms"; return Status::invalid_argument;
            }
        }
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
        if(key=="--hall-announce") { o.hall_announce=true; continue; }
        if(key=="--experimental-hall") { o.experimental_hall=true; continue; }
        if(key=="--allow-hall-announce-transmission") { o.allow_hall_transmission=true; continue; }
        if(key=="--accept-unverified-zero-hunter-fields") { o.accept_unverified_hunter_fields=true; continue; }
        if(key=="--hall-visibility") { o.hall_visibility=true; continue; }
        if(key=="--allow-status2-transmission") { o.allow_status2=true; continue; }
        if(key=="--hall-movement") { o.hall_movement=true; continue; }
        if(key=="--allow-movement-transmission") { o.allow_movement=true; continue; }
        if(key!="--pdp-port-offset" && key!="--pdp-max-packets" && key!="--pdp-max-bytes" && key!="--pdp-capture-ms" && key!="--expect-peer-mac" && key!="--expect-peer-ip" && key!="--reconnect-delay-ms" && key!="--source-ip" && key!="--server" && key!="--port" && key!="--mac" && key!="--nickname" && key!="--room-family" && key!="--room-index" && key!="--timeout-ms" && key!="--observe-ms" && key!="--cleanup-ms" && key!="--cycles" &&
           key!="--product" && key!="--hall-name" && key!="--announce-copies" && key!="--response-ms" && key!="--overall-ms" && key!="--hall-max-datagrams" && key!="--hunter-template" &&
           key!="--pose-template" && key!="--visibility-observe-ms" && key!="--movement-template") {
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
        else if(key=="--product") o.product=std::string(value);
        else if(key=="--hall-name") o.hall_name=std::string(value);
        else if(key=="--hunter-template") o.hunter_template=std::string(value);
        else if(key=="--pose-template") o.pose_template=std::string(value);
        else if(key=="--movement-template") o.movement_template=std::string(value);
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
            else if(key=="--announce-copies") { if(integer<1 || integer>kMaxAnnounceCopies) { error="announce copies must be 1 or 2"; return Status::invalid_argument; } o.announce_copies=static_cast<unsigned>(integer); }
            else if(key=="--response-ms") o.response_ms=integer;
            else if(key=="--visibility-observe-ms") o.visibility_ms=integer;
            else if(key=="--overall-ms") o.overall_ms=integer;
            else if(key=="--hall-max-datagrams") { if(integer>1024) { error="hall datagram budget must be 1..1024"; return Status::invalid_argument; } o.hall_max_datagrams=static_cast<std::size_t>(integer); }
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
       <<"Active hall diagnostic (Stage 4B.6.1; separately authorized live use only):\n"
       <<"--hall-announce --experimental-hall --allow-hall-announce-transmission\n"
       <<"--hunter-template FILE (local gitignored 113-byte minidata 0x00..0x70) | --accept-unverified-zero-hunter-fields\n"
       <<"--product ULUS10391 --hall-name MHNet --announce-copies 2 --response-ms 3000 --overall-ms 30000 --hall-max-datagrams 128\n"
       <<"Requires shared mode, --source-ip 127.0.0.2, --pdp-port-offset 0 and one cycle. Sends at most 2 x 0x6201 and 1 x 0x6205.\n"
       <<"Visibility (Stage 4B.6.3A): --hall-visibility --allow-status2-transmission --pose-template FILE [--visibility-observe-ms 10000]\n"
       <<"(requires --hunter-template; at most 20 datagrams: 0x6201/0x6003/0x6101/0x6404 type 15/0x6205; 500ms grace before DISCONNECT).\n"
       <<"Movement (Stage 4B.6.4A): --hall-movement --allow-movement-transmission --movement-template FILE\n"
       <<"(requires visibility mode; type 10 every 667ms: observed walk then standing; at most 35 datagrams).\n"
       <<"No DNS, non-loopback destinations, PTP, game synchronization or inferred LOGIN/PING/leave ACKs; UDP sends only in hall mode.\n";
}
namespace {
// Synthetic outbound material built once before any socket opens (construction report).
struct HallMaterial { TransportBytes announce{}, departure{}, hunter{}, pose{}; std::vector<MovementSample> path{}; };
class Driver {
public:
    Driver(ControlSocket& owner,Runtime& rt,std::ostream& out,const Options& options,CycleResult& result,std::optional<TransportTime> previous_close={},PdpCaptureSyscalls* pdp_calls=nullptr,
           Session* data_session=nullptr,PdpSocketIo* data_io=nullptr,const HallMaterial* material=nullptr)
        : owner_(owner),rt_(rt),out_(out),options_(options),result_(result),last_now_(rt.now()),previous_close_(previous_close),
          data_session_(data_session),data_io_(data_io),material_(material) {
        // The announcement (prefix 1, transaction 1) is the first record of the joiner counters.
        sequencer_.sequenced(kPspAnnounceBytes); sequencer_.transaction();
        if(options.pdp_receive) pdp_.emplace(pdp_calls?*pdp_calls:posix_pdp_capture_syscalls(),out,options.pdp_capture);
        encode_unicast(options.mac,local_alias_);
    }
    void fail(Status status,int error=0) {
        if(result_.status==Status::ok) { result_.status=status; result_.error=error; log("failure status="+std::string(status_name(status))+" errno="+std::to_string(error)); }
    }
    bool cycle() {
        if(rt_.cancelled()) { fail(Status::cancelled); return false; }
        const auto attempt=rt_.now(); cycle_start_=attempt;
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
        if(options_.hall_announce) {
            if(!hall_cycle()) return hall_failed();
        } else {
            phase_="heartbeat"; const auto begin=rt_.now();
            if(!await("heartbeat",[&] {
                return rt_.now()-begin>=options_.observe_ms &&
                       (options_.observe_ms<ProControlOptions{}.heartbeat_ms || result_.heartbeats>0);
            },options_.observe_ms+options_.timeout_ms)) return options_.require_existing_group?verification_failed():false;
        }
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
    // ---- Stage 4B.6.1 bounded active hall diagnostic ------------------------------------------
    bool hall_cycle() {
        hall().requested=true; phase_="hall_open";
        if(!data_session_ || !data_io_ || !material_) { fail(Status::invalid_state); return false; }
        PdpBridgeOptions bridge_options; bridge_options.experimental_hall=true;
        bridge_.emplace(*data_session_,*data_io_,bridge_options);
        const auto opened=bridge_->open(); record_bridge();
        if(opened!=Status::ok) {
            log("hall bridge open failed status="+std::string(status_name(opened))+" errno="+std::to_string(hall().sockets.last_error)+" announcement_not_sent=true");
            fail(opened,hall().sockets.last_error); return false;
        }
        hall().bridge_opened=true;
        log("hall bridge open lobby="+ipv4_text(*options_.source_ip)+":10000 gameplay="+ipv4_text(*options_.source_ip)+":20001 experimental_hall=true port_offset=0 direct_pdp=true");
        // Receive-only verification window: membership must stay current; translated traffic is summarized.
        phase_="hall_verify"; const auto begin=rt_.now();
        if(!await("hall pre-announcement verification",[&] {
            if(!hall_current()) return false;
            return rt_.now()-begin>=options_.observe_ms;
        },options_.observe_ms+options_.timeout_ms)) return false;
        // Drain datagrams already buffered so none of them is read after the announcement is sent.
        if(!hall_settle()) return false;
        if(!hall_gate()) return false;
        phase_="hall_announce";
        if(!submit(kHallAnnounceKey)) return false;
        if(!await("announcement local send",[&] { return hall_current() && done(HallOutbound::announce)>=1; })) return false;
        if(!announce_ok_) { hall().verdict=HallVerdict::send_failed; fail(Status::transport_failure); return false; }
        // Response window from the first local send completion. Copy 2 (same bytes, prefix and
        // transaction) is sent only if no verified 0x6202 arrived within the resubmission interval.
        phase_="hall_response";
        if(!await("0x6202 response",[&] {
            if(!hall_current()) return false;
            if(hall().response_verified || hall_full_seen_) return done(HallOutbound::announce)==hall().announce_submitted;
            if(hall().announce_submitted<options_.announce_copies && rt_.now()-first_sent_>=kAnnounceRepeatIntervalMs &&
               done(HallOutbound::announce)==hall().announce_submitted) {
                if(!submit(kHallAnnounceKey)) return false;
            }
            return false;
        },options_.response_ms)) {
            if(result_.status==Status::timeout && !hall_overall_expired_ && !hall_peer_lost_) hall().verdict=HallVerdict::no_response;
            return false;
        }
        if(hall().response_verified && (hall_full_seen_ || late_hall_full_)) { hall().verdict=HallVerdict::failed; log("conflicting 0x6202 statuses from the expected peer"); fail(Status::identity_conflict); return false; }
        if(hall_full_seen_) { hall().verdict=HallVerdict::hall_full; fail(Status::refused); return false; }
        hall().verdict=HallVerdict::accepted_response;
        log("hall verdict=accepted_response latency_ms="+std::to_string(hall().response_latency_ms)+" remote_lobby_status="+std::to_string(hall().remote_lobby_status)+
            " evidence=correlated_unicast_reply causal_proof=false");
        if(options_.hall_visibility && !hall_visibility()) return false;
        hall_depart();
        if(hall().departure_attempted && hall().departure_status!=Status::ok) { fail(hall().departure_status); return false; }
        return true;
    }
    // Failure path: classify, bounded application departure, then the existing close + PRO departure.
    bool hall_failed() {
        auto& h=hall();
        if(h.verdict==HallVerdict::not_run || h.verdict==HallVerdict::accepted_response) {
            if(h.verdict==HallVerdict::accepted_response) {} // Accepted, but a later step failed; keep the verdict.
            else if(result_.status==Status::cancelled) h.verdict=HallVerdict::cancelled;
            else if(!h.transmit_gate_passed) h.verdict=HallVerdict::aborted_before_transmission;
            else if(unexpected_membership_) h.verdict=HallVerdict::membership_changed;
            else if(!announce_ok_) h.verdict=HallVerdict::send_failed;
            else if(hall_peer_lost_) h.verdict=HallVerdict::peer_lost;
            else if(!bridge_ || !bridge_->is_open() || owner_.view().phase!=ControlSocketPhase::connected || !owner_.health().backend_joined) h.verdict=HallVerdict::session_invalidated;
            else h.verdict=HallVerdict::failed;
        }
        if(h.primary==Status::ok) h.primary=result_.status;
        log("hall verdict="+std::string(verdict_name(h.verdict))+" primary_failure="+status_name(h.primary));
        hall_depart();
        return verification_failed();
    }
    // Restriction: exactly one active nonlocal peer in the verification generation, equal to the
    // expected MAC and IPv4, with the scanned group BSSID and current membership generation.
    bool hall_restricted() const { return hall().transmit_gate_passed && !restriction_broken_ && phase_!="leave" && phase_!="cleanup"; }
    HallReport& hall() const { return result_.hall; }
    bool restriction_holds(std::string& reason) {
        ++hall().restriction_checks;
        SessionSnapshot s; const auto status=owner_.snapshot(s);
        if(status!=Status::ok) { reason="snapshot_unavailable"; return false; }
        std::size_t others=0; bool expected=false;
        for(const auto& peer:s.roster.peers) if(!peer.local && peer.membership==PeerMembership::active && peer.generation==epoch_.generation) {
            ++others; if(peer.peer.mac==*options_.expect_peer_mac && peer.peer.ipv4==*options_.expect_peer_ip) expected=true;
        }
        if(!s.health.backend_joined || s.health.generation!=epoch_.generation || s.roster.generation!=epoch_.generation || !s.roster.membership_active) { reason="membership_generation_changed"; return false; }
        if(s.control.bssid!=scanned_bssid_) { reason="group_changed"; return false; }
        if(!expected) { reason=others?"expected_peer_replaced":"expected_peer_missing"; return false; }
        if(others!=1) { reason="unexpected_peer_present active_remote_peers="+std::to_string(others); return false; }
        return true;
    }
    // Broken restriction: cancel every not-yet-completed announcement/departure, record the phase.
    bool hall_enforce() {
        std::string reason; if(restriction_holds(reason)) return true;
        auto& h=hall(); restriction_broken_=true;
        h.membership_change=announce_ok_?HallMembershipChange::after_announcement:HallMembershipChange::before_announcement;
        h.membership_reason=reason;
        if(reason=="expected_peer_missing" && h.transmit_gate_passed) hall_peer_lost_=true;
        unexpected_membership_=reason!="expected_peer_missing" && reason!="membership_generation_changed" && reason!="snapshot_unavailable";
        for(const auto& op:submitted_ops_) if(std::find(completed_ops_.begin(),completed_ops_.end(),op.id)==completed_ops_.end()) {
            if(bridge_->cancel(op)==Status::ok) ++h.cancelled_pending;
        }
        log("hall membership restriction broken reason="+reason+" change="+membership_change_name(h.membership_change)+
            " cancelled_pending="+std::to_string(h.cancelled_pending)+association());
        fail(reason=="expected_peer_missing"?Status::not_found:reason=="membership_generation_changed"?Status::stale_generation:Status::identity_conflict);
        return false;
    }
    bool hall_current() {
        if(restriction_broken_) { if(result_.status==Status::ok) fail(Status::identity_conflict); return false; }
        if(late_hall_full_ && (phase_=="hall_join_hold" || phase_=="hall_status2" || phase_=="hall_visible")) {
            hall().visibility_status=Status::refused;
            log(std::string("hall visibility stopped: hall-full after acceptance (")+(status2_ok_?"after status 2; departure follows":"status 2 never sent; activation aborted")+")");
            fail(Status::refused); return false;
        }
        if(hall_restricted() && !hall_enforce()) return false;
        if(!result_.expected_peer_active) { if(hall().transmit_gate_passed) hall_peer_lost_=true; log("hall expected peer no longer active"); fail(Status::not_found); return false; }
        if(!bridge_ || !bridge_->is_open()) { log("hall bridge not open state="+std::to_string(static_cast<unsigned>(bridge_?bridge_->state():PdpBridgeState::closed))); fail(Status::stale_generation); return false; }
        if(owner_.health().generation!=epoch_.generation) { fail(Status::stale_generation); return false; }
        return true;
    }
    bool hall_settle() {
        for(unsigned n=0;n<16;++n) {
            const auto before=bridge_->stats().received;
            if(!tick(false) || !hall_current()) return false;
            if(bridge_->stats().received==before) return true;
        }
        log("hall receive queue did not settle before transmission"); fail(Status::resource_exhausted); return false;
    }
    bool hall_gate() {
        SessionSnapshot s; if(!copy(s)) return false;
        update_expected(s);
        std::size_t others=0; bool expected=false;
        for(const auto& peer:s.roster.peers) if(!peer.local && peer.membership==PeerMembership::active && peer.generation==epoch_.generation) {
            ++others; if(peer.peer.mac==*options_.expect_peer_mac && peer.peer.ipv4==*options_.expect_peer_ip) expected=true;
        }
        const bool ok=others==1 && expected && result_.expected_peer_active && bridge_->is_open() && s.control.bssid==scanned_bssid_ &&
                      s.health.generation==epoch_.generation && s.roster.generation==epoch_.generation;
        log("hall transmission_gate active_remote_peers="+std::to_string(others)+" expected_present="+(expected?"true":"false")+
            " group_bssid_match="+(s.control.bssid==scanned_bssid_?"true":"false")+" passed="+(ok?"true":"false")+association());
        if(!ok) {
            hall().verdict=HallVerdict::aborted_before_transmission; log("announcement_not_sent=true");
            fail(others>1?Status::identity_conflict:Status::not_found); return false;
        }
        hall().transmit_gate_passed=true; return true;
    }
    // ---- outbound: the only UDP submission point ------------------------------------------
    static std::size_t index(HallOutbound k) { return static_cast<std::size_t>(k); }
    unsigned done(HallOutbound k) const { return done_[index(k)]; }
    unsigned submitted(HallOutbound k) const { return submitted_[index(k)]; }
    unsigned total_submitted() const { unsigned t=0; for(const auto v:submitted_) t+=v; return t; }
    // Allowlist per mode, hard per-kind caps, lifecycle preconditions and the continuous
    // single-peer restriction are all checked here before anything reaches the bridge.
    bool submit_kind(HallOutbound kind,const TransportBytes& bytes,const MacAddress& destination,std::size_t psp_bytes,std::uint32_t prefix,std::uint16_t transaction,unsigned copy) {
        auto& h=hall();
        const auto mode=options_.hall_movement?HallMode::movement:options_.hall_visibility?HallMode::visibility:HallMode::announce;
        bool ready=hall_outbound_permitted(mode,kind) && submitted(kind)<hall_outbound_cap(mode,kind,options_.announce_copies) &&
                   total_submitted()<hall_outbound_total_cap(mode,options_.announce_copies);
        switch(kind) {
        case HallOutbound::announce: ready=ready && h.transmit_gate_passed; break;
        case HallOutbound::presence: case HallOutbound::status2: ready=ready && h.response_verified && !departing_; break;
        case HallOutbound::state_reply: ready=ready && status2_ok_ && !departing_; break;
        case HallOutbound::departure: ready=ready && announce_ok_; break;
        case HallOutbound::status1: ready=ready && announce_ok_ && status2_ok_ && done(HallOutbound::departure)>=1; break;
        case HallOutbound::walk: case HallOutbound::stationary:
            // Type 10 only inside the movement phase: after a successful state exchange, before departure,
            // within the combined cap, never after a movement failure or termination.
            ready=ready && movement_active_ && !movement_failed_ && !departing_ && hall().state_replies_sent>=1 &&
                  submitted(HallOutbound::walk)+submitted(HallOutbound::stationary)<kMaxType10; break;
        default: ready=false;
        }
        if(!ready) { ++h.refused; log(std::string("hall outbound refused kind=")+outbound_name(kind)); fail(Status::refused); return false; }
        if(!bridge_ || !bridge_->is_open() || restriction_broken_ || !hall_enforce()) {
            ++h.refused; log(std::string("hall outbound refused kind=")+outbound_name(kind)+" reason=membership_restriction"); if(result_.status==Status::ok) fail(Status::identity_conflict); return false;
        }
        PdpBridgeSubmit out; const auto status=bridge_->submit_lobby(destination,{bytes.data(),bytes.size()},out);
        if(status!=Status::ok) { log(std::string("hall submit failed kind=")+outbound_name(kind)+" status="+status_name(status)); fail(status); return false; }
        if(out.operations.size()!=1) {
            for(const auto& op:out.operations) bridge_->cancel(op);
            log("hall submit fan-out="+std::to_string(out.operations.size())+" != 1; cancelled"); fail(Status::identity_conflict); return false;
        }
        const auto id=out.operations[0].id; submitted_ops_.push_back(out.operations[0]); op_kind_.emplace_back(id,kind);
        ++submitted_[index(kind)];
        if(kind==HallOutbound::announce) { ++h.announce_submitted; if(h.announce_submitted==1) h.first_operation=id; }
        if(kind==HallOutbound::departure) ++h.departure_submitted;
        if(kind==HallOutbound::status2) ++h.status2_submitted;
        h.final_prefix=sequencer_.next_prefix(); h.final_transaction=sequencer_.next_transaction();
        log(std::string("hall tx accepted kind=")+outbound_name(kind)+" copy="+std::to_string(copy)+" operation="+std::to_string(id)+
            " destination="+(destination==kBroadcastMac?"broadcast":hex(destination))+" sequence="+std::to_string(prefix)+" transaction="+std::to_string(transaction)+
            " native_bytes="+std::to_string(bytes.size())+" psp_bytes="+std::to_string(psp_bytes));
        return true;
    }
    bool submit(std::uint16_t key) {
        if(key==kHallAnnounceKey) return submit_kind(HallOutbound::announce,material_->announce,kBroadcastMac,kPspAnnounceBytes,kAnnounceSequence,kAnnounceTransaction,hall().announce_submitted+1);
        if(key==kHallDepartureKey) {
            TransportBytes b; const auto txn=sequencer_.transaction();
            if(build_hall_departure(txn,b)!=Status::ok) { fail(Status::resource_exhausted); return false; }
            return submit_kind(HallOutbound::departure,b,kBroadcastMac,kPspDepartureBytes,kDepartureSequence,txn,1);
        }
        ++hall().refused; log("hall outbound refused key="+hex16(key)); fail(Status::refused); return false;
    }
    bool submit_presence() {
        TransportBytes b; const auto prefix=sequencer_.sequenced(kPspPresenceBytes); const auto txn=sequencer_.transaction();
        if(build_hall_presence(prefix,txn,b)!=Status::ok) { fail(Status::resource_exhausted); return false; }
        return submit_kind(HallOutbound::presence,b,kBroadcastMac,kPspPresenceBytes,prefix,txn,1);
    }
    bool submit_minidata(HallOutbound kind,std::uint8_t status) {
        TransportBytes b; const auto prefix=sequencer_.sequenced(kPspMinidataRecordBytes); const auto txn=sequencer_.transaction();
        if(build_hall_minidata(options_.mac,material_->hunter,status,prefix,txn,b)!=Status::ok) { fail(Status::invalid_argument); return false; }
        if(kind==HallOutbound::status2 && submitted(HallOutbound::status2)==0) { status2_first_=b; status2_first_prefix_=prefix; status2_first_txn_=txn; }
        return submit_kind(kind,b,kBroadcastMac,kPspMinidataRecordBytes,prefix,txn,1);
    }
    bool submit_movement(HallOutbound kind,std::size_t index) {
        TransportBytes b; const auto txn=sequencer_.transaction();
        if(build_hall_movement(options_.hall_name,material_->path[index],txn,b)!=Status::ok) { fail(Status::invalid_argument); return false; }
        pending_move_index_=index;
        return submit_kind(kind,b,kBroadcastMac,kPspMovementBytes,0,txn,1);
    }
    // Movement schedule: starts kMovementSettleMs after the first successful type-15 reply, only if the
    // whole path fits in the remaining window; one update per 667 ms measured from the actual send
    // (no catch-up bursts after a delayed tick); the next update waits for the previous result.
    bool movement_due(TransportTime now) {
        auto& h=hall();
        if(!options_.hall_movement || movement_failed_ || movement_stopped_ || departing_) return true;
        if(!movement_active_) {
            if(!first_reply_ok_at_) return true;                                  // No state exchange yet.
            if(now<first_reply_ok_at_+kMovementSettleMs) return true;
            const auto elapsed=now-status2_sent_at_, needed=material_->path.size()*kMovementIntervalMs;
            if(elapsed>=options_.visibility_ms || options_.visibility_ms-elapsed<needed) {
                movement_stopped_=true; h.movement_status="not_started_window";
                log("hall movement not started: the "+std::to_string(material_->path.size())+"-sample path ("+std::to_string(needed)+" ms) does not fit the remaining window");
                return true;
            }
            movement_active_=true; h.movement_started=true; h.movement_started_ms=elapsed; next_move_=now;
            log("hall movement start samples="+std::to_string(material_->path.size())+" interval_ms="+std::to_string(kMovementIntervalMs)+" (observed walk; visual result needs operator confirmation)");
        }
        const unsigned outstanding=(submitted(HallOutbound::walk)+submitted(HallOutbound::stationary))-(done(HallOutbound::walk)+done(HallOutbound::stationary));
        if(now<next_move_ || outstanding>0) return true;
        if(now-status2_sent_at_>=options_.visibility_ms) {                       // Window over: no further updates.
            if(submitted(HallOutbound::walk)<material_->path.size() && std::string(h.movement_status)=="not_run") {
                h.movement_status="incomplete_window"; log("hall movement incomplete: the observation window ended before the path finished");
            }
            return true;
        }
        // next_move_ is set when the previous update's successful local send completes (hall_sends),
        // so successful transmissions are at least 667 ms apart even if a send was delayed.
        const std::size_t sent_path=submitted(HallOutbound::walk);
        if(sent_path<material_->path.size()) return submit_movement(HallOutbound::walk,sent_path);
        if(submitted(HallOutbound::walk)+submitted(HallOutbound::stationary)>=kMaxType10) return true;
        return submit_movement(HallOutbound::stationary,material_->path.size()-1);
    }
    // Deadline enforcement before every physical pump: a type-10 update not yet sent when the
    // observation window ends is cancelled (pose not advanced, never retried).
    void expire_movement(TransportTime now) {
        if(!options_.hall_movement || !status2_ok_ || movement_expired_ || now-status2_sent_at_<options_.visibility_ms) return;
        movement_expired_=true; movement_active_=false;
        for(const auto& [id,kind]:op_kind_) {
            if((kind!=HallOutbound::walk && kind!=HallOutbound::stationary) || std::find(completed_ops_.begin(),completed_ops_.end(),id)!=completed_ops_.end()) continue;
            for(const auto& op:submitted_ops_) if(op.id==id) bridge_->cancel(op);
        }
        auto& h=hall();
        if(h.movement_started && h.walk_sent<material_->path.size() && std::string(h.movement_status)=="not_run") h.movement_status="incomplete_window";
    }
    bool submit_state_reply() {
        TransportBytes b; const auto txn=sequencer_.transaction();
        // Latest successfully transmitted movement target (or the spawn template before movement); this
        // is what MHNet last told the game, not the remote game's interpolated position.
        if(build_hall_state_reply(options_.hall_name,*options_.expect_peer_mac,current_pose_,txn,b)!=Status::ok) { fail(Status::invalid_argument); return false; }
        if(movement_pose_advanced_) { ++hall().replies_after_movement; hall().reply_pose="latest_transmitted_target"; }
        return submit_kind(HallOutbound::state_reply,b,*options_.expect_peer_mac,kPspStateReplyBytes,0,txn,1);
    }
    // ---- visibility phase (Stage 4B.6.3A) ------------------------------------------------------
    // Schedules due transmissions; called from every wait predicate of the visibility phase.
    bool visibility_due() {
        const auto now=rt_.now();
        // Monotonic schedules without catch-up: after a delayed tick, resume one interval from now.
        if(now>=next_presence_ && submitted(HallOutbound::presence)<kMaxPresence) {
            next_presence_=now>=next_presence_+kPresenceIntervalMs?now+kPresenceIntervalMs:next_presence_+kPresenceIntervalMs;
            if(!submit_presence()) return false;
        }
        if(status2_ok_) {
            // Copy 2 of the first status-2 record: loss recovery only, skipped once a valid state request arrived.
            if(!status2_copy2_ && !hall().state_requests_valid && now-status2_sent_at_>=kAnnounceRepeatIntervalMs && done(HallOutbound::status2)==submitted(HallOutbound::status2)) {
                status2_copy2_=true;
                if(!submit_kind(HallOutbound::status2,status2_first_,kBroadcastMac,kPspMinidataRecordBytes,status2_first_prefix_,status2_first_txn_,2)) return false;
            }
            if(now>=next_refresh_ && now-status2_sent_at_<options_.visibility_ms && submitted(HallOutbound::status2)<kMaxStatus2) {
                next_refresh_=now>=next_refresh_+kStatusRefreshMs?now+kStatusRefreshMs:next_refresh_+kStatusRefreshMs;
                if(!submit_minidata(HallOutbound::status2,kVisibleLobbyStatus)) return false;
            }
            while(pending_requests_>0) {
                --pending_requests_;
                if(submitted(HallOutbound::state_reply)>=kMaxStateReplies) { ++hall().state_requests_unanswered; continue; }
                if(!submit_state_reply()) return false;
            }
            if(phase_=="hall_visible" && !movement_due(now)) return false;
        }
        return result_.status==Status::ok;
    }
    bool hall_visibility() {
        auto& h=hall(); h.visibility_requested=true; h.visibility_outcome="failed";
        current_pose_=material_->pose;
        if(options_.hall_movement) { h.movement_requested=true; h.path_samples=material_->path.size(); }
        const auto t0=rt_.now(); next_presence_=t0;
        log("hall visibility start join_hold_ms="+std::to_string(kJoinHoldMs)+" presence_interval_ms="+std::to_string(kPresenceIntervalMs)+" observation_ms="+std::to_string(options_.visibility_ms));
        phase_="hall_join_hold";
        if(!await("visibility join hold",[&] { return hall_current() && visibility_due() && rt_.now()-t0>=kJoinHoldMs; },kJoinHoldMs+options_.timeout_ms)) {
            h.visibility_status=result_.status; return false;
        }
        phase_="hall_status2";
        if(!submit_minidata(HallOutbound::status2,kVisibleLobbyStatus) ||
           !await("status-2 local send",[&] { return hall_current() && visibility_due() && done(HallOutbound::status2)>=1; })) { h.visibility_status=result_.status; return false; }
        if(!status2_ok_) { h.visibility_status=Status::transport_failure; log("hall status-2 local send failed"); fail(Status::transport_failure); return false; }
        phase_="hall_visible";
        log("hall status 2 transmitted; observation window open (rendered visibility requires operator confirmation)");
        if(!await("visibility observation",[&] { return hall_current() && visibility_due() && rt_.now()-status2_sent_at_>=options_.visibility_ms; },options_.visibility_ms+options_.timeout_ms)) {
            h.visibility_status=result_.status; return false;
        }
        // Let in-flight visibility sends finish so every result is reported before departure.
        if(!await("visibility send settlement",[&] { return hall_current() && pending_visibility_sends()==0; })) { h.visibility_status=result_.status; return false; }
        h.observation_completed=true; h.observation_ms=rt_.now()-status2_sent_at_;
        // Completion of the window does not imply every transmission succeeded.
        if(options_.hall_movement) {
            h.movement_completed=h.movement_started && h.walk_sent==material_->path.size() && h.type10_failed==0;
            if(h.movement_completed) h.movement_status="completed";
            else if(h.movement_started && std::string(h.movement_status)=="not_run") h.movement_status="incomplete_window";
            else if(!h.movement_started && std::string(h.movement_status)=="not_run") h.movement_status="not_started_no_state_exchange";
            else if(h.movement_started && !h.movement_completed && std::string(h.movement_status)=="not_run") h.movement_status="stopped";
            log(std::string("hall movement status=")+h.movement_status+" trajectory_sent="+std::to_string(h.walk_sent)+" final_standing_repeats="+std::to_string(h.stationary_sent));
        }
        const bool clean=h.presence_failed==0 && h.status2_failed==0 && h.state_reply_failed==0 && h.state_requests_unanswered==0 &&
                         h.state_replies_sent==h.state_requests_valid && (!options_.hall_movement || h.movement_completed);
        h.visibility_outcome=clean?"complete":"partial";
        if(!clean) {
            h.visibility_status=Status::transport_failure;
            log("hall visibility partial: presence_failed="+std::to_string(h.presence_failed)+" status2_failed="+std::to_string(h.status2_failed)+
                " state_reply_failed="+std::to_string(h.state_reply_failed)+" state_requests_unanswered="+std::to_string(h.state_requests_unanswered));
            fail(Status::transport_failure); return false;
        }
        log("hall observation complete observation_ms="+std::to_string(h.observation_ms)+" presence_sent="+std::to_string(h.presence_sent)+" status2_sent="+std::to_string(h.status2_sent)+
            " state_requests_valid="+std::to_string(h.state_requests_valid)+" state_replies_sent="+std::to_string(h.state_replies_sent));
        return true;
    }
    unsigned pending_visibility_sends() const {
        unsigned n=0; for(const auto k:{HallOutbound::presence,HallOutbound::status2,HallOutbound::state_reply,HallOutbound::walk,HallOutbound::stationary}) n+=submitted(k)-done(k); return n;
    }
    // ---- departure: application departure, then a bounded grace interval before PRO DISCONNECT -----
    void hall_depart() {
        auto& h=hall();
        if(h.movement_requested && std::string(h.movement_status)=="not_run")
            h.movement_status=h.movement_started?"stopped":"not_started_no_state_exchange"; // Phase ended early (failure path).
        if(h.departure_attempted) return;
        if(!announce_ok_) { log("hall application departure not required: no announcement was locally transmitted"); return; }
        if(rt_.cancelled()) { h.departure_status=Status::cancelled; log("hall application departure skipped: cancelled (PRO socket closure still removes the peer)"); return; }
        if(unexpected_membership_) {
            h.departure_status=Status::identity_conflict;
            log("hall application departure not sent: membership restriction broken ("+h.membership_reason+"); PRO departure still removes the peer"); return;
        }
        const bool transport=bridge_ && bridge_->is_open() && owner_.health().generation==epoch_.generation;
        if(!transport || !result_.expected_peer_active) {
            h.departure_status=!transport?Status::stale_generation:Status::not_found;
            log("hall application departure not possible status="+std::string(status_name(h.departure_status))+" (transport or peer no longer current)"); return;
        }
        const auto primary=result_.status; const auto error=result_.error; const auto saved=phase_;
        result_.status=Status::ok; result_.error=0; phase_="hall_depart"; h.departure_attempted=true; departing_=true; movement_active_=false;
        // Cancel any not-yet-sent visibility traffic: nothing ordinary follows the departure.
        for(const auto& op:submitted_ops_) if(std::find(completed_ops_.begin(),completed_ops_.end(),op.id)==completed_ops_.end()) bridge_->cancel(op);
        bool done_ok=submit(kHallDepartureKey) && await("application departure local send",[&] { return done(HallOutbound::departure)>=1; });
        // Evidence: 0x6205 is immediately followed by 0x6101 status 1 (VERIFIED 4B.4.8), when status 2 was sent.
        if(done_ok && h.departure_sent && status2_ok_)
            done_ok=submit_minidata(HallOutbound::status1,kAnnounceLobbyStatus) && await("status-1 local send",[&] { return done(HallOutbound::status1)>=1; });
        h.departure_status=done_ok?(h.departure_sent && (!status2_ok_ || h.status1_sent)?Status::ok:Status::transport_failure):(result_.status==Status::ok?Status::transport_failure:result_.status);
        log("hall application departure attempted=true 0x6205_sent="+std::to_string(h.departure_sent)+" status1_sent="+std::to_string(h.status1_sent)+" status="+status_name(h.departure_status));
        // Grace (PROPOSED mitigation for the 4B.6.2 ordering issue, not a confirmed PPSSPP fix): keep
        // control processing, time and bridge pumping running so the game can read the departure
        // before the PRO server removes the peer. No application datagram is sent during it.
        if(h.departure_sent && !rt_.cancelled()) {
            result_.status=Status::ok; result_.error=0; phase_="hall_grace"; const auto begin=rt_.now();
            grace_pump_status_=Status::ok;
            const bool graced=await("departure grace",[&] {
                // A degraded bridge or failed pump is not a healthy grace.
                if(grace_pump_status_!=Status::ok) { fail(grace_pump_status_); return false; }
                if(!bridge_ || !bridge_->is_open()) { fail(Status::stale_generation); return false; }
                return !restriction_broken_ && rt_.now()-begin>=kDepartureGraceMs;
            },kDepartureGraceMs+options_.timeout_ms);
            h.grace_ms=rt_.now()-begin; h.grace_completed=graced; h.grace_status=graced?Status::ok:result_.status;
            log("hall departure grace completed="+std::string(graced?"true":"false")+" grace_ms="+std::to_string(h.grace_ms)+" status="+status_name(h.grace_status)+" (proposed mitigation)");
        }
        result_.status=primary; result_.error=error; phase_=saved;
    }
    void hall_pump() {
        auto& h=hall();
        const auto pumped=bridge_->pump();
        if(pumped!=Status::ok) {
            log("hall bridge pump status="+std::string(status_name(pumped)));
            if(phase_=="hall_grace") grace_pump_status_=pumped; else if(phase_!="hall_depart") fail(pumped);
        }
        hall_sends();
        for(unsigned n=0;n<64;++n) {
            const auto rejected=bridge_->stats().lobby_rejected;
            NativeLobbyDatagram d; const auto status=bridge_->receive_lobby(d);
            if(status==Status::ok) { classify(d); continue; }
            if(bridge_->stats().lobby_rejected!=rejected) { ++h.translation_rejected; log("hall rx rejected status="+std::string(status_name(status))); continue; }
            break;
        }
        if(h.received+h.translation_rejected>options_.hall_max_datagrams && result_.status==Status::ok && phase_!="hall_depart" && phase_!="hall_grace") {
            log("hall receive budget exhausted"); fail(Status::resource_exhausted);
        }
        record_bridge();
    }
    void hall_sends() {
        std::vector<PdpBridgeSend> sends; if(bridge_->drain_sends(sends)!=Status::ok) return;
        for(const auto& r:sends) {
            auto& h=hall(); completed_ops_.push_back(r.operation.id);
            const auto found=std::find_if(op_kind_.begin(),op_kind_.end(),[&](const auto& e) { return e.first==r.operation.id; });
            const bool known=found!=op_kind_.end(); const auto kind=known?found->second:HallOutbound::count;
            if(r.bookkeeping!=Status::ok && h.bookkeeping==Status::ok) h.bookkeeping=r.bookkeeping;
            if(known) ++done_[index(kind)];
            const bool ok=r.status==Status::ok;
            switch(kind) {
            case HallOutbound::announce: if(ok) { ++h.announce_sent; if(!announce_ok_) { announce_ok_=true; first_sent_=rt_.now(); } } else ++h.announce_failed; break;
            case HallOutbound::departure: if(ok) ++h.departure_sent; else ++h.departure_failed; break;
            case HallOutbound::presence: if(ok) ++h.presence_sent; else { ++h.presence_failed; ++h.other_failed; } break;
            case HallOutbound::status2: if(ok) { ++h.status2_sent; if(!status2_ok_) { status2_ok_=true; status2_sent_at_=rt_.now(); next_refresh_=status2_sent_at_+kStatusRefreshMs; } } else { ++h.status2_failed; ++h.other_failed; } break;
            case HallOutbound::state_reply: if(ok) { ++h.state_replies_sent; if(!first_reply_ok_at_) first_reply_ok_at_=rt_.now(); } else { ++h.state_reply_failed; ++h.other_failed; } break;
            case HallOutbound::status1: if(ok) ++h.status1_sent; else { ++h.status1_failed; ++h.other_failed; } break;
            case HallOutbound::walk: case HallOutbound::stationary:
                if(ok) {
                    // Advance the synthetic pose only on a successful local send; the next update is due
                    // one interval after this completion.
                    const auto& sample=material_->path[pending_move_index_];
                    if(kind==HallOutbound::walk) { ++h.walk_sent; if(sample.motion==1) ++h.walking_motion_sent; else ++h.trajectory_standing_sent; }
                    else ++h.stationary_sent;
                    current_pose_=movement_pose(sample); movement_pose_advanced_=true;
                    next_move_=rt_.now()+kMovementIntervalMs;
                } else if(r.status==Status::cancelled && (departing_ || movement_expired_)) {
                    log(std::string("hall movement update cancelled (not sent): ")+(movement_expired_?"observation deadline":"departure"));
                } else {
                    ++h.type10_failed; ++h.other_failed; movement_failed_=true; h.movement_status="send_failed";
                    log("hall movement send failed; no further type-10 updates, pose not advanced");
                    if(result_.status==Status::ok && !departing_) fail(Status::transport_failure);
                }
                break;
            default: break;
            }
            log(std::string("hall tx result kind=")+(known?outbound_name(kind):"unknown")+" operation="+std::to_string(r.operation.id)+
                " remote="+ipv4_text(r.remote.ipv4)+":"+std::to_string(r.remote.port)+" local_send="+status_name(r.status)+" errno="+std::to_string(r.error)+
                " bookkeeping="+status_name(r.bookkeeping)+" (local UDP completion only)");
        }
    }
    void classify(const NativeLobbyDatagram& d) {
        auto& h=hall(); ++h.received; NativeLobbyView v;
        const bool after=announce_ok_;
        if(inspect_native_lobby(d.bytes,v)!=Status::ok) { ++h.malformed; log("hall rx malformed bytes="+std::to_string(d.bytes.size())); return; }
        // Summary only: no descriptor, minidata or payload bytes are printed.
        log("hall rx key="+hex16(v.key)+(v.message?" type="+std::to_string(v.x_type):std::string())+" bytes="+std::to_string(v.size)+" source="+hex(d.source)+
            " status="+hex16(v.status)+" generation="+std::to_string(d.generation)+" phase="+(after?"after_announcement":"before_announcement"));
        if(v.key==kHallMessageKey && v.message && v.x_type==kStateRequestType) { state_request(d,v); return; }
        if(v.key!=kHallReplyKey) { ++h.unrelated; return; }
        if(d.generation!=epoch_.generation) { ++h.stale; return; }
        if(d.source!=*options_.expect_peer_mac) { ++h.wrong_sender; return; }
        if(v.destination!=local_alias_) { ++h.wrong_recipient; return; }
        if(!v.participant || !v.descriptor_terminated || v.lobby_status>5 || (v.status!=0 && v.status!=kHallFullStatus)) { ++h.malformed; return; }
        if(!after) { ++h.pre_announcement; log("hall 0x6202 before announcement transmission; not counted as a response"); return; }
        ++h.replies;
        if(v.status==kHallFullStatus) {
            ++h.hall_full_replies;
            if(h.response_verified) {
                // A hall-full after an accepted reply is a conflicting response, never ignored: it aborts
                // activation (before status 2) or stops visibility traffic (after status 2).
                ++h.late_hall_full_replies; late_hall_full_=true;
                log("hall 0x6202 status=0x8072 after an accepted response (conflicting; phase="+std::string(phase_)+")");
            } else { hall_full_seen_=true; log("hall 0x6202 status=0x8072 (hall full)"); }
            return;
        }
        if(!h.response_verified) {
            h.response_verified=true; h.response_latency_ms=rt_.now()-first_sent_; h.remote_lobby_status=v.lobby_status;
            log("hall 0x6202 verified sender=expected recipient=local status=0 latency_ms="+std::to_string(h.response_latency_ms)+" transaction_correlation=not_required");
        }
    }
    // Type-14 state request (0x6402 broadcast, nested broadcast) from the expected peer.
    void state_request(const NativeLobbyDatagram& d,const NativeLobbyView& v) {
        auto& h=hall();
        const bool valid=d.generation==epoch_.generation && d.source==*options_.expect_peer_mac && v.destination==kBroadcastAlias && v.x_destination==kBroadcastAlias;
        if(!valid) { ++h.state_requests_invalid; log("hall type-14 request rejected (sender/recipient/generation)"); return; }
        if(!options_.hall_visibility || !status2_ok_) { ++h.state_requests_early; log("hall type-14 request before status 2; not answered"); return; }
        if(departing_) { ++h.state_requests_late; log("hall type-14 request during departure; not answered"); return; }
        ++h.state_requests_valid; ++pending_requests_;
        if(!h.initialization_evidence) {
            h.initialization_evidence=true;
            log("hall type-14 request after status 2 (supporting evidence of game-side participant initialization; not proof of rendering)");
        }
    }
    bool close_bridge(const char* reason) {
        auto& h=hall();
        if(bridge_->state()==PdpBridgeState::closed) { hall_sends(); record_bridge(); return true; }
        const auto status=bridge_->close(); if(h.bridge_close==Status::ok) h.bridge_close=status;
        hall_sends(); record_bridge();
        log(std::string("hall bridge close reason=")+reason+" status="+status_name(status)+" state="+std::to_string(static_cast<unsigned>(h.bridge_state))+
            " opened="+std::to_string(h.sockets.opened)+" close_calls="+std::to_string(h.sockets.close_calls)+" confirmed_closes="+std::to_string(h.sockets.confirmed_closes)+
            " uncertain_closes="+std::to_string(h.sockets.uncertain_closes)+" live="+std::to_string(h.sockets.live)+
            (h.bridge_state==PdpBridgeState::closure_uncertain?" physical_closure=unconfirmed":""));
        if(status!=Status::ok) { fail(Status::transport_failure,h.sockets.last_error); return false; }
        return true;
    }
    void record_bridge() { auto& h=hall(); h.sockets=data_io_->stats(); h.bridge=bridge_->stats(); h.bridge_state=bridge_->state(); }
    static std::string hex16(std::uint16_t v) { std::ostringstream o; o<<"0x"<<std::hex<<std::setw(4)<<std::setfill('0')<<v; return o.str(); }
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
        if(bridge_) return close_bridge(reason);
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
            if(status!=Status::ok && status!=Status::would_block && !pressure(status)) {
                // After DISCONNECT the owner's terminal step reports the Session's most recent diagnostic
                // failure (for example an earlier consumed lobby rejection). During leave that is not a
                // departure failure: the leave outcome and confirmed closure decide.
                const bool leave_closure=allow_closed && phase_=="leave" && owner_.view().phase==ControlSocketPhase::closed;
                if(leave_closure && status!=Status::disconnected) log("leave closure step status="+std::string(status_name(status))+" (last session diagnostic; not a departure failure)");
                else if(!(allow_closed && status==Status::disconnected)) fail(status,owner_.view().error);
            }
        }
        drain();
        // Tick contract: control step (includes Session::advance_time) -> bridge pump -> drain/receive.
        // Revalidate the one-expected-peer restriction after control processing and before any
        // queued physical send is pumped; a broken restriction cancels pending sends first.
        if(bridge_ && bridge_->is_open() && hall_restricted()) hall_enforce();
        if(bridge_ && bridge_->is_open()) expire_movement(now);
        if(bridge_ && bridge_->is_open()) hall_pump();
        if(options_.hall_announce && phase_!="hall_depart" && phase_!="hall_grace" && phase_!="leave" && phase_!="cleanup" && now-cycle_start_>=options_.overall_ms && result_.status==Status::ok) {
            hall_overall_expired_=true; log("hall overall deadline expired overall_ms="+std::to_string(options_.overall_ms)); fail(Status::timeout);
        }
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
    Session* data_session_{}; PdpSocketIo* data_io_{}; const HallMaterial* material_{};
    HallSequencer sequencer_{}; std::array<unsigned,static_cast<std::size_t>(HallOutbound::count)> submitted_{}, done_{};
    std::vector<std::pair<std::uint64_t,HallOutbound>> op_kind_{};
    TransportBytes status2_first_{}; std::uint32_t status2_first_prefix_{}; std::uint16_t status2_first_txn_{};
    TransportTime next_presence_{}, next_refresh_{}, status2_sent_at_{}; std::size_t pending_requests_{};
    bool status2_ok_{}, status2_copy2_{}, departing_{}, late_hall_full_{}; Status grace_pump_status_{Status::ok};
    TransportBytes current_pose_{}; std::size_t pending_move_index_{}; TransportTime next_move_{}, first_reply_ok_at_{};
    bool movement_active_{}, movement_failed_{}, movement_stopped_{}, movement_pose_advanced_{}, movement_expired_{};
    std::optional<PdpBridge> bridge_{}; NativePeerAlias local_alias_{};
    std::vector<std::uint64_t> completed_ops_{}; std::vector<TransportOperation> submitted_ops_{};
    TransportTime cycle_start_{}, first_sent_{};
    bool announce_ok_{}, hall_full_seen_{}, hall_peer_lost_{}, hall_overall_expired_{}, restriction_broken_{}, unexpected_membership_{};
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
namespace {
// Offline construction report (no sockets): both outbound records through the real codec.
bool construct_hall(const Options& o,Runtime& runtime,std::ostream& out,HallMaterial& material,HallReport& report) {
    report.requested=true;
    auto& announce=material.announce; auto& departure=material.departure; auto& hunter=material.hunter;
    Status status=Status::ok;
    if(o.hunter_template) {
        HunterTemplateSummary summary; std::string error;
        status=load_hunter_template(*o.hunter_template,hunter,summary,error);
        if(status!=Status::ok) { out<<'['<<runtime.now()<<"ms] hunter template rejected status="<<status_name(status)<<": "<<error<<'\n'; return false; }
        report.hunter_template=true; report.template_nonzero=summary.nonzero; report.template_empty_armor_slots=summary.empty_armor_slots;
    }
    status=build_hall_announcement(o.mac,o.hall_name,announce,o.hunter_template?&hunter:nullptr);
    if(status==Status::ok) status=build_hall_departure(departure);
    if(status!=Status::ok) { out<<'['<<runtime.now()<<"ms] hall construction failed status="<<status_name(status)<<'\n'; return false; }
    const PeerConfig local{o.mac,*o.source_ip,o.nickname}, remote{*o.expect_peer_mac,*o.expect_peer_ip,"Expected"};
    const auto a=verify_hall_construction(local,remote,announce,kPspAnnounceBytes), d=verify_hall_construction(local,remote,departure,kPspDepartureBytes);
    report.native_bytes=a.native_bytes; report.psp_bytes=a.psp_bytes; report.round_trip=a.round_trip && d.round_trip;
    report.departure_native_bytes=d.native_bytes; report.departure_psp_bytes=d.psp_bytes;
    report.construction_verified=a.status==Status::ok && d.status==Status::ok && a.round_trip && d.round_trip;
    out<<'['<<runtime.now()<<"ms] hall construction key=0x6201 native_bytes="<<a.native_bytes<<" psp_bytes="<<a.psp_bytes<<" codec="<<status_name(a.status)
       <<" round_trip="<<a.round_trip<<" sequence="<<kAnnounceSequence<<" transaction="<<kAnnounceTransaction<<" repeat="<<unsigned{kAnnounceRepeat}
       <<" destination=broadcast descriptor=\""<<safe_text(o.hall_name)<<"\"(utf16le,nul) lobby_status="<<unsigned{kAnnounceLobbyStatus}
       <<" flag=0 seat=0 save_id=mac[3..5]+zero game_fields_0x00_0x70=";
    if(report.hunter_template) out<<"template(bytes=113,nonzero="<<report.template_nonzero<<",empty_armor_slots="<<report.template_empty_armor_slots<<"/5)\n";
    else out<<"zero(unverified,acknowledged)\n";
    out<<'['<<runtime.now()<<"ms] hall construction key=0x6205 native_bytes="<<d.native_bytes<<" psp_bytes="<<d.psp_bytes<<" codec="<<status_name(d.status)
       <<" round_trip="<<d.round_trip<<" sequence="<<kDepartureSequence<<" transaction="<<kDepartureTransaction<<" repeat="<<unsigned{kDepartureRepeat}<<" destination=broadcast\n";
    if(!report.construction_verified || !o.hall_visibility) return report.construction_verified;
    // Visibility records: pose template plus sample instances through the real codec (offline).
    std::string error; status=load_pose_template(*o.pose_template,material.pose,error);
    if(status!=Status::ok) { out<<'['<<runtime.now()<<"ms] pose template rejected status="<<status_name(status)<<": "<<error<<'\n'; return false; }
    TransportBytes presence, status2, status1, reply;
    bool ok=build_hall_presence(207,2,presence)==Status::ok && build_hall_minidata(o.mac,hunter,kVisibleLobbyStatus,231,3,status2)==Status::ok &&
            build_hall_minidata(o.mac,hunter,kAnnounceLobbyStatus,417,5,status1)==Status::ok && build_hall_state_reply(o.hall_name,*o.expect_peer_mac,material.pose,4,reply)==Status::ok;
    const struct { const char* name; const TransportBytes* bytes; std::size_t psp; } checks[]{
        {"0x6003",&presence,kPspPresenceBytes},{"0x6101_status2",&status2,kPspMinidataRecordBytes},{"0x6101_status1",&status1,kPspMinidataRecordBytes},{"0x6404_type15",&reply,kPspStateReplyBytes}};
    for(const auto& c:checks) {
        const auto r=ok?verify_hall_construction(local,remote,*c.bytes,c.psp):HallConstruction{Status::invalid_argument};
        ok=ok && r.status==Status::ok && r.round_trip;
        out<<'['<<runtime.now()<<"ms] hall construction key="<<c.name<<" native_bytes="<<r.native_bytes<<" psp_bytes="<<r.psp_bytes<<" codec="<<status_name(r.status)<<" round_trip="<<r.round_trip<<'\n';
    }
    out<<'['<<runtime.now()<<"ms] hall pose template bytes=14 finite=1 (type-15 payload 0x0..0xD; values not printed)\n";
    if(ok && o.hall_movement) {
        status=load_movement_template(*o.movement_template,material.pose,material.path,error);
        if(status!=Status::ok) { out<<'['<<runtime.now()<<"ms] movement template rejected status="<<status_name(status)<<": "<<error<<'\n'; return false; }
        bool all=true; std::size_t walking=0;
        for(std::size_t n=0;n<material.path.size();++n) {
            TransportBytes move; if(material.path[n].motion==1) ++walking;
            const auto r=build_hall_movement(o.hall_name,material.path[n],static_cast<std::uint16_t>(6+n),move)==Status::ok?verify_hall_construction(local,remote,move,kPspMovementBytes):HallConstruction{Status::invalid_argument};
            all=all && r.status==Status::ok && r.round_trip;
        }
        const auto needed=material.path.size()*kMovementIntervalMs;
        out<<'['<<runtime.now()<<"ms] hall movement template samples="<<material.path.size()<<" walking="<<walking<<" standing="<<material.path.size()-walking
           <<" path_ms="<<needed<<" key=0x6402_type10 native_bytes="<<kNativeMovementBytes<<" psp_bytes="<<kPspMovementBytes<<" codec_round_trip="<<all
           <<" fits_window="<<(kMovementSettleMs+needed<o.visibility_ms)<<" (values not printed)\n";
        ok=all;
    }
    report.construction_verified=ok; return ok;
}
void hall_report(std::ostream& out,TransportTime now,const Options& o,const CycleResult& c) {
    const auto& h=c.hall; const auto p=[&](const char* item) -> std::ostream& { return out<<'['<<now<<"ms] hall_report."<<item<<' '; };
    p("01_configuration")<<"verified=true opt_ins=execute,hall_announce,experimental_hall,allow_hall_announce_transmission,"<<(o.hunter_template?"hunter_template":"accept_unverified_zero_hunter_fields")<<" product="<<safe_text(o.product.value_or(""))<<" port_offset=0\n";
    p("02_pro")<<"tcp_connected="<<c.tcp_connected<<" backend_joined="<<c.backend_joined<<" existing_group_required=true\n";
    p("03_expected_peer")<<"observed="<<c.expected_peer_observed<<" active_at_last_observation="<<c.expected_peer_active<<" removed="<<c.expected_peer_removed<<" transmission_gate="<<h.transmit_gate_passed
        <<" restriction_checks="<<h.restriction_checks<<" membership_change="<<membership_change_name(h.membership_change)
        <<" reason="<<(h.membership_reason.empty()?"none":safe_text(h.membership_reason))<<" cancelled_pending="<<h.cancelled_pending<<'\n';
    p("04_announcement")<<"constructed_and_codec_verified="<<h.construction_verified<<" round_trip="<<h.round_trip<<" game_fields="<<(h.hunter_template?"local_template":"zero_unverified_acknowledged")
        <<" template_empty_armor_slots="<<h.template_empty_armor_slots<<"\n";
    p("05_lengths")<<"announce_native="<<h.native_bytes<<" announce_psp="<<h.psp_bytes<<" departure_native="<<h.departure_native_bytes<<" departure_psp="<<h.departure_psp_bytes<<'\n';
    p("06_physical_send")<<"announce_submitted="<<h.announce_submitted<<" announce_local_sent="<<h.announce_sent<<" announce_failed="<<h.announce_failed
        <<" first_operation="<<h.first_operation<<" refused="<<h.refused<<" bookkeeping="<<status_name(h.bookkeeping)<<" (local transmission only; not remote receipt)\n";
    p("07_received")<<"translated="<<h.received<<" unrelated="<<h.unrelated<<" pre_announcement="<<h.pre_announcement<<" wrong_sender="<<h.wrong_sender
        <<" wrong_recipient="<<h.wrong_recipient<<" stale="<<h.stale<<" malformed="<<h.malformed<<" translation_rejected="<<h.translation_rejected
        <<" bridge_rejected_source="<<h.bridge.rejected_source<<" gameplay_dropped="<<h.bridge.gameplay_dropped<<'\n';
    p("08_response")<<"verified_0x6202="<<h.response_verified<<" replies="<<h.replies<<" hall_full_replies="<<h.hall_full_replies
        <<" latency_ms="<<h.response_latency_ms<<" remote_lobby_status="<<unsigned{h.remote_lobby_status}<<" primary="<<status_name(h.primary)<<'\n';
    p("09_application_departure")<<"attempted="<<h.departure_attempted<<" local_sent="<<h.departure_sent<<" status="<<status_name(h.departure_status)<<'\n';
    p("10_pro_departure")<<"attempted="<<c.departure_attempted<<" left="<<c.left<<" status="<<status_name(c.departure_status)<<'\n';
    p("11_resources")<<"udp_opened="<<h.sockets.opened<<" udp_close_calls="<<h.sockets.close_calls<<" udp_confirmed="<<h.sockets.confirmed_closes
        <<" udp_uncertain="<<h.sockets.uncertain_closes<<" udp_live="<<h.sockets.live<<" bridge_state="<<static_cast<unsigned>(h.bridge_state)<<" cleanup_complete="<<c.cleanup_complete<<'\n';
    p("12_verdict")<<"verdict="<<verdict_name(h.verdict)<<" remote_acceptance="<<(h.verdict==HallVerdict::accepted_response?"strong_evidence_not_causal_proof":"not_established")
        <<" outbound_total="<<h.announce_sent+h.departure_sent+h.presence_sent+h.status2_sent+h.state_replies_sent+h.status1_sent<<" status2_minidata_sent="<<h.status2_sent<<'\n';
    if(o.hall_visibility) {
        p("13_visibility")<<"accepted_0x6202="<<h.response_verified<<" status2_sent="<<h.status2_sent<<" presence_sent="<<h.presence_sent
            <<" state_requests_valid="<<h.state_requests_valid<<" early="<<h.state_requests_early<<" late="<<h.state_requests_late<<" invalid="<<h.state_requests_invalid
            <<" unanswered="<<h.state_requests_unanswered<<" state_replies_sent="<<h.state_replies_sent<<" initialization_evidence="<<h.initialization_evidence
            <<" observation_completed="<<h.observation_completed<<" observation_ms="<<h.observation_ms<<" status1_sent="<<h.status1_sent<<" other_failed="<<h.other_failed
            <<" presence_failed="<<h.presence_failed<<" status2_failed="<<h.status2_failed<<" state_reply_failed="<<h.state_reply_failed<<" status1_failed="<<h.status1_failed
            <<" late_hall_full="<<h.late_hall_full_replies<<" outcome="<<h.visibility_outcome
            <<" status="<<status_name(h.visibility_status)<<" rendered_visibility=operator_confirmation_required\n";
    }
    if(o.hall_movement) {
        p("15_movement")<<"status="<<h.movement_status<<" path_samples="<<h.path_samples<<" started="<<h.movement_started<<" started_ms_after_status2="<<h.movement_started_ms
            <<" trajectory_sent="<<h.walk_sent<<"/"<<h.path_samples<<" walking_updates="<<h.walking_motion_sent<<" trajectory_standing_updates="<<h.trajectory_standing_sent
            <<" final_standing_repeats="<<h.stationary_sent<<" type10_total="<<h.walk_sent+h.stationary_sent<<" type10_failed="<<h.type10_failed<<" completed="<<h.movement_completed
            <<" replies_after_movement="<<h.replies_after_movement<<" reply_pose="<<h.reply_pose<<" visual_movement=operator_confirmation_required\n";
    }
    p("14_departure_grace")<<"completed="<<h.grace_completed<<" grace_ms="<<h.grace_ms<<" status="<<status_name(h.grace_status)<<" final_prefix="<<h.final_prefix<<" final_transaction="<<h.final_transaction<<" proposed_mitigation=true\n";
}
}
Result run(const Options& options,Runtime& runtime,ControlSocketSyscalls& calls,std::ostream& out,PdpCaptureSyscalls* pdp_calls,PdpSocketSyscalls* bridge_calls) {
    Result result; std::string error;
    const auto valid=validate(options,error);
    if(valid!=Status::ok) { out<<"configuration error status="<<status_name(valid)<<": "<<error<<'\n'; return result; }
    if(options.help) { help(out); result.exit_code=0; return result; }
    effective(options,runtime,out);
    HallMaterial material; HallReport construction;
    if(options.hall_announce && !construct_hall(options,runtime,out,material,construction)) { result.exit_code=1; return result; }
    if(options.dry_run) { out<<'['<<runtime.now()<<"ms] dry-run valid; no sockets opened\n"; result.exit_code=0; return result; }
    if(!options.execute) { out<<"execution not enabled: choose --dry-run or explicitly opt in with --execute\n"; return result; }
    // Declared before the owner: the Session (inside the owner) borrows it and must not outlive it.
    std::optional<PdpSocketIo> data_io;
    std::unique_ptr<ControlSocket> owner;
    try {
        ControlSocketOptions socket_options; socket_options.connect_timeout_ms=options.timeout_ms;
        if(options.source_ip) socket_options.source=TransportEndpoint{*options.source_ip,0};
        Status status;
        if(options.hall_announce) {
            data_io.emplace(bridge_calls?*bridge_calls:posix_pdp_socket_syscalls());
            status=ControlSocket::create(configuration(options),socket_options,owner,calls,*data_io);
        } else status=ControlSocket::create(configuration(options),socket_options,owner,calls);
        if(status!=Status::ok) { out<<"owner creation failed status="<<status_name(status)<<'\n'; result.exit_code=1; return result; }
        result.exit_code=0; std::optional<TransportTime> previous_close{};
        for(unsigned n=0;n<options.cycles;++n) {
            auto& cycle=result.cycles[n]; cycle.peer_verification_requested=options.require_existing_group; out<<'['<<runtime.now()<<"ms] cycle="<<n+1<<'\n';
            if(options.hall_announce) cycle.hall=construction;
            Driver driver(*owner,runtime,out,options,cycle,previous_close,pdp_calls,owner->data_plane_session(),data_io?&*data_io:nullptr,&material);
            const bool success=driver.cycle();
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
            if(options.hall_announce) hall_report(out,runtime.now(),options,cycle);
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

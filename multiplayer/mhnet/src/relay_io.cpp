#include "mhnet/relay_io.hpp"
#include "mhnet/identity.hpp"
#include "mhnet/native_adapter.hpp"

#include <algorithm>
#include <cerrno>

namespace mhnet {
namespace {
constexpr std::size_t kMaxPdpDatagram = 8192;     // MHNet's datagram ceiling (PdpTransport).
bool retry(int error) noexcept { return error == EAGAIN || error == EWOULDBLOCK || error == EINTR; }
bool unicast(const MacAddress& mac) noexcept { return mac != MacAddress{} && mac != kBroadcastMac && (mac[0] & 1U) == 0; }
TransportWriteResult blocked() noexcept { return {TransportWriteDisposition::would_block, 0, 0}; }
} // namespace

const char* relay_path_name(RelayPath p) noexcept {
    switch (p) {
    case RelayPath::idle: return "idle";
    case RelayPath::up: return "up";
    case RelayPath::lost: return "lost";
    }
    return "unknown";
}

Status validate_relay_io_options(const RelayIoOptions& o) noexcept {
    if (o.server.port == 0 || o.server.ipv4 == Ipv4Address{} || !unicast(o.mac)) return Status::invalid_argument;
    if (o.pdp_out_bytes < relay::kPdpHeaderSize + kMaxPdpDatagram || o.pdp_out_bytes > (1U << 20) ||
        o.pdp_in_frames == 0 || o.pdp_in_frames > 256 ||
        o.ptp_out_bytes < relay::kPtpBlockHeaderSize + 8192 || o.ptp_out_bytes > (1U << 20) ||
        o.ptp_in_bytes == 0 || o.ptp_in_bytes > 65536 || o.notices == 0 || o.notices > 64 ||
        o.accept_backlog == 0 || o.accept_backlog > 16 || o.connect_timeout_ms == 0 ||
        o.reopen_min_ms == 0 || o.reopen_max_ms < o.reopen_min_ms) return Status::invalid_argument;
    if (o.pdp_policy != PdpSendPolicy::legacy && o.pdp_policy != PdpSendPolicy::blocked && o.pdp_policy != PdpSendPolicy::native_permit)
        return Status::invalid_argument;
    return Status::ok;
}

RelayIo::RelayIo(const RelayIoOptions& o, PtpSocketSyscalls& calls) noexcept : options_(o), calls_(calls) {
    for (const auto b : o.mac) port_seed_ = port_seed_ * 131U + b;
}
RelayIo::~RelayIo() { for (auto& r : resources_) if (r) close(r->id); }

RelayIo::Resource* RelayIo::find(SimResource id) noexcept {
    for (auto& r : resources_) if (r && r->id == id) return &*r;
    return nullptr;
}
const RelayIo::Resource* RelayIo::find(SimResource id) const noexcept {
    for (const auto& r : resources_) if (r && r->id == id) return &*r;
    return nullptr;
}
RelayIo::Resource* RelayIo::datagram(std::uint16_t port) noexcept {
    for (auto& r : resources_) if (r && r->kind == Kind::datagram && r->bound && r->port == port) return &*r;
    return nullptr;
}
const RelayIo::Resource* RelayIo::datagram(std::uint16_t port) const noexcept {
    for (const auto& r : resources_) if (r && r->kind == Kind::datagram && r->bound && r->port == port) return &*r;
    return nullptr;
}

// ------------------------------------------------------------------ links
bool RelayIo::open_link(Link& link, const relay::Init& init) noexcept {
    close_link(link);
    relay::InitBytes bytes{};
    if (relay::encode_init(init, bytes) != relay::CodecStatus::ok) { link.state = LinkState::closed; link.error = EINVAL; return false; }
    const auto fail = [&](int error) { link.state = LinkState::closed; link.error = error; relay_.last_error = error; ++relay_.links_failed; return false; };
    const auto opened = calls_.open();
    if (opened.value < 0) return fail(opened.error);
    link.fd = static_cast<int>(opened.value); ++relay_.links_opened;
    auto r = calls_.configure(link.fd);
    // The relay connection leaves from the PRO socket's address, so a strict server's source check
    // (relay source == PRO login address) holds behind the same NAT.
    if (r.value >= 0) r = calls_.bind(link.fd, {options_.local, 0});
    if (r.value >= 0) {
        r = calls_.connect(link.fd, options_.server);
        if (r.value < 0 && (r.error == EINPROGRESS || r.error == EINTR)) r = {0, 0};   // Completion via connected().
    }
    if (r.value < 0) { const int error = r.error; close_link(link); return fail(error); }
    try { link.out.assign(bytes.begin(), bytes.end()); } catch (const std::bad_alloc&) { close_link(link); return fail(ENOMEM); }
    link.state = LinkState::connecting; link.started = now_; link.eof = false; link.error = 0;
    return true;
}
void RelayIo::close_link(Link& link) noexcept {
    if (link.fd >= 0) {
        ++relay_.close_calls;
        const auto r = calls_.close(link.fd);   // Never retried: an ambiguous close is reported, not repeated.
        if (r.value == 0) ++relay_.confirmed_closes; else { ++relay_.uncertain_closes; relay_.last_error = r.error; }
        link.fd = -1;
    }
    link.state = LinkState::none; link.out.clear();
}
void RelayIo::advance(Link& link) noexcept {
    const auto end = [&](int error) {
        const auto kept = link.eof; close_link(link); link.state = LinkState::closed; link.error = error; link.eof = kept;
        if (error) relay_.last_error = error;
    };
    if (link.state == LinkState::connecting) {
        const auto c = calls_.connected(link.fd);
        if (c.value > 0) { link.state = LinkState::open; ++relay_.links_connected; }
        else if (c.value < 0) { ++relay_.links_failed; end(c.error ? c.error : ECONNREFUSED); return; }
        else if (now_ - link.started >= options_.connect_timeout_ms) { ++relay_.links_timed_out; end(ETIMEDOUT); return; }
    }
    if (link.state != LinkState::open) return;
    while (!link.out.empty()) {
        const auto r = calls_.send(link.fd, link.out.data(), link.out.size());
        if (r.value > 0) { relay_.tcp_sent_bytes += static_cast<std::uint64_t>(r.value); link.out.erase(link.out.begin(), link.out.begin() + static_cast<std::ptrdiff_t>(r.value)); continue; }
        if (r.value == 0 || retry(r.error)) return;
        end(r.error); return;
    }
}
Status RelayIo::pull(Link& link, std::size_t room, std::size_t& got) noexcept {
    got = 0;
    if (link.state != LinkState::open || room == 0) return Status::would_block;
    const auto r = calls_.receive(link.fd, scratch_.data(), std::min(room, scratch_.size()));
    if (r.value > 0) { got = static_cast<std::size_t>(r.value); relay_.tcp_received_bytes += got; return Status::ok; }
    if (r.value < 0 && retry(r.error)) return Status::would_block;
    // Orderly EOF or an error: the server (or the path) ended this relay session.
    const int error = r.value == 0 ? 0 : r.error;
    if (r.value == 0) ++relay_.links_closed_remote; else relay_.last_error = error;
    close_link(link); link.state = LinkState::closed; link.eof = r.value == 0; link.error = error;
    return r.value == 0 ? Status::ok : Status::transport_failure;
}

// ------------------------------------------------------------------ progress
relay::Init RelayIo::init_for(const Resource& r) const noexcept {
    relay::Init i{}; i.src_mac = options_.mac; i.sport = relay::offset_port(r.port, options_.offset);
    i.type = r.kind == Kind::listener ? relay::InitType::ptp_listen : relay::InitType::pdp;
    return i;
}
void RelayIo::schedule_reopen(Resource& r) noexcept {
    // Backoff bounds a server that keeps closing (replacement loops, strict-mode refusals).
    const bool stable = r.opened_at != 0 && now_ - r.opened_at >= options_.reopen_stable_ms;
    r.backoff = stable || r.backoff == 0 ? options_.reopen_min_ms : std::min(r.backoff * 2, options_.reopen_max_ms);
    r.retry_at = now_ + r.backoff; r.reopening = true;
}
void RelayIo::progress_datagram(Resource& r) noexcept {
    if (!r.bound) return;
    if (r.link.state == LinkState::none || r.link.state == LinkState::closed) {
        if (!r.reopening) schedule_reopen(r);
        if (now_ < r.retry_at) return;
        r.reopening = false; r.pdp = relay::PdpDecoder{}; r.opened_at = now_;
        ++relay_.pdp_reopens; ++pdp_stats_.opened;
        if (!open_link(r.link, init_for(r))) { schedule_reopen(r); return; }
    }
    const auto dropped = r.link.out.size();
    advance(r.link);
    if (r.link.state == LinkState::closed) { relay_.pdp_bytes_dropped += dropped; schedule_reopen(r); return; }
    while (r.link.state == LinkState::open && r.inbox.size() < options_.pdp_in_frames) {
        std::size_t got = 0;
        const auto s = pull(r.link, scratch_.size(), got);
        if (s != Status::ok || got == 0) break;
        std::size_t at = 0;
        while (at < got) {
            std::size_t used = 0;
            relay::CodecStatus c;
            try { c = r.pdp.feed(scratch_.data() + at, got - at, used); } catch (const std::bad_alloc&) { c = relay::CodecStatus::failed; }
            at += used;
            if (c == relay::CodecStatus::need_more) break;
            if (c != relay::CodecStatus::ok) {
                // A frame above 10,240 bytes (or a broken stream): the reference client ends the
                // session. MHNet closes it and re-opens; the roster is untouched.
                ++relay_.pdp_protocol_errors; close_link(r.link); r.link.state = LinkState::closed; r.link.error = EPROTO;
                schedule_reopen(r); return;
            }
            auto& f = r.pdp.frame();
            // Legal on the wire up to 10,240 bytes, but above MHNet's 8,192-byte datagram ceiling:
            // read and discarded with a count, the session stays (contract §14.8).
            if (f.payload.size() > kMaxPdpDatagram) { ++relay_.pdp_oversize_discarded; continue; }
            try { r.inbox.push_back(std::move(f)); ++relay_.pdp_frames_in; } catch (const std::bad_alloc&) { ++relay_.pdp_inbox_full; }
        }
    }
    if (r.link.state == LinkState::closed) schedule_reopen(r);   // Complete frames already queued stay deliverable.
}
bool RelayIo::feed_stream(Stream& s, const std::uint8_t* data, std::size_t size) noexcept {
    std::size_t at = 0;
    while (at < size) {
        std::size_t used = 0; relay::CodecStatus c;
        try { c = s.decoder.feed(data + at, size - at, used); } catch (const std::bad_alloc&) { c = relay::CodecStatus::failed; }
        at += used;
        if (c == relay::CodecStatus::need_more) break;
        if (c == relay::CodecStatus::empty_block) { ++relay_.ptp_empty_blocks_in; continue; }
        if (c != relay::CodecStatus::ok) {
            ++relay_.ptp_protocol_errors; s.failed = true; s.error = EPROTO;
            close_link(s.link); s.link.state = LinkState::closed; s.link.error = EPROTO; return false;
        }
        auto& b = s.decoder.block();
        try { s.in.insert(s.in.end(), b.begin(), b.end()); }
        catch (const std::bad_alloc&) { s.failed = true; s.error = ENOMEM; close_link(s.link); s.link.state = LinkState::closed; return false; }
        relay_.ptp_bytes_in += b.size();
    }
    return true;
}
void RelayIo::progress_stream(Stream& s) noexcept {
    if (s.failed) return;
    advance(s.link);
    if (s.link.state == LinkState::closed && !s.link.eof && s.link.error) { s.failed = true; s.error = s.link.error; return; }
    while (s.link.state == LinkState::open && s.in.size() < options_.ptp_in_bytes) {
        std::size_t got = 0;
        const auto st = pull(s.link, scratch_.size(), got);
        if (st == Status::transport_failure) { s.failed = true; s.error = s.link.error; return; }
        if (st != Status::ok || got == 0) return;
        if (!feed_stream(s, scratch_.data(), got)) return;
    }
}
void RelayIo::progress_listener(Resource& r) noexcept {
    if (r.link.state == LinkState::none || r.link.state == LinkState::closed) {
        if (!r.reopening) schedule_reopen(r);
        if (now_ >= r.retry_at) {
            r.reopening = false; r.notice = relay::NoticeDecoder{}; r.opened_at = now_; ++relay_.listen_reopens;
            if (!open_link(r.link, init_for(r))) schedule_reopen(r);
        }
    } else {
        advance(r.link);
        while (r.link.state == LinkState::open) {
            std::size_t got = 0;
            if (pull(r.link, scratch_.size(), got) != Status::ok || got == 0) break;
            std::size_t at = 0;
            while (at < got) {
                std::size_t used = 0; const auto c = r.notice.feed(scratch_.data() + at, got - at, used); at += used;
                if (c != relay::CodecStatus::ok) break;
                ++relay_.notices;
                if (r.notices.size() >= options_.notices) { ++relay_.notices_dropped; continue; }
                try { r.notices.push_back(r.notice.notice()); } catch (const std::bad_alloc&) { ++relay_.notices_dropped; }
            }
        }
        if (r.link.state == LinkState::closed) schedule_reopen(r);   // Backoff runs from the loss.
    }
    // One acceptance at a time, in notice order (§17.3 finding 2). A notice from a MAC that is not
    // a current PRO member is not accepted; that connector's connect times out at the server.
    if (r.accepting) {
        auto& a = *r.accepting;
        advance(a.link);
        if (a.link.state == LinkState::open) {
            std::size_t got = 0; const auto s = pull(a.link, scratch_.size(), got);
            if (s == Status::ok && got != 0) {
                std::size_t used = 0; const auto c = a.ack.feed(scratch_.data(), got, used);
                if (c == relay::CodecStatus::ok) {
                    if (!(a.ack.notice() == a.from)) {
                        ++relay_.accepts_mismatched; close_link(a.link); r.accepting.reset();
                    } else {
                        Staged staged; staged.from = a.from; staged.stream.link = std::move(a.link); a.link.fd = -1;
                        r.accepting.reset(); ++relay_.accepts_bonded;
                        (void)feed_stream(staged.stream, scratch_.data() + used, got - used);   // Data may follow the record.
                        try { r.staged.push_back(std::move(staged)); }
                        catch (const std::bad_alloc&) { close_link(staged.stream.link); }
                    }
                }
            }
        }
        // Closed before its record: the connect expired or was replaced. Harmless; next notice.
        if (r.accepting && r.accepting->link.state == LinkState::closed) { ++relay_.accepts_lost; close_link(r.accepting->link); r.accepting.reset(); }
    }
    while (!r.accepting && !r.notices.empty() && r.staged.size() < options_.accept_backlog && members_known_) {
        const auto n = r.notices.front(); r.notices.pop_front();
        if (!member(n.mac)) { ++relay_.notices_refused; continue; }
        relay::Init i{relay::InitType::ptp_accept, options_.mac, relay::offset_port(r.port, options_.offset), n.mac, n.port};
        Accepting a; a.from = n;
        if (!open_link(a.link, i)) { ++relay_.accepts_lost; continue; }
        ++relay_.accepts_opened;
        try { r.accepting.emplace(std::move(a)); } catch (const std::bad_alloc&) { close_link(a.link); }
    }
    for (auto& s : r.staged) progress_stream(s.stream);
}
void RelayIo::progress_connector(Resource& r) noexcept {
    if (r.refused) return;
    advance(r.link);
    if (r.link.state == LinkState::open) {
        std::size_t got = 0; const auto s = pull(r.link, scratch_.size(), got);
        if (s == Status::ok && got != 0) {
            std::size_t used = 0; const auto c = r.ack.feed(scratch_.data(), got, used);
            if (c == relay::CodecStatus::ok) {
                const relay::Endpoint expected{r.peer, relay::offset_port(r.peer_port, options_.offset)};
                if (!(r.ack.notice() == expected)) {
                    // A record naming another peer is a protocol violation: never a member change.
                    ++relay_.connects_mismatched; close_link(r.link); r.refused = true; r.connect_error = EPROTO; return;
                }
                r.kind = Kind::connected; r.stream = Stream{}; r.stream.link = std::move(r.link); r.link.fd = -1; r.link.state = LinkState::none;
                ++relay_.connects_bonded;
                (void)feed_stream(r.stream, scratch_.data() + used, got - used);
                return;
            }
        }
    }
    if (r.link.state == LinkState::closed) {
        // Closed with no record: no listener before the init timeout, not accepted within the
        // connect limit, or refused by a strict server. The game's own timers decide what follows.
        ++relay_.connects_refused; r.refused = true; r.connect_error = r.link.error ? r.link.error : ECONNREFUSED;
    }
}
void RelayIo::progress(Resource& r) noexcept {
    switch (r.kind) {
    case Kind::datagram: progress_datagram(r); break;
    case Kind::listener: progress_listener(r); break;
    case Kind::connector: progress_connector(r); break;
    case Kind::connected: progress_stream(r.stream); break;
    case Kind::stream: break;
    }
}
void RelayIo::note_path() noexcept {
    std::size_t open = 0, wanted = 0, links = 0;
    const auto count = [&](const Link& l) { if (l.fd >= 0) ++links; if (l.state == LinkState::open) ++open; };
    for (const auto& r : resources_) if (r) {
        count(r->link); count(r->stream.link);
        if (r->accepting) count(r->accepting->link);
        for (const auto& s : r->staged) count(s.stream.link);
        if ((r->kind == Kind::datagram && r->bound) || r->kind == Kind::listener) ++wanted;
    }
    relay_.links = links;
    if (open != 0) {
        if (relay_.path == RelayPath::lost) ++relay_.relay_recoveries;
        relay_.path = RelayPath::up; ever_up_ = true;
    } else if (wanted != 0 && relay_.path == RelayPath::up) {
        relay_.path = RelayPath::lost; ++relay_.relay_losses;     // Every relay session is gone at once.
    } else if (wanted != 0 && relay_.path == RelayPath::idle && relay_.links_failed + relay_.links_timed_out != 0) {
        relay_.path = RelayPath::lost; ++relay_.relay_losses;     // The relay was never reachable.
    }
}
void RelayIo::pump(TransportTime now) noexcept {
    if (now > now_) now_ = now;
    for (auto& r : resources_) if (r) progress(*r);
    note_path();
}
RelayIoStats RelayIo::relay_stats() const noexcept {
    auto s = relay_; s.live = 0;
    for (const auto& r : resources_) if (r) ++s.live;
    return s;
}
bool RelayIo::member(const MacAddress& mac) const noexcept {
    for (std::size_t i = 0; i < member_count_; ++i) if (members_[i] == mac) return true;
    return false;
}
void RelayIo::members(const PeerSnapshot& roster) noexcept {
    member_count_ = 0; members_known_ = true;
    if (!roster.membership_active) return;
    for (const auto& p : roster.peers) if (!p.local && member_count_ < members_.size()) members_[member_count_++] = p.peer.mac;
}
std::uint16_t RelayIo::pick_port() noexcept {
    // PPSSPP picks a random unused port for PtpOpen with source port 0; the port is part of the
    // relay key, so it must differ from this client's other stream sessions.
    for (int attempt = 0; attempt < 256; ++attempt) {
        port_seed_ = port_seed_ * 1103515245U + 12345U;
        const auto p = static_cast<std::uint16_t>(1024U + (port_seed_ >> 8) % 40000U);
        if (p >= 20000 && p < 20000 + kMaxPeers) continue;
        bool used = false;
        for (const auto& r : resources_) if (r && r->kind != Kind::datagram && r->bound && r->port == p) used = true;
        if (!used) return p;
    }
    return 0;
}

// ------------------------------------------------------------------ SimulatedTransportIo
Status RelayIo::create(SimResourceKind kind, SimResource& out) noexcept {
    if (configuration_status() != Status::ok) return Status::invalid_argument;
    auto slot = std::find_if(resources_.begin(), resources_.end(), [](const auto& r) { return !r.has_value(); });
    if (slot == resources_.end()) return Status::capacity_reached;
    if (next_ == ~SimResource{0}) return Status::generation_exhausted;
    try { slot->emplace(); } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
    (*slot)->id = next_++; (*slot)->kind = kind == SimResourceKind::datagram ? Kind::datagram : Kind::stream;
    if (kind == SimResourceKind::datagram) ++pdp_stats_.live;
    out = (*slot)->id; return Status::ok;
}
Status RelayIo::bind(SimResource id, TransportEndpoint local) noexcept {
    auto* r = find(id); if (!r || r->bound) return Status::invalid_argument;
    if (r->kind == Kind::datagram) {
        if (local.port == 0 || datagram(local.port)) return Status::invalid_argument;
        r->port = local.port; r->bound = true; r->opened_at = now_; ++relay_.pdp_opens; ++pdp_stats_.opened;
        if (!open_link(r->link, init_for(*r))) schedule_reopen(*r);   // A logical binding: it re-opens.
        return Status::ok;
    }
    if (r->kind != Kind::stream) return Status::invalid_argument;
    r->port = local.port != 0 ? local.port : pick_port();
    if (r->port == 0) return Status::capacity_reached;
    r->bound = true; return Status::ok;
}
Status RelayIo::listen(SimResource id) noexcept {
    auto* r = find(id); if (!r || r->kind != Kind::stream || !r->bound || r->port == 0) return Status::invalid_argument;
    r->kind = Kind::listener; r->opened_at = now_; ++relay_.listens;
    if (!open_link(r->link, init_for(*r))) schedule_reopen(*r);
    return Status::ok;
}
Status RelayIo::request_connect(SimResource, TransportEndpoint) noexcept { return Status::invalid_argument; }
Status RelayIo::request_connect_peer(SimResource id, TransportEndpoint remote, const MacAddress& peer) noexcept {
    auto* r = find(id);
    if (!r || r->kind != Kind::stream || !r->bound || !unicast(peer) || peer == options_.mac || remote.port == 0) return Status::invalid_argument;
    r->kind = Kind::connector; r->peer = peer; r->peer_port = remote.port; ++relay_.connects;
    const relay::Init i{relay::InitType::ptp_connect, options_.mac, relay::offset_port(r->port, options_.offset),
                        peer, relay::offset_port(remote.port, options_.offset)};
    if (!open_link(r->link, i)) { r->refused = true; r->connect_error = r->link.error; return Status::transport_failure; }
    return Status::ok;
}
Status RelayIo::request_accept(SimResource id) noexcept {
    const auto* r = find(id); return r && r->kind == Kind::listener ? Status::ok : Status::invalid_argument;
}
Status RelayIo::accept(SimResource listener, SimResource& out) noexcept {
    auto* l = find(listener); if (!l || l->kind != Kind::listener || l->staged.empty()) return Status::invalid_state;
    auto slot = std::find_if(resources_.begin(), resources_.end(), [](const auto& r) { return !r.has_value(); });
    if (slot == resources_.end() || next_ == ~SimResource{0}) {
        close_link(l->staged.front().stream.link); l->staged.pop_front(); return Status::capacity_reached;
    }
    try { slot->emplace(); } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
    auto& r = **slot; r.id = next_++; r.kind = Kind::connected; r.port = l->port; r.bound = true;
    r.peer = l->staged.front().from.mac; r.peer_port = relay::reverse_port(l->staged.front().from.port, options_.offset);
    r.stream = std::move(l->staged.front().stream); l->staged.front().stream.link.fd = -1; l->staged.pop_front();
    out = r.id; return Status::ok;
}
void RelayIo::close(SimResource id) noexcept {
    for (auto& r : resources_) if (r && r->id == id) {
        close_link(r->link); close_link(r->stream.link);
        if (r->accepting) close_link(r->accepting->link);
        for (auto& s : r->staged) close_link(s.stream.link);
        if (r->kind == Kind::datagram) {
            --pdp_stats_.live; ++pdp_stats_.close_calls;
            ++pdp_stats_.confirmed_closes;   // Socket closes are counted in relay_stats (uncertain included).
        }
        r.reset();
        note_path();
        return;
    }
}

// ------------------------------------------------------------------ PdpDatagramIo
Status RelayIo::queue_pdp(Resource& r, const MacAddress& destination, std::uint16_t psp_port, const std::uint8_t* data,
                          std::size_t size, TransportWriteResult& out) noexcept {
    ++pdp_stats_.send_attempts;
    if (!unicast(destination) || destination == options_.mac) { ++pdp_stats_.send_refused; return Status::invalid_endpoint; }
    if (size > kMaxPdpDatagram) { ++pdp_stats_.send_refused; out = {TransportWriteDisposition::failure, 0, EMSGSIZE}; return Status::ok; }
    progress_datagram(r);
    // No relay session (re-opening after a loss): nothing can be sent now. A legacy send retries
    // until its deadline; a native one-shot send reports it and moves on, as UDP EAGAIN would.
    if (r.link.state != LinkState::connecting && r.link.state != LinkState::open) { ++pdp_stats_.send_would_block; out = blocked(); return Status::ok; }
    if (r.link.out.size() + relay::kPdpHeaderSize + size > options_.pdp_out_bytes) { ++pdp_stats_.send_would_block; out = blocked(); return Status::ok; }
    const relay::Endpoint to{destination, relay::offset_port(psp_port, options_.offset)};
    relay::CodecStatus c;
    try { c = relay::encode_pdp(to, data, size, r.link.out); } catch (const std::bad_alloc&) { c = relay::CodecStatus::failed; }
    if (c != relay::CodecStatus::ok) { ++pdp_stats_.send_short; out = {TransportWriteDisposition::failure, 0, c == relay::CodecStatus::failed ? ENOMEM : EMSGSIZE}; return Status::ok; }
    ++relay_.pdp_frames_out; ++pdp_stats_.send_success;
    advance(r.link);
    // Local acceptance only, like a UDP send: never a claim of delivery.
    out = {TransportWriteDisposition::progress, size, 0}; return Status::ok;
}
Status RelayIo::send(SimResource id, const MacAddress& destination, TransportEndpoint remote, const TransportBytes& bytes,
                     TransportWriteResult& out) noexcept {
    auto* r = find(id); if (!r || r->kind != Kind::datagram || !r->bound) return Status::invalid_endpoint;
    if (remote.port != r->port) return Status::invalid_endpoint;   // Logical ports match on both ends.
    if (options_.pdp_policy != PdpSendPolicy::legacy) { ++pdp_stats_.send_refused; return Status::refused; }
    return queue_pdp(*r, destination, remote.port, bytes.data(), bytes.size(), out);
}
Status RelayIo::send_gameplay(SimResource id, const MacAddress& destination, TransportEndpoint remote, const TransportBytes& bytes,
                              TransportWriteResult& out) noexcept {
    auto* r = find(id); if (!r || r->kind != Kind::datagram || !r->bound) return Status::invalid_endpoint;
    if (r->port != 20001 || remote.port != 20001 || bytes.empty()) { ++pdp_stats_.send_refused; return Status::invalid_endpoint; }
    return queue_pdp(*r, destination, remote.port, bytes.data(), bytes.size(), out);
}
Status RelayIo::send_permitted(native::SendPermit& p, TransportWriteResult& out) noexcept {
    // The same consume-before-crossing contract as PdpSocketIo::send_permitted.
    if (options_.pdp_policy != PdpSendPolicy::native_permit || !p.committed_ || p.consumed_ || !p.issuer_ || p.socket_owner_ != this) {
        ++pdp_stats_.send_refused; return Status::refused;
    }
    p.consumed_ = true;
    auto* r = find(p.resource_);
    if (!r || r->kind != Kind::datagram || !r->bound || r->port != 10000 || p.remote_.port != 10000 ||
        p.resource_ != p.stamp_.resource || p.size_ == 0 || p.size_ > p.bytes_.size()) {
        ++pdp_stats_.send_refused; return Status::invalid_endpoint;
    }
    // The byte-exact UDP send record has no relay equivalent: a candidate observation ends inconclusive.
    if (send_fidelity && send_fidelity->state.load() == native::FidelityState::candidate)
        send_fidelity->state.store(native::FidelityState::inconclusive);
    return queue_pdp(*r, p.peer_.mac, 10000, p.bytes_.data(), p.size_, out);
}
SimResource RelayIo::resource(std::uint16_t port) const noexcept {
    const auto* r = datagram(port); return r ? r->id : 0;
}
Status RelayIo::receive(std::uint16_t port, TransportBytes& buffer, PdpSocketRead& out) noexcept {
    auto* r = datagram(port); if (!r) return Status::invalid_endpoint;
    ++pdp_stats_.receive_calls;
    out = PdpSocketRead{};
    if (r->inbox.empty()) progress_datagram(*r);
    // A relay session's loss is never a receive error: the binding re-opens by itself.
    if (r->inbox.empty()) { out.call = {-1, EAGAIN}; return Status::ok; }
    auto& f = r->inbox.front();
    const auto size = f.payload.size();
    if (size > buffer.size()) { r->inbox.pop_front(); out.call = {static_cast<std::int64_t>(buffer.size()), 0}; out.truncated = true; out.source_valid = false; return Status::ok; }
    std::copy(f.payload.begin(), f.payload.end(), buffer.begin());
    out.call = {static_cast<std::int64_t>(size), 0}; out.source_valid = true;
    out.source = {{}, relay::reverse_port(f.from.port, options_.offset)}; out.source_mac = f.from.mac;
    r->inbox.pop_front(); ++pdp_stats_.datagrams_received;
    return Status::ok;
}
bool RelayIo::bound(std::uint16_t port) const noexcept { return datagram(port) != nullptr; }
PdpSocketStats RelayIo::stats() const noexcept {
    auto s = pdp_stats_; s.uncertain_closes = relay_.uncertain_closes; s.last_error = relay_.last_error; return s;
}

// ------------------------------------------------------------------ PtpStreamIo
bool RelayIo::owns_stream(SimResource id) const noexcept {
    const auto* r = find(id); return r && r->kind != Kind::datagram;
}
Status RelayIo::poll_connect(SimResource id, int& error) noexcept {
    auto* r = find(id); if (!r || (r->kind != Kind::connector && r->kind != Kind::connected)) return Status::invalid_state;
    if (r->kind == Kind::connector) progress_connector(*r);
    if (r->kind == Kind::connected) return Status::ok;
    if (r->refused) { error = r->connect_error; return Status::transport_failure; }
    return Status::would_block;
}
Status RelayIo::poll_accept(SimResource id, TransportEndpoint& remote, std::optional<MacAddress>& peer, int&) noexcept {
    auto* r = find(id); if (!r || r->kind != Kind::listener) return Status::invalid_state;
    progress_listener(*r);
    if (r->staged.empty()) return Status::would_block;
    const auto& s = r->staged.front();
    remote = {{}, relay::reverse_port(s.from.port, options_.offset)}; peer = s.from.mac;
    return Status::ok;
}
Status RelayIo::write(SimResource id, const std::uint8_t* data, std::size_t size, TransportWriteResult& out) noexcept {
    auto* r = find(id); if (!r || r->kind != Kind::connected) return Status::invalid_state;
    auto& s = r->stream;
    if (size == 0 || !data) return Status::invalid_argument;    // Never an empty block (fatal to newer clients).
    progress_stream(s);
    if (s.failed || s.link.state != LinkState::open) {
        const int error = s.failed ? s.error : (s.link.error ? s.link.error : EPIPE);
        out = {TransportWriteDisposition::failure, 0, error}; return Status::ok;
    }
    const auto blocks = (size + relay::kPtpBlockMax - 1) / relay::kPtpBlockMax;
    if (s.link.out.size() + size + blocks * relay::kPtpBlockHeaderSize > options_.ptp_out_bytes) { out = blocked(); return Status::ok; }
    relay::CodecStatus c;
    try { c = relay::encode_ptp_stream(data, size, s.link.out); } catch (const std::bad_alloc&) { c = relay::CodecStatus::failed; }
    if (c != relay::CodecStatus::ok) { out = blocked(); return Status::ok; }
    relay_.ptp_blocks_out += blocks; relay_.ptp_bytes_out += size;
    advance(s.link);
    out = {TransportWriteDisposition::progress, size, 0}; return Status::ok;
}
Status RelayIo::read(SimResource id, std::uint8_t* data, std::size_t capacity, std::size_t& got, bool& eof, int& error) noexcept {
    got = 0; eof = false;
    auto* r = find(id); if (!r || r->kind != Kind::connected || capacity == 0) return Status::invalid_state;
    auto& s = r->stream;
    if (s.in.empty()) progress_stream(s);
    if (!s.in.empty()) {
        got = std::min(capacity, s.in.size());
        std::copy_n(s.in.begin(), got, data); s.in.erase(s.in.begin(), s.in.begin() + static_cast<std::ptrdiff_t>(got));
        return Status::ok;
    }
    if (s.failed) { error = s.error; return Status::transport_failure; }
    if (s.link.state == LinkState::closed) {
        if (s.link.eof) { eof = true; return Status::ok; }   // The relay closed the pair: peer close, or the server ended it.
        error = s.link.error ? s.link.error : ECONNRESET; return Status::transport_failure;
    }
    return Status::would_block;
}
} // namespace mhnet

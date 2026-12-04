#include "mhnet/hunter_diagnostic.hpp"
#include <cstring>
namespace mhnet::native {
namespace {
template<class T> bool get(HunterMemory& m,std::uint64_t a,T& v) noexcept {
    T copy{}; if (!m.read(a,&copy,sizeof copy)) return false; v=copy;return true;
}
std::uint64_t singleton(HunterMemory& m,std::uint64_t got,std::uint64_t slide) noexcept {
    std::uint64_t p=0,v=0; if(!get(m,slide+got,p)||!get(m,p,v))return 0;return v;
}
bool nonzero(const std::array<std::uint8_t,16>& a) noexcept {for(auto b:a)if(b)return true;return false;}
}
void HunterDiagnostic::arm(bool enabled) noexcept {unsigned s=disabled;if(enabled)state.compare_exchange_strong(s,armed);}
void HunterDiagnostic::finish(unsigned reason) noexcept {finish_reason=reason;state.store(complete,std::memory_order_release);}
void HunterDiagnostic::poll(std::uint64_t now,std::uint64_t gen,bool matched) noexcept {
    if(lock_.test_and_set(std::memory_order_acquire)){collisions.fetch_add(1);return;}
    const unsigned s=state.load(std::memory_order_relaxed);
    if(s==armed&&matched){start=now;generation=gen;state.store(acquiring,std::memory_order_release);}
    else if(s==acquiring){
        if(!matched||gen!=generation)finish(2);
        else if(now>=start&&now-start>=window_ms)finish(1);
    }
    lock_.clear(std::memory_order_release);
}
void HunterDiagnostic::observe(HunterEvent event,const HunterRegisters& r,HunterMemory& memory,
                               std::uint64_t slide,std::uint64_t now) noexcept {
    if(state.load(std::memory_order_acquire)!=acquiring)return;
    if(lock_.test_and_set(std::memory_order_acquire)){collisions.fetch_add(1);return;}
    struct Unlock {std::atomic_flag& l;~Unlock(){l.clear(std::memory_order_release);}} unlock{lock_};
    if(state.load(std::memory_order_relaxed)!=acquiring)return;
    if(now<start)return; // Checked clock comparison; no unsigned underflow.
    if(now-start>=window_ms){finish(1);return;}
    const auto e=static_cast<unsigned>(event);if(e<1||e>15)return;
    struct Reads final:HunterMemory {
        HunterMemory& source;std::atomic<unsigned>& failures;
        Reads(HunterMemory& s,std::atomic<unsigned>& f):source(s),failures(f){}
        bool read(std::uint64_t a,void* p,std::size_t n) noexcept override {
            const bool ok=a>=4096&&a<=UINT64_MAX-n&&source.read(a,p,n);
            if(!ok)failures.fetch_add(1,std::memory_order_relaxed);
            return ok;
        }
    } m(memory,read_failures);
    HunterRecord v{};v.ms=now;v.generation=generation;v.event=e;
    if(event==HunterEvent::notification){
        v.notification_lr=r.x[30];v.caller=r.x[30]>=slide?r.x[30]-slide:0;v.notification_kind=static_cast<std::uint32_t>(r.x[2]);
        if(get(m,r.x[1],v.notification_name))v.reads|=1024;
        std::uint64_t producer=0;
        if(v.caller==0x10022aaa8ULL&&v.notification_kind==3)producer=r.x[21];
        else if((v.caller==0x10022b8bcULL&&v.notification_kind==1)||
                (v.caller==0x10022b8dcULL&&v.notification_kind==2))producer=r.x[19];
        if(producer){
            v.identity_resolution=2;
            const auto lobby=singleton(m,0x1006183c0ULL,slide);std::uint8_t count=0;
            if(lobby&&get(m,lobby+0x1477,count)&&count<=4&&producer<=UINT64_MAX-16&&r.x[1]==producer+16){
                unsigned matches=0;bool found=false;std::array<std::uint8_t,16> id{};
                for(unsigned i=0;i<count;++i)if(lobby+0x740+i*0x130==producer){found=get(m,producer,id);v.slot=i;}
                if(found&&nonzero(id)){
                    bool complete=true;
                    for(unsigned i=0;i<count;++i){std::array<std::uint8_t,16> other{};
                        if(!get(m,lobby+0x740+i*0x130,other)){complete=false;break;}
                        if(other==id)++matches;
                    }
                    if(complete&&matches==1){v.identity=id;v.record=producer;v.identity_resolution=1;}
                    else if(complete&&matches>1)v.identity_resolution=3;
                }
            }
        }
        if(v.identity_resolution==1&&presence_observer)presence_observer(presence_context,v);
        v.sequence=count+1;records[count++]=v;if(count==capacity)finish(3);return;
    }
    std::uint64_t roster=0;std::uint32_t slot=0xffffffffU,phase=0;
    if(event==HunterEvent::visit||event==HunterEvent::visit_end){
        const auto task=event==HunterEvent::visit?r.x[0]:r.x[19];
        if(!get(m,task+12,slot)||!get(m,task+0x428,phase))return;
        v.phase=phase;
    } else if(event==HunterEvent::resources||event==HunterEvent::equipment)slot=static_cast<std::uint32_t>(r.x[19]);
    else if(e>=5&&e<=8)slot=static_cast<std::uint32_t>(r.x[20]);
    else if(event==HunterEvent::timeout)roster=r.x[25];
    else if(event==HunterEvent::acknowledgment)roster=r.x[19];
    else if(event==HunterEvent::deletion)roster=r.x[0];
    else if(event==HunterEvent::game_removal)roster=r.x[1];
    if(event==HunterEvent::acknowledgment_dispatch){
        if(!get(m,r.sp+0x134,v.acknowledgment))return;
        if(get(m,r.sp+0xf8,v.source))v.reads|=256;
        const auto index=v.acknowledgment[64];
        if(index<4)std::memcpy(v.identity.data(),v.acknowledgment.data()+index*16,16);
        if(nonzero(identity_)&&v.identity!=identity_)return;
        if(!nonzero(identity_))return; // No new identity selected by an unauthenticated ack block.
    }
    if(roster){
        if(!get(m,roster,v.identity)||!nonzero(v.identity))return;
        // Presence may select the remote before loading starts. Never silently change identity.
        if(nonzero(identity_)&&v.identity!=identity_)return;
        if(!nonzero(identity_)){
            std::array<std::uint8_t,16> local{};
            if(!get(m,slide+0x1007558ccULL,local)||local==v.identity)return;
            identity_=v.identity;
        }
        v.record=roster;
        if(event!=HunterEvent::deletion&&event!=HunterEvent::game_removal){
            std::int16_t c=0;std::uint8_t st=0;
            if(get(m,roster+300,c))v.reads|=1;
            if(get(m,roster+0xe1,st))v.reads|=2;
            if(get(m,roster+0xea,v.acknowledgment))v.reads|=4;
            v.counter=c;v.status=st;
        }
    }
    if(slot!=0xffffffffU){
        if(slot<1||slot>3)return; // Only remote hall slots; local is zero.
        const auto task=singleton(m,0x100618408ULL,slide);
        if(!task||!get(m,task+0x60+slot*16,v.identity)||!nonzero(v.identity))return;
        if(nonzero(identity_)&&v.identity!=identity_)return;
        if(slot_!=0xffffffffU&&slot_!=slot)return;
        slot_=slot;identity_=v.identity;
    }else{slot=slot_;if(event==HunterEvent::deletion_all)v.identity=identity_;}
    v.slot=slot;
    // Deduplicate frequent polling before resource/object reads. Event sequence points such as
    // allocation, binding stores, timeout, ack and deletion are never deduplicated.
    const auto manager=singleton(m,0x1006182b0ULL,slide);
    if(slot>=1&&slot<=3&&manager&&get(m,manager+0x48+slot*4,v.resource_phase))v.reads|=512;
    const std::uint64_t key=(static_cast<std::uint64_t>(phase)|(static_cast<std::uint64_t>(v.resource_phase)<<32U))^
        ((event==HunterEvent::resources||event==HunterEvent::equipment)?r.x[0]:0);
    if(e<=4&&seen_[e]&&keys_[e]==key&&now-sampled_[e]<1000)return;
    if(e<=4){seen_[e]=true;keys_[e]=key;sampled_[e]=now;}
    if(slot>=1&&slot<=3){
        const auto dm=singleton(m,0x100618230ULL,slide);
        const auto entry=dm+(slot+1)*24;
        std::uint8_t ready=0;
        if(dm&&get(m,entry+8,ready))v.reads|=8;
        if(dm&&get(m,entry+16,v.resource))v.reads|=16;
        v.ready=ready;
        if(manager&&get(m,manager+0x18+slot*8,v.object))v.reads|=32;
    }
    if(event==HunterEvent::allocation){v.object=r.x[0];allocated_=v.object;stored_=0;stored_valid_=false;v.result=static_cast<unsigned>(v.object?HunterResult::allocated:HunterResult::allocation_failed);}
    if(event==HunterEvent::binding_input){
        // x10 is the ACTUAL entry whose flag the next original instruction reads.
        std::uint8_t f=0;v.object=r.x[21];v.reads&=~24U;
        if(get(m,r.x[10]+8,f))v.reads|=8;
        if(get(m,r.x[10]+16,v.resource))v.reads|=16;
        v.ready=f;
    }
    if(event==HunterEvent::binding_store){v.object=r.x[21];v.store=r.x[8];stored_=v.store;stored_valid_=v.object==allocated_;}
    if(event==HunterEvent::initialized){v.object=r.x[21];v.store=stored_;}
    if(v.object){
        if(get(m,v.object+0x240,v.bound))v.reads|=64;
        if(get(m,v.object+8,v.flags))v.reads|=128;
    }
    if(event==HunterEvent::initialized&&(v.reads&64U)){
        v.result=static_cast<unsigned>(!v.bound?HunterResult::binding_missing:
            stored_valid_&&v.object==allocated_?(v.bound==stored_?HunterResult::binding_matches_store:HunterResult::binding_differs):HunterResult::binding_unattributed);
    }
    if(event==HunterEvent::resources||event==HunterEvent::equipment){
        v.store=r.x[0];v.result=static_cast<unsigned>(r.x[0]?HunterResult::resource_ready:HunterResult::resource_pending);
    }
    if(event==HunterEvent::deletion||event==HunterEvent::deletion_all||event==HunterEvent::game_removal)v.caller=r.x[30]-slide;
    if(event==HunterEvent::timeout){v.caller=0x100228ed8ULL;timeout_sequence_=count+1;}
    if(event==HunterEvent::deletion){
        v.store=(v.caller==0x100228ee4ULL)?timeout_sequence_:0;
        v.result=static_cast<unsigned>(v.caller==0x100228ee4ULL?HunterResult::timeout_deletion:HunterResult::other_deletion);
    }
    v.sequence=count+1;records[count++]=v;
    if(count==capacity)finish(3);
    else if(event==HunterEvent::allocation&&!v.object)finish(4);
}
const char* hunter_result_name(unsigned r) noexcept {
    switch(static_cast<HunterResult>(r)){
    case HunterResult::observation:return "observation";
    case HunterResult::resource_pending:return "resource_pending";
    case HunterResult::resource_ready:return "resource_ready";
    case HunterResult::allocation_failed:return "allocation_failed";
    case HunterResult::allocated:return "allocated";
    case HunterResult::binding_missing:return "binding_missing";
    case HunterResult::binding_matches_store:return "binding_matches_store";
    case HunterResult::binding_differs:return "binding_differs";
    case HunterResult::binding_unattributed:return "binding_unattributed";
    case HunterResult::timeout_deletion:return "timeout_deletion";
    case HunterResult::other_deletion:return "other_deletion";
    }return "invalid";
}
} // namespace mhnet::native

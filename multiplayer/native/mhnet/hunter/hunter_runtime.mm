#include "hunter_runtime.hpp"
#include "hook_layout.hpp"
#include "error_hook_layout.hpp"
#include "mhnet/hunter_diagnostic.hpp"
#include "../../probe/probe_log.h"
#include <mach-o/dyld.h>
#include <mach/mach.h>
#include <algorithm>
#include <dispatch/dispatch.h>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <new>
#include <memory>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace mhnet_hunter {
using namespace mhnet::native;
namespace {
class Memory final:public HunterMemory {
public:
 bool read(std::uint64_t a,void* out,std::size_t n) noexcept override {
    if(a<4096||n>4096||a>UINT64_MAX-n)return false;
    vm_size_t got=0;
    static_assert(sizeof(vm_address_t)==8,"64-bit same-task read required");
    return vm_read_overwrite(mach_task_self(),static_cast<vm_address_t>(a),static_cast<vm_size_t>(n),reinterpret_cast<vm_address_t>(out),&got)==KERN_SUCCESS&&got==n;
 }
};
class Writer {
public:
 HunterDiagnostic capture;
 Memory memory;
 std::uintptr_t slide{};
 std::atomic<bool> queued{false},done{false},success{false};
 explicit Writer(const char* p):directory(p),queue(dispatch_queue_create("local.mhnet.hunter",DISPATCH_QUEUE_SERIAL)){}
 ~Writer(){if(queue)dispatch_release(queue);}
 bool available() const noexcept{return queue!=nullptr;}
 void publish() noexcept {
    if(capture.state.load(std::memory_order_acquire)!=HunterDiagnostic::complete||queued.exchange(true))return;
    dispatch_async_f(queue,this,[](void* p){auto* w=static_cast<Writer*>(p);const bool ok=w->write();w->success.store(ok);
        mhnet_probe::post("hunter.diagnostic",ok?"complete; private hunter evidence":"write failed; evidence inconclusive");w->done.store(true,std::memory_order_release);});
 }
private:
 std::string directory;
 dispatch_queue_t queue;
 bool write() noexcept {
    if(directory.empty()||(::mkdir(directory.c_str(),0700)!=0&&errno!=EEXIST))return false;
    // Standing requirement: no file-count limit, rotation or archival; existing evidence stays where
    // it is and exclusive create (O_EXCL) never overwrites it.
    char stamp[32],path[1024];std::time_t t=std::time(nullptr);std::tm tm{};
    if(!gmtime_r(&t,&tm)||!std::strftime(stamp,sizeof stamp,"%Y%m%dT%H%M%SZ",&tm))return false;
    int n=std::snprintf(path,sizeof path,"%s/mhnet-hunter-%s-%d.jsonl",directory.c_str(),stamp,getpid());
    if(n<0||static_cast<std::size_t>(n)>=sizeof path)return false;
    // Bound each record plus header/footer; allocate only on the asynchronous writer,
    // avoiding a larger dispatch-thread stack and preserving immutable capture ownership.
    constexpr std::size_t byte_limit=4096*(HunterDiagnostic::capacity+2);
    std::unique_ptr<char[]> bytes(new(std::nothrow) char[byte_limit]);if(!bytes)return false;
    int fd=::open(path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);if(fd<0)return false;
    std::size_t size=0;
    auto append=[&](const char* line,int length){if(length<0||static_cast<std::size_t>(length)>=2048||size+static_cast<std::size_t>(length)>byte_limit)return false;
        std::memcpy(bytes.get()+size,line,static_cast<std::size_t>(length));size+=static_cast<std::size_t>(length);return true;};
    char line[2048];
    n=std::snprintf(line,sizeof line,"{\"format\":\"MHNHUNT1\",\"version\":\"public-membership-diagnostic-2\",\"generation\":%llu,\"start_ms\":%llu,\"records\":%zu,\"finish_reason\":%u,\"collisions\":%u,\"read_failures\":%u}\n",
        static_cast<unsigned long long>(capture.generation),static_cast<unsigned long long>(capture.start),capture.count,capture.finish_reason,capture.collisions.load(),capture.read_failures.load());
    bool ok=append(line,n);
    for(std::size_t i=0;ok&&i<capture.count;++i){const auto& r=capture.records[i];
        char identity[33]{},source[33]{},ack[133]{};const char* hex="0123456789abcdef";
        for(unsigned j=0;j<16;++j){identity[j*2]=hex[r.identity[j]>>4];identity[j*2+1]=hex[r.identity[j]&15];source[j*2]=hex[r.source[j]>>4];source[j*2+1]=hex[r.source[j]&15];}
        for(unsigned j=0;j<66;++j){ack[j*2]=hex[r.acknowledgment[j]>>4];ack[j*2+1]=hex[r.acknowledgment[j]&15];}
#define U(x) static_cast<unsigned long long>(r.x)
        n=std::snprintf(line,sizeof line,"{\"sequence\":%llu,\"ms\":%llu,\"event\":%u,\"slot\":%u,\"identity\":\"%s\",\"source\":\"%s\",\"phase\":%u,\"resource_phase\":%u,\"ready\":%u,\"object\":\"0x%llx\",\"resource\":\"0x%llx\",\"bound_240\":\"0x%llx\",\"store_or_result_or_timeout_sequence\":\"0x%llx\",\"caller_or_site\":\"0x%llx\",\"record\":\"0x%llx\",\"counter\":%d,\"status\":%u,\"flags\":%u,\"reads\":%u,\"result\":\"%s\",\"ack\":\"%s\"}\n",
            U(sequence),U(ms),r.event,r.slot,identity,source,r.phase,r.resource_phase,r.ready,U(object),U(resource),U(bound),U(store),U(caller),U(record),r.counter,r.status,r.flags,r.reads,hunter_result_name(r.result),ack);
#undef U
        ok=append(line,n);
        if(ok&&r.event==15){
            char name[37]{};for(unsigned j=0;j<18;++j){name[j*2]=hex[r.notification_name[j]>>4];name[j*2+1]=hex[r.notification_name[j]&15];}
            n=std::snprintf(line,sizeof line,"{\"notification_sequence\":%llu,\"caller_runtime\":\"0x%llx\",\"name18_hex\":\"%s\",\"kind\":%u,\"identity_resolution\":%u,\"presence_observation\":%u,\"presence_flags\":%u,\"silence\":%u,\"peer_generation\":%llu,\"incarnation\":%llu,\"receive_generation\":%llu,\"receive_epoch\":%llu,\"receive_revision\":%llu}\n",
                static_cast<unsigned long long>(r.sequence),static_cast<unsigned long long>(r.notification_lr),name,r.notification_kind,r.identity_resolution,r.presence_observation,r.presence_flags,r.silence,
                static_cast<unsigned long long>(r.peer_generation),static_cast<unsigned long long>(r.incarnation),static_cast<unsigned long long>(r.receive_generation),static_cast<unsigned long long>(r.receive_epoch),static_cast<unsigned long long>(r.receive_revision));ok=append(line,n);
        }
    }
    if(ok){n=std::snprintf(line,sizeof line,"{\"complete\":true,\"records\":%zu}\n",capture.count);ok=append(line,n);}
    std::size_t at=0;unsigned attempts=0;
    while(ok&&at<size){if(++attempts>128){ok=false;break;}ssize_t w=::write(fd,bytes.get()+at,size-at);if(w<0&&errno==EINTR)continue;
        if(w<=0||static_cast<std::size_t>(w)>size-at){ok=false;break;}at+=static_cast<std::size_t>(w);}
    if(!ok)(void)::ftruncate(fd,0);
    const int closed=::close(fd);return ok&&closed==0;
 }
};
std::atomic<Writer*> writer{nullptr};
std::atomic<bool> configured{false};
std::uint64_t now_ms() noexcept {return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
void callback(unsigned event,const HunterRegisters* regs) noexcept {
 const int saved=errno;
 if(auto* w=writer.load(std::memory_order_acquire)){
    w->capture.observe(static_cast<HunterEvent>(event),*regs,w->memory,w->slide,now_ms());
    w->publish(); // Only dispatches once after immutable completion; no file I/O here.
 }
 errno=saved;
}
bool validate(Writer& w) noexcept {
 const auto* h=_dyld_get_image_header(0);if(!h||h->magic!=MH_MAGIC_64||h->cputype!=CPU_TYPE_ARM64)return false;
 const auto* h64=reinterpret_cast<const mach_header_64*>(h);
 if(h64->sizeofcmds>65536||h64->ncmds>256)return false;
 const auto* p=reinterpret_cast<const unsigned char*>(h64)+sizeof(*h64);const auto* end=p+h64->sizeofcmds;
 bool uuid=false,data=false,gap=false;
 constexpr unsigned char expected[16]={0xcc,0xc8,0x30,0x2e,0x3f,0xac,0x5c,0x3f,0xa2,0xbe,0xe2,0x3d,0xd4,0xed,0x32,0x4a};
 for(unsigned i=0;i<h64->ncmds;++i){if(p+8>end)return false;const auto* c=reinterpret_cast<const load_command*>(p);
    if(c->cmdsize<8||c->cmdsize>static_cast<std::size_t>(end-p))return false;
    if(c->cmd==LC_UUID&&c->cmdsize==sizeof(uuid_command))uuid=std::memcmp(reinterpret_cast<const uuid_command*>(p)->uuid,expected,16)==0;
    if(c->cmd==LC_SEGMENT_64&&c->cmdsize>=sizeof(segment_command_64)){
        const auto* s=reinterpret_cast<const segment_command_64*>(p);
        if(s->nsects>(c->cmdsize-sizeof(*s))/sizeof(section_64))return false;
        if(std::strncmp(s->segname,"__DATA",16)==0&&(s->initprot&3)==3&&s->vmaddr<=kCell&&s->vmaddr+s->vmsize>=kCell+8){
            data=true;bool before=false,after=false;const auto* a=reinterpret_cast<const section_64*>(s+1);
            for(unsigned j=0;j<s->nsects;++j){if(a[j].addr<=kCell&&kCell<a[j].addr+a[j].size)return false;
                if(std::strncmp(a[j].sectname,"__bss",16)==0)before=a[j].addr+a[j].size==0x10074c988ULL;
                if(std::strncmp(a[j].sectname,"__common",16)==0)after=a[j].addr==0x10074c9c0ULL;}
            gap=before&&after;
        }
    }p+=c->cmdsize;
 }
 if(!uuid||!data||!gap)return false;
 w.slide=reinterpret_cast<std::uintptr_t>(h)-0x100000000ULL;
 std::uint64_t hash=14695981039346656037ULL;std::array<unsigned char,64> buf{};
 for(unsigned i=0;i<kCodeSize;i+=64){const auto n=std::min<unsigned>(64,kCodeSize-i);if(!w.memory.read(w.slide+kCave+i,buf.data(),n))return false;
    for(unsigned j=0;j<n;++j)hash=(hash^buf[j])*1099511628211ULL;}
 if(hash!=kCodeHash)return false;
 for(const auto& s:kSites){std::uint32_t instruction=0;if(!w.memory.read(w.slide+s.address,&instruction,4)||instruction!=s.instruction)return false;}
 std::uintptr_t cell=1;return w.memory.read(w.slide+kCell,&cell,sizeof cell)&&cell==0;
}
}
void configure(bool enabled,const char* directory,void (*observer)(void*,HunterRecord&) noexcept,void* context) noexcept {
 if(!enabled||configured.exchange(true))return;
 try {auto* w=new Writer(directory);
    if(!w->available()||!validate(*w)){delete w;mhnet_probe::post("hunter.diagnostic","target validation failed; disabled");return;}
    w->capture.presence_observer=observer;w->capture.presence_context=context;
    w->capture.arm(true);writer.store(w,std::memory_order_release);
    mhnet_probe::post("hunter.diagnostic","armed; verified static hooks; 120 seconds");
 }catch(...){mhnet_probe::post("hunter.diagnostic","initialization failed; disabled");}
}
void poll(std::uint64_t now,std::uint64_t generation,bool matched) noexcept {
 const int saved=errno;
 if(auto* w=writer.load(std::memory_order_acquire)){
    const auto before=w->capture.state.load(std::memory_order_acquire);
    w->capture.poll(now,generation,matched);
    const auto after=w->capture.state.load(std::memory_order_acquire);
    if(before==HunterDiagnostic::armed&&after==HunterDiagnostic::acquiring){
        __atomic_store_n(reinterpret_cast<std::uintptr_t*>(w->slide+kCell),reinterpret_cast<std::uintptr_t>(&callback),__ATOMIC_RELEASE);
        mhnet_probe::post("hunter.diagnostic","acquiring; one remote; 120 seconds");
    }
    if(after==HunterDiagnostic::complete){
        // Revoke future acquisition, not callback lifetime. The mandatory loaded dylib's
        // callback code and every published Writer are process-lifetime (never deleted).
        // A trampoline that already acquired a non-null callback may still invoke it:
        // observe() sees complete and returns without changing immutable evidence.
        __atomic_store_n(reinterpret_cast<std::uintptr_t*>(w->slide+kCell),std::uintptr_t{0},__ATOMIC_RELEASE);
        w->publish();
    }
 }
 errno=saved;
}
#ifdef MHNET_HUNTER_TESTING
namespace {Writer* test_writer=nullptr;}
void test_write(const char* directory,bool fill){auto* w=new Writer(directory);test_writer=w;w->capture.arm(true);w->capture.poll(10,7,true);
 if(fill){w->capture.count=HunterDiagnostic::capacity;for(auto& r:w->capture.records){r.event=15;r.notification_name[0]=0xab;r.notification_kind=3;r.result=static_cast<unsigned>(HunterResult::binding_matches_store);}}
 w->capture.poll(10+HunterDiagnostic::window_ms,7,true);w->publish();}
bool test_success(){return test_writer&&test_writer->success.load();}
bool test_late_callback(){
 // Model a callback acquired immediately before revocation. Like production publication,
 // this Writer is deliberately retained for the process lifetime; no actual game cell is used.
 auto* w=new Writer("");w->capture.arm(true);w->capture.poll(10,7,true);w->capture.poll(10+HunterDiagnostic::window_ms,7,true);
 w->queued.store(true); // This test exercises late observation, not storage.
 writer.store(w,std::memory_order_release);
 using Callback=void(*)(unsigned,const HunterRegisters*) noexcept;
 std::atomic<Callback> cell{&callback};
 const Callback acquired=cell.load(std::memory_order_acquire);
 cell.store(nullptr,std::memory_order_release);
 HunterRegisters regs{};const int previous=errno;errno=E2BIG;
 acquired(1,&regs);
 const bool ok=cell.load()==nullptr&&w->capture.state.load()==HunterDiagnostic::complete&&
     w->capture.count==0&&w->capture.finish_reason==1&&errno==E2BIG;
 errno=previous;return ok;
}
bool test_wait(unsigned milliseconds){if(!test_writer)return false;
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(milliseconds);
 while(!test_writer->done.load(std::memory_order_acquire)&&std::chrono::steady_clock::now()<deadline)usleep(1000);
 return test_writer->done.load(std::memory_order_acquire);}
#endif
namespace {
std::atomic<std::uint64_t> error_generation{0};
std::atomic<bool> error_failed{false};
std::uintptr_t error_slide{};
struct AdmissionReason {std::uint64_t generation{},attempt{};std::uintptr_t owner{},dialog{},text{};unsigned result{};bool pending{};};
std::mutex reason_mutex;
AdmissionReason admission_reason;

struct SelectedMessage { std::uintptr_t pointer{}; unsigned bank{},id{},kind{}; };
thread_local SelectedMessage lookup[3],messages[16];
thread_local unsigned message_cursor{};
void error_snapshot(const char* name,std::uintptr_t caller=0,std::uintptr_t text=0) noexcept {
    Memory memory;std::uintptr_t cell=0,object=0;unsigned result=0,flags=0;unsigned char failure=0;
    const bool ok=memory.read(error_slide+0x1006183C0ULL,&cell,8)&&memory.read(cell,&object,8)&&
        memory.read(object+0x2104,&result,4)&&memory.read(object+0x2108,&failure,1)&&memory.read(object+0x1858,&flags,4);
    int id=-1,bank=-1,kind=-1;
    for(unsigned i=0;i<16;++i){const auto& m=messages[(message_cursor+15-i)%16];
        if(text&&m.pointer==text){id=static_cast<int>(m.id);bank=static_cast<int>(m.bank);kind=static_cast<int>(m.kind);break;}}
    const mhnet_probe::Field f[]={{"native_gen",static_cast<long long>(error_generation.load())},
        {"result",result},{"error_flag",failure},{"room_flags",flags},{"reads_ok",ok},
        {"caller",static_cast<long long>(caller?caller-error_slide:0)},
        {"text",static_cast<long long>(text)},{"message",id},{"bank",bank},{"resource",kind}};
    mhnet_probe::post(name,f);
}
void error_callback(unsigned event,HunterRegisters* regs) noexcept {
    struct ErrnoGuard {int value=errno;~ErrnoGuard(){errno=value;}} guard;
    if(!regs)return;
    const Site* site=nullptr;for(const auto& s:kErrorSites)if(s.event==event)site=&s;
    if(!site)return;
    Memory memory;std::uint32_t instruction=0;
    // Displaced STR encoding is recovered from the pinned metadata below.
    if(event==120){
        std::lock_guard<std::mutex> lock(reason_mutex);
        auto& a=admission_reason;
        a.generation=error_generation.load();a.owner=regs->x[19];a.result=0;a.dialog=0;a.text=0;
        if(a.attempt!=UINT64_MAX)++a.attempt;else a.owner=0; // Fail closed on counter exhaustion.
        a.pending=a.owner!=0;
        error_failed.store(false);
        return;
    }
    if(event==103){
        bool consumed=false;std::uint64_t attempt=0;
        {std::lock_guard<std::mutex> lock(reason_mutex);auto& a=admission_reason;
         std::uintptr_t selected=0;
         if(a.result==0x8072 && a.generation==error_generation.load() && a.dialog==regs->x[19] && a.text &&
            memory.read(a.dialog+0x20,&selected,8) && selected==a.text){
            attempt=a.attempt;a.result=0;a.dialog=0;a.text=0;consumed=true;}}
        if(consumed){const mhnet_probe::Field f[]={{"native_gen",static_cast<long long>(error_generation.load())},
            {"attempt",static_cast<long long>(attempt)}};mhnet_probe::post("admission.reason_presented",f);}
        return;
    }
    if(event<100){
        constexpr std::uint32_t originals[]={0xb921050a,0xb9210669,0xb9210669,0xb9210509,0xb9210669,0xb9210669,0xb92106c9,0xb9210697,0xb9210669,0xb9210669,0xb9210669,0xb9210669,0xb9210669,0xb9210669,0xb9210669,0xb9210669,0xb9210509,0xb9210669};
        instruction=originals[event-1];
        const auto object=regs->x[(instruction>>5)&31];
        const auto next=static_cast<unsigned>(regs->x[instruction&31]);
        if(event==5){
            {std::lock_guard<std::mutex> lock(reason_mutex);auto& a=admission_reason;
             if(a.generation==error_generation.load() && a.generation && a.attempt && a.owner==object && a.pending){
                a.pending=false;a.result=(next&0x8000)?next:0;a.dialog=0;a.text=0;}}
            error_failed.store(next==0x8072);
            const mhnet_probe::Field f[]={{"native_gen",static_cast<long long>(error_generation.load())},
                {"result",next},{"callback",0x10022B94CULL}};
            mhnet_probe::post("admission.complete",f);
        }
        if(!error_failed.load())return;
        unsigned old=0;unsigned char failure=0;
        const bool ok=memory.read(object+0x2104,&old,4)&&memory.read(object+0x2108,&failure,1);
        const mhnet_probe::Field f[]={{"native_gen",static_cast<long long>(error_generation.load())},
            {"site",static_cast<long long>(site->address)},{"object",static_cast<long long>(object)},
            {"old",old},{"next",next},{"error_flag",failure},{"reads_ok",ok}};
        mhnet_probe::post("admission.result_write",f,"before displaced STR; original instruction follows");
        return;
    }
    if(!error_failed.load())return;
    if(event>=110){
        const unsigned kind=(event-110)/2;
        if((event&1)==0){lookup[kind]={0,static_cast<unsigned>(regs->x[1]),static_cast<unsigned>(regs->x[2]),kind};}
        else {auto m=lookup[kind];m.pointer=regs->x[0];messages[message_cursor++%16]=m;}
        return;
    }
    std::uintptr_t caller=0;(void)memory.read(regs->sp-16,&caller,8);
    // Only the two verified common hall-admission Dialog callers. The original
    // result/error flags and callbacks are never edited, and all other errors fall through.
    if(event==101 && (caller-error_slide==0x1002310FCULL || caller-error_slide==0x10042B8ECULL)){
        AdmissionReason saved;
        {std::lock_guard<std::mutex> lock(reason_mutex);saved=admission_reason;}
        std::uintptr_t got=0,owner=0;unsigned char failure=0;
        const bool active=saved.generation && saved.generation==error_generation.load() && saved.attempt && saved.result==0x8072 &&
            memory.read(error_slide+0x1006183C0ULL,&got,8)&&memory.read(got,&owner,8)&&owner==saved.owner&&
            memory.read(owner+0x2108,&failure,1)&&failure;
        const SelectedMessage* selected=nullptr;
        for(unsigned i=0;i<16;++i){const auto& m=messages[(message_cursor+15-i)%16];if(m.pointer==regs->x[2]){selected=&m;break;}}
        const bool lobby=caller-error_slide==0x1002310FCULL;
        const bool generic=selected && selected->bank==0 &&
            (lobby?selected->kind==1&&selected->id==0x4F0:selected->kind==2&&selected->id==0x50);
        const bool full=selected && selected->bank==0 &&
            (lobby?selected->kind==0&&selected->id==0x25E:selected->kind==2&&selected->id==0x4D);
        std::uintptr_t replacement=full?regs->x[2]:0;
        if(active && generic){
            if(lobby){std::uintptr_t lb=0;
                if(memory.read(error_slide+0x100618400ULL,&got,8)&&memory.read(got,&lb,8)&&lb)
                    replacement=reinterpret_cast<std::uintptr_t(*)(std::uintptr_t,unsigned)>(error_slide+0x10021EDC0ULL)(lb,0x25E);
            }else replacement=reinterpret_cast<std::uintptr_t(*)(std::uintptr_t,unsigned,unsigned)>(error_slide+0x100435230ULL)(0,0,0x4D);
        }
        if(active && replacement && (generic||full)){
            bool applied=false;
            {std::lock_guard<std::mutex> lock(reason_mutex);auto& a=admission_reason;
             if(a.generation==saved.generation && a.attempt==saved.attempt && a.owner==saved.owner && a.result==0x8072){
                regs->x[2]=replacement;a.dialog=regs->x[0];a.text=replacement;applied=true;}}
            if(applied){const mhnet_probe::Field f[]={{"native_gen",static_cast<long long>(saved.generation)},
                {"attempt",static_cast<long long>(saved.attempt)},{"reason",saved.result},{"changed_text",generic}};
                mhnet_probe::post("admission.reason_selected",f);}
        }
    }
    error_snapshot(event==101?"admission.dialog":"admission.message_dialog",caller,regs->x[event==101?2:1]);
}
}
void error_scope(std::uint64_t generation) noexcept {
    std::lock_guard<std::mutex> lock(reason_mutex);
    if(error_generation.exchange(generation)!=generation){error_failed.store(false);admission_reason={};admission_reason.generation=generation;}
}
void error_cancel() noexcept {
    std::lock_guard<std::mutex> lock(reason_mutex);admission_reason.result=0;admission_reason.dialog=0;admission_reason.text=0;admission_reason.pending=false;
}
void error_teardown() noexcept {if(error_failed.load())error_snapshot("admission.matchEnd");}
void configure_error_observer() noexcept {
    static bool attempted=false;if(attempted)return;attempted=true;
    Writer validation("");
    if(!validate(validation)){mhnet_probe::post("admission.observer","target validation failed; no diagnostic cell written");return;}
    error_slide=validation.slide;Memory memory;std::uint64_t hash=14695981039346656037ULL;
    std::array<unsigned char,64> bytes{};
    for(unsigned i=0;i<kErrorCodeSize;i+=64){auto n=std::min<unsigned>(64,kErrorCodeSize-i);
        if(!memory.read(error_slide+0x1000030A0ULL+i,bytes.data(),n))return;
        for(unsigned j=0;j<n;++j)hash=(hash^bytes[j])*1099511628211ULL;}
    if(hash!=kErrorCodeHash){mhnet_probe::post("admission.observer","observer code hash mismatch");return;}
    for(const auto& s:kErrorSites){std::uint32_t v=0;if(!memory.read(error_slide+s.address,&v,4)||v!=s.instruction)return;}
    std::uintptr_t cell=1;if(!memory.read(error_slide+0x10074C998ULL,&cell,8)||cell!=0)return;
    __atomic_store_n(reinterpret_cast<std::uintptr_t*>(error_slide+0x10074C998ULL),reinterpret_cast<std::uintptr_t>(&error_callback),__ATOMIC_RELEASE);
    mhnet_probe::post("admission.observer","installed; scoped admission reason and final-text observations");
}
} // namespace mhnet_hunter

// Isolated ARM64 verification of the embedded focus-cursor producer.
// Usage: focus_cursor_unicorn COMMON_EXECUTABLE STANDALONE_HELPER_BLOB
// Executes only the producer/calculator, helper and unchanged sprite generators.
// Packet-buffer accessors are synthetic; no game entry point or OS API executes.
#include <unicorn/unicorn.h>
#include <unicorn/arm64.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<uint8_t>;
constexpr uint64_t imageBase = 0x100000000, helperAddress = 0x10049ED00;
constexpr uint64_t hookAddress = 0x1003698BC, returnAddress = 0x1003698C0;
constexpr uint64_t geometryBase = 0x1061007E0, cockpit = 0x106200000;
constexpr uint64_t stackBase = 0x200000000, entrySp = stackBase + 0x8000;
constexpr uint64_t resourceSlot = 0x106300000, resource = 0x106301000;
constexpr uint64_t geSlot = 0x106300100, geObject = 0x106310000;
constexpr uint64_t packetBase = 0x1063A0000, stopAddress = imageBase + 0x1000;
unsigned checks = 0, producerCases = 0, helperCases = 0, redCases = 0, whiteCases = 0;
std::string context;
void require(bool condition, const std::string& reason) {
    ++checks;
    if (!condition) throw std::runtime_error(context + ": " + reason);
}
void ok(uc_err error) {
    if (error) throw std::runtime_error(context + ": " + uc_strerror(error));
}
Bytes file(const char* path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error(std::string("cannot read ") + path);
    return Bytes(std::istreambuf_iterator<char>(stream), {});
}
uint32_t bits(float value) { uint32_t result; std::memcpy(&result, &value, 4); return result; }
int xr(unsigned n) { return n == 29 ? UC_ARM64_REG_X29 : n == 30 ? UC_ARM64_REG_X30 : UC_ARM64_REG_X0 + n; }
float product(float a, float b) { volatile float result = a * b; return result; }
float sum(float a, float b) { volatile float result = a + b; return result; }
uint16_t packed(float value) { return static_cast<uint16_t>(static_cast<int32_t>(value)); }
uint16_t half(const Bytes& bytes, size_t offset) { uint16_t value; std::memcpy(&value, bytes.data() + offset, 2); return value; }

struct Geometry {
    float x, y, width, height, scaleX, scaleY, alternateX, alternateY;
    float alternateWidth, alternateHeight, pivotX, pivotY;
    uint32_t orientation;
};
constexpr std::array<Geometry, 11> geometries{{
    {0,282,200,100,1,1,-129,-352,48,324,160,125,0},
    {24,296,76,76,1,1,-129,-352,48,324,36,36,0},
    {76,296,76,76,1,1,-129,-352,48,324,36,36,0},
    {124,296,76,76,1,1,-129,-352,48,324,36,36,0},
    {-40,-40,40,40,-1,-1,-160,-160,40,40,20,20,0},
    {0,-40,40,40,-1,-1,120,-160,40,40,20,20,3},
    {-40,0,40,40,-1,-1,-160,120,40,40,20,20,2},
    {0,0,40,40,-1,-1,120,120,40,40,20,20,5},
    {-2,-2,80,80,-1,-1,120,120,40,40,40,40,0},
    {8,8,60,60,1,1,120,120,40,40,30,30,5},
    {13,13,50,50,1,1,120,120,40,40,25,25,5}
}};
struct Profile { const char* name; float scale, left, top; };
const std::array<Profile, 11> profiles{{
    {"iphone11-xr",1,88,0}, {"iphone11pro",1.6f,132,0},
    {"iphone12-14",1.6f,141,0}, {"iphone14pro-15",1.6f,177,0},
    {"iphone14-15-promax",1.764f,177,0}, {"iphone16-17",1.6f,177,0},
    {"ipad-air-m2",1.6f,141,0}, {"zero-insets",1.6f,0,0},
    {"fractional-asymmetric",1.5f,31.25f,17.75f},
    {"small-scale",0.75f,4.5f,3.25f}, {"large-scale",2,200,64}
}};

struct Sprite {
    uint16_t x, y;
    int32_t width, height;
    uint32_t red, green, blue, atlas;
    uint8_t alpha, orientation;
    Bytes packet;
};

struct Guest {
    uc_engine* engine = nullptr;
    uc_hook codeHook = 0, writeHook = 0;
    bool recordWrites = false, captureSprites = false;
    uint64_t packetCursor = packetBase;
    std::vector<std::pair<uint64_t, unsigned>> writes;
    std::vector<Sprite> sprites;
    std::string callbackError;

    Guest(const Bytes& image, const Bytes& helper, bool patched) {
        ok(uc_open(UC_ARCH_ARM64, UC_MODE_ARM, &engine));
        ok(uc_mem_map(engine, imageBase, (image.size()+4095)&~size_t(4095), UC_PROT_ALL));
        write(imageBase, image.data(), image.size());
        ok(uc_mem_map(engine, 0x106000000, 0x400000, UC_PROT_ALL));
        ok(uc_mem_map(engine, stackBase, 0x10000, UC_PROT_ALL));
        if (patched) {
            write(helperAddress, helper.data(), helper.size());
            const int64_t displacement = static_cast<int64_t>(helperAddress) - static_cast<int64_t>(hookAddress);
            require(displacement % 4 == 0 && displacement >= -(1LL<<27) && displacement < (1LL<<27), "hook branch reachability");
            word(hookAddress, 0x14000000U | (static_cast<uint32_t>(displacement/4)&0x3FFFFFFU));
        }
        reg(UC_ARM64_REG_CPACR_EL1, 3ULL<<20);
        write64(0x100618158, resourceSlot); write64(resourceSlot, resource);
        write64(0x1006182C0, geSlot); write64(geSlot, geObject);
        ok(uc_hook_add(engine, &codeHook, UC_HOOK_CODE, reinterpret_cast<void*>(code), this, 1, 0));
        ok(uc_hook_add(engine, &writeHook, UC_HOOK_MEM_WRITE, reinterpret_cast<void*>(memoryWrite), this, 1, 0));
    }
    ~Guest() { if (engine) uc_close(engine); }
    Guest(const Guest&) = delete;
    Guest& operator=(const Guest&) = delete;
    void write(uint64_t address, const void* value, size_t size) { ok(uc_mem_write(engine, address, value, size)); }
    void word(uint64_t address, uint32_t value) { write(address, &value, 4); }
    void write64(uint64_t address, uint64_t value) { write(address, &value, 8); }
    void scalar(uint64_t address, float value) { word(address, bits(value)); }
    Bytes read(uint64_t address, size_t size) {
        Bytes result(size); ok(uc_mem_read(engine, address, result.data(), size)); return result;
    }
    uint64_t reg(int number) { uint64_t value=0; ok(uc_reg_read(engine, number, &value)); return value; }
    void reg(int number, uint64_t value) { ok(uc_reg_write(engine, number, &value)); }
    void single(int number, float value) { ok(uc_reg_write(engine, number, &value)); }
    static void memoryWrite(uc_engine*, uc_mem_type, uint64_t address, int size, int64_t, void* user) {
        auto& guest = *static_cast<Guest*>(user);
        if (guest.recordWrites) guest.writes.emplace_back(address, static_cast<unsigned>(size));
    }
    static void code(uc_engine*, uint64_t address, uint32_t, void* user) {
        auto& guest = *static_cast<Guest*>(user);
        try {
            if (address == 0x100208DFC) {
                guest.reg(xr(0), guest.packetCursor);
                guest.reg(UC_ARM64_REG_PC, guest.reg(xr(30)));
            } else if (address == 0x100208E10) {
                if (guest.captureSprites) {
                    require(!guest.sprites.empty(), "packet setter has sprite");
                    guest.sprites.back().packet = guest.read(guest.packetCursor, 0x60);
                    require(guest.reg(xr(1)) == guest.packetCursor + 0x60, "six-vertex packet size");
                }
                guest.packetCursor = guest.reg(xr(1));
                guest.reg(UC_ARM64_REG_PC, guest.reg(xr(30)));
            } else if (guest.captureSprites && (address == 0x100378D14 || address == 0x10037CE80)) {
                auto args = guest.read(guest.reg(UC_ARM64_REG_SP), 12);
                uint32_t atlas; std::memcpy(&atlas, args.data()+4, 4);
                guest.sprites.push_back({static_cast<uint16_t>(guest.reg(xr(1))), static_cast<uint16_t>(guest.reg(xr(2))),
                    static_cast<int32_t>(guest.reg(xr(3))), static_cast<int32_t>(guest.reg(xr(4))),
                    static_cast<uint32_t>(guest.reg(xr(5))), static_cast<uint32_t>(guest.reg(xr(6))),
                    static_cast<uint32_t>(guest.reg(xr(7))), atlas, args[0],
                    static_cast<uint8_t>(address == 0x100378D14 ? args[8] : 0), {}});
            }
        } catch (const std::exception& error) { guest.callbackError=error.what(); uc_emu_stop(guest.engine); }
    }
    void run(uint64_t from, uint64_t to, unsigned count=20000) {
        callbackError.clear(); ok(uc_emu_start(engine, from, to, 1000000, count));
        if (!callbackError.empty()) throw std::runtime_error(callbackError);
        require(reg(UC_ARM64_REG_PC)==to, "execution reaches exact return");
    }
    void initialize(const Profile& profile) {
        scalar(resource+0x16D0, profile.scale);
        scalar(0x1061092E0, profile.left); scalar(0x1061092E4, profile.top);
        Bytes descriptors(0x4D0);
        for (size_t i=0;i<descriptors.size();++i) descriptors[i]=static_cast<uint8_t>(i*17+9);
        write(cockpit+0x2888, descriptors.data(), descriptors.size());
        for (unsigned i=0;i<geometries.size();++i) {
            const auto address=geometryBase+(85+i)*0x80; const auto& g=geometries[i];
            Bytes initial(0x80,0xA7); write(address,initial.data(),initial.size()); word(address,97);
            const std::array<unsigned,12> offsets{{0x10,0x14,0x20,0x24,0x30,0x34,0x40,0x44,0x50,0x54,0x60,0x64}};
            const std::array<float,12> values{{g.x,g.y,g.width,g.height,g.scaleX,g.scaleY,g.alternateX,g.alternateY,g.alternateWidth,g.alternateHeight,g.pivotX,g.pivotY}};
            for (unsigned j=0;j<offsets.size();++j) scalar(address+offsets[j],values[j]);
            word(address+0x70,g.orientation);
        }
        Bytes stackBytes(0x200,0x5A); write(entrySp,stackBytes.data(),stackBytes.size());
        write64(entrySp+0x18,cockpit+0x28B4);
        reg(UC_ARM64_REG_SP,entrySp);
        reg(xr(19),cockpit+0x28C2); reg(xr(20),geometryBase+85*0x80);
        reg(xr(21),cockpit+0x28BE); reg(xr(22),cockpit+0x28C0); reg(xr(23),0);
        reg(xr(24),bits(1)); reg(xr(25),cockpit+0x28B6); reg(xr(26),cockpit+0x28B8);
        reg(xr(27),cockpit+0x28BA); reg(xr(28),cockpit+0x28BC);
    }
    void produce() { reg(xr(23),0); reg(xr(20),geometryBase+85*0x80); run(0x10036987C,0x1003698CC); }
    Bytes descriptor(unsigned ordinal) { return read(cockpit+0x2888+ordinal*0x70,0x70); }
    void beginSprites() { sprites.clear(); packetCursor=packetBase; captureSprites=true; reg(UC_ARM64_REG_SP,entrySp); }
    void red(float interpolation, float alpha, int x=640, int y=360) {
        beginSprites(); reg(xr(0),cockpit); reg(xr(1),static_cast<uint32_t>(x)); reg(xr(2),static_cast<uint32_t>(y)); reg(xr(30),stopAddress);
        single(UC_ARM64_REG_S0,interpolation); single(UC_ARM64_REG_S1,alpha);
        run(0x10039CB10,stopAddress); captureSprites=false;
    }
    void white(unsigned target) {
        beginSprites(); const auto cursor=descriptor(8); const auto targetAddress=cockpit+0x2888+target*0x70;
        reg(xr(19),cockpit); reg(xr(22),targetAddress+0x2C); reg(xr(23),targetAddress+0x2E);
        word(entrySp+0x34,half(cursor,0x2C)); word(entrySp+0x38,half(cursor,0x2E));
        word(entrySp+0x3C,half(cursor,0x32)); word(entrySp+0x40,half(cursor,0x30));
        run(0x100389F44,0x100389F90); captureSprites=false;
    }
};

uint16_t interpolated(uint16_t a, uint16_t b, float t, int external) {
    const auto difference=static_cast<int32_t>(a)-static_cast<int32_t>(b);
    const auto value=static_cast<int32_t>(sum(static_cast<float>(b),product(static_cast<float>(difference),t)));
    return static_cast<uint16_t>(external+value);
}
void checkPacket(const Sprite& sprite, uint32_t color) {
    require(sprite.packet.size()==0x60,"actual quad emitted six vertices");
    for (unsigned i=0;i<6;++i) {
        uint32_t actualColor; std::memcpy(&actualColor,sprite.packet.data()+i*16+4,4);
        require(actualColor==color,"packed vertex color/alpha");
        require(half(sprite.packet,i*16+8)==sprite.x || half(sprite.packet,i*16+8)==static_cast<uint16_t>(sprite.x+sprite.width),"vertex X boundary");
        require(half(sprite.packet,i*16+10)==sprite.y || half(sprite.packet,i*16+10)==static_cast<uint16_t>(sprite.y+sprite.height),"vertex Y boundary");
    }
}
void producerMatrix(Guest& reference, Guest& patched, Guest& zero) {
    for (const auto& profile:profiles) {
        context=std::string("producer ")+profile.name;
        reference.initialize(profile); patched.initialize(profile);
        auto local=profile;local.left=local.top=0;zero.initialize(local);
        const auto geometryBefore=patched.read(geometryBase+85*0x80,11*0x80);
        reference.produce(); patched.produce(); zero.produce(); ++producerCases;
        require(patched.read(geometryBase+85*0x80,11*0x80)==geometryBefore,"geometry/source fields immutable");
        for (unsigned i=0;i<11;++i) {
            const auto a=reference.descriptor(i),b=patched.descriptor(i),z=zero.descriptor(i);
            const bool cursor=i>=4 && i<=8;
            for (unsigned offset=0;offset<0x70;++offset) {
                const bool position=(offset>=0x2C && offset<0x30)||(offset>=0x34 && offset<0x38);
                require(b[offset]==(cursor&&position?z[offset]:a[offset]),"only cursor A/B positions change");
            }
            const auto& g=geometries[i]; const float left=cursor?0:profile.left,top=cursor?0:profile.top;
            require(half(b,0x2C)==packed(sum(left,product(g.x,profile.scale))),"primary X float32/truncation");
            require(half(b,0x2E)==packed(sum(top,product(g.y,profile.scale))),"primary Y float32/truncation");
            require(half(b,0x30)==packed(product(g.width,profile.scale)),"primary width preserved");
            require(half(b,0x32)==packed(product(g.height,profile.scale)),"primary height preserved");
            require(half(b,0x34)==packed(sum(left,product(cursor?g.alternateX:g.x,profile.scale))),"alternate X float32/truncation");
            require(half(b,0x36)==packed(sum(top,product(cursor?g.alternateY:g.y,profile.scale))),"alternate Y float32/truncation");
            require(half(b,0x38)==half(a,0x38) && half(b,0x3A)==half(a,0x3A),"alternate dimensions preserved");
        }
        const auto first=patched.read(cockpit+0x2888,0x4D0); patched.produce();
        require(patched.read(cockpit+0x2888,0x4D0)==first,"reinitialization idempotence");
        std::vector<float> times{0,std::nextafter(0.0f,1.0f),0.125f,0.25f,0.5f,0.75f,0.875f,std::nextafter(1.0f,0.0f),1};
        float normal=0;
        for (unsigned step=0;step<7;++step) {
            normal=std::min(1.0f,sum(normal,1.0f/7.0f));
            times.push_back(normal);
        }
        for (float t:times) for (float alpha:{0.0f,0.25f,0.5f,1.0f}) {
            context=std::string("red ")+profile.name+" t="+std::to_string(t)+" alpha="+std::to_string(alpha);
            patched.red(t,alpha); zero.red(t,alpha); ++redCases;
            require(patched.sprites.size()==4 && zero.sprites.size()==4,"all four red quarters emitted");
            for (unsigned q=0;q<4;++q) {
                const auto d=patched.descriptor(4+q); const auto& sprite=patched.sprites[q];
                require(sprite.x==interpolated(half(d,0x2C),half(d,0x34),t,640),"original unsigned X interpolation retained");
                require(sprite.y==interpolated(half(d,0x2E),half(d,0x36),t,360),"original unsigned Y interpolation retained");
                require(sprite.width==static_cast<int16_t>(half(d,0x30)) && sprite.height==static_cast<int16_t>(half(d,0x32)),"red dimensions retained");
                require(sprite.atlas==600 && sprite.red==255 && sprite.green==0 && sprite.blue==0,"red artwork/RGB retained");
                require(sprite.orientation==std::array<unsigned,4>{{0,1,2,5}}[q],"red draw orientation retained");
                require(sprite.alpha==static_cast<uint8_t>(product(alpha,255)),"dynamic alpha retained");
                require(sprite.packet==zero.sprites[q].packet,"actual red vertices/UVs equal zero-anchor original path");
                checkPacket(sprite,(uint32_t(sprite.alpha)<<24)|255U);
            }
        }
        for (unsigned target:{1U,2U,3U}) {
            context=std::string("white ")+profile.name+" target="+std::to_string(target);
            patched.white(target); ++whiteCases;
            require(patched.sprites.size()==1,"one white cursor emitted");
            const auto d=patched.descriptor(target),c=patched.descriptor(8); const auto& sprite=patched.sprites[0];
            require(sprite.x==static_cast<uint16_t>(half(d,0x2C)+half(c,0x2C)),"white X adds local offset to anchored target");
            require(sprite.y==static_cast<uint16_t>(half(d,0x2E)+half(c,0x2E)),"white Y adds local offset to anchored target");
            require(sprite.width==half(c,0x30) && sprite.height==half(c,0x32),"white dimensions retained");
            require(sprite.atlas==604 && sprite.red==255 && sprite.green==255 && sprite.blue==255 && sprite.alpha==255,"white artwork/color/alpha retained");
            checkPacket(sprite,0xFFFFFFFFU);
        }
    }
}

void helperStateMatrix(Guest& reference, Guest& patched) {
    // Accepted records, neighboring records, exact-address/offset mismatches,
    // anchor mismatch, both scale guards, high-bit variants, and offset wrapping.
    for (unsigned flags=0;flags<16;++flags) for (unsigned variant=0;variant<27;++variant) {
        context="helper flags="+std::to_string(flags)+" variant="+std::to_string(variant);
        const Profile p{"state",1.6f,141,0};
        for (auto guest:{&reference,&patched}) {
            guest->initialize(p);
            for (unsigned n=0;n<31;++n) guest->reg(xr(n),0x1234567800000000ULL+n*0x1020304ULL);
            for (unsigned n=0;n<32;++n) {
                std::array<uint64_t,2> value{{0xAA55123400000000ULL+n,0xFEDCBA9876543210ULL-n}};
                ok(uc_reg_write(guest->engine,UC_ARM64_REG_Q0+n,value.data()));
            }
            unsigned ordinal=variant<11?variant:4;
            uint64_t offset=ordinal*0x70,address=geometryBase+(85+ordinal)*0x80;
            if (variant==11) offset+=4;
            if (variant==12) address+=0x80;
            if (variant==13) offset=0x230;
            if (variant==14) guest->word(address,98);
            if (variant==15) guest->word(address,0x80000061U);
            if (variant==16) guest->scalar(address+0x30,1);
            if (variant==17) guest->scalar(address+0x34,1);
            if (variant==18) guest->word(address+0x30,0xBF800001U);
            if (variant==19) guest->word(address+0x34,0x7FC00000U);
            if (variant==20) offset=0;
            if (variant==21) offset=0x1BF;
            if (variant==22) offset=0x381;
            if (variant==23) offset=UINT64_MAX-0x30;
            if (variant==24) address=geometryBase+93*0x80;
            if (variant==25) address-=4;
            if (variant==26) guest->word(address+0x34,0xBF800001U);
            guest->reg(xr(20),address); guest->reg(xr(23),offset);
            guest->reg(xr(19),cockpit+0x28C2); guest->reg(xr(21),cockpit+0x28BE);
            guest->reg(xr(22),cockpit+0x28C0); guest->reg(xr(25),cockpit+0x28B6);
            guest->reg(xr(26),cockpit+0x28B8); guest->reg(xr(27),cockpit+0x28BA); guest->reg(xr(28),cockpit+0x28BC);
            guest->reg(UC_ARM64_REG_SP,entrySp); guest->reg(UC_ARM64_REG_NZCV,uint64_t(flags)<<28);
            guest->writes.clear(); guest->recordWrites=true;
            guest->run(hookAddress,returnAddress); guest->recordWrites=false;
        }
        ++helperCases;
        for (unsigned n=0;n<31;++n) require(reference.reg(xr(n))==patched.reg(xr(n)),"all general registers incl displaced X23");
        require(reference.reg(UC_ARM64_REG_SP)==patched.reg(UC_ARM64_REG_SP),"entry SP restored");
        require(reference.reg(UC_ARM64_REG_NZCV)==patched.reg(UC_ARM64_REG_NZCV),"all NZCV combinations restored");
        for (unsigned n=0;n<32;++n) {
            std::array<uint64_t,2> a{},b{}; ok(uc_reg_read(reference.engine,UC_ARM64_REG_Q0+n,a.data()));ok(uc_reg_read(patched.engine,UC_ARM64_REG_Q0+n,b.data()));
            require(a==b,"all complete SIMD registers restored");
        }
        require(reference.read(entrySp,0x200)==patched.read(entrySp,0x200),"caller stack bytes untouched");
        require(reference.read(geometryBase+85*0x80,11*0x80)==patched.read(geometryBase+85*0x80,11*0x80),"geometry memory immutable");
        const bool accepted=variant>=4 && variant<=8;
        const unsigned ordinal=accepted?variant:4;
        const std::array<uint64_t,4> allowed{{cockpit + 0x28B4 + ordinal*0x70,cockpit + 0x28B6 + ordinal*0x70,cockpit + 0x28BC + ordinal*0x70,cockpit + 0x28BE + ordinal*0x70}};
        unsigned coordinateWrites=0;
        for (const auto& write:patched.writes) {
            if (write.first>=entrySp-0x200 && write.first+write.second<=entrySp) continue;
            bool permitted=false;
            for (auto address:allowed) if (accepted && write.first==address && write.second==2) permitted=true;
            require(permitted,"only four authorized halfword writes outside private stack"); ++coordinateWrites;
        }
        require(coordinateWrites==(accepted?4U:0U),"exact guarded coordinate write count");
        if (!accepted) require(reference.read(cockpit+0x2888,0x4D0)==patched.read(cockpit+0x2888,0x4D0),"all rejected descriptors unchanged");
    }
}

void renderBoundaryMatrix(Guest& patched, Guest& zero) {
    const Profile p{"boundary",1.6f,141,0}, z{"boundary-zero",1.6f,0,0};
    patched.initialize(p);zero.initialize(z);patched.produce();zero.produce();
    for (int x:{-65537,-32768,-1,0,32767,65535,65536})
        for (int y:{-32768,-32767,-32703,0,32702,32703,65536})
            for (float t:{0.0f,0.5f,1.0f}) {
                context="vertex wrap/culling x="+std::to_string(x)+" y="+std::to_string(y)+" t="+std::to_string(t);
                patched.red(t,0.5f,x,y);zero.red(t,0.5f,x,y);++redCases;
                require(patched.sprites.size()==zero.sprites.size(),"original culling decision retained");
                require(patched.sprites.empty() || patched.sprites.size()==4,"complete red cursor or original cull");
                for (unsigned q=0;q<patched.sprites.size();++q) {
                    const auto d=patched.descriptor(4+q);const auto& s=patched.sprites[q];
                    require(s.x==interpolated(half(d,0x2C),half(d,0x34),t,x),"boundary packed X");
                    require(s.y==interpolated(half(d,0x2E),half(d,0x36),t,y),"boundary packed Y");
                    require(s.packet==zero.sprites[q].packet,"boundary vertices/UVs retain original semantics");
                }
            }
}
} // namespace

int main(int argc,char** argv) {
    try {
        context="arguments";require(argc==3,"COMMON_EXECUTABLE STANDALONE_HELPER_BLOB required");
        const auto image=file(argv[1]),helper=file(argv[2]);
        require(!helper.empty() && helper.size()%4==0,"aligned standalone helper");
        require(helper.size()<=0x300,"helper remains inside independently audited extension capacity");
        Guest reference(image,helper,false),patched(image,helper,true),zero(image,helper,false);
        producerMatrix(reference,patched,zero); helperStateMatrix(reference,patched);renderBoundaryMatrix(patched,zero);
        std::cout<<checks<<" isolated ARM64 checks PASS; "<<producerCases<<" profile producer cases, "<<helperCases
                 <<" helper state/guard cases, "<<redCases<<" red renderer cases, "<<whiteCases<<" white renderer cases\n";
    } catch (const std::exception& error) { std::cerr<<error.what()<<"\n"; return 1; }
}

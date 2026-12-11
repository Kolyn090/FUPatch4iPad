// Offline, isolated helper/converter verification. No game entry point or OS calls.
#include <unicorn/unicorn.h>
#include <unicorn/arm64.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

constexpr uint64_t base=0x100000000, hook=0x1003A35D0, table=0x1061007E0;
constexpr uint64_t compact=0x106109160, dest=0x10610D000, stack=0x200000000;
using Bytes=std::vector<uint8_t>;
unsigned checks=0;
void require(bool b) { ++checks; if(!b) throw std::runtime_error("assertion " + std::to_string(checks)); }
void ok(uc_err e) { if(e) throw std::runtime_error(uc_strerror(e)); }
Bytes file(const char* p) { std::ifstream f(p,std::ios::binary); if(!f) throw std::runtime_error(p); return Bytes(std::istreambuf_iterator<char>(f),{}); }
uint32_t bits(float f) { uint32_t v; std::memcpy(&v,&f,4); return v; }
int xr(int n) { return n==29 ? UC_ARM64_REG_X29 : n==30 ? UC_ARM64_REG_X30 : UC_ARM64_REG_X0+n; }
struct Guest {
 uc_engine* u=nullptr;
 Guest(const Bytes& image,const Bytes& helper,bool patched) {
  ok(uc_open(UC_ARCH_ARM64,UC_MODE_ARM,&u));
  ok(uc_mem_map(u,base,(image.size()+4095)&~size_t(4095),UC_PROT_ALL));
  ok(uc_mem_write(u,base,image.data(),image.size()));
  ok(uc_mem_map(u,0x106000000,0x400000,UC_PROT_ALL));
  ok(uc_mem_map(u,stack,0x10000,UC_PROT_ALL));
  if(patched) {
   write(0x10049E900,helper.data(),200);
   write(0x10049EB00,helper.data()+0x200,120);
   write(0x10049EC00,helper.data()+0x300,104);
   word(hook,0x1403ECCC);
  }
  // Original scalar getter is the only external call made by the exercised converter.
  // Return an explicitly chosen synthetic 1.5 global scale, with no host/game state.
  word(0x100359D8C,0x1E2F1000); // fmov s0, #1.5
  word(0x100359D90,0xD65F03C0);
  reg(UC_ARM64_REG_CPACR_EL1,3ULL<<20);
  reg(UC_ARM64_REG_SP,stack+0x8000);
  float anchors[2]={2300,0};write(0x106109300,anchors,sizeof anchors);
 }
 ~Guest() { if(u) uc_close(u); }
 void write(uint64_t a,const void* p,size_t n) { ok(uc_mem_write(u,a,p,n)); }
 void word(uint64_t a,uint32_t v) { write(a,&v,4); }
 void scalar(uint64_t a,float v) { word(a,bits(v)); }
 void reg(int r,uint64_t v) { ok(uc_reg_write(u,r,&v)); }
 uint64_t reg(int r) { uint64_t v=0;ok(uc_reg_read(u,r,&v));return v; }
 template<size_t N> std::array<uint8_t,N> read(uint64_t a) { std::array<uint8_t,N> b{};ok(uc_mem_read(u,a,b.data(),N));return b; }
 void run(uint64_t from,uint64_t to) { ok(uc_emu_start(u,from,to,1000000,2000));require(reg(UC_ARM64_REG_PC)==to); }
 void records(unsigned index,uint32_t type,uint32_t id=0x800,uint32_t aa=528,uint32_t ab=528,uint32_t flags=0x10001) {
  auto g=table+index*128;
  word(g,type);scalar(g+0x10,-51);scalar(g+0x14,196);
  scalar(g+0x20,51);scalar(g+0x24,81);scalar(g+0x30,1);scalar(g+0x34,1);
  scalar(g+0x40,-51);scalar(g+0x44,16);scalar(g+0x50,51);scalar(g+0x54,81);
  scalar(g+0x60,25.5);scalar(g+0x64,40.5);
  word(compact,id);word(compact+4,aa);word(compact+8,ab);word(compact+12,index);word(compact+16,flags);
  scalar(compact+32,51);scalar(compact+36,81);
 }
 void convert() {
  reg(xr(0),dest);reg(xr(1),compact);reg(xr(30),base+0x1000);
  run(0x1003A35A4,base+0x1000);
 }
};
int main(int argc,char** argv) {
 try {
  require(argc==3);auto image=file(argv[1]),helper=file(argv[2]);require(helper.size()==872);
  // Every entry NZCV value, including rejection paths and signed displaced loads.
  for(unsigned flags=0;flags<16;flags++) for(unsigned variant=0;variant<12;variant++) {
   unsigned index=variant==1?84:83;uint32_t type=variant==1?97:99;
   uint32_t id=0x800,aa=528,ab=528,cf=0x10001;
   if(variant>=10){index=2;id=0x400;aa=ab=variant==10?529:530;cf=0x10000001;}
   if(variant==2)id^=1;if(variant==3)aa^=1;if(variant==4)ab^=1;
   if(variant==5)index=82;if(variant==6)type=98;if(variant==7)cf=0x10000;
   if(variant==8)type=0x80000063;if(variant==9)cf=0x80010001;
   Guest ref(image,helper,false),patched(image,helper,true);
   for(auto p:{&ref,&patched}) {
    p->records(index,type,id,aa,ab,cf);
    for(int n=0;n<31;n++)p->reg(xr(n),0x1234000000000000ULL+n);
    p->reg(xr(4),table+index*128);p->reg(xr(19),dest);p->reg(xr(20),compact);p->reg(xr(21),table);
    p->reg(UC_ARM64_REG_NZCV,uint64_t(flags)<<28);
    for(int n=0;n<32;n++){std::array<uint64_t,2> q={uint64_t(n),~uint64_t(n)};ok(uc_reg_write(p->u,UC_ARM64_REG_Q0+n,q.data()));}
    p->run(hook,hook+8); // Include the original following CMP: helper NZCV is dead here.
   }
   for(int n=0;n<31;n++)require(ref.reg(xr(n))==patched.reg(xr(n)));
   require(ref.reg(UC_ARM64_REG_SP)==patched.reg(UC_ARM64_REG_SP));
   require(ref.reg(UC_ARM64_REG_NZCV)==patched.reg(UC_ARM64_REG_NZCV));
   for(int n=0;n<32;n++){std::array<uint64_t,2> a{},b{};ok(uc_reg_read(ref.u,UC_ARM64_REG_Q0+n,a.data()));ok(uc_reg_read(patched.u,UC_ARM64_REG_Q0+n,b.data()));require(a==b);}
   if(variant!=0 && variant<10){require(ref.read<128>(table+index*128)==patched.read<128>(table+index*128));require(ref.read<64>(compact)==patched.read<64>(compact));}
  }
  Guest chat(image,helper,true),hamburger(image,helper,true),untouched(image,helper,true),original(image,helper,false);
  chat.records(83,99);hamburger.records(1,99,8,527,527);
  hamburger.scalar(table+128+0x14,106);
  for(auto p:{&untouched,&original}){p->records(84,97);p->scalar(table+84*128+0x10,0);p->scalar(table+84*128+0x14,106);p->word(table+84*128+0x70,1);}
  auto otherGeometry=untouched.read<128>(table+84*128);
  auto otherCompact=untouched.read<64>(compact);
  for(int iteration=0;iteration<2;iteration++) {
   chat.convert();hamburger.convert();untouched.convert();original.convert();
   auto c=chat.read<0x70>(dest),h=hamburger.read<0x70>(dest);
   // Original converter/calculator instructions produce synchronized A, B and C.
   require(std::memcmp(c.data()+0x2C,c.data()+0x34,8)==0);
   require(std::memcmp(c.data()+0x2C,c.data()+0x3C,8)==0);
   uint16_t cr[4],hr[4];std::memcpy(cr,c.data()+0x2C,8);std::memcpy(hr,h.data()+0x2C,8);
   require(cr[0]+cr[2]==hr[0]+hr[2]);require(cr[2]==114 && cr[3]==182);
   require(cr[1]==371 && hr[1]==159); // trunc(247.5*1.5), trunc(106*1.5).
   require(untouched.read<128>(table+84*128)==otherGeometry);
   require(untouched.read<64>(compact)==otherCompact);
   require(untouched.read<0x70>(dest)==original.read<0x70>(dest));
  }
  for(unsigned atlas:{529U,530U}) {
   Guest shell(image,helper,true);shell.records(2,99,0x400,atlas,atlas,0x10000001);
   for(int iteration=0;iteration<2;iteration++){shell.convert();auto c=shell.read<0x70>(dest);auto target=chat.read<0x70>(dest);require(std::memcmp(c.data()+0x2C,c.data()+0x34,8)==0);require(std::memcmp(c.data()+0x2C,c.data()+0x3C,8)==0);require(std::memcmp(c.data()+0x2C,target.data()+0x2C,8)==0);}
  }
  std::cout<<checks<<" isolated ARM64 checks PASS\n";
 } catch(const std::exception& e) {std::cerr<<e.what()<<"\n";return 1;}
}

#include "guest.hpp"
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <cstring>
#include <fstream>
#include <sstream>

namespace og {
namespace {
constexpr std::uint64_t kPage = 0x1000;
std::uint64_t page_down(std::uint64_t a) { return a & ~(kPage - 1); }
std::uint64_t page_up(std::uint64_t a) { return (a + kPage - 1) & ~(kPage - 1); }
std::string hex(std::uint64_t v) { std::ostringstream s; s << "0x" << std::hex << v; return s.str(); }
void check(uc_err e, const char* what) { if (e != UC_ERR_OK) throw GuestError(std::string(what) + ": " + uc_strerror(e)); }
} // namespace

std::vector<std::uint8_t> read_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw GuestError("cannot open " + path);
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f), {});
}

std::shared_ptr<const MachImage> MachImage::load(const std::string& path) {
    auto m = std::make_shared<MachImage>();
    m->file = read_file(path);
    const auto* f = m->file.data();
    mach_header_64 h; std::memcpy(&h, f, sizeof h);
    if (h.magic != MH_MAGIC_64 || h.cputype != CPU_TYPE_ARM64) throw GuestError("not an arm64 Mach-O: " + path);
    const symtab_command* symtab = nullptr; const dysymtab_command* dysym = nullptr;
    struct Indirect { std::uint64_t addr, size, stride; std::uint32_t first; bool stub; };
    std::vector<Indirect> tables;
    std::size_t off = sizeof h;
    for (std::uint32_t i = 0; i < h.ncmds; ++i) {
        load_command lc; std::memcpy(&lc, f + off, sizeof lc);
        if (lc.cmd == LC_SEGMENT_64) {
            segment_command_64 s; std::memcpy(&s, f + off, sizeof s);
            if (s.vmsize && std::strcmp(s.segname, "__PAGEZERO") != 0 && std::strcmp(s.segname, "__LINKEDIT") != 0)
                m->segments.push_back({s.segname, s.vmaddr, s.vmsize, s.fileoff, s.filesize});
            for (std::uint32_t k = 0; k < s.nsects; ++k) {
                section_64 sc; std::memcpy(&sc, f + off + sizeof s + k * sizeof sc, sizeof sc);
                const auto type = sc.flags & SECTION_TYPE;
                if (type == S_SYMBOL_STUBS) { tables.push_back({sc.addr, sc.size, sc.reserved2, sc.reserved1, true}); m->stubs_lo = sc.addr; m->stubs_hi = sc.addr + sc.size; }
                if (type == S_NON_LAZY_SYMBOL_POINTERS) tables.push_back({sc.addr, sc.size, 8, sc.reserved1, false});
            }
        }
        if (lc.cmd == LC_SYMTAB) symtab = reinterpret_cast<const symtab_command*>(f + off);
        if (lc.cmd == LC_DYSYMTAB) dysym = reinterpret_cast<const dysymtab_command*>(f + off);
        off += lc.cmdsize;
    }
    if (!symtab || !dysym) throw GuestError("missing symbol tables");
    const auto* syms = reinterpret_cast<const nlist_64*>(f + symtab->symoff);
    const char* strs = reinterpret_cast<const char*>(f + symtab->stroff);
    const auto* indirect = reinterpret_cast<const std::uint32_t*>(f + dysym->indirectsymoff);
    for (std::uint32_t k = 0; k < symtab->nsyms; ++k)
        if ((syms[k].n_type & N_TYPE) == N_SECT && !(syms[k].n_type & N_STAB)) m->defined[strs + syms[k].n_un.n_strx] = syms[k].n_value;
    for (const auto& t : tables) {
        for (std::uint64_t k = 0; k < t.size / t.stride; ++k) {
            const auto idx = indirect[t.first + k];
            if (idx & (INDIRECT_SYMBOL_LOCAL | INDIRECT_SYMBOL_ABS)) continue;
            (t.stub ? m->stubs : m->got)[strs + syms[idx].n_un.n_strx] = t.addr + k * t.stride;
        }
    }
    return m;
}

Guest::Guest(uc_arch arch, uc_mode mode, int cpu, std::string tag) : tag_(std::move(tag)) {
    check(uc_open(arch, mode, &uc_), "uc_open");
    if (cpu >= 0) check(uc_ctl_set_cpu_model(uc_, cpu), "cpu model");
    uc_hook h;
    check(uc_hook_add(uc_, &h, UC_HOOK_MEM_INVALID, reinterpret_cast<void*>(&Guest::on_invalid), this, 1, 0), "fault hook");
    check(uc_hook_add(uc_, &h, UC_HOOK_INTR, reinterpret_cast<void*>(&Guest::on_interrupt), this, 1, 0), "interrupt hook");
}
void Guest::trace(bool on) {
    if (on && !trace_hook_) { ring_.assign(48, 0); check(uc_hook_add(uc_, &trace_hook_, UC_HOOK_CODE, reinterpret_cast<void*>(&Guest::on_trace), this, 1, 0), "trace"); }
    if (!on && trace_hook_) { uc_hook_del(uc_, trace_hook_); trace_hook_ = 0; }
}
void Guest::on_trace(uc_engine*, std::uint64_t addr, std::uint32_t, void* user) {
    auto* g = static_cast<Guest*>(user); g->ring_[g->ring_at_++ % g->ring_.size()] = addr;
}
void Guest::on_interrupt(uc_engine* uc, std::uint32_t number, void* user) {
    auto* g = static_cast<Guest*>(user);
    if (g->emulate_exception(number)) return;
    std::uint64_t pc = 0; uc_reg_read(uc, g->pc_reg(), &pc);
    g->fault_ = "CPU exception " + std::to_string(number) + " pc " + hex(pc);
    uc_emu_stop(uc);
}
Guest::~Guest() { if (uc_) uc_close(uc_); }

void Guest::map(std::uint64_t a, std::uint64_t n, std::uint32_t perms) { check(uc_mem_map(uc_, a, n, perms), ("map " + hex(a)).c_str()); }
void Guest::read(std::uint64_t a, void* p, std::size_t n) { check(uc_mem_read(uc_, a, p, n), ("read " + hex(a)).c_str()); }
void Guest::write(std::uint64_t a, const void* p, std::size_t n) { check(uc_mem_write(uc_, a, p, n), ("write " + hex(a)).c_str()); }
std::uint64_t Guest::reg(int r) { std::uint64_t v = 0; uc_reg_read(uc_, r, &v); return v; }
void Guest::set_reg(int r, std::uint64_t v) { uc_reg_write(uc_, r, &v); }
std::string Guest::cstr(std::uint64_t a, std::size_t max) {
    std::string s; for (std::size_t i = 0; i < max; ++i) { const char c = get<char>(a + i); if (!c) break; s.push_back(c); } return s;
}
std::uint64_t Guest::alloc(std::size_t n, std::size_t align) {
    heap_next_ = (heap_next_ + align - 1) & ~(align - 1);
    if (heap_next_ + n > heap_hi_) throw GuestError(tag_ + ": harness heap exhausted");
    const auto a = heap_next_; heap_next_ += n;
    std::vector<std::uint8_t> zero(n, 0); if (n) write(a, zero.data(), n);
    return a;
}

void Guest::replace(std::uint64_t addr, const std::string& name, Replacement fn) {
    if (hooks_.count(addr)) throw GuestError(tag_ + ": " + name + " replaced twice");
    hooks_[addr] = {name, std::move(fn)};
    for (const auto& r : ranges_) if (addr >= r.first && addr < r.second) return;
    uc_hook h;
    check(uc_hook_add(uc_, &h, UC_HOOK_CODE, reinterpret_cast<void*>(&Guest::on_code), this, addr, addr), "code hook");
}

void Guest::observe(std::uint64_t addr, const std::string& name, Replacement fn) {
    replace(addr, name, std::move(fn)); hooks_.at(addr).observer = true;
}

void Guest::hook_range(std::uint64_t lo, std::uint64_t hi) {
    ranges_.push_back({lo, hi});
    uc_hook h;
    check(uc_hook_add(uc_, &h, UC_HOOK_CODE, reinterpret_cast<void*>(&Guest::on_code), this, lo, hi - 1), "range hook");
}

void Guest::on_code(uc_engine*, std::uint64_t addr, std::uint32_t, void* user) {
    auto* g = static_cast<Guest*>(user);
    auto it = g->hooks_.find(addr);
    if (it == g->hooks_.end()) return;
    g->replaced_calls[it->second.name] += 1;
    try { it->second.fn(*g); }
    catch (const std::exception& e) { g->fault_ = it->second.name + ": " + e.what(); uc_emu_stop(g->uc_); return; }
    if (!it->second.observer) g->set_reg(g->pc_reg(), g->return_address());
}

bool Guest::on_invalid(uc_engine* uc, uc_mem_type type, std::uint64_t addr, int size, std::int64_t, void* user) {
    auto* g = static_cast<Guest*>(user);
    std::uint64_t pc = 0; uc_reg_read(uc, g->pc_reg(), &pc);
    g->fault_ = "memory fault type " + std::to_string(type) + " at " + hex(addr) + " size " + std::to_string(size) + " pc " + hex(pc);
    return false;
}

std::uint64_t Guest::call(std::uint64_t addr, std::initializer_list<std::uint64_t> args) {
    if (depth_++) { --depth_; throw GuestError(tag_ + ": guest re-entry is not supported"); }
    struct Depth { int& d; ~Depth() { --d; } } guard{depth_};
    const auto saved_sp = reg(sp_reg());
    set_reg(sp_reg(), stack_top_);
    int i = 0; for (auto a : args) set_arg(i++, a);
    set_return_address(stop_);
    prepare_call();
    fault_.clear();
    const auto e = uc_emu_start(uc_, addr, stop_, 0, 200'000'000);
    std::uint64_t pc = reg(pc_reg());
    set_reg(sp_reg(), saved_sp);
    if (!fault_.empty() || e != UC_ERR_OK) {
        std::string recent; for (std::size_t k = 0; k < ring_.size(); ++k) { auto v = ring_[(ring_at_ + k) % ring_.size()]; if (v) recent += " " + hex(v); }
        if (!recent.empty()) fault_ += "; recent:" + recent;
    }
    if (!fault_.empty()) throw GuestError(tag_ + " " + hex(addr) + ": " + fault_);
    if (e != UC_ERR_OK) throw GuestError(tag_ + " " + hex(addr) + ": " + uc_strerror(e) + " pc " + hex(pc));
    if (pc != stop_) throw GuestError(tag_ + " " + hex(addr) + ": stopped at " + hex(pc) + " (instruction budget?)");
    return result();
}

// ------------------------------------------------------------------ iOS (arm64)
NativeGuest::NativeGuest(std::shared_ptr<const MachImage> image, std::string tag)
    : Guest(UC_ARCH_ARM64, UC_MODE_ARM, UC_CPU_ARM64_MAX, std::move(tag)), image_(std::move(image)) {
    for (const auto& s : image_->segments) {
        map(page_down(s.va), page_up(s.va + s.vmsize) - page_down(s.va), UC_PROT_ALL);
        write(s.va, image_->file.data() + s.fileoff, s.filesize);
    }
    heap_lo_ = heap_next_ = 0x300000000; heap_hi_ = heap_lo_ + 0x1000000; map(heap_lo_, heap_hi_ - heap_lo_, UC_PROT_READ | UC_PROT_WRITE);
    map(0x200000000, 0x100000, UC_PROT_READ | UC_PROT_WRITE); stack_top_ = 0x2000ff000;
    stop_ = 0x400000000; map(stop_, kPage, UC_PROT_ALL);
    std::uint64_t cpacr = 3ull << 20; uc_reg_write(uc_, UC_ARM64_REG_CPACR_EL1, &cpacr);   // FP/SIMD on.
    // dyld binds data imports the image defines itself (Singleton<T>::objectPtr) to its own symbol; every
    // other data import resolves to an unmapped, recognisable address unless the harness binds it.
    std::uint64_t poison = 0xdead00000000;
    for (const auto& g : image_->got) {
        auto d = image_->defined.find(g.first);
        put<std::uint64_t>(g.second, d != image_->defined.end() ? d->second : poison); poison += 0x10000;
    }
}
std::uint64_t NativeGuest::arg(int i) { return reg(UC_ARM64_REG_X0 + i); }
void NativeGuest::set_result(std::uint64_t v) { set_reg(UC_ARM64_REG_X0, v); }
void NativeGuest::set_return_address(std::uint64_t a) { set_reg(UC_ARM64_REG_LR, a); }
std::uint64_t NativeGuest::return_address() { return reg(UC_ARM64_REG_LR); }
void NativeGuest::set_arg(int i, std::uint64_t v) { set_reg(UC_ARM64_REG_X0 + i, v); }
std::uint64_t NativeGuest::result() { return reg(UC_ARM64_REG_X0); }
void NativeGuest::replace_import(const std::string& symbol, Replacement fn) {
    auto it = image_->stubs.find(symbol);
    if (it == image_->stubs.end()) throw GuestError("binary does not import " + symbol);
    replace(it->second, symbol, std::move(fn));
}

// ------------------------------------------------------------------ PSP (Allegrex, MIPS32r2 subset)
PspGuest::PspGuest(std::shared_ptr<const std::vector<std::uint8_t>> ram, std::string tag)
    : Guest(UC_ARCH_MIPS, static_cast<uc_mode>(UC_MODE_MIPS32 | UC_MODE_LITTLE_ENDIAN), UC_CPU_MIPS32_24KF, std::move(tag)) {
    map(0x08800000, 0x01800000, UC_PROT_ALL);   // PSP user memory (24 MiB).
    write(kRamBase, ram->data(), ram->size());
    heap_lo_ = heap_next_ = 0x09C00000; heap_hi_ = 0x09F00000;
    if (kRamBase + ram->size() > heap_lo_) throw GuestError("PSP image overlaps the harness heap");
    stack_top_ = 0x09FFF000; stop_ = 0x08800000;
    std::uint32_t status = 0; uc_reg_read(uc_, UC_MIPS_REG_CP0_STATUS, &status);
    status |= 1u << 29;   // CU1: the FPU is usable, as on the PSP.
    uc_reg_write(uc_, UC_MIPS_REG_CP0_STATUS, &status);
    uc_hook h;
    check(uc_hook_add(uc_, &h, UC_HOOK_BLOCK, reinterpret_cast<void*>(&PspGuest::on_block), this, 1, 0), "block hook");
}
void PspGuest::on_block(uc_engine*, std::uint64_t addr, std::uint32_t, void* user) { static_cast<PspGuest*>(user)->last_block_ = static_cast<std::uint32_t>(addr); }
namespace {
bool allegrex_special(std::uint32_t w) {
    if ((w >> 26) != 0) return false;
    switch (w & 63) { case 0x1C: case 0x1D: case 0x2E: case 0x2F: case 0x2C: case 0x2D: case 0x16: case 0x17: return true; default: return false; }
}
} // namespace
std::uint64_t PspGuest::arg(int i) {
    if (i < 4) return static_cast<std::uint32_t>(reg(UC_MIPS_REG_A0 + i));
    if (i < 8) return static_cast<std::uint32_t>(reg(UC_MIPS_REG_T0 + i - 4));   // PSP EABI: arguments 5-8 in t0-t3.
    throw GuestError("more than 8 PSP arguments");
}
void PspGuest::set_result(std::uint64_t v) { set_reg(UC_MIPS_REG_V0, static_cast<std::uint32_t>(v)); set_reg(UC_MIPS_REG_V1, static_cast<std::uint32_t>(v >> 32)); }
void PspGuest::set_return_address(std::uint64_t a) { set_reg(UC_MIPS_REG_RA, a); }
std::uint64_t PspGuest::return_address() { return static_cast<std::uint32_t>(reg(UC_MIPS_REG_RA)); }
void PspGuest::set_arg(int i, std::uint64_t v) { set_reg(i < 4 ? UC_MIPS_REG_A0 + i : UC_MIPS_REG_T0 + i - 4, static_cast<std::uint32_t>(v)); }
std::uint64_t PspGuest::result() { return static_cast<std::uint32_t>(reg(UC_MIPS_REG_V0)); }
// The 24Kf model lacks the Allegrex SPECIAL-space additions (MADD/MADDU/MSUB/MSUBU at funct 1C/1D/2E/2F,
// MAX/MIN at 2C/2D, CLZ/CLO at 16/17). They raise a reserved-instruction exception; this executes them
// with Allegrex semantics (HI:LO accumulate) and resumes after them. Delay slots are not supported.
bool PspGuest::emulate_exception(std::uint32_t) {
    // The exception does not expose the faulting PC; blocks are straight-line, so it is the first
    // Allegrex-only word at or after the start of the block that was executing.
    std::uint32_t pc = last_block_, w = 0;
    for (int k = 0; k < 256 && !allegrex_special(w = get<std::uint32_t>(pc)); ++k) pc += 4;
    if (!allegrex_special(w)) return false;
    const unsigned rs = (w >> 21) & 31, rt = (w >> 16) & 31, rd = (w >> 11) & 31, fn = w & 63;
    auto r = [&](unsigned i) { return static_cast<std::uint32_t>(reg(UC_MIPS_REG_0 + i)); };
    auto acc = [&] { return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(reg(UC_MIPS_REG_HI))) << 32) | static_cast<std::uint32_t>(reg(UC_MIPS_REG_LO)); };
    auto set_acc = [&](std::uint64_t v) { set_reg(UC_MIPS_REG_HI, static_cast<std::uint32_t>(v >> 32)); set_reg(UC_MIPS_REG_LO, static_cast<std::uint32_t>(v)); };
    auto set_rd = [&](std::uint32_t v) { if (rd) set_reg(UC_MIPS_REG_0 + rd, v); };
    const auto s64 = static_cast<std::int64_t>(static_cast<std::int32_t>(r(rs))) * static_cast<std::int32_t>(r(rt));
    const auto u64 = static_cast<std::uint64_t>(r(rs)) * r(rt);
    const char* name = nullptr;
    switch (fn) {
    case 0x1C: set_acc(acc() + static_cast<std::uint64_t>(s64)); name = "allegrex.madd"; break;
    case 0x1D: set_acc(acc() + u64); name = "allegrex.maddu"; break;
    case 0x2E: set_acc(acc() - static_cast<std::uint64_t>(s64)); name = "allegrex.msub"; break;
    case 0x2F: set_acc(acc() - u64); name = "allegrex.msubu"; break;
    case 0x2C: set_rd(static_cast<std::int32_t>(r(rs)) > static_cast<std::int32_t>(r(rt)) ? r(rs) : r(rt)); name = "allegrex.max"; break;
    case 0x2D: set_rd(static_cast<std::int32_t>(r(rs)) < static_cast<std::int32_t>(r(rt)) ? r(rs) : r(rt)); name = "allegrex.min"; break;
    case 0x16: set_rd(r(rs) ? static_cast<std::uint32_t>(__builtin_clz(r(rs))) : 32u); name = "allegrex.clz"; break;
    case 0x17: set_rd(~r(rs) ? static_cast<std::uint32_t>(__builtin_clz(~r(rs))) : 32u); name = "allegrex.clo"; break;
    default: return false;
    }
    replaced_calls[name] += 1;
    set_reg(UC_MIPS_REG_PC, pc + 4);
    return true;
}

} // namespace og

// Phase 1 original-behaviour harness: CPU emulation of the original game builds (test only).
// The iOS QuestNet code runs from the decrypted Mach-O, the PSP QuestNet code from a RAM image
// of the running EBOOT. Neither image is in the repository (multiplayer/local is gitignored).
// Only the functions listed in HARNESS.md are replaced; everything else executes as shipped.
#pragma once
#include <unicorn/unicorn.h>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace og {

struct GuestError : std::runtime_error { using std::runtime_error::runtime_error; };

// Parsed iOS executable (shared by every native guest).
struct MachImage {
    struct Segment { std::string name; std::uint64_t va, vmsize, fileoff, filesize; };
    std::vector<std::uint8_t> file;
    std::vector<Segment> segments;
    std::map<std::string, std::uint64_t> stubs;     // imported symbol -> __stubs entry
    std::map<std::string, std::uint64_t> got;       // imported symbol -> __got slot (bound at load)
    std::map<std::string, std::uint64_t> defined;   // symbols this image defines itself (weak template statics)
    std::uint64_t stubs_lo{}, stubs_hi{};
    static std::shared_ptr<const MachImage> load(const std::string& path);
};

class Guest {
public:
    using Replacement = std::function<void(Guest&)>;   // Sets the result register; the guest returns to its caller.
    virtual ~Guest();
    const std::string& tag() const { return tag_; }
    void read(std::uint64_t a, void* p, std::size_t n);
    void write(std::uint64_t a, const void* p, std::size_t n);
    template <class T> T get(std::uint64_t a) { T v{}; read(a, &v, sizeof v); return v; }
    template <class T> void put(std::uint64_t a, T v) { write(a, &v, sizeof v); }
    std::string cstr(std::uint64_t a, std::size_t max = 256);
    std::uint64_t alloc(std::size_t n, std::size_t align = 16);   // Zeroed harness memory.
    // Replaces the code at `addr` (an import stub or a documented game function).
    void replace(std::uint64_t addr, const std::string& name, Replacement fn);
    // One code hook for a whole import-stub area (replacements inside it need no hook of their own).
    void hook_range(std::uint64_t lo, std::uint64_t hi);
    // Calls a guest function and returns its integer result.
    std::uint64_t call(std::uint64_t addr, std::initializer_list<std::uint64_t> args);
    virtual std::uint64_t arg(int i) = 0;
    virtual void set_result(std::uint64_t v) = 0;
    std::uint64_t caller() { return return_address(); }
    // Observe an original instruction without replacing it.
    void observe(std::uint64_t addr, const std::string& name, Replacement fn);
    std::uint64_t instructions() const { return executed_; }
    void trace(bool on);   // Diagnostics: keep the last executed addresses for fault reports.
    std::map<std::string, std::uint64_t> replaced_calls;   // Replacement name -> times entered.
protected:
    Guest(uc_arch arch, uc_mode mode, int cpu, std::string tag);
    void map(std::uint64_t a, std::uint64_t n, std::uint32_t perms);
    virtual int pc_reg() const = 0;
    virtual int sp_reg() const = 0;
    virtual void set_return_address(std::uint64_t a) = 0;
    virtual std::uint64_t return_address() = 0;
    virtual void set_arg(int i, std::uint64_t v) = 0;
    virtual std::uint64_t result() = 0;
    virtual void prepare_call() {}
    virtual bool emulate_exception(std::uint32_t) { return false; }   // true: handled, continue.
    std::uint64_t reg(int r);
    void set_reg(int r, std::uint64_t v);
    uc_engine* uc_{};
    std::string tag_;
    std::uint64_t heap_lo_{}, heap_hi_{}, heap_next_{}, stack_top_{}, stop_{};
    std::uint64_t executed_{};
private:
    struct Hook { std::string name; Replacement fn; bool observer{}; };
    static void on_code(uc_engine*, std::uint64_t, std::uint32_t, void*);
    static bool on_invalid(uc_engine*, uc_mem_type, std::uint64_t, int, std::int64_t, void*);
    static void on_trace(uc_engine*, std::uint64_t, std::uint32_t, void*);
    static void on_interrupt(uc_engine*, std::uint32_t, void*);
    std::vector<std::uint64_t> ring_; std::size_t ring_at_{}; uc_hook trace_hook_{};
    std::map<std::uint64_t, Hook> hooks_;
    std::vector<std::pair<std::uint64_t, std::uint64_t>> ranges_;
    std::string fault_;
    int depth_{};
};

class NativeGuest final : public Guest {
public:
    NativeGuest(std::shared_ptr<const MachImage> image, std::string tag);
    std::uint64_t arg(int i) override;
    void set_result(std::uint64_t v) override;
    std::uint64_t call_struct(std::uint64_t addr, std::initializer_list<std::uint64_t> args, std::uint64_t output) {
        set_reg(UC_ARM64_REG_X8, output); return call(addr, args);
    }
    const MachImage& image() const { return *image_; }
    // Replaces an imported function by symbol name (fails if the binary does not import it).
    void replace_import(const std::string& symbol, Replacement fn);
    // Value of a non-lazy pointer the loader would have rebased (a pointer to a game global).
    std::uint64_t global_slot(std::uint64_t got_address) { return get<std::uint64_t>(got_address); }
protected:
    int pc_reg() const override { return UC_ARM64_REG_PC; }
    int sp_reg() const override { return UC_ARM64_REG_SP; }
    void set_return_address(std::uint64_t a) override;
    std::uint64_t return_address() override;
    void set_arg(int i, std::uint64_t v) override;
    std::uint64_t result() override;
private:
    std::shared_ptr<const MachImage> image_;
};

class PspGuest final : public Guest {
public:
    // `ram` is a dump of PSP user memory starting at 0x08804000.
    PspGuest(std::shared_ptr<const std::vector<std::uint8_t>> ram, std::string tag);
    std::uint64_t arg(int i) override;          // a0-a3, then the o32 stack slots.
    void set_result(std::uint64_t v) override;  // v0 (and v1 for 64-bit results).
    static constexpr std::uint32_t kRamBase = 0x08804000;
protected:
    int pc_reg() const override { return UC_MIPS_REG_PC; }
    int sp_reg() const override { return UC_MIPS_REG_SP; }
    void set_return_address(std::uint64_t a) override;
    std::uint64_t return_address() override;
    void set_arg(int i, std::uint64_t v) override;
    std::uint64_t result() override;
    bool emulate_exception(std::uint32_t number) override;   // Allegrex-only SPECIAL instructions.
private:
    static void on_block(uc_engine*, std::uint64_t, std::uint32_t, void*);
    std::uint32_t last_block_{};
};

std::vector<std::uint8_t> read_file(const std::string& path);

} // namespace og

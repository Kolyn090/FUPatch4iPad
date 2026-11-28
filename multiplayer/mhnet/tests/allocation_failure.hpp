#pragma once
#include <cstdlib>
#include <new>
// One-shot countdown, isolated to each new test executable. No production allocator API.
namespace test { inline int fail_allocation_after = -1; }
inline void* test_allocate(std::size_t size) {
    if (test::fail_allocation_after == 0) { test::fail_allocation_after = -1; throw std::bad_alloc(); }
    if (test::fail_allocation_after > 0) --test::fail_allocation_after;
    if (void* p = std::malloc(size == 0 ? 1 : size)) return p;
    throw std::bad_alloc();
}
void* operator new(std::size_t size) { return test_allocate(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

#pragma once
#include <cstdint>
#include "mhnet/hunter_diagnostic.hpp"
namespace mhnet_hunter {
void configure_error_observer() noexcept;
void error_scope(std::uint64_t generation) noexcept;
void error_cancel() noexcept;
void error_teardown() noexcept;
// Process lifetime; initialization failure never changes transport configuration.
void configure(bool enabled,const char* directory,void (*observer)(void*,mhnet::native::HunterRecord&) noexcept=nullptr,void* context=nullptr) noexcept;
void poll(std::uint64_t now,std::uint64_t generation,bool matched) noexcept;
#ifdef MHNET_HUNTER_TESTING
void test_write(const char* directory,bool fill);
bool test_wait(unsigned milliseconds);
bool test_success();
bool test_late_callback();
#endif
}

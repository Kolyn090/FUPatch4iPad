#pragma once
#include <cstdint>
namespace mhnet_hunter {
// Process lifetime; initialization failure never changes transport configuration.
void configure(bool enabled,const char* directory) noexcept;
void poll(std::uint64_t now,std::uint64_t generation,bool matched) noexcept;
#ifdef MHNET_HUNTER_TESTING
void test_write(const char* directory,bool fill);
bool test_wait(unsigned milliseconds);
bool test_success();
bool test_late_callback();
#endif
}

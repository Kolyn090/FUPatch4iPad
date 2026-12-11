#pragma once
#include "mhnet/native_config.hpp"
#include <string>
// UIKit owns only configuration. No transport handles or gameplay control.
void mhnet_settings_install(const std::string& path, const std::string& bundled, bool (*can_present)());
void mhnet_settings_observe_hall(unsigned hall);
bool mhnet_settings_next(mhnet::native::NativeConfig& config, unsigned actual_hall);

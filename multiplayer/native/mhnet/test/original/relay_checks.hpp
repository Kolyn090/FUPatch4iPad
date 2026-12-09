// I3 harness: protocol checks of SimPostoffice with raw clients that write and expect literal
// bytes written by hand from the I0 contract tables (§14.2-14.3), plus the NAT model. These are
// the independent evidence for the server model: they share no code with the model's own byte
// handling, with the PSP relay client model, or with MHNet's I2 codec. A final group feeds the
// model's output through the I2 decoders as an agreement check (not as evidence).
#pragma once
#include <functional>
#include <string>

namespace og {
void relay_protocol_checks(const std::function<void(bool, const std::string&)>& expect, bool verbose);
}

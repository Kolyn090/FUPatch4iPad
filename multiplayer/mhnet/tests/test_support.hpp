#pragma once

#include "mhnet/types.hpp"

#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace test {
inline std::size_t checks{};
inline void require(bool condition, const char* expression, const char* file, int line) {
    ++checks;
    if (!condition) {
        throw std::runtime_error(std::string(file) + ":" + std::to_string(line) + ": " + expression);
    }
}
inline int run(const char* name, void (*suite)()) {
    try {
        suite();
        std::cout << name << ": " << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << name << ": " << error.what() << '\n';
        return 1;
    }
}
inline bool same_entry(const mhnet::PeerEntry& a, const mhnet::PeerEntry& b) {
    return a.peer.mac == b.peer.mac && a.peer.ipv4 == b.peer.ipv4 &&
           a.peer.nickname == b.peer.nickname && a.alias == b.alias && a.generation == b.generation &&
           a.membership == b.membership && a.local == b.local;
}
inline bool same_snapshot(const mhnet::PeerSnapshot& a, const mhnet::PeerSnapshot& b) {
    if (a.generation != b.generation || a.membership_active != b.membership_active ||
        a.peers.size() != b.peers.size() || a.retiring.size() != b.retiring.size()) return false;
    for (std::size_t i = 0; i < a.peers.size(); ++i) {
        if (!same_entry(a.peers[i], b.peers[i])) return false;
    }
    for (std::size_t i = 0; i < a.retiring.size(); ++i) {
        if (!same_entry(a.retiring[i], b.retiring[i])) return false;
    }
    return true;
}
} // namespace test

// Not assert(): these checks also run with NDEBUG/Release builds.
#define CHECK(expression) ::test::require(static_cast<bool>(expression), #expression, __FILE__, __LINE__)

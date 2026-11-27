#pragma once

#include "mhnet/types.hpp"

namespace mhnet {

Status validate_product(const std::uint8_t* bytes, std::size_t size, ProductIdentifier& out) noexcept;
Status format_room(const RoomSelection& room, GroupName& out) noexcept;
Status parse_room(const ProductIdentifier& product, const std::uint8_t* bytes,
                  std::size_t size, RoomSelection& out) noexcept;
inline Status parse_room(const ProductIdentifier& product, const GroupName& group,
                         RoomSelection& out) noexcept {
    return parse_room(product, group.data(), group.size(), out);
}

} // namespace mhnet

#include "mhnet/room.hpp"

#include <algorithm>

namespace mhnet {

Status validate_product(const std::uint8_t* bytes, std::size_t size, ProductIdentifier& out) noexcept {
    if (size != kInitialProduct.size()) return Status::invalid_length;
    if (bytes == nullptr) return Status::invalid_argument;
    if (!std::equal(kInitialProduct.begin(), kInitialProduct.end(), bytes)) {
        return Status::unsupported_product;
    }
    out = kInitialProduct;
    return Status::ok;
}

Status format_room(const RoomSelection& room, GroupName& out) noexcept {
    if (room.product != kInitialProduct) return Status::unsupported_product;
    if ((room.family != RoomFamily::q && room.family != RoomFamily::a) || room.index >= 24) {
        return Status::invalid_room;
    }
    GroupName result{'M', 'H', 'P', '2', 0, '0', 0, 0};
    result[4] = static_cast<std::uint8_t>(room.family == RoomFamily::q ? 'Q' : 'A');
    result[6] = static_cast<std::uint8_t>('0' + room.index / 10);
    result[7] = static_cast<std::uint8_t>('0' + room.index % 10);
    out = result;
    return Status::ok;
}

Status parse_room(const ProductIdentifier& product, const std::uint8_t* bytes,
                  std::size_t size, RoomSelection& out) noexcept {
    if (product != kInitialProduct) return Status::unsupported_product;
    if (size != GroupName{}.size()) return Status::invalid_length;
    if (bytes == nullptr) return Status::invalid_argument;
    if (bytes[0] != 'M' || bytes[1] != 'H' || bytes[2] != 'P' || bytes[3] != '2' ||
        bytes[5] != '0' || (bytes[4] != 'Q' && bytes[4] != 'A') ||
        bytes[6] < '0' || bytes[6] > '9' || bytes[7] < '0' || bytes[7] > '9') {
        return Status::invalid_room;
    }
    const auto index = static_cast<std::uint32_t>((bytes[6] - '0') * 10 + bytes[7] - '0');
    if (index >= 24) return Status::invalid_room;
    out = RoomSelection{product, bytes[4] == 'Q' ? RoomFamily::q : RoomFamily::a, index};
    return Status::ok;
}
} // namespace mhnet

#include "mhnet/room.hpp"
#include "test_support.hpp"

#include <limits>

using namespace mhnet;

namespace {
bool same_room(const RoomSelection& a, const RoomSelection& b) {
    return a.product == b.product && a.family == b.family && a.index == b.index;
}
void suite() {
    static_assert(sizeof(GroupName) == 8 && sizeof(ProductIdentifier) == 9);
    ProductIdentifier product{};
    CHECK(validate_product(kInitialProduct.data(), 9, product) == Status::ok);
    CHECK(product == kInitialProduct);
    for (const auto family : {RoomFamily::q, RoomFamily::a}) {
        for (std::uint32_t index = 0; index < 24; ++index) {
            const RoomSelection room{kInitialProduct, family, index};
            GroupName group{};
            CHECK(format_room(room, group) == Status::ok);
            CHECK(group.size() == 8);
            CHECK(group[4] == static_cast<std::uint8_t>(family == RoomFamily::q ? 'Q' : 'A'));
            for (const auto byte : group) CHECK(byte != 0);
            RoomSelection decoded{};
            CHECK(parse_room(kInitialProduct, group, decoded) == Status::ok);
            CHECK(same_room(room, decoded));
        }
    }
    const GroupName q0{'M','H','P','2','Q','0','0','0'};
    const GroupName q23{'M','H','P','2','Q','0','2','3'};
    const GroupName a0{'M','H','P','2','A','0','0','0'};
    const GroupName a23{'M','H','P','2','A','0','2','3'};
    GroupName out{};
    CHECK(format_room({kInitialProduct, RoomFamily::q, 0}, out) == Status::ok && out == q0);
    CHECK(format_room({kInitialProduct, RoomFamily::q, 23}, out) == Status::ok && out == q23);
    CHECK(format_room({kInitialProduct, RoomFamily::a, 0}, out) == Status::ok && out == a0);
    CHECK(format_room({kInitialProduct, RoomFamily::a, 23}, out) == Status::ok && out == a23);
    for (const std::uint32_t index : {24U, 25U, 255U, 1000000000U, 1000000003U,
                                     0x40000001U, std::numeric_limits<std::uint32_t>::max()}) {
        out = a23;
        CHECK(format_room({kInitialProduct, RoomFamily::q, index}, out) == Status::invalid_room);
        CHECK(out == a23); // No truncation, bit masking, code parsing or modulo mapping.
    }
    out = a23;
    CHECK(format_room({kInitialProduct, static_cast<RoomFamily>(255), 0}, out) == Status::invalid_room);
    CHECK(out == a23);
    ProductIdentifier wrong_product = kInitialProduct;
    wrong_product[8] = '2';
    CHECK(format_room({wrong_product, RoomFamily::q, 0}, out) == Status::unsupported_product);
    CHECK(out == a23);
    product = kInitialProduct;
    CHECK(validate_product(wrong_product.data(), 9, product) == Status::unsupported_product);
    CHECK(product == kInitialProduct);
    for (const std::size_t size : {std::size_t{0}, std::size_t{8}, std::size_t{10}}) {
        CHECK(validate_product(kInitialProduct.data(), size, product) == Status::invalid_length);
        CHECK(product == kInitialProduct);
    }
    CHECK(validate_product(nullptr, 9, product) == Status::invalid_argument);
    CHECK(product == kInitialProduct);
    const RoomSelection sentinel{kInitialProduct, RoomFamily::a, 23};
    RoomSelection decoded = sentinel;
    for (const auto& invalid : {GroupName{}, GroupName{'m','H','P','2','Q','0','0','0'},
                                GroupName{'M','H','P','2','q','0','0','0'},
                                GroupName{'M','H','P','2','X','0','0','0'},
                                GroupName{'M','H','P','2','Q','1','0','0'},
                                GroupName{'M','H','P','2','Q','0','2','4'},
                                GroupName{'M','H','P','2','Q','0','-','1'},
                                GroupName{'M','H','P','2','Q','0','0',0},
                                GroupName{'M','H','P','2','Q','0','9','9'}}) {
        CHECK(parse_room(kInitialProduct, invalid, decoded) == Status::invalid_room);
        CHECK(same_room(decoded, sentinel));
    }
    const std::uint8_t terminated[]{'M','H','P','2','Q','0','0','0',0};
    for (const std::size_t size : {std::size_t{0}, std::size_t{7}, std::size_t{9}}) {
        CHECK(parse_room(kInitialProduct, terminated, size, decoded) == Status::invalid_length);
        CHECK(same_room(decoded, sentinel));
    }
    CHECK(parse_room(wrong_product, q0, decoded) == Status::unsupported_product);
    CHECK(same_room(decoded, sentinel));
    CHECK(parse_room(kInitialProduct, nullptr, 8, decoded) == Status::invalid_argument);
    CHECK(same_room(decoded, sentinel));
}
} // namespace

int main() { return test::run("room", suite); }

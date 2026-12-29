#pragma once
// SHA-256 (FIPS 180-4) for the check of the game folder where the system brings none for every program: Linux has no
// such library installed for sure. The Mac uses the same code, Windows its CryptoAPI (game_check.cpp).
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace silver::setup {

class Sha256 {
public:
    void update(const uint8_t* data, size_t size);
    // Ends the calculation: 64 lower case hex digits.
    std::string finish();

private:
    static constexpr size_t kBlock = 64;
    void add_block(const uint8_t* block);

    std::array<uint32_t, 8> state_ = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                      0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::array<uint8_t, kBlock> open_ = {};  // the block that is not full yet
    size_t open_size_ = 0;
    uint64_t size_ = 0;
};

}  // namespace silver::setup

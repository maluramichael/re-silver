#pragma once
#include <cstdint>
#include <vector>

namespace silver::coop {

using Bytes = std::vector<uint8_t>;

// What turns `before` into `after`: pieces of the old bytes and new ones. Two states one tick apart differ in a few
// hundred bytes of some 100 KB, also when something in the middle has grown.
Bytes delta_encode(const Bytes& before, const Bytes& after);
// Throws std::runtime_error on broken data, std::out_of_range on data that is cut off. The result has at most
// max_size bytes.
Bytes delta_decode(const Bytes& before, const Bytes& delta, size_t max_size);

}  // namespace silver::coop

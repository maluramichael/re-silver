#pragma once

#include <cstddef>
#include <cstdint>

namespace silver {

// FNV-1a step for the state hashes: h carries the value from one call to the next.
inline void fnv(uint64_t& h, const void* p, size_t n) {
    const uint8_t* b = static_cast<const uint8_t*>(p);
    for (size_t i = 0; i < n; ++i) {
        h ^= b[i];
        h *= 1099511628211ull;
    }
}

inline void fnv(uint64_t& h, int64_t v) {
    fnv(h, &v, sizeof(v));
}

}  // namespace silver

#pragma once
#include <cstdint>
#include <cstddef>

// Table-driven CRC-32 (ISO 3309 / ITU-T V.42 polynomial 0xEDB88320).
// The 256-entry table is computed once at first call.
// Known check value: crc32("123456789", 9) == 0xCBF43926

namespace crc32_detail {

inline const uint32_t* table() {
    static uint32_t t[256];
    static bool initialised = false;
    if (!initialised) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            t[i] = c;
        }
        initialised = true;
    }
    return t;
}

} // namespace crc32_detail

// Update a running CRC (start with crc=0xFFFFFFFF, finalise with ^ 0xFFFFFFFF).
inline uint32_t crc32_update(uint32_t crc, const uint8_t* data, size_t len) {
    const uint32_t* t = crc32_detail::table();
    for (size_t i = 0; i < len; ++i)
        crc = t[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return crc;
}

// Compute CRC-32 of a buffer in one shot.
inline uint32_t crc32(const uint8_t* data, size_t len) {
    return crc32_update(0xFFFFFFFFu, data, len) ^ 0xFFFFFFFFu;
}

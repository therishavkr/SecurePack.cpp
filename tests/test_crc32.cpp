#include "../src/crc32.hpp"
#include <cstring>
#include <iostream>
#include <string>

static int g_failures = 0;

#define CHECK(cond) \
    do { \
        if (!(cond)) { \
            std::cerr << "FAIL  " << __FILE__ << ':' << __LINE__ \
                      << "  " #cond "\n"; \
            ++g_failures; \
        } \
    } while (false)

static void test_known_value() {
    // Standard CRC-32 check value defined in ITU-T V.42 and used by every
    // reference implementation: CRC("123456789") == 0xCBF43926
    const char* s = "123456789";
    uint32_t got = crc32(reinterpret_cast<const uint8_t*>(s), strlen(s));
    if (got != 0xCBF43926u) {
        std::cerr << "FAIL  known check value: got 0x"
                  << std::hex << got << " expected 0xCBF43926\n" << std::dec;
        ++g_failures;
    }
}

static void test_empty_input() {
    // CRC-32 of empty buffer is 0x00000000
    uint32_t got = crc32(nullptr, 0);
    CHECK(got == 0x00000000u);
}

static void test_single_zero_byte() {
    uint8_t b = 0x00;
    CHECK(crc32(&b, 1) == 0xD202EF8Du);
}

static void test_all_zeros() {
    uint8_t buf[32] = {};
    CHECK(crc32(buf, 32) == 0x190A55ADu);
}

static void test_all_ones() {
    uint8_t buf[32];
    memset(buf, 0xFF, 32);
    CHECK(crc32(buf, 32) == 0xFF6CAB0Bu);
}

static void test_incremental_matches_oneshot() {
    const char* s = "the quick brown fox";
    size_t len = strlen(s);
    const uint8_t* data = reinterpret_cast<const uint8_t*>(s);

    uint32_t oneshot = crc32(data, len);

    // Split into two halves and update incrementally
    size_t half = len / 2;
    uint32_t running = 0xFFFFFFFFu;
    running = crc32_update(running, data,        half);
    running = crc32_update(running, data + half, len - half);
    uint32_t incremental = running ^ 0xFFFFFFFFu;

    CHECK(oneshot == incremental);
}

static void test_different_data_produces_different_crc() {
    const char* a = "hello";
    const char* b = "world";
    uint32_t ca = crc32(reinterpret_cast<const uint8_t*>(a), strlen(a));
    uint32_t cb = crc32(reinterpret_cast<const uint8_t*>(b), strlen(b));
    CHECK(ca != cb);
}

static void test_one_bit_flip_changes_crc() {
    uint8_t buf[8] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
    uint32_t original = crc32(buf, 8);
    buf[3] ^= 0x01;                      // flip one bit
    uint32_t flipped  = crc32(buf, 8);
    CHECK(original != flipped);
}

int main() {
    test_known_value();
    test_empty_input();
    test_single_zero_byte();
    test_all_zeros();
    test_all_ones();
    test_incremental_matches_oneshot();
    test_different_data_produces_different_crc();
    test_one_bit_flip_changes_crc();

    if (g_failures == 0)
        std::cout << "test_crc32: all tests passed\n";
    return g_failures ? 1 : 0;
}

#include "../src/bitio.hpp"
#include <cstdint>
#include <iostream>

static int g_failures = 0;

#define CHECK(cond) \
    do { \
        if (!(cond)) { \
            std::cerr << "FAIL  " << __FILE__ << ':' << __LINE__ \
                      << "  " #cond "\n"; \
            ++g_failures; \
        } \
    } while (false)

// Write `count` bits of `value` (MSB-first), flush, read them back.
// Returns true if the recovered value matches.
static bool round_trip(uint64_t value, int count, const char* label) {
    BitWriter w;
    w.write_bits(value, count);
    uint64_t n = 0;
    auto bytes = w.flush(n);

    if (n != static_cast<uint64_t>(count)) {
        std::cerr << "FAIL  " << label << ": out_bits=" << n
                  << " expected " << count << '\n';
        ++g_failures;
        return false;
    }

    BitReader r(bytes.data(), n);
    uint64_t recovered = 0;
    for (int i = 0; i < count; ++i)
        recovered = (recovered << 1) | (r.read_bit() ? 1u : 0u);

    if (recovered != value) {
        std::cerr << "FAIL  " << label
                  << ": expected 0x" << std::hex << value
                  << " got 0x" << recovered << std::dec << '\n';
        ++g_failures;
        return false;
    }
    CHECK(!r.has_bits());
    return true;
}

static void test_single_byte() {
    round_trip(0xA5, 8, "0xA5");
    round_trip(0x00, 8, "0x00");
    round_trip(0xFF, 8, "0xFF");
    round_trip(0x01, 8, "0x01");
    round_trip(0x80, 8, "0x80");
}

static void test_partial_byte() {
    round_trip(0b10110u, 5, "5-bit 0b10110");
    round_trip(1u, 1, "1 bit = 1");
    round_trip(0u, 1, "1 bit = 0");
    round_trip(0b1101u, 4, "4-bit 0b1101");
    round_trip(0b111u, 3, "3-bit 0b111");
    round_trip(0b000u, 3, "3-bit 0b000");
    round_trip(0b1010101u, 7, "7-bit 0b1010101");
}

static void test_multi_byte() {
    round_trip(0xCAFEu,     16, "16-bit 0xCAFE");
    round_trip(0xDEADBEEFu, 32, "32-bit 0xDEADBEEF");
    round_trip(0x123456789ABCDEFull, 60, "60-bit");
    round_trip(UINT64_MAX,  64, "64-bit all-ones");
}

static void test_individual_bit_writes() {
    // Write bits one at a time (not via write_bits), then read them back
    const bool bits[16] = {1,0,1,1,0,1,0,0, 1,1,0,0,1,0,1,1};
    BitWriter w;
    for (bool b : bits) w.write_bit(b);
    uint64_t n = 0;
    auto bytes = w.flush(n);
    CHECK(n == 16u);
    CHECK(bytes.size() == 2u);

    BitReader r(bytes.data(), n);
    for (bool expected : bits)
        CHECK(r.read_bit() == expected);
    CHECK(!r.has_bits());
}

static void test_byte_count_after_flush() {
    for (int count = 0; count <= 24; ++count) {
        BitWriter w;
        for (int i = 0; i < count; ++i) w.write_bit(i % 2 == 0);
        uint64_t n = 0;
        auto bytes = w.flush(n);
        CHECK(n == static_cast<uint64_t>(count));
        CHECK(bytes.size() == static_cast<size_t>((count + 7) / 8));
    }
}

static void test_writer_resets_after_flush() {
    BitWriter w;
    w.write_bits(0xABu, 8);
    uint64_t n = 0;
    auto b1 = w.flush(n);
    CHECK(n == 8u && b1.size() == 1u && b1[0] == 0xABu);

    // Writer should be clean now
    w.write_bits(0xCDu, 8);
    auto b2 = w.flush(n);
    CHECK(n == 8u && b2.size() == 1u && b2[0] == 0xCDu);
}

static void test_empty_flush() {
    BitWriter w;
    uint64_t n = 99;
    auto bytes = w.flush(n);
    CHECK(n == 0u);
    CHECK(bytes.empty());
}

static void test_read_past_end_throws() {
    uint8_t byte = 0xFF;
    BitReader r(&byte, 1);
    r.read_bit();                  // reads the only bit
    bool threw = false;
    try { r.read_bit(); }
    catch (const std::out_of_range&) { threw = true; }
    CHECK(threw);
}

static void test_bits_remaining() {
    uint8_t data[2] = {0x00, 0x00};
    BitReader r(data, 10);
    CHECK(r.bits_remaining() == 10u);
    r.read_bit();
    CHECK(r.bits_remaining() == 9u);
    for (int i = 0; i < 9; ++i) r.read_bit();
    CHECK(r.bits_remaining() == 0u);
    CHECK(!r.has_bits());
}

int main() {
    test_single_byte();
    test_partial_byte();
    test_multi_byte();
    test_individual_bit_writes();
    test_byte_count_after_flush();
    test_writer_resets_after_flush();
    test_empty_flush();
    test_read_past_end_throws();
    test_bits_remaining();

    if (g_failures == 0)
        std::cout << "test_bitio: all tests passed\n";
    return g_failures ? 1 : 0;
}

#include "../src/huffman.hpp"
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

static int g_failures = 0;

#define CHECK(cond) \
    do { \
        if (!(cond)) { \
            std::cerr << "FAIL  " << __FILE__ << ':' << __LINE__ \
                      << "  " #cond "\n"; \
            ++g_failures; \
        } \
    } while (false)

// Compress then decompress `input` and verify the output matches exactly.
static void round_trip(const std::string& label, const std::vector<uint8_t>& input) {
    if (input.empty()) return;
    uint64_t tree_bits = 0, data_bits = 0;
    auto packed = huff_compress(input.data(), input.size(), tree_bits, data_bits);

    auto recovered = huff_decompress(packed.data(), packed.size(),
                                     tree_bits, data_bits, input.size());

    if (recovered != input) {
        std::cerr << "FAIL  round_trip[" << label << "]: "
                  << input.size() << " bytes in, "
                  << recovered.size() << " bytes out\n";
        ++g_failures;
    }
}

static void test_ascii_string() {
    std::string s = "hello, world!";
    round_trip("hello world",
               std::vector<uint8_t>(s.begin(), s.end()));
}

static void test_repeated_byte() {
    // Single distinct symbol — forces the single-leaf edge case
    std::vector<uint8_t> data(100, 0xAA);
    round_trip("100x 0xAA", data);
}

static void test_all_256_values() {
    std::vector<uint8_t> data;
    for (int i = 0; i < 256; ++i) data.push_back(static_cast<uint8_t>(i));
    round_trip("all 256 byte values", data);
}

static void test_long_text() {
    std::string s;
    for (int i = 0; i < 10000; ++i)
        s += "the quick brown fox jumps over the lazy dog ";
    round_trip("long text",
               std::vector<uint8_t>(s.begin(), s.end()));
}

static void test_binary_data() {
    std::vector<uint8_t> data(512);
    for (size_t i = 0; i < data.size(); ++i)
        data[i] = static_cast<uint8_t>(i * 7 + i % 13);
    round_trip("pseudo-random binary", data);
}

static void test_single_byte_input() {
    std::vector<uint8_t> data = {0x42};
    round_trip("single byte", data);
}

static void test_two_distinct_symbols() {
    // 'A' and 'B' in equal proportion → both get 1-bit codes
    std::vector<uint8_t> data(200);
    for (size_t i = 0; i < data.size(); ++i)
        data[i] = static_cast<uint8_t>(i % 2 == 0 ? 'A' : 'B');
    round_trip("alternating AB", data);
}

static void test_compression_shrinks_text() {
    std::string s(2000, 'a');
    for (size_t i = 0; i < s.size(); i += 10) s[i] = 'b'; // mostly 'a'
    std::vector<uint8_t> data(s.begin(), s.end());
    uint64_t tree_bits = 0, data_bits = 0;
    auto packed = huff_compress(data.data(), data.size(), tree_bits, data_bits);
    // Compressed size must be less than input size for highly skewed input
    CHECK(packed.size() < data.size());
}

static void test_code_table_lengths() {
    // Higher-frequency symbol must get a code no longer than a lower-frequency one
    std::string s(1000, 'a');
    for (int i = 0; i < 10; ++i) s += 'b';  // 'a' >> 'b'
    std::vector<uint8_t> data(s.begin(), s.end());
    uint64_t freq[256] = {};
    for (uint8_t c : data) ++freq[c];
    auto root = huff_build(freq);
    HuffCode codes[256] = {};
    huff_codes(root.get(), codes);
    CHECK(codes['a'].len <= codes['b'].len);
    CHECK(codes['a'].len > 0);
    CHECK(codes['b'].len > 0);
}

int main() {
    test_ascii_string();
    test_repeated_byte();
    test_all_256_values();
    test_long_text();
    test_binary_data();
    test_single_byte_input();
    test_two_distinct_symbols();
    test_compression_shrinks_text();
    test_code_table_lengths();

    if (g_failures == 0)
        std::cout << "test_huffman: all tests passed\n";
    return g_failures ? 1 : 0;
}

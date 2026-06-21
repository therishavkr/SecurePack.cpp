#include "../src/archive.hpp"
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

static FileEntry make_entry(const std::string& name, const std::string& text) {
    return {name, std::vector<uint8_t>(text.begin(), text.end())};
}

static void test_single_file_round_trip() {
    std::string payload = "the quick brown fox jumps over the lazy dog";
    std::vector<FileEntry> in = {make_entry("fox.txt", payload)};

    auto blob = archive_pack(in);
    auto out  = archive_unpack(blob);

    CHECK(out.size() == 1u);
    CHECK(out[0].name == "fox.txt");
    CHECK(out[0].data == in[0].data);
}

static void test_multi_file_round_trip() {
    std::vector<FileEntry> in = {
        make_entry("a.txt", "AAAAAAAAAA"),
        make_entry("b.txt", "hello world"),
        make_entry("c.txt", std::string(500, 'Z')),
    };

    auto blob = archive_pack(in);
    auto out  = archive_unpack(blob);

    CHECK(out.size() == 3u);
    for (size_t i = 0; i < 3; ++i) {
        CHECK(out[i].name == in[i].name);
        CHECK(out[i].data == in[i].data);
    }
}

static void test_binary_data_round_trip() {
    std::vector<uint8_t> data(512);
    for (size_t i = 0; i < data.size(); ++i)
        data[i] = static_cast<uint8_t>(i * 31 + 7);
    std::vector<FileEntry> in = {{"bin.dat", data}};

    auto blob = archive_pack(in);
    auto out  = archive_unpack(blob);

    CHECK(out.size() == 1u);
    CHECK(out[0].data == data);
}

static void test_all_256_byte_values() {
    std::vector<uint8_t> data(256);
    for (int i = 0; i < 256; ++i) data[i] = static_cast<uint8_t>(i);
    std::vector<FileEntry> in = {{"all256.dat", data}};

    auto blob = archive_pack(in);
    auto out  = archive_unpack(blob);
    CHECK(out[0].data == data);
}

static void test_empty_file() {
    std::vector<FileEntry> in = {{"empty.txt", {}}};
    auto blob = archive_pack(in);
    auto out  = archive_unpack(blob);
    CHECK(out.size() == 1u);
    CHECK(out[0].name == "empty.txt");
    CHECK(out[0].data.empty());
}

static void test_magic_mismatch_throws() {
    std::vector<FileEntry> in = {make_entry("f.txt", "data")};
    auto blob = archive_pack(in);
    blob[0] ^= 0xFF;   // corrupt the magic
    bool threw = false;
    try { archive_unpack(blob); }
    catch (const std::runtime_error& e) {
        threw = true;
        std::string what(e.what());
        CHECK(what.find("magic") != std::string::npos ||
              what.find("hpack") != std::string::npos);
    }
    CHECK(threw);
}

static void test_crc_mismatch_throws() {
    std::vector<FileEntry> in = {make_entry("f.txt", "hello world")};
    auto blob = archive_pack(in);
    // Corrupt one byte of the compressed payload (last byte of the archive)
    blob.back() ^= 0x01;
    bool threw = false;
    try { archive_unpack(blob); }
    catch (const std::runtime_error&) { threw = true; }
    CHECK(threw);
}

static void test_many_files() {
    std::vector<FileEntry> in;
    for (int i = 0; i < 20; ++i) {
        std::string name = "file" + std::to_string(i) + ".txt";
        std::string data = std::string(100 + i * 10, static_cast<char>('a' + i % 26));
        in.push_back(make_entry(name, data));
    }
    auto blob = archive_pack(in);
    auto out  = archive_unpack(blob);
    CHECK(out.size() == 20u);
    for (size_t i = 0; i < 20; ++i) {
        CHECK(out[i].name == in[i].name);
        CHECK(out[i].data == in[i].data);
    }
}

static void test_long_filename() {
    std::string name(200, 'x');
    name += ".txt";
    std::vector<FileEntry> in = {make_entry(name, "content")};
    auto blob = archive_pack(in);
    auto out  = archive_unpack(blob);
    CHECK(out[0].name == name);
}

static void test_large_file() {
    std::string payload(100'000, '\0');
    for (size_t i = 0; i < payload.size(); ++i)
        payload[i] = static_cast<char>(i % 97);
    std::vector<FileEntry> in = {make_entry("large.bin",
        std::string(payload.begin(), payload.end()))};
    auto blob = archive_pack(in);
    auto out  = archive_unpack(blob);
    CHECK(out[0].data == in[0].data);
}

int main() {
    test_single_file_round_trip();
    test_multi_file_round_trip();
    test_binary_data_round_trip();
    test_all_256_byte_values();
    test_empty_file();
    test_magic_mismatch_throws();
    test_crc_mismatch_throws();
    test_many_files();
    test_long_filename();
    test_large_file();

    if (g_failures == 0)
        std::cout << "test_archive: all tests passed\n";
    return g_failures ? 1 : 0;
}

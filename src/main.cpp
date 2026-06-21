#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "archive.hpp"
#include "crypto.hpp"

// ---------------------------------------------------------------------------
// I/O helpers
// ---------------------------------------------------------------------------

// Return the filename component of a path (after the last / or \).
static std::string file_basename(const std::string& path) {
    size_t pos = path.find_last_of("/\\");
    return pos == std::string::npos ? path : path.substr(pos + 1);
}

static std::vector<uint8_t> read_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot open: " + path);
    return {std::istreambuf_iterator<char>(f), {}};
}

static void write_file(const std::string& path, const std::vector<uint8_t>& data) {
    std::ofstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot write: " + path);
    f.write(reinterpret_cast<const char*>(data.data()),
            static_cast<std::streamsize>(data.size()));
}

static std::string read_password(const char* prompt) {
    std::cerr << prompt;
    std::string pw;
    std::getline(std::cin, pw);
    return pw;
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

// hpack c <archive.hpack> <file1> <file2> ...
static int cmd_create(int argc, char* argv[]) {
    if (argc < 4) {
        std::cerr << "Usage: hpack c <archive.hpack> <file> [<file> ...]\n";
        return 1;
    }
    std::string archive_path(argv[2]);
    std::vector<FileEntry> entries;
    for (int i = 3; i < argc; ++i) {
        std::string path(argv[i]);
        auto data = read_file(path);
        std::string name = file_basename(path);
        std::cout << "Packing: " << name << '\n';
        entries.push_back({name, std::move(data)});
    }

    auto blob = archive_pack(entries);

    std::string pw = read_password("Enter password: ");
    blob = crypto_encrypt(blob, pw);

    write_file(archive_path, blob);
    std::cout << "Done. Archive: " << archive_path << '\n';
    return 0;
}

// hpack x <archive.hpack>
static int cmd_extract(int argc, char* argv[]) {
    if (argc < 3) {
        std::cerr << "Usage: hpack x <archive.hpack>\n";
        return 1;
    }
    auto blob = read_file(std::string(argv[2]));

    std::string pw = read_password("Enter password: ");
    blob = crypto_decrypt(blob, pw);

    auto entries = archive_unpack(blob);
    for (const auto& e : entries) {
        write_file(e.name, e.data);
        std::cout << "Extracted: " << e.name << '\n';
    }
    std::cout << "Done.\n";
    return 0;
}

// hpack e <file>    — encrypt a file in-place
static int cmd_encrypt_file(int argc, char* argv[]) {
    if (argc < 3) {
        std::cerr << "Usage: hpack e <file>\n";
        return 1;
    }
    std::string p(argv[2]);
    auto data = read_file(p);
    std::string pw = read_password("Enter password: ");
    auto enc = crypto_encrypt(data, pw);
    write_file(p, enc);
    std::cout << "Encrypted: " << p << '\n';
    return 0;
}

// hpack d <encrypted_file> <output_file>
static int cmd_decrypt_file(int argc, char* argv[]) {
    if (argc < 4) {
        std::cerr << "Usage: hpack d <encrypted_file> <output_file>\n";
        return 1;
    }
    auto data = read_file(std::string(argv[2]));
    std::string pw = read_password("Enter password: ");
    auto dec = crypto_decrypt(data, pw);
    write_file(std::string(argv[3]), dec);
    std::cout << "Decrypted: " << argv[3] << '\n';
    return 0;
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------

static void usage() {
    std::cerr <<
        "hpack — compress, encrypt, and archive files\n\n"
        "Usage:\n"
        "  hpack c <archive.hpack> <file> [<file> ...]   create archive\n"
        "  hpack x <archive.hpack>                        extract archive\n"
        "  hpack e <file>                                 encrypt file in-place\n"
        "  hpack d <encrypted_file> <output_file>         decrypt file\n";
}

int main(int argc, char* argv[]) {
    if (argc < 2) { usage(); return 1; }

    try {
        const char* cmd = argv[1];
        if      (strcmp(cmd, "c") == 0) return cmd_create(argc, argv);
        else if (strcmp(cmd, "x") == 0) return cmd_extract(argc, argv);
        else if (strcmp(cmd, "e") == 0) return cmd_encrypt_file(argc, argv);
        else if (strcmp(cmd, "d") == 0) return cmd_decrypt_file(argc, argv);
        else { std::cerr << "Unknown command: " << cmd << '\n'; usage(); return 1; }
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << '\n';
        return 1;
    }
}

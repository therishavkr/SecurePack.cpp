#include "archive.hpp"
#include "crc32.hpp"
#include "huffman.hpp"
#include <cstring>
#include <stdexcept>

// ---------------------------------------------------------------------------
// Little-endian helpers
// ---------------------------------------------------------------------------

static void write_u32(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(static_cast<uint8_t>(v));
    buf.push_back(static_cast<uint8_t>(v >> 8));
    buf.push_back(static_cast<uint8_t>(v >> 16));
    buf.push_back(static_cast<uint8_t>(v >> 24));
}

static void write_u64(std::vector<uint8_t>& buf, uint64_t v) {
    for (int i = 0; i < 8; ++i)
        buf.push_back(static_cast<uint8_t>(v >> (i * 8)));
}

static uint32_t read_u32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0])
         | (static_cast<uint32_t>(p[1]) << 8)
         | (static_cast<uint32_t>(p[2]) << 16)
         | (static_cast<uint32_t>(p[3]) << 24);
}

static uint64_t read_u64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i)
        v |= static_cast<uint64_t>(p[i]) << (i * 8);
    return v;
}

// ---------------------------------------------------------------------------
// Pack
// ---------------------------------------------------------------------------

static const char MAGIC[5] = {'H','P','A','C','K'};

std::vector<uint8_t> archive_pack(const std::vector<FileEntry>& files) {
    std::vector<uint8_t> out;

    // Header
    out.insert(out.end(), MAGIC, MAGIC + 5);
    write_u32(out, static_cast<uint32_t>(files.size()));

    for (const auto& f : files) {
        // Null-terminated filename
        out.insert(out.end(), f.name.begin(), f.name.end());
        out.push_back(0);

        uint64_t orig_size = f.data.size();
        uint32_t checksum  = crc32(f.data.data(), f.data.size());

        // Compress
        uint64_t tree_bits = 0, data_bits = 0;
        std::vector<uint8_t> compressed;
        if (orig_size == 0) {
            // Nothing to compress — store an empty blob
        } else {
            compressed = huff_compress(f.data.data(), f.data.size(),
                                       tree_bits, data_bits);
        }

        write_u64(out, orig_size);
        write_u32(out, checksum);
        write_u64(out, tree_bits);
        write_u64(out, data_bits);
        write_u64(out, compressed.size());
        out.insert(out.end(), compressed.begin(), compressed.end());
    }

    return out;
}

// ---------------------------------------------------------------------------
// Unpack
// ---------------------------------------------------------------------------

std::vector<FileEntry> archive_unpack(const std::vector<uint8_t>& blob) {
    const uint8_t* p   = blob.data();
    const uint8_t* end = p + blob.size();

    auto need = [&](size_t n, const char* what) {
        if (static_cast<size_t>(end - p) < n)
            throw std::runtime_error(
                std::string("archive_unpack: truncated at ") + what);
    };

    // Magic
    need(5, "magic");
    if (memcmp(p, MAGIC, 5) != 0)
        throw std::runtime_error("archive_unpack: bad magic — not an hpack archive");
    p += 5;

    // File count
    need(4, "file_count");
    uint32_t file_count = read_u32(p);
    p += 4;

    std::vector<FileEntry> files;
    files.reserve(file_count);

    for (uint32_t i = 0; i < file_count; ++i) {
        // Null-terminated filename
        const uint8_t* name_start = p;
        while (p < end && *p != 0) ++p;
        if (p >= end)
            throw std::runtime_error("archive_unpack: unterminated filename");
        std::string name(name_start, p);
        ++p; // skip null

        need(8 + 4 + 8 + 8 + 8, "file header");
        uint64_t orig_size  = read_u64(p); p += 8;
        uint32_t checksum   = read_u32(p); p += 4;
        uint64_t tree_bits  = read_u64(p); p += 8;
        uint64_t data_bits  = read_u64(p); p += 8;
        uint64_t comp_size  = read_u64(p); p += 8;

        need(comp_size, "compressed data");
        const uint8_t* comp_data = p;
        p += comp_size;

        std::vector<uint8_t> data;
        if (orig_size == 0) {
            // Empty file — nothing to decompress
        } else {
            data = huff_decompress(comp_data, comp_size,
                                   tree_bits, data_bits, orig_size);
            if (data.size() != orig_size)
                throw std::runtime_error("archive_unpack: decompressed size mismatch");
        }

        // Verify checksum
        uint32_t actual = crc32(data.data(), data.size());
        if (actual != checksum)
            throw std::runtime_error(
                "archive_unpack: CRC-32 mismatch for \"" + name +
                "\" — file may be corrupt");

        files.push_back({std::move(name), std::move(data)});
    }

    return files;
}

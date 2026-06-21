#pragma once
#include <cstdint>
#include <string>
#include <vector>

// In-memory representation of one packed file entry.
struct FileEntry {
    std::string           name;
    std::vector<uint8_t>  data;   // original (uncompressed) bytes
};

// Pack `files` into the hpack binary format and return the raw archive bytes.
// No encryption is applied here; call crypto_encrypt() on the result for that.
std::vector<uint8_t> archive_pack(const std::vector<FileEntry>& files);

// Unpack an archive produced by archive_pack().
// Throws std::runtime_error on bad magic, checksum mismatch, or corrupt data.
std::vector<FileEntry> archive_unpack(const std::vector<uint8_t>& blob);

// ---------------------------------------------------------------------------
// Binary layout (all integers little-endian):
//
//   [magic]       5 bytes   "HPACK"
//   [file_count]  4 bytes   uint32
//
//   per file:
//     [name\0]    variable  null-terminated UTF-8 filename
//     [orig_size] 8 bytes   uint64  original byte count
//     [checksum]  4 bytes   uint32  CRC-32 of original bytes
//     [tree_bits] 8 bytes   uint64  bits used by the serialised Huffman tree
//     [data_bits] 8 bytes   uint64  bits used by the encoded payload
//     [comp_size] 8 bytes   uint64  byte length of tree+data blob
//     [blob]      comp_size bytes   Huffman tree bitstream || encoded bits
// ---------------------------------------------------------------------------

#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "bitio.hpp"

// Huffman code for one symbol: bit string stored MSB-first in `bits`,
// with `len` valid bits (len == 0 means the symbol never appears).
struct HuffCode {
    uint64_t bits = 0;
    int      len  = 0;
};

struct HuffNode {
    uint64_t  freq   = 0;
    int       symbol = -1;          // -1 for internal nodes
    std::unique_ptr<HuffNode> left, right;
};

// Build a Huffman tree from 256-entry frequency table.
// Returns nullptr if the input is empty (all freqs zero).
// If only one distinct symbol appears, the root is a leaf with code "0".
std::unique_ptr<HuffNode> huff_build(const uint64_t freq[256]);

// Generate the 256-entry code table from the tree.
void huff_codes(const HuffNode* root, HuffCode codes[256]);

// Encode `src` bytes into the BitWriter using the code table.
void huff_encode(const uint8_t* src, size_t len,
                 const HuffCode codes[256], BitWriter& w);

// Serialize the tree into the BitWriter (preorder, 1 bit per internal/leaf
// node, 8 bits for leaf symbol).  The reader reconstructs the same tree.
void huff_write_tree(const HuffNode* root, BitWriter& w);

// Read the tree back from a BitReader (inverse of huff_write_tree).
std::unique_ptr<HuffNode> huff_read_tree(BitReader& r);

// Decode `total_bits` payload bits from `r` into `dst` (must be pre-sized).
void huff_decode(BitReader& r, uint64_t total_bits,
                 const HuffNode* root, std::vector<uint8_t>& dst);

// Convenience: full compress (build tree, write tree, write data).
// Returns the packed bytes.  out_tree_bits and out_data_bits record the
// split so the decompressor knows where the tree ends.
std::vector<uint8_t> huff_compress(const uint8_t* src, size_t src_len,
                                   uint64_t& out_tree_bits,
                                   uint64_t& out_data_bits);

// Convenience: full decompress.
std::vector<uint8_t> huff_decompress(const uint8_t* packed, size_t packed_len,
                                     uint64_t tree_bits, uint64_t data_bits,
                                     size_t original_len);

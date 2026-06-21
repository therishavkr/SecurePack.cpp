#include "huffman.hpp"
#include <algorithm>
#include <cassert>
#include <functional>
#include <queue>
#include <stdexcept>

// ---------------------------------------------------------------------------
// Tree build
// ---------------------------------------------------------------------------

std::unique_ptr<HuffNode> huff_build(const uint64_t freq[256]) {
    // Min-heap ordered by frequency
    auto cmp = [](const HuffNode* a, const HuffNode* b) {
        return a->freq > b->freq;   // greater = lower priority = min-heap
    };
    std::priority_queue<HuffNode*,
                        std::vector<HuffNode*>,
                        decltype(cmp)> pq(cmp);

    // One leaf per symbol that appears at least once
    std::vector<std::unique_ptr<HuffNode>> pool;
    for (int i = 0; i < 256; ++i) {
        if (freq[i] == 0) continue;
        auto n = std::make_unique<HuffNode>();
        n->freq   = freq[i];
        n->symbol = i;
        pq.push(n.get());
        pool.push_back(std::move(n));
    }

    if (pq.empty()) return nullptr;

    // Single distinct symbol: return the leaf itself as the root.
    // huff_encode will write one "0" bit per symbol; huff_decode handles a
    // leaf root by reading and discarding one bit per output byte.
    if (pq.size() == 1) return std::move(pool[0]);

    // Build internal nodes (ownership stays in pool so raw pointers into pq
    // remain valid)
    while (pq.size() > 1) {
        auto* a = pq.top(); pq.pop();
        auto* b = pq.top(); pq.pop();

        auto parent = std::make_unique<HuffNode>();
        parent->freq = a->freq + b->freq;
        // Find and re-own children from pool
        auto take = [&pool](HuffNode* raw) -> std::unique_ptr<HuffNode> {
            for (auto& p : pool)
                if (p.get() == raw) { auto r = std::move(p); return r; }
            // Should never happen
            assert(false);
            return nullptr;
        };
        parent->left  = take(a);
        parent->right = take(b);
        pq.push(parent.get());
        pool.push_back(std::move(parent));
    }

    // The sole remaining node in the queue is the root; find and return it
    auto* root_raw = pq.top();
    for (auto& p : pool)
        if (p.get() == root_raw) return std::move(p);

    assert(false);
    return nullptr;
}

// ---------------------------------------------------------------------------
// Code generation (DFS traversal)
// ---------------------------------------------------------------------------

static void gen_codes(const HuffNode* node, uint64_t bits, int len,
                      HuffCode codes[256]) {
    if (!node) return;
    if (node->symbol >= 0) {        // leaf
        codes[node->symbol].bits = bits;
        codes[node->symbol].len  = (len == 0) ? 1 : len; // single-symbol edge case
        return;
    }
    gen_codes(node->left.get(),  (bits << 1) | 0, len + 1, codes);
    gen_codes(node->right.get(), (bits << 1) | 1, len + 1, codes);
}

void huff_codes(const HuffNode* root, HuffCode codes[256]) {
    for (int i = 0; i < 256; ++i) codes[i] = {};
    gen_codes(root, 0, 0, codes);
}

// ---------------------------------------------------------------------------
// Encode
// ---------------------------------------------------------------------------

void huff_encode(const uint8_t* src, size_t len,
                 const HuffCode codes[256], BitWriter& w) {
    for (size_t i = 0; i < len; ++i) {
        const auto& c = codes[src[i]];
        if (c.len == 0)
            throw std::runtime_error("huff_encode: symbol has no code");
        w.write_bits(c.bits, c.len);
    }
}

// ---------------------------------------------------------------------------
// Tree serialization (preorder)
//   internal node → write 0, recurse left then right
//   leaf node     → write 1, write 8 bits of symbol
// ---------------------------------------------------------------------------

void huff_write_tree(const HuffNode* node, BitWriter& w) {
    if (!node) return;
    if (node->symbol >= 0) {        // leaf
        w.write_bit(1);
        w.write_bits(static_cast<uint8_t>(node->symbol), 8);
    } else {                        // internal
        w.write_bit(0);
        huff_write_tree(node->left.get(),  w);
        huff_write_tree(node->right.get(), w);
    }
}

std::unique_ptr<HuffNode> huff_read_tree(BitReader& r) {
    bool is_leaf = r.read_bit();
    auto node = std::make_unique<HuffNode>();
    if (is_leaf) {
        uint64_t sym = 0;
        for (int i = 0; i < 8; ++i)
            sym = (sym << 1) | (r.read_bit() ? 1u : 0u);
        node->symbol = static_cast<int>(sym);
    } else {
        node->left  = huff_read_tree(r);
        node->right = huff_read_tree(r);
    }
    return node;
}

// ---------------------------------------------------------------------------
// Decode
// ---------------------------------------------------------------------------

void huff_decode(BitReader& r, uint64_t total_bits,
                 const HuffNode* root, std::vector<uint8_t>& dst) {
    if (!root) return;
    uint64_t consumed = 0;
    while (consumed < total_bits) {
        const HuffNode* cur = root;
        // If root is a leaf (single-symbol file): read one bit per symbol
        if (cur->symbol >= 0) {
            r.read_bit();
            ++consumed;
            dst.push_back(static_cast<uint8_t>(cur->symbol));
            continue;
        }
        while (cur->symbol < 0) {
            if (consumed >= total_bits)
                throw std::runtime_error("huff_decode: truncated stream");
            bool bit = r.read_bit();
            ++consumed;
            cur = bit ? cur->right.get() : cur->left.get();
            if (!cur)
                throw std::runtime_error("huff_decode: null tree node");
        }
        dst.push_back(static_cast<uint8_t>(cur->symbol));
    }
}

// ---------------------------------------------------------------------------
// Convenience wrappers
// ---------------------------------------------------------------------------

std::vector<uint8_t> huff_compress(const uint8_t* src, size_t src_len,
                                   uint64_t& out_tree_bits,
                                   uint64_t& out_data_bits) {
    // Build frequency table
    uint64_t freq[256] = {};
    for (size_t i = 0; i < src_len; ++i) ++freq[src[i]];

    auto root = huff_build(freq);
    HuffCode codes[256] = {};
    huff_codes(root.get(), codes);

    // Write tree then data into a single BitWriter
    BitWriter w;
    huff_write_tree(root.get(), w);

    // Flush tree portion to count its bits, then write data
    auto tree_bytes = w.flush(out_tree_bits);

    BitWriter w2;
    huff_encode(src, src_len, codes, w2);
    auto data_bytes = w2.flush(out_data_bits);

    // Concatenate tree bytes + data bytes
    std::vector<uint8_t> result = tree_bytes;
    result.insert(result.end(), data_bytes.begin(), data_bytes.end());
    return result;
}

std::vector<uint8_t> huff_decompress(const uint8_t* packed, size_t packed_len,
                                     uint64_t tree_bits, uint64_t data_bits,
                                     size_t original_len) {
    (void)packed_len;
    BitReader r(packed, tree_bits);
    auto root = huff_read_tree(r);

    // Data starts at the next byte boundary after tree bits
    size_t tree_bytes = (tree_bits + 7) / 8;
    BitReader r2(packed + tree_bytes, data_bits);
    std::vector<uint8_t> dst;
    dst.reserve(original_len);
    huff_decode(r2, data_bits, root.get(), dst);
    return dst;
}

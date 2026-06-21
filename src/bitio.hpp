#pragma once
#include <cstdint>
#include <stdexcept>
#include <vector>

// Packs individual bits into bytes, MSB-first within each byte.
class BitWriter {
public:
    void write_bit(bool b);

    // Writes `count` bits of `value`, most-significant bit first.
    void write_bits(uint64_t value, int count);

    // Flushes buffered bits (padding the last byte with zeros to complete it)
    // and returns the packed byte buffer.  Sets out_bits to the total number
    // of *payload* bits written before padding.  Resets the writer.
    std::vector<uint8_t> flush(uint64_t& out_bits);

private:
    uint8_t  cur_   = 0;   // bits accumulate here, shifted in from LSB
    int      fill_  = 0;   // how many bits of cur_ are used (0-7)
    uint64_t total_ = 0;
    std::vector<uint8_t> buf_;
};

// Reads individual bits from a packed byte buffer, MSB-first.
// The buffer must remain valid for the lifetime of this reader.
class BitReader {
public:
    BitReader(const uint8_t* data, uint64_t total_bits);

    bool     read_bit();               // throws std::out_of_range when exhausted
    bool     has_bits()       const;
    uint64_t bits_remaining() const;

private:
    const uint8_t* data_;
    uint64_t       total_bits_;
    uint64_t       pos_ = 0;           // next bit index (0 = MSB of byte 0)
};

#include "bitio.hpp"

// ---------------------------------------------------------------------------
// BitWriter
// ---------------------------------------------------------------------------

void BitWriter::write_bit(bool b) {
    cur_ = static_cast<uint8_t>((cur_ << 1) | (b ? 1u : 0u));
    ++fill_;
    ++total_;
    if (fill_ == 8) {
        buf_.push_back(cur_);
        cur_  = 0;
        fill_ = 0;
    }
}

void BitWriter::write_bits(uint64_t value, int count) {
    for (int i = count - 1; i >= 0; --i)
        write_bit(static_cast<bool>((value >> i) & 1u));
}

std::vector<uint8_t> BitWriter::flush(uint64_t& out_bits) {
    out_bits = total_;
    if (fill_ > 0)
        buf_.push_back(static_cast<uint8_t>(cur_ << (8 - fill_)));
    std::vector<uint8_t> result = std::move(buf_);
    cur_ = 0; fill_ = 0; total_ = 0; buf_ = {};
    return result;
}

// ---------------------------------------------------------------------------
// BitReader
// ---------------------------------------------------------------------------

BitReader::BitReader(const uint8_t* data, uint64_t total_bits)
    : data_(data), total_bits_(total_bits) {}

bool BitReader::read_bit() {
    if (pos_ >= total_bits_)
        throw std::out_of_range("BitReader: read past end");
    int bit = (data_[pos_ / 8] >> (7 - static_cast<int>(pos_ % 8))) & 1;
    ++pos_;
    return bit != 0;
}

bool BitReader::has_bits() const { return pos_ < total_bits_; }

uint64_t BitReader::bits_remaining() const {
    return pos_ < total_bits_ ? total_bits_ - pos_ : 0;
}

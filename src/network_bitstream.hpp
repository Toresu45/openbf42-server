// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace bf::net {

// Recovered BF1942 BitStream wire order: low bit first in each byte, and
// little-endian unsigned integers. No implicit alignment between fields.
// These bounded views throw before changing state on malformed input, rather
// than reproducing the original class's sticky error flag. The input storage
// must remain alive and unchanged while a reader or its substreams are used.
class NetworkBitReader {
public:
    NetworkBitReader(const uint8_t* data, size_t byteCount);
    NetworkBitReader(const uint8_t* data, size_t byteCount, size_t validBits);
    NetworkBitReader(const uint8_t* data, size_t byteCount,
                     size_t startBit, size_t validBits);

    uint32_t readUnsigned(unsigned bits);
    // Signed fields use a sign bit followed by magnitude, not two's complement.
    // The width includes the sign bit and must be between 1 and 32.
    int32_t readSigned(unsigned bits);
    bool readBool();
    // Writes ceil(bits/8) bytes; unused high bits of the last byte become zero.
    // Destination must have that capacity and must not overlap input storage.
    void readBits(uint8_t* destination, size_t bits);
    void skipBits(size_t bits);
    void seek(size_t position);
    // A child has its own position and cannot consume its parent's later bits.
    // The parent advances by exactly bits after the bounds check succeeds.
    NetworkBitReader readSubstream(size_t bits);

    size_t position() const noexcept { return position_; }
    size_t bitSize() const noexcept { return validBits_; }
    size_t remainingBits() const noexcept { return validBits_ - position_; }
private:
    void requireBits(size_t bits) const;
    const uint8_t* data_;
    size_t byteCount_;
    size_t startBit_;
    size_t validBits_;
    size_t position_{};
};

class NetworkBitWriter {
public:
    explicit NetworkBitWriter(size_t capacityBytes);

    // Bits beyond the requested width are discarded, as in the original.
    void writeUnsigned(uint32_t value, unsigned bits);
    void writeSigned(int32_t value, unsigned bits);
    void writeBool(bool value);
    // Source must contain ceil(bits/8) bytes and must not overlap bytes().
    void writeBits(const uint8_t* source, size_t bits);
    // Newly exposed storage is zero-filled. Skipping over existing bits keeps
    // them intact; seek can only revisit already written/reserved positions.
    void skipBits(size_t bits);
    void seek(size_t position);

    size_t position() const noexcept { return position_; }
    size_t bitSize() const noexcept { return bitSize_; }
    size_t byteSize() const noexcept { return bytes_.size(); }
    size_t remainingBits() const noexcept { return capacityBits_ - position_; }
    const std::vector<uint8_t>& bytes() const noexcept { return bytes_; }
    const uint8_t* data() const noexcept { return bytes_.data(); }
private:
    void requireBits(size_t bits) const;
    void extendTo(size_t end);
    std::vector<uint8_t> bytes_;
    size_t capacityBits_;
    size_t position_{};
    size_t bitSize_{};
};

} // namespace bf::net

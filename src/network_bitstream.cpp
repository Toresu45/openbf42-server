// SPDX-License-Identifier: GPL-3.0-or-later
#include "network_bitstream.hpp"
#include "network_read_error.hpp"
#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>

namespace bf::net {
namespace {
size_t storageBits(size_t bytes) {
    if (bytes > std::numeric_limits<size_t>::max() / 8)
        throw std::length_error("Network bitstream storage size overflow");
    return bytes * 8;
}
unsigned lowMask(unsigned bits) { return (1u << bits) - 1u; }
void requireScalarWidth(unsigned bits) {
    if (bits > 32) throw std::invalid_argument("Network unsigned field exceeds 32 bits");
}
void requireSignedWidth(unsigned bits) {
    if (bits == 0 || bits > 32)
        throw std::invalid_argument("Network signed field width must be between 1 and 32 bits");
}
}

NetworkBitReader::NetworkBitReader(const uint8_t* data, size_t bytes)
    : NetworkBitReader(data, bytes, 0, storageBits(bytes)) {}

NetworkBitReader::NetworkBitReader(const uint8_t* data, size_t bytes, size_t validBits)
    : NetworkBitReader(data, bytes, 0, validBits) {}

NetworkBitReader::NetworkBitReader(const uint8_t* data, size_t bytes,
                                 size_t startBit, size_t validBits)
    : data_(data), byteCount_(bytes), startBit_(startBit), validBits_(validBits) {
    const size_t capacity = storageBits(bytes);
    if (bytes && !data) throw std::invalid_argument("Null network bitstream storage");
    if (startBit > capacity || validBits > capacity - startBit)
        throw std::out_of_range("Network bitstream view exceeds storage");
}

void NetworkBitReader::requireBits(size_t bits) const {
    if (bits > remainingBits()) throw NetworkReadError({position_,validBits_,bits});
}

uint32_t NetworkBitReader::readUnsigned(unsigned bits) {
    requireScalarWidth(bits);
    std::array<uint8_t, 4> value{};
    readBits(value.data(), bits);
    return uint32_t(value[0]) | uint32_t(value[1]) << 8 |
           uint32_t(value[2]) << 16 | uint32_t(value[3]) << 24;
}

bool NetworkBitReader::readBool() { return readUnsigned(1) == 1; }

int32_t NetworkBitReader::readSigned(unsigned bits) {
    requireSignedWidth(bits);
    const uint32_t encoded = readUnsigned(bits);
    const int32_t magnitude = int32_t(encoded >> 1);
    return (encoded & 1) ? -magnitude : magnitude;
}

void NetworkBitReader::readBits(uint8_t* destination, size_t bits) {
    requireBits(bits);
    if (bits && !destination) throw std::invalid_argument("Null network bitstream destination");
    size_t cursor = startBit_ + position_;
    size_t remaining = bits;
    while (remaining) {
        const unsigned count = unsigned(std::min<size_t>(8, remaining));
        const unsigned offset = unsigned(cursor & 7);
        unsigned value = unsigned(data_[cursor / 8]) >> offset;
        // Unlike retail, never fetch a next byte whose bits are not needed.
        if (offset + count > 8)
            value |= unsigned(data_[cursor / 8 + 1]) << (8 - offset);
        *destination++ = uint8_t(value & lowMask(count));
        cursor += count;
        remaining -= count;
    }
    position_ += bits;
}

void NetworkBitReader::skipBits(size_t bits) {
    requireBits(bits);
    position_ += bits;
}

void NetworkBitReader::seek(size_t position) {
    if (position > validBits_) throw std::out_of_range("Network read position exceeds view");
    position_ = position;
}

NetworkBitReader NetworkBitReader::readSubstream(size_t bits) {
    requireBits(bits);
    NetworkBitReader child(data_, byteCount_, startBit_ + position_, bits);
    position_ += bits;
    return child;
}

NetworkBitWriter::NetworkBitWriter(size_t capacityBytes)
    : capacityBits_(storageBits(capacityBytes)) {}

void NetworkBitWriter::requireBits(size_t bits) const {
    if (bits > remainingBits()) throw std::out_of_range("Network bitstream write exceeds capacity");
}

void NetworkBitWriter::extendTo(size_t end) {
    if (end > bitSize_) {
        bytes_.resize(end / 8 + (end % 8 != 0), 0);
        bitSize_ = end;
    }
}

void NetworkBitWriter::writeUnsigned(uint32_t value, unsigned bits) {
    requireScalarWidth(bits);
    const std::array<uint8_t, 4> bytes{uint8_t(value), uint8_t(value >> 8),
                                       uint8_t(value >> 16), uint8_t(value >> 24)};
    writeBits(bytes.data(), bits);
}

void NetworkBitWriter::writeBool(bool value) { writeUnsigned(value ? 1u : 0u, 1); }

void NetworkBitWriter::writeSigned(int32_t value, unsigned bits) {
    requireSignedWidth(bits);
    const bool negative = value < 0;
    const uint32_t magnitude = negative ? 0u - uint32_t(value) : uint32_t(value);
    writeUnsigned((magnitude << 1) | unsigned(negative), bits);
}

void NetworkBitWriter::writeBits(const uint8_t* source, size_t bits) {
    requireBits(bits);
    if (bits && !source) throw std::invalid_argument("Null network bitstream source");
    const size_t end = position_ + bits;
    extendTo(end);
    size_t inputBit = 0;
    while (inputBit < bits) {
        const unsigned offset = unsigned(position_ & 7);
        const unsigned count = unsigned(std::min<size_t>(8 - offset, bits - inputBit));
        const unsigned inputOffset = unsigned(inputBit & 7);
        unsigned value = unsigned(source[inputBit / 8]) >> inputOffset;
        if (inputOffset + count > 8)
            value |= unsigned(source[inputBit / 8 + 1]) << (8 - inputOffset);
        const unsigned mask = lowMask(count) << offset;
        auto& destination = bytes_[position_ / 8];
        destination = uint8_t((unsigned(destination) & ~mask) | ((value << offset) & mask));
        inputBit += count;
        position_ += count;
    }
}

void NetworkBitWriter::skipBits(size_t bits) {
    requireBits(bits);
    const size_t end = position_ + bits;
    extendTo(end);
    position_ = end;
}

void NetworkBitWriter::seek(size_t position) {
    if (position > bitSize_) throw std::out_of_range("Network write position exceeds written extent");
    position_ = position;
}

} // namespace bf::net

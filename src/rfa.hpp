// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace bf {
using Bytes = std::vector<uint8_t>;
struct Entry {
    std::string name;
    uint32_t stored, size, offset;
};
std::string canonical(std::string name);
// FlatArchive::getFixPath (0x289d50) and its NoCaseStringCompare lookup key.
// This is an archive resource path, not an object identifier or host OS path.
std::string originalArchivePath(std::string name);
class Archive {
    struct Source;
    std::shared_ptr<const Source> source_;
    uint64_t size_ = 0;
    uint32_t table_ = 0, compressed_ = 0;
    std::vector<Entry> entries_;
    Bytes at(uint64_t offset, uint64_t size);
public:
    explicit Archive(const std::filesystem::path& path);
    Archive(const Archive&)=delete;
    Archive& operator=(const Archive&)=delete;
    Archive(Archive&&)=default;
    Archive& operator=(Archive&&)=default;
    const std::vector<Entry>& entries() const { return entries_; }
    Bytes read(const Entry& entry);
    Bytes read(const std::string& name);
};
}

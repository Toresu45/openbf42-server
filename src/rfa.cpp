// SPDX-License-Identifier: GPL-3.0-or-later
#include "rfa.hpp"
#include "minilzo.h"
#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <list>
#include <mutex>
#include <stdexcept>
#include <system_error>
#include <sys/stat.h>
#include <unistd.h>
#include <unordered_set>

namespace bf {
namespace {
constexpr uint64_t maxAsset = 256ull * 1024 * 1024;
uint32_t u32(const Bytes& b, size_t p) {
    if (p > b.size() || b.size() - p < 4) throw std::runtime_error("Truncated integer");
    return uint32_t(b[p]) | uint32_t(b[p+1])<<8 | uint32_t(b[p+2])<<16 | uint32_t(b[p+3])<<24;
}
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
struct ArchiveFile {
    int fd;
    struct stat info{};
    std::filesystem::path name;

    explicit ArchiveFile(const std::filesystem::path& path):name(path.filename()) {
        fd=::open(path.c_str(),O_RDONLY|O_CLOEXEC);
        if(fd<0){
            const int failure=errno;
            throw std::system_error(failure,std::generic_category(),"Unable to open archive "+name.string());
        }
        if(::fstat(fd,&info)<0){
            const int failure=errno;::close(fd);
            throw std::system_error(failure,std::generic_category(),"Unable to size archive "+name.string());
        }
    }
    ~ArchiveFile(){::close(fd);}
    ArchiveFile(const ArchiveFile&)=delete;
    ArchiveFile& operator=(const ArchiveFile&)=delete;
    Bytes read(uint64_t offset,uint64_t size)const {
        const auto length=uint64_t(info.st_size);
        require(offset<=length&&size<=length-offset,"Archive range outside file");
        require(size<=maxAsset,"Archive read exceeds 256 MiB limit");
        Bytes data(static_cast<size_t>(size));
        size_t done=0;
        while(done<data.size()){
            const auto count=::pread(fd,data.data()+done,data.size()-done,off_t(offset+done));
            if(count<0){
                const int failure=errno;
                if(failure==EINTR)continue;
                throw std::system_error(failure,std::generic_category(),"Unable to read archive "+name.string());
            }
            if(!count)throw std::runtime_error("Archive ended during read: "+name.string());
            done+=size_t(count);
        }
        return data;
    }
};
bool sameFile(const struct stat& a,const struct stat& b){
    return a.st_dev==b.st_dev&&a.st_ino==b.st_ino&&a.st_size==b.st_size;
}
}
struct Archive::Source {
    std::filesystem::path path;
    struct stat indexed;

    std::shared_ptr<ArchiveFile> reader(std::shared_ptr<ArchiveFile> opened={})const {
        // Menu pictures can touch hundreds of mounted map archives. Keep their
        // indexes, and share a bounded set of active readers across namespaces.
        static std::mutex mutex;
        static std::list<std::shared_ptr<ArchiveFile>> recent;
        std::lock_guard<std::mutex> lock(mutex);
        const auto it=std::find_if(recent.begin(),recent.end(),[&](const auto& file){return sameFile(file->info,indexed);});
        if(it!=recent.end()){
            recent.splice(recent.begin(),recent,it);
            return recent.front();
        }
        if(recent.size()==8)recent.pop_back();
        if(!opened)opened=std::make_shared<ArchiveFile>(path);
        if(!sameFile(opened->info,indexed))throw std::runtime_error("Archive changed since mounting: "+path.filename().string());
        recent.push_front(opened);
        return opened;
    }
};
std::string canonical(std::string name) {
    for (char& c : name) {
        if (c == '\\') c = '/';
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    }
    return name;
}
std::string originalArchivePath(std::string name) {
    name=canonical(std::move(name)); // fixPathDelimiters + no-case map comparison
    for (;;) {
        // 0x289bc8 repeatedly erases one slash from the first "//".
        size_t written=0;
        for(const char c:name)if(c!='/'||written==0||name[written-1]!='/')name[written++]=c;
        name.resize(written);
        // 0x289c38 removes the leading slash, then the first literal "/../"
        // together with its preceding component, and repeats. In particular,
        // it does NOT implement general filesystem lexical normalization.
        if(!name.empty()&&name.front()=='/')name.erase(0,1);
        const auto parent=name.find("/../");
        if(parent==std::string::npos)return name;
        auto previous=name.rfind('/',parent-1);
        if(previous==std::string::npos)previous=0;
        name.erase(previous,parent+3-previous);
    }
}
Bytes Archive::at(uint64_t offset, uint64_t size) {
    return source_->reader()->read(offset,size);
}
Archive::Archive(const std::filesystem::path& path) {
    auto file=std::make_shared<ArchiveFile>(path);
    source_=std::make_shared<Source>(Source{std::filesystem::absolute(path),file->info});
    size_=uint64_t(file->info.st_size);
    file=source_->reader(std::move(file));
    auto header = file->read(0, 156);
    table_ = u32(header, 0); compressed_ = u32(header, 4);
    require(compressed_ <= 1, "Unsupported archive compression flag");
    require(table_ >= 156 && uint64_t(table_) + 4 <= size_, "Invalid file table offset");
    auto table = file->read(table_, size_ - table_);
    uint32_t count = u32(table, 0);
    require(count <= 1000000 && count <= (table.size()-4)/28, "Invalid entry count");
    size_t p = 4;
    std::unordered_set<std::string> seen;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t n = u32(table, p); p += 4;
        require(n > 0 && n <= 4096 && p <= table.size() && n <= table.size()-p, "Invalid entry name length");
        std::string name(reinterpret_cast<const char*>(table.data()+p), n); p += n;
        require(name.find('\0') == std::string::npos, "NUL in entry name");
        Entry e{name, u32(table,p), u32(table,p+4), u32(table,p+8)};
        require(p <= table.size() && table.size()-p >= 24, "Truncated entry metadata"); p += 24;
        require(e.offset >= 156 && e.offset <= table_ && e.stored <= table_-e.offset, "Entry range outside data section");
        require(e.size <= maxAsset, "Asset exceeds 256 MiB limit");
        require(seen.insert(canonical(name)).second, "Duplicate entry name");
        entries_.push_back(std::move(e));
    }
}
Bytes Archive::read(const std::string& name) {
    auto key = originalArchivePath(name);
    for (const auto& e : entries_) if (canonical(e.name) == key) return read(e);
    throw std::runtime_error("Asset not found: " + name);
}
Bytes Archive::read(const Entry& e) {
    // Revalidate public entry metadata; callers may supply their own Entry.
    require(e.offset >= 156 && e.offset <= table_ && e.stored <= table_-e.offset, "Invalid asset range");
    require(e.size <= maxAsset, "Asset exceeds 256 MiB limit");
    if (!compressed_) {
        require(e.size == e.stored, "Uncompressed size mismatch");
        return at(e.offset, e.size);
    }
    auto data = at(e.offset, e.stored);
    uint32_t count = u32(data,0);
    require(data.size() >= 4 && count <= (data.size()-4)/12, "Invalid segment count");
    uint64_t base = 4ull + 12ull*count, total = 0;
    for (uint32_t i=0; i<count; ++i) {
        auto p = 4ull+12ull*i;
        uint64_t stored=u32(data,p), size=u32(data,p+4), offset=u32(data,p+8);
        require(offset <= data.size()-base && stored <= data.size()-base-offset, "Segment outside asset");
        total += size; require(total <= e.size, "Segment output exceeds asset size");
    }
    require(total == e.size, "Segment total differs from asset size");
    // FlatLZOReadStream::read 0x28acfc..0x28ad28 returns immediately for
    // a zero request (or clamps it to the zero file length). Its constructor
    // retains block metadata without decompressing any payload. Empty shader
    // resources can therefore have a retained zero-output compressed block.
    if (!e.size) return {};
    Bytes result(e.size); size_t written = 0;
    static const bool initialized = lzo_init() == LZO_E_OK;
    require(initialized, "LZO initialization failed");
    for (uint32_t i=0; i<count; ++i) {
        auto p = 4ull+12ull*i;
        auto stored=u32(data,p), size=u32(data,p+4), offset=u32(data,p+8);
        // A zero-output block inside a nonempty stream is a separate case.
        require(size > 0, "Empty compressed segment unsupported");
        lzo_uint length = size;
        int rc = lzo1x_decompress_safe(data.data()+base+offset, stored, result.data()+written, &length, nullptr);
        require(rc == LZO_E_OK && length == size, "Invalid LZO segment");
        written += size;
    }
    return result;
}
}

#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>

namespace minigit {

struct IndexEntry {
    std::string mode;
    std::string sha;
    uint64_t size;
    int64_t mtime;
    std::string path;
};

class Index {
public:
    explicit Index(std::filesystem::path indexPath);

    void load();
    void save() const;
    void addEntry(const IndexEntry& entry);
    void removeEntry(const std::string& path);
    void clear();
    const std::map<std::string, IndexEntry>& entries() const;

private:
    std::filesystem::path indexPath_;
    std::map<std::string, IndexEntry> entries_;
};

} // namespace minigit

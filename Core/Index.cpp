#include "Core/Index.h"
#include "Utils/FileUtils.h"
#include <sstream>

namespace minigit {

Index::Index(std::filesystem::path indexPath) : indexPath_(std::move(indexPath)) {}

void Index::load() {
    entries_.clear();
    if (!std::filesystem::exists(indexPath_)) {
        return;
    }
    std::istringstream in(fileutils::readFile(indexPath_));
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::istringstream ls(line);
        IndexEntry e;
        ls >> e.mode >> e.sha >> e.size >> e.mtime;
        ls.get(); // skip the single space before the path
        std::getline(ls, e.path);
        entries_[e.path] = e;
    }
}

void Index::save() const {
    std::ostringstream out;
    for (const auto& [path, e] : entries_) {
        out << e.mode << ' ' << e.sha << ' ' << e.size << ' ' << e.mtime << ' ' << e.path << '\n';
    }
    fileutils::writeFile(indexPath_, out.str());
}

void Index::addEntry(const IndexEntry& entry) {
    entries_[entry.path] = entry;
}

void Index::removeEntry(const std::string& path) {
    entries_.erase(path);
}

void Index::clear() {
    entries_.clear();
}

const std::map<std::string, IndexEntry>& Index::entries() const {
    return entries_;
}

} // namespace minigit

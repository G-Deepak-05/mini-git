#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace minigit {

class IgnoreMatcher {
public:
    static IgnoreMatcher loadFromFile(const std::filesystem::path& ignoreFilePath);
    bool isIgnored(const std::string& relPath) const;

private:
    std::vector<std::string> patterns_;
};

} // namespace minigit

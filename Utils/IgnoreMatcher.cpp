#include "Utils/IgnoreMatcher.h"
#include "Utils/FileUtils.h"
#include <sstream>

namespace minigit {

namespace {

bool globMatch(const std::string& pattern, const std::string& text,
               size_t pi = 0, size_t ti = 0) {
    if (pi == pattern.size()) return ti == text.size();
    char pc = pattern[pi];
    if (pc == '*') {
        for (size_t k = ti; k <= text.size(); ++k) {
            if (globMatch(pattern, text, pi + 1, k)) return true;
        }
        return false;
    }
    if (ti == text.size()) return false;
    if (pc == '?' || pc == text[ti]) {
        return globMatch(pattern, text, pi + 1, ti + 1);
    }
    return false;
}

std::string basename(const std::string& path) {
    size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

bool hasPathSegment(const std::string& path, const std::string& segment) {
    std::istringstream in(path);
    std::string part;
    while (std::getline(in, part, '/')) {
        if (part == segment) return true;
    }
    return false;
}

} // namespace

IgnoreMatcher IgnoreMatcher::loadFromFile(const std::filesystem::path& ignoreFilePath) {
    IgnoreMatcher matcher;
    if (!std::filesystem::exists(ignoreFilePath)) {
        return matcher;
    }
    std::istringstream in(fileutils::readFile(ignoreFilePath));
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        matcher.patterns_.push_back(line);
    }
    return matcher;
}

bool IgnoreMatcher::isIgnored(const std::string& relPath) const {
    for (const auto& rawPattern : patterns_) {
        bool dirOnly = !rawPattern.empty() && rawPattern.back() == '/';
        std::string pattern = dirOnly ? rawPattern.substr(0, rawPattern.size() - 1) : rawPattern;
        bool anchored = pattern.find('/') != std::string::npos;

        if (dirOnly) {
            if (anchored) {
                if (relPath == pattern || relPath.rfind(pattern + "/", 0) == 0) return true;
            } else if (hasPathSegment(relPath, pattern)) {
                return true;
            }
            continue;
        }

        if (anchored) {
            if (globMatch(pattern, relPath)) return true;
        } else if (globMatch(pattern, basename(relPath))) {
            return true;
        }
    }
    return false;
}

} // namespace minigit

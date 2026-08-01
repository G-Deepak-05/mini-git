#include "Utils/FileUtils.h"
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <algorithm>

namespace minigit::fileutils {

std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("readFile: cannot open " + path.string());
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void ensureDir(const std::filesystem::path& path) {
    std::filesystem::create_directories(path);
}

void writeFile(const std::filesystem::path& path, const std::string& content) {
    if (path.has_parent_path()) {
        ensureDir(path.parent_path());
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("writeFile: cannot open " + path.string());
    }
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

std::vector<std::filesystem::path> listFilesRecursive(const std::filesystem::path& root) {
    std::vector<std::filesystem::path> result;
    if (!std::filesystem::exists(root)) {
        return result;
    }
    for (auto it = std::filesystem::recursive_directory_iterator(root);
         it != std::filesystem::recursive_directory_iterator(); ++it) {
        if (it->is_regular_file()) {
            result.push_back(std::filesystem::relative(it->path(), root));
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

} // namespace minigit::fileutils

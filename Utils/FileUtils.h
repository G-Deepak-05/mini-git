#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace minigit::fileutils {
std::string readFile(const std::filesystem::path& path);
void writeFile(const std::filesystem::path& path, const std::string& content);
void ensureDir(const std::filesystem::path& path);
std::vector<std::filesystem::path> listFilesRecursive(const std::filesystem::path& root);
}

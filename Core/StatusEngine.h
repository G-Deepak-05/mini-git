#pragma once
#include "Core/Repository.h"
#include <string>
#include <utility>
#include <vector>

namespace minigit {

enum class FileChangeType { Added, Modified, Deleted };

struct StatusResult {
    std::vector<std::pair<std::string, FileChangeType>> staged;
    std::vector<std::pair<std::string, FileChangeType>> unstaged;
    std::vector<std::string> untracked;
};

StatusResult computeStatus(Repository& repo);

} // namespace minigit

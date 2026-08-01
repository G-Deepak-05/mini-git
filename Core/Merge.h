#pragma once
#include "Core/Repository.h"
#include <optional>
#include <string>
#include <vector>

namespace minigit {

enum class MergeOutcome { UpToDate, FastForward, Success, Conflicts };

struct MergeResult {
    MergeOutcome outcome;
    std::vector<std::string> conflictedPaths;
};

std::optional<std::string> findMergeBase(Repository& repo, const std::string& commitA,
                                          const std::string& commitB);
MergeResult mergeBranch(Repository& repo, const std::string& branchName);

} // namespace minigit

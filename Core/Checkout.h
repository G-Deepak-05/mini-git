#pragma once
#include "Core/Repository.h"
#include <filesystem>
#include <stdexcept>
#include <string>

namespace minigit {

class CheckoutError : public std::runtime_error {
public:
    explicit CheckoutError(const std::string& msg) : std::runtime_error(msg) {}
};

namespace checkout {

void restoreTreeToWorkingDir(ObjectStore& store, const std::string& treeId,
                              const std::filesystem::path& root);
bool hasUncommittedChanges(Repository& repo);
// Removes working-dir files tracked at the current HEAD but absent from
// targetCommitId's tree, restores targetCommitId's tree, and rewrites the
// index to match — without touching HEAD/refs. Exposed (not just used
// internally by checkoutBranch/checkoutCommit) because Merge (Task 15)
// reuses it for fast-forwards.
void syncWorkingDirToCommit(Repository& repo, const std::string& targetCommitId);
void checkoutBranch(Repository& repo, const std::string& branchName, bool force = false);
void checkoutCommit(Repository& repo, const std::string& commitId, bool force = false);

} // namespace checkout
} // namespace minigit

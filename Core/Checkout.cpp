#include "Core/Checkout.h"
#include "Core/StatusEngine.h"
#include "Core/Tree.h"
#include "Core/Commit.h"
#include "Utils/FileUtils.h"
#include <map>

namespace minigit::checkout {

namespace {

std::map<std::string, std::string> treeBlobsForCommit(Repository& repo, const std::string& commitId) {
    auto obj = repo.objectStore().readObject(commitId);
    CommitData data = Commit::parse(obj.payload);
    return Tree::flatten(repo.objectStore(), data.tree);
}

} // namespace

void restoreTreeToWorkingDir(ObjectStore& store, const std::string& treeId,
                              const std::filesystem::path& root) {
    for (const auto& [relPath, sha] : Tree::flatten(store, treeId)) {
        auto obj = store.readObject(sha);
        fileutils::writeFile(root / relPath, obj.payload);
    }
}

bool hasUncommittedChanges(Repository& repo) {
    auto status = computeStatus(repo);
    return !status.staged.empty() || !status.unstaged.empty();
}

void syncWorkingDirToCommit(Repository& repo, const std::string& targetCommitId) {
    auto currentCommitId = repo.currentCommitId();
    std::map<std::string, std::string> currentBlobs =
        currentCommitId ? treeBlobsForCommit(repo, *currentCommitId)
                         : std::map<std::string, std::string>{};

    if (!repo.objectStore().exists(targetCommitId)) {
        throw CheckoutError("syncWorkingDirToCommit: unknown commit id '" + targetCommitId + "'");
    }
    CommitData targetData = Commit::parse(repo.objectStore().readObject(targetCommitId).payload);
    std::map<std::string, std::string> targetBlobs = Tree::flatten(repo.objectStore(), targetData.tree);

    // Delete files tracked at the current commit but absent from the target
    // commit BEFORE restoring the target tree, so a case-only rename or a
    // file/directory swap can't have the restore step clobbered by a later
    // delete of the same path.
    for (const auto& [path, sha] : currentBlobs) {
        if (targetBlobs.count(path) == 0) {
            std::filesystem::remove(repo.root() / path);
        }
    }

    restoreTreeToWorkingDir(repo.objectStore(), targetData.tree, repo.root());

    repo.index().clear();
    for (const auto& [path, sha] : targetBlobs) {
        auto fullPath = repo.root() / path;
        auto size = std::filesystem::file_size(fullPath);
        auto mtime = std::filesystem::last_write_time(fullPath).time_since_epoch().count();
        repo.index().addEntry(IndexEntry{"100644", sha, static_cast<uint64_t>(size),
                                          static_cast<int64_t>(mtime), path});
    }
    repo.index().save();
}

void checkoutBranch(Repository& repo, const std::string& branchName, bool force) {
    if (!force && hasUncommittedChanges(repo)) {
        throw CheckoutError("checkoutBranch: uncommitted changes would be overwritten; use force");
    }
    auto targetCommit = repo.refs().resolveBranch(branchName);
    if (!targetCommit) {
        throw CheckoutError("checkoutBranch: unknown branch '" + branchName + "'");
    }
    syncWorkingDirToCommit(repo, *targetCommit);
    repo.refs().setHeadToBranch(branchName);
}

void checkoutCommit(Repository& repo, const std::string& commitId, bool force) {
    if (!force && hasUncommittedChanges(repo)) {
        throw CheckoutError("checkoutCommit: uncommitted changes would be overwritten; use force");
    }
    syncWorkingDirToCommit(repo, commitId);
    repo.refs().setHeadDetached(commitId);
}

} // namespace minigit::checkout

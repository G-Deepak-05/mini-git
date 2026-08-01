#include "Core/Merge.h"
#include "Core/Commit.h"
#include "Core/Tree.h"
#include "Core/Checkout.h"
#include "Utils/FileUtils.h"
#include <queue>
#include <set>
#include <sstream>
#include <stdexcept>

namespace minigit {

namespace {

std::set<std::string> collectAncestors(Repository& repo, const std::string& start) {
    std::set<std::string> visited;
    std::vector<std::string> stack{start};
    while (!stack.empty()) {
        std::string id = stack.back();
        stack.pop_back();
        if (visited.count(id)) continue;
        visited.insert(id);
        CommitData data = Commit::parse(repo.objectStore().readObject(id).payload);
        for (const auto& p : data.parents) stack.push_back(p);
    }
    return visited;
}

std::string treeIdForCommit(Repository& repo, const std::string& commitId) {
    return Commit::parse(repo.objectStore().readObject(commitId).payload).tree;
}

} // namespace

std::optional<std::string> findMergeBase(Repository& repo, const std::string& commitA,
                                          const std::string& commitB) {
    auto ancestorsOfA = collectAncestors(repo, commitA);

    std::set<std::string> visited;
    std::queue<std::string> queue;
    queue.push(commitB);
    while (!queue.empty()) {
        std::string id = queue.front();
        queue.pop();
        if (visited.count(id)) continue;
        visited.insert(id);
        if (ancestorsOfA.count(id)) return id;
        CommitData data = Commit::parse(repo.objectStore().readObject(id).payload);
        for (const auto& p : data.parents) queue.push(p);
    }
    return std::nullopt;
}

MergeResult mergeBranch(Repository& repo, const std::string& branchName) {
    // Refuse to start before touching anything: an uncommitted edit in the
    // working directory could otherwise be silently clobbered by the merge
    // (mirrors checkout::checkoutBranch's hasUncommittedChanges guard).
    if (checkout::hasUncommittedChanges(repo)) {
        throw std::runtime_error("mergeBranch: refusing to merge with uncommitted changes");
    }
    // Also refuse if a previous merge's conflicts were never resolved —
    // starting a second merge on top would pile more conflict markers onto
    // an already-conflicted working directory and clobber MERGE_HEAD.
    if (!repo.pendingConflicts().empty()) {
        throw std::runtime_error(
            "mergeBranch: a previous merge has unresolved conflicts; resolve them before starting a new merge");
    }

    auto currentOpt = repo.currentCommitId();
    auto otherOpt = repo.refs().resolveBranch(branchName);
    if (!otherOpt) {
        throw std::runtime_error("mergeBranch: unknown branch '" + branchName + "'");
    }
    std::string other = *otherOpt;

    if (!currentOpt) {
        checkout::syncWorkingDirToCommit(repo, other);
        auto head = repo.refs().getHead();
        if (!head.detached) repo.refs().updateBranch(head.value, other);
        return MergeResult{MergeOutcome::FastForward, {}};
    }
    std::string current = *currentOpt;

    if (current == other) {
        return MergeResult{MergeOutcome::UpToDate, {}};
    }

    auto baseOpt = findMergeBase(repo, current, other);
    if (!baseOpt) {
        throw std::runtime_error("mergeBranch: no common ancestor between current HEAD and '" +
                                  branchName + "'");
    }
    std::string base = *baseOpt;

    if (base == other) {
        return MergeResult{MergeOutcome::UpToDate, {}};
    }
    if (base == current) {
        checkout::syncWorkingDirToCommit(repo, other);
        auto head = repo.refs().getHead();
        if (!head.detached) repo.refs().updateBranch(head.value, other);
        return MergeResult{MergeOutcome::FastForward, {}};
    }

    auto baseBlobs = Tree::flatten(repo.objectStore(), treeIdForCommit(repo, base));
    auto oursBlobs = Tree::flatten(repo.objectStore(), treeIdForCommit(repo, current));
    auto theirsBlobs = Tree::flatten(repo.objectStore(), treeIdForCommit(repo, other));

    std::set<std::string> allPaths;
    for (auto& [p, s] : baseBlobs) allPaths.insert(p);
    for (auto& [p, s] : oursBlobs) allPaths.insert(p);
    for (auto& [p, s] : theirsBlobs) allPaths.insert(p);

    std::vector<std::string> conflicts;

    for (const auto& path : allPaths) {
        bool inBase = baseBlobs.count(path) != 0;
        bool inOurs = oursBlobs.count(path) != 0;
        bool inTheirs = theirsBlobs.count(path) != 0;

        std::string baseSha = inBase ? baseBlobs[path] : "";
        std::string oursSha = inOurs ? oursBlobs[path] : "";
        std::string theirsSha = inTheirs ? theirsBlobs[path] : "";

        if (oursSha == theirsSha) {
            continue; // identical on both sides (including both-deleted) - nothing to do
        }
        if (inBase && oursSha == baseSha) {
            // only theirs changed it (including deletion) - take theirs
            if (inTheirs) {
                auto obj = repo.objectStore().readObject(theirsSha);
                fileutils::writeFile(repo.root() / path, obj.payload);
                repo.stageFile(path);
            } else {
                std::filesystem::remove(repo.root() / path);
                repo.unstageFile(path);
            }
            continue;
        }
        if (inBase && theirsSha == baseSha) {
            continue; // only ours changed it (or both-side-consistent) - keep ours as-is
        }
        if (!inBase && !inOurs && inTheirs) {
            // added only on theirs
            auto obj = repo.objectStore().readObject(theirsSha);
            fileutils::writeFile(repo.root() / path, obj.payload);
            repo.stageFile(path);
            continue;
        }
        if (!inBase && inOurs && !inTheirs) {
            continue; // added only on ours - keep it
        }

        // Both sides changed this path differently (or both newly added it
        // with different content): conflict.
        std::string oursContent = inOurs ? fileutils::readFile(repo.root() / path) : "";
        std::string theirsContent = inTheirs ? repo.objectStore().readObject(theirsSha).payload : "";
        std::string merged = "<<<<<<< HEAD\n" + oursContent +
                              (oursContent.empty() || oursContent.back() == '\n' ? "" : "\n") +
                              "=======\n" + theirsContent +
                              (theirsContent.empty() || theirsContent.back() == '\n' ? "" : "\n") +
                              ">>>>>>> " + branchName + "\n";
        fileutils::writeFile(repo.root() / path, merged);
        conflicts.push_back(path);
    }

    // Both branches actually diverged and were merged (or need conflict
    // resolution) rather than fast-forwarding — record the other tip as a
    // pending second parent so the next commit becomes a real merge commit.
    fileutils::writeFile(repo.minigitDir() / "MERGE_HEAD", other + "\n");

    if (!conflicts.empty()) {
        std::ostringstream conflictsOut;
        for (const auto& path : conflicts) conflictsOut << path << '\n';
        fileutils::writeFile(repo.minigitDir() / "MERGE_CONFLICTS", conflictsOut.str());
        return MergeResult{MergeOutcome::Conflicts, conflicts};
    }
    return MergeResult{MergeOutcome::Success, {}};
}

} // namespace minigit

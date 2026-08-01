#include "Core/StatusEngine.h"
#include "Core/Tree.h"
#include "Core/Commit.h"
#include "Utils/FileUtils.h"
#include "Utils/IgnoreMatcher.h"
#include "Utils/SHA1.h"
#include <algorithm>
#include <filesystem>
#include <map>
#include <set>

namespace minigit {

namespace {

std::string hashWorkingFileAsBlob(const std::filesystem::path& path) {
    std::string content = fileutils::readFile(path);
    std::string header = "blob " + std::to_string(content.size());
    return sha1_hex(header + '\0' + content);
}

std::map<std::string, std::string> headTreeBlobs(Repository& repo) {
    auto commitId = repo.currentCommitId();
    if (!commitId) return {};
    auto obj = repo.objectStore().readObject(*commitId);
    CommitData data = Commit::parse(obj.payload);
    return Tree::flatten(repo.objectStore(), data.tree);
}

} // namespace

StatusResult computeStatus(Repository& repo) {
    StatusResult result;

    auto headBlobs = headTreeBlobs(repo);
    const auto& indexEntries = repo.index().entries();

    std::set<std::string> stagedPaths;
    for (const auto& [path, sha] : headBlobs) stagedPaths.insert(path);
    for (const auto& [path, entry] : indexEntries) stagedPaths.insert(path);

    for (const auto& path : stagedPaths) {
        bool inHead = headBlobs.count(path) != 0;
        bool inIndex = indexEntries.count(path) != 0;
        if (inIndex && !inHead) {
            result.staged.emplace_back(path, FileChangeType::Added);
        } else if (!inIndex && inHead) {
            result.staged.emplace_back(path, FileChangeType::Deleted);
        } else if (inIndex && inHead && indexEntries.at(path).sha != headBlobs.at(path)) {
            result.staged.emplace_back(path, FileChangeType::Modified);
        }
    }

    auto ignore = IgnoreMatcher::loadFromFile(repo.root() / ".minigitignore");
    auto workingFiles = fileutils::listFilesRecursive(repo.root());

    std::set<std::string> workingSet;
    for (const auto& relPath : workingFiles) {
        std::string rel = relPath.generic_string();
        if (rel.rfind(".minigit/", 0) == 0 || rel == ".minigit") continue;
        workingSet.insert(rel);
    }

    for (const auto& [path, entry] : indexEntries) {
        auto fullPath = repo.root() / path;
        if (!std::filesystem::exists(fullPath)) {
            result.unstaged.emplace_back(path, FileChangeType::Deleted);
        } else if (hashWorkingFileAsBlob(fullPath) != entry.sha) {
            result.unstaged.emplace_back(path, FileChangeType::Modified);
        }
    }

    for (const auto& path : workingSet) {
        if (path == ".minigitignore") continue;
        if (indexEntries.count(path) != 0) continue;
        if (ignore.isIgnored(path)) continue;
        result.untracked.push_back(path);
    }
    std::sort(result.untracked.begin(), result.untracked.end());

    return result;
}

} // namespace minigit

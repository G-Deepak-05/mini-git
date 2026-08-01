#include "Core/Repository.h"
#include "Core/Blob.h"
#include "Core/Tree.h"
#include "Core/Commit.h"
#include "Utils/FileUtils.h"
#include <algorithm>
#include <ctime>
#include <map>
#include <sstream>
#include <stdexcept>

namespace minigit {

MergeConflictError::MergeConflictError(const std::string& msg) : std::runtime_error(msg) {}

namespace {

// Reads a plain-text file as a list of non-empty lines (used for both
// MERGE_HEAD-adjacent MERGE_CONFLICTS reads here). Returns an empty vector
// if the file doesn't exist.
std::vector<std::string> readNonEmptyLines(const std::filesystem::path& path) {
    std::vector<std::string> lines;
    if (!std::filesystem::exists(path)) return lines;
    std::istringstream in(fileutils::readFile(path));
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty()) lines.push_back(line);
    }
    return lines;
}

void writeConflictsFile(const std::filesystem::path& path, const std::vector<std::string>& lines) {
    if (lines.empty()) {
        std::filesystem::remove(path);
        return;
    }
    std::ostringstream out;
    for (const auto& l : lines) out << l << '\n';
    fileutils::writeFile(path, out.str());
}

// Recursively groups a flat map of "a/b/c.txt" -> blob-sha into a tree of
// trees, writing one Tree object per directory level (including the root).
std::string buildTreeForPrefix(ObjectStore& store,
                                const std::map<std::string, IndexEntry>& entries,
                                const std::string& prefix) {
    std::map<std::string, TreeEntry> childBlobs;   // direct file children
    std::map<std::string, std::map<std::string, IndexEntry>> childDirs; // subdir -> its entries

    for (const auto& [path, entry] : entries) {
        if (prefix.empty() ? false : path.rfind(prefix, 0) != 0) continue;
        std::string rel = prefix.empty() ? path : path.substr(prefix.size());
        size_t slash = rel.find('/');
        if (slash == std::string::npos) {
            childBlobs[rel] = TreeEntry{entry.mode, "blob", entry.sha, rel};
        } else {
            std::string dirName = rel.substr(0, slash);
            childDirs[dirName][path] = entry;
        }
    }

    std::vector<TreeEntry> treeEntries;
    for (auto& [name, e] : childBlobs) {
        treeEntries.push_back(e);
    }
    for (auto& [dirName, subEntries] : childDirs) {
        std::string subPrefix = prefix + dirName + "/";
        std::string subTreeId = buildTreeForPrefix(store, subEntries, subPrefix);
        treeEntries.push_back(TreeEntry{"040000", "tree", subTreeId, dirName});
    }

    return Tree::build(store, treeEntries);
}

} // namespace

Repository::Repository(std::filesystem::path root, std::filesystem::path minigitDir)
    : root_(std::move(root)),
      minigitDir_(minigitDir),
      store_(minigitDir),
      index_(minigitDir / "index"),
      refs_(minigitDir) {
    index_.load();
}

Repository Repository::init(const std::filesystem::path& projectRoot) {
    fileutils::ensureDir(projectRoot);
    auto root = std::filesystem::canonical(projectRoot);
    auto minigitDir = root / ".minigit";
    if (std::filesystem::exists(minigitDir)) {
        throw std::runtime_error("Repository::init: .minigit already exists at " + root.string());
    }
    fileutils::ensureDir(minigitDir / "objects");
    fileutils::ensureDir(minigitDir / "refs" / "heads");
    fileutils::writeFile(minigitDir / "HEAD", "ref: refs/heads/main\n");
    fileutils::writeFile(minigitDir / "config",
                          "user.name=\nuser.email=\ncore.defaultBranch=main\n");
    return Repository(root, minigitDir);
}

Repository Repository::open(const std::filesystem::path& projectRoot) {
    auto root = std::filesystem::canonical(projectRoot);
    auto minigitDir = root / ".minigit";
    if (!std::filesystem::exists(minigitDir)) {
        throw std::runtime_error("Repository::open: no .minigit directory at " + root.string());
    }
    return Repository(root, minigitDir);
}

void Repository::stageFile(const std::string& relPath) {
    auto fullPath = root_ / relPath;
    std::string id = blob::createFromFile(store_, fullPath);
    auto size = std::filesystem::file_size(fullPath);
    auto mtime = std::filesystem::last_write_time(fullPath).time_since_epoch().count();
    index_.addEntry(IndexEntry{"100644", id, static_cast<uint64_t>(size),
                                static_cast<int64_t>(mtime), relPath});
    index_.save();

    // Re-staging a path clears it from the pending-conflicts list — this is
    // how a merge conflict gets marked "resolved", mirroring real git's
    // `git add <path>` behavior after editing a conflicted file.
    auto conflictsPath = minigitDir_ / "MERGE_CONFLICTS";
    auto pending = readNonEmptyLines(conflictsPath);
    if (!pending.empty()) {
        auto it = std::find(pending.begin(), pending.end(), relPath);
        if (it != pending.end()) {
            pending.erase(it);
            writeConflictsFile(conflictsPath, pending);
        }
    }
}

void Repository::unstageFile(const std::string& relPath) {
    index_.removeEntry(relPath);
    index_.save();
}

std::string Repository::buildTreeFromIndex() {
    return buildTreeForPrefix(store_, index_.entries(), "");
}

std::string Repository::commit(const std::string& message, const std::string& authorName,
                                const std::string& authorEmail) {
    auto pending = pendingConflicts();
    if (!pending.empty()) {
        std::string list;
        for (size_t i = 0; i < pending.size(); ++i) {
            if (i) list += ", ";
            list += pending[i];
        }
        throw MergeConflictError("commit: unresolved merge conflicts remain in: " + list);
    }

    std::string treeId = buildTreeFromIndex();

    CommitData data;
    data.tree = treeId;
    if (auto parent = currentCommitId()) {
        data.parents.push_back(*parent);
    }

    auto mergeHeadPath = minigitDir_ / "MERGE_HEAD";
    if (std::filesystem::exists(mergeHeadPath)) {
        std::string mergeParent = fileutils::readFile(mergeHeadPath);
        while (!mergeParent.empty() && (mergeParent.back() == '\n' || mergeParent.back() == '\r')) {
            mergeParent.pop_back();
        }
        data.parents.push_back(mergeParent);
    }

    data.authorName = authorName;
    data.authorEmail = authorEmail;
    data.timestamp = static_cast<long long>(std::time(nullptr));
    data.message = message;

    std::string commitId = Commit::create(store_, data);

    auto head = refs_.getHead();
    if (head.detached) {
        refs_.setHeadDetached(commitId);
    } else {
        refs_.updateBranch(head.value, commitId);
    }

    std::filesystem::remove(mergeHeadPath); // no-op if a merge wasn't pending

    return commitId;
}

std::optional<std::string> Repository::currentCommitId() const {
    auto head = refs_.getHead();
    if (head.detached) {
        return head.value;
    }
    return refs_.resolveBranch(head.value);
}

std::vector<CommitInfo> Repository::log() const {
    std::vector<CommitInfo> result;
    auto current = currentCommitId();
    while (current) {
        auto obj = store_.readObject(*current);
        CommitData data = Commit::parse(obj.payload);
        result.push_back(CommitInfo{*current, data.message, data.authorName,
                                     data.authorEmail, data.timestamp, data.parents});
        if (data.parents.empty()) break;
        current = data.parents[0]; // follow first parent only
    }
    return result;
}

std::vector<std::string> Repository::pendingConflicts() const {
    return readNonEmptyLines(minigitDir_ / "MERGE_CONFLICTS");
}

ObjectStore& Repository::objectStore() { return store_; }
Index& Repository::index() { return index_; }
Refs& Repository::refs() { return refs_; }
const std::filesystem::path& Repository::root() const { return root_; }
const std::filesystem::path& Repository::minigitDir() const { return minigitDir_; }

} // namespace minigit

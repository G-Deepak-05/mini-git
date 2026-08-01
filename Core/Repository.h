#pragma once
#include "Core/ObjectStore.h"
#include "Core/Index.h"
#include "Core/Refs.h"
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace minigit {

struct CommitInfo {
    std::string id;
    std::string message;
    std::string authorName;
    std::string authorEmail;
    long long timestamp;
    std::vector<std::string> parents;
};

class Repository {
public:
    static Repository init(const std::filesystem::path& projectRoot);
    static Repository open(const std::filesystem::path& projectRoot);

    void stageFile(const std::string& relPath);
    void unstageFile(const std::string& relPath);
    std::string buildTreeFromIndex();
    std::string commit(const std::string& message, const std::string& authorName,
                        const std::string& authorEmail);
    std::vector<CommitInfo> log() const;
    std::optional<std::string> currentCommitId() const;

    ObjectStore& objectStore();
    Index& index();
    Refs& refs();
    const std::filesystem::path& root() const;
    const std::filesystem::path& minigitDir() const;

private:
    Repository(std::filesystem::path root, std::filesystem::path minigitDir);

    std::filesystem::path root_;
    std::filesystem::path minigitDir_;
    ObjectStore store_;
    Index index_;
    Refs refs_;
};

} // namespace minigit

#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace minigit {

class Refs {
public:
    explicit Refs(std::filesystem::path minigitDir);

    std::optional<std::string> resolveBranch(const std::string& name) const;
    void updateBranch(const std::string& name, const std::string& commitSha);
    std::vector<std::string> listBranches() const;
    void createBranch(const std::string& name, const std::string& startCommitSha);
    void deleteBranch(const std::string& name);

    struct Head {
        bool detached;
        std::string value; // branch name if !detached, else a commit sha
    };
    Head getHead() const;
    void setHeadToBranch(const std::string& name);
    void setHeadDetached(const std::string& commitSha);

private:
    std::filesystem::path minigitDir_;
    std::filesystem::path headsDir_;
    std::filesystem::path headFile_;
};

} // namespace minigit

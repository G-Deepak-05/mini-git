#include "Core/Refs.h"
#include "Utils/FileUtils.h"
#include <algorithm>

namespace minigit {

namespace {
std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) {
        s.pop_back();
    }
    return s;
}
} // namespace

Refs::Refs(std::filesystem::path minigitDir)
    : minigitDir_(std::move(minigitDir)),
      headsDir_(minigitDir_ / "refs" / "heads"),
      headFile_(minigitDir_ / "HEAD") {
    fileutils::ensureDir(headsDir_);
}

std::optional<std::string> Refs::resolveBranch(const std::string& name) const {
    auto path = headsDir_ / name;
    if (!std::filesystem::exists(path)) {
        return std::nullopt;
    }
    return trim(fileutils::readFile(path));
}

void Refs::updateBranch(const std::string& name, const std::string& commitSha) {
    fileutils::writeFile(headsDir_ / name, commitSha + "\n");
}

std::vector<std::string> Refs::listBranches() const {
    std::vector<std::string> names;
    if (!std::filesystem::exists(headsDir_)) {
        return names;
    }
    for (const auto& entry : std::filesystem::directory_iterator(headsDir_)) {
        if (entry.is_regular_file()) {
            names.push_back(entry.path().filename().string());
        }
    }
    std::sort(names.begin(), names.end());
    return names;
}

void Refs::createBranch(const std::string& name, const std::string& startCommitSha) {
    updateBranch(name, startCommitSha);
}

void Refs::deleteBranch(const std::string& name) {
    std::filesystem::remove(headsDir_ / name);
}

Refs::Head Refs::getHead() const {
    if (!std::filesystem::exists(headFile_)) {
        return Head{false, "main"};
    }
    std::string content = trim(fileutils::readFile(headFile_));
    const std::string prefix = "ref: refs/heads/";
    if (content.rfind(prefix, 0) == 0) {
        return Head{false, content.substr(prefix.size())};
    }
    return Head{true, content};
}

void Refs::setHeadToBranch(const std::string& name) {
    fileutils::writeFile(headFile_, "ref: refs/heads/" + name + "\n");
}

void Refs::setHeadDetached(const std::string& commitSha) {
    fileutils::writeFile(headFile_, commitSha + "\n");
}

} // namespace minigit

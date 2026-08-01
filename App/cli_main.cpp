#include "Core/Repository.h"
#include "Core/StatusEngine.h"
#include "Core/Checkout.h"
#include "Core/DiffEngine.h"
#include "Core/Merge.h"
#include "Core/Commit.h"
#include "Utils/FileUtils.h"
#include "Utils/IgnoreMatcher.h"
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <map>
#include <sstream>
#include <vector>

using namespace minigit;
namespace fs = std::filesystem;

namespace {

std::map<std::string, std::string> readConfig(const fs::path& root) {
    std::map<std::string, std::string> config;
    auto path = root / ".minigit" / "config";
    if (!fs::exists(path)) return config;
    std::istringstream in(fileutils::readFile(path));
    std::string line;
    while (std::getline(in, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        config[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return config;
}

char statusChar(FileChangeType type) {
    switch (type) {
        case FileChangeType::Added: return 'A';
        case FileChangeType::Modified: return 'M';
        case FileChangeType::Deleted: return 'D';
    }
    return '?';
}

void cmdInit(const std::vector<std::string>& args) {
    fs::path target = args.empty() ? fs::current_path() : fs::path(args[0]);
    Repository::init(target);
    std::cout << "Initialized empty Mini Git repository in " << (target / ".minigit").string() << "\n";
}

void cmdAdd(const std::vector<std::string>& args) {
    auto repo = Repository::open(fs::current_path());
    if (args.empty()) {
        std::cerr << "usage: minigit add <path...|.>\n";
        return;
    }
    if (args.size() == 1 && args[0] == ".") {
        auto ignore = IgnoreMatcher::loadFromFile(repo.root() / ".minigitignore");
        for (const auto& rel : fileutils::listFilesRecursive(repo.root())) {
            std::string relStr = rel.generic_string();
            if (relStr.rfind(".minigit/", 0) == 0 || relStr == ".minigitignore") continue;
            if (ignore.isIgnored(relStr)) continue;
            repo.stageFile(relStr);
        }
        return;
    }
    for (const auto& a : args) {
        repo.stageFile(a);
    }
}

void cmdCommit(const std::vector<std::string>& args) {
    std::string message;
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "-m" && i + 1 < args.size()) {
            message = args[i + 1];
        }
    }
    if (message.empty()) {
        std::cerr << "usage: minigit commit -m <message>\n";
        return;
    }
    auto repo = Repository::open(fs::current_path());
    auto config = readConfig(repo.root());
    std::string name = config.count("user.name") && !config["user.name"].empty()
                            ? config["user.name"] : "Unknown";
    std::string email = config.count("user.email") && !config["user.email"].empty()
                             ? config["user.email"] : "unknown@example.com";
    std::string id = repo.commit(message, name, email);
    std::cout << "Committed " << id << "\n";
}

void cmdStatus() {
    auto repo = Repository::open(fs::current_path());
    auto status = computeStatus(repo);

    std::cout << "Staged changes:\n";
    for (auto& [path, type] : status.staged) {
        std::cout << "  " << statusChar(type) << "  " << path << "\n";
    }
    std::cout << "Unstaged changes:\n";
    for (auto& [path, type] : status.unstaged) {
        std::cout << "  " << statusChar(type) << "  " << path << "\n";
    }
    std::cout << "Untracked files:\n";
    for (auto& path : status.untracked) {
        std::cout << "  ?  " << path << "\n";
    }
}

void cmdLog() {
    auto repo = Repository::open(fs::current_path());
    for (auto& commit : repo.log()) {
        std::cout << "commit " << commit.id << "\n";
        std::cout << "Author: " << commit.authorName << " <" << commit.authorEmail << ">\n";
        std::cout << "Date:   " << commit.timestamp << "\n\n";
        std::cout << "    " << commit.message << "\n\n";
    }
}

void cmdBranch(const std::vector<std::string>& args) {
    auto repo = Repository::open(fs::current_path());
    if (args.empty()) {
        auto head = repo.refs().getHead();
        for (auto& name : repo.refs().listBranches()) {
            std::cout << (!head.detached && head.value == name ? "* " : "  ") << name << "\n";
        }
        return;
    }
    if (args[0] == "create" && args.size() > 1) {
        auto current = repo.currentCommitId();
        repo.refs().createBranch(args[1], current ? *current : std::string(40, '0'));
    } else if (args[0] == "delete" && args.size() > 1) {
        repo.refs().deleteBranch(args[1]);
    } else {
        std::cerr << "usage: minigit branch [create|delete] <name>\n";
    }
}

void cmdCheckout(const std::vector<std::string>& args) {
    if (args.empty()) {
        std::cerr << "usage: minigit checkout <branch|commit>\n";
        return;
    }
    auto repo = Repository::open(fs::current_path());
    if (repo.refs().resolveBranch(args[0])) {
        checkout::checkoutBranch(repo, args[0]);
    } else {
        checkout::checkoutCommit(repo, args[0]);
    }
    std::cout << "Switched to '" << args[0] << "'\n";
}

void printDiffForPath(Repository& repo, const std::string& path, const IndexEntry& entry) {
    auto fullPath = repo.root() / path;
    if (!fs::exists(fullPath)) return;
    std::string workingContent = fileutils::readFile(fullPath);
    std::string indexContent = repo.objectStore().readObject(entry.sha).payload;
    auto diff = diffText(indexContent, workingContent);
    if (diff.binary) {
        std::cout << "diff --minigit a/" << path << " b/" << path << "\nBinary files differ\n";
        return;
    }
    std::cout << "diff --minigit a/" << path << " b/" << path << "\n";
    for (auto& line : diff.lines) {
        char prefix = line.op == DiffOp::Insert ? '+' : (line.op == DiffOp::Delete ? '-' : ' ');
        std::cout << prefix << line.text << "\n";
    }
}

void cmdDiff(const std::vector<std::string>& args) {
    auto repo = Repository::open(fs::current_path());
    const auto& entries = repo.index().entries();
    if (!args.empty()) {
        auto it = entries.find(args[0]);
        if (it != entries.end()) printDiffForPath(repo, args[0], it->second);
        return;
    }
    for (auto& [path, entry] : entries) {
        printDiffForPath(repo, path, entry);
    }
}

void cmdMerge(const std::vector<std::string>& args) {
    if (args.empty()) {
        std::cerr << "usage: minigit merge <branch>\n";
        return;
    }
    auto repo = Repository::open(fs::current_path());
    auto result = mergeBranch(repo, args[0]);
    switch (result.outcome) {
        case MergeOutcome::UpToDate: std::cout << "Already up to date.\n"; break;
        case MergeOutcome::FastForward: std::cout << "Fast-forward merge complete.\n"; break;
        case MergeOutcome::Success: std::cout << "Merge staged. Run `minigit commit -m ...` to record the merge commit.\n"; break;
        case MergeOutcome::Conflicts:
            std::cout << "Merge conflicts in:\n";
            for (auto& p : result.conflictedPaths) std::cout << "  " << p << "\n";
            std::cout << "Resolve them, stage the files, then commit to finish the merge.\n";
            break;
    }
}

} // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    if (args.empty()) {
        std::cerr << "usage: minigit <init|add|commit|status|log|branch|checkout|diff|merge> ...\n";
        return 1;
    }
    std::string cmd = args[0];
    std::vector<std::string> rest(args.begin() + 1, args.end());

    try {
        if (cmd == "init") cmdInit(rest);
        else if (cmd == "add") cmdAdd(rest);
        else if (cmd == "commit") cmdCommit(rest);
        else if (cmd == "status") cmdStatus();
        else if (cmd == "log") cmdLog();
        else if (cmd == "branch") cmdBranch(rest);
        else if (cmd == "checkout") cmdCheckout(rest);
        else if (cmd == "diff") cmdDiff(rest);
        else if (cmd == "merge") cmdMerge(rest);
        else {
            std::cerr << "unknown command: " << cmd << "\n";
            return 1;
        }
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
